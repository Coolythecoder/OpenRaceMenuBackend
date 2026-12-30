// SPDX-License-Identifier: GPL-3.0-or-later
#include "orm/PresetSelection.h"
#include "orm/Materials.h"
#include "orm/PresetRepair.h"

#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using namespace orm;
namespace sel=orm::selection;

void check(bool ok,const char* message)
{
    if (!ok) throw std::runtime_error(message);
}

void reject(auto work)
{
    try {work();} catch (const std::invalid_argument&) {return;}
    throw std::runtime_error("Expected unavailable or unsafe selection to fail");
}

// All IDs here are synthetic. PNAM deliberately differs from the input
// ordinals. The donor's first plugin slot now belongs to an unrelated mod.
std::optional<sel::ResolvedPart> resolve(const FormKey& key)
{
    if (key.plugin=="Missing.esp") return {};
    if (key.editorId=="BrowRecord") return sel::ResolvedPart{6,"brows.tri",0x02000106,"Brows.esp"};
    const auto id=key.localId&0xFFF;
    if (id<0x100 || id>0x107) throw std::invalid_argument("Invalid simulated form");
    const auto type=id-0x100;
    if (key.plugin=="Skyrim.esm")
        return sel::ResolvedPart{type,type==1?"meshes/actors/base.tri":"",id,key.plugin,32};
    if (key.plugin=="Imported.esl")
        return sel::ResolvedPart{type,type==1?"actors/new.tri":"",0xFE002000|id,key.plugin,64};
    throw std::invalid_argument("Unexpected plugin");
}

Preset player()
{
    Preset p;
    p.mods={{0,"Skyrim.esm"},{1,"Other.esp"}};
    p.modNames={"Skyrim.esm","Other.esp"};
    p.parts={{0,0x101,""},{3,0x103,""},{4,0x102,""}};
    p.presets={10,11,12,13};
    p.morphs.resize(19,0.5F);
    p.hairColor=0x123456;
    p.weight=71.F;
    p.tints={{1,0xFF007766,"Tint.dds"}};
    p.headTexture="Skyrim.esm|000445";
    p.extra.custom={{"Nose Tattoo",0.5F}};
    p.extra.body["Hips"]["OBody"]=0.2F;
    p.bodyRegistrationOrder=true;
    p.extra.transforms.push_back({"Weapon",false,{{"XPMSSE",{}}}});
    p.extra.overrides={{"Weapon",{materials::integer(7,4)}},{"Body [Ovl0]",{materials::integer(7,5)}}};
    p.extra.skin={{4,false,{materials::number(8,0.4F)}},{4,true,{materials::number(8,0.2F)}}};
    p.extra.gear={{"Armor.esp|100","","Belt",false,false,{materials::integer(7,12)}}};
    p.extra.faceTextures={{0,"Skin.dds"},{2,"Detail.dds"}};
    p.extra.metadata=R"({"editor":"current"})";
    return p;
}

Preset donor()
{
    Preset p;
    p.mods={{1,"Imported.esl"},{2,"Missing.esp"}};
    p.modNames={"Imported.esl","Missing.esp"};
    p.parts={{1,0x01000103,""},{3,0x01000101,""},{5,0,"Imported.esl|003102"},{6,0,"BrowRecord"}};
    p.presets={20,21,22,23};
    p.morphs.resize(19,-0.5F);
    p.hairColor=0;
    p.weight=0.F;
    p.tints={{1,0xFF008844,"Makeup.dds"},{2,0xFF001122,"Paint.dds"}};
    p.headTexture="Skyrim.esm|000446";
    p.extra.custom={{"Eye opening",0.3F}};
    p.extra.body["Shoulders"]["First"]=1.F;
    p.extra.body["Shoulders"]["Second"]=0.2F;
    p.extra.transforms.push_back({"Spine",false,{{"Pose",{}}}});
    p.extra.overrides={{"Weapon",{materials::integer(7,9)}},{"body [ovl0]",{materials::integer(7,11)}},
        {"Face [SOvl2]",{materials::integer(7,12)}}};
    p.extra.overlays=false;
    p.extra.skin={{4,false,{materials::number(8,0.75F)}}};
    p.extra.gear={{"Shoes.esp|100","","Foot",false,false,{materials::integer(7,18)}}};
    p.extra.faceTextures={{0,"New.dds"}};
    p.extra.metadata=R"({"editor":"incoming"})";
    return p;
}

