// SPDX-License-Identifier: GPL-3.0-or-later
// Exercise the provider's public TintMask v0 types in a separate MSVC DLL.
#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include "orm/TintMaskInterface.h"
#include "orm/TintAPI.h"

namespace {
using namespace orm;
using Observer=RE::BSTEventSink<SKSE::NiNodeUpdateEvent>;
using Ref=RE::TESObjectREFR;
using Armor=RE::TESObjectARMO;
using Addon=RE::TESObjectARMA;

class Probe final: public interop::TintMaskInterface,public IAddonAttachmentInterface,public Observer {
public:
    std::uint32_t GetVersion() override {return 0;}
    void Revert() override {++resets;}
    void ApplyMasks(Ref* owner,bool first,Armor* armor,Addon* part,RE::NiAVObject* object,
        std::uint32_t flags,Attr data,Callback callback) override
    {
        if (!held || !attached || !loaded || !events || first || !data || !callback ||
            owner || armor || part || object) return;
        if (flags==1 || flags==2) {
            dyes::Masks declaration;
            if (flags==1) {
                dyes::Catalog source;
                source.read(R"(<tintmasks><object path="cloth.nif"><geometry texture="2">
                  <mask color="FFFFFFFE" alpha="0.5" type="solid"/>
                  <mask color="80112233" alpha="0.123456" path="mask.dds"/>
                </geometry></object></tintmasks>)");
                declaration=source.match("cloth.nif","","");
            } else {
                declaration.emplace(std::pair{0,0},*dyes::embedded(0,"tint.dds",0xffffffffU,0.5F));
                declaration.emplace(std::pair{0,1},*dyes::embedded(1,"empty.dds",{},{}));
            }
            const auto texture=flags==1 ? 2 : 0;
            if (interop::updateSlots(declaration,flags)!=(1U<<texture)) return;
            interop::LayerTarget target{{},static_cast<std::uint32_t>(texture),0,interop::describe(declaration,texture)};
            callback(armor,part,"Fixture/Source.dds",{},target);
            return;
        }
        if (flags!=3) return;
        const auto values=interop::overrides(data.get());
        dyes::Masks masks;
        auto& mask=masks[{2,4}];
        mask.slot=2;
        mask.index=4;
        mask.source=dyes::ColorSource::hair;
        mask.binding=dyes::Binding::numeric;
        mask.colorIndex=12;
        mask.extraSlots={17};
        dyes::merge(masks,values);
        auto channels=interop::describe(masks,2);
        interop::LayerTarget target{{},2,0,std::move(channels)};
        callback(armor,part,"Fixture/Target.dds",{},target);
        if (target.flags==0x1259U) ++published;
    }
    void ManageTints() override {held=true;}
    void ReleaseTints() override {held=false;}
    bool IsDyeable(Armor* armor) override {return !armor && held && loaded;}
    void GetTemplateColorMap(Ref*,Armor*,ColorMap& out) override {out.at(4)=0xFF010203;}
    void GetSlotTextureIndexMap(Ref*,Armor*,ColorMap& out) override {out.at(4)=2;}
    void LoadMods() override {loaded=true;}
    void OnAttach(Ref*,Armor*,Addon*,RE::NiAVObject*,bool first,RE::NiNode*,RE::NiNode*) override
    {attached=first;}
    RE::BSEventNotifyControl ProcessEvent(const SKSE::NiNodeUpdateEvent*,
        RE::BSTEventSource<SKSE::NiNodeUpdateEvent>*) override
    {
        ++events;
        return RE::BSEventNotifyControl::kStop;
    }
    std::uint32_t events{},resets{},published{};
    bool held{},loaded{},attached{};
};
Probe service;
}

extern "C" __declspec(dllexport) IPluginInterface* tintProbe()
{
    return &service;
}
extern "C" __declspec(dllexport) bool tintLayout(void* secondary,void* sink,std::size_t input,
    std::size_t target,std::size_t color,std::size_t group)
{
    return secondary==static_cast<IAddonAttachmentInterface*>(&service) &&
        sink==static_cast<Observer*>(&service) && input==sizeof(interop::TintAttributes) &&
        target==sizeof(interop::LayerTarget) && color==sizeof(interop::FixedString) &&
        group==sizeof(interop::TintAttributes::Group);
}
extern "C" __declspec(dllexport) bool tintFinished(std::uint32_t rounds)
{
    return !service.held && service.resets==rounds && service.published==rounds && service.events==rounds;
}
