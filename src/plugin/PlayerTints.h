// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <RE/Skyrim.h>
#include <cstddef>

namespace orm::plugin {

// The desktop versioned accessor only accounts for SE/AE changes. VR has
// its own player block, including both the saved masks and their preview.
inline auto& playerTints(RE::PlayerCharacter& player) noexcept
{
#ifdef ORM_SKYRIM_VR
    static_assert(REL::Module::IsVR());
    using Layout = RE::PlayerCharacter::VR_PLAYER_RUNTIME_DATA;
    static_assert(offsetof(Layout, tintMasks) == 0x1208 - 0x3F0);
    static_assert(offsetof(Layout, overlayTintMasks) == 0x1220 - 0x3F0);
    return *player.GetVRPlayerRuntimeData();
#else
    return player.GetPlayerRuntimeData();
#endif
}

}  // namespace orm::plugin
