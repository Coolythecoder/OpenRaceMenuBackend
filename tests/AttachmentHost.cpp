// SPDX-License-Identifier: GPL-3.0-or-later
#include "DebugReports.h"
#include "interop/AttachmentWire.h"
#include "orm/interop/IPluginInterface.h"
#include <array>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <thread>

extern "C" __declspec(dllimport) AttachmentTrace* attachmentProbe(InterfaceExchangeMessage*);
extern "C" __declspec(dllimport) void attachmentState(RE::TESObjectREFR*,bool,const char*,AttachmentState*);
extern "C" __declspec(dllimport) void attachmentWorld(bool,bool);
extern "C" __declspec(dllimport) void attachmentUnload(RE::TESObjectREFR*);
extern "C" __declspec(dllimport) void attachmentTick();

namespace {
using Ref=RE::TESObjectREFR*;
using Object=RE::NiAVObject*;
#define CHECK(x) do {if (!(x)) throw std::runtime_error("Failed: " #x);} while(false)
AttachmentTrace* trace{};
IAttachmentInterface* api{};
Ref player{},npc{};
Object nested{};
bool callbackOK{};

AttachmentState get(Ref ref=nullptr,bool first=false,const char* name="Cape")
{
    AttachmentState found;
    attachmentState(ref ? ref : player,first,name,&found);
    return found;
}
Object put(Ref ref=nullptr,bool first=false,bool replace=true,const char* name="Cape")
{
    Object out{};
    const char* exclude[]{"Boots",nullptr,"boots"};
    char msg[48]{'x'};
    CHECK(api->AttachMesh(ref ? ref : player,"source.nif",name,first,replace,exclude,3,out,msg,sizeof(msg)));
    CHECK(out && !msg[0]);
    return out;
}
void reject(AttachmentFault fault)
{
    const auto before=get();
    trace->fault=fault;
    Object out=reinterpret_cast<Object>(1);
    std::array<char,5> error{'L','X','Y','Z','R'};
    CHECK(!api->AttachMesh(player,"source.nif","Cape",false,true,nullptr,0,out,&error[1],3));
    CHECK(!out && error.front()=='L' && error.back()=='R' && error[1] && !error[3]);
    const auto after=get();
    CHECK(before.group==after.group && before.holder==after.holder && before.marked==after.marked &&
          before.tracked==after.tracked && before.others==after.others);
}
void invalid()
{
    Object out=reinterpret_cast<Object>(1);
    const auto test=[&](Ref ref,const char* path,const char* name,const char** filter,unsigned count) {
        char single='x';
        return !api->AttachMesh(ref,path,name,false,true,filter,count,out,&single,1) && !single && !out;
    };
    const std::string big(1025,'f');
    const char* list[]{big.c_str()};
    const char* omitted[]{"BODY"};
    CHECK(test(nullptr,"a","b",nullptr,0) && test(player,nullptr,"b",nullptr,0));
    CHECK(test(player,"source.nif","",nullptr,0) && test(player,"source.nif",big.c_str(),nullptr,0));
    CHECK(test(player,big.c_str(),"b",nullptr,0) && test(player,"a","b",nullptr,1));
    CHECK(test(player,"source.nif","b",list,4097) && test(player,"source.nif","b",list,1));
    CHECK(test(player,"source.nif","b",omitted,1) && test(player,"absent.nif","b",nullptr,0));
    CHECK(!get().holder && !get().tracked && !trace->live && !api->DetachMesh(player,"Cape",false));
    bool denied{};
    std::thread([&]{
        denied=test(player,"source.nif","b",nullptr,0) && !api->DetachMesh(player,"b",false);
    }).join();
    CHECK(denied);
}
void replaceDuringMorph()
{
    callbackOK=api->AttachMesh(player,"source.nif","Cape",false,true,nullptr,0,nested,nullptr,0);
}
void nestedCallbacks()
{
    put();
    trace->onMorph=replaceDuringMorph;
    Object out{};
    CHECK(!api->AttachMesh(player,"source.nif","Cape",false,true,nullptr,0,out,nullptr,0));
    CHECK(!out && callbackOK && nested && get().group==nested && trace->live==1);
    callbackOK=false;
    trace->onMorph=[] {callbackOK=api->DetachMesh(player,"Cape",false);};
    CHECK(!api->AttachMesh(player,"source.nif","Cape",false,true,nullptr,0,out,nullptr,0));
    CHECK(!out && callbackOK && !get().holder && !trace->live);
    trace->onMorph=[] {api->Revert();};
    CHECK(!api->AttachMesh(player,"source.nif","Cape",false,true,nullptr,0,out,nullptr,0));
    CHECK(!out && !get().holder && !trace->live);
    trace->onMorph=[] {attachmentWorld(true,false);};
    CHECK(!api->AttachMesh(player,"source.nif","Cape",false,true,nullptr,0,out,nullptr,0));
    CHECK(!out && !get().tracked && !trace->live);
}
void cycle(unsigned i)
{
    auto previous=put();
    const auto prepared=trace->preparations;
    CHECK(put(player,false,false)==previous && trace->preparations==prepared);
    auto first=put(player,true);
    auto other=put(npc);
    CHECK(first==get(player,true).group && other==get(npc).group && previous==get().group);
    CHECK(get().tracked && get(player,true).tracked && get(npc).tracked);
    CHECK(api->DetachMesh(player,"Cape",true) && !get(player,true).holder && get().group==previous);
    put(player,false,true,"Hair");
    CHECK(get().marked==2 && trace->live==3);
    attachmentWorld(false,true);
    std::thread([]{api->Revert();}).join();
    CHECK(get().deferred==1 && !get().tracked);
    // An old, pending group must never satisfy an idempotent attach.
    const auto next=put(player,false,i%2==0);
    CHECK(next!=previous && get().group==next);
    attachmentTick();
    CHECK(get().group==next && get().others==1 && get().marked==1 && get().tracked);
    CHECK(!get(npc).group && !get(npc).holder && trace->live==2);
    api->Revert();
    CHECK(!get().group && get().holder && get().others==1 && !get().tracked);
    attachmentUnload(player);
    CHECK(!trace->live);
}
} // namespace

