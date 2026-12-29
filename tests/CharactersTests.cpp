#include "orm/Characters.h"
#include "orm/MovieContract.h"
#include <unordered_map>
#include "orm/Materials.h"
#include "orm/PresetFiles.h"

#include <array>
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace RE { class Actor {}; }

namespace {
namespace fs = std::filesystem;
using namespace orm;
constexpr auto slot = "SKSE/Plugins/CharGen/Exported/Actor.jslot";
constexpr auto tint = "Textures/CharGen/Exported/Actor.dds";
constexpr auto mesh = "Meshes/CharGen/Exported/Actor.nif";

void check(bool ok, const char* message)
{
    if (!ok) throw std::runtime_error(message);
}

void mappedFace()
{
    struct Face {
        std::array<float,19> morphs{};
        std::array<std::int32_t,4> parts{};
        bool operator==(const Face&) const=default;
    };
    Face first, second, preset, later;
    first.parts[0]=-1;
    second.morphs[7]=0.5f;
    preset.morphs[2]=-0.75f;
    later.parts[2]=9;
    using characters::ApplySource;
    characters::Mapping<Face> map;
    AppearanceData clean,applied;
    applied.hair=0x123456;
    map.record(ApplySource::direct,21,11,clean,applied,first,&preset);
    check(!map.base && !map.face.recovery(11,&first),"Direct slot unexpectedly registered a mapping");
    map.record(ApplySource::character,21,11,clean,applied,first,&preset);
    check(map.base==21 && map.face.recovery(11,&first)==preset,"Missing LoadCharacterEx mapping");
    map.record(ApplySource::direct,21,11,applied,applied,preset,&later);
    auto visible=applied;
    map.colors.restore(visible);
    check(visible==applied && map.base==21 && !map.face.recovery(11,nullptr),
        "A prior mapping overwrote a subsequent direct appearance");
    map.record(ApplySource::native,21,11,clean,applied,first,&preset);
    check(map.base==21 && map.face.recovery(11,&first)==preset,"Native preset failed to register");
    map.record(ApplySource::native,23,11,applied,clean,later,&second);
    visible=clean;
    map.colors.restore(visible);
    check(visible==applied && !map.face.recovery(11,&first) && map.face.recovery(11,&later)==second,
        "Mixed different NPC bases");
    map.record(ApplySource::external,23,11,clean,applied,second,&first);
    check(!map.base && !map.face.recovery(11,nullptr),"External installation left a mapping");
    characters::MappedFace<Face> state;
    for (int cycle=0;cycle<2000;++cycle) {
        state.record(11,first,&preset);
        check(state.recovery(11,&first)==preset && state.recovery(11,nullptr)==preset,"recover reset NPC");
        check(!state.recovery(11,&preset) && !state.recovery(11,&second),"respect independent face change");
        check(!state.recovery(12,&first) && !state.recovery(0,nullptr),"respect a different race");
        state.record(11,preset,&later);
        check(state.recovery(11,&first)==later && !state.recovery(11,&preset),"preserve original template");
        state.record(12,second,&preset);
        check(!state.recovery(12,&first) && state.recovery(12,&second)==preset,"capture the new race template");
        state.record(11,std::nullopt,&preset);
        check(!state.recovery(11,&first) && state.recovery(11,nullptr)==preset,"original face unavailable");
        state.record(11,first,nullptr);
        check(!state.recovery(11,nullptr),"clear stale mapping when no face is applied");
    }
}

void mappedColors()
{
    AppearanceData initial,a,b;
    initial.hair=0x224466;
    initial.faceTextures={{0,"before.dds"},{1,"old.dds"},{6,"old-tint.dds"}};
    a.hair=0x880044;
    a.faceTextures={{0,"after.dds"},{2,"new.dds"},{6,"new-tint.dds"}};
    b.hair=0x334455;
    b.faceTextures={{1,"newer.dds"},{2,"later.dds"},{6,"later-tint.dds"}};
    characters::MappedColors binding;
    auto unchanged=initial;
    binding.restore(unchanged);
    check(unchanged==initial,"An empty mapping wrote colors");
    binding.record(initial,a);
    auto current=a;
    current.faceTextures[0]="external.dds";
    current.faceTextures[5]="foreign.dds";
    current.hair=0;
    auto expected=initial;
    expected.faceTextures[0]="external.dds";
    expected.faceTextures[5]="foreign.dds";
    expected.hair=0;
    binding.restore(current);
    check(current==expected,"Unrelated texture edit blocked tint recovery");
    current=a;
    current.faceTextures[1]="third-party.dds";
    current.faceTextures.erase(6);
    current.hair.reset();
    expected=initial;
    expected.faceTextures[1]="third-party.dds";
    expected.faceTextures.erase(6);
    expected.hair.reset();
    binding.record(current,b);
    current=b;
    binding.restore(current);
    check(current==expected,"Second mapping lost a prior third-party edit");
    binding={};
    binding.record(initial,a);
    for (int n=0;n<1000;++n) {
        binding.record(a,b);
        binding.record(b,a);
    }
    current=a;
    current.custom["Independent"]=0.75f;
    binding.restore(current);
    initial.custom["Independent"]=0.75f;
    check(current==initial,"Repeated mappings changed the original fields");
}

void fallback()
{
    auto file=*characters::File::parse(slot);
    const auto legacy=std::string("SKSE/Plugins/CharGen/Exported/Actor.slot");
    Preset original;
    original.weight=39.f;
    auto binary=serializeLegacyPreset(original,1,1);
    std::optional<std::string> json;
    unsigned calls{};
    const auto read=[&](const std::string& path)->std::optional<std::string> {
        ++calls;
        if (path==slot) return json;
        check(path==legacy,"unexpected preset fallback path");
        return binary;
    };
    check(!characters::readPreset(file,false,read) && calls==1,"native preset path must stay explicit");
    for (auto malformed:{"","{","{}",R"({"version":{"signature":0}})"}) {
        if (*malformed) json=malformed;
        calls=0;
        const auto found=characters::readPreset(file,true,read);
        check(found && found->weight==39.f && calls==2,"Papyrus .slot fallback after JSON failure");
    }
    bool rejected{};
    calls=0;
    try {(void)characters::readPreset(file,false,read);}
    catch (const std::exception&) {rejected=true;}
    check(rejected && calls==1,"native JSON error tried a different file");
    calls=0;
    original.weight=81.f;
    json=serializePreset(original,1,1);
    auto valid=characters::readPreset(file,true,read);
    check(valid && valid->weight==81.f && calls==1,"valid .jslot lost precedence");
    calls=0;
    const auto direct=characters::readPreset(*characters::File::parse(legacy),true,read);
    check(direct && direct->weight==39.f && calls==1,"recursive binary fallback");
    json.reset();
    binary.resize(4);
    rejected=false;
    try {(void)characters::readPreset(file,true,read);}
    catch (const std::exception&) {rejected=true;}
    check(rejected,"malformed secondary preset was accepted");
}

void provider()
{
    RE::Actor ref;
    int calls{};
    characters::Provider instance({
        [&](const characters::File& file,RE::Actor& actor) {
            ++calls;
            return file.slot == slot && file.tint == tint && !file.binary && &actor == &ref;
        },
        [&](const characters::File& file,RE::Actor& actor,characters::Flags flags) {
            ++calls;
            if (file.binary) throw std::runtime_error("Malformed legacy slot");
            return file.slot == slot && file.tint.empty() && &actor == &ref && flags == 15;
        },
        [&] {++calls;}
    });
    IPresetInterface* api = &instance;
    check(api->GetVersion() == 1,"Native v1");
    check(api->SavePreset(R"(Data\SKSE\Plugins\CharGen\Exported\Actor.jslot)",tint,&ref),"Native save");
    check(api->LoadPreset(slot,nullptr,&ref),"Native load without tint");
    check(!api->SavePreset(slot,nullptr,nullptr) && !api->LoadPreset(nullptr,tint,&ref),"Missing argument");
    check(!api->SavePreset("SKSE/Plugins/CharGen/Exported/A.slot",nullptr,&ref),"Legacy read only");
    check(!api->LoadPreset("SKSE/Plugins/CharGen/Exported/A.slot",nullptr,&ref),"Exception boundary");
    for (auto invalid : {"A.jslot","SKSE/Plugins/CharGen/../A.jslot","SKSE/Plugins/CharGen/./A.jslot",
        "Data/Skse/Plugins/CharGen/CON.jslot","SKSE/Plugins/CharGen/A.exe","SKSE/Plugins/CharGen/.jslot",
        "SKSE/Plugins/CharGen//A.jslot","SKSE/Plugins/CharGen/dir /A.jslot","C:/Data/SKSE/Plugins/CharGen/A.jslot"}) {
        check(!api->LoadPreset(invalid,tint,&ref),"Invalid slot path");
    }
    for (auto invalid : {"Textures/CharGen/../A.dds","Textures/Actors/A.dds","Textures/CharGen/A.dds.exe",
        "textures/chargen/aux.dds","Textures/CharGen/.dds","textures/chargen/ /../test.dds"}) {
        check(!api->SavePreset(slot,invalid,&ref),"Invalid texture path");
    }
    api->Revert();
    check(calls == 4,"Rejected input did not dispatch");
}

void standalonePreview()
{
    constexpr auto path="SKSE/Plugins/CharGen/Presets/Pack/Face A.jslot";
    constexpr auto cache="textures/interface/openrm/cache/presets/";
    const auto generated=std::string(cache)+"preset-42-12345678900-9-tint.dds";
    const auto all=IPresetInterface::kPresetApplyAll;
    RE::Actor model,other;
    unsigned previews{},persistent{};
    characters::Callbacks callbacks{
        [&](const auto&,auto&) {++persistent;return true;},
        [&](const auto&,auto&,auto) {++persistent;return true;},{}};
    characters::Provider withoutPreview(callbacks);
    check(!withoutPreview.LoadPreset(path,generated.c_str(),&model,all),"Missing preview callback");
    callbacks.preview=[&](const std::string& file,RE::Actor& actor) {
        ++previews;
        return file==path && &actor==&model;
    };
    characters::Provider provider(callbacks);
    check(provider.LoadPreset(path,generated.c_str(),&model,all),"Standalone preview was rejected");
    check(provider.LoadPreset(R"(Data\SKSE\Plugins\CharGen\Presets\Pack\Face A.jslot)",
        R"(DATA\Textures\Interface\OpenRM\Cache\Presets\PRESET-42-12345678900-9-TINT.DDS)",&model,all),
        "Mixed case preview");
    check(!provider.LoadPreset(path,generated.c_str(),&other,all),"Isolation refusal was ignored");
    check(!provider.SavePreset(path,generated.c_str(),&model),"Preview path accepted for saving");
    for (auto bad:{slot,"SKSE/Plugins/CharGen/Presets/Face.slot","SKSE/Plugins/CharGen/Presets2/Face.jslot",
        "SKSE/Plugins/CharGen/Presets/../Face.jslot","SKSE/Plugins/CharGen/Presets/.jslot",
        "SKSE/Plugins/CharGen/Presets/CON.jslot"}) {
        check(!provider.LoadPreset(bad,generated.c_str(),&model,all),"Preview outside the JSON preset root");
    }
    for (auto bad:{"other.dds","preset-tint.dds","preset-0-25-1-tint.dds","preset-42-1-tint.dds","preset-42-1-2.dds",
        "preset-42-1-2-tint.dds.bak","../preset-42-1-2-tint.dds","preset-42--2-tint.dds",
        "preset-42-1-2-3-tint.dds","preset-42-1-x-tint.dds","preset-4294967296-1-1-tint.dds",
        "preset-42-18446744073709551616-2-tint.dds"}) {
        const auto invalid=std::string(cache)+bad;
        check(!provider.LoadPreset(path,invalid.c_str(),&model,all),"Unrecognized preview marker");
    }
    check(previews==3 && !persistent,"Preview escaped into saved appearance state");
}

void bodyPresets()
{
    using Table=std::unordered_map<std::string,float,obm::NameHash,obm::NameEqual>;
    const auto all=IPresetInterface::kPresetApplyAll;
    constexpr auto actor=20u;
    const auto available=[](std::string_view) {return true;};
    for (auto mode:{obm::Merge::add,obm::Merge::average,obm::Merge::legacy}) {
        obm::Store live,preview,reloaded;
        live.setMerge(mode);
        preview.setMerge(mode);
        reloaded.setMerge(mode);
        live.set(actor,"Hips","OBody",0.75f);
        live.set(actor,"Hips","CBBE",-0.25f);
        live.set(actor,"Processed","OBody",0.f);
        // Insertions cross bucket boundaries. A sorted key map changes the
        // first two keys' total from 0.5 to 0.75 in mode 2 on MSVC.
        for (unsigned pass=0;pass<40;++pass) {
            if (pass) live.set(actor,"Hips","Owner"+std::to_string(pass),
                static_cast<float>(int(pass%9)-4)/8.f);
            Preset p;
            p.weight=50.f;
            p.extra.body=live.snapshot(actor).morphs;
            p.bodyRegistrationOrder=true;
            auto loaded=parsePreset(serializePreset(p,1,1));
            check(loaded.bodyRegistrationOrder && !characters::prepareBody(loaded,available),
                "Registration order missing after export");
            check(loaded.extra.body==p.extra.body,"Owner order changed after export");
            preview.replaceActor(actor,loaded.extra.body,false);
            auto selected=characters::select({},loaded.extra,all);
            reloaded.replaceActor(actor,selected.body,true);
            const auto expected=live.total(actor,"Hips");
            check(preview.total(actor,"Hips")==expected && reloaded.total(actor,"Hips")==expected &&
                reloaded.has(actor,"Processed","OBody"),"Preview or applied body changed");
            check(obm::encodeState(live.entries())==obm::encodeState(reloaded.entries()),"Preset changed key order");
            // Unmarked files use one intermediate hash table before
            // installation. Compare with two independent STL traversals.
            p.bodyRegistrationOrder=false;
            auto other=parsePreset(serializePreset(p,1,1));
            Table file,applied;
            for (const auto& e:live.entries()) if (e.morph=="Hips") file[e.key]=e.value;
            float raw{};
            for (const auto& [key,value]:file) {applied[key]=value; raw+=value;}
            float total{};
            for (const auto& [key,value]:applied)
                total=mode==obm::Merge::legacy && value>total ? value : total+value;
            if (mode==obm::Merge::average) total/=static_cast<float>(applied.size());
            check(!other.bodyRegistrationOrder && !characters::prepareBody(other,available),"Legacy preset");
            const auto resolved=other.extra.body;
            check(!characters::prepareBody(other,available) && resolved==other.extra.body,"Second read changed order");
            preview.replaceActor(actor,other.extra.body,false);
            check(preview.total(actor,"Hips")==total,"Reference preset traversal");
            unsigned rows{};
            movie::visitExtraMorphs(other.extra,[&](std::string_view label,float value,unsigned type,std::size_t) {
                if (label=="Hips") {++rows; check(type==3 && value==raw,"Unexpected preset detail sum");}
            });
            check(rows==1,"Missing preset detail");
        }
    }
    Preset p;
    p.extra=parseAppearance(R"({"bodyMorphs":[
        {"name":"Hips","keys":[{"key":"Missing.ESP","value":1},{"key":"OBody","value":0},
            {"key":"Present.ESL","value":0.25},{"key":"Regular.esp","value":0.125}]},
        {"name":"hIPS","keys":[{"key":"obody","value":0},{"key":"Regular.ESP","value":0.5}]},
        {"name":"Lost","keys":[{"key":"missing.esp","value":1},{"key":"Gone.ESM","value":1}]},
        {"name":"Marker","value":0,"keys":[{"key":"XPMSSE.esp.local","value":0},{"key":"Game.esm","value":0}]}
    ]})");
    const auto original=p.extra.body;
    int lookups{};
    const auto active=[&](std::string_view key) {
        ++lookups;
        return key=="Present.ESL" || key=="Game.esm" || key=="Regular.esp";
    };
    bool failed{};
    try {
        (void)characters::prepareBody(p,[](std::string_view)->bool {throw std::runtime_error("No profile");});
    } catch (const std::runtime_error&) {failed=true;}
    check(failed && p.extra.body==original && !p.bodyRegistrationOrder,"Partially applied plugin filter");
    check(characters::prepareBody(p,active)==3 && lookups==5,"Inactive plugin filtering or duplicate lookup");
    const auto& hips=p.extra.body.at("hips");
    const auto& markers=p.extra.body.at("Marker");
    check(p.extra.body.size()==2 && !p.extra.body.contains("Lost") && hips.size()==3 &&
        hips.at("OBody")==0.f && hips.at("Regular.esp")==0.5f && hips.at("Present.ESL")==0.25f &&
        markers.size()==3 && markers.contains("RSMLegacy") && markers.contains("XPMSSE.esp.local") &&
        markers.contains("Game.esm"),"Marker, active plugin, player key or alias lost");
    obm::Store live;
    live.set(actor,"Hips","Protected",0.75f);
    live.set(actor,"Clothing","OClothe",0.f);
    live.replaceActor(actor,p.extra.body,true);
    check(live.has(actor,"Clothing","OClothe") && live.has(actor,"Hips","OBody") &&
        live.get(actor,"Hips","Protected")==0.75f && !live.hasKey(actor,"Missing.ESP"),
        "Existing registrations lost during filtered load");
}

