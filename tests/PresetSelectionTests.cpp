// SPDX-License-Identifier: GPL-3.0-or-later
#include "orm/PresetSelection.h"
#include "orm/Materials.h"

#include <iostream>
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
} // namespace

int main()
try {
    partialShapes();
    identities();
    dependencies();
    sculptHosts();
    extraFields();
    std::cout<<"Preset selection and dependency checks passed\n";
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
