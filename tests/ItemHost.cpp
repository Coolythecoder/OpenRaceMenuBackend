// SPDX-License-Identifier: GPL-3.0-or-later
// Use the public interface plus an independent model of the pinned
// observer base list. No reads of the original private storage layout.
#include <RE/Skyrim.h>
#include "orm/interop/IPluginInterface.h"
#include <iostream>
#include <mutex>
#include <vector>

namespace {
struct Storage {
    std::recursive_mutex lock;
    std::vector<std::uint32_t> entries;
};
using Sink=RE::BSTEventSink<RE::TESUniqueIDChangeEvent>;
struct ItemClient: IItemDataInterface,Storage,Sink,IAddonAttachmentInterface {};
struct ReadText final: IItemDataInterface::StringVisitor {
    std::string value;
    void Visit(const char* text) override {value=text;}
};
}
extern "C" __declspec(dllimport) IPluginInterface* itemProbe();
extern "C" __declspec(dllimport) bool itemLayout(void*,void*,std::size_t);
extern "C" __declspec(dllimport) bool itemCounts(unsigned);

int main()
{
    auto* client=static_cast<ItemClient*>(itemProbe());
    auto* primary=static_cast<IItemDataInterface*>(client);
    auto* sink=static_cast<Sink*>(client);
    auto* armor=static_cast<IAddonAttachmentInterface*>(client);
    using Query=IItemDataInterface::Identifier;
    if (!client || !itemLayout(sink,armor,sizeof(Query)) || primary->GetVersion()!=3) return 1;
    const auto base=reinterpret_cast<std::uintptr_t>(primary);
    std::cout<<"ItemData v3 offsets. UID "<<reinterpret_cast<std::uintptr_t>(sink)-base
             <<", attachment "<<reinterpret_cast<std::uintptr_t>(armor)-base<<"\n";
    constexpr unsigned rounds=2048;
    for (unsigned i=0;i<rounds;++i) {
        primary->Revert();
        Query id;
        id.SetSlotMask(4);
        auto* actor=reinterpret_cast<RE::TESObjectREFR*>(std::uintptr_t{20});
        const auto rank=primary->GetItemUniqueID(actor,id,true);
        if (rank!=1 || id.rankId!=rank || id.uid!=6 || id.ownerForm!=20 || id.slotMask!=4) return 2;
        armor->OnAttach(nullptr,nullptr,nullptr,nullptr,true,nullptr,nullptr);
        primary->SetItemTextureLayerColor(rank,3,7,i+1);
        primary->SetItemTextureLayerType(rank,3,7,1);
        primary->SetItemTextureLayerBlendMode(rank,3,7,"SoftLight");
        primary->SetItemTextureLayerTexture(rank,3,7,"Colors/Example.dds");
        primary->SetItemData(rank,"stored","This string crosses the DLL boundary");
        ReadText text;
        if (primary->GetItemTextureLayerColor(rank,3,7)!=i+1 || primary->GetItemTextureLayerType(rank,3,7)!=1 ||
            !primary->GetItemTextureLayerBlendMode(rank,3,7,text) || text.value!="SoftLight" ||
            !primary->GetItemTextureLayerTexture(rank,3,7,text) || text.value!="Colors/Example.dds" ||
            !primary->HasItemData(rank,"stored") || !primary->GetItemData(rank,"stored",text) ||
            text.value!="This string crosses the DLL boundary") return 3;
        RE::TESUniqueIDChangeEvent transfer{20,47,99,6,123};
        if (sink->ProcessEvent(&transfer,nullptr)!=RE::BSEventNotifyControl::kContinue ||
            reinterpret_cast<std::uintptr_t>(primary->GetOwnerOfUniqueID(rank))!=20) return 4;
        transfer.objectID=37;
        sink->ProcessEvent(&transfer,nullptr);
        sink->ProcessEvent(&transfer,nullptr);
        if (reinterpret_cast<std::uintptr_t>(primary->GetOwnerOfUniqueID(rank))!=47 ||
            reinterpret_cast<std::uintptr_t>(primary->GetFormFromUniqueID(rank))!=37 ||
            primary->GetItemTextureLayerColor(rank,3,7)!=i+1) return 5;
        primary->ClearItemTextureLayerColor(rank,3,7);
        primary->ClearItemTextureLayerType(rank,3,7);
        primary->ClearItemTextureLayerBlendMode(rank,3,7);
        primary->ClearItemTextureLayerTexture(rank,3,7);
        primary->ClearItemData(rank,"stored");
        if (primary->GetItemTextureLayerColor(rank,3,7) || primary->GetItemTextureLayerType(rank,3,7)!=UINT32_MAX ||
            !primary->GetItemTextureLayerBlendMode(rank,3,7,text) || !text.value.empty() ||
            !primary->GetItemTextureLayerTexture(rank,3,7,text) || !text.value.empty() ||
            primary->HasItemData(rank,"stored")) return 6;
        primary->SetItemTextureLayerColor(rank,1,3,456);
        primary->ClearItemTextureLayer(rank,1);
        if (primary->GetItemTextureLayerColor(rank,1,3)) return 7;
        const RE::TESUniqueIDChangeEvent remove{47,0,37,123,0};
        sink->ProcessEvent(&remove,nullptr);
        sink->ProcessEvent(&remove,nullptr);
        if (primary->GetFormFromUniqueID(rank) || primary->GetOwnerOfUniqueID(rank) ||
            primary->GetItemTextureLayerTexture(rank,3,7,text) || !itemCounts(i+1)) return 8;
    }
    std::cout<<rounds<<" complete ItemData transfers and removals passed.\n";
}