void preserveMaterialOwners()
{
    // PresetInterface applies each requested skin value separately. A node
    // reset does not remove armor, weapons or untouched skin properties.
    AppearanceData old,preset;
    old.overlays=true;
    old.skin={{4,false,{{8,-1,4,0.5f},{9,1,2,std::string("textures/held.dds")}}},
              {4,true,{{8,-1,4,0.7f}}},{8,false,{{8,-1,4,0.2f}}}};
    old.gear={{"Armor.esp|125","Armor.esp|24","Shell",false,false,{{8,-1,4,0.8f}}},
              {"Sword.esp|23","","Blade",true,false,{{8,-1,4,0.2f}}},
              {"Sword.esp|23","","Blade",true,true,{{8,-1,4,0.6f}}}};
    preset.skin={{4,false,{{8,0,4,0.3f},{9,2,2,std::string("textures/new.dds")}}},
               {4,false,{{8,255,4,0.9f}}}};
    preset.gear={{"sword.ESP|23","","blade",true,true,{{8,0,4,0.9f}}}};
    for (unsigned mask=0;mask<16;++mask) {
        const auto flags=static_cast<characters::Flags>(mask);
        auto merged=characters::select(old,preset,flags);
        check(merged.overlays==true && merged.skin.size()==3 && merged.gear.size()==3,
            "Unrelated view, equipment or membership was lost");
        check(merged.skin[1]==old.skin[1] && merged.skin[2]==old.skin[2] &&
              merged.gear[0]==old.gear[0] && merged.gear[1]==old.gear[1],"Wrong skin mask or weapon view");
        if (mask&8) {
            const auto& values=merged.skin[0].values;
            check(values.size()==3 && materials::get(values,9,1) &&
                materials::get(values,9,2) && materials::get(values,8) &&
                std::get<float>(materials::get(values,8)->data)==0.9f,"Lost texture or wrong skin priority");
        } else check(merged.skin==old.skin,"Unexpected skin writes");
        if (mask&1) {
            const auto& values=merged.gear[2].values;
            check(values.size()==1 && std::get<float>(values[0].data)==0.9f,"Wrong equipment key");
        } else check(merged.gear==old.gear,"Unexpected equipment writes");
        check(parseAppearance(serializeAppearance(merged))==merged,"Merged save failed");
        check(characters::select(merged,preset,flags)==merged,"Repeated import stacked materials");
    }
    AppearanceData full;
    for (std::uint32_t i=0;i<4096;++i) full.skin.push_back({i+1,false,{}});
    AppearanceData more;
    more.skin.push_back({5000,false,{{8,-1,4,0.4f}}});
    const auto all=IPresetInterface::kPresetApplyAll;
    bool refused{};
    try {(void)characters::select(full,more,all);} catch (const std::length_error&) {refused=true;}
    check(refused && full.skin.size()==4096,"Unsaveable skin registrations accepted");
    full.skin.resize(1);
    for (std::uint16_t i=0;i<1024;++i) full.skin[0].values.push_back({i,-1,4,1.f});
    more.skin={{1,false,{{1500,-1,4,1.f}}}};
    refused=false;
    try {(void)characters::select(full,more,all);} catch (const std::length_error&) {refused=true;}
    check(refused && full.skin[0].values.size()==1024,"Unsaveable skin properties accepted");
    more.skin[0].values[0].key=8;
    check(characters::select(full,more,all).skin[0].values.size()==1024,"Full slot cannot replace a value");
}

