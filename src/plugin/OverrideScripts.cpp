#include "Visuals.h"
#include "OverlayScene.h"
#include "Resources.h"

namespace orm::plugin::visuals {
namespace {

using Tag = RE::StaticFunctionTag*;
using Str = RE::BSFixedString;
using Int = std::int32_t;
using Texture = RE::BGSTextureSet*;

template<class T>
T value(Ref ref, bool sex, const Target& t, Int key, Int index, bool live = false)
{
    const auto slot=scriptKey(key,index);
    if (!slot) return {};
    const auto p = read(ref,sex,t,slot->key,slot->index,live);
    if (!p) return {};
    if constexpr (std::is_same_v<T,Str>) {
        if (key!=6) if (auto* path = std::get_if<std::string>(&p->data)) return Str(*path);
    } else if constexpr (std::is_same_v<T,Texture>) {
        if (key==6) if (auto* id = std::get_if<std::string>(&p->data)) {
            if (auto* f = assetForm(*id)) return f->As<RE::BGSTextureSet>();
        }
    } else return numeric<T>(*p);
    return {};
}

template<class T>
void store(Ref ref, bool sex, const Target& address, Int key, Int index, T v, bool persist)
{
    const auto slot=scriptKey(key,index);
    if (!slot || key>40) return;
    if constexpr (std::is_same_v<T,Str>) {if (key!=9 && key!=40) return;}
    if constexpr (std::is_same_v<T,Texture>) {if (key!=6 || !v) return;}
    const auto k=slot->key;
    const auto i=propertyIndex(k,slot->index);
    Property p;
    if constexpr (std::is_same_v<T,Str>) p = string(k,v.c_str(),i);
    else if constexpr (std::is_same_v<T,Texture>) p = string(k,identifier(v),i);
    else if constexpr (std::is_same_v<T,float>) p = number(k,v,i);
    else if constexpr (std::is_same_v<T,Int>) p = integer(k,v,i);
    else p = {k,i,5,v};
    if (!persist) {
        auto* actor=ref ? ref->As<RE::Actor>() : nullptr;
        if (!ref || sex!=(actor && subject(*actor).female)) return;
        // The script variants without a first-person parameter apply to both
        // loaded skeletons. Native Set*Property calls target one view.
        if (ref->IsPlayerRef() && (address.kind==Kind::node || address.kind==Kind::armor) &&
            ref->Get3D(true) && ref->Get3D(true)!=ref->Get3D(false)) {
            auto first=address;
            first.first=true;
            write(ref,sex,first,p,false);
        }
    }
    write(ref,sex,address,std::move(p),persist);
}

bool has(Ref ref, bool sex, const Target& t, Int k, Int i)
{
    const auto slot=scriptKey(k,i);
    return slot && read(ref,sex,t,slot->key,slot->index).has_value();
}

void drop(Ref ref, bool sex, const Target& t, Int k, Int i)
{
    if (const auto slot=scriptKey(k,i))
        remove(ref,sex,t,Scope::node,slot->key,slot->index);
}

template<class T>
void setArmor(Tag, Ref r, bool sex, Armor a, Addon b, Str n, Int k, Int i, T v, bool persist)
{
    store(r,sex,armor(a,b,n.c_str()),k,i,v,persist);
}
template<class T>
T getArmor(Tag, Ref r, bool sex, Armor a, Addon b, Str n, Int k, Int i)
{
    return value<T>(r,sex,armor(a,b,n.c_str()),k,i);
}
template<class T>
T liveArmor(Tag, Ref r, bool first, Armor a, Addon b, Str n, Int k, Int i)
{
    return value<T>(r,false,armor(a,b,n.c_str(),first),k,i,true);
}

template<class T>
void setNode(Tag, Ref r, bool sex, Str n, Int k, Int i, T v, bool persist)
{
    store(r,sex,node(n.c_str()),k,i,v,persist);
}
template<class T>
T getNode(Tag, Ref r, bool sex, Str n, Int k, Int i)
{
    return value<T>(r,sex,node(n.c_str()),k,i);
}
template<class T>
T liveNode(Tag, Ref r, bool first, Str n, Int k, Int i)
{
    return value<T>(r,false,node(n.c_str(),first),k,i,true);
}

template<class T>
void setWeapon(Tag, Ref r, bool sex, bool first, Weapon w, Str n, Int k, Int i, T v, bool persist)
{
    store(r,sex,weapon(w,n.c_str(),first),k,i,v,persist);
}
template<class T>
T getWeapon(Tag, Ref r, bool sex, bool first, Weapon w, Str n, Int k, Int i)
{
    return value<T>(r,sex,weapon(w,n.c_str(),first),k,i);
}
template<class T>
T liveWeapon(Tag, Ref r, bool first, Weapon w, Str n, Int k, Int i)
{
    return value<T>(r,false,weapon(w,n.c_str(),first),k,i,true);
}

template<class T>
void setSkin(Tag, Ref r, bool sex, bool first, skee_u32 mask, Int k, Int i, T v, bool persist)
{
    store(r,sex,skin(first,mask),k,i,v,persist);
}
template<class T>
T getSkin(Tag, Ref r, bool sex, bool first, skee_u32 mask, Int k, Int i)
{
    return value<T>(r,sex,skin(first,mask),k,i);
}
template<class T>
T liveSkin(Tag, Ref r, bool first, skee_u32 mask, Int k, Int i)
{
    return value<T>(r,false,skin(first,mask),k,i,true);
}

std::vector<Str> skinTextures(Tag,RE::Actor* actor,bool first,Int region)
try {
    const auto paths=layers::skinTextures(actor,first,region);
    std::vector<Str> result;
    if (paths) {
        result.reserve(paths->size());
        for (const auto& path:*paths) result.emplace_back(path.c_str());
    }
    return result;
} catch (...) {return {};}

}  // namespace

bool registerOverrides(RE::BSScript::IVirtualMachine* vm)
{
    vm->RegisterFunction("HasArmorAddonNode", "NiOverride", +[](Tag, Ref r, bool first, Armor a, Addon b, Str n, bool debug) {
        return contains(r,armor(a,b,n.c_str(),first),debug);
    });
    vm->RegisterFunction("HasOverride", "NiOverride", +[](Tag, Ref r, bool sex, Armor a, Addon b, Str n, Int k, Int i) {
        return has(r,sex,armor(a,b,n.c_str()),k,i);
    });
    vm->RegisterFunction("AddOverrideFloat", "NiOverride", setArmor<float>);
    vm->RegisterFunction("GetOverrideFloat", "NiOverride", getArmor<float>);
    vm->RegisterFunction("GetPropertyFloat", "NiOverride", liveArmor<float>);
    vm->RegisterFunction("AddOverrideInt", "NiOverride", setArmor<Int>);
    vm->RegisterFunction("GetOverrideInt", "NiOverride", getArmor<Int>);
    vm->RegisterFunction("GetPropertyInt", "NiOverride", liveArmor<Int>);
    vm->RegisterFunction("AddOverrideBool", "NiOverride", setArmor<bool>);
    vm->RegisterFunction("GetOverrideBool", "NiOverride", getArmor<bool>);
    vm->RegisterFunction("GetPropertyBool", "NiOverride", liveArmor<bool>);
    vm->RegisterFunction("AddOverrideString", "NiOverride", setArmor<Str>);
    vm->RegisterFunction("GetOverrideString", "NiOverride", getArmor<Str>);
    vm->RegisterFunction("GetPropertyString", "NiOverride", liveArmor<Str>);
    vm->RegisterFunction("AddOverrideTextureSet", "NiOverride", setArmor<Texture>);
    vm->RegisterFunction("GetOverrideTextureSet", "NiOverride", getArmor<Texture>);
    vm->RegisterFunction("ApplyOverrides", "NiOverride", +[](Tag, Ref r) {applyStored(r,Kind::armor);});
    vm->RegisterFunction("RemoveOverride", "NiOverride", +[](Tag, Ref r, bool sex, Armor a, Addon b, Str n, Int k, Int i) {
        drop(r,sex,armor(a,b,n.c_str()),k,i);
    });
    vm->RegisterFunction("RemoveAllOverrides", "NiOverride", +[](Tag) {clear(nullptr,Kind::armor);});
    vm->RegisterFunction("RemoveAllReferenceOverrides", "NiOverride", +[](Tag, Ref r) {if (r) clear(r,Kind::armor);});
    vm->RegisterFunction("RemoveAllArmorOverrides", "NiOverride", +[](Tag, Ref r, bool sex, Armor a) {
        remove(r,sex,armor(a,nullptr,nullptr),Scope::item);
    });
    vm->RegisterFunction("RemoveAllArmorAddonOverrides", "NiOverride", +[](Tag, Ref r, bool sex, Armor a, Addon b) {
        remove(r,sex,armor(a,b,nullptr),Scope::addon);
    });
    vm->RegisterFunction("RemoveAllArmorAddonNodeOverrides", "NiOverride", +[](Tag, Ref r, bool sex, Armor a, Addon b, Str n) {
        remove(r,sex,armor(a,b,n.c_str()),Scope::node);
    });
    vm->RegisterFunction("HasNodeOverride", "NiOverride", +[](Tag, Ref r, bool sex, Str n, Int k, Int i) {
        return has(r,sex,node(n.c_str()),k,i);
    });
    vm->RegisterFunction("AddNodeOverrideFloat", "NiOverride", setNode<float>);
    vm->RegisterFunction("GetNodeOverrideFloat", "NiOverride", getNode<float>);
    vm->RegisterFunction("GetNodePropertyFloat", "NiOverride", liveNode<float>);
    vm->RegisterFunction("AddNodeOverrideInt", "NiOverride", setNode<Int>);
    vm->RegisterFunction("GetNodeOverrideInt", "NiOverride", getNode<Int>);
    vm->RegisterFunction("GetNodePropertyInt", "NiOverride", liveNode<Int>);
    vm->RegisterFunction("AddNodeOverrideBool", "NiOverride", setNode<bool>);
    vm->RegisterFunction("GetNodeOverrideBool", "NiOverride", getNode<bool>);
    vm->RegisterFunction("GetNodePropertyBool", "NiOverride", liveNode<bool>);
    vm->RegisterFunction("AddNodeOverrideString", "NiOverride", setNode<Str>);
    vm->RegisterFunction("GetNodeOverrideString", "NiOverride", getNode<Str>);
    vm->RegisterFunction("GetNodePropertyString", "NiOverride", liveNode<Str>);
    vm->RegisterFunction("AddNodeOverrideTextureSet", "NiOverride", setNode<Texture>);
    vm->RegisterFunction("GetNodeOverrideTextureSet", "NiOverride", getNode<Texture>);
    vm->RegisterFunction("ApplyNodeOverrides", "NiOverride", +[](Tag, Ref r) {applyStored(r,Kind::node);});
    vm->RegisterFunction("RemoveNodeOverride", "NiOverride", +[](Tag, Ref r, bool sex, Str n, Int k, Int i) {
        drop(r,sex,node(n.c_str()),k,i);
    });
    vm->RegisterFunction("RemoveAllNodeOverrides", "NiOverride", +[](Tag) {clear(nullptr,Kind::node);});
    vm->RegisterFunction("RemoveAllReferenceNodeOverrides", "NiOverride", +[](Tag, Ref r) {if (r) clear(r,Kind::node);});
    vm->RegisterFunction("RemoveAllNodeNameOverrides", "NiOverride", +[](Tag, Ref r, bool sex, Str n) {
        remove(r,sex,node(n.c_str()),Scope::node);
    });
    vm->RegisterFunction("HasWeaponNode", "NiOverride", +[](Tag, Ref r, bool first, Weapon w, Str n, bool debug) {
        return contains(r,weapon(w,n.c_str(),first),debug);
    });
    vm->RegisterFunction("HasWeaponOverride", "NiOverride", +[](Tag, Ref r, bool sex, bool first, Weapon w, Str n, Int k, Int i) {
        return has(r,sex,weapon(w,n.c_str(),first),k,i);
    });
    vm->RegisterFunction("AddWeaponOverrideFloat", "NiOverride", setWeapon<float>);
    vm->RegisterFunction("GetWeaponOverrideFloat", "NiOverride", getWeapon<float>);
    vm->RegisterFunction("GetWeaponPropertyFloat", "NiOverride", liveWeapon<float>);
    vm->RegisterFunction("AddWeaponOverrideInt", "NiOverride", setWeapon<Int>);
    vm->RegisterFunction("GetWeaponOverrideInt", "NiOverride", getWeapon<Int>);
    vm->RegisterFunction("GetWeaponPropertyInt", "NiOverride", liveWeapon<Int>);
    vm->RegisterFunction("AddWeaponOverrideBool", "NiOverride", setWeapon<bool>);
    vm->RegisterFunction("GetWeaponOverrideBool", "NiOverride", getWeapon<bool>);
    vm->RegisterFunction("GetWeaponPropertyBool", "NiOverride", liveWeapon<bool>);
    vm->RegisterFunction("AddWeaponOverrideString", "NiOverride", setWeapon<Str>);
    vm->RegisterFunction("GetWeaponOverrideString", "NiOverride", getWeapon<Str>);
    vm->RegisterFunction("GetWeaponPropertyString", "NiOverride", liveWeapon<Str>);
    vm->RegisterFunction("AddWeaponOverrideTextureSet", "NiOverride", setWeapon<Texture>);
    vm->RegisterFunction("GetWeaponOverrideTextureSet", "NiOverride", getWeapon<Texture>);
    vm->RegisterFunction("ApplyWeaponOverrides", "NiOverride", +[](Tag, Ref r) {applyStored(r,Kind::weapon);});
    vm->RegisterFunction("RemoveWeaponOverride", "NiOverride", +[](Tag, Ref r, bool sex, bool first, Weapon w, Str n, Int k, Int i) {
        drop(r,sex,weapon(w,n.c_str(),first),k,i);
    });
    vm->RegisterFunction("RemoveAllWeaponBasedOverrides", "NiOverride", +[](Tag) {clear(nullptr,Kind::weapon);});
    vm->RegisterFunction("RemoveAllReferenceWeaponOverrides", "NiOverride", +[](Tag, Ref r) {if (r) clear(r,Kind::weapon);});
    vm->RegisterFunction("RemoveAllWeaponOverrides", "NiOverride", +[](Tag, Ref r, bool sex, bool first, Weapon w) {
        remove(r,sex,weapon(w,nullptr,first),Scope::item);
    });
    vm->RegisterFunction("RemoveAllWeaponNodeOverrides", "NiOverride", +[](Tag, Ref r, bool sex, bool first, Weapon w, Str n) {
        remove(r,sex,weapon(w,n.c_str(),first),Scope::node);
    });
    vm->RegisterFunction("ORMGetSkinTextures", "NiOverride", skinTextures);
    vm->RegisterFunction("HasSkinOverride", "NiOverride", +[](Tag, Ref r, bool sex, bool first, skee_u32 mask, Int k, Int i) {
        return has(r,sex,skin(first,mask),k,i);
    });
    vm->RegisterFunction("AddSkinOverrideFloat", "NiOverride", setSkin<float>);
    vm->RegisterFunction("GetSkinOverrideFloat", "NiOverride", getSkin<float>);
    vm->RegisterFunction("GetSkinPropertyFloat", "NiOverride", liveSkin<float>);
    vm->RegisterFunction("AddSkinOverrideInt", "NiOverride", setSkin<Int>);
    vm->RegisterFunction("GetSkinOverrideInt", "NiOverride", getSkin<Int>);
    vm->RegisterFunction("GetSkinPropertyInt", "NiOverride", liveSkin<Int>);
    vm->RegisterFunction("AddSkinOverrideBool", "NiOverride", setSkin<bool>);
    vm->RegisterFunction("GetSkinOverrideBool", "NiOverride", getSkin<bool>);
    vm->RegisterFunction("GetSkinPropertyBool", "NiOverride", liveSkin<bool>);
    vm->RegisterFunction("AddSkinOverrideString", "NiOverride", setSkin<Str>);
    vm->RegisterFunction("GetSkinOverrideString", "NiOverride", getSkin<Str>);
    vm->RegisterFunction("GetSkinPropertyString", "NiOverride", liveSkin<Str>);
    vm->RegisterFunction("AddSkinOverrideTextureSet", "NiOverride", setSkin<Texture>);
    vm->RegisterFunction("GetSkinOverrideTextureSet", "NiOverride", getSkin<Texture>);
    vm->RegisterFunction("ApplySkinOverrides", "NiOverride", +[](Tag, Ref r) {applyStored(r,Kind::skin);});
    vm->RegisterFunction("RemoveSkinOverride", "NiOverride", +[](Tag, Ref r, bool sex, bool first, skee_u32 mask, Int k, Int i) {
        drop(r,sex,skin(first,mask),k,i);
    });
    vm->RegisterFunction("RemoveAllSkinBasedOverrides", "NiOverride", +[](Tag) {clear(nullptr,Kind::skin);});
    vm->RegisterFunction("RemoveAllReferenceSkinOverrides", "NiOverride", +[](Tag, Ref r) {if (r) clear(r,Kind::skin);});
    vm->RegisterFunction("RemoveAllSkinOverrides", "NiOverride", +[](Tag, Ref r, bool sex, bool first, skee_u32 mask) {
        remove(r,sex,skin(first,mask),Scope::node);
    });
    return true;
}

}  // namespace orm::plugin::visuals
