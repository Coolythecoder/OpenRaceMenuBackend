// SPDX-License-Identifier: GPL-3.0-or-later
#include "obm/Core.h"
#include "orm/BodySettings.h"
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <functional>
#include <iostream>
#include <limits>
#include <random>
#include <thread>
using namespace obm;
namespace {
void require(bool ok,const char* msg="check failed") {if(!ok) throw Error(msg);}
template<class F> void rejects(F&& f) {bool threw=false;try {f();}catch(const Error&) {threw=true;}require(threw,"expected checked rejection");}
void u16(Bytes& b,std::uint16_t v){b.push_back(std::uint8_t(v));b.push_back(std::uint8_t(v>>8));}
void u32(Bytes& b,std::uint32_t v){for(unsigned i=0;i<32;i+=8)b.push_back(std::uint8_t(v>>i));}
void set32(Bytes& b,std::size_t offset,std::uint32_t v){for(unsigned i=0;i<4;++i)b.at(offset+i)=std::uint8_t(v>>(8*i));}
void f32(Bytes& b,float v){u32(b,std::bit_cast<std::uint32_t>(v));}
void name(Bytes& b,const char* s){auto n=std::strlen(s);b.push_back(std::uint8_t(n));b.insert(b.end(),s,s+n);}
Bytes fixture(bool uv=true){
 Bytes b{'P','I','R','T'};u16(b,1);name(b,"Body");u16(b,1);name(b,"Width");f32(b,0.01f);u16(b,2);
 u16(b,0);u16(b,100);u16(b,0);u16(b,0);
 u16(b,1);u16(b,std::uint16_t(-100));u16(b,0);u16(b,0);
 if(uv){u16(b,1);name(b,"Body");u16(b,1);name(b,"Width");f32(b,0.001f);u16(b,1);u16(b,0);u16(b,100);u16(b,0);}
 return b;
}
Bytes legacyFixture(){
 // BodySlide's legacy reader skips both size metadata words and reads u32 counts/indices.
 // Keep metadata zero so tests exercise the count/remaining-input bounds, not invented size semantics.
 Bytes b{0,'I','R','T'};u32(b,1);name(b,"Body");u32(b,0);u32(b,1);name(b,"Width");u32(b,0);u32(b,2);
 u32(b,0);f32(b,1);f32(b,0);f32(b,0);
 u32(b,1);f32(b,-1);f32(b,0);f32(b,0);
 return b;
}
constexpr std::size_t legacyShapeSize=13,legacyMorphCount=17,legacyMorphSize=27,legacyDeltaCount=31,legacyDeltas=35;
Bytes vertices(){Bytes b;f32(b,10);f32(b,2);f32(b,3);u16(b,floatToHalf(0.5f));u16(b,floatToHalf(0.25f));
 f32(b,20);f32(b,2);f32(b,3);u16(b,floatToHalf(0.5f));u16(b,floatToHalf(0.25f));return b;}
float at(const Bytes& b,std::size_t offset){float v;std::memcpy(&v,b.data()+offset,4);return v;}
void near(float a,float b,float tol=0.0001f){require(std::abs(a-b)<=tol,"floating point mismatch");}
void checkUsage(const Store& store)
{
    std::vector<EmptyName> empty;
    const auto rows=store.entries(&empty);
    const auto usage=store.usage();
    require(usage.values==rows.size()+empty.size(),"Incorrect body registration count");
    require(usage.bodyBytes==encodeState(rows).size(),"Incorrect BODY byte count");
    require(usage.nameBytes==encodeEmptyNames(empty).size(),"Incorrect BNAM byte count");
}

// Exercise actual wire limits. This is a separate, high-memory run so
// parallel test workers do not all build a 128 MiB archive at once.
void bodyLimits()
{
    Store store;
    const auto key=std::string(255,'k');
    const auto name=[](std::size_t i) {
        auto text=std::to_string(i);
        text.resize(255,'x');
        return text;
    };
    constexpr auto entries=(Limits::fileBytes-BodyUsage::bodyHeader)/520;
    constexpr auto remainder=Limits::fileBytes-BodyUsage::bodyHeader-entries*520;
    static_assert(remainder==516);
    for (std::size_t i=0;i<entries;++i)
        store.set(static_cast<FormID>(i/4+1),name(i%4),key,1);
    const auto lastKey=std::string(remainder-265,'s');
    store.set(97001,name(4),lastKey,0);
    require(store.usage().bodyBytes==Limits::fileBytes,"Expected an exact BODY fit");
    const auto saved=store.snapshot(97001).revision;
    const Morphs incoming{{"a",{{"b",0.F}}}};
    rejects([&]{store.set(97002,"a","b",0);});
    rejects([&]{store.applyKey(97002,"b",{{"a",0.F}},false);});
    rejects([&]{store.checkActor(97001,incoming,true);});
    rejects([&]{store.replaceActor(97001,incoming,true);});
    store.checkActor(97001,incoming,false);
    require(!store.contains(97002) && store.snapshot(97001).revision==saved &&
        store.has(97001,name(4),lastKey),"A refused update changed the live BODY state");
    checkUsage(store);
    store.erase(97001);
    require(store.set(97002,"a","b",0),"Freed BODY bytes were not reusable");
    store.clear();
    checkUsage(store);

    std::vector<EmptyName> empty;
    constexpr auto registrations=(Limits::fileBytes-BodyUsage::namesHeader)/260-1;
    static_assert(Limits::fileBytes-BodyUsage::namesHeader-registrations*260==264);
    empty.reserve(registrations+2);
    for (std::size_t i=0;i<registrations;++i)
        empty.push_back({static_cast<FormID>(i/8+1),name(i%8)});
    empty.push_back({97001,std::string(127,'a')});
    empty.push_back({97001,std::string(127,'b')});
    store.replace({{97002,"a","z",0},{97002,"b","z",0},{97002,"b","y",1}},empty);
    empty={};
    require(store.usage().nameBytes==Limits::fileBytes,"Expected an exact BNAM fit");
    const auto original=store.snapshot(97002).revision;
    rejects([&]{store.clearName(97002,"a");});
    rejects([&]{store.clearKey(97002,"z");});
    rejects([&]{store.clearMorph(97002,"a","z");});
    require(store.has(97002,"a","z") && store.has(97002,"b","z") &&
        store.snapshot(97002).revision==original,"Rolled back only some clear operations");
    checkUsage(store);
    store.erase(97001);
    store.clearKey(97002,"z");
    require(!store.hasKey(97002,"z") && store.hasName(97002,"a",true) &&
        store.usage().nameBytes==Limits::fileBytes-264+6,"Freed BNAM space was not reusable");
    std::cout<<"128 MiB BODY and BNAM boundaries passed with "<<entries+1<<" keys and "
        <<registrations+2<<" names\n";
}
}
int main(int argc,char** argv){
 if (argc==2 && std::string_view(argv[1])=="--limits") {bodyLimits();return 0;}
 if (argc!=1) return 2;
 unsigned passed=0,failed=0;
 auto test=[&](const char* n,const std::function<void()>& fn){try{fn();std::cout<<"PASS "<<n<<'\n';++passed;}catch(const std::exception& e){std::cerr<<"FAIL "<<n<<": "<<e.what()<<'\n';++failed;}};
 test("live BODY and BNAM counts equal encoded bytes after mixed writes",[]{
    Store state;
    state.replace({{1,"Hips","OBody",0},{1,"hips","CBBE",1}},std::vector<EmptyName>{{2,"Keep"}});
    checkUsage(state);
    std::mt19937 rng(0x80931);
    for (unsigned step=0;step<2400;++step) {
        const auto actor=static_cast<FormID>(1+rng()%7);
        const std::string morph=(rng()%2 ? "Name" : "NAME")+std::to_string(rng()%8);
        const std::string key=(rng()%2 ? "Key" : "key")+std::to_string(rng()%4);
        const float value=static_cast<float>(int(rng()%7)-3);
        switch (rng()%13) {
        case 0: state.clearKey(actor,key); break;
        case 1: state.clearName(actor,morph); break;
        case 2: state.clearMorph(actor,morph,key); break;
        case 3: state.erase(actor); break;
        case 4: state.applyKey(actor,key,{{morph,value},{"OBody",0.F}},false); break;
        case 5: case 6: {
            const bool merge=(rng()%2)!=0;
            const Morphs body{{morph,{{key,value}}}};
            const auto before=state.usage();
            const auto revision=state.snapshot(actor).revision;
            state.checkActor(actor,body,merge);
            require(state.usage()==before && state.snapshot(actor).revision==revision,"Preflight wrote data");
            state.replaceActor(actor,body,merge);
            break;
        }
        case 7: {
            std::vector<EmptyName> names;
            auto rows=state.entries(&names);
            state.replace(rows,names);
            break;
        }
        default: state.set(actor,morph,key,value);
        }
        checkUsage(state);
    }
    Morphs broken;
    broken["Alias"].emplace("Key",1,"Unrelated");
    rejects([&]{state.checkActor(1,broken,true);});
    rejects([&]{state.replaceActor(1,broken,true);});
    checkUsage(state);
    state.clear();
    checkUsage(state);
 });
 test("serial and parallel morphs write identical private vertex ranges",[]{
    const Layout layout{16385,16,0,true,true,12};
    const Bytes source(std::size_t(layout.vertices)*layout.stride,0);
    Shape mesh;
    for (std::uint16_t i=0;i<layout.vertices;++i) {
        mesh.position["a"].push_back({i,{float(i)/10000,1,0}});
        mesh.position["b"].push_back({i,{-0.5F,0,1}});
        mesh.uv["b"].push_back({i,{0.07F,-0.3F}});
    }
    mesh.position["a"].push_back({8192,{-1,-2,-3}});
    const Values weights{{"a",-1.3F},{"b",0.25F}};
    auto a=deform(source,layout,mesh,weights);
    auto b=deform(source,layout,mesh,weights,true);
    require(a.bytes==b.bytes && a.changedVertices==b.changedVertices && a.matchedMorphs==b.matchedMorphs);
    require(a.changedVertices==3*layout.vertices+1);
    auto bad=source;
    set32(bad,layout.stride*16384,0x7fc00000);
    rejects([&]{deform(bad,layout,mesh,weights,true);});
    set32(bad,0,0x7fc00000);
    rejects([&]{deform(bad,layout,mesh,weights,true);});
    mesh.uv["b"].push_back({16385,{1,1}});
    rejects([&]{deform(source,layout,mesh,weights,true);});
    require(source==Bytes(source.size(),0));
 });
 test("INI merge policy invalidates the geometry cache without rewriting keys",[]{
    orm::BodySettings settings;
    require(settings.rebind && settings.gpuCopy && settings.tangentCorrection && settings.faceNormals);
    settings.parse("[General]\nbBodyMorphRebind=0\nbBodyMorphGPUCopy=0\n"
        "[Features]\nbEnableTangentSpaceCorrection=0\nbEnableFaceNormalRecalculate=0\n");
    require(!settings.rebind && !settings.gpuCopy && !settings.tangentCorrection && !settings.faceNormals);
    settings.parse("[General]\niBodyMorphMode = 1 ; average\niScaleMode=2\nuBodyMorphMemoryLimit=65000000\n"
        "[Features]\nbEnableBodyGen = 0\nbEnableBodyMorph=1\nbEnableBodyNormalRecalculate=0\n");
    require(settings.merge==Merge::average && settings.scaleMode==2 && settings.cacheBytes==65000000 &&
        !settings.bodyGen && settings.bodyMorph && !settings.recalculateNormals);
    settings.parse("[general]\nIBodyMorphMode=99\niScaleMode=3 # maximum\n");
    require(settings.merge==Merge::average && settings.scaleMode==3);
    orm::Scale scale;scale.add(0.5f);scale.add(1.5f);
    near(scale.result(0,0.75f),0.75f);near(scale.result(1,0.75f),1);
    near(scale.result(2,0.75f),3);near(scale.result(3,0.75f),1.5f);
    Store s;Combined c;
    s.set(3,"A","OBody",-0.25f);s.set(3,"A","other",-0.75f);
    s.set(3,"B","marker",0);s.set(3,"B","other",0.6f);
    auto original=encodeState(s.entries());
    require(s.combine(3,c));near(c.weights.at("A"),-1);
    s.setMerge(Merge::average);require(s.combine(3,c));near(c.weights.at("A"),-0.5f);
    near(s.total(3,"B"),0.3f);
    s.setMerge(Merge::legacy);require(s.combine(3,c));near(c.weights.at("A"),s.total(3,"A"));
    near(s.total(3,"B"),0.6f);
    s.setMerge(Merge::legacy);require(!s.combine(3,c));
    require(encodeState(s.entries())==original);
    rejects([&]{s.setMerge(static_cast<Merge>(99));});
 });
 test("legacy mode 2 uses comparison and addition in reference hash order",[]{
    Store s;
    s.setMerge(Merge::legacy);
    require(!s.total(3,"Waist"));
    s.set(3,"Waist","X",-0.5f);
    near(s.total(3,"waist"),-0.5f);
    s.set(3,"WAIST","Y",0.5f);
    s.set(3,"waist","x",0.5f);
    near(s.total(3,"Waist"),1.0f);
    require(s.hasKey(3,"y") && s.has(3,"WAIST","x") && s.entries().size()==2);
    std::unordered_map<std::string,float,NameHash,NameEqual> reference;
    for(unsigned i=0;i<30;++i) {
        const auto name="key"+std::to_string(i);
        const float x=static_cast<float>(static_cast<int>(i%5)-2)*0.25f;
        s.set(3,"Width",name,x);reference[name]=x;
        float expected{};
        for(const auto& [key,v]:reference) {
            if(v>expected) expected=v;
            else expected+=v;
        }
        Combined c;require(s.combine(3,c));
        near(c.weights.at("WIDTH"),expected);near(s.total(3,"Width"),expected);
        auto applied=deform(vertices(),{2,16,0,true,false,0},readTri(fixture(false)).shapes.at("Body"),c.weights);
        near(at(applied.bytes,0),10.f+expected);
        Store other;other.setMerge(Merge::legacy);other.replace(decodeState(encodeState(s.entries())));
        near(other.total(3,"Width"),expected);
        const auto snapshot=s.snapshot(3);
        Snapshot assigned;
        assigned=snapshot;
        near(Store::sum(snapshot,Merge::legacy).at("Width"),expected);
        near(Store::sum(assigned,Merge::legacy).at("Width"),expected);
        require(std::ranges::equal(snapshot.morphs.at("Width"),reference));
        require(std::ranges::equal(assigned.morphs.at("Width"),reference));
    }
    for (unsigned i=0;i<30;++i) {
        s.clearKey(3,"key"+std::to_string(i));
        if (i==29) break;
        Store reloaded;reloaded.setMerge(Merge::legacy);reloaded.replace(s.entries());
        const auto live=s.total(3,"Width");
        near(reloaded.total(3,"Width"),live);
        near(Store::sum(s.snapshot(3),Merge::legacy).at("Width"),live);
    }
    s.clearKey(3,"Y");s.clearMorph(3,"waist","X");
    require(!s.hasName(3,"Waist"));
 });
 test("Build 8 preserves spellings supplied by different owners",[]{
    std::vector<Entry> old{{20,"Hips","OBody",1},{20,"Width","Other",0},{20,"hips","CBBE",-0.125F}};
    Store s;s.replace(old);
    near(s.total(20,"HIPS"),0.875f);near(s.get(20,"hips","obody"),1.f);
    require(encodeState(s.entries())==encodeState(old));
    s.set(20,"HiPS","cbbe",-0.25f);
    old.back().value=-0.25f;
    require(encodeState(s.entries())==encodeState(old));
    s.replaceActor(20,{{"New",{{"Outfit",0.25f}}}},true);
    s.clearKey(20,"Outfit");
    require(encodeState(s.entries())==encodeState(old),"An unrelated preset changed a retained owner spelling");
    s.replaceActor(20,{{"HIPS",{{"Outfit",0.25f}}}},true);
    bool lower{},upper{};
    for (const auto& entry:s.entries()) {
        if (entry.key=="OBody") upper=entry.morph=="Hips";
        if (entry.key=="CBBE") lower=entry.morph=="hips";
    }
    require(lower && upper,"Merging a third owner discarded the original spellings");
 });
 test("editing mixed-case legacy morphs preserves owner order across saves",[]{
    const std::vector<Entry> old{{20,"Hips","OBody",0.75f},{20,"Waist","Third",0.5f},
        {20,"hips","CBBE",-0.25f},{27,"Hips","OBody",0.125f},{27,"legs","Zero",0}};
    const auto original=encodeState(old);
    for (const auto* owner:{"XPMSSE","OClothe","3BA","HIMBO","Mod.esp","Independent","Test","Mod0","AnotherMod"}) {
        for (const auto part:{-1.25f,-0.25f,0.0f,0.25f,0.5f,1.25f}) {
            Store s;
            s.setMerge(Merge::legacy);
            s.replace(decodeState(original));
            require(encodeState(s.entries())==original);
            s.set(20,"HIPS",owner,part);
            const auto live=s.total(20,"Hips");
            const auto edited=encodeState(s.entries());
            s.replace(decodeState(edited));
            require(s.total(20,"hips")==live,"Owner order changed across a mixed-case save");
            require(encodeState(s.entries())==edited);
            std::vector<std::string> sequence;
            for (const auto& row:s.entries())
                if (row.actor==20 && NameEqual{}(row.morph,"hips")) sequence.push_back(row.key);
            require(sequence==std::vector<std::string>{"OBody","CBBE",owner},"Lost registration order");
            s.clearMorph(20,"hips",owner);
            require(encodeState(s.entries())==original,"Removing the new key changed original spellings");
        }
    }
 });
 test("bounded iteration resumes after deletion, wraps once and skips no actors",[] {
    Store store;
    std::array<FormID,8> ids{};
    require(!store.window(0,ids));
    for(FormID i=1;i<=989;++i)store.set(i*3,"Width","OBody",0.F);
    FormID previous{};
    for(unsigned batch=0;batch<250;++batch){
        require(store.window(previous,ids)==8);
        for (auto id:ids) {require(id==(previous%(989*3))+3);previous=id;}
    }
    store.erase(previous);
    require(store.window(previous,ids)==8 && ids[0]==previous+3);
    store.replace({{3,"Size","OBody",1},{91,"Size","OBody",0}});
    require(store.window(3,ids)==2 && ids[0]==91 && ids[1]==3 && !store.window(0,{}));
 });
 test("cached body sums and zero markers survive edits, clears and replacement",[] {
    Store store;
    Combined combined;
    store.set(8,"Width","OBody",2);
    store.set(8,"Width","Refit",-1);
    store.set(8,"Marker","OBody",0);
    require(store.hasName(8,"Marker")&&store.contains(8)&&store.total(8,"Width")==1);
    require(store.combine(8,combined)&&combined.weights==Store::sum(store.snapshot(8)));
    store.set(9,"Width","OBody",3);
    require(!store.combine(8,combined));
    const auto shape=readTri(fixture()).shapes.at("Body");
    require(affects(shape,combined.weights));
    store.clearName(8,"Width");
    require(store.combine(8,combined)&&!affects(shape,combined.weights)&&store.contains(8));
    store.erase(8);
    require(store.combine(8,combined)&&combined.weights.empty()&&!store.contains(8));
    store.replace({{8,"Width","Saved",2},{9,"Width","Saved",1}});
    require(store.combine(8,combined)&&combined.weights.at("Width")==2);
    require(store.combine(9,combined)&&combined.weights.at("Width")==1);
    store.clear();
    require(store.combine(9,combined)&&combined.weights.empty());
 });
 test("packed TRI: signed position and UV deltas",[]{auto t=readTri(fixture());near(t.shapes.at("Body").position.at("Width")[1].value.x,-1);near(t.shapes.at("Body").uv.at("Width")[0].value.u,0.1f);});
 test("packed legacy writer: omitted UV section",[]{require(readTri(fixture(false)).shapes.at("Body").uv.empty());});
 test("UV count independent of position shape count",[]{auto b=fixture(false);u16(b,0);require(readTri(b).shapes.size()==1);});
 test("reject all incomplete prefixes except valid no-UV boundary",[]{auto b=fixture();auto boundary=fixture(false).size();for(std::size_t i=0;i<b.size();++i){if(i==boundary)continue;rejects([&]{readTri(std::span(b).first(i));});}});
 test("reject face TRI and reversed magic",[]{for(auto magic:{"FRTR","TRIP","xxxx"}){auto b=fixture();std::memcpy(b.data(),magic,4);rejects([&]{readTri(b);});}});
 test("reject excess trailing bytes",[]{auto b=fixture();b.push_back(1);rejects([&]{readTri(b);});});
 test("reject nonfinite TRI scale",[]{auto b=fixture(false);auto i=std::size_t(4+2+1+4+2+1+5);const auto n=std::bit_cast<std::uint32_t>(std::numeric_limits<float>::quiet_NaN());for(unsigned k=0;k<4;++k)b[i+k]=std::uint8_t(n>>(8*k));rejects([&]{readTri(b);});});
 test("reject duplicate sparse indices",[]{auto b=fixture(false);auto start=std::size_t(4+2+1+4+2+1+5+4+2);b[start+8]=0;b[start+9]=0;rejects([&]{readTri(b);});});
 test("legacy uncompressed TRI: signed float deltas",[]{auto b=legacyFixture();set32(b,legacyDeltas+8,std::bit_cast<std::uint32_t>(-.125f));set32(b,legacyDeltas+12,std::bit_cast<std::uint32_t>(2.5f));auto t=readTri(b);const auto& d=t.shapes.at("Body").position.at("Width");near(d[0].value.x,1);near(d[0].value.y,-.125f);near(d[0].value.z,2.5f);near(d[1].value.x,-1);require(t.shapes.at("Body").uv.empty());require(t.sourceBytes==b.size());});
 test("legacy and packed position morphs deform identically",[]{auto b=vertices();for(float weight:{-1.5f,0.0f,.5f,1.0f}){auto packed=deform(b,{2,16,0,true,false,0},readTri(fixture(false)).shapes.at("Body"),{{"Width",weight}});auto legacy=deform(b,{2,16,0,true,false,0},readTri(legacyFixture()).shapes.at("Body"),{{"Width",weight}});require(packed.bytes==legacy.bytes);require(packed.matchedMorphs==legacy.matchedMorphs);}});
 test("legacy rejects every incomplete prefix including size metadata",[]{auto b=legacyFixture();for(std::size_t i=0;i<b.size();++i)rejects([&]{readTri(std::span(b).first(i));});});
 test("legacy size metadata cannot control reads or allocation",[]{auto b=legacyFixture();set32(b,legacyShapeSize,0xffffffffu);set32(b,legacyMorphSize,0xffffffffu);near(readTri(b).shapes.at("Body").position.at("Width")[1].value.x,-1);set32(b,legacyDeltaCount,3);rejects([&]{readTri(b);});});
 test("legacy accepts zero shapes and empty shape or morph",[]{Bytes empty{0,'I','R','T'};u32(empty,0);require(readTri(empty).shapes.empty());auto b=legacyFixture();set32(b,legacyMorphCount,0);b.resize(legacyMorphCount+4);require(readTri(b).shapes.at("Body").position.empty());b=legacyFixture();set32(b,legacyDeltaCount,0);b.resize(legacyDeltas);require(readTri(b).shapes.at("Body").position.at("Width").empty());});
 test("legacy rejects excessive counts before allocation",[]{for(auto [offset,count]:{std::pair<std::size_t,std::uint32_t>{4,4097},{legacyMorphCount,8193},{legacyDeltaCount,65536},{legacyDeltaCount,0xffffffffu}}){auto b=legacyFixture();set32(b,offset,count);rejects([&]{readTri(b);});}});
 test("legacy rejects index narrowing and duplicate indices",[]{for(auto index:{65536u,0xffffffffu}){auto b=legacyFixture();set32(b,legacyDeltas,index);rejects([&]{readTri(b);});}auto b=legacyFixture();set32(b,legacyDeltas+16,0);rejects([&]{readTri(b);});set32(b,legacyDeltas+16,65535);require(readTri(b).shapes.at("Body").position.at("Width")[1].index==65535);});
 test("legacy rejects duplicate shapes and morphs",[]{auto b=legacyFixture();auto shape=Bytes(b.begin()+8,b.end());set32(b,4,2);b.insert(b.end(),shape.begin(),shape.end());rejects([&]{readTri(b);});b=legacyFixture();auto morph=Bytes(b.begin()+legacyMorphCount+4,b.end());set32(b,legacyMorphCount,2);b.insert(b.end(),morph.begin(),morph.end());rejects([&]{readTri(b);});});
 test("legacy rejects nonfinite float coordinates",[]{for(auto offset:{legacyDeltas+4,legacyDeltas+8,legacyDeltas+12})for(float value:{std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity(),-std::numeric_limits<float>::infinity()}){auto b=legacyFixture();set32(b,offset,std::bit_cast<std::uint32_t>(value));rejects([&]{readTri(b);});}});
 test("legacy rejects trailing sections and opposite-endian magic",[]{auto b=legacyFixture();u16(b,0);rejects([&]{readTri(b);});b=legacyFixture();std::memcpy(b.data(),"TRI\0",4);rejects([&]{readTri(b);});});
 test("legacy malformed-input smoke fuzz: 2500 mutations",[]{std::mt19937 g(0x4c545249);const auto valid=legacyFixture();for(int n=0;n<2500;++n){auto b=valid;const auto changes=1+g()%4;for(unsigned j=0;j<changes;++j)b[g()%b.size()]=std::uint8_t(g());try{(void)readTri(b);}catch(const Error&) {}}});
 test("path normalization",[]{require(normalizeTriPath("Data/Meshes/Actors/Test.TRI")=="meshes\\actors\\test.tri");require(normalizeTriPath("Actors\\test.tri")=="meshes\\actors\\test.tri");});
 test("reject path traversal and absolute paths",[]{for(auto s:{"../evil.tri","actors/../bad.tri","C:\\bad.tri","\\\\server\\bad.tri","/bad.tri","x.nif",""})rejects([&]{normalizeTriPath(s);});});
 test("zero-valued morph remains present",[]{Store s;s.set(0x14,"processed","OBody",0);require(s.has(0x14,"processed","OBody"));require(s.hasKey(0x14,"OBody"));near(s.get(0x14,"processed","OBody"),0);});
 test("actor isolation",[]{Store s;s.set(1,"Width","OBody",1);s.set(2,"Width","OBody",2);near(s.get(1,"Width","OBody"),1);near(s.get(2,"Width","OBody"),2);});
 test("sum and negative OClothe refit",[]{Store s;s.set(1,"Width","OBody",1);s.set(1,"Width","OClothe",-.25f);near(Store::sum(s.snapshot(1)).at("Width"),.75f);});
 test("selective clear preserves unrelated keys",[]{Store s;s.set(1,"Width","OBody",1);s.set(1,"Width","OClothe",-.25f);s.set(1,"Width","Other",.5f);s.clearKey(1,"OClothe");require(!s.hasKey(1,"OClothe"));near(Store::sum(s.snapshot(1)).at("Width"),1.5f);});
 test("identical set does not change revision",[]{Store s;s.set(1,"Width","OBody",1);auto r=s.snapshot(1).revision;require(!s.set(1,"Width","OBody",1));require(s.snapshot(1).revision==r);});
 test("registered names survive key clear and round trip independently of zero markers",[]{
    Store before;
    before.set(1,"Width","A",0.5f);
    before.set(1,"Width","B",0.25f);
    before.set(1,"Marked","OBody",0);
    before.clearName(1,"WIDTH");
    before.set(2,"Arms","Only",0);
    before.clearMorph(2,"arms","only");
    before.set(3,"Legs","Only",1);
    before.clearKey(3,"only");
    std::vector<EmptyName> names;
    auto rows=before.entries(&names);
    require(rows.size()==1 && rows[0].key=="OBody" && rows[0].value==0);
    require(names==std::vector<EmptyName>{{1,"Width"},{2,"Arms"},{3,"Legs"}});
    const auto saved=encodeEmptyNames(names);
    require(decodeEmptyNames(saved)==names);
    for (std::size_t n=0;n<saved.size();++n) rejects([&]{decodeEmptyNames(std::span(saved).first(n));});
    Store after;
    after.replace(decodeState(encodeState(rows)),decodeEmptyNames(saved));
    require(after.contains(3) && after.hasName(3,"LEGS",true) && !after.hasName(3,"LEGS"));
    require(after.snapshot(3).morphs.empty() && after.snapshot(3,true).morphs.size()==1);
    require(!after.applyKey(3,"BodyGen",{{"Width",1.0f}},true));
    for (auto method:{Merge::add,Merge::average,Merge::legacy}) {
        after.setMerge(method);
        require(after.total(3,"Legs")==0 && Store::sum(after.snapshot(3,true),method).empty());
    }
    names.push_back({1,"MARKED"});
    rejects([&]{after.replace(rows,names);});
    require(after.has(1,"Marked","OBody"));
    names.back()={1,"width"};
    rejects([&]{after.replace(rows,names);});
    after.set(2,"Arms","Other",1);
    require(after.hasName(2,"arms") && after.hasKey(2,"Other"));
    after.erase(3);
    require(!after.contains(3));
 });
 test("clear has a revision for restoring baseline",[]{Store s;s.set(1,"Width","OBody",1);auto r=s.snapshot(1).revision;s.clearKey(1,"OBody");require(s.snapshot(1).morphs.empty());require(s.snapshot(1).revision>r);});
 test("reject invalid state inputs",[]{Store s;rejects([&]{s.set(0,"Width","OBody",1);});rejects([&]{s.set(1,"","OBody",1);});rejects([&]{s.set(1,"Width","OBody",std::numeric_limits<float>::infinity());});});
 test("serialization roundtrip preserves zero and negative",[]{Store s;s.set(1,"Width","OBody",0);s.set(2,"Width","OClothe",-.2f);Store t;t.replace(decodeState(encodeState(s.entries())));require(t.has(1,"Width","OBody"));near(t.get(2,"Width","OClothe"),-.2f);});
 test("serialization truncation rejected",[]{auto b=encodeState({{1,"Width","OBody",1}});for(std::size_t i=0;i<b.size();++i)rejects([&]{decodeState(std::span(b).first(i));});});
 test("transactional replace retains state on invalid input",[]{Store s;s.set(1,"Width","OBody",1);rejects([&]{s.replace({{1,"Width","OBody",2},{1,"Width","OBody",3}});});near(s.get(1,"Width","OBody"),1);});
 test("serialization rejects duplicate keys",[]{rejects([]{encodeState({{1,"W","K",1},{1,"W","K",2}});});});
 test("position and UV application",[]{auto t=readTri(fixture());auto r=deform(vertices(),{2,16,0,true,true,12},t.shapes.at("Body"),{{"Width",.5f}});near(at(r.bytes,0),10.5f);near(at(r.bytes,16),19.5f);near(halfToFloat(std::uint16_t(r.bytes[12]|(r.bytes[13]<<8))),.55f,.001f);require(r.matchedMorphs==1);});
 test("repeated application does not accumulate",[]{auto s=readTri(fixture(false)).shapes.at("Body");auto b=vertices();auto a=deform(b,{2,16,0,true,false,0},s,{{"Width",1.0F}});auto c=deform(b,{2,16,0,true,false,0},s,{{"Width",1.0F}});require(a.bytes==c.bytes);near(at(c.bytes,0),11);});
 test("clearing morph restores exact baseline",[]{auto s=readTri(fixture()).shapes.at("Body");auto b=vertices();auto a=deform(b,{2,16,0,true,true,12},s,{});require(a.bytes==b);});
 test("unknown marker names do not alter mesh",[]{auto s=readTri(fixture()).shapes.at("Body");auto b=vertices();auto a=deform(b,{2,16,0,true,true,12},s,{{"processed",1.0F}});require(a.bytes==b);require(!a.matchedMorphs);});
 test("reject out-of-range vertex index transactionally",[]{auto s=readTri(fixture(false)).shapes.at("Body");s.position["Width"][0].index=2;auto b=vertices(),copy=b;rejects([&]{deform(b,{2,16,0,true,false,0},s,{{"Width",1.0F}});});require(b==copy);});
 test("reject unsupported layout and missing active UV",[]{auto s=readTri(fixture()).shapes.at("Body");auto b=vertices();rejects([&]{deform(b,{2,16,0,true,false,0},s,{{"Width",1.0F}});});rejects([&]{deform(b,{2,16,12,true,false,0},s,{});});rejects([&]{deform(b,{2,16,0,true,true,4},s,{});});});
 test("all finite binary16 encodings roundtrip",[]{for(std::uint32_t h=0;h<65536;++h){if((h&0x7c00)==0x7c00)continue;require(floatToHalf(halfToFloat(std::uint16_t(h)))==h,"binary16 roundtrip");}});
 test("half rounding ties to even",[]{require(floatToHalf(1.00048828125f)==0x3c00);require(floatToHalf(1.00146484375f)==0x3c02);});
 test("half overflow and NaN rejected",[]{rejects([]{floatToHalf(70000);});rejects([]{floatToHalf(std::numeric_limits<float>::quiet_NaN());});});
 test("half-precision vertex morph",[]{Bytes b;u16(b,floatToHalf(1));u16(b,0);u16(b,0);u16(b,0x1234);Shape s;s.position["Width"]={{0,{.5f,0,0}}};auto a=deform(b,{1,8,0,false,false,0},s,{{"Width",1.0F}});near(halfToFloat(std::uint16_t(a.bytes[0]|(a.bytes[1]<<8))),1.5f);require(a.bytes[6]==0x34&&a.bytes[7]==0x12);});
 test("combined position and UV names count once",[]{
  Shape s;s.position["Both"]={{0,{1,0,0}}};s.uv["Both"]={{0,{.25f,0}}};
  s.position["Position"]={{1,{2,0,0}}};s.uv["UV"]={{1,{0,.25f}}};
  auto a=deform(vertices(),{2,16,0,true,true,12},s,{{"Both",1.0F},{"Position",1.0F},{"UV",1.0F}});
  require(a.matchedMorphs==3);require(a.changedVertices==4);near(at(a.bytes,0),11);near(at(a.bytes,16),22);
 });
 test("UV-only morph preserves position bytes and padding",[]{
  Bytes b{0xa1,0xb2,0xc3,0xd4};f32(b,-0.0f);f32(b,2);f32(b,3);
  u16(b,floatToHalf(.5f));u16(b,floatToHalf(.25f));u32(b,0x12345678);
  Shape s;s.uv["UV"]={{0,{.25f,-.125f}}};auto expected=b;
  const auto u=floatToHalf(.75f),v=floatToHalf(.125f);
  expected[16]=std::uint8_t(u);expected[17]=std::uint8_t(u>>8);expected[18]=std::uint8_t(v);expected[19]=std::uint8_t(v>>8);
  auto a=deform(b,{1,24,4,true,true,16},s,{{"UV",1.0F}});
  require(a.bytes==expected);require(a.matchedMorphs==1&&a.changedVertices==1);
 });
 test("position-only morph preserves half UV bits including negative zero",[]{
  auto b=vertices();b[12]=0;b[13]=0x80;b[14]=1;b[15]=0;
  b[28]=0xff;b[29]=0x7b;b[30]=0;b[31]=0x80;
  Shape s;s.position["Width"]={{0,{.5f,0,0}}};auto a=deform(b,{2,16,0,true,true,12},s,{{"Width",1.0F}});
  near(at(a.bytes,0),10.5f);require(std::memcmp(a.bytes.data()+12,b.data()+12,4)==0);
  require(std::memcmp(a.bytes.data()+28,b.data()+28,4)==0);
 });
 test("zero unknown and empty morphs preserve exact baseline",[]{
  const auto nan=std::numeric_limits<float>::quiet_NaN();Shape s;
  s.position["Zero"]={{65535,{nan,0,0}}};s.uv["Zero"]={{65535,{nan,0}}};
  s.position["Empty"]={};s.uv["Empty"]={};auto b=vertices();
  auto inactive=deform(b,{2,16,0,true,true,12},s,{{"Zero",0.0F},{"unknown",1.0F}});
  require(inactive.bytes==b&&inactive.matchedMorphs==0&&inactive.changedVertices==0);
  auto empty=deform(b,{2,16,0,true,true,12},s,{{"Zero",-0.0f},{"unknown",1.0F},{"Empty",2.0F}});
  require(empty.bytes==b&&empty.matchedMorphs==1&&empty.changedVertices==0);
 });
 test("inactive baseline attributes are still validated",[]{
  const auto nan=std::numeric_limits<float>::quiet_NaN();Shape s;s.position["Width"]={{0,{1,0,0}}};
  auto badPosition=vertices();std::memcpy(badPosition.data(),&nan,4);auto positionCopy=badPosition;
  rejects([&]{deform(badPosition,{2,16,0,true,true,12},s,{{"Width",0.0F},{"unknown",1.0F}});});require(badPosition==positionCopy);
  auto badUV=vertices();badUV[12]=0;badUV[13]=0x7c;auto uvCopy=badUV;
  rejects([&]{deform(badUV,{2,16,0,true,true,12},s,{{"Width",1.0F}});});require(badUV==uvCopy);
  Bytes badHalf;u16(badHalf,0x7c00);u16(badHalf,0);u16(badHalf,0);u16(badHalf,0);auto halfCopy=badHalf;
  rejects([&]{deform(badHalf,{1,8,0,false,false,0},{},{});});require(badHalf==halfCopy);
 });
 test("matching nonfinite weights reject transactionally",[]{
  Shape s;s.position["Position"]={{0,{1,0,0}}};s.uv["UV"]={{1,{0,.25f}}};auto b=vertices(),copy=b;
  for(auto invalid:{std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity(),-std::numeric_limits<float>::infinity()}) {
   rejects([&]{deform(b,{2,16,0,true,true,12},s,{{"Position",invalid}});});require(b==copy);
   rejects([&]{deform(b,{2,16,0,true,true,12},s,{{"Position",1.0F},{"UV",invalid}});});require(b==copy);
  }
 });
 test("matching nonfinite deltas reject transactionally",[]{
  auto b=vertices(),copy=b;
  for(auto invalid:{std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity(),-std::numeric_limits<float>::infinity()}) {
   Shape s;s.position["A"]={{0,{1,0,0}}};s.position["Z"]={{1,{invalid,0,0}}};
   rejects([&]{deform(b,{2,16,0,true,true,12},s,{{"A",1.0F},{"Z",1.0F}});});require(b==copy);
   s.position.erase("Z");s.uv["Z"]={{1,{invalid,0}}};
   rejects([&]{deform(b,{2,16,0,true,true,12},s,{{"A",1.0F},{"Z",1.0F}});});require(b==copy);
  }
 });
 test("empty active UV morph still requires a UV attribute",[]{
  Shape s;s.uv["Empty"]={};auto b=vertices();
  rejects([&]{deform(b,{2,16,0,true,false,0},s,{{"Empty",1.0F}});});
  auto inactive=deform(b,{2,16,0,true,false,0},s,{{"Empty",0.0F}});require(inactive.bytes==b&&!inactive.matchedMorphs);
 });
 test("real SSE descriptor decodes float32 positions with either precision flag",[]{
  // Installed femalebody_0.nif, vertex 14: finite float32 X contains a NaN binary16 low word.
  constexpr std::uint64_t descriptor=0x4300050000408ull;
  Bytes b;u32(b,0x3fdaff78u);u32(b,0x3fb1e798u);u32(b,0x42dbc70du);u32(b,0x12345678u);
  u16(b,floatToHalf(.5f));u16(b,floatToHalf(.25f));b.resize(32,0xa5);
  require(std::isfinite(at(b,0)));require(!std::isfinite(halfToFloat(0xff78u)));
  Shape s;s.position["Morph"]={{0,{.5f,-.25f,1}}};s.uv["Morph"]={{0,{.125f,-.125f}}};
  for(auto precisionFlag:{std::uint64_t{0},std::uint64_t{0x400}<<44}) {
   const auto desc=descriptor|precisionFlag;
   const auto layout=skyrimSELayout(desc,1);
   require(layout.vertices==1&&layout.stride==32&&layout.positionOffset==0&&layout.fullPrecision);
   require(layout.hasUV&&layout.uvOffset==16);
   auto a=deform(b,layout,s,{{"Morph",2.0F}});
   near(at(a.bytes,0),at(b,0)+1);near(at(a.bytes,4),at(b,4)-.5f);near(at(a.bytes,8),at(b,8)+2);
   near(halfToFloat(std::uint16_t(a.bytes[16]|(a.bytes[17]<<8))),.75f);
   near(halfToFloat(std::uint16_t(a.bytes[18]|(a.bytes[19]<<8))),0);
   require(a.matchedMorphs==1&&a.changedVertices==2);
   require(std::memcmp(a.bytes.data()+12,b.data()+12,4)==0);
   require(std::memcmp(a.bytes.data()+20,b.data()+20,12)==0);
   auto wrongLayout=layout;wrongLayout.fullPrecision=false;
   rejects([&]{deform(b,wrongLayout,s,{{"Morph",2.0F}});});
  }
 });
 test("SSE descriptor without UV still uses float32 positions",[]{
  const auto layout=skyrimSELayout(0x4100040000007ull,1);
  require(layout.stride==28&&layout.fullPrecision&&!layout.hasUV&&layout.uvOffset==0);
  Bytes b;f32(b,2);f32(b,3);f32(b,4);b.resize(28,0xa5);
  Shape s;s.position["Width"]={{0,{1,2,3}}};auto a=deform(b,layout,s,{{"Width",.5f}});
  near(at(a.bytes,0),2.5f);near(at(a.bytes,4),4);near(at(a.bytes,8),5.5f);
  require(std::memcmp(a.bytes.data()+12,b.data()+12,16)==0);
 });
 test("SSE descriptor rejects absent attributes and unsupported vertex counts",[]{
  constexpr std::uint64_t descriptor=0x4300050000408ull;
  for(auto missing:{1ull<<44,64ull<<44}) rejects([&]{skyrimSELayout(descriptor&~missing,1);});
  rejects([&]{skyrimSELayout(descriptor,0);});rejects([&]{skyrimSELayout(descriptor,65536);});
  require(skyrimSELayout(descriptor,65535).vertices==65535);
 });
 test("SSE descriptor rejects short streams and overlapping or out-of-bounds UV",[]{
  constexpr std::uint64_t descriptor=0x4300050000408ull;
  for(auto strideWords:{0ull,1ull,2ull,3ull}) rejects([&]{skyrimSELayout((descriptor&~0xfull)|strideWords,1);});
  for(auto uvWords:{0ull,1ull,2ull,3ull,8ull,15ull})
   rejects([&]{skyrimSELayout((descriptor&~0xf00ull)|(uvWords<<8),1);});
  rejects([&]{skyrimSELayout(descriptor|0x10ull,1);});
 });
 test("baseline rejection identifies attribute and vertex",[]{
  auto rejectWith=[](const Bytes& b,const Layout& layout,const char* expected) {
   bool threw=false;try{deform(b,layout,{},{});}catch(const Error& e){threw=true;require(std::string(e.what())==expected);}
   require(threw,"expected baseline diagnostic");
  };
  auto b=vertices();set32(b,16,0x7fc00000u);
  rejectWith(b,{2,16,0,true,true,12},"Non-finite baseline position at vertex 1");
  b=vertices();b[30]=0;b[31]=0x7c;
  rejectWith(b,{2,16,0,true,true,12},"Non-finite baseline UV at vertex 1");
  Bytes half;u16(half,floatToHalf(1));u16(half,0x7e00);u16(half,0);u16(half,0);
  rejectWith(half,{1,8,0,false,false,0},"Non-finite baseline position at vertex 0");
 });
 test("renamed CBBE geometry root selects sole TRI shape and deforms",[]{
  // CBBE is the installed body's TRI shape name; use synthetic, known deltas.
  TriFile file;file.shapes.emplace("CBBE",readTri(fixture(false)).shapes.at("Body"));
  const auto* selected=selectShape(file,"Runtime attachment name",true);
  require(selected==&file.shapes.at("CBBE"));
  require(selectShape(file,"CBBE",true)==selected);
  require(selectShape(file,"",true)==selected);
  const auto applied=deform(vertices(),{2,16,0,true,false,0},*selected,{{"Width",.5f}});
  near(at(applied.bytes,0),10.5f);near(at(applied.bytes,16),19.5f);
  require(applied.matchedMorphs==1);
 });
 test("sole TRI fallback never selects unnamed or renamed node children",[]{
  const auto file=readTri(fixture(false));
  require(selectShape(file,"Runtime child name",false)==nullptr);
  require(selectShape(file,"",false)==nullptr);
  require(selectShape(file,"Body",false)==&file.shapes.at("Body"));
  const TriFile empty;
  require(selectShape(empty,"Body",true)==nullptr);
  require(selectShape(empty,"",true)==nullptr);
 });
 test("multi-shape TRI resolves unique case differences for roots and children",[]{
  auto file=readTri(fixture(false));file.shapes.emplace("Hands",Shape{});
  for(bool root:{false,true}) {
   require(selectShape(file,"Body",root)==&file.shapes.at("Body"));
   require(selectShape(file,"Hands",root)==&file.shapes.at("Hands"));
   require(selectShape(file,"Runtime attachment name",root)==nullptr);
   require(selectShape(file,"",root)==nullptr);
   require(selectShape(file,"body",root)==&file.shapes.at("Body"));
   require(selectShape(file,"hand",root)==nullptr);
  }
  file.shapes.emplace("BODY",Shape{});
  require(selectShape(file,"body",false)==nullptr);
  require(selectShape(file,"Body",false)==&file.shapes.at("Body"));
  require(selectShape(file,"BODY",true)==&file.shapes.at("BODY"));
  file.shapes.emplace("Shoes",Shape{});
  require(selectShape(file,"shoes",false)==&file.shapes.at("Shoes"));
 });
 test("root shape fallback does not bypass vertex-index validation",[]{
  auto file=readTri(fixture(false));file.shapes.at("Body").position.at("Width")[1].index=2;
  const auto* selected=selectShape(file,"Runtime attachment name",true);require(selected!=nullptr);
  const auto baseline=vertices(),copy=baseline;
  rejects([&]{deform(baseline,{2,16,0,true,false,0},*selected,{{"Width",1.0F}});});
  require(baseline==copy);
 });
 test("concurrent independent writers/readers",[]{Store s;std::vector<std::thread> ts;for(unsigned t=0;t<4;++t)ts.emplace_back([&,t]{for(unsigned i=0;i<1000;++i){s.set(t+1,"Width","OBody",float(i));(void)s.snapshot(t+1);}});for(auto& t:ts)t.join();for(unsigned i=1;i<=4;++i)near(s.get(i,"Width","OBody"),999);});
 test("revert erases markers",[]{Store s;s.set(1,"processed","OBody",1);s.clear();require(!s.hasKey(1,"OBody"));require(s.actors().empty());});
 test("preset updates whole owner groups and preserves other mods",[]{
  Store s;
  s.set(1,"Width","OBody",0.3F);
  s.set(1,"processed","OBody",0);
  s.set(1,"Old","CBBE",1);
  s.replaceActor(1,{{"Width",{{"CBBE",0.5F}}}},true);
  require(s.hasKey(1,"OBody") && s.entries().size()==3);
  near(s.get(1,"Width","OBody"),0.3F);
  near(s.get(1,"Width","CBBE"),0.5F);
  require(!s.snapshot(1).morphs.contains("Old"));
  s.replaceActor(1,{{"Width",{{"CBBE",0.1F}}}});
  require(!s.hasKey(1,"OBody") && s.entries().size()==1);
 });
 test("attachment weight pair blends only position bytes",[]{
  const Layout l{2,16,0,true,false,0};
  Bytes lo(32,0),hi(32,0);
  const float x=12;
  std::memcpy(hi.data()+16,&x,4);hi[12]=0xcc;
  auto result=blendWeight(lo,hi,l,0.25F);
  float value{};
  std::memcpy(&value,result.data()+16,4);
  near(value,3);require(result[12]==0xcc && lo[12]==0);
  require(blendWeight(lo,hi,l,1)==hi);
  rejects([&]{blendWeight(lo,hi,l,-1);});
  lo.pop_back();rejects([&]{blendWeight(lo,hi,l,0.5F);});
 });
 test("seeded malformed-input smoke fuzz: 5000 mutations",[]{std::mt19937 g(0x4f424d31);auto valid=fixture();for(int n=0;n<5000;++n){auto b=valid;auto changes=1+g()%4;for(unsigned j=0;j<changes;++j)b[g()%b.size()]=std::uint8_t(g());try{auto t=readTri(b);(void)t;}catch(const Error&) {}}});
 std::cout<<passed<<" passed; "<<failed<<" failed\n";
 return failed?1:0;
}