void partialShapes()
{
    const auto live=player(),source=donor();
    const auto before=serializePreset(live,1,1);
    const auto input=serializePreset(source,1,1);
    for (const auto field:{sel::nose,sel::lips}) {
        const auto p=sel::merge(live,source,field,{}).preset;
        auto expected=live;
        const unsigned index=field==sel::nose?0:3;
        const unsigned start=field==sel::nose?0:12;
        expected.presets[index]=source.presets[index];
        expected.morphs[start]=expected.morphs[start+1]=-0.5F;
        check(serializePreset(p,1,1)==serializePreset(expected,1,1),"Native feature touched other categories");
    }
    const auto p=sel::merge(live,source,sel::eyes,resolve).preset;
    check(p.presets==std::vector<std::int32_t>{10,11,22,13},"Wrong eye preset");
    for (unsigned i=0;i<19;++i) {
        const bool eye=(i>=7 && i<=11) || i==17;
        check(p.morphs[i]==(eye?-0.5F:0.5F),"Wrong eye or brow slider");
    }
    check(p.parts.size()==4 && p.parts[2].ordinal==4 && p.parts[2].formId==0xFE002102 &&
        p.parts[3].ordinal==1 && p.parts[3].formId==0x02000106,"Wrong eye or brow identity");
    check(p.extra==live.extra && p.hairColor==live.hairColor,"Eyes changed unrelated extras");
    const auto combined=sel::merge(live,source,sel::eyes|sel::face|sel::nose|sel::lips,resolve).preset;
    check(combined.morphs[18]==0.5F && combined.presets[1]==11 &&
        combined.morphs[2]==-0.5F && combined.extra.custom==source.extra.custom,"Reserved face channels");
    check(before==serializePreset(live,1,1) && input==serializePreset(source,1,1),"Mutated input document");
}

void identities()
{
    auto live=player(),source=donor();
    const auto hair=sel::merge(live,source,sel::hair,resolve).preset;
    check(hair.parts.size()==3 && hair.parts[1]==Part{3,0xFE002103,"Imported.esl|002103"} &&
        hair.parts[0]==live.parts[0] && hair.parts[2]==live.parts[2],"Head part ordinal used as type");
    check(hair.hairColor==0 && hair.mods.at(1)=="Other.esp" && hair.mods.at(0xFE002)=="Imported.esl" &&
        hair.modNames==std::vector<std::string>{"Skyrim.esm","Other.esp","Imported.esl"},"Wrong load order");
    const auto roundTrip=parsePreset(serializePreset(hair,1,1));
    check(roundTrip.parts==hair.parts && resolve(formKey(roundTrip.parts[1],roundTrip))->formId==0xFE002103,
        "Round-trip lost a rebased ESL ID");
    live.mods[0xFE002]="Conflicting.esl";
    reject([&]{(void)sel::merge(live,source,sel::hair,resolve);});
    live=player();
    source.parts.push_back(source.parts.front());
    reject([&]{(void)sel::merge(live,source,sel::hair,resolve);});
    source=donor();
    live.parts.push_back({6,0x103,""});
    reject([&]{(void)sel::merge(live,source,sel::hair,resolve);});
}

void dependencies()
{
    auto live=player(),source=donor();
    source.parts[0]={1,0x02000103,""};
    const auto repaired=sel::merge(live,source,sel::hair|sel::face,resolve);
    check(repaired.skipped==std::vector<std::string>{"Missing.esp|000103"} &&
        repaired.preset.parts[1]==live.parts[1] && repaired.preset.parts[0].formId==0xFE002101,
        "Missing optional part changed live hair or prevented face import");
    source.parts[1]={3,0x02000101,""};
    reject([&]{(void)sel::merge(live,source,sel::face,resolve);});
    check(sel::merge(live,source,sel::nose,{}).preset.presets[0]==20,"Nose depends on unrelated plugins");
    source.hairColor.reset();
    reject([&]{(void)sel::merge(live,source,sel::hair,resolve);});
    source.parts[0]={1,0x01000107,""};
    reject([&]{(void)sel::merge(live,source,sel::face,resolve);});
    source=donor();
    source.parts[0]={1,0x01000998,""};
    reject([&]{(void)sel::merge(live,source,sel::hair,resolve);});
    reject([&]{(void)sel::merge(live,source,0,resolve);});
    reject([&]{(void)sel::merge(live,source,sel::all|0x80000000u,resolve);});
    reject([&]{(void)sel::merge(live,source,sel::hair,{});});
    reject([&]{(void)sel::merge(live,{},sel::all,resolve);});
}

