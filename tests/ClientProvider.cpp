// SPDX-License-Identifier: GPL-3.0-or-later
// Offline fixture. Reuse the actual direct export, registry and seven service
// providers with simulated game objects. Only the test executable loads it.
#include "orm/NativeAPI.h"
#include "orm/PaintLibrary.h"
#include "interop/ServicesWire.h"
#include "../src/plugin/DirectAPI.h"
#include <array>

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
    static orm::paints::Library catalog([](std::uint32_t) {return true;});
    if (!catalog.tint(0x1234,1,3,10,"Masks/Eyeliner.dds")) return nullptr;
    const std::array<std::string_view,1> bodyPaint{"Ink;;Body/Ink.dds|Body/Ink_n.dds"};
    if (catalog.record(0x4567,0,bodyPaint,0)!=1) return nullptr;
    services.provide("ORM_PaintCatalog",catalog);
    orm::plugin::publishDirect(services);
    return trace;
}
