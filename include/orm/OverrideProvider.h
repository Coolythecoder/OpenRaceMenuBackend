#pragma once

#include "orm/OverrideTargets.h"
#include "orm/interop/IPluginInterface.h"

namespace orm::native {

// The public interface and the attachment observer use separate vtables.
// The Runtime supplies form identity, actor storage and scene operations.
// Variant conversion and all native dispatch are shared with the test DLL.
template<class Runtime>
class OverrideProvider final : public IOverrideInterface,public IAddonAttachmentInterface {
    using Ref=RE::TESObjectREFR*;
    using Armor=RE::TESObjectARMO*;
    using Addon=RE::TESObjectARMA*;
    using Target=materials::Target;
    using Kind=materials::Kind;
    using Scope=materials::Scope;
    using Key=skee_u16;
    using Index=skee_u8;
    using Set=IOverrideInterface::SetVariant;
    using Get=IOverrideInterface::GetVariant;

    static void add(Ref ref, bool sex, const Target& t, Key key, Index index, Set& value,
        bool persist = true, bool immediate = false)
    {
        if (!ref) return;
        Property p;
        using namespace materials;
        switch (value.GetType()) {
        case Set::Type::Int: p = integer(key,value.Int(),index); break;
        case Set::Type::Float: p = number(key,value.Float(),index); break;
        case Set::Type::Bool: p = {key,index,5,value.Bool()}; break;
        case Set::Type::String: {
            const auto* path = value.String();
            if (!path || (key!=9 && key!=40)) return;
            p = string(key,path,index);
            break;
        }
        case Set::Type::TextureSet: if (key!=6) return; p = string(key,Runtime::identifier(value.TextureSet()),index); break;
        default: return;
        }
        // Native Add* records a registration. Set*Property is a direct,
        // temporary write. The Papyrus Add* wrappers have their own live path.
        Runtime::store(ref,sex,t,std::move(p),persist,immediate);
    }

    static bool fetch(Ref ref, bool sex, const Target& t, Key key, Index index, Get& out, bool live = false)
    {
        if (!ref) return false;
        auto p = Runtime::read(ref,sex,t,key,index,live);
        if (!p) return false;
        if (const auto* i = std::get_if<std::int32_t>(&p->data)) out.Int(*i);
        else if (const auto* f = std::get_if<float>(&p->data)) out.Float(*f);
        else if (const auto* b = std::get_if<bool>(&p->data)) out.Bool(*b);
        else if (const auto* s = std::get_if<std::string>(&p->data)) {
            if (key == 6) {
                auto* texture = Runtime::lookup(*s);
                if (!texture && (!live || !s->empty())) return false;
                out.TextureSet(texture);
            } else out.String(s->c_str());
        } else return false;
        return true;
    }

public:
    skee_u32 GetVersion() override {return kCurrentPluginVersion;}
    void Revert() override
    {
        for (auto kind : {Kind::node,Kind::armor,Kind::skin,Kind::weapon}) Runtime::clear(nullptr,kind);
    }
    void OnAttach(Ref ref,Armor item,Addon part,RE::NiAVObject* object,bool first,RE::NiNode*,RE::NiNode*) override
    {
        if (!ref || !item || !part || !object) return;
        const auto now=Runtime::immediateArmor();
        Runtime::applyObject(ref,object,first,item,part,now,Kind::armor);
        const auto mask=Runtime::mask(item) & Runtime::mask(part);
        if (mask) Runtime::applyObject(ref,object,first,item,part,now,Kind::skin,mask);
    }
    bool HasArmorAddonNode(Ref r,bool first,Armor a,Addon b,const char* n,bool debug) override
    {
        return Runtime::contains(r,Runtime::armor(a,b,n,first),debug);
    }
    bool HasArmorOverride(Ref r,bool sex,Armor a,Addon b,const char* n,Key k,Index i) override
    {
        return r && Runtime::read(r,sex,Runtime::armor(a,b,n),k,i).has_value();
    }
    void AddArmorOverride(Ref r,bool sex,Armor a,Addon b,const char* n,Key k,Index i,Set& v) override
    {
        add(r,sex,Runtime::armor(a,b,n),k,i,v);
    }
    bool GetArmorOverride(Ref r,bool sex,Armor a,Addon b,const char* n,Key k,Index i,Get& out) override
    {
        return fetch(r,sex,Runtime::armor(a,b,n),k,i,out);
    }
    void RemoveArmorOverride(Ref r,bool sex,Armor a,Addon b,const char* n,Key k,Index i) override
    {
        Runtime::remove(r,sex,Runtime::armor(a,b,n),Scope::node,k,i);
    }
    void SetArmorProperties(Ref r,bool now) override {Runtime::applyStored(r,Kind::armor,now);}
    void SetArmorProperty(Ref r,bool first,Armor a,Addon b,const char* n,Key k,Index i,Set& v,bool now) override
    {
        add(r,Runtime::isFemale(r),Runtime::armor(a,b,n,first),k,i,v,false,now);
    }
    bool GetArmorProperty(Ref r,bool first,Armor a,Addon b,const char* n,Key k,Index i,Get& out) override
    {
        return fetch(r,Runtime::isFemale(r),Runtime::armor(a,b,n,first),k,i,out,true);
    }
    void ApplyArmorOverrides(Ref r,Armor a,Addon b,RE::NiAVObject* obj,bool now) override
    {
        if (r && obj && a && b) Runtime::applyObject(r,obj,std::nullopt,a,b,now,Kind::armor);
    }
    void RemoveAllArmorOverrides() override {Runtime::clear(nullptr,Kind::armor);}
    void RemoveAllArmorOverridesByReference(Ref r) override {if (r) Runtime::clear(r,Kind::armor);}
    void RemoveAllArmorOverridesByArmor(Ref r,bool sex,Armor a) override
    {
        Runtime::remove(r,sex,Runtime::armor(a,nullptr,nullptr),Scope::item);
    }
    void RemoveAllArmorOverridesByAddon(Ref r,bool sex,Armor a,Addon b) override
    {
        Runtime::remove(r,sex,Runtime::armor(a,b,nullptr),Scope::addon);
    }
    void RemoveAllArmorOverridesByNode(Ref r,bool sex,Armor a,Addon b,const char* n) override
    {
        Runtime::remove(r,sex,Runtime::armor(a,b,n),Scope::node);
    }

