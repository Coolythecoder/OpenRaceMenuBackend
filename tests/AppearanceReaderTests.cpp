#include "orm/AppearanceReader.h"
#include "orm/Skeleton.h"

#include <atomic>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace {
using namespace orm;
using namespace orm::materials;
using migration::Subject;

constexpr Subject id{0x14,true};
const Target targetNode{Kind::node,{},{},"Layer"};

void check(bool condition,const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

void run(bool benchmark)
{
    std::mutex mutex;
    std::map<Subject,AppearanceData> rows;
    const AppearanceReader reader(mutex,rows);
    check(!reader.overlays(id) && !reader.hair(id) && reader.transformsFor(id).empty() &&
        reader.materialsFor(id).empty() && !reader.property(id,targetNode,8,0) && rows.empty(),"Missing subject inserted");
    auto& data=rows[id];
    data.overlays=true;
    data.hair=0;
    data.faceTextures.emplace(6,"textures/face.dds");
    data.gear.push_back({"A","B","body",false,false,{integer(7,0xABC)}});
    data.gear.push_back({"W",{},"blade",true,true,{number(8,.7f)}});
    data.skin.push_back({4,false,{number(2,4)}});
    data.overrides.push_back({"LAYER",{number(8,.4f),string(9,"textures/layer.dds",0)}});
    data.transforms.push_back({"Root",false,{{"XPMSSE",{number(30,.5f)}},{"xpmsse",{number(30,2.f)}}}});
    data.transforms.push_back({"Root",true,{{"Owner",{number(30,3.f)}}}});
    data.transforms.push_back({"Empty",false,{}});
    check(skeleton::setDestination(data,true,"Sword","Back"),"Install destination");
    const auto materials=data;
    data.metadata=std::string(128*1024,'x');
    auto& sculpt=data.sculpt["Head"];
    sculpt.vertices=32768;
    for (unsigned i=0;i<sculpt.vertices;++i) sculpt.offsets[i]={.01F,-.1F,.09F};
    check(reader.overlays(id) && reader.hair(id)==0 && !reader.overlays({id.id,false}) &&
        !reader.hair({id.id,false}),"Sex or optional zero lost");
    auto expected=materials;
    expected.transforms.clear();
    check(reader.materialsFor(id)==expected,"Render data lost or unrelated fields copied");
    check(reader.materialsFor(id,Kind::node).overrides==data.overrides &&
        reader.materialsFor(id,Kind::node).gear.empty() && reader.materialsFor(id,Kind::skin).skin==data.skin &&
        reader.materialsFor(id,Kind::weapon).gear==std::vector{data.gear[1]} &&
        reader.materialsFor(id,Kind::armor).gear==std::vector{data.gear[0]},"Mixed override targets");
    check(reader.transformsFor(id).transforms==data.transforms && reader.transformsFor(id).sculpt.empty() &&
        reader.transformsFor(id,false).transforms==std::vector{data.transforms[0],data.transforms[2]} &&
        reader.transformsFor(id,true).transforms==std::vector{data.transforms[1],data.transforms[3]},"View changed");
    check(reader.transformNames(id,false)==std::vector<std::string>{"Root","Empty"} &&
        reader.transformNames(id,true)==std::vector<std::string>{"Root","Sword"},"Node sequence changed");
    std::vector<std::string> keys;
    for (const auto& [key,props]:data.transforms.front().keys) keys.push_back(key);
    check(reader.transformKeys(id,false,"rOOT")==keys && reader.transform(id,false,"ROOT","xpmsse")==Properties{number(30,2.f)}
        && reader.transform(id,false,"root","XPMSSE")==Properties{number(30,.5f)} &&
        reader.transform(id,true,"root","owner")==Properties{number(30,3.f)} &&
        reader.transform(id,false,"root","Owner").empty(),"Lost owner or key spelling");
    check(reader.destination(id,true,"sword")=="Back" && reader.destination(id,false,"Sword").empty(),"Wrong destination");
    auto texture=reader.property(id,targetNode,9,0);
    check(texture==string(9,"textures/layer.dds",0) && !reader.property(id,targetNode,9,1) &&
        reader.property(id,targetNode,8,255)==number(8,.4f),"Property index or text mismatch");
    if (benchmark) {
        const auto measure=[](auto lookup) {
            constexpr unsigned iterations=300;
            const auto start=std::chrono::steady_clock::now();
            for (unsigned i=0;i<iterations;++i) check(lookup()==number(8,.4f),"Benchmark value changed");
            return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-start).count();
        };
        const auto full=measure([&] {
            const auto copy=[&] {std::scoped_lock lock(mutex);return rows.at(id);}();
            return *get(*get(copy,targetNode),8,255);
        });
        const auto selected=measure([&] {return reader.property(id,targetNode,8,255);});
        std::cout<<"300 reads, 32768 offsets, us: full="<<full<<" selected="<<selected<<'\n';
    }
    rows.clear();
    check(texture==string(9,"textures/layer.dds",0) && !reader.property(id,targetNode,9,0),"Retained a borrowed value");
    std::atomic<bool> ready{};
    std::jthread writer([&] {
        ready=true;
        for (unsigned i=0;i<2000;++i) {
            std::scoped_lock lock(mutex);
            if (i%3==0) rows.erase(id);
            else {
                auto& current=rows[id];
                current.overlays=bool(i%2);
                current.hair=i%2;
            }
        }
    });
    while (!ready) std::this_thread::yield();
    for (unsigned i=0;i<2000;++i) {
        const auto view=reader.materialsFor(id);
        check(view.overlays.has_value()==view.hair.has_value() &&
            view.overlays.value_or(false)==bool(view.hair.value_or(0)),"Torn appearance snapshot");
    }
}
}

int main(int argc,char** argv)
try {
    run(argc==2 && std::string_view(argv[1])=="--benchmark");
    return 0;
} catch (const std::exception& ex) {
    std::cerr<<ex.what()<<'\n';
    return 1;
}
