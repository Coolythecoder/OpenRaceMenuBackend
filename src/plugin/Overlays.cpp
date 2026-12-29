#include "StateQueries.h"
#include "OverlayScene.h"
#include "orm/OverlayProvider.h"
#include "orm/Preview.h"
#include "Configuration.h"
#include "Items.h"
#include "MenuEvents.h"
#include "Resources.h"
#include "orm/MenuData.h"
#include "orm/MenuLabels.h"
#include "orm/PaintLibrary.h"
#include "GameQueue.h"

#include <chrono>
#include <format>
#include <mutex>

namespace orm::plugin::visuals {
const Settings& settings() {return config().overlays;}

namespace {
using Tag = RE::StaticFunctionTag*;
using Str = RE::BSFixedString;
std::mutex paintMutex;
PaintCatalog paints;

bool requestPaints(std::uint32_t ticket)
{
    if (!isGameThread() || !gameActive()) return false;
    auto* ui=RE::UI::GetSingleton();
    auto* events=SKSE::GetModCallbackEventSource();
    if (!events || !ui || ui->IsMenuOpen(RE::RaceSexMenu::MENU_NAME) ||
        ui->IsMenuOpen(RE::MainMenu::MENU_NAME)) return false;
    using Clock=std::chrono::steady_clock;
    static Clock::time_point next{};
    static std::uint32_t last{};
    const auto now=Clock::now();
    if (last==ticket && now<next) return false;
    last=ticket;
    next=now+std::chrono::seconds(2);
    collectMakeup();
    const SKSE::ModCallbackEvent event{"ORM_RequestPaints","",static_cast<float>(ticket),nullptr};
    events->SendEvent(&event);
    return true;
}

orm::paints::Library library(requestPaints);

void recordPaints(Tag,RE::TESQuest* source,std::uint32_t region,std::vector<Str> rows,std::uint32_t ticket)
try {
    if (!source || source->IsDeleted() || rows.size()>128) return;
    std::vector<std::string_view> batch;
    batch.reserve(rows.size());
    for (const auto& row:rows) if (!row.empty()) batch.emplace_back(row.c_str());
    library.record(source->GetFormID(),region,batch,ticket);
} catch (...) {SKSE::log::warn("Unable to catalog a paint batch");}

std::vector<Str> paintPage(Tag,std::uint32_t kind,std::uint32_t offset)
try {
    std::vector<Str> result;
    for (const auto& row:library.page(kind,offset)) result.emplace_back(row.c_str());
    return result;
} catch (...) {return {};}

std::vector<Str> menuLabels(Tag,std::vector<Str> rows,bool category)
{
    for (auto& row: rows) {
        if (row.empty()) continue;
        const std::string_view text = row.c_str();
        // The UI asks for a hair tint using this exact stock paint row.
        if (!category && text.starts_with(menu::Warpaints::labelPrefix)) continue;
        if (text.contains('$')) row = menu::displayRow(text,category,translatedLabel).c_str();
    }
    return rows;
}

std::vector<Str> registerPaints(Tag,std::uint32_t region,std::vector<Str> rows)
{
    std::vector<Str> result;
    {
        std::scoped_lock lock(paintMutex);
        for (const auto& row : rows) {
            if (auto item = paints.registerRow(region,row.c_str())) result.emplace_back(item->c_str());
        }
    }
    return menuLabels(nullptr,std::move(result),false);
}

// Standalone OpenRaceMenu brackets a preview with EraseOverlays(false)
// after detaching the model and AddOverlays(false) once the model is ready.
bool previewOverlay(Ref ref,orm::overlays::PreviewAction action) noexcept
try {
    const auto id=ref->GetFormID();
    const bool clearing=action==orm::overlays::PreviewAction::clear;
    const bool tracked=transientPreview(id);
    if (!id || ref->IsDeleted() || (!tracked && !clearing)) return tracked;
    if (!isGameThread()) {
        // A tracked worker-side release stays transient until the next
        // game-thread clear or deletion. The first erase can precede Load.
        if (tracked || !ref->IsDynamicForm() || !ref->IsActor() || hasStoredAppearance(id)) return tracked;
        postGame([handle=ref->GetHandle(),id,world=stateGeneration()] {
            if (world!=stateGeneration() || transientPreview(id) || hasStoredAppearance(id)) return;
            auto current=handle.get();
            if (current && !current->IsDeleted() && current->GetFormID()==id)
                overlays().EraseOverlays(current.get(),false);
        });
        return true;
    }
    auto* actor=ref->As<RE::Actor>();
    if (!isolatedPreview(actor,RE::PlayerCharacter::GetSingleton()) || actor->GetActorBase()->IsDeleted())
        return tracked;
    // Before the first load there is no registration to erase. Writing an
    // explicit "off" here would create two persistent rows even on failure.
    if (!tracked) return !actor->Get3D1(false) && !actor->Get3D1(true) && !hasStoredAppearance(id);
    if (clearing) forget(id);
    else refresh(*actor);
    return true;
} catch (...) {
    SKSE::log::error("Failed to update isolated preview overlays");
    return true;
}

orm::overlays::Provider api({settings,
    [](Ref ref) {
        using State=orm::overlays::Membership;
        auto* actor=ref ? ref->As<RE::Actor>() : nullptr;
        if (!actor || !actor->GetFormID() || actor->IsDeleted()) return State::missing;
        if (actor->IsPlayerRef()) return State::player;
        return storedAppearance().overlays(subject(*actor)) ? State::member : State::absent;
    },
    [](Ref ref,bool enabled,bool immediate) {
        if (auto* actor=ref->As<RE::Actor>()) {
            setOverlayMembership(actor->GetFormID(),enabled);
            schedule(actor,immediate);
        }
    },
    [](Ref ref) {
        if (ref->GetFormID() && ref->IsActor()) setOverlayMembership(ref->GetFormID(),false);
    },
    layers::resetMembership,layers::reset,layers::single,layers::batch,layers::build,
    [](Armor item) {return static_cast<unsigned>(item->GetSlotMask().underlying());},
    [](Addon part) {return static_cast<unsigned>(part->GetSlotMask().underlying());},
    [](const char* key) {SKSE::log::warn("Overlay callback {} failed",key);},
    previewOverlay
});
}  // namespace

std::string blankTexture() {return api.blankTexture();}
IPluginInterface& paintLibrary() {return library;}

void collectMakeup()
try {
    // Read the winning race records once per world. Skin tone is a base
    // material, not a makeup option. Never install or mutate a tint here.
    if (!isGameThread()) return;
    static std::optional<std::uint64_t> collected;
    const auto world=stateGeneration();
    auto* data=RE::TESDataHandler::GetSingleton();
    if (!data || collected==world) return;
    std::size_t count=0;
    for (auto* race:data->GetFormArray<RE::TESRace>()) {
        if (!race || race->IsDeleted() || !race->GetPlayable()) continue;
        for (unsigned sex=0;sex<2;++sex) {
            const auto* face=race->faceRelatedData[sex];
            if (!face || !face->tintMasks) continue;
            for (const auto* mask:*face->tintMasks) {
                if (!mask || mask->texture.file.textureName.empty()) continue;
                const auto& layer=mask->texture;
                if (library.tint(race->GetFormID(),sex,layer.skinTone.underlying(),layer.index,
                                 layer.file.textureName.c_str())) ++count;
            }
        }
    }
    collected=world;
    SKSE::log::info("Paint catalog collected {} race tint registrations",count);
} catch (...) {SKSE::log::warn("Unable to finish the makeup catalog");}
IOverlayInterface& overlays() {return api;}
bool hasInstallers() {return api.hasInstallers();}

void resetPaintCatalog()
{
    std::scoped_lock lock(paintMutex);
    paints = {};
}

void installed(Ref ref,RE::NiAVObject* object,const std::function<bool()>& current)
{
    api.installed(ref,object,current);
}

void initialize()
{
    SKSE::log::info("Overlays body {}, hands {}, feet {}, face {}",settings().count(0,false),
        settings().count(1,false),settings().count(2,false),settings().count(3,false));
}

bool registerScaleform(RE::GFxMovieView* movie, RE::GFxValue* root)
{
    if (!movie || !root || !root->IsObject()) return true;
    constexpr const char* region[]{"body","hand","feet","face"};
    root->SetMember("bEnableOverlays",settings().enabled);
    for (unsigned i = 0; i < 4; ++i) {
        RE::GFxValue counts;
        movie->CreateObject(&counts);
        counts.SetMember("iNumOverlays",static_cast<double>(settings().configured(i,false)));
        counts.SetMember("iSpellOverlays",static_cast<double>(settings().configured(i,true)));
        root->SetMember(region[i],counts);
    }
    root->SetMember("bPlayerOnly",settings().playerOnly);
    return items::registerMenu(movie,root);
}

void publish(RE::Actor& actor)
{
    constexpr const char* names[]{"RSM_AddBodyTints","RSM_AddHandTints","RSM_AddFeetTints","RSM_AddFaceTints"};
    const auto data=storedAppearance().materialsFor(subject(actor),Kind::node);
    for (unsigned i = 0; i < 4; ++i) {
        std::vector<std::string> rows;
        // Read the base material on the game thread, never from the movie.
        // The optional fifth field leaves the original four columns intact.
        std::string diffuse;
        if (settings().count(i,false)) {
            if (const auto paths=layers::skinTextures(&actor,false,static_cast<int>(i));
                paths && (*paths)[0].size()<=1024 && !(*paths)[0].contains(";;"))
                diffuse=(*paths)[0];
        }
        for (unsigned j = 0; j < settings().count(i,false); ++j) {
            const auto p = paint(data,{i,j,false});
            rows.push_back(std::format("{};;{};;{};;{}",256+i,p.color,p.texture,p.glow));
            if (!diffuse.empty()) rows.back().append(";;").append(diffuse);
        }
        sendMenu(names[i],std::move(rows));
    }
}

bool change(RE::Actor& actor, std::string_view event, std::string_view text, float value)
{
    const auto address = menu::tintSlot(value);
    if (!address || address->type < 256 || address->index >= settings().count(address->type - 256,false)) return false;
    const Overlay slot{address->type - 256,address->index,false};
    bool changed{};
    edit(subject(actor),[&](auto& data) {
        auto p = paint(data,slot);
        if (event == "RSM_OverlayTextureChange") {
            std::scoped_lock lock(paintMutex);
            // A catalog-only paint may not have arrived via the ordinary
            // menu callback. Remember its extra channels for Cancel/removal.
            if (text.contains('|') && !paints.registerRow(slot.region,std::string("API;;").append(text))) return;
            changed = paints.select(data,slot,text);
            return;
        } else {
            auto color = menu::color(text);
            if (!color) return;
            if (event == "RSM_OverlayGlowColorChange") p.glow = *color;
            else if (event == "RSM_OverlayColorChange") p.color = *color;
            else return;
        }
        changed = setPaint(data,slot,p);
    });
    if (changed) schedule(&actor,true);
    return changed;
}

bool registerScripts(RE::BSScript::IVirtualMachine* vm)
{
    vm->RegisterFunction("ORMRequestPaints", "CharGen", +[](Tag) {return library.Request();});
    vm->RegisterFunction("ORMPaintRevision", "CharGen", +[](Tag) {return library.Revision();});
    vm->RegisterFunction("ORMGetPaints", "CharGen", paintPage);
    vm->RegisterFunction("ORMRecordPaints", "CharGen", recordPaints);
    vm->RegisterFunction("ORMPaintRows", "CharGen", registerPaints);
    vm->RegisterFunction("ORMMenuLabels", "CharGen", menuLabels);
    vm->RegisterFunction("GetNumBodyOverlays", "NiOverride", +[](Tag) {return settings().configured(0,false);});
    vm->RegisterFunction("GetNumHandOverlays", "NiOverride", +[](Tag) {return settings().configured(1,false);});
    vm->RegisterFunction("GetNumFeetOverlays", "NiOverride", +[](Tag) {return settings().configured(2,false);});
    vm->RegisterFunction("GetNumFaceOverlays", "NiOverride", +[](Tag) {return settings().configured(3,false);});
    vm->RegisterFunction("GetNumSpellBodyOverlays", "NiOverride", +[](Tag) {return settings().configured(0,true);});
    vm->RegisterFunction("GetNumSpellHandOverlays", "NiOverride", +[](Tag) {return settings().configured(1,true);});
    vm->RegisterFunction("GetNumSpellFeetOverlays", "NiOverride", +[](Tag) {return settings().configured(2,true);});
    vm->RegisterFunction("GetNumSpellFaceOverlays", "NiOverride", +[](Tag) {return settings().configured(3,true);});
    vm->RegisterFunction("AddOverlays", "NiOverride", +[](Tag,Ref ref) {api.AddOverlays(ref,false);});
    vm->RegisterFunction("HasOverlays", "NiOverride", +[](Tag,Ref ref) {return api.HasOverlays(ref);});
    vm->RegisterFunction("RemoveOverlays", "NiOverride", +[](Tag,Ref ref) {api.RemoveOverlays(ref,false);});
    vm->RegisterFunction("RevertOverlays", "NiOverride", +[](Tag,Ref ref) {api.RevertOverlays(ref,false,false);});
    vm->RegisterFunction("RevertOverlay", "NiOverride", +[](Tag,Ref ref,Str name,skee_u32 a,skee_u32 b) {
        api.RevertOverlay(ref,name.c_str(),a,b,false,false);
    });
    vm->RegisterFunction("RevertHeadOverlays", "NiOverride", +[](Tag,Ref ref) {api.RevertHeadOverlays(ref,false,false);});
    vm->RegisterFunction("RevertHeadOverlay", "NiOverride", +[](Tag,Ref ref,Str name,skee_u32 a,skee_u32 b) {
        api.RevertHeadOverlay(ref,name.c_str(),a,b,false,false);
    });
    return true;
}

}  // namespace orm::plugin::visuals
