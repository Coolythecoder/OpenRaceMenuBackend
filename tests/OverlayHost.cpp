// SPDX-License-Identifier: GPL-3.0-or-later
#include "interop/OverlayWire.h"
#include "orm/interop/IPluginInterface.h"

#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>

extern "C" __declspec(dllimport) IPluginInterface* overlayProbe();
extern "C" __declspec(dllimport) const OverlayTrace* overlayTrace();
extern "C" __declspec(dllimport) IAddonAttachmentInterface* overlayObserver();
extern "C" __declspec(dllimport) void overlayDeliver(RE::TESObjectREFR*,RE::NiAVObject*);
extern "C" __declspec(dllimport) void overlayConfigure(bool,bool);
extern "C" __declspec(dllimport) bool overlayBlank(const char*);
extern "C" __declspec(dllimport) bool overlayHasInstallers();

namespace {
using Ref=RE::TESObjectREFR*;
using Node=RE::NiNode*;
using Object=RE::NiAVObject*;
using Mesh=RE::BSGeometry*;
using Tex=RE::BGSTextureSet*;

// Independent declaration in the order used by the concrete v2 producer.
struct Client : IOverlayInterface,IAddonAttachmentInterface {
    virtual void SetupOverlay(unsigned,const char*,const char*,unsigned,const char*,const char*,Ref,Node,Object)=0;
    virtual void UninstallOverlay(const char*,Ref,Node)=0;
    virtual void InstallOverlay(const char*,const char*,Ref,Mesh,Node,Tex)=0;
    virtual void ResetOverlay(const char*,Ref,Mesh,Node,Tex,bool)=0;
    virtual std::string& GetDefaultTexture()=0;
    virtual void SetDefaultTexture(const std::string&)=0;
    virtual void RelinkOverlay(const char*,Ref,Mesh,Node)=0;
    virtual void RelinkOverlays(unsigned,const char*,unsigned,const char*,Ref,Node,Object)=0;
    virtual void BuildOverlays(unsigned,unsigned,Ref,Node,Object)=0;
    virtual void RebuildOverlays(unsigned,unsigned,Ref,Node,Object)=0;
};

void check(bool ok,const char* why) {if (!ok) throw std::runtime_error(why);}
Client* api{};
unsigned called{},late{},nested{},depth{};
bool clean=true;
std::array<std::max_align_t,20> other{};
void after(Ref,Object) {++late;}
void changed(Ref ref,Object node)
{
    ++called;
    clean&=api->UnregisterInstallCallback("a");
    clean&=api->UnregisterInstallCallback("z");
    clean&=api->RegisterInstallCallback("z",after);
    overlayDeliver(ref,node);
}
void removePending(Ref ref,Object)
{
    api->UninstallOverlay("Body [Ovl0]",ref,static_cast<Node>(overlayTrace()->root));
}
void thrower(Ref,Object) {throw 7;}
void deep(Ref ref,Object)
{
    ++nested;
    if (depth+1<other.size()) {
        ++depth;
        overlayDeliver(ref,reinterpret_cast<Object>(&other[depth]));
        --depth;
    }
}
void threaded(Ref,Object)
{
    bool done=false;
    std::thread remover([&] {done=api->UnregisterInstallCallback("thread");});
    remover.join();
    clean&=done;
}

void notifications(Ref ref,Object node)
{
    check(!api->RegisterInstallCallback(nullptr,after) && !api->RegisterInstallCallback("",after) &&
        !api->RegisterInstallCallback("x",nullptr) && !api->UnregisterInstallCallback("missing"),"Invalid keys");
    for (unsigned i=0;i<2048;++i) {
        check(api->RegisterInstallCallback("a",changed) && api->RegisterInstallCallback("z",after) &&
            !api->RegisterInstallCallback("z",changed),"Registration");
        overlayDeliver(ref,node);
        check(called==i+1 && late==i && clean,"Stale callback escaped its delivery");
        overlayDeliver(ref,node);
        check(late==i+1 && api->UnregisterInstallCallback("z"),"Next delivery");
    }
    check(!overlayHasInstallers(),"Removed installers still defer loading");
    check(api->RegisterInstallCallback("thread",threaded) && overlayHasInstallers(),"Thread registration");
    overlayDeliver(ref,node);
    check(clean && !overlayHasInstallers() && !api->UnregisterInstallCallback("thread"),"Callback held registration lock");
    check(api->RegisterInstallCallback("deep",deep),"Depth registration");
    overlayDeliver(ref,node);
    check(nested==16 && !depth && api->UnregisterInstallCallback("deep"),"Nested delivery bound");
    check(api->RegisterInstallCallback("bad",thrower) && api->RegisterInstallCallback("next",after),"Thrower");
    overlayDeliver(ref,node);
    check(overlayTrace()->failures==1 && late==2049 && api->UnregisterInstallCallback("next") &&
        api->UnregisterInstallCallback("bad"),"Error isolation");
    check(api->RegisterInstallCallback("a",removePending) && api->RegisterInstallCallback("z",after),"Install listeners");
    overlayDeliver(ref,node);
    check(late==2049 && api->UnregisterInstallCallback("a"),"Removed overlay reached a later listener");
    overlayDeliver(ref,node);
    check(late==2050 && api->UnregisterInstallCallback("z"),"Replacement did not notify remaining listener");
}
}  // namespace

