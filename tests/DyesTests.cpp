#include "orm/Dyes.h"
#include "orm/EquippedParts.h"
#include "orm/InventoryLookup.h"
#include "orm/TintFiles.h"
#include "orm/SceneBranch.h"
#include "orm/TexturePool.h"
#include <memory>
#include <algorithm>
#include <chrono>
#include <fstream>
#include "orm/TintAPI.h"

#include <iostream>
#include <stdexcept>

namespace {
void menuRows()
{
    using namespace orm::dyes;
    const Selection worn{{0,7,0},0,4,0,true};
    const Selection one{{20,7,23},1,4,0,true},other{{20,7,24},2,4,0,true};
    MenuTicket row{20,3,100,worn};
    if (!row.current(20,3,7) || row.current(20,4,7) || row.current(21,3,7) || row.current(20,3,8) ||
        !row.accepts(100,worn) || row.accepts(101,worn) || row.remember(100,worn) ||
        !row.remember(100,one) || !row.accepts(100,one) || !worn.matches(other) ||
        row.accepts(100,other) || row.remember(100,other) || row.accepts(100,worn))
        throw std::runtime_error("Dye preview followed a reused extra list");
    Selection moved=one;
    moved.item.owner=21;
    if (row.accepts(100,moved)) throw std::runtime_error("Dye preview followed transferred item");
    moved=one;
    moved.worn=false;
    if (row.accepts(100,moved)) throw std::runtime_error("Dye preview followed removed item");
    Selection legacy{{0,7,0},42,4,0,true};
    MenuTicket older{20,3,101,legacy};
    if (!older.remember(101,legacy) || older.accepts(101,worn) || older.accepts(101,one))
        throw std::runtime_error("Migrated dye row lost its rank");

    struct ItemForm {
        int id{};
        bool deleted{};
        bool IsDeleted() const {return deleted;}
    } a{2},b{1},deleted{3,true};
    struct Entry {ItemForm* object{};int countDelta{};};
    Entry first{&a,2},second{&b,5},third{&a,1},zero{&a,0},removed{&b,-1},invalid{nullptr,1},dead{&deleted,2};
    const std::vector<Entry*> entries{&first,&invalid,&zero,&dead,nullptr,&second,&removed,&third};
    std::vector<int> seen;
    visitSupplies(entries,[&](const auto& item,int count){seen.push_back(item.id*10+count);});
    if (seen!=std::vector<int>{22,15,21}) throw std::runtime_error("Dye supplies reordered or counts merged");

    using Query=IItemDataInterface::Identifier;
    auto* actor=reinterpret_cast<RE::TESObjectREFR*>(std::uintptr_t(20));
    auto* form=reinterpret_cast<RE::TESForm*>(std::uintptr_t(7));
    bool duplicate=true;
    const Identity id{20,7,23};
    Store items({[&](auto*,Query& q,bool create) {
        if (create || q.type!=Query::kTypeRank) return Identity{};
        InventoryLookup lookup(items,q);
        for (std::uintptr_t address=100;address<=(duplicate ? 101U : 100U);++address) {
            auto* extra=reinterpret_cast<RE::ExtraDataList*>(address);
            if (!lookup.consider(form,extra,id,0)) return Identity{};
        }
        return lookup.finish(q);
    },{}});
    const auto rank=items.find(id,true);
    const ColorChanges edits{{{0,2},0xff00ff00},{{4,2},0xff0000ff}};
    const auto before=items.save();
    if (items.setInventoryColors(actor,rank,id,edits) || items.save()!=before)
        throw std::runtime_error("Duplicate UID received a dye change");
    duplicate=false;
    if (!items.setInventoryColors(actor,rank,id,edits) || items.GetItemTextureLayerColor(rank,4,2)!=0xff0000ff ||
        items.setInventoryColors(actor,rank,{20,7,24},edits))
        throw std::runtime_error("Dye preview failed identity recheck");
}

bool migratedRanks()
{
    using namespace orm::dyes;
    using Query=IItemDataInterface::Identifier;
    auto* actor=reinterpret_cast<RE::TESObjectREFR*>(std::uintptr_t(20));
    unsigned links=0;
    // A migrated, worn copy has ExtraRank but no ExtraUniqueID. A second
    // copy is identified by its UID. A rank on a world reference is a
    // different selector from a rank in the player's inventory.
    Identity live{20,7,0};
    ID tag=5;
    Store items({[&](auto*,Query& q,bool) {
        if (q.IsSelf() || !items.selectInventory(live,tag,q)) return Identity{};
        return live;
    },{},[&](auto*,const auto&,auto,auto) {++links;}});
    Item legacy{{20,7,42},{},{{"Source","original"}}};
    legacy.layers[{3,2}].color=0xff765432;
    const auto blob=itemDocument(9,{{5,legacy},{6,{{20,7,91},{},{}}},{8,{{20,8,0},{},{}}}},{});
    items.load(blob,[](ID id){return id;});
    const auto before=items.save();
    auto* form=reinterpret_cast<RE::TESForm*>(std::uintptr_t(7));
    auto* one=reinterpret_cast<RE::ExtraDataList*>(std::uintptr_t(1));
    auto* two=reinterpret_cast<RE::ExtraDataList*>(std::uintptr_t(2));
    Query worn;
    worn.SetSlotMask(4);
    InventoryLookup copies(items,worn);
    if (copies.accepts(true,4,false,false) || !copies.accepts(true,5,false,true) ||
        copies.accepts(true,2,true,true) || copies.accepts(false,0,true,false)) return false;
    if (!copies.consider(form,one,live,tag) || !copies.consider(form,one,live,tag) ||
        copies.consider(form,two,live,tag) || copies.finish(worn).owner || worn.IsDirect()) return false;
    Query exact=worn;
    exact.SetRankID(5);
    InventoryLookup rows(items,exact);
    if (!rows.consider(form,two,{20,7,91},5) || !rows.consider(form,one,live,tag) ||
        rows.finish(exact)!=live || exact.extraData!=one) return false;
    for (const auto hand:{Query::kHandSlot_Left,Query::kHandSlot_Right}) {
        Query weapon;
        weapon.SetSlotMask(0,hand);
        InventoryLookup equipped(items,weapon);
        const bool left=hand==Query::kHandSlot_Left;
        if (!equipped.accepts(false,0,left,!left) || equipped.accepts(false,0,!left,left) ||
            equipped.accepts(false,0,false,false) || equipped.accepts(true,4,true,true)) return false;
    }
    for (bool create:{false,true}) {
        Query slot,rank,bare,direct;
        slot.SetSlotMask(4);
        rank.SetRankID(5);
        direct.SetDirect(reinterpret_cast<RE::TESForm*>(std::uintptr_t(7)),
            reinterpret_cast<RE::ExtraDataList*>(std::uintptr_t(1)));
        for (auto selector:{slot,rank,direct}) {
            if (items.GetItemUniqueID(actor,selector,create)!=5 || selector.uid || selector.rankId!=5 ||
                items.GetItemTextureLayerColor(5,3,2)!=0xff765432) return false;
        }
        live={20,8,0}; tag=8; bare.SetRankID(8);
        if (items.GetItemUniqueID(actor,bare,create)!=8) return false;
        live={20,7,0}; tag=5;
        for (Identity other:{Identity{20,8,0},Identity{21,7,0},Identity{20,7,91}}) {
            live=other;
            if (items.GetItemUniqueID(actor,rank,create)) return false;
        }
        live={20,7,0};
        tag=0;
        if (items.GetItemUniqueID(actor,rank,create)) return false;
        tag=5;
        Query explicitUID;
        explicitUID.SetUniqueID(42,20);
        if (items.GetItemUniqueID(actor,explicitUID,create)) return false;
    }
    live={20,7,91};
    Query known;
    known.SetSlotMask(4);
    if (items.GetItemUniqueID(actor,known,false)!=6 || known.uid!=91) return false;
    known.SetRankID(5);
    if (items.GetItemUniqueID(actor,known,true)) return false;
    return links==0 && before==items.save();
}

bool tintTargets()
{
    struct Node {Node* parent{};};
    using Scope=orm::attachments::SceneBranch<Node>;
    using State=Scope::State;
    Node scene,hands,rig{&scene},gear{&rig},shape{&gear},orphan,surface{&orphan},first{&hands},cycle;
    cycle.parent=&cycle;
    int item{},addon{},other{};
    const auto valid=[] {return true;};
    const auto invalid=[] {return false;};
    if (Scope(&scene,&hands,false,&first,false) || Scope(&scene,&hands,true,&gear,false) ||
        Scope(&scene,&scene,true,&shape,false) || Scope(&scene,&hands,false,&cycle,false)) return false;
    for (bool worker:{false,true}) {
        Scope current(&scene,&hands,false,&shape,worker);
        if (current.state()!=State::scene) return false;
        current.slot(false,&gear,&rig,&item,&addon,valid);
        auto copy=current;
        copy.slot(false,&gear,&rig,&item,&addon,valid);
        if (current.state()!=State::equipment || current!=copy || current.part()!=&gear ||
            current.skeleton()!=&rig) return false;
        copy.slot(false,&gear,&rig,&other,&addon,valid);
        if (copy || current==copy) return false;
        Scope preview(&scene,&hands,false,&surface,worker);
        if (preview.state()!=(worker ? State::invalid : State::preview)) return false;
        auto wrong=preview;
        wrong.slot(false,&orphan,&rig,&item,&addon,invalid);
        if (wrong) return false;
        auto opposite=preview;
        opposite.slot(true,&orphan,&hands,&item,&addon,valid);
        if (opposite) return false;
        auto listed=preview;
        listed.slot(false,&orphan,&rig,&item,&addon,valid);
        if (listed.state()!=State::equipment || preview==listed) return false;
        // Removing a slot during the first output suppresses the second.
        auto live=listed;
        orm::interop::TintNotifications notifications;
        if (notifications.send(&orphan,3,[&](unsigned index) -> std::optional<unsigned> {
            if (live!=listed) return {};
            return index;
        },[&](unsigned,unsigned){live=preview;})!=1) return false;
    }
    return true;
}

bool equippedParts()
{
    using namespace orm::dyes;
    struct Node {Node* parent{};bool foreign{};};
    struct ItemForm {};
    struct Instance {};
    using Parts=EquippedParts<ItemForm,Node,Instance>;
    Node scene,arm,rig{&scene},firstRig{&arm};
    Node body{&rig},sleeve{&firstRig},fallback,stale,other{&rig,true},loop;
    loop.parent=&loop;
    ItemForm tunic,boots;
    Instance red,blue;
    const auto mine=[](Node* root) {return !root->foreign;};
    for (int frame=0;frame<2048;++frame) {
        Parts view;
        auto record=[&](Node& p,bool first,Node& skeleton) {
            view.add(&tunic,&p,"torso.nif",&scene,&arm,first,&skeleton,mine);
        };
        record(scene,false,rig);
        record(firstRig,true,firstRig);
        record(other,false,rig);
        record(stale,false,firstRig);
        record(body,false,firstRig);
        record(sleeve,true,rig);
        record(body,false,other);
        record(fallback,false,other);
        record(body,false,loop);
        record(fallback,false,loop);
        view.add(&tunic,&stale,"old.nif",&scene,&arm,false,nullptr,mine);
        scene.foreign=true;
        record(body,false,rig);
        record(fallback,false,rig);
        scene.foreign=false;
        scene.parent=&loop;
        record(body,false,rig);
        record(fallback,false,rig);
        scene.parent=nullptr;
        record(loop,true,firstRig);
        record(body,true,firstRig);
        record(sleeve,false,rig);
        if (!view.groups().empty()) return false;
        view.add(&tunic,&body,"torso.nif",&scene,&arm,false,nullptr,mine);
        if (!view.branches(&tunic)) return false;
        record(body,false,rig);        // Multiple biped slots, one clone.
        record(sleeve,true,firstRig);
        record(fallback,false,rig);    // Detached skinned container, valid biped.
        const auto* pieces=view.branches(&tunic);
        if (!pieces || pieces->size()!=3 || view.branches(&boots)) return false;
        const auto& group=view.groups().at(&tunic);
        if (group.unique || group.ambiguous) return false;
        view.worn(&boots,&red);
        view.worn(&tunic,&blue);
        view.worn(&tunic,&blue);
        if (group.ambiguous || group.unique!=&blue) return false;
        view.worn(&tunic,&red);
        view.worn(&tunic,&blue);
        if (!group.ambiguous || group.unique) return false;
        // A bad slot mapping can assign the same root to different
        // items. Neither may make a private edit on this pass.
        view.add(&boots,&body,"shoes.nif",&scene,&arm,false,&rig,mine);
        record(body,false,rig);
        if (pieces->contains(&body) || view.branches(&boots)) return false;
        view.add(&tunic,&sleeve,"other.nif",&scene,&arm,true,&firstRig,mine);
        if (pieces->at(&sleeve)) return false;
        Parts replacement;
        replacement.add(&boots,&sleeve,"gauntlets.nif",nullptr,&arm,true,&firstRig,mine);
        if (!replacement.branches(&boots) || replacement.groups().at(&boots).unique) return false;
        replacement.add(&tunic,&body,"body.nif",&scene,&scene,true,&rig,mine);
        if (replacement.branches(&tunic)) return false;
    }
    return true;
}

bool callbackLifetime()
{
    using Channel=std::pair<std::shared_ptr<int>,std::string>;
    orm::interop::TintNotifications events;
    std::array<std::optional<Channel>,9> live{};
    const auto read=[&](unsigned slot){return live[slot];};
    int a{},b{};
    for (unsigned pass=0;pass<4096;++pass) {
        for (int i=0;i<5;++i) live[i]=Channel{std::make_shared<int>(i),"source"};
        const std::weak_ptr<int> released=live[1]->first;
        std::size_t nested{},ignored{};
        unsigned called{};
        const auto delivered=events.send(&a,511,read,[&](unsigned i,const Channel& c) {
            if (*c.first!=static_cast<int>(i)) throw std::runtime_error("Unexpected callback texture");
            called|=1U<<i;
            if (i) return;
            live[1].reset();
            live[2]->first=std::make_shared<int>(2);
            live[3]->second="another source";
            if (released.expired()) throw std::runtime_error("Lost borrowed output");
            ignored=events.send(&a,1,read,[](auto,auto){});
            nested=events.send(&b,1,read,[](auto,auto){});
        });
        if (delivered!=2 || called!=17 || ignored || nested!=1 || !released.expired()) return false;
        try {
            events.send(&a,1,read,[](auto,auto){throw 15;});
            return false;
        } catch (int code) {if (code!=15) return false;}
        if (events.send(&a,1,read,[](auto,auto){})!=1) return false;
    }
    std::array<int,20> owners{};
    std::size_t seen{};
    auto recurse=[&](auto& self,unsigned i) -> void {
        if (i>=owners.size()) return;
        events.send(&owners[i],1,read,[&](auto,auto){++seen;self(self,i+1);});
    };
    recurse(recurse,0);
    return seen==16 && events.send(&owners[0],1,read,[](auto,auto){})==1;
}

bool selectiveTints()
{
    using namespace orm;
    using namespace orm::interop;
    dyes::Masks previous;
    for (int slot=0;slot<9;++slot) {
        for (int layer=1;layer<=2;++layer) {
            auto& m=previous[{slot,layer}];
            m.slot=slot;
            m.index=layer;
            m.argb=0xFF112233;
            m.path="test.dds";
        }
    }
    auto next=previous;
    if (matchingSlots(previous,next)!=511 || matchingSlots(previous,{}) || matchingSlots({},next)) return false;
    next.at({4,2}).blend="multiply";
    next.erase({5,1});
    next.at({6,1}).argb=0xFFFFFFFF;
    next.at({7,1}).path="other.dds";
    next.at({8,2}).type=2;
    if (matchingSlots(previous,next)!=15 || matchingSlots(next,previous)!=15) return false;
    std::uint32_t copies{},paints{};
    const auto result=publishSlots(511U,511U,15U,
        [&](int slot) {copies|=1U<<slot;return slot!=0 && slot!=7;},
        [&](int slot) {paints|=1U<<slot;return slot==0 || slot==5;});
    if (copies!=(511U-32) || paints!=497U || result.ready!=47U ||
        result.retained!=(16U+64U+256U) || result.active()!=(511U-128U)) return false;
    auto effective=updateLayers(next,previous,result.retained);
    if (effective.at({4,2})!=previous.at({4,2}) || effective.contains({5,1}) ||
        effective.at({6,1})!=previous.at({6,1}) || effective.at({8,2})!=previous.at({8,2})) return false;
    // All combinations of requested and previously published slots. A
    // complete rendering failure may only keep a still-requested image.
    for (unsigned wanted=0;wanted<512;++wanted) for (unsigned old=0;old<512;++old) {
        auto r=publishSlots(wanted,old,0x155U,[](int){return true;},[](int){return false;});
        if (r.active()!=(wanted&old) || (r.ready&r.retained) || r.ready!=(wanted&old&0x155U)) return false;
        auto restored=restoredSlots(old,511,wanted);
        if ((restored&r.active()) || (restored|r.active())!=old) return false;
    }
    return true;
}

void tintPaths()
{
    using namespace orm::dyes;
    Catalog rules;
    rules.read(R"(<tintmasks><object path="coat.nif" remappable="true">
        <geometry name="Trim" texture="textures/coat/cloth_n.dds">
            <mask path="exact.dds" slot="7" index="2" alpha="0.5"/>
        </geometry>
        <geometry name="trim" texture="1">
            <mask path="fallback.dds" slot="4" index="2" alpha="1"/>
            <mask path="unrelated.dds" slot="5" index="3" alpha="1"/>
        </geometry>
        <geometry texture="0"><mask type="color" slot="0" color="abcdef" alpha="1"/></geometry>
    </object></tintmasks>)");
    TexturePaths paths{};
    paths[0]="coat/cloth.dds";
    paths[1]=R"(\Data\\Textures\COAT///cloth_n.dds)";
    paths[7]="textures/coat/cloth_n.dds";
    auto resolved=rules.matchTextures("coat.nif","trim",paths);
    if (resolved.size()!=3 || resolved.at({1,2}).slot!=1 || resolved.at({7,2}).slot!=7 ||
        resolved.at({1,2}).path!="exact.dds" || resolved.at({7,2}).path!="exact.dds" ||
        resolved.at({0,0}).argb!=0xffabcdef || resolved.contains({1,3}))
        throw std::runtime_error("Dye texture selector did not override the numeric rule");
    const auto callback=orm::interop::describe(resolved,7);
    if (callback.slots.find(7)==callback.slots.end() || callback.slots.find(7)->second!=2 ||
        callback.alphas.at(2)!=0.5F) throw std::runtime_error("Lost remap on non-diffuse channel");
    Layers edit;
    edit[{1,7}].color=0xff112233;
    merge(resolved,edit);
    if (resolved.at({1,2}).argb!=0xff112233 || resolved.at({7,2}).argb!=0x7fffffff)
        throw std::runtime_error("A slot update recolored another matched texture");
    paths[1]="coat/other.dds";
    auto swapped=rules.matchTextures("coat.nif","trim",paths);
    if (swapped.size()!=4 || swapped.at({1,2}).path!="fallback.dds" ||
        swapped.at({1,3}).path!="unrelated.dds" || swapped.at({7,2}).path!="exact.dds")
        throw std::runtime_error("Texture swap left an old selector in place");
    if (rules.matchTextures("coat.nif","lining",paths).size()!=1)
        throw std::runtime_error("Tint selector matched a foreign geometry");
    // Branch-local first person fallback is the selected sex's third person
    // mesh before the common male third person model.
    struct Model {
        const char* path{};
        const char* GetModel() const {return path;}
    };
    struct Armor {Model worldModels[2];} armor{{{"ground.nif"},{""}}};
    struct Addon {Model bipedModels[2],bipedModel1stPersons[2];} addon{
        {{"body.nif"},{"female.nif"}},{{"arms.nif"},{""}}};
    auto* noAddon=static_cast<Addon*>(nullptr);
    auto* noArmor=static_cast<Armor*>(nullptr);
    if (std::string_view(tintModel(&armor,&addon,true,true))!="female.nif" ||
        std::string_view(tintModel(&armor,&addon,true,false))!="arms.nif" ||
        std::string_view(tintModel(&armor,noAddon,true,true))!="ground.nif" ||
        tintModel(noArmor,noAddon,false,false)) throw std::runtime_error("Incorrect armor model lookup");
    addon.bipedModels[1].path=nullptr;
    if (std::string_view(tintModel(&armor,&addon,true,true))!="body.nif" ||
        tintModel(&armor,&addon,false,true)) throw std::runtime_error("Incorrect fallback to male model");
}

void tintDeclarations()
{
    using namespace orm::dyes;
    Catalog db;
    db.read(R"(<tintmasks><object path="coat.nif">
        <geometry name="trim" texture="2">
            <mask color="ffffffff" alpha="0.5" type="solid"/>
            <mask color="0xFFFFFFFE" alpha="0.123456" path="skin.dds"/>
            <mask color="80123456" alpha="0.25" path="paint.dds"/>
            <mask color="ffffff" path="white.dds"/>
        </geometry></object></tintmasks>)");
    auto masks=db.match("coat.nif","trim","");
    if (masks.size()!=4 || masks.at({2,0}).source!=ColorSource::hair ||
        masks.at({2,1}).source!=ColorSource::skin || masks.at({2,3}).source!=ColorSource::fixed)
        throw std::runtime_error("Numeric preset color lost");
    if (masks.at({2,2}).argb!=0xbf123456 || !orm::interop::updates(masks,1) ||
        !orm::interop::updates(masks,2)) throw std::runtime_error("Packed opacity or filter lost");
    auto channels=orm::interop::describe(masks,2);
    if (channels.colors.at(0)!=-1 || channels.colors.at(1)!=-2 ||
        static_cast<ID>(channels.colors.at(2))!=0x80123456 || channels.colors.at(3)!=0xffffff ||
        channels.alphas.at(0)!=0.5F || channels.alphas.at(1)!=0.123456F ||
        channels.alphas.at(2)!=0.25F || channels.alphas.at(3)!=0 ||
        !channels.textures.at(0).text.empty() || channels.types.at(0)!=2)
        throw std::runtime_error("Lossy tint declaration");
    TemplatePalette palette;
    palette.append(masks);
    if (palette.colors.at(0)!=0x7fffffff || palette.colors.at(1)!=0x1ffffffe ||
        palette.colors.at(2)!=0x3f123456 || palette.colors.at(3)!=0x00ffffff)
        throw std::runtime_error("Template colors differ from declared opacity");
    auto original=embedded(0,"cloth.dds",0x80443322,0.5F);
    auto missing=embedded(1,"accent.dds",{},{});
    if (!original || !missing || original->argb!=0xff443322)
        throw std::runtime_error("Embedded color missing");
    Masks packed{{{0,0},*original},{{0,1},*missing}};
    auto nif=orm::interop::describe(packed,0);
    if (nif.textures.size()!=2 || nif.colors.size()!=1 || static_cast<ID>(nif.colors.at(0))!=0x80443322 ||
        nif.alphas.size()!=1 || nif.alphas.at(0)!=0.5F || !nif.types.empty() || !nif.blends.empty())
        throw std::runtime_error("Synthesized or quantized embedded channels");
    Layers change;
    change[{2,2}].color=0x11223344;
    auto live=masks;
    merge(live,change);
    if (live.at({2,2}).argb!=0x11223344 || masks.at({2,2}).argb!=0xbf123456)
        throw std::runtime_error("Tint replacement leaked");
}

void mixedTintSources()
{
    using namespace orm::dyes;
    using orm::interop::TintSources;
    Catalog db;
    db.read(R"(<tintmasks><object path="coat.nif">
        <geometry name="A" texture="0"><mask index="0" color="fffffffe" path="skin.dds" alpha="1"/></geometry>
        <geometry name="B" texture="2"><mask index="0" color="ff303030" path="other.dds" alpha="1"/></geometry>
        </object></tintmasks>)");
    const Masks local{{{0,0},embedded(0,"hair.dds",0xffffffffU,1.F).value()},
                      {{0,1},embedded(1,"trim.dds",0xff304050U,1.F).value()}};
    struct Mesh {int id;TintSources sources;};
    Mesh meshes[]={{1,{local,db.match("coat.nif","A","")}},{2,{local,db.match("coat.nif","B","")}}};
    const auto trace=[&](unsigned flags,unsigned limit=4) {
        std::vector<int> seen;
        orm::interop::visitTintSources(meshes,flags,[&](Mesh& mesh,const Masks& masks,unsigned slots) {
            const bool nif=&masks==&mesh.sources.embedded;
            const int slot=nif || mesh.id==1 ? 0 : 2;
            const auto copy=orm::interop::describe(masks,slot);
            if (slots!=(1U<<slot) || copy.textures.size()!=(nif?2U:1U) ||
                copy.types.empty()!=nif || copy.textures.at(0).text!=(nif?"hair.dds":slot?"other.dds":"skin.dds"))
                throw std::runtime_error("Mixed or missing native tint declarations");
            seen.push_back(nif ? mesh.id : 10+mesh.id);
            return seen.size()<limit;
        });
        return seen;
    };
    if (trace(3)!=std::vector<int>{1,2,11,12} || trace(2)!=std::vector<int>{1,2} ||
        trace(1)!=std::vector<int>{11} || trace(3,1)!=std::vector<int>{1} || !trace(0).empty())
        throw std::runtime_error("Incorrect tint source order, selector or cancellation");
    const auto diffuse=std::move(meshes[0].sources).finalLayers();
    const auto other=std::move(meshes[1].sources).finalLayers();
    if (diffuse.size()!=1 || diffuse.at({0,0}).path!="skin.dds" || other.size()!=3 ||
        other.at({0,1}).path!="trim.dds" || other.at({2,0}).path!="other.dds" ||
        TintSources{local,{}}.finalLayers()!=local)
        throw std::runtime_error("Inventory merged distinct tint sources for one texture");
}

void textureLifetimes()
{
    using namespace orm::dyes;
    using Pool = TexturePool<std::shared_ptr<unsigned>>;
    Pool pool;
    Pool::Ticket ticket{};
    const auto check = [](bool ok) {if (!ok) throw std::runtime_error("Unexpected tint cache lifetime");};
    auto source=std::make_shared<unsigned>(11);
    check(!pool.lookup("mask",ticket) && !ticket);
    check(!pool.set(TextureUse::client,true) && !pool.publish(ticket,"mask",source,1));
    check(!pool.lookup("mask",ticket) && ticket);
    check(pool.publish(ticket,"mask",source,Pool::byteLimit));
    check(!pool.publish(ticket,"mask",source,1) && !pool.publish(ticket,"extra",source,1));
    check(!pool.set(TextureUse::editor,true) && !pool.set(TextureUse::editor,true));
    check(!pool.set(TextureUse::editor,false) && pool.lookup("mask",ticket)==source);
    check(!pool.set(TextureUse::loading,true) && !pool.set(TextureUse::client,false));
    const auto stale=ticket;
    auto old=pool.revert();
    check(old.size()==1 && pool.active() && !pool.bytes() && !pool.lookup("mask",ticket));
    check(!pool.publish(stale,"old",source,1) && !pool.publish(ticket,"zero",source,0));
    check(ticket && ticket!=stale && source.use_count()==2);
    old.clear();
    check(source.use_count()==1);
    for (std::size_t i=0;i<Pool::entryLimit;++i) check(pool.publish(ticket,std::to_string(i),source,2));
    check(!pool.publish(ticket,"one too many",source,1) && pool.bytes()==2*Pool::entryLimit);
    auto released=pool.set(TextureUse::loading,false);
    check(released && released->size()==Pool::entryLimit && !pool.active() && !pool.bytes());
    check(!pool.set(TextureUse::client,true) && !pool.publish(ticket,"stale",source,1));
    check(!pool.set(TextureUse::editor,true));
    auto reset=pool.revert();
    check(reset.empty() && !pool.active());
    released.reset();
    check(source.use_count()==1);
}

void nestedTints()
{
    using namespace orm::dyes;
    namespace fs=std::filesystem;
    const auto root=fs::temp_directory_path()/("orm-tint-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if (!fs::create_directory(root)) throw std::runtime_error("Cannot create isolated tint fixture");
    struct Cleanup {
        fs::path path;
        ~Cleanup() {std::error_code ec; fs::remove_all(path,ec);}
    } cleanup{root};
    if (!tintFiles(root).empty()) throw std::runtime_error("Nonexistent TintData");
    const auto dir=root/tintRoot;
    fs::create_directories(dir/"aPack"/"nested");
    fs::create_directories(dir/".inactive");
    std::ofstream(dir/"Z_override.XML")<<R"(<tintmasks><object path="test.nif"><geometry><mask type="solid" color="ffeecc" alpha="1"/></geometry></object></tintmasks>)";
    std::ofstream(dir/"aPack"/"nested"/"model.xml")<<R"(<tintmasks><object path="test.nif"><geometry><mask type="color" color="ff0000" alpha="1"/></geometry></object></tintmasks>)";
    std::ofstream(dir/".inactive"/"hidden.xml")<<"ignored";
    std::ofstream(dir/"backup.xml.bak")<<"ignored";
    std::error_code ec;
    fs::create_directory_symlink(dir,dir/"link",ec);
    const auto paths=tintFiles(root);
    if (paths!=std::vector<std::string>{R"(SKSE\Plugins\NiOverride\TintData\aPack\nested\model.xml)",
            R"(SKSE\Plugins\NiOverride\TintData\Z_override.XML)"})
        throw std::runtime_error("Nested tint order or filtering");
    Catalog db;
    for (auto name:paths) {
        std::ranges::replace(name,'\\','/');
        std::ifstream in(root/name);
        db.read(std::string(std::istreambuf_iterator<char>(in),{}));
    }
    if (db.match("test.nif","","").at({0,0}).argb!=0xffffeecc)
        throw std::runtime_error("Tint precedence");
}

struct Result final : IItemDataInterface::StringVisitor {
    std::string text;
    unsigned calls{};
    void Visit(const char* value) override {text = value;++calls;}
};
}

int main()
try {
    using namespace orm::dyes;
    if (!equippedParts()) return 83;
    if (!selectiveTints()) return 80;
    if (!callbackLifetime()) return 81;
    {
        Store equipment({});
        const auto a=equipment.find({3,12,0},true);
        const auto b=equipment.find({3,13,0},true);
        const auto c=equipment.find({7,13,1},true);
        if (!a || !b || !c || equipment.transfer(3,0,7,2) || equipment.transfer(3,0,7,2,15) ||
            equipment.transfer(3,0,7,1,13) || equipment.transfer(3,0,3,0,12) ||
            equipment.find({3,12,0},false)!=a || equipment.find({3,13,0},false)!=b ||
            equipment.find({7,13,1},false)!=c) return 82;
        if (equipment.transfer(3,0,7,2,13)!=Identity{3,13,0} ||
            equipment.transfer(3,0,0,0)!=Identity{3,12,0} || equipment.tracks(3) ||
            equipment.find({7,13,2},false)!=b || equipment.transfer(3,0,0,0)) return 83;
    }
    menuRows();
    if (!migratedRanks()) throw std::runtime_error("Missing or reassigned migrated ExtraRank");
    if (!tintTargets()) throw std::runtime_error("Incorrect native tint target");
    tintDeclarations();
    mixedTintSources();
    tintPaths();
    textureLifetimes();
    nestedTints();
    auto form = [](ID n) {return reinterpret_cast<RE::TESForm*>(std::uintptr_t(n));};
    Identity selected{20,7,1};
    ID linked{};
    Store items({[&](auto*,auto&,bool) {return selected;},form,
        [&](auto*,const auto&,Identity resolved,ID rank) {if (selected==resolved) linked=rank;}});
    auto* player = reinterpret_cast<RE::TESObjectREFR*>(std::uintptr_t(20));
    IItemDataInterface* api = &items;
    IItemDataInterface::Identifier query;
    query.SetSlotMask(4);
    if (api->GetVersion() != 3 || api->GetItemUniqueID(player,query,false)) return 1;
    const auto first = api->GetItemUniqueID(player,query,true);
    if (first != 1 || query.uid != 1 || query.rankId != first || query.ownerForm != 20) return 2;
    if (linked!=first) return 32;
    IItemDataInterface::Identifier byRank;
    byRank.SetRankID(first);
    if (api->GetItemUniqueID(player,byRank,false)!=first || byRank.uid!=1) return 33;
    selected.uid = 2;
    const auto second = items.find(selected,true);
    if (first == second || api->GetFormFromUniqueID(first) != form(7) || api->GetOwnerOfUniqueID(first) != form(20)) return 3;
    auto stale=byRank;
    if (api->GetItemUniqueID(player,stale,true)!=0 || linked!=first) return 34;
    IItemDataInterface::Identifier bare;
    bare.SetRankID(first);
    if (api->GetItemUniqueID(player,bare,false)) return 35;
    Selection item{{20,7,1},first,4,0,true};
    auto alt=item;
    if (!item.matches(alt)) return 36;
    alt.item.uid=2;
    if (item.matches(alt)) return 37;
    alt=item;
    alt.worn=false;
    if (item.matches(alt) || !alt.matches(alt)) return 38;
    alt.item.owner=25;
    if (item.matches(alt) || Selection{}.matches(alt)) return 39;
    if (items.inventoryRank({20,7,1},second)!=first || items.inventoryRank({20,7,7},first) ||
        items.inventoryRank({20,7,0},first)!=first || items.inventoryRank({20,8,0},first)) return 40;
    api->SetItemTextureLayerColor(first,0,3,0);
    api->SetItemTextureLayerType(first,0,1,2);
    api->SetItemTextureLayerTexture(first,0,1,"../not.dds");
    Result out;
    if (!api->GetItemTextureLayerTexture(first,0,1,out) || !out.text.empty() || out.calls!=1 ||
        items.snapshot(first)->layers.at({0,1}).texture || items.snapshot(second)->layers.size()) return 4;
    if (api->GetItemTextureLayerTexture(0,0,1,out) || api->GetItemData(0,"absent",out) ||
        api->GetItemTextureLayerBlendMode(0,0,1,out) || out.calls!=1) return 51;
    if (!api->GetItemTextureLayerBlendMode(first,0,2,out) || !api->GetItemData(first,"absent",out) ||
        !out.text.empty() || out.calls!=3 || api->HasItemData(first,"absent")) return 52;
    if (api->GetItemTextureLayerType(second,0,1)!=UINT32_MAX ||
        api->GetItemTextureLayerType(0,0,1)!=UINT32_MAX) return 53;
    api->SetItemTextureLayerType(first,0,1,0x102);
    if (api->GetItemTextureLayerType(first,0,1)!=2) return 54;
    api->SetItemTextureLayerTexture(first,0,1,"masks/new.dds");
    api->SetItemTextureLayerBlendMode(first,0,1,"multiply");
    api->SetItemData(first,"Owner note","old");
    api->SetItemData(first,"owner NOTE","from the player");
    if (!api->HasItemData(first,"OWNER NOTE") || items.snapshot(first)->values.size()!=1) return 55;
    if (!api->HasItemData(first,"Owner note") || !api->GetItemData(first,"Owner note",out) ||
        out.text != "from the player" || api->GetItemTextureLayerType(first,0,1) != 2) return 5;
    if (items.inventoryLayers({20,7,1},second)!=items.snapshot(first)->layers ||
        items.inventoryLayers({20,7,2},first)!=items.snapshot(second)->layers ||
        items.inventoryLayers({0,7,0},first)!=items.snapshot(first)->layers ||
        items.inventoryLayers({20,7,3},first) || items.inventoryLayers({0,8,0},first) ||
        items.inventoryLayers({0,7,0},0) || items.inventoryLayers({21,7,0},first) ||
        items.inventoryLayers({0,7,2},first)) return 31;
    Catalog db;
    db.read(R"(<tintmasks><object path="armor/test.nif" remappable="true">
        <geometry name="Top" diffuse="TeXtures\armor\base.dds">
            <mask path="a.dds" color="skin" alpha="0.5" slot="3"/>
            <mask path="b.dds" color="hair" slot="3"/>
            <mask path="../c.dds" color="ffeecc" slot="4"/>
            <mask color="#DDAACC" alpha="1" type="solid" slot="0" index="5"/>
        </geometry><geometry texture="1"><mask type="normal" path="info.dds" blend="rnm"/></geometry>
        </object></tintmasks>)");
    auto masks = db.match("MESHES\\ARMOR\\test.nif","TOP","armor/base.dds");
    if (masks.size() != 4 || masks.at({0,0}).source != ColorSource::skin || (masks.at({0,0}).argb >> 24) != 127 ||
        masks.at({0,1}).source != ColorSource::hair || masks.at({0,5}).argb != 0xffddaacc ||
        masks.at({1,0}).type != 0 || db.match("armor/test.nif","top","other.dds").size() != 1) return 6;
    const auto remapped=masks;
    merge(masks,items.snapshot(first)->layers);
    if (masks.at({0,0}).argb || masks.at({0,1}).argb || masks.at({0,1}).type != 2 ||
        masks.at({0,1}).path != "masks/new.dds" || masks.at({0,1}).blend != "multiply" ||
        masks.at({0,0}).source != ColorSource::fixed || masks.at({0,5}).argb != 0xffddaacc) return 7;
    api->ClearItemTextureLayerColor(first,0,3);
    if (items.snapshot(first)->layers.size() != 1) return 8;
    items.setDye(22,0xff00ff00);
    items.setDye(23,0u);
    const std::uint32_t effects[]{23,44,22,22};
    if (items.supply(99,effects)!=std::vector<std::uint32_t>{0,0xff00ff00,0xff00ff00} ||
        items.supply(22,effects)!=std::vector<std::uint32_t>{0xff00ff00} ||
        !items.supply(99,{}).empty()) return 91;
    items.setDye(23,{});
    const auto beforeTrade=items.inventoryRank({20,7,1},0);
    const auto dyed=items.inventoryLayers({20,7,1},beforeTrade);
    if (beforeTrade!=first || !dyed || dyed->empty()) return 84;
    items.transfer(20,1,45,32);
    // An attachment/menu task may have already selected the original rank.
    // A plain rank lookup would now publish another owner's colors.
    if (!items.snapshot(beforeTrade) || items.inventoryLayers({20,7,1},beforeTrade) ||
        items.inventoryLayers({20,7,0},beforeTrade) ||
        items.inventoryLayers({45,7,32},beforeTrade)!=dyed) return 85;
    if (items.find({45,7,32},false) != first || items.find({20,7,1},false)) return 9;
    auto bytes = items.save();
    api->Revert();
    if (items.snapshot(first)) return 10;
    items.load(bytes,[](ID id) {return id == 20 ? 0 : id+1;});
    if (items.dye(23) != 0xff00ff00 || items.find({46,8,32},false) != first || items.snapshot(second) ||
        !api->GetItemTextureLayerBlendMode(first,0,1,out) || out.text != "multiply" ||
        !api->GetItemTextureLayerTexture(first,0,1,out) || out.text != "masks/new.dds") return 11;
    try {
        items.load(bytes.substr(0,bytes.size()/2),[](ID n) {return n;});
        return 12;
    } catch (const std::exception&) {}
    if (items.find({46,8,32},false) != first) return 13;
    api->ClearItemData(first,"OWNER note");
    api->ClearItemTextureLayerType(first,0,1);
    if (api->GetItemTextureLayerType(first,0,1)!=UINT32_MAX ||
        !api->GetItemTextureLayerTexture(first,0,1,out) || out.text!="masks/new.dds") return 56;
    api->ClearItemTextureLayerTexture(first,0,1);
    if (!api->GetItemTextureLayerTexture(first,0,1,out) || !out.text.empty() ||
        !api->GetItemTextureLayerBlendMode(first,0,1,out) || out.text!="multiply") return 57;
    api->ClearItemTextureLayerBlendMode(first,0,1);
    if (!api->GetItemTextureLayerBlendMode(first,0,1,out) || !out.text.empty()) return 58;
    api->SetItemTextureLayerColor(first,0,1,0xff010101);
    api->SetItemTextureLayerColor(first,0,2,0xff000000);
    api->ClearItemTextureLayer(first,0);
    if (api->HasItemData(first,"Owner note") || !items.snapshot(first)->layers.empty()) return 14;
    if (!items.tracks(46) || items.tracks(20) || items.owners() != std::vector<ID>{46}) return 18;
    const auto world = items.find({109,17,0},true);
    items.transfer(109,0,46,33);
    if (!world || items.find({46,17,33},false) != world) return 19;
    items.transfer(46,33,0,0);
    if (items.snapshot(world)) return 20;
    items.forget(46);
    if (items.snapshot(first)) return 15;
    db.read(R"(<tintmasks><object override="true" path="armor/test.nif">
        <geometry><mask path="color.dds"/></geometry><geometry name="Top"><mask color="010203" alpha="1"/></geometry>
        </object></tintmasks>)");
    auto other = db.match("armor/test.nif","Top","");
    if (other.size() != 2 || other.at({0,1}).argb != 0xff010203 || blendMode("MuLtIpLy") != 2) return 16;
    if (db.all("armor/test.nif") != other || embedded(128,"test.dds",{},{})) return 21;
    auto hair = embedded(0,"a.dds",0xffffffff,0.5F);
    auto skin = embedded(1,"b.dds",0xfffffffe,1.0F);
    if (!hair || hair->source != ColorSource::hair || hair->argb>>24 != 127 ||
        !skin || skin->source != ColorSource::skin || embedded(0,"../invalid.dds",0,{})) return 22;
    Masks source{{{0,0},*hair},{{0,1},*skin}};
    const auto layer = orm::interop::describe(source,0);
    if (layer.colors.at(0)!=-1 || layer.colors.at(1)!=-2 || !orm::interop::updates(source,1) ||
        !orm::interop::updates(source,2) || orm::interop::updates(source,0)) return 23;
    orm::interop::TintAttributes attributes;
    attributes.layers[0].colors[0] = 0x88aa33bb;
    attributes.layers[0].paths[1] = std::make_shared<orm::interop::FixedString>("alt.dds");
    attributes.layers[0].types[-1] = 2;
    auto native = orm::interop::overrides(&attributes);
    if (native.size()!=2) return 24;
    merge(source,native);
    Palette palette;
    palette.append(source);
    if (palette.colors.at(0)!=0x88aa33bb || palette.slots.at(1)!=0 ||
        source.at({0,1}).path!="alt.dds" || orm::interop::updates(source,2)) return 25;
    if ((other.at({0,0}).argb>>24)!=0) return 41;
    auto inactive=embedded(0,"empty.dds",{},{}); // Native NIF layers default to zero opacity.
    auto packed=embedded(0,"packed.dds",0x35112233,{});
    if (!inactive || inactive->argb!=0x00ffffff || inactive->blend!="normal" ||
        !packed || packed->argb!=0x35112233) return 42;
    const auto rank=items.find({20,9,13},true);
    items.SetItemTextureLayerTexture(rank,0,1,"preserve.dds");
    Palette merged;
    auto firstMask=*packed;
    firstMask.colorIndex=1;
    auto secondMask=firstMask;
    secondMask.slot=7;
    secondMask.argb=0xfedcba98;
    merged.append(Masks{{{0,0},firstMask}});
    Palette extra;
    extra.append(Masks{{{7,0},secondMask}});
    merged.append(extra);
    const auto changes=merged.changes({{1,0xffaabbccU},{4,0x22U}});
    if (merged.colors.size()!=1 || merged.colors.at(1)!=secondMask.argb || merged.slots.at(1)!=7 ||
        changes.size()!=2 || !changes.contains({0,1}) || !changes.contains({7,1})) return 43;
    const Identity id{20,9,13};
    if (!items.setColors(rank,id,changes) || merged.current(items.snapshot(rank)->layers).at(1)!=0xffaabbcc ||
        items.GetItemTextureLayerColor(rank,0,1)!=0xffaabbcc ||
        items.GetItemTextureLayerColor(rank,7,1)!=0xffaabbcc) return 44;
    const auto before=items.snapshot(rank);
    if (items.setColors(rank,id,{{{0,1},1U},{{9,1},0U}}) ||
        items.setColors(rank,{20,9,14},changes) || items.snapshot(rank)!=before) return 45;
    const auto clear=merged.changes({{1,std::nullopt}});
    items.transfer(20,13,77,4);
    if (items.setColors(rank,id,clear) || !items.setColors(rank,{77,9,4},clear)) return 46;
    const auto clean=items.snapshot(rank);
    if (clean->layers.size()!=1 || clean->layers.at({0,1}).texture!="preserve.dds" ||
        clean->layers.at({0,1}).color || merged.current(clean->layers)!=merged.colors) return 47;
    db.read(R"(<tintmasks><object remappable="true" path="armor/two.nif">
        <geometry name="A"><mask slot="7" alpha="1" blend="CustomMode"/></geometry>
        <geometry name="B"><mask slot="3" alpha="1" color="skin"/></geometry>
        <geometry name="C" texture="2"><mask slot="7" alpha="1" color="hair"/></geometry>
        </object></tintmasks>)");
    auto channels=db.channels("armor/two.nif");
    if (channels.size()!=3 || channels.at({0,7}).blend!="CustomMode" ||
        orm::interop::updateSlots(channels,3)!=5 || orm::interop::updateSlots(channels,2)!=4 ||
        orm::interop::updateSlots(channels,1)!=1) return 48;
    auto otherFlags=channels;
    otherFlags.at({2,7}).source=ColorSource::fixed;
    if (orm::interop::updateSlots(otherFlags,7)!=1 || orm::interop::updateSlots(otherFlags,3)!=5 ||
        orm::interop::updateSlots(otherFlags,4) || orm::interop::restoredSlots(0,5,0) ||
        orm::interop::restoredSlots(5,4,0)!=4 || orm::interop::restoredSlots(5,5,4)!=1 ||
        orm::interop::restoredSlots(5,1,1)) return 79;
    auto hairEdit=channels;
    hairEdit.at({2,7}).argb=0;
    hairEdit.at({0,7}).argb=0xdeadbeef;
    auto restored=orm::interop::updateLayers(channels,hairEdit,4);
    if (restored.contains({2,7}) || restored.size()!=2 ||
        restored.at({0,7})!=channels.at({0,7}) || !orm::interop::updateLayers(restored,{},1).empty())
        return 49;
    TemplatePalette nativePalette;
    nativePalette.append(channels);
    if (nativePalette.colors.at(3)!=0xfffffffe || nativePalette.colors.at(7)!=0xffffffff ||
        nativePalette.slots.at(7)!=2 || nativePalette.slots.at(3)!=0) return 59;
    TemplatePalette byName;
    byName.append(remapped);
    if (!byName.slots.empty() || byName.colors.size()!=2 || byName.colors.at(0)!=0xffddaacc ||
        orm::interop::describe(remapped,0).slots.count(3)!=2 ||
        !orm::interop::describe(remapped,1).slots.empty() || !orm::interop::describe(source,0).slots.empty()) return 60;
    db.read(R"(<tintmasks><object remappable="true" path="armor/extend.nif">
        <geometry name="A"><mask alpha="1"/></geometry></object></tintmasks>)");
    auto noSlots=db.match("armor/extend.nif","A","");
    if (noSlots.at({0,0}).colorIndex!=0) return 61;
    db.read(R"(<tintmasks><object remappable="true" path="armor/extend.nif">
        <geometry name="A"><mask index="1" slot="3" alpha="1"/></geometry></object></tintmasks>)");
    auto more=db.match("armor/extend.nif","A","");
    if (more.at({0,0}).colorIndex!=-1 || more.at({0,1}).colorIndex!=3 ||
        db.channels("armor/extend.nif").size()!=1) return 62;
    db.read(R"(<tintmasks><object remappable="true" path="armor/alias.nif">
        <geometry name="A" texture="2">
          <mask index="1" slot="7" type="NORMALmap" color="SKIN_Color" alpha="1"/>
          <mask index="1" slot="3" type="ColorFill" color="HairTint" alpha="1"/>
          <mask index="2" slot="7" type="maskRGB" color="SkinTint" alpha="1"/>
        </geometry></object></tintmasks>)");
    auto aliases=db.match("armor/alias.nif","A","");
    const auto& one=aliases.at({2,1});
    const auto& two=aliases.at({2,2});
    const auto mapping=orm::interop::describe(aliases,2);
    if (mapping.slots.count(7)!=2 || mapping.slots.count(3)!=1 || one.colorIndex!=3 ||
        one.extraSlots!=std::vector<Index>{7} || one.type!=2 || one.source!=ColorSource::hair ||
        two.source!=ColorSource::skin || two.type!=1) return 63;
    TemplatePalette queried;
    queried.append(db.channels("armor/alias.nif"));
    if (queried.colors.size()!=2 || queried.colors.at(3)!=0xffffffff ||
        queried.colors.at(7)!=0xfffffffe || queried.slots.at(3)!=2 || queried.slots.at(7)!=2) return 64;
    Layers edits;
    edits[{2,3}].color=0x00000000;
    merge(aliases,edits);
    if (one.argb!=0 || two.source!=ColorSource::skin) return 65;
    edits[{2,7}].color=0xff123456;
    merge(aliases,edits);
    if (one.argb!=0xff123456 || two.argb!=one.argb) return 66;
    db.read(R"(<tintmasks><object remappable="true" path="armor/alias.nif">
        <geometry name="A" texture="2" override="true">
          <mask index="1" color="112233" type="NormalMap" alpha="1"/>
        </geometry></object></tintmasks>)");
    aliases=db.match("armor/alias.nif","A","");
    if (aliases.size()!=1 || aliases.at({2,1}).type!=0 ||
        orm::interop::describe(aliases,2).slots.size()!=2) return 67;
    db.read(R"(<tintmasks><object path="armor/alias.nif">
        <geometry name="A" texture="2"><mask index="1" color="112233"/></geometry>
        </object></tintmasks>)");
    if (db.channels("armor/alias.nif").size()!=1 || !db.channels("armor/alias.nif").contains({2,1}) ||
        orm::interop::describe(db.match("armor/alias.nif","A",""),2).slots.size()!=2) return 68;
    db.read(R"(<tintmasks><object override="true" path="armor/alias.nif">
        <geometry name="A" texture="2"><mask index="1" type="SolidColor"/></geometry>
        </object></tintmasks>)");
    if (!orm::interop::describe(db.match("armor/alias.nif","A",""),2).slots.empty()) return 69;
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 17;
}
