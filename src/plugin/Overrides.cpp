#include "Visuals.h"
#include "Resources.h"
#include "orm/OverrideProvider.h"

namespace orm::plugin::visuals {
namespace {

struct Runtime {
    static bool isFemale(Ref ref)
    {
        auto* actor=ref ? ref->As<RE::Actor>() : nullptr;
        return actor && subject(*actor).female;
    }
    static bool immediateArmor() {return settings().immediateArmor;}
    static auto mask(Armor item) {return item->GetSlotMask().underlying();}
    static auto mask(Addon part) {return part->GetSlotMask().underlying();}
    static std::string identifier(RE::BGSTextureSet* set) {return visuals::identifier(set);}
    static auto* lookup(const std::string& id)
    {
        auto* form=assetForm(id);
        return form ? form->As<RE::BGSTextureSet>() : nullptr;
    }
    static void store(Ref ref,bool sex,const Target& t,Property p,bool persist,bool immediate)
    {
        if (!ref->GetFormID() || ref->IsDeleted()) return;
        if (persist) edit({ref->GetFormID(),sex},[&](auto& data){record(data,t,std::move(p));});
        else write(ref,sex,t,std::move(p),false,immediate);
    }
    static Target armor(Armor a,Addon b,const char* name,bool first=false) {return visuals::armor(a,b,name,first);}
    static Target node(const char* name,bool first=false) {return visuals::node(name,first);}
    static constexpr auto skin=visuals::skin;
    static constexpr auto contains=visuals::contains;
    static constexpr auto clear=visuals::clear;
    static constexpr auto applyStored=visuals::applyStored;
    static std::optional<Property> read(Ref r,bool sex,const Target& t,Key key,Index index,bool live=false)
    {
        return visuals::read(r,sex,t,key,index,live);
    }
    static void remove(Ref r,bool sex,const Target& t,Scope scope,std::optional<Key> key={},Index index=255)
    {
        visuals::remove(r,sex,t,scope,key,index);
    }
    static void applyObject(Ref ref,RE::NiAVObject* obj,std::optional<bool> first,Armor item,Addon addon,bool now,
        Kind kind=Kind::node,std::uint32_t slots=0)
    {
        visuals::applyObject(ref,obj,first,item,addon,now,kind,slots);
    }
};

native::OverrideProvider<Runtime> service;
}  // namespace

IOverrideInterface& overrides() {return service;}

}  // namespace orm::plugin::visuals
