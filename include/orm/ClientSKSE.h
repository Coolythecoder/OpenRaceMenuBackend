// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <SKSE/SKSE.h>
#include <REX/W32/KERNEL32.h>
#include "orm/Client.h"

namespace orm::api {
// Call on SKSE kPostPostLoad or later. Never load a second copy of a game
// plugin or cache a failed lookup during static initialization.
[[nodiscard]] inline Client connect() noexcept
{
    const auto module = REX::W32::GetModuleHandleW(moduleName);
    if (!module) return {};
    return Client{reinterpret_cast<Query>(REX::W32::GetProcAddress(module, entryPoint))};
}
}  // namespace orm::api
