#include "Items.h"
#include "Visuals.h"

namespace orm::plugin::items {
namespace {
using Tag = RE::StaticFunctionTag*;
using Ref = RE::TESObjectREFR*;
using ID = std::uint32_t;
using Int = std::int32_t;
using Str = RE::BSFixedString;
struct Reader final : IItemDataInterface::StringVisitor {
    Str value;
    void Visit(const char* text) override {value = text;}
};

void update(Tag,Ref ref,ID rank)
{
    auto item=store().snapshot(rank);
    if (ref && ref->IsActor() && item && item->id.owner==ref->GetFormID())
        visuals::queueMaterials(ref);
}

}  // namespace

bool registerScripts(RE::BSScript::IVirtualMachine* vm)
{
    vm->RegisterFunction("GetItemUniqueID", "NiOverride", +[](Tag,Ref ref,ID hand,ID slots,bool create) {
        Query q;
        q.SetSlotMask(slots,hand);
        return store().GetItemUniqueID(ref,q,create);
    });
    vm->RegisterFunction("GetObjectUniqueID", "NiOverride", +[](Tag,Ref ref,bool create) {
        Query q;
        q.SetSelf();
        return store().GetItemUniqueID(ref,q,create);
    });
    vm->RegisterFunction("GetFormFromUniqueID", "NiOverride", +[](Tag,ID r) {return store().GetFormFromUniqueID(r);});
    vm->RegisterFunction("GetOwnerOfUniqueID", "NiOverride", +[](Tag,ID r) {return store().GetOwnerOfUniqueID(r);});
    vm->RegisterFunction("SetItemDyeColor", "NiOverride", +[](Tag,ID r,Int i,ID v) {store().SetItemTextureLayerColor(r,0,i,v);});
    vm->RegisterFunction("GetItemDyeColor", "NiOverride", +[](Tag,ID r,Int i) {return store().GetItemTextureLayerColor(r,0,i);});
    vm->RegisterFunction("ClearItemDyeColor", "NiOverride", +[](Tag,ID r,Int i) {store().ClearItemTextureLayerColor(r,0,i);});
    vm->RegisterFunction("UpdateItemDyeColor", "NiOverride", update);
    vm->RegisterFunction("UpdateItemTextureLayers", "NiOverride", update);
    vm->RegisterFunction("EnableTintTextureCache", "NiOverride", +[](Tag) {cache(true);});
    vm->RegisterFunction("ReleaseTintTextureCache", "NiOverride", +[](Tag) {cache(false);});
    vm->RegisterFunction("IsFormDye", "NiOverride", +[](Tag,RE::TESForm* f) {return f && store().dye(f->GetFormID()).has_value();});
    vm->RegisterFunction("GetFormDyeColor", "NiOverride", +[](Tag,RE::TESForm* f) {return f ? store().dye(f->GetFormID()).value_or(0) : 0;});
    vm->RegisterFunction("RegisterFormDyeColor", "NiOverride", +[](Tag,RE::TESForm* f,ID v) {if (f) store().setDye(f->GetFormID(),v);});
    vm->RegisterFunction("UnregisterFormDyeColor", "NiOverride", +[](Tag,RE::TESForm* f) {if (f) store().setDye(f->GetFormID(),{});});
    vm->RegisterFunction("SetItemTextureLayerColor", "NiOverride", +[](Tag,ID r,Int s,Int i,ID v) {store().SetItemTextureLayerColor(r,s,i,v);});
    vm->RegisterFunction("GetItemTextureLayerColor", "NiOverride", +[](Tag,ID r,Int s,Int i) {
        return store().GetItemTextureLayerColor(r,s,i);
    });
    vm->RegisterFunction("ClearItemTextureLayerColor", "NiOverride", +[](Tag,ID r,Int s,Int i) {store().ClearItemTextureLayerColor(r,s,i);});
    vm->RegisterFunction("SetItemTextureLayerType", "NiOverride", +[](Tag,ID r,Int s,Int i,ID v) {store().SetItemTextureLayerType(r,s,i,v);});
    vm->RegisterFunction("GetItemTextureLayerType", "NiOverride", +[](Tag,ID r,Int s,Int i) {
        return store().GetItemTextureLayerType(r,s,i);
    });
    vm->RegisterFunction("ClearItemTextureLayerType", "NiOverride", +[](Tag,ID r,Int s,Int i) {store().ClearItemTextureLayerType(r,s,i);});
    vm->RegisterFunction("SetItemTextureLayerBlendMode", "NiOverride", +[](Tag,ID r,Int s,Int i,Str v) {store().SetItemTextureLayerBlendMode(r,s,i,v.c_str());});
    vm->RegisterFunction("GetItemTextureLayerBlendMode", "NiOverride", +[](Tag,ID r,Int s,Int i) {
        Reader out;
        store().GetItemTextureLayerBlendMode(r,s,i,out);
        return out.value;
    });
    vm->RegisterFunction("ClearItemTextureLayerBlendMode", "NiOverride", +[](Tag,ID r,Int s,Int i) {store().ClearItemTextureLayerBlendMode(r,s,i);});
    vm->RegisterFunction("SetItemTextureLayerTexture", "NiOverride", +[](Tag,ID r,Int s,Int i,Str v) {store().SetItemTextureLayerTexture(r,s,i,v.c_str());});
    vm->RegisterFunction("GetItemTextureLayerTexture", "NiOverride", +[](Tag,ID r,Int s,Int i) {
        Reader out;
        store().GetItemTextureLayerTexture(r,s,i,out);
        return out.value;
    });
    vm->RegisterFunction("ClearItemTextureLayerTexture", "NiOverride", +[](Tag,ID r,Int s,Int i) {store().ClearItemTextureLayerTexture(r,s,i);});
    return true;
}

}  // namespace orm::plugin::items
