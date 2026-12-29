// SPDX-License-Identifier: GPL-3.0-or-later
#include "orm/OverlayProvider.h"
#include "interop/OverlayWire.h"

#include <algorithm>
#include <array>

namespace {
using namespace orm::overlays;
std::array<std::max_align_t,10> objects{};
OverlayTrace trace{&objects[0],&objects[1],&objects[2],&objects[3],&objects[4],&objects[5],
    &objects[6],&objects[7],&objects[8],&objects[9]};
thread_local bool prepared{};
orm::materials::Settings config{{8,7,6,5},{4,3,2,1}};

void copy(std::array<char,48>& out,const char* value)
{
    out.fill(0);
    if (value) std::copy_n(value,std::min(std::string_view(value).size(),out.size()-1),out.begin());
}

void record(const char* action,Ref ref,Node* root=nullptr,void* source=nullptr,
    unsigned first=0,unsigned second=0,bool diffuse=false,bool immediate=false)
{
    copy(trace.action,action);
    trace.ref=ref;
    trace.parent=root;
    trace.source=source;
    trace.first=first;
    trace.second=second;
    trace.diffuse=diffuse;
    trace.immediate=immediate;
}

Provider api({
    []()->const orm::materials::Settings& {return config;},
    [](Ref ref) {
        if (ref==trace.player) return Membership::player;
        if (ref!=trace.npc) return Membership::missing;
        return trace.enabled ? Membership::member : Membership::absent;
    },
    [](Ref ref,bool enable,bool immediate) {
        record(enable?"enable":"disable",ref,nullptr,nullptr,0,0,false,immediate);
        ++trace.changes;
        trace.enabled=enable;
    },
    [](Ref ref) {if (ref==trace.npc) {++trace.erases;trace.enabled=false;}},
    [] {trace.enabled=false;++trace.reverts;},
    [](Ref ref,Region region,const char* name,unsigned first,unsigned second,bool diffuse,bool immediate) {
        record(region==Region::head ? "head" : region==Region::body ? "body" : "all",
            ref,nullptr,nullptr,first,second,diffuse,immediate);
        copy(trace.name,name);
    },
    [](Action action,const char* name,const char* file,Ref ref,Shape* source,Node* root,Set* set,bool diffuse) {
        const auto kind=action==Action::install ? "install" : action==Action::remove ? "remove" :
            action==Action::reset ? "reset" : "relink";
        if (action==Action::remove && name && std::string_view(name)=="Body [Ovl0]" && root==trace.root)
            prepared=false;
        record(kind,ref,root,source,0,0,diffuse);
        trace.textures=set;
        copy(trace.name,name);
        copy(trace.path,file);
    },
    [](Ref ref,Node* root,Object* object,Batch normal,Batch spells,bool relink) {
        record(relink ? "relink all" : "setup",ref,root,object,normal.count,spells.count);
        copy(trace.name,normal.format.c_str());
        copy(trace.path,normal.path.c_str());
        copy(trace.extra,spells.format.c_str());
        copy(trace.extraPath,spells.path.c_str());
    },
    [](Ref ref,Node* root,Object* object,unsigned armor,unsigned addon,bool relink) {
        record(relink ? "rebuild" : "build",ref,root,object,armor,addon);
    },
    [](Armor item) {return item==trace.armor ? 0x182U : 0U;},
    [](Addon part) {return part==trace.addon ? 0x402U : 0U;},
    [](const char*) {++trace.failures;},
    [](Ref ref,PreviewAction action) {
        if (ref!=trace.other) return false;
        record(action==PreviewAction::apply ? "preview" : "clear preview",ref);
        return true;
    }
});
}  // namespace

extern "C" __declspec(dllexport) IPluginInterface* overlayProbe() {return &api;}
extern "C" __declspec(dllexport) bool overlayHasInstallers() {return api.hasInstallers();}
extern "C" __declspec(dllexport) const OverlayTrace* overlayTrace() {return &trace;}
extern "C" __declspec(dllexport) IAddonAttachmentInterface* overlayObserver() {return &api;}
extern "C" __declspec(dllexport) void overlayDeliver(RE::TESObjectREFR* actor,RE::NiAVObject* node)
{
    const auto previous=prepared;
    prepared=true;
    api.installed(actor,node,[]{return prepared;});
    prepared=previous;
}
extern "C" __declspec(dllexport) void overlayConfigure(bool enabled,bool playerOnly)
{
    config.enabled=enabled;
    config.playerOnly=playerOnly;
}
extern "C" __declspec(dllexport) bool overlayBlank(const char* expected)
{
    return expected && api.blankTexture()==expected;
}
