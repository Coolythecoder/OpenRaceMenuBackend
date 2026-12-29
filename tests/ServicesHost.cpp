// SPDX-License-Identifier: GPL-3.0-or-later
// Public declarations for the first five services come from the upstream
// interface header. The remaining concrete slots are declared independently.
#include "DebugReports.h"
#include "interop/ServicesWire.h"
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#include "orm/interop/IPluginInterface.h"

extern "C" __declspec(dllimport) ServicesTrace* servicesProbe(InterfaceExchangeMessage*);
extern "C" __declspec(dllimport) bool servicesCommand();
extern "C" __declspec(dllimport) bool servicesTick();
extern "C" __declspec(dllimport) bool bodyExchange(std::uint32_t,void*,std::uint32_t);

namespace {
using ID=std::uint32_t;
using Ref=RE::TESObjectREFR*;
using Flags=IPresetInterface::ApplyTypes;
#define CHECK(x) do {if (!(x)) throw std::runtime_error("Failed: " #x);} while (false)
struct Manager : IActorUpdateManager {
    virtual void attached(Ref,RE::TESObjectARMO*,RE::TESObjectARMA*,RE::NiAVObject*,bool,RE::NiNode*,RE::NiNode*)=0;
};
struct String {std::string text; std::size_t hash{};};
struct Face : IPluginInterface {
    virtual float get(void*,const String&)=0;
    virtual void set(void*,const String&,float)=0;
};
constexpr auto slot="SKSE\\Plugins\\CharGen\\Presets\\Fixture.jslot";
constexpr auto tint="Textures\\CharGen\\Fixture.dds";
const auto ref=reinterpret_cast<Ref>(0x14);
const auto item=reinterpret_cast<RE::TESForm*>(0x2a);
const String morph{"VeryLongSliderNameForClient"};
IInterfaceMap* map{};
Manager* manager{};
IFormTagInterface* tags{};
ICommandInterface* commands{};
IBodyMorphInterface* body{};
IPresetInterface* presets{};
Face* face{};
ServicesTrace* trace{};
unsigned invocation{},callbacks{},errors{};
const auto owner=std::this_thread::get_id();
void require(bool condition) {if (!condition) ++errors;}

bool second(Ref target,const char* args)
{
    ++invocation;
    return target==ref && std::strcmp(args,"both")==0;
}
bool first(Ref,const char*)
{
    if (!invocation) require(commands->RegisterCommand("check","registered during a callback",second));
    ++invocation;
    return false;
}

struct Visitor final : IFormTagInterface::TagVisitor,IFormTagInterface::FormVisitor,
    IFormTagInterface::PartTagVisitor {
    std::vector<std::string> names;
    unsigned forms{},labels{};
    void Visit(const char* name) override {
        names.emplace_back(name);
        require(tags->RemoveTag(item,name));
    }
    void Visit(RE::TESForm* token) override {require(token==item);++forms;}
    void Visit(const char* name,const char* label) override {
        require(std::strcmp(name,"BROW")==0 && std::strcmp(label,"Eyebrows")==0);
        ++labels;
        require(tags->RemovePartTag(0,name));
    }
};
void metadata()
{
    CHECK(commands->RegisterCommand("CHECK","original",first));
    CHECK(!commands->RegisterCommand("check","duplicate",first));
    CHECK(!servicesCommand() && invocation==1);
    commands->Revert();
    CHECK(servicesCommand() && invocation==3);
    CHECK(tags->AddTag(item,"Human") && !tags->AddTag(item,"HUMAN") && tags->AddTag(item,"Elf"));
    CHECK(tags->AddPartTag(0,"Brow","old") && tags->AddPartTag(0,"BROW","Eyebrows"));
    tags->Revert();
    CHECK(tags->HasTags(item) && tags->HasTag(item,"elf") && tags->HasPartTags(0) && tags->HasPartTag(0,"Brow"));
    Visitor data;
    tags->GetForms(data);tags->GetTags(item,data);tags->GetPartTags(0,data);
    CHECK(data.forms==1 && data.labels==1 && data.names==std::vector<std::string>({"Human","Elf"}));
    CHECK(!tags->HasTags(item) && !tags->HasPartTags(0));
}

void mutate(ID* values,ID length)
{
    if (length!=7 || !values) {++errors;return;}
    values[0]=9999;
}
void record(ID* values,ID length)
{
    if (length!=7 || !values || std::this_thread::get_id()!=owner) {++errors;return;}
    for (unsigned i=0;i<length;++i) require(values[i]==20+i);
    ++callbacks;
}
struct Observer final : IAddonAttachmentInterface {
    unsigned calls{};
    void OnAttach(Ref target,RE::TESObjectARMO* armor,RE::TESObjectARMA* addon,RE::NiAVObject* object,
        bool firstPerson,RE::NiNode* skeleton,RE::NiNode* root) override
    {
        require(target==ref && firstPerson && armor && addon && object && root && skeleton);
        ++calls;
        manager->RemoveInterface(this);
        manager->AddInterface(this);
        if (calls<32) manager->attached(target,armor,addon,object,firstPerson,skeleton,root);
        auto* actor=static_cast<RE::Actor*>(trace->actor);
        require(presets->LoadPreset(slot,tint,actor,static_cast<Flags>(calls&15)));
        face->set(trace->npc,morph,.625f);
        body->SetMorph(target,"Waist","OBody",.75f);
        manager->AddBodyUpdate(20);
    }
};

void dispatch()
{
    auto* actor=static_cast<RE::Actor*>(trace->actor);
    CHECK(presets->SavePreset(slot,tint,actor) && trace->saves==1);
    CHECK(!presets->SavePreset("../invalid.jslot",tint,actor) && trace->saves==1);
    CHECK(!presets->LoadPreset(slot,"../invalid.dds",actor) && !trace->loads);
    constexpr auto preview=R"(textures\interface\openrm\cache\presets\preset-740-360012-3-tint.dds)";
    CHECK(presets->LoadPreset(slot,preview,actor,static_cast<Flags>(15)) && !trace->loads);
    CHECK(!presets->SavePreset(slot,preview,actor) && trace->saves==1);
    CHECK(!presets->LoadPreset(slot,preview,actor,static_cast<Flags>(7)) && !trace->loads);
    CHECK(manager->RegisterFlushCallback("a",mutate) && !manager->RegisterFlushCallback("a",record));
    CHECK(manager->RegisterFlushCallback("b",record));
    Observer handler;
    manager->AddInterface(&handler);
    manager->AddInterface(&handler);
    std::thread([]{manager->AddBodyUpdate(111);manager->Flush();}).join();
    manager->Revert();
    CHECK(servicesTick() && !trace->faces && !callbacks);
    auto* armor=reinterpret_cast<RE::TESObjectARMO*>(0x300);
    auto* addon=reinterpret_cast<RE::TESObjectARMA*>(0x301);
    auto* mesh=reinterpret_cast<RE::NiAVObject*>(0x302);
    auto* skeleton=reinterpret_cast<RE::NiNode*>(0x303);
    auto* root=reinterpret_cast<RE::NiNode*>(0x304);
    for (unsigned round=1;round<=1024;++round) {
        manager->attached(ref,armor,addon,mesh,true,skeleton,root);
        CHECK(handler.calls==round && trace->loads==round && trace->flags==(round&15));
        face->set(trace->npc,morph,std::numeric_limits<float>::infinity());
        CHECK(face->get(trace->npc,String{"verylongslidernameforclient"})==.625f);
        CHECK(body->GetMorph(ref,"waist","OBODY")==.75f);
        manager->AddBodyUpdate(20);
        manager->AddTransformUpdate(21);
        manager->AddOverlayUpdate(22);
        manager->AddNodeOverrideUpdate(23);
        manager->AddWeaponOverrideUpdate(24);
        manager->AddAddonOverrideUpdate(25);
        manager->AddSkinOverrideUpdate(26);
        if (round%64) manager->Flush();
        else {
            std::thread([]{manager->Flush();}).join();
            CHECK(callbacks==round-1 && servicesTick());
        }
        CHECK(!trace->failed && !errors && callbacks==round && trace->faces==round);
        for (auto count:trace->delivered) CHECK(count==round);
    }
    CHECK(manager->UnregisterFlushCallback("a") && manager->UnregisterFlushCallback("b"));
    manager->RemoveInterface(&handler);
    manager->attached(ref,armor,addon,mesh,true,skeleton,root);
    CHECK(handler.calls==1024);
    face->Revert();
    presets->Revert();
    CHECK(face->get(trace->npc,morph)==0 && trace->resets==1 && !errors);
}
} // namespace

