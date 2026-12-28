// SPDX-License-Identifier: GPL-3.0-or-later
// Offline fixture. Reuse the actual direct export, registry and six service
// providers with simulated game objects. Only the test executable loads it.
#include "orm/NativeAPI.h"
#include "interop/ServicesWire.h"
#include "../src/plugin/DirectAPI.h"

extern "C" __declspec(dllimport) bool bodyExchange(std::uint32_t,void*,std::uint32_t);
extern "C" __declspec(dllimport) ServicesTrace* servicesProbe(InterfaceExchangeMessage*);

extern "C" __declspec(dllexport) ServicesTrace* publishForTest()
{
    static orm::Interfaces services;
    InterfaceExchangeMessage body, more;
    auto* trace = servicesProbe(&more);
    if (!trace || !more.interfaceMap ||
        !bodyExchange(static_cast<std::uint32_t>(InterfaceExchangeMessage::kMessage_ExchangeInterface),
            &body,sizeof(body)) ||
        !body.interfaceMap) return nullptr;
    for (const char* name : {"BodyMorph","ActorUpdateManager","Command","FormTag","FaceMorph","Preset"}) {
        auto* api = body.interfaceMap->QueryInterface(name);
        if (!api) api = more.interfaceMap->QueryInterface(name);
        if (!api) return nullptr;
        services.provide(name,*api);
    }
    orm::plugin::publishDirect(services);
    return trace;
}
