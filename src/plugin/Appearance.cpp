#include "Appearance.h"
#include "Configuration.h"
#include "FaceRuntime.h"
#include <SKSE/SKSE.h>
#include "orm/Characters.h"

#include <algorithm>
#include <stdexcept>

namespace orm::plugin {
namespace {

template <class T>
T* resolve(const FormKey& key,face::PresetUse use)
{
    T* form{};
    if (!key.editorId.empty()) {
        form = RE::TESForm::LookupByEditorID<T>(key.editorId);
    } else {
        auto* data = RE::TESDataHandler::GetSingleton();
        if (!data) throw std::runtime_error("Appearance plugin list unavailable");
        const auto* file = data->LookupModByName(key.plugin);
        if (!file || file->GetCompileIndex() == 0xFF) {
            if (use==face::PresetUse::browser) {
                SKSE::log::warn("Preset dependency unavailable: {}",formIdentifier(key.plugin,key.localId));
                return nullptr;
            }
            throw std::runtime_error("Missing appearance plugin " + key.plugin);
        }
        const auto id = runtimeFormId(key.localId, file->GetPartialIndex());
        form = RE::TESForm::LookupByID<T>(id);
    }
    if (!form || form->IsDeleted() || form->IsDynamicForm()) {
        throw std::runtime_error("Missing or invalid appearance form " +
            (key.editorId.empty() ? formIdentifier(key.plugin, key.localId) : key.editorId));
    }
    return form;
}

using HeadPart=RE::BGSHeadPart;
static_assert(face::primaryTypes==static_cast<unsigned>(HeadPart::HeadPartType::kTotal));
static_assert(face::faceType==static_cast<unsigned>(HeadPart::HeadPartType::kFace));

std::span<HeadPart* const> raceParts(const Target& target)
{
    if (!target.race || target.race->IsDeleted() || target.sex>=RE::SEXES::kTotal)
        throw std::invalid_argument("Missing head part target");
    const auto* details=target.race->faceRelatedData[target.sex];
    if (!details || !details->headParts) return {};
    const auto& list=*details->headParts;
    if (list.size() && !list.data()) throw std::invalid_argument("Missing race head parts");
    return {list.data(),list.size()};
}

template<class BeginEdit>
void changeParts(RE::TESNPC& npc,const Appearance& forms,BeginEdit beginEdit)
{
    if (forms.parts.empty()) return beginEdit();
    if (!forms.target) {
        // Editor entry restores individual changed IDs, never a full preset.
        beginEdit();
        for (auto* part:forms.parts) npc.ChangeHeadPart(part);
        return;
    }
    const auto& target=*forms.target;
    if (npc.race!=target.race || npc.GetSex()!=target.sex)
        throw std::runtime_error("Preset head context changed");
    const auto defaults=raceParts(target);
    const bool overlays=npc.HasOverlays();
    auto** parts=overlays ? npc.GetBaseOverlays() : npc.headParts;
    const auto count=overlays ? npc.GetNumBaseOverlays() : static_cast<std::uint32_t>(npc.numHeadParts);
    if (count>face::maxHeadParts || (count && !parts))
        throw std::runtime_error("Invalid current head parts");
    // Never reallocate or free Skyrim's own arrays. The only direct edit is a
    // bounded compaction of the target's original, private NPC list.
    if (parts && !overlays) {
        const auto* player=RE::PlayerCharacter::GetSingleton();
        const auto* user=player ? player->GetActorBase() : nullptr;
        if (parts==defaults.data() ||
            (npc.faceNPC && npc.faceNPC!=&npc && parts==npc.faceNPC->headParts) ||
            (user && user!=&npc && parts==user->headParts))
            throw std::runtime_error("Preset target shares head part storage");
    }
    const auto plan=face::planHeadParts<HeadPart>({parts,count},defaults,forms.parts,forms.replaceHead,!overlays);
    if (plan.partial)
        SKSE::log::warn("Kept ambiguous or overlay-owned head parts on {:08X}",npc.GetFormID());
    beginEdit();
    if (!overlays) plan.trim({parts,count},npc.numHeadParts);
    for (auto* part:plan.changes) npc.ChangeHeadPart(part);
}

}  // namespace

RE::BGSHeadPart* previewPart(const FormKey& key)
{
    return resolve<RE::BGSHeadPart>(key,face::PresetUse::browser);
}

Appearance resolveAppearance(Preset& preset, std::optional<Target> target,face::PresetUse use)
{
    Appearance result;
    result.target=target;
    const auto skipped=characters::prepareBody(preset,[](std::string_view name) {
        auto* data=RE::TESDataHandler::GetSingleton();
        if (!data) throw std::runtime_error("Body morph plugin list unavailable");
        return data->LookupLoadedModByName(name) || data->LookupLoadedLightModByName(name);
    });
    if (skipped) SKSE::log::info("Skipped {} preset body values from inactive plugins",skipped);
    for (const auto& saved : preset.parts) {
        auto* part = resolve<RE::BGSHeadPart>(formKey(saved, preset),use);
        if (!part) continue;
        if (part->IsExtraPart() || *part->type >= RE::BGSHeadPart::HeadPartType::kTotal) {
            throw std::runtime_error("Invalid primary head part");
        }
        if (target) {
            using Flag = RE::BGSHeadPart::Flag;
            const auto sexFlag = target->sex == 0 ? Flag::kMale : Flag::kFemale;
            const bool sex=!part->flags.any(Flag::kMale,Flag::kFemale) || part->flags.any(sexFlag);
            const bool race=!part->validRaces || part->validRaces->HasForm(target->race);
            const auto& options=config().face;
            if (!face::partAllowed(part->flags.any(Flag::kPlayable),sex,race,
                options.allowAnyGenderPart,options.allowAnyRacePart)) {
                throw std::runtime_error("Head part incompatible with selected race or sex: " +
                    std::string(part->formEditorID.c_str()));
            }
        }
        result.parts.push_back(part);
    }
    if (!preset.headTexture.empty()) {
        result.texture = resolve<RE::BGSTextureSet>(formKey({0, 0, preset.headTexture}, preset),use);
    }
    result.replaceHead=face::replaceWholeHead<HeadPart>(preset,result.parts,
        !preset.headTexture.empty() && !result.texture,use,sculptHostName);
    if (target && !result.parts.empty())
        (void)face::planHeadParts<HeadPart>({},raceParts(*target),result.parts,result.replaceHead,false);
    return result;
}

RE::BGSColorForm* closestHairColor(RE::TESNPC& npc, std::uint32_t rgb, RE::TESRace* target)
{
    // Vanilla stores a reference to a palette form. Editing that form would
    // also recolor every other character that references it.
    RE::BGSColorForm* best = nullptr;
    auto distance = UINT32_MAX;
    const auto consider = [&](RE::BGSColorForm* color) {
        if (!color || color->IsDeleted()) {
            return;
        }
        const auto& c = color->color;
        const auto delta = colorDistance(rgb, (std::uint32_t{c.red} << 16) |
            (std::uint32_t{c.green} << 8) | c.blue);
        if (delta < distance) {
            distance = delta;
            best = color;
        }
    };
    if (!target) target=npc.race;
    if (target==npc.race && npc.headRelatedData) {
        consider(npc.headRelatedData->hairColor);
    }
    if (const auto* face = target->faceRelatedData[npc.GetSex()]) {
        consider(face->defaultHairColor);
        if (face->availableHairColors) {
            for (auto* color : *face->availableHairColors) {
                consider(color);
            }
        }
    }
    if (!best) {
        throw std::runtime_error("This race has no native hair palette");
    }
    if (distance != 0) {
        SKSE::log::info("Mapped custom hair RGB {:06X} to the nearest native color", rgb);
    }
    return best;
}

void applyFace(RE::TESNPC& npc, const Preset& preset, const Appearance& forms,
    const std::function<void()>& beforeWrite)
{
    auto* hair = forms.hair;
    if (!hair && preset.hairColor) hair=closestHairColor(npc,*preset.hairColor);

    changeParts(npc,forms,[&] {
        if (beforeWrite) beforeWrite();
        if (!npc.faceData && (!preset.presets.empty() || !preset.morphs.empty()))
            throw std::runtime_error("Native face data is unavailable");
    });
    if (forms.texture) {
        npc.SetFaceTexture(forms.texture);
    }
    if (hair) {
        npc.SetHairColor(hair);
    }
    if (preset.weight) {
        npc.weight = *preset.weight;
    }
    if (npc.faceData) {
        std::ranges::copy(preset.presets, npc.faceData->parts);
        std::ranges::copy(preset.morphs, npc.faceData->morphs);
    }
}

}  // namespace orm::plugin
