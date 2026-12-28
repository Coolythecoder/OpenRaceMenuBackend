// SPDX-License-Identifier: GPL-3.0-or-later
#include "orm/HeadParts.h"
#include "orm/PresetParts.h"
#include "orm/Sliders.h"
#include <iostream>

namespace {
struct Part {
    enum class Flag : unsigned {kPlayable=1};
    struct Flags {
        unsigned bits{};
        bool any(Flag f) const {return (bits & static_cast<unsigned>(f))!=0;}
        void reset(Flag f) {bits&=~static_cast<unsigned>(f);}
    } flags;
    const char* model="part.nif";
    const char* GetModel() const {return model;}
    struct Role {
        unsigned index{};
        unsigned underlying() const {return index;}
    } type;
    bool extra{},removed{};
    std::vector<Part*> extraParts;
    std::string formEditorID;
    bool IsDeleted() const {return removed;}
    bool IsExtraPart() const {return extra;}
    explicit Part(unsigned index=0,bool child=false):type{index},extra(child) {}
};
using List=std::vector<Part*>;
using namespace orm::face;
void check(bool result,const char* why)
{
    if (!result) throw std::runtime_error(why);
}
void reject(auto work)
{
    try {work();} catch (const std::invalid_argument&) {return;}
    throw std::runtime_error("Expected rejection before editing head parts");
}
void activeParts()
{
    struct NPC {
        Part** headParts;
        std::int8_t numHeadParts;
        List overlays;
        bool enabled{};
        bool HasOverlays() const {return enabled;}
        Part** GetBaseOverlays() {return overlays.data();}
        std::uint32_t GetNumBaseOverlays() const {return static_cast<std::uint32_t>(overlays.size());}
    };
    Part old(3),active(3),earlier(3),copy(3),extra(3,true),gone(3),defaultHair(3);
    active.formEditorID=earlier.formEditorID=copy.formEditorID="Hair";
    gone.removed=true;
    List original{&old},options{&old,&earlier,&active};
    NPC npc{original.data(),1,{nullptr,&extra,&gone,&active}};
    check(currentIndex<Part>(options,currentPrimary<Part>(npc,3))==0,"Original head part");
    npc.enabled=true;
    auto* selected=currentPrimary<Part>(npc,3);
    check(selected==&active && currentIndex<Part>(options,selected)==2,"Displayed an earlier part alias");
    check(currentIndex<Part>(options,&copy)==1 && currentIndex<Part>(options,&defaultHair)==-1,
        "Editor ID fallback");
    check(orm::selectHeadPart<Part>(options,-1,selected,&defaultHair)==&defaultHair,"Race reset");
    check(!currentPrimary<Part>(npc,2) && !currentPrimary<Part>(npc,99),"Wrong part category");
    npc.overlays.resize(257);
    check(!currentPrimary<Part>(npc,3),"Unchecked head overlay count");
    npc.enabled=false;
    npc.numHeadParts=-1;
    check(!currentPrimary<Part>(npc,3),"Negative head part count");
}

void replacement()
{
    Part face(1),eyes(2),hair(3),scar(5),beard(4),brows(6),mouth(0);
    Part otherFace(1),otherEyes(2),otherHair(3);
    Part hairline(0,true),mark(0,true),shared(0,true),orphan(0,true),nested(0,true);
    hair.extraParts={&hairline,&shared};
    scar.extraParts={&mark,&shared};
    mark.extraParts={&nested};
    const List current{&hair,&hairline,&shared,&face,&mouth,&eyes,&scar,&mark,&nested,&beard,&orphan};
    const List defaults{&otherHair,&face,&mouth,&otherEyes,&brows};
    const List requested{&otherFace,&hair};
    const auto plan=planHeadParts<Part>(current,defaults,requested,true,true);
    const List expected{&hair,&hairline,&shared,&face,&mouth,&eyes,&orphan};
    check(!plan.partial && plan.retained==expected,"Removed a shared or unrelated extra");
    check(plan.changes==List{&otherEyes,&brows,&otherFace,&hair},"Missing default or requested head part");
    List live=current;
    std::int8_t count=1;
    reject([&]{plan.trim(live,count);});
    check(current==live && count==1,"Changed the array on a refused trim");
    count=static_cast<std::int8_t>(live.size());
    plan.trim(live,count);
    check(static_cast<std::size_t>(count)==expected.size() &&
        std::ranges::equal(expected,std::span(live).first(expected.size())) &&
        std::ranges::all_of(std::span(live).subspan(expected.size()),[](Part* p){return p==nullptr;}),
        "Did not retire exactly the obsolete parts");
    const auto overlay=planHeadParts<Part>(current,defaults,requested,true,false);
    check(overlay.partial && overlay.retained==current && overlay.changes==plan.changes,
        "Compacted the engine's overlay array");
    const auto patch=planHeadParts<Part>(current,defaults,List{&otherHair},true,true);
    check(patch.retained==current && patch.changes==List{&otherHair},"Hair-only document reset the face");
    const auto repair=planHeadParts<Part>(current,defaults,requested,false,true);
    check(repair.retained==current && repair.changes==requested,"An editor-entry repair reset the face");
    auto duplicate=defaults;
    duplicate.push_back(&eyes);
    const auto custom=planHeadParts<Part>(current,duplicate,requested,true,true);
    check(custom.partial && custom.retained==current && custom.changes==requested,"Ambiguous custom head was pruned");
    check(planHeadParts<Part>(current,{},requested,true,true).retained==current,"No race defaults");
    const auto repeated=planHeadParts<Part>(expected,defaults,requested,true,true);
    check(repeated.retained==expected && repeated.changes==plan.changes,"Repeated application drift");
    reject([&]{(void)planHeadParts<Part>(current,defaults,List{&mark},true,true);});
    reject([&]{(void)planHeadParts<Part>(List{nullptr},defaults,requested,true,true);});
    Part invalid(7);
    reject([&]{(void)planHeadParts<Part>(current,defaults,List{&invalid},true,true);});
    face.removed=true;
    reject([&]{(void)planHeadParts<Part>(current,defaults,requested,true,true);});
    face.removed=false;
    hairline.extraParts.push_back(&mark);
    nested.extraParts.push_back(&hairline);
    reject([&]{(void)planHeadParts<Part>(current,defaults,requested,true,true);});
    nested.extraParts.clear();
    check(planHeadParts<Part>(current,defaults,requested,true,true).retained.size()==expected.size()+2,
        "Removed a nested extra still owned by hair");
    hairline.extraParts.clear();
    List many(127,&hairline);
    reject([&]{(void)planHeadParts<Part>(many,defaults,requested,true,true);});
    many.push_back(&mark);
    reject([&]{(void)planHeadParts<Part>({},many,requested,true,true);});
    reject([&]{(void)planHeadParts<Part>({},defaults,many,true,true);});
    reject([&]{(void)planHeadParts<Part>(many,defaults,{},true,true);});
    check(current[6]==&scar && current[9]==&beard,"Original fixture mutated");
}
void missingCosmetics()
{
    // Typical imported JSON: an optional eye plugin is missing and the
    // saved slot number does not describe the type. Use resolved types.
    auto preset=orm::parsePreset(R"({
        "version":{"signature":1163086675,"formatVersion":3},
        "headParts":[{"type":0,"formIdentifier":"Head.esm|000806"},
                     {"type":1,"formIdentifier":"Eyes.esp|00080A"}]
    })");
    Part head(1),otherHead(1),eyes(2),defaultEyes(2),beard(4);
    const auto host=[](Part& part){return part.type.underlying()==1 ? "Meshes\\Head\\Face.tri" : "Eyes.tri";};
    const auto replace=[&](const List& available,PresetUse policy=PresetUse::browser,bool texture=false) {
        return replaceWholeHead<Part>(preset,available,texture,policy,host);
    };
    check(replace({&head,&eyes},PresetUse::strict),"Complete native preset lost full head replacement");
    reject([&]{(void)replace({&head},PresetUse::strict);});
    reject([&]{(void)replace({&eyes});});
    reject([&]{(void)replace({});});
    reject([&]{(void)replace({&head,&otherHead},PresetUse::browser,true);});
    reject([&]{(void)replace({&head,&eyes},PresetUse::strict,true);});
    check(replace({&head,&eyes},PresetUse::browser,true),"Unavailable texture changed a complete part list");
    const List current{&otherHead,&eyes,&beard},defaults{&otherHead,&defaultEyes};
    const auto plan=planHeadParts<Part>(current,defaults,List{&head},replace({&head}),true);
    check(plan.retained==current && plan.changes==List{&head},
          "Missing optional eyes pruned current parts or installed defaults");
    preset.extra.sculpt["head/face.tri"].offsets[3]={1,0,0};
    check(!replace({&head}),"Known face-only Sculpt host prevented a partial cosmetic load");
    preset.extra.sculpt["Eyes.tri"].offsets[0]={0,1,0};
    reject([&]{(void)replace({&head});});
    check(replace({&head,&eyes}),"Complete preset rejected its own Sculpt hosts");
}

