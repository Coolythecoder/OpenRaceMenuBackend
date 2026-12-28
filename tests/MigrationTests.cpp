#include "orm/Migration.h"
#include "orm/Dyes.h"

#include <bit>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using namespace orm::migration;
using Bytes = std::vector<std::uint8_t>;

struct Block {
    ID type{},version{};
    Bytes bytes;
    Block(std::string_view tag,ID v) : version(v)
    {
        for (unsigned char c : tag) type=type*256+c;
    }
    Block& byte(ID i) {bytes.push_back(static_cast<std::uint8_t>(i)); return *this;}
    Block& small(ID i) {return byte(i).byte(i>>8);}
    Block& word(ID i) {return small(i).small(i>>16);}
    Block& wide(ID i,ID high=0) {return word(i).word(high);}
    Block& number(float f) {return word(std::bit_cast<ID>(f));}
    Block& text(std::string_view value)
    {
        small(static_cast<ID>(value.size()));
        bytes.insert(bytes.end(),value.begin(),value.end());
        return *this;
    }
};
struct Example {
    std::vector<Block> records;
    Block& add(std::string_view tag,ID version=3) {return records.emplace_back(tag,version);}
    Snapshot decode(Diagnostics* report=nullptr) const
    {
        std::size_t i{};
        const Remap remap{
            [](ID id){return id==55 ? 0U : id+100;},
            [](std::uint64_t h){return static_cast<ID>(h)+200;},
            [](ID id){return "Mod.esp|"+std::to_string(id);},
            true};
        Bytes buffer;
        return read([&]() -> std::optional<Record> {
            if (i==records.size()) return {};
            const auto& block=records[i++];
            // Exercise the same buffer reuse as the native SKSE callback.
            buffer=block.bytes;
            return Record{block.type,block.version,buffer};
        },remap,report);
    }
};
void check(bool test,const char* what)
{
    if (!test) throw std::runtime_error(what);
}
void reject(const Example& malformed)
{
    try { (void)malformed.decode(); }
    catch (const std::exception&) {return;}
    throw std::runtime_error("Malformed migration accepted");
}

Example fixture()
{
    Example sample;
    sample.add("STTB").word(9).text("OBody").text("Width").text("Jaw").text("Head.tri")
        .text("NPC Head [Head]").text("XPMSE").text("a.dds").text("multiply").text("slot");
    sample.add("MRST",2).word(1);
    sample.add("MRPH",2).word(2).number(-0.75F);
    sample.add("SCDT",2).small(1);
    sample.add("SCPT",2).word(3).small(1).small(17).number(1.5F).number(0).number(-1);
    sample.add("MRPH").word(42);
    sample.add("MRDT").word(1).word(1).word(2).word(0).number(0).word(5).number(0.875F);
    sample.add("MRPH").word(55); // no longer installed
    sample.add("MRDT").word(1).word(1).word(1).word(0).number(1);
    sample.add("ACTM").wide(42).byte(1).byte(1).byte(2).byte(0).word(1);
    sample.add("NOTM").word(4).word(1);
    sample.add("NOEN").word(5);
    sample.add("OVST").word(1);
    // The first-person index and count follow the last third-person value.
    sample.add("OVRV").small(30).byte(4).byte(0).number(1.25F).byte(1).word(1);
    sample.add("NOTM").word(4).word(1);
    sample.add("NOEN").word(5);
    sample.add("OVST").word(1);
    sample.add("OVRV").small(31).byte(4).byte(2).number(2.5F);
    sample.add("AOVL",1).wide(42);
    sample.add("NDEN").wide(42).byte(1).byte(1).word(1);
    sample.add("NOEN").word(4);
    sample.add("OVST").word(2);
    sample.add("OVRV").small(9).byte(2).byte(0).word(6);
    sample.add("OVRV").small(6).byte(1).wide(4,88);
    sample.add("ACEN").wide(42).byte(1).byte(1).word(1);
    sample.add("AREN").wide(9).word(1);
    sample.add("AAEN").wide(10).word(1);
    sample.add("NOEN").word(4);
    sample.add("OVST").word(1);
    sample.add("OVRV").small(7).byte(3).word(0xff123456);
    sample.add("WPEN").wide(42).byte(1).byte(1).byte(1).byte(1).word(1);
    sample.add("WAEN").wide(11).word(1);
    sample.add("NOEN").word(4);
    sample.add("OVST").word(1);
    sample.add("OVRV").small(20).byte(5).byte(0).byte(1);
    sample.add("SKNR").wide(42).byte(1).byte(1).byte(1).byte(0).word(1);
    sample.add("SKND").wide(0x40);
    sample.add("OVST").word(1);
    sample.add("OVRV").small(8).byte(4).number(0.75F);
    sample.add("ITEE",2).word(10).word(1);
    sample.add("IDAT",2).word(8).small(12).word(42).word(9).word(2);
    sample.add("TINT",2).word(1).word(1).word(3).byte(15).word(0xff123456).word(6).word(7).byte(2);
    sample.add("IKVP",2).word(8).word(1);
    sample.add("UNKN",9).word(0);
    return sample;
}

