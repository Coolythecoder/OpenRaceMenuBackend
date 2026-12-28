// SPDX-License-Identifier: GPL-3.0-or-later
// The consumer sees only the SDK, CommonLib and the test's actor tokens.
#include <RE/Skyrim.h>
#include "orm/ClientSKSE.h"
#include "BackendPaints.h"
#include "orm/TintMaskInterface.h"
#include "interop/ServicesWire.h"
#include "../src/companion/BridgeIdentity.h"
#include <iostream>

#define REQUIRE(x) do { if (!(x)) { std::cerr << "Failed: " #x << '\n'; return 1; } } while (false)

int wmain(int argc, wchar_t** argv)
{
    using namespace orm;
    REQUIRE(argc == 2 || argc == 4);
    REQUIRE(!api::connect() && !api::Client{}.get<IBodyMorphInterface>());
    auto module = REX::W32::LoadLibraryW(argv[1]);
    REQUIRE(module);
    const auto client = api::connect();
    REQUIRE(client && !client.get<IBodyMorphInterface>());
    REQUIRE(openrm::backend::Paints(client,3,0x1234,1).empty());
    const auto publish = reinterpret_cast<ServicesTrace* (*)()>(REX::W32::GetProcAddress(module,"publishForTest"));
    REQUIRE(publish);
    const auto trace = publish();
    REQUIRE(trace && trace->npc);
    const auto query = reinterpret_cast<api::Query>(REX::W32::GetProcAddress(module,api::entryPoint));
    REQUIRE(query && !query("BodyMorph",4) && !query("BodyMorph",0) &&
        !query("BodyMorph",6) && !query(nullptr,0) && !query("Unknown",0));
    if (argc==4) {
        const auto bridgeDLL=REX::W32::LoadLibraryW(argv[2]);
        REQUIRE(bridgeDLL && REX::W32::GetModuleHandleW(L"skee64.dll")==bridgeDLL);
        auto* id=static_cast<bridge::Identity*>(REX::W32::GetProcAddress(bridgeDLL,"ORM_FilenameBridge_v1"));
        REQUIRE(id && id->version==bridge::Identity::build && id->runtime==bridge::Identity::target);
        REQUIRE(!id->ready && !query("BodyMorph",5));
        // Simulate successful SKSE registration in this isolated test process.
        // No game services or valid SKSE Load are invoked here.
        id->ready=true;
        REQUIRE(bridge::provider()==bridge::Provider::filename && query("BodyMorph",5));
    }
    auto* body = client.get<IBodyMorphInterface>();
    auto* catalog=client.get<api::PaintCatalog>();
    REQUIRE(catalog && !query("ORM_PaintCatalog",2) && catalog->Request());
    REQUIRE(openrm::backend::Paints(client,3,0x1234,1)==std::vector<std::string>{"Eyeliner;;Masks/Eyeliner.dds"});
    REQUIRE(openrm::backend::Paints(client,3,0x1234,0).empty());
    REQUIRE(openrm::backend::Paints(client,3,0x4321,1).empty());
    REQUIRE(openrm::backend::Paints(client,256,0x4321,0)==
        std::vector<std::string>{"Ink;;Body/Ink.dds|Body/Ink_n.dds"});
    REQUIRE(openrm::backend::Paints(client,257,0x4321,0).empty());
    for (double kind : {-1.,3.5,6.,15.,128.,260.})
        REQUIRE(!openrm::backend::PaintKind(kind));
    bool visited{};
    REQUIRE(catalog->Visit(&visited,[](void* target,const api::PaintEntry* row) noexcept {
        if (row->kind==3) *static_cast<bool*>(target)=row->sourceFormID==0x1234 && row->sex==1 &&
            row->tintIndex==10 && std::string_view(row->textures)=="Masks/Eyeliner.dds";
        return true;
    }) && visited);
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
    if (argc==4) {
        const auto duplicate=REX::W32::LoadLibraryW(argv[3]);
        REQUIRE(duplicate && !REX::W32::GetProcAddress(duplicate,"ORM_FilenameBridge_v1"));
        REQUIRE(bridge::provider()==bridge::Provider::conflict && !query("BodyMorph",5));
        REQUIRE(REX::W32::FreeLibrary(duplicate));
        REQUIRE(query("BodyMorph",5)==body);
    }
    std::cout << "Direct client discovered seven providers, rejected unavailable or wrong versions "
                 "and round-tripped body and face morphs.\n";
}
