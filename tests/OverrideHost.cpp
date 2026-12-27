// SPDX-License-Identifier: GPL-3.0-or-later
#include "interop/OverrideWire.h"
#include "orm/interop/IPluginInterface.h"

#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>

extern "C" __declspec(dllimport) IPluginInterface* overrideProbe();
extern "C" __declspec(dllimport) IAddonAttachmentInterface* overrideObserver();
extern "C" __declspec(dllimport) const OverrideTrace* overrideTrace();
extern "C" __declspec(dllimport) bool overrideReload();

namespace {
using API=IOverrideInterface;
using Texture=RE::BGSTextureSet;
struct Client : API,IAddonAttachmentInterface {};
void check(bool ok,const char* why) {if (!ok) throw std::runtime_error(why);}

struct Value final : API::SetVariant {
    Type type{};
    int i{};
    float f{};
    bool b{};
    const char* s{};
    Texture* t{};
    Type GetType() override {return type;}
    skee_i32 Int() override {return i;}
    float Float() override {return f;}
    bool Bool() override {return b;}
    const char* String() override {return s;}
    Texture* TextureSet() override {return t;}
};
struct Result final : API::GetVariant {
    unsigned calls{};
    int i{};
    float f{};
    bool b{};
    std::string s;
    const Texture* t{};
    void Int(skee_i32 v) override {++calls;i=v;}
    void Float(float v) override {++calls;f=v;}
    void Bool(bool v) override {++calls;b=v;}
    void String(const char* v) override {++calls;s=v;}
    void TextureSet(const Texture* v) override {++calls;t=v;}
};
}  // namespace