void testFields()
{
    const auto sample=fixture();
    auto state=sample.decode();
    check(state.records==sample.records.size() && state.unknown==1 && state.unresolved==1,"Section accounting");
    obm::Store body;
    body.replace(state.body);
    check(body.has(142,"Width","OBody") && body.get(142,"Width","OBody")==0 &&
        body.get(142,"Width","XPMSE")==0.875F && state.body.size()==2,"Remapped and zero keys");
    auto& player=state.looks.at({0x14,true});
    check(player.custom.at("Jaw")==-0.75F && player.sculpt.at("Head.tri").offsets.at(17).z==-1,"Custom face and sculpt");
    auto& npc=state.looks.at({142,true});
    check(npc.overlays.value_or(false) && state.looks.at({142,false}).overlays.value_or(false),"Overlay flag");
    check(npc.transforms.size()==2 && !npc.transforms.front().firstPerson && npc.transforms.back().firstPerson &&
        std::get<float>(npc.transforms.back().keys.at("XPMSE").at(0).data)==2.5F,"Nested perspectives");
    const auto& node=npc.overrides.at(0).values;
    check(std::get<std::string>(node.at(0).data)=="a.dds" &&
        std::get<std::string>(node.at(1).data)=="Mod.esp|204","Shader texture and VM texture-set handle");
    check(npc.gear.size()==2 && npc.gear[0].addon=="Mod.esp|110" && npc.gear[1].firstPerson &&
        npc.gear[1].weapon && std::get<bool>(npc.gear[1].values.at(0).data),"Equipment overrides");
    check(npc.skin.at(0).slotMask==0x40,"Skin slot bits are not form IDs");
    orm::dyes::Store items({});
    items.load(*state.items,[](ID i){return i;});
    const auto item=items.snapshot(8);
    check(item && item->id==orm::dyes::Identity{142,109,12} && item->values.at("slot")=="Width" &&
        item->layers.at({1,3})==orm::dyes::Layer{0xff123456,2,"multiply","a.dds"},"Inventory rank, UID and mask fields");

    auto old=sample;
    auto& tint=old.records.at(old.records.size()-3);
    tint.bytes.resize(tint.bytes.size()-5);
    tint.wide(0xffffffff,0x77777777).wide(8,1).byte(2);
    state=old.decode();
    check(state.skippedBlends==1,"Serialized shared pointer was not skipped");
    items.load(*state.items,[](ID i){return i;});
    check(items.snapshot(8)->layers.at({1,3})==orm::dyes::Layer{0xff123456,2,{},"a.dds"},
        "Preserve neighboring dye fields");
}

void testLegacy()
{
    Example old;
    old.add("STTB",2).word(2).text("Body").word(31).text("Mod").word(77);
    old.add("MRST",1).word(1);
    old.add("MRPH",1).text("Brow").number(1);
    old.add("MRPH",2).wide(20,7);
    old.add("MRDT",2).word(1).word(31).word(1).word(77).number(0.5F);
    old.add("MRPH",1).wide(11,8);
    old.add("MRST",1).word(1);
    old.add("MRPV",1).byte(2).byte('H').byte('P').number(-1);
    auto parsed=old.decode();
    check(parsed.body.size()==2 && parsed.body.front().actor==220 && parsed.body.front().key=="Mod" &&
        parsed.body.back().key=="RSMLegacy" && parsed.looks.at({0x14,true}).custom.at("Brow")==1,"Older encodings");
}

