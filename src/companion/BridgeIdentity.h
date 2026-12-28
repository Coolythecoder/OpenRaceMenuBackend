// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <atomic>
#include <cstdint>
#ifdef ORM_SKYRIM_VR
#include "orm/VRPreflight.h"
#ifdef ORM_FILENAME_BRIDGE
#error The VR build supports only the standard OpenRaceMenuNative bridge.
#endif
#else
#include <REX/W32/KERNEL32.h>
#endif

namespace orm::bridge {
// Only the dedicated filename-compatible target exports this record.
// Never call into a foreign skee64.dll to decide which provider owns SKSE.
struct Identity {
    static constexpr std::uint32_t build = (ORM_VERSION_MAJOR << 24) |
        (ORM_VERSION_MINOR << 16) | (ORM_VERSION_PATCH << 4);
#if defined(ORM_SKYRIM_VR)
    static constexpr std::uint32_t target = 1415;
#elif defined(ORM_SKYRIM_1597)
    static constexpr std::uint32_t target = 1597;
#else
    static constexpr std::uint32_t target = 16640;
#endif
    const std::uint32_t version{build};
    const std::uint32_t runtime{target};
    std::atomic<bool> ready{};
};

enum class Provider { standard, filename, conflict };

inline Provider provider() noexcept
{
#ifdef ORM_SKYRIM_VR
    return vr::competingProvider() ? Provider::conflict : Provider::standard;
#else
    const auto module=REX::W32::GetModuleHandleW(L"skee64.dll");
    if (!module) return Provider::standard;
    const auto* identity=static_cast<const Identity*>(REX::W32::GetProcAddress(module,"ORM_FilenameBridge_v1"));
    if (!identity || identity->version!=Identity::build || identity->runtime!=Identity::target ||
        !identity->ready.load(std::memory_order_acquire) ||
        REX::W32::GetModuleHandleW(L"OpenRaceMenuNative.dll")) return Provider::conflict;
    return Provider::filename;
#endif
}
}  // namespace orm::bridge