int main()
try {
    test_support::stderrReports();
    InterfaceExchangeMessage exchange{};
    trace=attachmentProbe(&exchange);
    CHECK(trace && exchange.interfaceMap);
    api=static_cast<IAttachmentInterface*>(exchange.interfaceMap->QueryInterface("attachment"));
    CHECK(api && api->GetVersion()==1 && !exchange.interfaceMap->RemoveInterface("Attachment"));
    player=static_cast<Ref>(trace->player);
    npc=static_cast<Ref>(trace->npc);
    invalid();
    reject(AttachmentFault::link);
    put();
    for (auto op:{AttachmentFault::insert,AttachmentFault::update,AttachmentFault::morph,AttachmentFault::material})
        reject(op);
    api->Revert();
    CHECK(!trace->live);
    nestedCallbacks();
    for (unsigned i=0;i<1024;++i) cycle(i);
    attachmentWorld(true,true);
    put();
    api->Revert();
    CHECK(get().others==1 && api->DetachMesh(player,"Other",false));
    CHECK(get().holder && !get().marked && !get().others);
    put();
    std::thread([]{api->Revert();}).join();
    attachmentWorld(true,false);
    const auto current=put();
    attachmentTick();
    CHECK(get().group==current && get().tracked);
    attachmentUnload(player);
    CHECK(!trace->live && !get().tracked && !trace->failures && trace->filtered>=4096);
    std::puts("Attachment v1 passed 1024 worker resets, view and owner isolation, rollback and reentrant callbacks.");
    return 0;
} catch (const std::exception& ex) {
    std::fprintf(stderr,"%s\n",ex.what());
    return 1;
}