void testVersionTwoOverrideStrings()
{
    // RaceMenu 0.4.14 writes a v3 table but a v2 override tree. The
    // texture ID exceeds the two bytes left after reading it as a length.
    Example sample;
    sample.add("STTB").word(5).text("other.dds").text("Body [Ovl0]").text("Width").text("Mod").text("tattoo.dds");
    sample.add("AOVL",1).wide(42);
    sample.add("NDEN",2).wide(42).byte(2).byte(0).word(1);
    sample.add("NOEN",2).word(1);
    sample.add("OVST",2).word(1);
    sample.add("OVRV",2).small(9).byte(2).byte(0).word(0).byte(1).word(1); // next gender
    sample.add("NOEN",2).word(1);
    sample.add("OVST",2).word(1);
    sample.add("OVRV",2).small(9).byte(2).byte(0).word(4);
    sample.add("MRPH").word(42);
    sample.add("MRDT").word(1).word(2).word(1).word(3).number(0.5F);
    const auto state=sample.decode();
    const auto texture=[&](bool female) {
        return std::get<std::string>(state.looks.at({142,female}).overrides.at(0).values.at(0).data);
    };
    check(state.imported()==sample.records.size() && texture(false)=="other.dds" &&
        texture(true)=="tattoo.dds" && state.body.at(0).value==0.5F,"SE override string IDs or neighboring records lost");
    auto malformed=sample;
    malformed.records[8].bytes.pop_back();
    reject(malformed);
    malformed.records[8].bytes.resize(4);
    malformed.records[8].text("ab"); // invalid ID, must not fall back to a literal
    reject(malformed);

    Example older;
    older.add("STTB",2).word(3).text("Hand").word(10).text("Owner").word(11).text("Wrist").word(12);
    older.add("ACTM",2).wide(42).byte(1).byte(1).byte(1).byte(0).word(1);
    older.add("NOTM",2).word(10).word(1);
    older.add("NOEN",2).word(11);
    older.add("OVST",2).word(1);
    older.add("OVRV",2).small(40).byte(2).word(12);
    const auto legacy=older.decode();
    check(std::get<std::string>(legacy.looks.at({142,true}).transforms.at(0).keys.at("Owner").at(0).data)=="Wrist",
        "Legacy explicit string IDs in v2 transforms");
}

void testVersionOneInventory()
{
    Example old;
    old.add("STTB",1).word(2).text("Pattern").word(99).text("Old").word(112);
    old.add("ITEE",1).word(15).word(3);
    old.add("IDAT",1).word(7).small(9).wide(24,9).wide(27,2).word(2);
    old.add("TINT",1).word(1).word(3).word(0xFFDDBBAA);
    old.add("IKVP",1).word(99).word(112);
    old.add("IDAT",1).word(8).small(23).wide(55).wide(11,7).word(1);
    old.add("TINT",1).word(1).word(1).word(123);
    old.add("IDAT",1).word(10).small(77).wide(19,1).wide(21,2).word(0);
    Diagnostics d;
    const auto parsed=old.decode(&d);
    check(parsed.items && d.skipped==2 && d.imported()==6 && d.missingItems==1 && d.unresolved==1,
        "Nested legacy inventory counts");
    orm::dyes::Store items({});
    items.load(*parsed.items,[](ID id){return id;});
    const auto first=items.snapshot(7);
    check(first && first->id==orm::dyes::Identity{224,227,9} &&
        first->layers.at({0,3}).color==0xFFDDBBAA && first->values.at("Pattern")=="Old" &&
        !items.snapshot(8) && items.snapshot(10)->id==orm::dyes::Identity{219,221,77},
        "Version one handles, masks, attributes or subsequent item lost");
    auto malformed=old;
    malformed.records[2].bytes.resize(18);
    reject(malformed);
    auto mismatched=old;
    mismatched.records[3].version=2;
    try {mismatched.decode(&d);} catch (const std::exception&) {}
    check(!d.imported() && d.unsupported==1 && !d.rejected && d.lastVersion==2 &&
        d.lastType==old.records[3].type,"Child version diagnostic");
    try {malformed.decode(&d);} catch (const std::exception&) {}
    check(!d.imported() && d.rejected==1 && d.unsupported==0 && d.records==3,"Malformed record diagnostic");
    old.records[1].version=4;
    try {old.decode(&d);} catch (const std::exception&) {}
    check(!d.imported() && d.unsupported==1 && d.rejected==0 && d.records==2,"Parent version diagnostic");
}

