// SPDX-License-Identifier: GPL-3.0-or-later
#include "orm/OverrideProvider.h"
#include "orm/Text.h"
#include "interop/OverrideWire.h"
#include <map>

namespace {
using namespace orm;
using namespace orm::materials;
using Ref=RE::TESObjectREFR*;
using Object=RE::NiAVObject*;
using Armor=RE::TESObjectARMO*;
using Addon=RE::TESObjectARMA*;
using Key=skee_u16;
using Index=skee_u8;
using ID=std::pair<Ref,bool>;

std::array<std::max_align_t,6> objects{};
OverrideTrace trace{&objects[0],&objects[1],&objects[2],&objects[3],&objects[4],&objects[5]};
std::map<ID,AppearanceData> saved;
std::map<ID,Temporary> previewRows;

struct Runtime {
    static bool isFemale(Ref ref) {return ref==trace.actor;}
    static bool immediateArmor() {return true;}
    static unsigned mask(Armor a) {return a==trace.armor ? 0x188U : 0U;}
    static unsigned mask(Addon b) {return b==trace.addon ? 0x408U : 0U;}
    static std::string identifier(RE::BGSTextureSet* set) {return set==trace.texture ? "Test.esp|11" : "";}
    static RE::BGSTextureSet* lookup(const std::string& id)
    {
        return id=="Test.esp|11" ? static_cast<RE::BGSTextureSet*>(trace.texture) : nullptr;
    }
    static Target armor(Armor a,Addon b,const char* name,bool first=false)
    {
        return {Kind::armor,a==trace.armor?"Test.esp|22":"",b==trace.addon?"Test.esp|33":"",
            name ? name : "",0,first};
    }
    static Target node(const char* name,bool first=false) {return {Kind::node,{},{},name?name:"",0,first};}
    static Target skin(bool first,unsigned mask) {return {Kind::skin,{},{},{},mask,first};}
    static void store(Ref ref,bool sex,const Target& t,Property p,bool persist,bool immediate)
    {
        if (persist) record(saved[{ref,sex}],t,std::move(p));
        else {
            setTemporary(previewRows[{ref,sex}],t,std::move(p));
            trace.now=immediate;
        }
    }
    static bool contains(Ref ref,const Target& t,bool debug)
    {
        trace.debug=debug;
        return ref==trace.actor && t==armor(static_cast<Armor>(trace.armor),
            static_cast<Addon>(trace.addon),"Sleeve",true);
    }
    static std::optional<Property> read(Ref r,bool sex,const Target& t,Key key,Index index,bool current=false)
    {
        const ID id{r,sex};
        if (current) {
            if (key==6 && t.node=="runtime set") return string(6,"");
            const auto& rows=previewRows[id];
            auto query=t;
            query.node=lower(query.node);
            if (const auto it=rows.find(query);it!=rows.end())
                if (const auto* item=get(it->second,key,index)) return *item;
        } else {
            if (const auto* rows=get(saved[id],t))
                if (const auto* item=get(*rows,key,index)) return *item;
        }
        return {};
    }
    static void remove(Ref ref,bool sex,const Target& t,Scope scope,std::optional<Key> key={},Index index=255)
    {
        if (ref) erase(saved[{ref,sex}],t,scope,key,index);
    }
    static void clear(Ref ref,Kind kind)
    {
        ++trace.cleared[static_cast<unsigned>(kind)];
        for (auto& [id,data]:saved) if (!ref || id.first==ref) erase(data,Target{kind},Scope::kind);
    }
    static void applyStored(Ref ref,Kind kind,bool immediate)
    {
        ++trace.submitted[static_cast<unsigned>(kind)];
        trace.ref=ref;
        trace.now=immediate;
    }
    static void applyObject(Ref ref,Object object,std::optional<bool> first,Armor item,Addon part,bool immediate,
        Kind kind=Kind::node,unsigned mask=0)
    {
        ++trace.applied[static_cast<unsigned>(kind)];
        trace.ref=ref;
        trace.object=object;
        trace.first=first.value_or(false);
        trace.item=item;
        trace.part=part;
        trace.now=immediate;
        trace.mask=mask;
    }
};
native::OverrideProvider<Runtime> api;
}  // namespace

extern "C" __declspec(dllexport) IPluginInterface* overrideProbe() {return &api;}
extern "C" __declspec(dllexport) IAddonAttachmentInterface* overrideObserver() {return &api;}
extern "C" __declspec(dllexport) const OverrideTrace* overrideTrace() {return &trace;}
extern "C" __declspec(dllexport) bool overrideReload()
try {
    auto restored=saved;
    for (auto& [id,data]:restored) {
        const auto text=serializeAppearance(data);
        data=parseAppearance(text);
        if (data!=saved.at(id) || text!=serializeAppearance(data)) return false;
    }
    saved.swap(restored);
    previewRows.clear();
    return true;
} catch (...) {return false;}