int main()
try {
    using Type=Value::Type;
    auto* api=static_cast<Client*>(overrideProbe());
    auto* observer=static_cast<IAddonAttachmentInterface*>(api);
    check(api && api->GetVersion()==2 && observer==overrideObserver() &&
        reinterpret_cast<std::uintptr_t>(observer)-reinterpret_cast<std::uintptr_t>(api)==8,"Override v2 layout");
    const auto& t=*overrideTrace();
    auto* actor=static_cast<RE::TESObjectREFR*>(t.actor);
    auto* other=static_cast<RE::TESObjectREFR*>(t.other);
    auto* armor=static_cast<RE::TESObjectARMO*>(t.armor);
    auto* addon=static_cast<RE::TESObjectARMA*>(t.addon);
    auto* object=static_cast<RE::NiAVObject*>(t.node);
    auto* texture=static_cast<Texture*>(t.texture);
    check(api->HasArmorAddonNode(actor,true,armor,addon,"Sleeve",true) && t.debug &&
        !api->HasArmorAddonNode(actor,false,armor,addon,"Sleeve",false) && !t.debug,"Armor node query");
    Value value;
    Result result;
    value.type=Type::TextureSet;
    value.t=texture;
    api->AddArmorOverride(actor,true,armor,addon,"Sleeve",6,0,value);
    check(api->GetArmorOverride(actor,true,armor,addon,"sleeve",6,255,result) && result.t==texture,
        "Stored texture set and ignored index");
    check(api->GetNodeProperty(actor,false,"runtime set",6,255,result) && !result.t && result.calls==2,
        "Runtime texture has no game form");
    value.type=Type::String;
    value.s="textures\\effects\\face.dds";
    api->AddNodeOverride(actor,true,"Face",9,1,value);
    check(api->GetNodeOverride(actor,true,"Face",9,1,result) && result.s==value.s &&
        !api->HasNodeOverride(actor,true,"Face",9,2),"Indexed texture");
    value.s="..\\outside.dds";
    api->AddNodeOverride(actor,true,"Face",9,1,value);
    check(api->GetNodeOverride(actor,true,"Face",9,1,result) && result.s=="textures\\effects\\face.dds",
        "Malformed path replaced a valid override");
    value.type=Type::Bool;
    value.b=true;
    api->AddSkinOverride(actor,true,false,8,20,2,value);
    check(api->GetSkinOverride(actor,true,false,8,20,2,result) && result.b && result.calls==5 &&
        !api->GetSkinOverride(actor,true,true,8,20,2,result) && result.calls==5,"Boolean and first person");
    api->RemoveSkinOverride(actor,true,false,8,20,2);
    check(!api->HasSkinOverride(actor,true,false,8,20,2),"Skin removal");

    for (unsigned i=0;i<1024;++i) {
        const auto first=bool(i%2);
        value.type=Type::Float;
        value.f=.25F;
        api->AddArmorOverride(actor,true,armor,addon,"Sleeve",8,255,value);
        api->AddSkinOverride(actor,true,first,8,8,255,value);
        api->AddNodeOverride(actor,true,"Face",8,255,value);
        value.f=.625F;
        api->SetArmorProperty(actor,first,armor,addon,"Sleeve",8,255,value,true);
        check(t.now && api->GetArmorProperty(actor,first,armor,addon,"Sleeve",8,0,result) && result.f==.625F &&
            !api->GetArmorProperty(actor,!first,armor,addon,"Sleeve",8,0,result),"Live armor");
        api->SetNodeProperty(actor,first,"Face",8,255,value,false);
        check(!t.now && api->GetNodeProperty(actor,first,"Face",8,0,result) && result.f==.625F,"Live node");
        api->SetSkinProperty(actor,first,8,8,255,value,true);
        check(t.now && api->GetSkinProperty(actor,first,8,8,0,result) && result.f==.625F,"Live skin");
        check(overrideReload(),"Appearance serialization");
        check(!api->GetArmorProperty(actor,first,armor,addon,"Sleeve",8,0,result) &&
            !api->GetNodeProperty(actor,first,"Face",8,0,result) && !api->GetSkinProperty(actor,first,8,8,0,result),
            "Temporary preview survived reload");
        check(api->GetArmorOverride(actor,true,armor,addon,"Sleeve",8,0,result) && result.f==.25F &&
            api->GetNodeOverride(actor,true,"Face",8,0,result) && result.f==.25F &&
            api->GetSkinOverride(actor,true,first,8,8,0,result) && result.f==.25F,"Stored values changed");
        check(!api->HasSkinOverride(actor,true,first,0x188,8,0) &&
            !api->HasNodeOverride(actor,false,"Face",8,0) &&
            !api->HasArmorOverride(other,true,armor,addon,"Sleeve",8,0),"Slot, sex or owner leak");
        observer->OnAttach(actor,armor,addon,object,first,nullptr,nullptr);
        check(t.applied[2]==i+1 && t.applied[1]==i+1 && t.item==armor && t.part==addon &&
            t.first==first && t.mask==8 && t.now && t.object==object && t.ref==actor,"Attachment routing");
    }
    api->ApplySkinOverrides(actor,true,armor,addon,0x180,object,true);
    check(t.applied[1]==1024,"Unrelated slot");
    for (auto mask:{0x188U,0x408U,0x400U,0x588U}) {
        api->ApplySkinOverrides(actor,true,armor,addon,mask,object,true);
        check(t.applied[1]==1024,"A partial armor or addon match reached the skin applicator");
    }
    api->ApplySkinOverrides(actor,false,armor,addon,8,object,false);
    check(t.applied[1]==1025 && t.mask==8 && !t.first && !t.now,"Apply skin");
    api->ApplyArmorOverrides(actor,armor,addon,object,false);
    check(t.applied[2]==1025 && !t.now && t.item==armor && t.part==addon,"Apply armor");
    api->ApplyNodeOverrides(actor,object,true);
    check(t.applied[0]==1 && t.now && !t.item && !t.part && t.object==object,"Standalone object");
    api->SetArmorProperties(actor,false);
    api->SetNodeProperties(actor,true);
    api->SetSkinProperties(actor,false);
    check(t.submitted==std::array<unsigned,4>{1,1,1,0} && !t.now,"Stored apply request");
    api->RemoveArmorOverride(actor,true,armor,addon,"Sleeve",6,0);
    api->RemoveNodeOverride(actor,true,"Face",9,1);
    api->RemoveAllSkinOverridesBySlot(actor,true,false,8);
    check(!api->HasArmorOverride(actor,true,armor,addon,"Sleeve",6,0) &&
        !api->HasNodeOverride(actor,true,"Face",9,1) && !api->HasSkinOverride(actor,true,false,8,8,0) &&
        api->HasSkinOverride(actor,true,true,8,8,255),"Scoped removal");
    value.type=Type::Int;
    value.i=0x4A90CF;
    api->AddNodeOverride(other,false,"Face",7,255,value);
    api->RemoveAllNodeOverridesByNode(actor,true,"Face");
    api->RemoveAllArmorOverridesByNode(actor,true,armor,addon,"Sleeve");
    check(!api->HasNodeOverride(actor,true,"Face",8,255) &&
        !api->HasArmorOverride(actor,true,armor,addon,"Sleeve",8,255),"By node");
    api->AddArmorOverride(actor,false,armor,addon,"Sleeve",7,255,value);
    api->RemoveAllArmorOverridesByAddon(actor,false,armor,addon);
    check(!api->HasArmorOverride(actor,false,armor,addon,"Sleeve",7,255),"By add-on");
    api->AddArmorOverride(actor,false,armor,addon,"Sleeve",7,255,value);
    api->RemoveAllArmorOverridesByArmor(actor,false,armor);
    check(!api->HasArmorOverride(actor,false,armor,addon,"Sleeve",7,255),"By armor");
    api->RemoveAllArmorOverridesByReference(actor);
    api->RemoveAllSkinOverridesByReference(actor);
    api->RemoveAllNodeOverridesByReference(actor);
    check(!api->HasSkinOverride(actor,true,true,8,8,0) && api->GetNodeOverride(other,false,"Face",7,255,result)
        && result.i==value.i,"Other actor's tint changed");
    api->RemoveAllArmorOverrides();
    api->RemoveAllSkinOverrides();
    api->RemoveAllNodeOverrides();
    check(!api->HasNodeOverride(other,false,"Face",7,255),"Global removal");
    api->Revert();
    check(t.cleared==std::array<unsigned,4>{3,3,3,1},"Clearing all kinds");
    std::cout<<"Override v2 client passed 1024 memory reloads, live isolation and attachment calls.\n";
    return 0;
} catch (const std::exception& ex) {
    std::cerr<<ex.what()<<'\n';
    return 1;
}
