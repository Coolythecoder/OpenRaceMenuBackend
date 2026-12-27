#pragma once

#include <cstdint>

namespace orm {

// Versioned, borrowed, in-process ABI. The caller owns the actor, path and
// error buffer. No CRT types, exceptions or heap ownership cross DLLs.
struct PreviewAPI {
    static constexpr std::uint32_t version = 1;
    std::uint32_t size;
    bool (*load)(void* actor, const char* path, char* error, std::uint32_t capacity) noexcept;
    void (*apply)(void* actor) noexcept;
    void (*clear)(void* actor) noexcept;

    using Query = const PreviewAPI* (*)(std::uint32_t requested) noexcept;

    static bool valid(const PreviewAPI* api)
    {
        return api && api->size >= sizeof(PreviewAPI) && api->load && api->apply && api->clear;
    }
};

// The preview actor is owned by the UI, unplaced, with a private dynamic
// NPC. Never allow an in-world actor or an alias of the player's face.
template<class Actor, class Player>
bool isolatedPreview(Actor* actor, Player* player)
{
    auto* base = actor ? actor->GetActorBase() : nullptr;
    if (!base || !player || actor->IsPlayerRef() || actor->GetParentCell() ||
        !actor->IsDynamicForm() || !base->IsDynamicForm()) {
        return false;
    }
    const auto* user = player->GetActorBase();
    return user && base != user && (!base->faceData || base->faceData != user->faceData) &&
        (!base->headParts || base->headParts != user->headParts) &&
        (!base->headRelatedData || base->headRelatedData != user->headRelatedData) &&
        (!base->tintLayers || base->tintLayers != user->tintLayers);
}

}  // namespace orm