    bool HasNodeOverride(Ref r,bool sex,const char* n,Key k,Index i) override
    {
        return r && Runtime::read(r,sex,Runtime::node(n),k,i).has_value();
    }
    void AddNodeOverride(Ref r,bool sex,const char* n,Key k,Index i,Set& v) override
    {
        add(r,sex,Runtime::node(n),k,i,v);
    }
    bool GetNodeOverride(Ref r,bool sex,const char* n,Key k,Index i,Get& out) override
    {
        return fetch(r,sex,Runtime::node(n),k,i,out);
    }
    void RemoveNodeOverride(Ref r,bool sex,const char* n,Key k,Index i) override
    {
        Runtime::remove(r,sex,Runtime::node(n),Scope::node,k,i);
    }
    void SetNodeProperties(Ref r,bool now) override {Runtime::applyStored(r,Kind::node,now);}
    void SetNodeProperty(Ref r,bool first,const char* n,Key k,Index i,Set& v,bool now) override
    {
        add(r,Runtime::isFemale(r),Runtime::node(n,first),k,i,v,false,now);
    }
    bool GetNodeProperty(Ref r,bool first,const char* n,Key k,Index i,Get& out) override
    {
        return fetch(r,Runtime::isFemale(r),Runtime::node(n,first),k,i,out,true);
    }
    void ApplyNodeOverrides(Ref r,RE::NiAVObject* obj,bool now) override
    {
        if (r && obj) Runtime::applyObject(r,obj,std::nullopt,nullptr,nullptr,now);
    }
    void RemoveAllNodeOverrides() override {Runtime::clear(nullptr,Kind::node);}
    void RemoveAllNodeOverridesByReference(Ref r) override {if (r) Runtime::clear(r,Kind::node);}
    void RemoveAllNodeOverridesByNode(Ref r,bool sex,const char* n) override
    {
        Runtime::remove(r,sex,Runtime::node(n),Scope::node);
    }

    bool HasSkinOverride(Ref r,bool sex,bool first,skee_u32 mask,Key k,Index i) override
    {
        return r && Runtime::read(r,sex,Runtime::skin(first,mask),k,i).has_value();
    }
    void AddSkinOverride(Ref r,bool sex,bool first,skee_u32 mask,Key k,Index i,Set& v) override
    {
        add(r,sex,Runtime::skin(first,mask),k,i,v);
    }
    bool GetSkinOverride(Ref r,bool sex,bool first,skee_u32 mask,Key k,Index i,Get& out) override
    {
        return fetch(r,sex,Runtime::skin(first,mask),k,i,out);
    }
    void RemoveSkinOverride(Ref r,bool sex,bool first,skee_u32 mask,Key k,Index i) override
    {
        Runtime::remove(r,sex,Runtime::skin(first,mask),Scope::node,k,i);
    }
    void SetSkinProperties(Ref r,bool now) override {Runtime::applyStored(r,Kind::skin,now);}
    void SetSkinProperty(Ref r,bool first,skee_u32 mask,Key k,Index i,Set& v,bool now) override
    {
        add(r,Runtime::isFemale(r),Runtime::skin(first,mask),k,i,v,false,now);
    }
    bool GetSkinProperty(Ref r,bool first,skee_u32 mask,Key k,Index i,Get& out) override
    {
        return fetch(r,Runtime::isFemale(r),Runtime::skin(first,mask),k,i,out,true);
    }
    void ApplySkinOverrides(Ref r,bool first,Armor a,Addon b,skee_u32 mask,RE::NiAVObject* obj,bool now) override
    {
        if (r && obj && a && b && materials::coversSkin(Runtime::mask(a),Runtime::mask(b),mask))
            Runtime::applyObject(r,obj,first,a,b,now,Kind::skin,mask);
    }
    void RemoveAllSkinOverrides() override {Runtime::clear(nullptr,Kind::skin);}
    void RemoveAllSkinOverridesByReference(Ref r) override {if (r) Runtime::clear(r,Kind::skin);}
    void RemoveAllSkinOverridesBySlot(Ref r,bool sex,bool first,skee_u32 mask) override
    {
        Runtime::remove(r,sex,Runtime::skin(first,mask),Scope::node);
    }
};

}  // namespace orm::native
