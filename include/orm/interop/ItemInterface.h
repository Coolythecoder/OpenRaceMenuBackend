// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "orm/Dyes.h"
#include <RE/Skyrim.h>

namespace orm::interop {

// MSVC places the public ItemData v3 table first, followed by the UID
// event sink and the armor attachment observer. Keep the independent store
// out of the base list. Its data members would move those two vtables.
class ItemInterface : public IItemDataInterface,public RE::BSTEventSink<RE::TESUniqueIDChangeEvent>,
                      public IAddonAttachmentInterface {
    using ID=dyes::ID;
    using Index=dyes::Index;
public:
    using Changed=void (*)(dyes::Identity,ID);
    ItemInterface(dyes::Store& data,Changed changed):data_(data),changed_(changed) {}

    ID GetVersion() override {return data_.GetVersion();}
    void Revert() override {data_.Revert();}
    ID GetItemUniqueID(RE::TESObjectREFR* ref,Identifier& id,bool create) override
    {return data_.GetItemUniqueID(ref,id,create);}
    void SetItemTextureLayerColor(ID rank,Index slot,Index layer,ID value) override
    {data_.SetItemTextureLayerColor(rank,slot,layer,value);}
    void SetItemTextureLayerType(ID rank,Index slot,Index layer,ID value) override
    {data_.SetItemTextureLayerType(rank,slot,layer,value);}
    void SetItemTextureLayerBlendMode(ID rank,Index slot,Index layer,const char* value) override
    {data_.SetItemTextureLayerBlendMode(rank,slot,layer,value);}
    void SetItemTextureLayerTexture(ID rank,Index slot,Index layer,const char* value) override
    {data_.SetItemTextureLayerTexture(rank,slot,layer,value);}

    ID GetItemTextureLayerColor(ID rank,Index slot,Index layer) override
    {return data_.GetItemTextureLayerColor(rank,slot,layer);}
    ID GetItemTextureLayerType(ID rank,Index slot,Index layer) override
    {return data_.GetItemTextureLayerType(rank,slot,layer);}
    bool GetItemTextureLayerBlendMode(ID rank,Index slot,Index layer,StringVisitor& visitor) override
    {return data_.GetItemTextureLayerBlendMode(rank,slot,layer,visitor);}
    bool GetItemTextureLayerTexture(ID rank,Index slot,Index layer,StringVisitor& visitor) override
    {return data_.GetItemTextureLayerTexture(rank,slot,layer,visitor);}

    void ClearItemTextureLayerColor(ID rank,Index slot,Index layer) override
    {data_.ClearItemTextureLayerColor(rank,slot,layer);}
    void ClearItemTextureLayerType(ID rank,Index slot,Index layer) override
    {data_.ClearItemTextureLayerType(rank,slot,layer);}
    void ClearItemTextureLayerBlendMode(ID rank,Index slot,Index layer) override
    {data_.ClearItemTextureLayerBlendMode(rank,slot,layer);}
    void ClearItemTextureLayerTexture(ID rank,Index slot,Index layer) override
    {data_.ClearItemTextureLayerTexture(rank,slot,layer);}
    void ClearItemTextureLayer(ID rank,Index slot) override {data_.ClearItemTextureLayer(rank,slot);}

    RE::TESForm* GetFormFromUniqueID(ID rank) override {return data_.GetFormFromUniqueID(rank);}
    RE::TESForm* GetOwnerOfUniqueID(ID rank) override {return data_.GetOwnerOfUniqueID(rank);}
    bool HasItemData(ID rank,const char* key) override {return data_.HasItemData(rank,key);}
    bool GetItemData(ID rank,const char* key,StringVisitor& out) override {return data_.GetItemData(rank,key,out);}
    void SetItemData(ID rank,const char* key,const char* value) override {data_.SetItemData(rank,key,value);}
    void ClearItemData(ID rank,const char* key) override {data_.ClearItemData(rank,key);}

    RE::BSEventNotifyControl ProcessEvent(const RE::TESUniqueIDChangeEvent* event,
        RE::BSTEventSource<RE::TESUniqueIDChangeEvent>*) override
    {
        if (event && event->oldBaseID) {
            const auto prior=data_.transfer(event->oldBaseID,event->oldUniqueID,
                event->newBaseID,event->newUniqueID,event->objectID);
            if (prior && changed_) changed_(*prior,event->newBaseID);
        }
        return RE::BSEventNotifyControl::kContinue;
    }
private:
    dyes::Store& data_;
    Changed changed_;
};

} // namespace orm::interop
