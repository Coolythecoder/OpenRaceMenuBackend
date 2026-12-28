// SPDX-License-Identifier: GPL-3.0-or-later
// The consumer sees only the SDK, CommonLib and the test's actor tokens.
#include <RE/Skyrim.h>
#include "orm/ClientSKSE.h"
#include "orm/TintMaskInterface.h"
#include "interop/ServicesWire.h"
#include <iostream>

#define REQUIRE(x) do { if (!(x)) { std::cerr << "Failed: " #x << '\n'; return 1; } } while (false)

int wmain(int argc, wchar_t** argv)
{
    using namespace orm;
    REQUIRE(argc == 2);
    REQUIRE(!api::connect() && !api::Client{}.get<IBodyMorphInterface>());
    auto module = REX::W32::LoadLibraryW(argv[1]);
    REQUIRE(module);
    const auto client = api::connect();
    REQUIRE(client && !client.get<IBodyMorphInterface>());
    const auto publish = reinterpret_cast<ServicesTrace* (*)()>(REX::W32::GetProcAddress(module,"publishForTest"));
    REQUIRE(publish);
    const auto trace = publish();
    REQUIRE(trace && trace->npc);
    const auto query = reinterpret_cast<api::Query>(REX::W32::GetProcAddress(module,api::entryPoint));
    REQUIRE(query && !query("BodyMorph",4) && !query("BodyMorph",0) &&
        !query("BodyMorph",6) && !query(nullptr,0) && !query("Unknown",0));
    auto* body = client.get<IBodyMorphInterface>();
    REQUIRE(body && api::connect().get<IBodyMorphInterface>() == body);
    auto* ref = reinterpret_cast<RE::TESObjectREFR*>(0x14);
    body->SetMorph(ref,"Waist","SDK test",.375f);
    REQUIRE(body->GetMorph(ref,"Waist","SDK test") == .375f);
    body->ClearMorph(ref,"Waist","SDK test");
    REQUIRE(!body->HasBodyMorph(ref,"Waist","SDK test"));
    auto* face = client.get<interop::FaceMorphs>();
    REQUIRE(face);
    auto* npc = static_cast<RE::TESNPC*>(trace->npc);
    const interop::FixedString slider{"ExampleCustomSlider"};
    face->SetMorphValue(npc,slider,.25f);
    REQUIRE(face->GetMorphValueByName(npc,slider) == .25f);
    REQUIRE(client.get<IActorUpdateManager>() && client.get<ICommandInterface>() &&
        client.get<IFormTagInterface>() && client.get<IPresetInterface>());
    REQUIRE(!client.get<INiTransformInterface>() && !client.get<IOverrideInterface>() &&
        !client.get<IOverlayInterface>() && !client.get<IAttachmentInterface>() &&
        !client.get<IItemDataInterface>() && !client.get<interop::TintMaskInterface>());
    REQUIRE(!trace->failed);
    std::cout << "Direct client discovered six providers, rejected unavailable or wrong versions "
                 "and round-tripped body and face morphs.\n";
}
