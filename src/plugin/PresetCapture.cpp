#include "Presets.h"
#include "PlayerTints.h"
#include "State.h"
#include "orm/Skeleton.h"
#include "body/Body.h"

#include <cmath>
#include <limits>
#include <stdexcept>

namespace orm::plugin {
namespace {

std::uint32_t rgb(const RE::Color& color)
{
    return (std::uint32_t{color.red} << 16) | (std::uint32_t{color.green} << 8) | color.blue;
}

std::string rememberForm(Preset& preset, const RE::TESForm& form)
{
    const auto* file = form.GetFile(0);
    if (!file || file->GetFilename().empty() || form.IsDynamicForm() || !file->IsFormInMod(form.GetFormID())) {
        throw std::runtime_error("Appearance form has no stable plugin identifier");
    }
    // GetPartialIndex includes the 12-bit light-plugin index for ESL forms.
    const auto [entry, inserted] = preset.mods.try_emplace(file->GetPartialIndex(), file->GetFilename());
    if (inserted) {
        preset.modNames.push_back(entry->second);
    } else if (entry->second != file->GetFilename()) {
        throw std::runtime_error("Conflicting appearance plugin indices");
    }
    return formIdentifier(entry->second, form.GetFormID());
}

void captureFace(Preset& preset, RE::TESNPC& npc)
{
    const RE::TESNPC::FaceData empty{};
    const auto& face = npc.faceData ? *npc.faceData : empty;
    for (const auto part : face.parts) {
        const bool unset = part == 255 || part == RE::TESNPC::FaceData::kDefault;
        preset.presets.push_back(unset ? -1 : part);
    }
    for (const auto morph : face.morphs) {
        if (!std::isfinite(morph)) {
            throw std::runtime_error("Invalid face morph");
        }
        // Preserve the engine's unset marker in the final (reserved) slot.
        const bool unset = morph == (std::numeric_limits<float>::max)();
        preset.morphs.push_back(unset && preset.morphs.size() != 18 ? 0.0F : morph);
    }

    const bool overlays = npc.HasOverlays();
    auto** const parts = overlays ? npc.GetBaseOverlays() : npc.headParts;
    const auto count = overlays ? npc.GetNumBaseOverlays() : static_cast<std::uint32_t>(npc.numHeadParts);
    if (!parts || !count || count > 256) {
        throw std::runtime_error("Actor head parts are unavailable");
    }
    for (std::uint32_t i = 0; i < count; ++i) {
        auto* part = parts[i];
        if (part && !part->IsExtraPart()) {
            // Preserve the native ordinal even across skipped extra parts.
            preset.parts.push_back({i, part->GetFormID(), rememberForm(preset, *part)});
        }
    }
    if (preset.parts.empty()) {
        throw std::runtime_error("Actor has no primary head parts");
    }
    if (const auto* data = npc.headRelatedData) {
        if (data->hairColor) {
            preset.hairColor = rgb(data->hairColor->color);
        }
        if (data->faceDetails) {
            preset.headTexture = rememberForm(preset, *data->faceDetails);
        }
    }
}

void captureTints(Preset& preset, RE::PlayerCharacter& player)
{
    // The preset index addresses the base mask array, not a per-type slot.
    const auto& masks = playerTints(player).tintMasks;
    for (std::uint32_t i = 0; i < masks.size(); ++i) {
        const auto* mask = masks[i];
        if (!mask) {
            continue;
        }
        if (!(mask->alpha >= 0.0F && mask->alpha <= 1.0F)) {
            throw std::runtime_error("Invalid player tint opacity");
        }
        if (!mask->texture || mask->texture->textureName.empty()) {
            if (mask->alpha > 0.0F) {
                throw std::runtime_error("Active player tint has no texture");
            }
            continue;
        }
        const auto alpha = static_cast<std::uint32_t>(std::lround(mask->alpha * 255.0F));
        preset.tints.push_back({i, (alpha << 24) | rgb(mask->color), mask->texture->textureName.c_str()});
    }
}

void captureNPCTints(Preset& preset, RE::TESNPC& npc)
{
    if (!npc.tintLayers || !npc.race || npc.GetSex() >= RE::SEXES::kTotal) return;
    const auto* face = npc.race->faceRelatedData[npc.GetSex()];
    if (!face || !face->tintMasks) return;
    const auto& assets = *face->tintMasks;
    for (std::uint32_t i=0; i<assets.size(); ++i) {
        const auto* asset = assets[i];
        if (!asset || asset->texture.file.textureName.empty()) continue;
        for (auto* layer : *npc.tintLayers) {
            if (!layer || layer->tintIndex != asset->texture.index) continue;
            const auto value = std::clamp(layer->GetInterpolationValue(),0.0F,1.0F);
            auto alpha = static_cast<std::uint32_t>(std::lround(value*255));
            preset.tints.push_back({i,(alpha<<24)|rgb(layer->tintColor),asset->texture.file.textureName.c_str()});
            break;
        }
    }
}

}  // namespace

Preset capturePreset(RE::Actor& actor, RE::TESNPC& npc)
{
    if (!(npc.weight >= 0.0F && npc.weight <= 100.0F)) {
        throw std::runtime_error("Invalid actor weight");
    }
    Preset preset;
    preset.weight = npc.weight;
    captureFace(preset, npc);
    if (auto* player = RE::PlayerCharacter::GetSingleton(); player == &actor) {
        if (!npc.faceData) throw std::runtime_error("Player face data is unavailable");
        captureTints(preset, *player);
    } else {
        captureNPCTints(preset, npc);
    }
    preset.extra = actorLook(actor);
    skeleton::discard(preset.extra);
    if (preset.extra.hair) {
        preset.hairColor = preset.extra.hair;
        preset.extra.hair.reset();
    }
    preset.extra.body = body::capture(actor.GetFormID());
    preset.bodyRegistrationOrder = true;
    return preset;
}

}  // namespace orm::plugin
