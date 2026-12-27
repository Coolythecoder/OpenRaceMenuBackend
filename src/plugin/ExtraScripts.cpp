#include "StateQueries.h"
#include "State.h"
#include "orm/Skeleton.h"
#include "orm/ExtraData.h"

namespace orm::plugin {
namespace {
using Tag = RE::StaticFunctionTag*;
using Ref = RE::TESObjectREFR*;
using Str = RE::BSFixedString;
using Int = std::int32_t;

template<class T>
RE::NiPointer<T> extra(Ref ref,bool first,const Str& node,const Str& key)
{
    return skeleton::nodeExtra(ref,first,node,key,[](RE::NiExtraData* data) {
        return RE::NiPointer<T>{netimmerse_cast<T*>(data)};
    });
}

template<class T,class Data>
std::vector<T> array(Tag,Ref ref,bool first,Str node,Str key)
{
    return skeleton::extraValues<T>(extra<Data>(ref,first,node,key).get());
}

Str destination(Tag,Ref ref,bool first,bool sex,Str node)
{
    if (!ref || node.empty()) return {};
    return Str(storedAppearance().destination({ref->GetFormID(),sex},first,node.c_str()));
}

bool changeDestination(Ref ref,bool first,bool sex,Str node,std::string_view parent)
{
    if (!ref || !ref->GetFormID() || node.empty()) return false;
    bool updated{};
    edit({ref->GetFormID(),sex},[&](auto& data) {
        updated=skeleton::setDestination(data,first,node.c_str(),parent);
    });
    if (updated) requestTransforms(ref->GetFormID());
    return updated;
}

void setDestination(Tag,Ref ref,bool first,bool sex,Str node,Str dest)
{
    changeDestination(ref,first,sex,node,dest.c_str());
}
}  // namespace

bool registerExtraScripts(RE::BSScript::IVirtualMachine* vm)
{
    vm->RegisterFunction("SetNodeDestination", "NiOverride", setDestination);
    vm->RegisterFunction("GetNodeDestination", "NiOverride", destination);
    vm->RegisterFunction("RemoveNodeDestination", "NiOverride", +[](Tag,Ref r,bool first,bool sex,Str n) {
        return changeDestination(r,first,sex,n,{});
    });
    vm->RegisterFunction("GetBooleanExtraData", "NiOverride", +[](Tag,Ref r,bool first,Str n,Str k) {
        return skeleton::extraValue<bool>(extra<RE::NiBooleanExtraData>(r,first,n,k).get());
    });
    vm->RegisterFunction("GetIntegerExtraData", "NiOverride", +[](Tag,Ref r,bool first,Str n,Str k) {
        return skeleton::extraValue<Int>(extra<RE::NiIntegerExtraData>(r,first,n,k).get());
    });
    vm->RegisterFunction("GetFloatExtraData", "NiOverride", +[](Tag,Ref r,bool first,Str n,Str k) {
        return skeleton::extraValue<float>(extra<RE::NiFloatExtraData>(r,first,n,k).get());
    });
    vm->RegisterFunction("GetStringExtraData", "NiOverride", +[](Tag,Ref r,bool first,Str n,Str k) {
        return skeleton::extraValue<Str>(extra<RE::NiStringExtraData>(r,first,n,k).get());
    });
    vm->RegisterFunction("GetFloatsExtraData", "NiOverride", array<float,RE::NiFloatsExtraData>);
    vm->RegisterFunction("GetIntegersExtraData", "NiOverride", array<Int,RE::NiIntegersExtraData>);
    vm->RegisterFunction("GetStringsExtraData", "NiOverride", array<Str,RE::NiStringsExtraData>);
    return true;
}

}  // namespace orm::plugin
