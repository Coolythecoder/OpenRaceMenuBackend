#include "Appearance.h"
#include "GameQueue.h"
#include "Presets.h"
#include "State.h"
#include "orm/PresetFiles.h"
#include "orm/Preview.h"
#include "orm/Characters.h"

#include <cstdio>

namespace orm::plugin {
namespace {

RE::Actor* isolated(void* subject)
{
    auto* actor = static_cast<RE::Actor*>(subject);
    return isolatedPreview(actor, RE::PlayerCharacter::GetSingleton()) ? actor : nullptr;
}

bool load(void* subject, const char* path, char* error, std::uint32_t capacity) noexcept
try {
    if (!isGameThread()) throw std::runtime_error("Preview requires the game thread");
    auto* actor = isolated(subject);
    if (!actor || !path) throw std::runtime_error("Preview target is not isolated");
    auto* npc = actor->GetActorBase();
    if (!npc->race || npc->GetSex() >= RE::SEXES::kTotal) throw std::runtime_error("Missing preview race or sex");
    const auto bytes = readPresetFile(gameRoot(), std::string("Data/") + path);
    if (!bytes) throw std::runtime_error("Could not read preview preset");
    auto preset = parsePreset(*bytes);
    const auto forms = resolveAppearance(preset, Target{npc->race, npc->GetSex()});
    preset.extra.hair=preset.hairColor;
    const auto staged=characters::prepare(std::move(preset.extra),characters::Destination::preview);
    checkAssignment(*actor,staged);
    applyFace(*npc, preset, forms);
    assign(*actor,staged);
    SKSE::log::info("Prepared isolated preview {:08X} for {}", actor->GetFormID(), path);
    return true;
} catch (const std::exception& e) {
    if (error && capacity) std::snprintf(error, capacity, "%s", e.what());
    return false;
} catch (...) {
    return false;
}

void apply(void* subject) noexcept
try {
    if (!isGameThread()) return;
    if (auto* actor = isolated(subject)) refresh(*actor);
} catch (...) {
    SKSE::log::error("Failed to apply isolated preview");
}

void clear(void* subject) noexcept
try {
    if (!isGameThread()) return;
    if (const auto* actor = isolated(subject)) forget(actor->GetFormID());
} catch (...) {
    SKSE::log::error("Failed to clear isolated preview");
}

}  // namespace

extern "C" __declspec(dllexport) const PreviewAPI* ORM_GetPreviewAPI(std::uint32_t version) noexcept
{
    static const PreviewAPI api{sizeof(PreviewAPI), load, apply, clear};
    return backendEnabled && version == PreviewAPI::version ? &api : nullptr;
}

}  // namespace orm::plugin