void sculptHosts()
{
    auto live=player(),source=donor();
    live.extra.sculpt["actors/base.tri"]={32,{{7,{0,1,0}}}};
    source.extra.sculpt["Actors/New.TRI"]={64,{{7,{1,2,3}}}};
    reject([&]{(void)sel::merge(live,source,sel::face,resolve);});
    reject([&]{(void)sel::merge(live,source,sel::sculpt,resolve);});
    reject([&]{(void)sel::merge(live,source,sel::sculpt|sel::face,[](const auto& key){
        auto part=resolve(key);
        if (part) part->vertices=0;
        return part;
    });});
    const auto next=sel::merge(live,source,sel::sculpt|sel::face,resolve).preset;
    check(next.extra.sculpt==source.extra.sculpt,"Compatible Sculpt host and face were separated");
    check(sel::merge(live,source,sel::hair,resolve).preset.extra.sculpt==live.extra.sculpt,
        "Hair removed existing Sculpt");
    source.extra.sculpt.clear();
    source.extra.sculpt["ACTORS/Base.tri"]={32,{{1,{4,5,6}}}};
    check(sel::merge(live,source,sel::sculpt,resolve).preset.extra.sculpt==source.extra.sculpt,"Sculpt alias");
    source.extra.sculpt.begin()->second.vertices=33;
    reject([&]{(void)sel::merge(live,source,sel::sculpt,resolve);});
    source.extra.sculpt.begin()->second.vertices=32;
    source.extra.sculpt["meshes/actors/base.tri"]={32,{{1,{4,5,6}}}};
    reject([&]{(void)sel::merge(live,source,sel::sculpt,resolve);});
}

void extraFields()
{
    const auto live=player(),source=donor();
    const auto marks=sel::merge(live,source,sel::overlays,{}).preset;
    check(marks.extra.overrides.size()==3 && marks.extra.overrides[0]==live.extra.overrides[0] &&
        marks.extra.overrides[1].values==source.extra.overrides[1].values &&
        marks.extra.overrides[2]==source.extra.overrides[2] && marks.extra.overlays==false,
        "Overlay import affected non-overlay nodes");
    check(marks.extra.skin==live.extra.skin && marks.extra.gear==live.extra.gear &&
        marks.extra.metadata==live.extra.metadata && marks.extra.transforms==live.extra.transforms,
        "Imported equipment, skin, metadata or transforms from tattoos");
    const auto skin=sel::merge(live,source,sel::skin,{}).preset;
    check(skin.extra.skin.size()==2 && skin.extra.skin[0]==source.extra.skin[0] &&
        skin.extra.skin[1]==live.extra.skin[1] && skin.extra.faceTextures.at(2)=="Detail.dds" &&
        skin.extra.faceTextures.at(0)=="New.dds" && skin.headTexture==source.headTexture &&
        skin.tints==live.tints && skin.extra.overrides==live.extra.overrides,"Skin slot collision");
    const auto body=sel::merge(live,source,sel::body,{}).preset;
    check(body.weight==0.F && body.extra.body==source.extra.body && !body.bodyRegistrationOrder &&
        body.extra.transforms==live.extra.transforms,"Body selection or registration order");
    const auto other=sel::merge(live,source,sel::transforms|sel::tints,{}).preset;
    check(other.extra.transforms==source.extra.transforms && other.tints==source.tints &&
        other.extra.body==live.extra.body && other.bodyRegistrationOrder && other.weight==live.weight,
        "Transforms and tints changed body");
    auto partial=source;
    partial.tints.erase(partial.tints.begin());
    const auto repaired=sel::merge(live,partial,sel::tints,{}).preset;
    check(repaired.tints==std::vector<Tint>{live.tints[0],partial.tints[0]},"Discarded a repaired tint slot");
}