void extendedParts()
{
    ExtendedParts<Part> table;
    check(!table.isolate(nullptr),"Null custom part");
    for (unsigned i=0;i<primaryTypes;++i) {
        Part stock(i);
        stock.flags.bits=31;
        check(!table.isolate(&stock) && stock.flags.bits==31 && table.selectable(&stock,i),
            "Stock head part filtered");
    }
    Part none(17),ears(17),linked(17,true),privatePart(17),deleted(17),lower(7),upper(255),bad(~0U);
    none.model="";
    deleted.removed=true;
    for (auto* part:List{&none,&ears,&linked,&deleted,&lower,&upper,&bad}) part->flags.bits=23;
    check(!table.isolate(&deleted) && deleted.flags.bits==23 && !table.isolate(&privatePart),
        "Inactive or deleted record changed");
    for (auto* part:List{&none,&ears,&linked,&lower,&upper,&bad}) {
        check(table.isolate(part) && part->flags.bits==22 && !table.isolate(part),
            "Only clear playable once for an extended type");
    }
    check(table.selectable(&lower,7) && table.selectable(&upper,255) && !table.selectable(&bad,~0U) &&
        !table.selectable(&linked,17) && !table.selectable(&privatePart,17) && !table.selectable(&ears,18),
        "Invalid custom list membership");
    check(table.selectable(&none,17) && table.resetPart(none) && table.selectable(&ears,17) &&
        !table.resetPart(ears) && orm::selectHeadPart<Part>(List{&ears},-1,&ears,&none)==&none,
        "Empty custom model should reset the ear slider");
    Part face(1),oldHair(3),replacement(3);
    ears.extraParts={&linked};
    auto plan=planHeadParts<Part>(List{&face,&oldHair,&ears,&linked},List{&face},List{&face},true,true);
    check(plan.retained==List{&face,&ears,&linked},"Vanilla preset dropped a custom category");
    auto patch=planHeadParts<Part>(List{&face,&ears},List{},List{&replacement},false,false);
    check(patch.retained==List{&face,&ears},"Editor patch discarded custom ears");
}

void permissions()
{
    for (unsigned i=0;i<32;++i) {
        const bool playable=i&1,sex=i&2,race=i&4,anySex=i&8,anyRace=i&16;
        const bool expected=playable ? (sex || anySex) && (race || anyRace) : sex && race;
        check(partAllowed(playable,sex,race,anySex,anyRace)==expected,"Crossed the two head-part options");
    }
}
}

int main()
try {
    activeParts();
    replacement();
    missingCosmetics();
    extendedParts();
    permissions();
    return 0;
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
