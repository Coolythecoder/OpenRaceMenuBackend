// SPDX-License-Identifier: GPL-3.0-or-later
#include "Presets.h"
#include "Appearance.h"
#include "EditorEntry.h"
#include "EditorDocuments.h"
#include "FaceRuntime.h"
#include "MenuEvents.h"
#include "Resources.h"
#include "SculptMenu.h"
#include "State.h"
#include "orm/Characters.h"
#include "orm/EditorHistory.h"
#include "orm/MovieNumbers.h"
#include "orm/PresetFiles.h"
#include "orm/PresetRepair.h"
#include "orm/Text.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace orm::plugin {
namespace {
using Value=RE::GFxValue;
struct Request {
    std::string path;
    std::uint32_t mask{selection::all};
    bool repair{};
    std::uint32_t blend{100};
    bool operator==(const Request&) const=default;
};

bool flag(Value& input,const char* key)
{
    Value item;
    if (!input.GetMember(key,&item)) return false;
    if (!item.IsBool()) throw std::invalid_argument("Invalid editor option");
    return item.GetBool();
}

Request request(Value& input,bool inspect)
{
    Value path,mask;
    if (!input.GetMember("path",&path) || !path.IsString() || !path.GetString())
        throw std::invalid_argument("Choose a preset file");
    Request result{path.GetString()};
    if (input.GetMember("mask",&mask)) {
        if (!mask.IsNumber()) throw std::invalid_argument("Invalid selection");
        result.mask=unsignedId(mask.GetNumber()).value_or(0);
    } else if (!inspect) throw std::invalid_argument("Review your selection first");
    result.repair=flag(input,"repair");
    Value blend;
    if (input.GetMember("blend",&blend)) {
        result.blend=blend.IsNumber() ? unsignedId(blend.GetNumber()).value_or(0) : 0;
        if (!result.blend || result.blend>100) throw std::invalid_argument("Choose a strength from 1 to 100%");
        if (result.blend<100 && (!result.mask || (result.mask&~selection::blendMask) || result.repair))
            throw std::invalid_argument("Partial strength requires numeric groups only. Turn off repair.");
    }
    return result;
}

std::string encode(const Preset& preset)
{
    return serializePreset(preset,REL::Module::get().version().pack(),skseVersion);
}

std::optional<selection::ResolvedPart> partInfo(const FormKey& key)
{
    auto* part=previewPart(key);
    if (!part) return {};
    const auto* file=part->GetFile(0);
    if (part->IsExtraPart() || !file || file->GetFilename().empty() || !file->IsFormInMod(part->GetFormID()))
        throw std::invalid_argument("Invalid head part source");
    const auto host=sculptHostName(*part);
    std::uint32_t vertices{};
    if (!host.empty()) {
        const auto bytes=resourcePrefix("meshes\\"+face::pathKey(host),12);
        if (bytes && bytes->starts_with("FRTRI003")) std::memcpy(&vertices,bytes->data()+8,4);
    }
    return selection::ResolvedPart{part->type.underlying(),host,part->GetFormID(),std::string(file->GetFilename()),vertices};
}

// A reusable look can outlive its original load order. Check dependencies
// before replacing a slot, then resolve them again before applying that slot.
void validateLook(Preset& preset,RE::PlayerCharacter& actor,const Target& target)
{
    auto* data=RE::TESDataHandler::GetSingleton();
    if (!data) throw std::runtime_error("Plugin list unavailable");
    if (characters::prepareBody(preset,[&](std::string_view name) {
        return data->LookupLoadedModByName(name) || data->LookupLoadedLightModByName(name);
    })) throw std::invalid_argument("A body morph plugin used by the look is missing.");
    if (std::ranges::any_of(preset.extra.sculpt,[](const auto& row){return !row.second.offsets.empty();})) {
        // Compare the file's offsets with its own resolved primary parts.
        // The current player's hair or head can intentionally be different.
        (void)selection::merge(preset,preset,selection::sculpt,partInfo);
    }
    (void)resolveAppearance(preset,target);
    validateTints(actor,preset.tints);
}

void reportIssues(Params& p,const selection::Review& report)
{
    Value issues;
    p.movie->CreateArray(&issues);
    for (const auto& text:report.issues) {
        Value item;
        p.movie->CreateString(&item,text.c_str());
        issues.PushBack(item);
    }
    p.args[1].SetMember("issues",issues);
    p.args[1].SetMember("allowed",report.allowed);
}

// The menu may be destroyed without a final AS2 call. Keep just its plain
// history and inspected document alive until the engine's close event.
std::atomic<std::shared_ptr<EditorTools>> active;
} // namespace