int main()
try {
    api=static_cast<Client*>(overlayProbe());
    auto* observer=static_cast<IAddonAttachmentInterface*>(api);
    check(api && api->GetVersion()==2 && observer==overlayObserver() &&
        reinterpret_cast<std::uintptr_t>(observer)-reinterpret_cast<std::uintptr_t>(api)==8,"Overlay v2 layout");
    const auto& t=*overlayTrace();
    const auto npc=static_cast<Ref>(t.npc),player=static_cast<Ref>(t.player);
    const auto parent=static_cast<Node>(t.root),skeleton=static_cast<Node>(t.skeleton);
    const auto shape=static_cast<Mesh>(t.shape);
    const auto node=static_cast<Object>(t.node);
    const auto set=static_cast<Tex>(t.set);
    const auto action=[&](std::string_view key){return key==t.action.data() && t.ref==npc;};
    const auto target=[&](std::string_view key){return action(key) && t.parent==parent && t.source==node;};
    check(api->HasOverlays(player) && !api->HasOverlays(npc) && !api->HasOverlays(nullptr),"Membership");
    api->AddOverlays(player);
    api->AddOverlays(static_cast<Ref>(t.other));
    api->RemoveOverlays(nullptr);
    check(!t.changes,"Player and missing references");
    api->AddOverlays(static_cast<Ref>(t.other),false);
    check(std::string_view(t.action.data())=="preview" && !t.changes,"Missing preview refresh");
    api->EraseOverlays(static_cast<Ref>(t.other),false);
    check(std::string_view(t.action.data())=="clear preview" && !t.erases,"Preview reset used ordinary overlays");
    api->AddOverlays(npc);
    check(action("enable") && t.immediate && api->HasOverlays(npc),"Enable");
    api->RemoveOverlays(npc,false);
    check(action("disable") && !t.immediate && !api->HasOverlays(npc),"Disable");
    api->AddOverlays(npc,false);
    api->RevertOverlays(npc,true,false);
    check(action("all") && t.diffuse && !t.immediate,"Revert");
    api->RevertHeadOverlays(npc,false,true);
    check(action("head") && !t.diffuse && t.immediate && !t.name[0],"Head reset");
    api->RevertOverlay(npc,"mark",127,99,true,false);
    check(action("body") && t.first==127 && t.second==99 && t.diffuse && !t.immediate,"Body masks");
    api->RevertHeadOverlay(npc,"nose",5,4,false,true);
    check(action("head") && t.first==5 && t.second==4 && !t.diffuse && t.immediate &&
        std::string_view(t.name.data())=="nose","Part and shader");
    api->EraseOverlays(npc,false);
    check(action("all") && t.diffuse && !t.immediate && t.erases==1 && !api->HasOverlays(npc),"Erase");
    using Type=Client::OverlayType;
    using Place=Client::OverlayLocation;
    constexpr const char* regions[]{"Body","Hands","Feet","Face"};
    for (unsigned i=0;i<8;++i) {
        const auto type=i<4 ? Type::Normal : Type::Spell;
        const auto place=static_cast<Place>(i%4);
        const auto label=std::string(regions[i%4])+(i<4 ? " [Ovl{}]" : " [SOvl{}]");
        check(api->GetOverlayCount(type,place)==8-i && label==api->GetOverlayFormat(type,place),"Count and label");
    }
    check(!api->GetOverlayCount(static_cast<Type>(2),Place::Body) &&
        !api->GetOverlayFormat(Type::Spell,static_cast<Place>(4)),"Unknown type or location");
    auto& path=api->GetDefaultTexture();
    const auto original=path;
    const std::string custom="textures\\effects\\overlay-test.dds";
    api->SetDefaultTexture(custom);
    api->SetDefaultTexture("textures\\..\\invalid.dds");
    check(&api->GetDefaultTexture()==&path && path==custom && overlayBlank(custom.c_str()),"Default selection");
    api->SetDefaultTexture("");
    check(path.empty() && overlayBlank(original.c_str()),"Empty default fallback");
    api->SetDefaultTexture(original);
    api->SetupOverlay(3,"a.nif","A{}",2,"s.nif","S{}",npc,parent,node);
    check(target("setup") && t.first==3 && t.second==2 && std::string_view(t.name.data())=="A{}" &&
        std::string_view(t.path.data())=="a.nif" && std::string_view(t.extra.data())=="S{}" &&
        std::string_view(t.extraPath.data())=="s.nif","Setup");
    api->InstallOverlay("A","A.nif",npc,shape,parent,set);
    check(action("install") && t.parent==parent && t.source==shape && t.textures==set &&
        std::string_view(t.path.data())=="A.nif","Install");
    api->ResetOverlay("A",npc,shape,parent,set,true);
    check(action("reset") && t.source==shape && t.textures==set && t.diffuse && !t.path[0],"Reset");
    api->RelinkOverlay("A",npc,shape,parent);
    check(action("relink") && t.source==shape && !t.textures,"Relink");
    api->UninstallOverlay("A",npc,skeleton);
    check(action("remove") && t.parent==skeleton && !t.source,"Root-specific uninstall");
    api->RelinkOverlays(9,"B{}",3,"C{}",npc,parent,node);
    check(target("relink all") && t.first==9 && t.second==3 && std::string_view(t.extra.data())=="C{}" &&
        !t.path[0] && !t.extraPath[0],"Relink groups");
    api->BuildOverlays(2,7,npc,parent,node);
    check(target("build") && t.first==2 && t.second==7,"Build");
    api->RebuildOverlays(555,333,npc,parent,node);
    check(target("rebuild") && t.first==555 && t.second==333,"Rebuild");
    const auto attach=[&](Node root) {
        observer->OnAttach(npc,static_cast<RE::TESObjectARMO*>(t.armor),static_cast<RE::TESObjectARMA*>(t.addon),
            node,root!=nullptr,skeleton,root);
    };
    attach(parent);
    check(target("rebuild"),"Player-only membership");
    api->AddOverlays(npc);
    attach(parent);
    check(target("build") && t.first==0x182 && t.second==0x402,"Observer arguments");
    api->Revert();
    check(!api->HasOverlays(npc) && t.reverts==1 && api->HasOverlays(player),"Membership revert");
    overlayConfigure(false,false);
    attach(nullptr);
    check(t.parent==parent,"Disabled");
    overlayConfigure(true,false);
    attach(nullptr);
    check(action("build") && t.parent==skeleton,"Fallback root");
    notifications(npc,node);
    std::cout<<"Overlay v2 client exercised public slots, concrete extensions and attachment observer. "
             <<called<<" callback replacements passed.\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