// Optional full-size regression for release validation. Each input must
// survive a co-save round trip before testing the larger combined record.
void largeProjection()
{
    AppearanceData old,incoming;
    for (unsigned index=0;index<16;++index) {
        SkinOverride item{1u<<index,false,{}};
        for (unsigned j=0;j<1024;++j)
            item.values.push_back({static_cast<std::uint16_t>(j+100),-1,2,std::string(1024,'a')});
        old.skin.push_back(std::move(item));
    }
    incoming.metadata="{\"extension\":\""+std::string(17u*1024*1024,'x')+"\"}";
    const auto oldSize=serializeAppearance(old).size();
    const auto newSize=serializeAppearance(incoming).size();
    auto merged=characters::select(old,incoming,IPresetInterface::kPresetApplyAll);
    bool rejected{};
    try {(void)characters::prepare(std::move(merged),characters::Destination::npc);}
    catch (const std::length_error&) {rejected=true;}
    check(rejected && old.skin.size()==16 && incoming.skin.empty(),"Published oversized appearance");
    std::cout<<"Rejected oversized projection from valid inputs of "<<oldSize<<" and "<<newSize<<" bytes\n";
}

void prepareAssignment()
{
    using characters::Destination;
    using characters::prepare;
    AppearanceData selected;
    selected.overrides.push_back({"Mark",{}});
    selected.hair=0;
    selected.body["Hips"]["OBody"]=0;
    selected.faceTextures[6]="tint.dds";
    const auto player=prepare(selected,Destination::player);
    const auto npc=prepare(selected,Destination::npc);
    const auto preview=prepare(selected,Destination::preview);
    check(!player.look.overlays && npc.look.overlays==true && !preview.look.overlays,"Overlay projection");
    for (const auto* staged:{&player,&npc,&preview}) {
        check(staged->body==selected.body && staged->look.body.empty() && staged->look.hair==0 &&
            staged->look.faceTextures==selected.faceTextures,"Stored body twice or lost a color");
        const auto bytes=serializeAppearance(staged->look);
        check(parseAppearance(bytes)==staged->look,"Unsaveable projection");
        check(staged->jsonBytes==(staged==&preview ? 0 : bytes.size()),"Wrong projected JSON size");
    }
    selected.overrides.push_back({"Body [Ovl0]",{}});
    const auto painted=prepare(selected,Destination::preview);
    check(!selected.overlays && painted.jsonBytes==0 && materials::visible(painted.look,false,true,false) &&
        materials::visible(painted.look,false,false,false),"Preview tattoos lost under player-only overlays");
    selected.overlays=false;
    check(prepare(selected,Destination::preview).look.overlays==false,"Preview enabled disabled overlays");
    check(prepare(selected,Destination::npc).look.overlays==false,"Lost explicit membership removal");
    selected.faceTextures[6]="../invalid.dds";
    for (const auto type:{Destination::player,Destination::npc}) {
        bool rejected{};
        try {(void)prepare(selected,type);} catch (const std::invalid_argument&) {rejected=true;}
        check(rejected && selected.body==player.body,"Rejected a projected slot too late");
    }
}