void testOrder()
{
    for (bool backendFirst : {false,true}) {
        for (bool hasBackend : {false,true}) {
            LoadOrder load;
            if (backendFirst) load.backend(hasBackend);
            if (load.wantsOriginal()) load.original(fixture().decode());
            if (!backendFirst) {
                check(!load.take(),"Early import before precedence is known");
                load.backend(hasBackend);
            }
            check(load.take().has_value()==!hasBackend,"Authoritative backend section");
            check(!load.take(true),"Double import");
        }
    }
    LoadOrder load;
    load.original(fixture().decode());
    check(load.take(true).has_value(),"Absent backend callback");
    load={};
    load.backend(false);
    load.original({});
    check(!load.take(true),"Missing original section");
    load={};
    auto partial=fixture().decode();
    partial.unknown=partial.records+1;
    load.original(std::move(partial));
    auto accepted=load.take(true);
    check(accepted && !accepted->body.empty(),"Skipped valid values after unknown properties");
    load={};
    Example unsupported;
    unsupported.add("FUTR").word(42);
    load.original(unsupported.decode());
    check(!load.take(true),"Empty recovery replaced live values");
}

void testMalformed()
{
    Example cleared;
    cleared.add("STTB").word(1).text("Chest");
    cleared.add("MRPH").word(12);
    cleared.add("MRDT").word(1).word(0).word(0);
    LoadOrder order;
    order.original(cleared.decode());
    auto snapshot=order.take(true);
    check(snapshot && snapshot->emptyNames==std::vector<obm::EmptyName>{{112,"Chest"}} &&
        snapshot->body.empty(),"Empty morph was discarded or converted to a marker");
    Example lost;
    lost.add("STTB").word(2).text("Body").text("Key");
    for (auto id : {1U,0U,3U}) {
        auto& parent=lost.add("MRPH");
        if (id) parent.word(id);
        lost.add("MRDT").word(1).word(0).word(1).word(1).number(0.1F*id);
    }
    const auto restored=lost.decode();
    check(restored.unresolved==1 && restored.skippedBodyValues==1 && restored.body.size()==2 &&
        restored.body.front().actor==101 && restored.body.back().actor==103,
        "Missing actor ID contaminated neighboring records");
    auto incomplete=lost;
    incomplete.records[4].bytes.pop_back();
    reject(incomplete);
    lost.records[3].byte(0);
    reject(lost);
    auto sample=fixture();
    for (std::size_t i=0; i+1<sample.records.size(); ++i) {
        auto truncated=sample;
        truncated.records[i].bytes.pop_back();
        reject(truncated);
    }
    auto trailing=sample;
    trailing.records[2].byte(1);
    reject(trailing);
    Example wrong;
    wrong.add("MRST",2).word(1);
    wrong.add("MRPH",2).word(0).number(0);
    reject(wrong);
    Example huge;
    huge.add("STTB").word(UINT32_MAX);
    reject(huge);
    Example nan;
    nan.add("MRST",1).word(1);
    nan.add("MRPH",1).text("N").number(std::numeric_limits<float>::infinity());
    reject(nan);
    Example missing;
    missing.add("MRPH").word(12);
    reject(missing);
    Example orphan;
    orphan.add("OVST").word(1);
    reject(orphan);
}
}  // namespace

int main()
try {
    testFields();
    testLegacy();
    testVersionTwoOverrideStrings();
    testVersionOneInventory();
    testOrder();
    testMalformed();
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