void blendShapes()
{
    auto live=player(),source=donor();
    live.morphs[18]=(std::numeric_limits<float>::max)();
    const auto before=serializePreset(live,1,1);
    const auto input=serializePreset(source,1,1);
    const auto mask=sel::eyes|sel::nose|sel::lips;
    const auto result=sel::blend(live,source,mask,{},25);
    auto expected=live;
    for (unsigned i:{0u,1u,7u,8u,9u,10u,11u,12u,13u,17u}) expected.morphs[i]=0.25F;
    check(result.skipped.empty() && serializePreset(result.preset,1,1)==serializePreset(expected,1,1),
        "Partial feature blend touched other sliders, parts or edits");
    const auto face=sel::blend(live,source,sel::face,{},50).preset;
    check(face.morphs[2]==0 && face.morphs[16]==0 && face.morphs[18]==live.morphs[18] &&
        face.presets==live.presets && face.extra==live.extra && face.parts==live.parts,
        "Face blend imported discrete or unknown channels");
    for (const auto amount:{1u,99u}) {
        const auto p=sel::blend(live,source,sel::nose,{},amount).preset;
        check(std::abs(p.morphs[0]-(0.5F-static_cast<float>(amount)/100.F))<1e-6F,
            "Incorrect blend strength");
    }
    check(serializePreset(live,1,1)==before && serializePreset(source,1,1)==input,
        "Blend mutated an input");
    for (const auto amount:{0u,100u,101u,UINT32_MAX})
        reject([&]{(void)sel::blend(live,source,mask,{},amount);});
    reject([&]{(void)sel::blend(live,source,0,{},50);});
    reject([&]{(void)sel::blend(live,source,mask|sel::hair,{},50);});
    source.morphs.clear();
    reject([&]{(void)sel::blend(live,source,sel::face,{},50);});
    source.morphs={std::numeric_limits<float>::quiet_NaN()};
    reject([&]{(void)sel::blend(live,source,sel::nose,{},50);});
    source.morphs={1};
    reject([&]{(void)sel::blend(live,source,sel::lips,{},50);});
    live.morphs.clear();
    reject([&]{(void)sel::blend(live,source,sel::nose,{},50);});
}

void numericReview()
{
    auto source=donor();
    source.extra.sculpt["actors/base.tri"]={32,{{7,{1,2,3}}}};
    const auto original=source;
    source.headTexture="Missing.esp|001122";
    sel::numericSource(source);
    check(source.mods.empty() && source.modNames.empty() && source.parts.empty() &&
        source.presets.empty() && source.tints.empty() && source.headTexture.empty() &&
        !source.hairColor && source.morphs.size()==18 && source.weight==original.weight,
        "Blend review included non-numeric native data");
    AppearanceData expected;
    expected.sculpt=original.extra.sculpt;
    expected.body=original.extra.body;
    check(source.extra==expected && source.bodyRegistrationOrder==original.bodyRegistrationOrder,
        "Blend review retained unsupported fields or dropped numeric data");
    const auto unavailable=[](std::string_view){return false;};
    const auto review=sel::review(source,sel::blendMask,false,unavailable,unavailable);
    check(review.allowed && review.issues.empty(),"Unrelated missing files blocked a blend");
    const auto mixed=sel::blend(player(),source,sel::blendMask,resolve,50).preset;
    check(mixed.morphs[0]==0 && mixed.weight==35.5F &&
        mixed.extra.sculpt.at("actors/base.tri").offsets.at(7)==Vec3{0.5F,1.F,1.5F},
        "Numeric fields did not survive review");
    source.extra.body["Hips"]["Missing.esp"]=1;
    check(!sel::review(source,sel::body,false,unavailable,unavailable).allowed,
        "Blend ignored an unavailable body plugin");
    check(sel::review(source,sel::body,true,unavailable,unavailable).allowed &&
        !source.extra.body.contains("Hips"),"Repair left a missing owner in the blend");
    const auto repaired=sel::blend(player(),source,sel::body,{},50).preset;
    check(repaired.extra.body==mixed.extra.body && repaired.bodyRegistrationOrder,
        "Legacy body traversal differs after repair");
}

