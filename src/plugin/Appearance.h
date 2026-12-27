#pragma once

#include "orm/Preset.h"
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
};

Appearance resolveAppearance(Preset& preset, std::optional<Target> target);
RE::BGSColorForm* closestHairColor(RE::TESNPC& npc, std::uint32_t rgb, RE::TESRace* target = nullptr);
void applyFace(RE::TESNPC& npc, const Preset& preset, const Appearance& forms,
    const std::function<void()>& beforeWrite = {});

}  // namespace orm::plugin
