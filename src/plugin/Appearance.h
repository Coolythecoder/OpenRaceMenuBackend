#pragma once

#include "orm/PresetParts.h"
#include <RE/Skyrim.h>
#include <functional>

namespace orm::plugin {

struct Target {
    RE::TESRace* race;
    std::uint32_t sex;
};

struct Appearance {
    std::vector<RE::BGSHeadPart*> parts;
    RE::BGSTextureSet* texture{};
    RE::BGSColorForm* hair{};
    std::optional<Target> target;
    bool replaceHead{true};
};

Appearance resolveAppearance(Preset& preset, std::optional<Target> target,
    face::PresetUse use=face::PresetUse::strict);
RE::BGSHeadPart* previewPart(const FormKey& key);
RE::BGSColorForm* closestHairColor(RE::TESNPC& npc, std::uint32_t rgb, RE::TESRace* target = nullptr);
void applyFace(RE::TESNPC& npc, const Preset& preset, const Appearance& forms,
    const std::function<void()>& beforeWrite = {});

}  // namespace orm::plugin