void flags()
{
    AppearanceData before,after;
    before.overrides.push_back({"old",{}});
    before.body["Weight"]["OBody"] = 1;
    before.gear.push_back({"Old.esp|A","","",false,false,{}});
    before.skin.push_back({1,false,{}});
    before.overlays = true;
    before.transforms.push_back({"old",true,{}});
    after.custom["Face"] = 1;
    after.hair = 0xCC55EE;
    after.faceTextures[1] = "Textures/CharGen/face.dds";
    after.body["Weight"]["Preset"] = 0.7F;
    after.overlays = false;
    for (unsigned mask=0;mask<16;++mask) {
        auto selected = characters::select(before,after,static_cast<characters::Flags>(mask));
        check(selected.custom == after.custom && selected.hair == after.hair &&
            selected.faceTextures == after.faceTextures,"Face is unconditional");
        const auto& nodes = mask & 1 ? after : before;
        check(selected.overrides == nodes.overrides && selected.gear == before.gear && selected.overlays == nodes.overlays,
            "Override selection");
        check(selected.body == (mask & 2 ? after.body : BodyMorphs{}),"Only requested keys merged");
        check(selected.transforms == (mask & 4 ? after : before).transforms,"Transform selection");
        check(selected.skin == before.skin,"Empty skin list cleared unrelated slots");
    }
}

