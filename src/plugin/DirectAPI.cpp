// SPDX-License-Identifier: GPL-3.0-or-later
#include "DirectAPI.h"
#include "orm/NativeAPI.h"
#include "orm/Client.h"
#include <array>
#include <atomic>
#include <bit>
#include "../companion/BridgeIdentity.h"

namespace {
std::atomic<orm::Interfaces*> active{};
}

void orm::plugin::publishDirect(Interfaces& services) noexcept
{
    active.store(&services, std::memory_order_release);
}

extern "C" __declspec(dllexport) IPluginInterface* ORM_GetInterface_v1(
    const char* name, std::uint32_t version) noexcept
{
    auto* services = active.load(std::memory_order_acquire);
    if (!services || orm::bridge::provider()==orm::bridge::Provider::conflict) return nullptr;
    return services->builtin(name, version);
}

static_assert(std::is_same_v<decltype(&ORM_GetInterface_v1), orm::api::Query>);