documents::Choice documents::choice(Params& p,bool saving)
{
    Value name;
    if (!p.args[1].GetMember("fileName",&name) || !name.IsString() || !name.GetString())
        throw std::invalid_argument("Choose a library name.");
    return {name.GetString(),saving && flag(p.args[1],"overwrite")};
}

std::string documents::identity(RE::Actor& actor)
{
    const auto* npc=actor.GetActorBase();
    const auto* race=npc ? npc->race : nullptr;
    const auto* file=race ? race->GetFile(0) : nullptr;
    if (!file || race->IsDynamicForm() || race->IsDeleted() || !file->IsFormInMod(race->GetFormID()))
        throw std::invalid_argument("The race has no stable plugin ID.");
    return editor::lookIdentity(file->GetFilename(),race->GetFormID(),static_cast<std::uint32_t>(npc->GetSex()));
}

void documents::names(Params& p,const std::vector<std::string>& files)
{
    Value array;
    p.movie->CreateArray(&array);
    for (const auto& name:files) {
        Value item;
        p.movie->CreateString(&item,name.c_str());
        array.PushBack(item);
    }
    p.args[1].SetMember("names",array);
}

struct EditorTools {
    struct Reviewed {
        Request request;
        menu::PresetOwner owner;
        std::string bytes;
        // Partial strength depends on the exact appearance that was reviewed.
        // A player can edit sliders without changing race, sex or actor ID.
        std::string baseline;
        std::vector<std::string> issues;
    };
    std::optional<Reviewed> reviewed;
    editor::History history;
    editor::library::Confirmation lookPrompt;
    menu::PresetOwner source;
    bool seeded{},closed{},inCall{};
    std::recursive_mutex gate;

    void close()
    {
        std::scoped_lock lock(gate);
        if (!closed && !history.finish()) SKSE::log::warn("Could not retire editor recovery file");
        closed=true;
        reviewed.reset();
    }

    void status(Params& p,const char* message,bool historyNotice=false)
    {
        const auto state=history.status();
        auto& out=p.args[1];
        out.SetMember("undo",static_cast<double>(state.undo));
        out.SetMember("redo",static_cast<double>(state.redo));
        out.SetMember("recovery",state.recovery);
        out.SetMember("saved",state.saved);
        out.SetMember("blocked",state.blocked);
        out.SetMember("compareSupported",true);
        out.SetMember("hasA",state.hasA);
        out.SetMember("hasB",state.hasB);
        out.SetMember("blendSupported",true);
        out.SetMember("layersSupported",true);
        out.SetMember("projectsSupported",true);
        out.SetMember("looksSupported",true);
        setString(p,out,"message",state.blocked && historyNotice ? "History is in memory only. Check the recovery folder." : message);
        p.retVal->SetBoolean(false);
    }
};

std::shared_ptr<PresetSession> newPresetSession()
{
    auto session=std::make_shared<PresetSession>();
    session->tools=std::make_shared<EditorTools>();
    active.store(session->tools);
    return session;
}

void closePresetSession()
{
    if (auto session=active.exchange(nullptr)) session->close();
}

