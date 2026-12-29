#include "GameQueue.h"
#include "CharacterService.h"
#include "EditorEntry.h"
#include "Configuration.h"
#include "Appearance.h"
#include "HeadCapture.h"
#include "Presets.h"
#include "Resources.h"
#include "Visuals.h"
#include "orm/Characters.h"
#include "orm/HeadFiles.h"
#include "orm/PresetFiles.h"

#include <REX/W32/KERNEL32.h>
#include <algorithm>
#include <cmath>
#include <format>
#include <memory>
#include <mutex>

namespace orm::plugin::character {
namespace {
using characters::File;
using characters::Flags;
using Tag = RE::StaticFunctionTag;
using Name = RE::BSFixedString;
using Actor = RE::Actor;
using NPC = RE::TESNPC;
constexpr auto all = IPresetInterface::kPresetApplyAll;
constexpr auto exported = "SKSE/Plugins/CharGen/Exported/";
constexpr auto presets = "SKSE/Plugins/CharGen/Presets/";
constexpr auto textures = "Textures/CharGen/Exported/";
constexpr auto meshes = "Meshes/CharGen/Exported/";

using Mapping=characters::Mapping<NPC::FaceData>;
using characters::ApplySource;
std::mutex mappingLock;
std::map<Subject,Mapping> mapped;

void reset()
{
    std::scoped_lock lock(mappingLock);
    mapped.clear();
}

void remember(ApplySource source,Subject key,NPC& npc,const AppearanceData& before,const AppearanceData& after,
    const std::optional<NPC::FaceData>& originalFace)
{
    std::scoped_lock lock(mappingLock);
    if (source==ApplySource::direct && !mapped.contains(key)) return;
    auto& info=mapped[key];
    info.record(source,npc.GetFormID(),npc.race ? npc.race->GetFormID() : 0,
        before,after,originalFace,npc.faceData);
    if (!info.base) mapped.erase(key);
}

bool unmap(RE::FormID base)
{
    std::map<Subject,Mapping> removed;
    {
        std::scoped_lock lock(mappingLock);
        for (auto i = mapped.begin(); i != mapped.end();) {
            if (!base || i->second.base == base) removed.insert(mapped.extract(i++));
            else ++i;
        }
    }
    // A mod may have changed one of these fields since the load. Restore
    // only the parts still controlled by this mapping.
    for (const auto& [key,info] : removed) {
        edit(key,[&](AppearanceData& data) {
            info.colors.restore(data);
        });
        requestRefresh(key.id);
    }
    return !removed.empty();
}

bool gameThread()
{
    return isGameThread();
}

std::optional<files::FaceId> faceId(const NPC* npc)
{
    if (!npc || npc->IsDeleted() || npc->IsDynamicForm() || !npc->IsUnique()) return {};
    const auto* file = npc->GetFile(0);
    if (!file || !file->IsFormInMod(npc->GetFormID())) return {};
    const auto id = npc->GetFormID() & (file->IsLight() ? 0xFFFU : 0xFFFFFFU);
    return files::FaceId{std::string(file->GetFilename()),id};
}

bool save(const File& file,Actor& actor,const std::string& headFile = {})
try {
    if (!gameThread() || actor.IsDeleted() || file.binary) return false;
    auto* npc = actor.GetActorBase();
    if (!npc || npc->IsDeleted()) return false;
    auto preset = capturePreset(actor,*npc);
    const auto json = serializePreset(preset,REL::Module::get().version().pack(),skseVersion);
    std::string nif,dds;
    if (!file.tint.empty() || !headFile.empty()) {
        HeadCapture head;
        if (headFile.empty() ? !head.captureTint(actor) : !head.capture(actor)) {
            SKSE::log::warn("CharGen {} unavailable for {:08X} while saving {}",
                headFile.empty() ? "rendered face tint" : "head mesh",actor.GetFormID(),file.slot);
            return false;
        }
        if (!file.tint.empty()) {
            dds = head.faceDDS();
            if (!graphics::validTint(dds)) {
                SKSE::log::warn("CharGen rejected unreadable face tint for {}",file.slot);
                return false;
            }
        }
        if (!headFile.empty()) nif = head.encodeNif(file.tint);
        if (!head.current(actor)) return false;
    }
    if (!files::saveSlot(gameRoot(),file.slot,json,file.tint,dds,headFile,nif)) return false;
    SKSE::log::info("CharGen saved {} for {:08X}",file.slot,actor.GetFormID());
    return true;
} catch (const std::exception& ex) {
    SKSE::log::warn("CharGen could not save {}: {}",file.slot,ex.what());
    return false;
}

std::optional<std::string> readSlotBytes(const std::string& path)
{
    auto bytes=files::readSlot(gameRoot(),path);
    if (!bytes) bytes=resource(path,32*1024*1024);
    return bytes;
}

void setNPCTints(NPC& npc,const std::vector<Tint>& tints)
{
    auto* face = npc.race->faceRelatedData[npc.GetSex()];
    if (!face || !face->tintMasks) return;
    const auto& masks = *face->tintMasks;
    for (const auto& tint : tints) {
        auto* asset = tint.index < masks.size() ? masks[tint.index] : nullptr;
        if (!asset) continue;
        RE::TintMask mask{};
        mask.color.red = static_cast<std::uint8_t>(tint.color>>16);
        mask.color.green = static_cast<std::uint8_t>(tint.color>>8);
        mask.color.blue = static_cast<std::uint8_t>(tint.color);
        mask.color.alpha = 255;
        mask.alpha = float(tint.color>>24)/255;
        if (static_cast<unsigned>(*asset->texture.skinTone) == static_cast<unsigned>(RE::TintMask::Type::kSkinTone)) {
            mask.type = RE::TintMask::Type::kSkinTone;
            mask.texture = &asset->texture.file;
            RE::NiColorA result{};
            npc.SetSkinFromTint(&result,&mask,true);
        }
        if (npc.tintLayers) {
            for (auto* layer : *npc.tintLayers) {
                if (!layer || layer->tintIndex != asset->texture.index) continue;
                layer->tintColor = mask.color;
                layer->interpolationValue = static_cast<std::uint16_t>(std::lround(mask.alpha*100));
                break;
            }
        }
    }
}

bool buildFace(files::FaceInstall& assets)
{
    if (!graphics::validTint(assets.dds)) return false;
    assets.nif = head::forNPC(assets.nif,assets.tintPath,assets.id.local);
    return true;
}

struct Options {
    RE::TESRace* race{};
    RE::BGSColorForm* hair{};
    std::string external;
    ApplySource source{ApplySource::native};
};

bool load(const File& file,Actor& actor,Flags flags,const Options& options = {})
try {
    if (!gameThread() || actor.IsDeleted()) return false;
    auto* npc = actor.GetActorBase();
    const bool player = RE::PlayerCharacter::GetSingleton() == &actor;
    if (!npc || npc->IsDeleted() || !npc->race || npc->race->IsDeleted() || npc->GetSex() >= RE::SEXES::kTotal ||
        (options.race && options.race->IsDeleted()) || (options.hair && options.hair->IsDeleted())) return false;
    if (!player && !npc->IsUnique() && !npc->IsDynamicForm()) {
        SKSE::log::warn("CharGen refused to edit a shared actor base {:08X}",npc->GetFormID());
        return false;
    }
    auto preset=characters::readPreset(file,options.source!=ApplySource::native,[&](const std::string& path) {
        if (path!=file.slot) SKSE::log::info("No valid JSON preset at {}. Trying {}",file.slot,path);
        return readSlotBytes(path);
    });
    if (!preset) return false;
    auto* race = options.race ? options.race : npc->race;
    const auto sex=npc->GetSex();
    auto forms = resolveAppearance(*preset,Target{race,sex});
    if (preset->hairColor)
        forms.hair=options.hair ? options.hair : closestHairColor(*npc,*preset->hairColor,race);
    const auto key = subject(actor);
    const auto before = snapshot(key);
    auto look = characters::select(before,preset->extra,flags);
    look.hair = preset->hairColor;
    std::optional<files::FaceInstall> install;
    if (options.source==ApplySource::external) {
        if (options.external.empty()) return false;
        const auto target = faceId(npc);
        if (!target || player) return false;
        install = files::prepareFace(gameRoot(),*target,options.external,buildFace);
        if (!install) return false;
        look.faceTextures[6] = install->tintPath;
    } else if (!file.tint.empty() && !player) {
        // Staging mods can create or replace the pair after the game's
        // resource index was built. Prefer the same loose root as the slot.
        auto bytes = files::readTint(gameRoot(),file.tint);
        if (!bytes) bytes = resource(file.tint,128*1024*1024);
        if (bytes && graphics::validTint(*bytes)) {
            auto path = file.tint;
            std::ranges::replace(path,'/','\\');
            look.faceTextures[6] = std::move(path);
        } else {
            SKSE::log::warn("Missing or invalid tint {}. Applying the preset's color layers",file.tint);
        }
    }
    const auto staged=characters::prepare(std::move(look),
        player ? characters::Destination::player : characters::Destination::npc);
    checkAssignment(actor,staged);
    using Races=characters::ActorRaces<RE::TESRace>;
    const auto races=[&]() -> Races {
        return {npc->race,!player && options.race ? actor.GetRace() : npc->race};
    };
    const auto original=races();
    if (!original.active || original.active->IsDeleted()) return false;
    const bool switching=!original.matches(race);
    // Switching can replace faceData. Reserve possible NPC storage now,
    // before publishing files, without attaching a blank face on failure.
    const bool needsFace=!preset->morphs.empty() || !preset->presets.empty();
    std::unique_ptr<NPC::FaceData,decltype(&RE::free)> spare(nullptr,&RE::free);
    if (!player && needsFace && (!npc->faceData || switching)) {
        spare.reset(RE::calloc<NPC::FaceData>(1));
        if (!spare) return false;
        std::ranges::fill(spare->parts,NPC::FaceData::kDefault);
    }
    const RE::NiPointer<Actor> held{&actor};
    const auto generation=stateGeneration();
    const auto base=npc->GetFormID();
    const auto sameActor=[&] {
        return generation==stateGeneration() && !actor.IsDeleted() && actor.GetActorBase()==npc &&
            !npc->IsDeleted() && npc->GetFormID()==base && npc->GetSex()==sex && subject(actor)==key &&
            (!player || RE::PlayerCharacter::GetSingleton()==&actor);
    };
    const auto ready=[&] {
        return sameActor() && races().matches(race) && !race->IsDeleted() &&
            (!forms.hair || !forms.hair->IsDeleted()) && (!forms.texture || !forms.texture->IsDeleted()) &&
            (!needsFace || npc->faceData || spare);
    };
    characters::RaceSelection selection(original,race,
        [&] {return sameActor() ? races() : Races{};},
        [&](RE::TESRace* selected) {
            if (!selected->IsDeleted()) actor.SwitchRace(selected,player);
        });
    const auto activate=[&] {
        if (!sameActor() || race->IsDeleted()) return false;
        if (player) entry::cancel();
        if (!selection.activate()) {
            if (sameActor()) {
                const auto current=races();
                SKSE::log::warn("CharGen race not ready for {:08X}: base {:08X}, active {:08X}, requested {:08X}",
                    key.id,current.base ? current.base->GetFormID() : 0,
                    current.active ? current.active->GetFormID() : 0,race->GetFormID());
            }
            return false;
        }
        return ready();
    };
    const auto commit=[&] {
        if (!ready()) return false;
        if (switching) checkAssignment(actor,staged);
        const auto originalFace=npc->faceData ? std::optional{*npc->faceData} : std::nullopt;
        const auto beforeWrite=[&] {
            if (!ready()) throw std::runtime_error("Character changed during face preparation");
            selection.beginEdit();
            if (needsFace && !npc->faceData) npc->faceData=spare.release();
        };
        if (player) {
            applyPlayerPreset(*preset,forms,beforeWrite);
        } else {
            applyFace(*npc,*preset,forms,beforeWrite);
            if (!ready()) return false;
            setNPCTints(*npc,preset->tints);
            npc->AddChange(NPC::ChangeFlags::kFace);
        }
        if (!ready()) return false;
        // Only this actor receives the exact RGB, never its shared palette.
        assign(actor,staged);
        if (!sameActor() || !races().matches(race)) return false;
        if (options.source==ApplySource::external) forget(key.id);
        else remember(options.source,key,*npc,before,staged.look,originalFace);
        return true;
    };
    // Switching needs both files. Keep their rollback copies until the
    // rebuilt actor, head parts, tints and assignment have all succeeded.
    if (install ? !files::installFace(gameRoot(),*install,activate,commit) : (!activate() || !commit())) {
        SKSE::log::warn("CharGen could not activate {} for {:08X}. External FaceGen requested {}",
            file.slot,key.id,install.has_value());
        return false;
    }
    if (!player && !file.tint.empty() && staged.look.faceTextures.contains(6))
        visuals::invalidateFaceTint(key.id);
    actor.DoReset3D(true);
    if (player) {
        auto* current = RE::PlayerCharacter::GetSingleton();
        current->UpdateHairColor();
        current->UpdateSkinColor();
    }
    requestRefresh(key.id);
    SKSE::log::info("CharGen applied {} to {:08X} (flags {})",file.slot,key.id,static_cast<unsigned>(flags));
    return true;
} catch (const std::exception& ex) {
    SKSE::log::warn("CharGen could not apply {}: {}",file.slot,ex.what());
    return false;
}

std::optional<File> scriptFile(Name name,bool preset,bool tint = false)
{
    const std::string leaf(name.c_str());
    if (leaf.empty() || leaf.size() > 240 || (!preset && !files::component(leaf))) return {};
    return File::parse((preset ? presets : exported)+leaf+".jslot",tint ? textures+leaf+".dds" : "");
}

enum class Export {slot, character, external, head};

void exportPlayer(Name name,Export mode)
try {
    auto* actor = RE::PlayerCharacter::GetSingleton();
    if (!actor || !gameThread()) return;
    if (mode==Export::head && !config().headExport) return;
    auto file = scriptFile(name,false,mode == Export::character || mode == Export::external);
    if (!file) return;
    if (mode == Export::head) {
        HeadCapture head;
        if (!head.capture(*actor) || !head.exportFiles(*actor,std::string("SKSE/Plugins/CharGen/")+name.c_str()))
            SKSE::log::warn("CharGen could not export a head mesh");
        return;
    }
    if (!config().headExport) file->tint.clear();
    const auto headFile = config().headExport && mode == Export::external ? meshes+std::string(name.c_str())+".nif" : "";
    if (!save(*file,*actor,headFile)) SKSE::log::warn("CharGen export failed for {}",file->slot);
} catch (const std::exception& ex) {
    SKSE::log::warn("CharGen export error: {}",ex.what());
}

void saveCharacter(Tag*,Name name) {exportPlayer(name,Export::character);}
void saveExternal(Tag*,Name name) {exportPlayer(name,Export::external);}
void exportHead(Tag*,Name name) {exportPlayer(name,Export::head);}
void exportSlot(Tag*,Name name) {exportPlayer(name,Export::slot);}

void saveCharacterPreset(Tag*,Actor* actor,Name name)
{
    auto file = scriptFile(name,true);
    if (!actor || !file || !save(*file,*actor)) SKSE::log::warn("CharGen could not save the actor preset");
}

bool loadCharacter(Tag*,Actor* actor,RE::TESRace* race,Name name,std::int32_t flags)
{
    auto file = scriptFile(name,false,true);
    return file && actor && race && load(*file,*actor,static_cast<Flags>(flags & all),{race,nullptr,{},ApplySource::character});
}
bool loadExternal(Tag*,Actor* actor,RE::TESRace* race,Name name,std::int32_t flags)
{
    auto file = scriptFile(name,false);
    return file && actor && race && load(*file,*actor,static_cast<Flags>(flags & all),{race,nullptr,name.c_str(),ApplySource::external});
}
bool loadCharacterPreset(Tag*,Actor* actor,Name name,RE::BGSColorForm* hair,std::int32_t flags)
{
    auto file = scriptFile(name,true);
    return file && actor && load(*file,*actor,static_cast<Flags>(flags & all),{nullptr,hair,{},ApplySource::direct});
}

void removeCharacter(Tag*,Name name) {files::removeExport(gameRoot(),name.c_str());}
std::int32_t removeFace(Tag*,NPC* npc)
{
    auto id = faceId(npc);
    return characters::faceRemovalResult(npc!=nullptr,id ? files::removeFace(gameRoot(),*id) : 0);
}

bool clearPreset(Tag*,NPC* npc) {return npc && npc->GetFormID() && unmap(npc->GetFormID());}
void clearPresets(Tag*) {unmap(0);}
bool externalEnabled(Tag*) {return backendEnabled && config().face.externalHeads;}

}  // namespace

void restoreMappedFace(RE::Actor& actor)
{
    if (!config().preprocessHeads() || actor.IsPlayerRef()) return;
    auto* npc=actor.GetActorBase();
    if (!npc || (!npc->IsUnique() && !npc->IsDynamicForm())) return;
    if (actor.IsDeleted() || npc->IsDeleted() || !npc->race) return;
    std::optional<NPC::FaceData> restore;
    {
        std::scoped_lock lock(mappingLock);
        const auto it=mapped.find(subject(actor));
        if (it==mapped.end() || it->second.base!=npc->GetFormID()) return;
        restore=it->second.face.recovery(npc->race->GetFormID(),npc->faceData);
    }
    if (!restore) return;
    if (!npc->faceData) npc->faceData=RE::calloc<NPC::FaceData>(1);
    if (npc->faceData) {
        *npc->faceData=*restore;
        npc->AddChange(NPC::ChangeFlags::kFace);
        actor.DoReset3D(true);
    }
}

void forget(RE::FormID id)
{
    std::scoped_lock lock(mappingLock);
    mapped.erase({id,false});
    mapped.erase({id,true});
}

IPresetInterface& provider()
{
    static characters::Provider api({
        [](const File& f,Actor& a) {return save(f,a);},
        [](const File& f,Actor& a,Flags flags) {return load(f,a,flags);},
        reset,
        loadStandalonePreview
    });
    return api;
}

bool registerScripts(RE::BSScript::IVirtualMachine* vm)
{
    vm->RegisterFunction("SaveCharacter", "CharGen", saveCharacter);
    vm->RegisterFunction("SaveExternalCharacter", "CharGen", saveExternal);
    vm->RegisterFunction("ExportHead", "CharGen", exportHead);
    vm->RegisterFunction("ExportSlot", "CharGen", exportSlot);
    vm->RegisterFunction("SaveCharacterPreset", "CharGen", saveCharacterPreset);
    vm->RegisterFunction("LoadCharacterEx", "CharGen", loadCharacter);
    vm->RegisterFunction("LoadExternalCharacterEx", "CharGen", loadExternal);
    vm->RegisterFunction("LoadCharacterPresetEx", "CharGen", loadCharacterPreset);
    vm->RegisterFunction("DeleteCharacter", "CharGen", removeCharacter);
    vm->RegisterFunction("DeleteFaceGenData", "CharGen", removeFace);
    vm->RegisterFunction("ClearPreset", "CharGen", clearPreset);
    vm->RegisterFunction("ClearPresets", "CharGen", clearPresets);
    vm->RegisterFunction("IsExternalEnabled", "CharGen", externalEnabled);
    return true;
}

}  // namespace orm::plugin::character
