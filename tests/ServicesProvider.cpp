// SPDX-License-Identifier: GPL-3.0-or-later
#include "interop/ServicesWire.h"
#include "DebugReports.h"
#include "orm/ActorUpdates.h"
#include "orm/Characters.h"
#include "orm/Commands.h"
#include "orm/FaceAPI.h"
#include "orm/FormTags.h"
#include "orm/NativeAPI.h"

#include <thread>
#include <utility>

namespace RE {class TESNPC {}; class Actor {};}

namespace {
using namespace orm;
using ID=std::uint32_t;
using Ref=RE::TESObjectREFR*;
RE::Actor actor;
RE::TESNPC npc;
ServicesTrace trace{&actor,&npc};
Interfaces interfaces;
Commands commands;
MorphValues values;
face::Provider morphs({
    [](RE::TESNPC& who){return &who==&npc ? values : MorphValues{};},
    [](RE::TESNPC& who,std::string_view name,float value){
        if (&who!=&npc || !face::change(values,name,value)) ++trace.failed;
    },
    []{values.clear();}
});
FormTags tags(
    [](RE::TESForm* f){return static_cast<ID>(reinterpret_cast<std::uintptr_t>(f));},
    [](ID id){return reinterpret_cast<RE::TESForm*>(std::uintptr_t{id});});
bool valid(const characters::File& file,RE::Actor& who)
{
    return &who==&actor && !file.binary && file.slot=="SKSE/Plugins/CharGen/Presets/Fixture.jslot" &&
        file.tint=="Textures/CharGen/Fixture.dds";
}
characters::Provider presets({
    [](const auto& file,RE::Actor& who){++trace.saves;return valid(file,who);},
    [](const auto& file,RE::Actor& who,characters::Flags flags){
        ++trace.loads;
        trace.flags=static_cast<unsigned>(flags);
        return valid(file,who);
    },
    []{++trace.resets;},
    [](const std::string& path,RE::Actor& who){
        return &who==&actor && path=="SKSE/Plugins/CharGen/Presets/Fixture.jslot";
    }
});
struct Runtime final : UpdateRuntime {
    const std::thread::id owner=std::this_thread::get_id();
    std::vector<std::function<void()>> queued;
    bool mainThread() const noexcept override {return owner==std::this_thread::get_id();}
    void defer(std::function<void()> fn) override {queued.push_back(std::move(fn));}
    void requestPlayerFace() override {++trace.faces;}
    bool apply(Update kind,ID id,bool restored) override
    {
        const auto i=static_cast<unsigned>(kind);
        if (i>=7 || id!=20+i || restored || !mainThread()) {
            ++trace.failed;
            return false;
        }
        ++trace.delivered[i];
        if (kind==Update::body) {
            auto* body=static_cast<IBodyMorphInterface*>(interfaces.QueryInterface("BodyMorph"));
            if (!body) {++trace.failed;return false;}
            auto ref=reinterpret_cast<Ref>(std::uintptr_t{id});
            if (body->GetMorph(ref,"Waist","OBody")!=.75f) ++trace.failed;
            body->UpdateModelWeight(ref,false);
        }
        return true;
    }
    void failed(const char*,ID) noexcept override {++trace.failed;}
} runtime;
ActorUpdates updates(runtime);
}

extern "C" __declspec(dllexport) ServicesTrace* servicesProbe(InterfaceExchangeMessage* message)
{
    static const bool ready=[] {
        test_support::stderrReports();
        interfaces.provide("ActorUpdateManager",updates);
        interfaces.provide("Command",commands);
        interfaces.provide("FormTag",tags);
        interfaces.provide("FaceMorph",morphs);
        interfaces.provide("Preset",presets);
        return true;
    }();
    return ready && interfaces.exchange(static_cast<std::uint32_t>(InterfaceExchangeMessage::kMessage_ExchangeInterface),message,sizeof(*message))
        ? &trace : nullptr;
}

extern "C" __declspec(dllexport) bool servicesCommand()
{
    return commands.execute("CHECK",reinterpret_cast<Ref>(0x14),"both");
}

extern "C" __declspec(dllexport) bool servicesTick()
{
    const auto batch=std::exchange(runtime.queued,{});
    for (const auto& task:batch) task();
    return batch.size()==1 && runtime.queued.empty();
}