int main()
try {
    test_support::stderrReports();
    InterfaceExchangeMessage message,external;
    trace=servicesProbe(&message);
    CHECK(trace && message.interfaceMap && bodyExchange(static_cast<std::uint32_t>(InterfaceExchangeMessage::kMessage_ExchangeInterface),
        &external,sizeof(external)) && external.interfaceMap);
    map=message.interfaceMap;
    body=static_cast<IBodyMorphInterface*>(external.interfaceMap->QueryInterface("BodyMorph"));
    CHECK(body && body->GetVersion()==5 && map->AddInterface("BodyMorph",body));
    manager=static_cast<Manager*>(map->QueryInterface("actorupdatemanager"));
    commands=static_cast<ICommandInterface*>(map->QueryInterface("Command"));
    tags=static_cast<IFormTagInterface*>(map->QueryInterface("FormTag"));
    presets=static_cast<IPresetInterface*>(map->QueryInterface("Preset"));
    face=static_cast<Face*>(map->QueryInterface("FaceMorph"));
    CHECK(manager && manager->GetVersion()==2 && commands && commands->GetVersion()==0);
    CHECK(tags && tags->GetVersion()==1 && face && face->GetVersion()==2 && presets && presets->GetVersion()==1);
    CHECK(!map->RemoveInterface("FORMTAG") && !map->AddInterface("ActorUpdateManager",body));
    metadata();
    dispatch();
    CHECK(map->RemoveInterface("bodymorph")==body && !map->QueryInterface("BodyMorph"));
    std::puts("Five service interfaces and a second BodyMorph DLL passed 1024 combined dispatch cycles.");
    return 0;
} catch (const std::exception& e) {
    std::fprintf(stderr,"%s\n",e.what());
    return 1;
}