void PresetSession::action(Params& p,RE::RaceSexMenu& menu)
try {
    auto& out=p.args[1];
    const std::string op=p.args[0].GetString();
    auto& session=*tools;
    std::scoped_lock lock(session.gate);
    if (session.closed || active.load()!=tools || session.inCall) return;
    session.inCall=true;
    struct Exit { bool& busy; ~Exit(){busy=false;} } exit{session.inCall};
    if (op=="finish") {
        session.close();
        p.retVal->SetBoolean(false);
        return;
    }
    if (refresh) throw std::runtime_error("Wait for the preset update to finish");
    // Live layers own their captured geometry and validate it in SculptMenu.
    // Do not apply pending player edits or tear down the viewport on this path.
    if (op=="layers") return sculptLayerAction(p);
    flushMenu(menu);
    const auto owner=presetOwner();
    auto* player=RE::PlayerCharacter::GetSingleton();
    auto* npc=player ? player->GetActorBase() : nullptr;
    if (!npc || !owner.valid()) throw std::runtime_error("Player appearance unavailable");
    const auto validate=[&] {
        if (session.closed || active.load()!=tools || owner!=presetOwner() ||
            player!=RE::PlayerCharacter::GetSingleton() || npc!=player->GetActorBase())
            throw std::runtime_error("The character changed. Reopen the editor tools.");
    };
    auto& history=session.history;
    if (session.seeded && (session.source.epoch.world!=owner.epoch.world || session.source.base!=owner.base))
        throw std::runtime_error("Editor belongs to another session");
    const editor::Identity identity{owner.race,owner.sex};
    if (history.identity()!=identity) {
        session.reviewed.reset();
        session.lookPrompt={};
        history.begin(gameRoot(),identity);
        session.source=owner;
        session.seeded=false;
    }
    if (op=="checkpoint" && session.seeded && flag(out,"baseline"))
        return session.status(p,"Editor history ready",true);
    if (op=="status" && session.seeded) return session.status(p,"Editor history ready",true);
    const bool savingLook=op=="saveA" || op=="saveB";
    const bool loadingLook=op=="loadA" || op=="loadB";
    if (op=="listLooks" || savingLook || loadingLook) {
        namespace library=editor::library;
        constexpr auto kind=library::Kind::look;
        if (!session.seeded) throw std::runtime_error("Open the comparison tools first.");
        const auto id=documents::identity(*player);
        if (op=="listLooks") {
            auto files=library::list(gameRoot(),kind,id);
            validate();
            documents::names(p,files);
            return session.status(p,"Saved looks");
        }
        const auto file=documents::choice(p,savingLook);
        validate();
        const auto slot=op=="saveA" || op=="loadA" ? editor::Slot::a : editor::Slot::b;
        if (savingLook) {
            const auto result=library::save(gameRoot(),kind,id,file.name,history.look(slot),file.overwrite,&session.lookPrompt);
            const bool exists=result==library::Save::exists;
            out.SetMember("exists",exists);
            return session.status(p,exists ? "This look already exists." : "Look saved.");
        }
        auto json=library::load(gameRoot(),kind,id,file.name);
        validate();
        auto look=parsePreset(json);
        validateLook(look,*player,Target{npc->race,owner.sex});
        validate();
        history.loadLook(slot,std::move(json));
        return session.status(p,slot==editor::Slot::a ? "Look loaded into A." : "Look loaded into B.");
    }
    const auto current=capturePreset(*player,*npc);
    validate();
    const bool storing=op=="storeA" || op=="storeB";
    const bool recalling=op=="recallA" || op=="recallB";
    if (!session.seeded || op=="checkpoint" || storing || recalling) {
        history.checkpoint(encode(current));
        session.seeded=true;
    }
    if (storing) {
        history.remember(op=="storeA" ? editor::Slot::a : editor::Slot::b);
        return session.status(p,op=="storeA" ? "Stored appearance A" : "Stored appearance B");
    }
    if (op=="checkpoint" || op=="status")
        return session.status(p,history.status().recovery ? "Previous recovery is waiting. Checkpoint kept in memory." :
            "Checkpoint recorded",true);
    if (op=="discard") {
        if (!history.dismiss()) throw std::runtime_error("Could not discard the recovery");
        return session.status(p,"Recovery discarded");
    }
    const bool inspect=op=="inspect";
    const bool selective=inspect || op=="select";
    const Target target{npc->race,owner.sex};
    Preset next;
    std::optional<editor::Move> move;
    selection::Review review;
    std::optional<EditorTools::Reviewed> inspected;
    std::string before;
    if (selective) {
        auto previous=std::exchange(session.reviewed,std::nullopt);
        auto req=request(out,inspect);
        auto bytes=readPresetFile(gameRoot(),req.path);
        if (!bytes) throw std::invalid_argument("Cannot read this preset");
        if (!inspect && (!previous || previous->request!=req || previous->owner!=owner || previous->bytes!=*bytes))
            throw std::invalid_argument("Preset or character changed. Review again.");
        const bool blending=req.blend<100;
        if (!inspect || blending) before=encode(current);
        if (!inspect && blending && previous->baseline!=before)
            throw std::invalid_argument("Appearance changed. Review the blend again.");
        auto incoming=lower(req.path).ends_with(".jslot") ? parsePreset(*bytes) : parseLegacyPreset(*bytes);
        if (blending) selection::numericSource(incoming);
        auto* data=RE::TESDataHandler::GetSingleton();
        if (!data) throw std::runtime_error("Plugin list unavailable");
        review=selection::review(incoming,req.mask,req.repair,[&](std::string_view plugin) {
            return data->LookupLoadedModByName(plugin) || data->LookupLoadedLightModByName(plugin);
        },[](std::string_view key){return resourcePrefix("textures\\"+std::string(key),4)=="DDS ";});
        try {
            auto merged=blending ? selection::blend(current,incoming,req.mask,partInfo,req.blend) :
                selection::merge(current,incoming,req.mask,partInfo);
            if (!merged.skipped.empty() && !req.repair) review.allowed=false;
            for (const auto& skipped:merged.skipped) review.note("Unavailable part: "+skipped);
            next=std::move(merged.preset);
        } catch (const std::exception& e) {
            review.allowed=false;
            review.note(e.what());
        }
        if (!review.allowed) {
            reportIssues(p,review);
            if (!inspect) throw std::runtime_error("Selection changed. Review the missing parts.");
            if (blending) return session.status(p,"Check numeric groups and Sculpt compatibility.");
            return session.status(p,req.repair ? "Choose fewer groups or install the missing files." :
                "Check dependencies, enable repair or choose fewer groups.");
        }
        if (!inspect && previous->issues!=review.issues)
            throw std::runtime_error("Dependencies changed. Review again.");
        if (inspect) inspected.emplace(EditorTools::Reviewed{req,owner,std::move(*bytes),std::move(before),review.issues});
        // Do not write an unselected group back through the engine. In
        // particular preserve live OBody keys and non-playable current parts.
        if (!(req.mask&selection::body) || incoming.extra.body.empty()) next.extra.body.clear();
        if (!(req.mask&selection::body) || !incoming.weight) next.weight.reset();
        if (!(req.mask&selection::skin) || incoming.headTexture.empty()) next.headTexture.clear();
        if (!(req.mask&selection::hair) || !incoming.hairColor) next.hairColor.reset();
        if (!(req.mask&selection::tints)) next.tints.clear();
        else next.tints=incoming.tints;
        // Capture normalizes native unset markers for JSON. Keep the
        // original bit patterns in slots this import did not change.
        if (current.presets==next.presets) next.presets.clear();
        if (current.morphs==next.morphs) next.morphs.clear();
        if (npc->faceData) {
            for (std::size_t i=0;i<next.presets.size();++i)
                if (current.presets[i]==next.presets[i]) next.presets[i]=npc->faceData->parts[i];
            for (std::size_t i=0;i<next.morphs.size();++i)
                if (current.morphs[i]==next.morphs[i]) next.morphs[i]=npc->faceData->morphs[i];
        }
        std::erase_if(next.parts,[&](const Part& part){
            return std::ranges::find(current.parts,part)!=current.parts.end();
        });
    } else {
        using editor::Action;
        if (op=="undo") move=history.prepare(Action::undo);
        else if (op=="redo") move=history.prepare(Action::redo);
        else if (op=="recover") move=history.prepare(Action::recover);
        else if (op=="recallA") move=history.prepare(Action::recallA);
        else if (op=="recallB") move=history.prepare(Action::recallB);
        else throw std::invalid_argument("Unknown editor command");
        if (!move) throw std::runtime_error("No matching checkpoint");
        next=parsePreset(move->json);
        if (move->fromLibrary()) validateLook(next,*player,target);
    }

    Appearance forms;
    characters::Assignment staged;
    try {
        forms=resolveAppearance(next,target);
        if (selective) forms.replaceHead=false;
        validateTints(*player,next.tints);
        auto look=next.extra;
        look.hair=selective && !next.hairColor ? actorLook(*player).hair : next.hairColor;
        staged=characters::prepare(std::move(look),characters::Destination::player);
        // A look may come from another character. Apply it like a full
        // preset and leave unrelated active body owners in place.
        staged.restoreBody=op=="undo" || op=="redo" || (recalling && !move->fromLibrary());
        checkAssignment(*player,staged);
    } catch (const std::exception& e) {
        if (!inspect) throw;
        review.note(e.what());
        review.allowed=false;
    }
    if (inspect) {
        reportIssues(p,review);
        validate();
        if (review.allowed) session.reviewed=std::move(inspected);
        return session.status(p,!review.allowed ? "Incompatible selection. Adjust the selected groups." :
            review.issues.empty() ? "No blocking issues found." : "Review the listed dependencies before applying.");
    }

    describePreset(p,next,forms.parts,true);
    validate();
    if (selective) history.checkpoint(std::move(before));
    pending.reset();
    entry::cancel();
    applyPlayerPreset(next,forms);
    // Absence in a full history snapshot means the original character
    // had no texture or palette form. A partial import uses absence to skip.
    if (move) {
        if (next.headTexture.empty()) npc->SetFaceTexture(nullptr);
        if (!next.hairColor) npc->SetHairColor(nullptr);
    }
    assign(*player,staged);
    const auto applied=presetOwner();
    refresh=menu::PresetTints{applied,std::move(next.tints)};
    setString(p,out,menu::presetStamp,applied.stamp().c_str());
    // A library import can merge external keys. Capture the actual result
    // for redo, keeping the stored look unchanged for later comparisons.
    if (move && !move->fromLibrary()) {
        if (!history.commit(*move)) SKSE::log::warn("Stale appearance history response");
    } else {
        try {history.checkpoint(encode(capturePreset(*player,*npc)));}
        catch (const std::exception& e) {SKSE::log::warn("Post-import checkpoint failed: {}",e.what());}
    }
    session.status(p,"Appearance updated");
} catch (const std::exception& e) {
    p.retVal->SetBoolean(true);
    p.args[1].SetMember("allowed",false);
    setString(p,p.args[1],"message",e.what());
    SKSE::log::warn("Editor tools: {}",e.what());
}

} // namespace orm::plugin