void blendBodyKeys()
{
    auto live=player();
    live.extra.body["Hips"]["OBody"]=0.25F;
    live.extra.body["Hips"]["Other"]=0.75F;
    live.extra.body["Waist"]["OBody"]=-0.5F;
    live.extra.body["Processed"]["OBody"]=0;
    Preset source;
    source.bodyRegistrationOrder=true;
    source.extra.body["hips"]["obody"]=0.75F;
    source.extra.body["hips"]["Third"]=-1.F;
    source.extra.body["New"]["OBody"]=0;
    auto expected=live;
    expected.extra.body["Hips"]["OBody"]=0.5F;
    expected.extra.body["Hips"]["Third"]=-0.5F;
    expected.extra.body["New"]["OBody"]=0;
    const auto result=sel::blend(live,source,sel::body,{},50).preset;
    check(result.extra.body==expected.extra.body && result.weight==live.weight &&
        result.bodyRegistrationOrder,"Body blend lost an owner, zero marker or key order");
    const auto reloaded=parsePreset(serializePreset(result,1,1));
    obm::Store store;
    store.replaceActor(20,live.extra.body);
    store.replaceActor(20,reloaded.extra.body,true);
    check(store.snapshot(20).morphs==expected.extra.body,"Owner replacement erased unmentioned body edits");
    source.weight=101.F;
    reject([&]{(void)sel::blend(live,source,sel::body,{},50);});
    source.weight=0.F;
    live.weight.reset();
    reject([&]{(void)sel::blend(live,source,sel::body,{},50);});
    source.weight.reset();
    source.extra.body["hips"]["obody"]=std::numeric_limits<float>::infinity();
    reject([&]{(void)sel::blend(live,source,sel::body,{},50);});
}

void blendSculptHosts()
{
    const auto parts=[](const FormKey& key) {
        auto part=resolve(key);
        if (part && part->type==2) part->host="eyes.tri";
        return part;
    };
    auto live=player(),source=donor();
    live.extra.sculpt["actors/base.tri"]={32,{{7,{0,2,4}},{9,{1,2,3}}}};
    live.extra.sculpt["eyes.tri"]={32,{{8,{0,1,0}}}};
    auto& mesh=source.extra.sculpt["Meshes\\Actors\\BASE.TRI"];
    mesh={32,{{7,{2,0,-4}},{11,{4,2,0}}}};
    const auto mixed=sel::blend(live,source,sel::face|sel::sculpt,parts,50).preset;
    auto expected=live.extra;
    expected.sculpt.at("actors/base.tri").offsets[7]={1,1,0};
    expected.sculpt.at("actors/base.tri").offsets[11]={2,1,0};
    check(mixed.extra==expected && mixed.parts==live.parts && mixed.morphs[2]==0,
        "Sculpt blend replaced a mesh, lost edits or used the wrong host");
    const auto attempt=[&]{(void)sel::blend(live,source,sel::sculpt,parts,50);};
    mesh.vertices=0;
    reject(attempt);
    mesh.vertices=33;
    reject(attempt);
    mesh.vertices=32;
    mesh.offsets[32]={0,0,0};
    reject(attempt);
    mesh.offsets.erase(32);
    source.extra.sculpt["Actors/base.tri"]=mesh;
    reject(attempt);
    source.extra.sculpt.erase("Actors/base.tri");
    source.extra.sculpt["unknown.tri"]=mesh;
    reject(attempt);
    source.extra.sculpt.erase("unknown.tri");
    reject([&]{(void)sel::blend(live,source,sel::sculpt,{},50);});
    mesh.offsets.clear();
    reject(attempt);
}
} // namespace

int main()
try {
    partialShapes();
    identities();
    dependencies();
    sculptHosts();
    extraFields();
    blendShapes();
    numericReview();
    blendBodyKeys();
    blendSculptHosts();
    std::cout<<"Preset selection and dependency checks passed\n";
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