struct Fixture {
    fs::path root = fs::temp_directory_path() /
        ("orm-characters-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Fixture() {check(fs::create_directory(root),"Test folder");}
    ~Fixture() {std::error_code ignored; fs::remove_all(root,ignored);}
};

std::string read(const fs::path& path)
{
    std::ifstream input(path,std::ios::binary);
    return std::string(std::istreambuf_iterator<char>{input},{});
}

void raceSelectionTest()
{
    int a{},b{},c{};
    int* current=&a;
    int calls{};
    const characters::ActorRaces<int> initial{&a,&a};
    const auto read=[&] {return characters::ActorRaces<int>{current,current};};
    const auto change=[&](int* race) {++calls;current=race;};
    {
        characters::RaceSelection selection(initial,&a,read,change);
        check(selection.activate() && !calls,"Switched a matching race");
    }
    {
        characters::RaceSelection selection(initial,&b,read,change);
        check(selection.activate() && current==&b && calls==1,"Failed initial race switch");
    }
    check(current==&a && calls==2,"Rejected race not restored");
    try {
        characters::RaceSelection selection(initial,&b,read,change);
        check(selection.activate(),"Switch before validation");
        throw std::invalid_argument("Missing active tint");
    } catch (const std::invalid_argument&) {}
    check(current==&a && calls==4,"Pre-edit exception lost original race");
    {
        characters::RaceSelection selection(initial,&b,read,[&](int*) {++calls;});
        check(!selection.activate(),"Accepted a refused race");
    }
    check(current==&a && calls==5,"Repeated a refused switch");
    for (auto* other:std::array<int*,2>{&c,nullptr}) {
        current=&a;
        characters::RaceSelection selection(initial,&b,read,change);
        check(selection.activate(),"Switch prior to replacement");
        current=other;
    }
    check(!current && calls==7,"Rollback changed another actor or race");
    {
        characters::RaceSelection selection(initial,&b,read,change);
        check(!selection.activate() && !current,"Switched a retired actor");
    }
    current=&a;
    {
        characters::RaceSelection selection(initial,&b,read,change);
        check(selection.activate(),"Accepted actor switch");
        selection.beginEdit();
    }
    check(current==&b && calls==8,"Reversed an edited actor");
}

void stagedRaceTest()
{
    using Races=characters::ActorRaces<int>;
    int requested{},invisible{},other{};
    for (bool baseFirst:{true,false}) {
        Races live{&other,&invisible};
        unsigned attempts{};
        {
            characters::RaceSelection delayed(live,&requested,[&] {return live;},[&](int* next) {
                ++attempts;
                (baseFirst ? live.base : live.active)=next;
            });
            check(!delayed.activate(),"Accepted a partial race switch");
        }
        check(attempts==1,"Repeated a switch still in progress");
    }
    for (auto initial:{Races{&requested,&invisible},Races{&other,&requested},Races{&other,&invisible}}) {
        auto live=initial;
        const auto read=[&] {return live;};
        unsigned calls{};
        {
            characters::RaceSelection refused(initial,&requested,read,[&](int*) {++calls;});
            check(!refused.activate(),"Accepted a mismatched active and base race");
        }
        check(calls==1 && live==initial,"Failed staging switch changed actor");
        const auto converge=[&](int* next) {++calls;live={next,next};};
        {
            characters::RaceSelection changed(initial,&requested,read,converge);
            live.active=&other;
            check(!changed.activate() && calls==1,"Overwrote an intervening race change");
        }
        live=initial;
        {
            characters::RaceSelection selected(initial,&requested,read,converge);
            check(selected.activate() && calls==2 && live.matches(&requested),"Skipped staging race switch");
            // Simulate failed post-switch validation. There is no single
            // original race to restore in a split state.
        }
        check(live.matches(&requested) && calls==2,"Installed a transient race on the NPC base");
    }
}

void stagedCharacterTest()
{
    Fixture fixture;
    const auto& root=fixture.root;
    const auto named=[](const std::string& name) {
        return characters::File::parse("SKSE/Plugins/CharGen/Exported/"+name+".jslot",
            "Textures/CharGen/Exported/"+name+".dds").value();
    };
    const auto temporary=named("PL_Slot3"),staged=named("Test_Character");
    Preset player;
    player.parts.push_back({3,0x123,"Skyrim.esm|000123"});
    player.hairColor=0x542010;
    player.tints.push_back({31,0x7F660055,"textures/actors/face.dds"});
    player.extra.body["Waist"]["Shape"]=0.375f;
    player.extra.overrides.push_back({"Body [Ovl0]",{{8,-1,4,0.625f},{9,0,2,std::string("overlays/test.dds")},
        {7,-1,3,std::int32_t{-12345}}}});
    const auto json=serializePreset(player,1,1);
    check(files::saveSlot(root,temporary.slot,json,temporary.tint,"DDS first"),"Export slot pair");
    const auto bytes=files::readSlot(root,temporary.slot),dds=files::readTint(root,temporary.tint);
    check(bytes && dds && files::saveSlot(root,staged.slot,*bytes,staged.tint,*dds),"Stage character pair");
    const auto preset=characters::readPreset(staged,true,[&](const auto& path) {return files::readSlot(root,path);});
    check(preset && preset->parts==player.parts && preset->hairColor==player.hairColor &&
        preset->tints==player.tints && files::readTint(root,staged.tint)==dds,"Lost actor or face tint in staging");
    const auto look=characters::select({},preset->extra,static_cast<characters::Flags>(15));
    auto assignment=characters::prepare(look,characters::Destination::npc);
    auto& npc=assignment.look;
    check(npc.overlays.value_or(false) && assignment.body==player.extra.body,"Missing NPC overlays or body");
    const materials::Target node{materials::Kind::node,{},{},"Body [Ovl0]"};
    for (int pass=0;pass<2;++pass) {
        // Project Legacy replays type 4 as a boolean. Canonical type 4 is
        // a float, already imported by LoadCharacterEx with all flags.
        check(!materials::record(npc,node,{8,-1,5,false}),"Boolean replay replaced alpha");
        for (const auto& prop:player.extra.overrides.front().values)
            if (prop.type!=4) materials::record(npc,node,prop);
        check(npc.overrides==player.extra.overrides,"Replay changed tattoo values");
    }
    check(files::saveSlot(root,staged.slot,json,staged.tint,"DDS updated") &&
        files::readTint(root,staged.tint)=="DDS updated","Rebinding returned an old loose tint");
    check(!files::readTint(root,staged.slot) && !files::readTint(root,"Textures/CharGen/../Old.dds") &&
        !files::readTint(root,"Textures/Other/Test.dds"),"Tint read escaped CharGen");
}

void faceActivationTest()
{
    Fixture fixture;
    const auto& root=fixture.root;
    const auto geom=root/"Data/Meshes/Actors/Character/FaceGenData/FaceGeom/Test.esp/00000ABC.nif";
    const auto tintFile=root/"Data/Textures/Actors/Character/FaceGenData/FaceTint/Test.esp/00000ABC.dds";
    files::FaceInstall incoming{{"Test.esp",0xABC},"new geometry","new tint",{}};
    int calls{};
    const auto reject=[&] {
        ++calls;
        check(read(geom)==incoming.nif && read(tintFile)==incoming.dds,"Actor activated with incomplete files");
        return false;
    };
    check(!files::installFace(root,incoming,reject) && calls==1,"Actor rejected face");
    check(!fs::exists(geom) && !fs::exists(tintFile),"Rejected actor left a new FaceGen pair");

    // A blocked second destination must not trigger any actor mutation.
    fs::create_directory(tintFile);
    check(!files::installFace(root,incoming,reject) && calls==1 && !fs::exists(geom),"Blocked tint switched race");
    fs::remove(tintFile);
    const auto staged=root/"staged.nif";
    std::ofstream(staged)<<"old geometry";
    fs::create_hard_link(staged,geom);
    std::ofstream(tintFile)<<"old tint";
    check(!files::installFace(root,incoming,reject) && calls==2 && fs::equivalent(staged,geom) &&
        read(geom)=="old geometry" && read(tintFile)=="old tint","Lost previous file or staging link on refusal");
    bool caught{};
    try {
        files::installFace(root,incoming,[]()->bool {throw std::runtime_error("Actor gone");});
    } catch (const std::runtime_error& ex) {
        caught=std::string_view(ex.what())=="Actor gone";
    }
    check(caught && fs::equivalent(staged,geom) && read(tintFile)=="old tint","Failed to restore after exception");

    unsigned selected{},applied{};
    const auto selectRace=[&]{++selected;return true;};
    check(!files::installFace(root,incoming,selectRace,[&] {
        ++applied;
        check(selected==1 && read(geom)==incoming.nif && read(tintFile)==incoming.dds,
            "Late assignment ran outside the FaceGen transaction");
        check(!files::installFace(root,incoming),"Late assignment lost the face reservation");
        return false;
    }) && applied==1 && fs::equivalent(staged,geom) && read(tintFile)=="old tint",
        "A rejected assignment committed FaceGen after switching race");
    caught=false;
    try {
        files::installFace(root,incoming,selectRace,[&]() -> bool {
            ++applied;
            throw std::runtime_error("Invalid active head list");
        });
    } catch (const std::runtime_error& ex) {
        caught=std::string_view(ex.what())=="Invalid active head list";
    }
    check(caught && applied==2 && fs::equivalent(staged,geom) && read(tintFile)=="old tint",
        "Late exception lost previous FaceGen files");
    check(!files::installFace(root,incoming,[]{return false;},[&]{++applied;return true;}) &&
        applied==2 && fs::equivalent(staged,geom),"Applied a rejected race");
    check(!files::installFace(root,incoming,[&] {
        std::ofstream(tintFile)<<"replacement";
        return true;
    },[&]{++applied;return true;}) && applied==2 && read(tintFile)=="replacement" && fs::equivalent(staged,geom),
        "Late apply accepted a changed destination");
    std::ofstream(tintFile)<<"old tint";

    check(files::installFace(root,incoming,[&] {
        check(!files::installFace(root,incoming) && files::removeFace(root,incoming.id)==0,
            "Nested FaceGen write disturbed pending pair");
        check(files::saveSlot(root,slot,"{}"),"Activation blocked independent slot writes");
        return true;
    },[&]{++applied;return true;}) && applied==3,"Accepted actor installation");
    check(read(geom)==incoming.nif && read(tintFile)==incoming.dds && read(staged)=="old geometry" &&
        !fs::equivalent(staged,geom),"Successful installation changed staging file");

    incoming.nif="replacement geometry";
    incoming.dds="replacement tint";
    check(!files::installFace(root,incoming,[&] {
        std::ofstream(tintFile)<<"different publisher";
        return false;
    }) && read(tintFile)=="different publisher" && read(geom)=="new geometry",
        "Rollback overwrote an outside replacement");
}
void filesTest()
{
    check(characters::faceRemovalResult(false,0)==-1 && characters::faceRemovalResult(true,-1)==0,
        "Missing FaceGen owner advertised successful removal");
    for (int flags=0;flags<=3;++flags)
        check(characters::faceRemovalResult(true,flags)==flags,"FaceGen result bits lost");
    Fixture fixture;
    const auto& root = fixture.root;
    const auto data = root / "Data";
    const auto nif = "Gamebryo File Format, Version 20.2.0.7\nScene";
    const files::FaceId face{"Test.esl",0xABC};
    check(!files::saveSlot(root,slot,"{}",tint,"",mesh,nif) && !fs::exists(data/mesh),"Missing data");
    check(files::saveSlot(root,slot,"{}",tint,"DDS A",mesh,nif),"Three-file export");
    check(files::readSlot(root,slot) == "{}" && read(data/tint) == "DDS A" && read(data/mesh) == nif,"Read export");
    check(files::saveSlot(root,slot,"2",tint,"DDS B",mesh,nif),"Overwrite");
    check(files::saveSlot(root,slot,"3",tint,"DDS C",mesh,nif),"Overwrite again");
    check(read(data/(std::string(slot)+".bak")) == "{}" && read(data/(std::string(tint)+".bak")) == "DDS A","First backup retained");
    check(!files::saveSlot(root,slot,"4","Textures/Actors/Bad.dds","DDS D",mesh,"bad") && read(data/mesh) == nif &&
        files::readSlot(root,slot) == "3","Failed transaction left previous versions");
    auto build = [](files::FaceInstall& files) {
        if (!files.nif.starts_with("Gamebryo") || files.dds != "DDS C") return false;
        files.nif += files.tintPath;
        return true;
    };
    check(!files::prepareFace(root,{"../Test.esp",1},"Actor",build) && !files::prepareFace(root,{"X.bsa",1},"Actor",build) &&
        !files::prepareFace(root,face,"../Actor",build) && files::removeFace(root,{"Y.esp",0}) == -1,"Face path confinement");
    check(!files::prepareFace(root,face,"Actor",[](files::FaceInstall&){return false;}),"Invalid mesh rejected");
    const auto geom = data/"Meshes/Actors/Character/FaceGenData/FaceGeom/Test.esl/00000ABC.nif";
    const auto texture = data/"Textures/Actors/Character/FaceGenData/FaceTint/Test.esl/00000ABC.dds";
    auto prepared = files::prepareFace(root,face,"Actor",build);
    check(prepared && !fs::exists(geom) && !fs::exists(texture) &&
        prepared->tintPath == "Textures\\Actors\\Character\\FaceGenData\\FaceTint\\Test.esl\\00000ABC.dds",
        "Preparation does not modify files");
    check(files::installFace(root,*prepared),"Install on unique actor");
    check(read(geom) == nif+prepared->tintPath && read(texture) == "DDS C" && read(data/mesh) == nif,
        "Retarget the installation only");
    check(files::removeFace(root,face) == 3 && files::removeFace(root,face) == 0,"Remove flags");
    check(!fs::exists(geom) && !fs::exists(texture),"Retired files");
    files::removeExport(root,"../Actor");
    check(files::readSlot(root,slot) == "3","Invalid removal ignored");
    files::removeExport(root,"Actor");
    check(!fs::exists(data/mesh) && !fs::exists(data/tint) && !files::readSlot(root,slot),"Removed export");
    int backups{};
    for (const auto& file: fs::recursive_directory_iterator(root)) {
        auto name = file.path().filename().string();
        if (name.ends_with(".bak") && name.contains(".removed-")) ++backups;
        check(!name.ends_with(".tmp"),"Temporary file leaked");
    }
    check(backups == 5,"Reversible removals");
    std::ofstream(geom)<<"mesh only";
    fs::create_directory(texture);
    check(files::removeFace(root,face)==1 && fs::is_directory(texture),"Mesh removal reported a tint");
    fs::remove(texture);
    std::ofstream(texture)<<"tint only";
    fs::create_directory(geom);
    check(files::removeFace(root,face)==2 && fs::is_directory(geom),"Tint removal reported a mesh");
}
} // namespace

int main(int argc,char** argv)
try {
    if (argc==2 && std::string_view(argv[1])=="--large") {
        largeProjection();
        return 0;
    }
    check(argc==1,"Usage: CharactersTests [--large]");
    mappedFace();
    mappedColors();
    fallback();
    provider();
    standalonePreview();
    bodyPresets();
    preserveMaterialOwners();
    flags();
    prepareAssignment();
    filesTest();
    raceSelectionTest();
    stagedRaceTest();
    stagedCharacterTest();
    faceActivationTest();
    std::cout << "Preset interface, selection flags and character exports passed\n";
    return 0;
} catch (const std::exception& ex) {
    std::cerr << ex.what() << '\n';
    return 1;
}
