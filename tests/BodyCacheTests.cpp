// SPDX-License-Identifier: GPL-3.0-or-later
#include "obm/ResourceCache.h"
#include "obm/TriBindings.h"
#include <array>
#include <functional>
#include <iostream>
#include <limits>
#include <atomic>
#include <barrier>
#include <thread>

using Cache=obm::ResourceCache<int>;
void require(bool ok,const char* message="check failed") {if(!ok) throw obm::Error(message);}
template<class F> void rejects(F&& fn) {bool rejected=false;try {fn();}catch(const obm::Error&) {rejected=true;}require(rejected,"expected rejection");}
int main() {
    unsigned passed=0,failed=0;
    auto test=[&](const char* name,const std::function<void()>& fn) {
        try {fn();std::cout<<"PASS "<<name<<'\n';++passed;}
        catch(const std::exception& error) {std::cerr<<"FAIL "<<name<<": "<<error.what()<<'\n';++failed;}
    };
    test("declarations follow individual shapes, views and tagged ancestors",[]{
        obm::TriBindings<int> map;
        int object[8]{};
        auto exists=[](const auto&){return true;};
        const auto attach=[&](int id,std::string_view path) {
            map.bind(object+id,std::span(&path,1),false,exists);
        };
        attach(1,"Armor/1stPersonGloves.tri");
        require(*map.resource(object+2)=="meshes\\armor\\1stpersongloves.tri");
        attach(2,"Data/Meshes/Armor/Gloves.tri");
        require(map.size()==2 && !map.resource(object+3));
        map.inherit(object+2,object+1);
        map.inherit(object+3,object+2);
        map.inherit(object+4,object+3);
        map.inherit(object+5,object+1);
        require(*map.resource(object+4)=="meshes\\armor\\gloves.tri");
        require(*map.resource(object+5)=="meshes\\armor\\1stpersongloves.tri");
        require(!map.resource(object));
        rejects([&]{attach(6,"../wrong.tri");});
        map.inherit(object+6,object+2);
        require(!map.resource(object+6));
        rejects([&]{attach(1,"Different.tri");});
        require(!map.resource(object+1) && map.resource(object+2));
    });
    test("duplicate tags require a unique resource or an exact perspective pair",[]{
        using namespace std::literals;
        const std::array pair{"Clothes/Gloves.tri"sv,"Clothes/1stPersonGloves.tri"sv};
        auto yes=[](const auto&){return true;};
        auto no=[](const auto&){return false;};
        auto only=[](const auto& path){return !path.contains("1stperson");};
        require(obm::chooseTri(pair,true,yes)=="meshes\\clothes\\1stpersongloves.tri");
        require(obm::chooseTri(pair,false,yes)=="meshes\\clothes\\gloves.tri");
        require(obm::chooseTri(pair,{},only)=="meshes\\clothes\\gloves.tri");
        rejects([&]{obm::chooseTri(pair,{},yes);});
        rejects([&]{obm::chooseTri(pair,true,no);});
        const std::array mixed{"armor/Gloves.tri"sv,pair.back()};
        rejects([&]{obm::chooseTri(mixed,false,yes);});
        const std::array same{pair.front(),"data/meshes/clothes/gloves.tri"sv};
        require(obm::chooseTri(same,{},no)=="meshes\\clothes\\gloves.tri");
        obm::TriBindings<int> tree;
        int nodes[3]{};
        tree.bind(nodes,same,{},yes);
        rejects([&]{tree.bind(nodes+1,mixed,{},yes);});
        tree.inherit(nodes+1,nodes);
        tree.inherit(nodes+2,nodes+1);
        require(tree.resource(nodes) && !tree.resource(nodes+1) && !tree.resource(nodes+2));
    });
    test("more than 32 active resources load once across actor polling",[]{
        Cache cache(192u*1024u*1024u,512,512);unsigned loads=0;
        for(int poll=0;poll<100;++poll) for(int resource=0;resource<80;++resource) {
            auto value=cache.get("mesh"+std::to_string(resource),[&]{++loads;return Cache::Loaded{std::make_shared<int>(resource),1024*1024};});
            require(*value==resource);
        }
        require(loads==80);require(cache.size()==80);require(cache.bytes()<=192u*1024u*1024u);
    });
    test("byte budget evicts least recently used and preserves held values",[]{
        Cache cache(2500,512,512);unsigned loads=0;
        auto get=[&](const char* path){return cache.get(path,[&]{return Cache::Loaded{std::make_shared<int>(++loads),1000};});};
        auto held=get("a");get("b");require(*get("a")==1);get("c");
        require(cache.size()==2&&cache.bytes()<=2500);require(*held==1);require(*get("a")==1);require(*get("b")==4);
    });
    test("entry budget independently bounds tiny resources",[]{
        Cache cache(100000,2,2);unsigned loads=0;
        auto get=[&](const char* path){return cache.get(path,[&]{return Cache::Loaded{std::make_shared<int>(++loads),0};});};
        get("a");get("b");get("a");get("c");require(cache.size()==2);require(*get("a")==1);require(*get("b")==4);
    });
    test("missing resource retries only after deadline then recovers",[]{
        Cache cache(100000,512,512);unsigned attempts=0;const auto start=Cache::TimePoint{};
        auto load=[&]() -> Cache::Loaded {if(++attempts==1)throw obm::Error("Missing TRI resource");return {std::make_shared<int>(42),1};};
        rejects([&]{cache.get("missing",load,start);});
        for(unsigned i=1;i<120;++i) rejects([&]{cache.get("missing",load,start+std::chrono::milliseconds(250*i));});
        require(attempts==1&&cache.failures()==1);
        require(*cache.get("missing",load,start+std::chrono::seconds(30))==42);
        require(attempts==2&&cache.failures()==0&&cache.size()==1);
    });
    test("failure metadata is bounded and cannot evict successful resources",[]{
        Cache cache(100000,2,2);unsigned loads=0;const auto start=Cache::TimePoint{};
        auto success=[&]{++loads;return Cache::Loaded{std::make_shared<int>(7),100};};
        cache.get("valid",success,start);
        for(int i=0;i<50;++i) rejects([&]{cache.get("missing"+std::to_string(i),[]() -> Cache::Loaded {throw obm::Error("missing");},start);});
        require(cache.failures()==2&&cache.size()==1);require(*cache.get("valid",success,start)==7&&loads==1);
    });
    test("oversized resource is rejected without evicting cache or retry storm",[]{
        Cache cache(1000,2,2);unsigned attempts=0;
        cache.get("valid",[]{return Cache::Loaded{std::make_shared<int>(7),100};});
        const auto bytes=cache.bytes();
        auto oversized=[&]{++attempts;return Cache::Loaded{std::make_shared<int>(8),(std::numeric_limits<std::size_t>::max)()};};
        rejects([&]{cache.get("large",oversized);});rejects([&]{cache.get("large",oversized);});
        require(attempts==1&&cache.size()==1&&cache.bytes()==bytes);
    });
    test("resizing preserves hot entries and permits transient reads at zero",[]{
        Cache cache(4096,8,8);
        int count{};
        auto read=[&](std::string path) {
            return cache.get(path,[&]{return Cache::Loaded{std::make_shared<int>(++count),500};},Cache::Clock::now(),true);
        };
        auto a=read("a");read("b");require(read("a")==a);
        cache.limit(1000);
        require(read("a")==a && cache.size()==1);
        cache.limit(8192);
        require(read("a")==a && count==2);
        cache.limit(0);
        require(!cache.size() && !cache.bytes() && *a==1);
        require(*read("a")==3 && *read("a")==4 && !cache.size() && !cache.failures());
    });
    test("zero retention reuses lookup results and preserves failure backoff",[]{
        Cache cache(10000,2,2);
        cache.get("valid",[]{return Cache::Loaded{std::make_shared<int>(7),100};});
        rejects([&]{cache.get("missing",[]() -> Cache::Loaded {throw obm::Error("missing");});});
        cache.discardDecoded();
        require(!cache.bytes() && !cache.size() && cache.failures()==1);
        obm::MappingCache mappings;
        unsigned calls{};
        auto resolve=[&]{++calls;return obm::MappingCache::Result{true,false,true};};
        mappings.begin(1,1);
        for (unsigned i=0;i<1000;++i) {
            auto item=mappings.get("a.tri","Body",false,resolve);
            require(item.matched && !item.active && item.alias);
        }
        require(calls==1);
        mappings.get("a.tri","Body",true,resolve);
        mappings.get("a.tri","body",false,resolve);
        mappings.get("b.tri","Body",false,resolve);
        require(calls==4);
        mappings.begin(1,1);
        mappings.get("a.tri","Body",false,resolve);
        require(calls==4);
        mappings.begin(2,1);
        mappings.get("a.tri","Body",false,resolve);
        mappings.begin(2,2);
        mappings.get("a.tri","Body",false,resolve);
        require(calls==6);
    });
    test("reset clears decoded data, accounting and failure backoff",[]{
        Cache cache(10000,2,2);unsigned attempts=0;
        cache.get("valid",[]{return Cache::Loaded{std::make_shared<int>(7),100};});
        auto missing=[&]() -> Cache::Loaded {++attempts;throw obm::Error("missing");};
        rejects([&]{cache.get("missing",missing);});cache.clear();
        require(cache.size()==0&&cache.bytes()==0&&cache.failures()==0);
        rejects([&]{cache.get("missing",missing);});require(attempts==2);
    });
    test("resource reads and visitors can reenter without publishing stale values",[]{
        Cache cache(10000,16,16);
        auto load=[] {return Cache::Loaded{std::make_shared<int>(11),200};};
        auto held=cache.get("one",[&]{
            cache.get("two",load);
            const auto prior=cache.bytes();
            require(prior && cache.clear()==prior);
            return load();
        });
        require(*held==11 && !cache.size() && !cache.bytes());
        cache.get("one",load);
        cache.get("two",load);
        unsigned visited{};
        cache.visit([&](int n) {
            require(n==11);
            ++visited;
            cache.clear();
        });
        require(visited==2 && !cache.size());
        rejects([&]{cache.get("missing",[&]() -> Cache::Loaded {
            cache.clear();
            throw obm::Error("failure in old generation");
        });});
        require(!cache.failures());
    });
    test("concurrent cold misses publish one immutable value and one cost",[]{
        Cache cache(10000,16,16);
        std::barrier meet(8);
        std::vector<std::shared_ptr<const int>> held(8);
        {
            std::vector<std::jthread> workers;
            for (unsigned i=0;i<8;++i) workers.emplace_back([&,i] {
                held[i]=cache.get("shared",[&]{
                    meet.arrive_and_wait();
                    return Cache::Loaded{std::make_shared<int>(i),200};
                });
            });
        }
        for (auto& item:held) require(item==held.front());
        require(cache.size()==1 && cache.bytes()>=200 && cache.bytes()<700);
        cache.limit(0);
        require(!cache.size() && !cache.bytes() && *held.front()<8);
    });
    test("eviction releases objects after unlocking",[]{
        Cache cache(10000,1,1);
        unsigned released{};
        cache.get("old",[&]{
            return Cache::Loaded{std::shared_ptr<int>(new int(27),[&](int* value){
                ++released;
                (void)cache.size();
                delete value;
            }),33};
        });
        cache.get("new",[]{return Cache::Loaded{std::make_shared<int>(28),33};});
        require(released==1 && cache.size()==1);
    });
    std::cout<<passed<<" passed, "<<failed<<" failed\n";return failed?1:0;
}
