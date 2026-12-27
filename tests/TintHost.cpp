// SPDX-License-Identifier: GPL-3.0-or-later
// An independently declared client. Use only the common public interface
// header, never the provider's extra virtuals or attribute declarations.
#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include "orm/interop/IPluginInterface.h"
#include <iostream>
#include <map>
#include <mutex>
#include <unordered_map>

namespace {
using Key=std::int32_t;
using PackedColor=std::uint32_t;
struct String {
    std::string value;
    std::size_t hash;
};
using Value=std::shared_ptr<String>;
struct Attributes {
    struct Layer {
        std::map<Key,Value> paths;
        std::map<Key,PackedColor> colors;
        std::map<Key,Value> techniques;
        std::map<Key,std::uint8_t> types;
    };
    std::mutex lock;
    std::unordered_map<Key,Layer> textures;
    std::unordered_map<Value,Value> metadata;
};
struct Target {
    RE::NiPointer<RE::BSGeometry> shape;
    PackedColor texture,flags;
    std::unordered_map<Key,String> paths;
    std::unordered_map<Key,Key> colors;
    std::unordered_map<Key,float> opacity;
    std::unordered_map<Key,String> techniques;
    std::unordered_map<Key,std::uint8_t> types;
    std::unordered_multimap<Key,Key> mapping;
};
using Ref=RE::TESObjectREFR;
using Armor=RE::TESObjectARMO;
using Addon=RE::TESObjectARMA;
using Sink=RE::BSTEventSink<SKSE::NiNodeUpdateEvent>;
using Callback=std::function<void(Armor*,Addon*,const char*,RE::NiPointer<RE::NiTexture>,Target&)>;
struct Client: IPluginInterface,IAddonAttachmentInterface,Sink {
    virtual void ApplyMasks(Ref*,bool,Armor*,Addon*,RE::NiAVObject*,PackedColor,std::shared_ptr<Attributes>,Callback)=0;
    virtual void ManageTints()=0;
    virtual void ReleaseTints()=0;
    virtual bool IsDyeable(Armor*)=0;
    virtual void GetTemplateColorMap(Ref*,Armor*,std::map<Key,PackedColor>&)=0;
    virtual void GetSlotTextureIndexMap(Ref*,Armor*,std::map<Key,PackedColor>&)=0;
    virtual void LoadMods()=0;
};
constexpr std::size_t nameHash(std::string_view s)
{
    std::size_t hash=14695981039346656037ULL;
    for (char c:s) hash=(hash^static_cast<unsigned char>(c))*1099511628211ULL;
    return hash;
}
}

extern "C" __declspec(dllimport) IPluginInterface* tintProbe();
extern "C" __declspec(dllimport) bool tintLayout(void*,void*,std::size_t,std::size_t,std::size_t,std::size_t);
extern "C" __declspec(dllimport) bool tintFinished(std::uint32_t);

int main()
{
    auto* service=static_cast<Client*>(tintProbe());
    auto* attachment=static_cast<IAddonAttachmentInterface*>(service);
    auto* sink=static_cast<Sink*>(service);
    if (!service || service->GetVersion()!=0 ||
        !tintLayout(attachment,sink,sizeof(Attributes),sizeof(Target),sizeof(String),sizeof(Attributes::Layer))) return 1;
    service->LoadMods();
    std::map<Key,PackedColor> map{{4,0}};
    service->GetTemplateColorMap(nullptr,nullptr,map);
    if (map.at(4)!=0xFF010203) return 2;
    service->GetSlotTextureIndexMap(nullptr,nullptr,map);
    if (map.at(4)!=2) return 3;
    constexpr unsigned rounds=2048;
    for (unsigned i=0;i<rounds;++i) {
        auto attributes=std::make_shared<Attributes>();
        auto& layer=attributes->textures[2];
        const auto expected=0x80010203U+i;
        layer.colors[17]=expected;
        layer.paths[4]=std::make_shared<String>(String{"Fixture/TintPath.dds",nameHash("fixture/tintpath.dds")});
        layer.techniques[4]=std::make_shared<String>(String{"Screen",nameHash("screen")});
        layer.types[4]=1;
        attributes->metadata.emplace(layer.paths[4],layer.techniques[4]);
        service->ManageTints();
        if (!service->IsDyeable(nullptr)) return 4;
        attachment->OnAttach(nullptr,nullptr,nullptr,nullptr,true,nullptr,nullptr);
        if (sink->ProcessEvent(nullptr,nullptr)!=RE::BSEventNotifyControl::kStop) return 5;
        if (!i) {
            for (unsigned request:{1U,2U}) {
                bool received{};
                service->ApplyMasks(nullptr,false,nullptr,nullptr,nullptr,request,attributes,
                    [&](Armor*,Addon*,const char*,RE::NiPointer<RE::NiTexture>,Target& target) {
                        if (target.paths.size()!=2 || target.opacity.at(0)!=0.5F) return;
                        if (request==1) received=target.texture==2 && target.colors.at(0)==-2 &&
                            target.paths.at(0).value.empty() && target.types.at(0)==2 &&
                            target.opacity.at(1)==0.123456F &&
                            static_cast<PackedColor>(target.colors.at(1))==0x80112233;
                        else received=!target.texture && target.colors.size()==1 &&
                            target.colors.at(0)==-1 && target.opacity.size()==1 &&
                            target.types.empty() && target.techniques.empty();
                    });
                if (!received) return 10;
            }
        }
        unsigned seen{};
        std::weak_ptr<Attributes> borrowed=attributes;
        service->ApplyMasks(nullptr,false,nullptr,nullptr,nullptr,3,attributes,
            [&](Armor* armor,Addon* addon,const char* path,RE::NiPointer<RE::NiTexture> texture,Target& output) {
                if (armor || addon || !path || std::string_view(path)!="Fixture/Target.dds" || texture ||
                    output.shape || output.texture!=2 || output.flags || borrowed.expired()) return;
                if (output.paths.at(4).value!="Fixture/TintPath.dds" ||
                    output.paths.at(4).hash!=nameHash("fixture/tintpath.dds") ||
                    output.colors.at(4)!=static_cast<Key>(expected&0xFFFFFF) ||
                    output.opacity.at(4)!=128.0F/255 || output.techniques.at(4).value!="Screen" ||
                    output.techniques.at(4).hash!=nameHash("screen") || output.types.at(4)!=1 ||
                    output.mapping.count(12)!=1 || output.mapping.count(17)!=1 ||
                    output.mapping.find(17)->second!=4) return;
                std::unique_lock held(attributes->lock,std::try_to_lock);
                if (!held.owns_lock()) return;
                output.flags=0x1259;
                service->Revert();
                ++seen;
            });
        if (seen!=1 || attributes.use_count()!=1 || layer.colors.at(17)!=expected ||
            attributes->metadata.size()!=1) return 6;
        attributes.reset();
        if (!borrowed.expired()) return 7;
        service->ReleaseTints();
        if (service->IsDyeable(nullptr)) return 8;
    }
    if (!tintFinished(rounds)) return 9;
    std::cout<<rounds<<" native TintMask v0 layout and callback exchanges passed.\n";
}
