// SPDX-License-Identifier: GPL-3.0-or-later
#include "DebugReports.h"
#include "ReplayInput.h"
#include "interop/TransformWire.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <vector>

extern "C" __declspec(dllimport) void* transformProbe();
extern "C" __declspec(dllimport) std::uint32_t transformCalls(unsigned);

extern "C" __declspec(dllimport) std::size_t transformActors();
extern "C" __declspec(dllimport) bool transformLook(std::uint32_t,bool,const char*,std::size_t) noexcept;

namespace {
using namespace transform_client;
#define CHECK(x) do {if (!(x)) throw std::runtime_error("Failed: " #x);} while (false)
const auto player=reinterpret_cast<Ref>(0x14);
const auto other=reinterpret_cast<Ref>(0x2a);
const auto zeroId=reinterpret_cast<Ref>(0x100);
constexpr auto name="XPMSSE.esp";
constexpr auto node="Root";
bool near(float a,float b) {return std::abs(a-b)<0.0001f;}

struct Report final:Visitor {
    Interface& api;
    unsigned seen{};
    explicit Report(Interface& client):api(client) {}
    void observe(unsigned bit,const char* path,const char* key)
    {
        CHECK(std::strcmp(path,node)==0 && std::strcmp(key,name)==0 && !(seen&bit));
        // Re-enter while visiting. The complete snapshot must survive removal.
        if (!seen) CHECK(api.remove(player,true,true,node,name));
        seen|=bit;
    }
    bool position(const char* p,const char* k,Position& value) override {
        observe(1,p,k); CHECK(value.x==-4 && value.y==2 && value.z==9);return true;
    }
    bool rotation(const char* p,const char* k,Rotation& value) override {
        observe(2,p,k);CHECK(near(value.heading,12) && near(value.attitude,-28) && near(value.bank,32));return false;
    }
    bool scale(const char* p,const char* k,float value) override {
        observe(4,p,k);CHECK(value==1.25f);return true;
    }
    bool mode(const char* p,const char* k,Id value) override {
        observe(8,p,k);CHECK(value==2);return false;
    }
};

void populate(Interface& api)
{
    Position p{-4,2,9};
    Rotation r{12,-28,32};
    api.addPosition(player,true,true,node,name,p);
    api.addRotation(player,true,true,node,name,r);
    api.addScale(player,true,true,node,name,1.25f);
    api.addMode(player,true,true,node,name,2);
    CHECK(r.heading==12 && r.attitude==-28 && r.bank==32);
    api.addScale(player,false,true,node,name,.75f);
    api.addScale(player,true,false,node,name,.5f);
    api.addScale(other,true,true,node,name,1.5f);
}

void verify(Interface& api)
{
    CHECK(api.hasPosition(player,true,true,"ROOT","xpmsse.ESP"));
    CHECK(api.hasRotation(player,true,true,"root",name));
    CHECK(api.hasScale(player,true,true,node,name) && api.hasMode(player,true,true,node,name));
    CHECK(!api.hasPosition(player,false,true,node,name) && !api.hasRotation(player,true,false,node,name));
    CHECK(!api.hasScale(nullptr,true,true,node,name) && !api.hasMode(other,true,true,node,name));
    CHECK(api.getScale(player,true,true,node,name)==1.25f && api.getMode(player,true,true,node,name)==2);
    CHECK(api.getScale(player,false,true,node,name)==.75f && api.getScale(player,true,false,node,name)==.5f);
    CHECK(api.getScale(other,true,true,node,name)==1.5f);
    CHECK(api.getMode(other,true,true,node,name)==UINT32_MAX && api.getScale(player,false,false,node,name)==1);
    auto p=api.getPosition(player,true,true,node,name);
    auto r=api.getRotation(player,true,true,node,name);
    CHECK(p.x==-4 && p.y==2 && p.z==9 && near(r.heading,12) && near(r.attitude,-28) && near(r.bank,32));
    Transform t;
    t.matrix[2][2]=99;
    CHECK(api.component(player,true,true,node,name,31,&t) && t.scale==1 && t.offset.x==-4 && t.matrix[2][2]==99);
    CHECK(api.component(player,true,true,node,name,30,&t) && t.scale==1.25f && t.offset.x==-4);
    CHECK(api.component(player,true,true,node,name,32,&t) && t.matrix[2][2]!=99 && t.scale==1.25f);
    CHECK(!api.component(player,true,true,node,name,33,&t) && !api.component(player,true,true,node,name,31,nullptr));
    CHECK(api.component(player,true,true,node,"",31,&t) && t.offset.x==42 && t.scale==1.1f);
    CHECK(api.getPosition(player,false,false,node,"").x==12 && !api.component(player,true,true,"absent","",31,&t));
}

struct Record {Id type,version;std::vector<std::uint8_t> bytes;bool operator==(const Record&) const=default;};
std::vector<Record> records;
std::size_t current{},offset{};
bool write(Id type,Id version,const void* data,Id size)
{
    auto* first=static_cast<const std::uint8_t*>(data);
    records.push_back({type,version,{first,first+size}});
    return true;
}
bool next(Id* type,Id* version,Id* size)
{
    if (++current>=records.size()) return false;
    const auto& row=records[current];
    *type=row.type;*version=row.version;*size=static_cast<Id>(row.bytes.size());offset=0;
    return true;
}
Id read(void* dest,Id size)
{
    const auto& bytes=records.at(current).bytes;
    const auto count=std::min<std::size_t>(size,bytes.size()-offset);
    if (count) std::memcpy(dest,bytes.data()+offset,count);
    offset+=count;
    return static_cast<Id>(count);
}
bool handle(std::uint64_t old,std::uint64_t* value) {*value=old;return true;}
bool form(Id old,Id* value) {*value=old;return true;}


Table readTable()
{
    CHECK(!records.empty() && records.front().type==0x53545442 && records.front().version==3);
    offline::Input input{records.front().bytes};
    const auto names=input.word();
    CHECK(names<=orm::cosave::maxRecords);
    Table table;
    for (Id i=0;i<names;++i) {
        const auto count=input.half();
        CHECK(count<=1024);
        const auto raw=input.take(count);
        auto value=std::make_shared<String>();
        value->text.assign(raw.begin(),raw.end());
        table.emplace(i,std::move(value));
    }
    CHECK(input.bytes.empty());
    return table;
}

Serialization callbacks()
{
    Serialization io;
    io.write=write;io.next=next;io.read=read;io.handle=handle;io.form=form;
    return io;
}

int replay(Interface& api,const std::filesystem::path& path)
{
    namespace wire=orm::cosave;
    using offline::Input;
    api.revert();
    wire::AppearanceBudget budget;
    test_support::ReplayInput file(path);
    std::size_t looks{};
    file.each([&](Id tag,Id version,auto bytes) {
        if (tag!=wire::look && tag!=wire::face) return;
        CHECK(version==1);
        budget.record(bytes.size());
        if (tag==wire::face) return; // Base NPC registrations do not go into ACTM.
        Input row{bytes};
        const auto actor=row.word();
        const auto sex=row.take(1).front();
        CHECK(actor && sex<=1 && transformLook(actor,sex!=0,
            reinterpret_cast<const char*>(row.bytes.data()),row.bytes.size()));
        ++looks;
    });
    CHECK(looks);
    const auto expected=transformActors();
    std::size_t actors{},nodes{},owners{},scales{},destinations{};
    for (Id version=1;version<=3;++version) {
        auto io=callbacks();
        records.clear();
        api.save(&io,version);
        if (version==1) {
            for (const auto& row:records) {
                if (row.type==0x4143544D) ++actors;
                if (row.type==0x4E4F544D) ++nodes;
                if (row.type==0x4E4F454E) ++owners;
                if (row.type==0x4F565256) {
                    const auto key=Input{row.bytes}.half();
                    if (key==30) ++scales;
                    if (key==40) ++destinations;
                }
            }
        }
        CHECK(actors==expected && (actors==0)==records.empty());
        if (records.empty()) continue;
        const auto table=readTable();
        api.revert();
        current=0;
        for (std::size_t i=0;i<actors;++i) {
            Id type{},v{},length{};
            CHECK(next(&type,&v,&length) && type==0x4143544d && v==version);
            CHECK(!api.load(&io,v,table));
        }
        CHECK(current+1==records.size());
        const auto previous=std::move(records);
        records.clear();
        api.save(&io,version);
        CHECK(transformActors()==expected && records==previous);
    }
    std::printf("LOOK=%zu actors=%zu nodes=%zu owners=%zu scales=%zu destinations=%zu. "
        "Native v1-3 bytes preserved in memory.\n",looks,actors,nodes,owners,scales,destinations);
    return 0;
}

void roundTrip(Interface& api,Id version,bool damaged)
{
    auto io=callbacks();
    records.clear();
    api.save(&io,version);
    CHECK(records.size()>=6);
    const auto table=readTable();
    CHECK(table.size()==2 && table.at(0)->text==node && table.at(1)->text==name);
    current=0;
    Id type{},v{},length{};
    CHECK(next(&type,&v,&length) && type==0x4143544d && v==version && length>8);
    if (damaged) {
        auto saved=records.at(2).bytes;
        records.at(2).bytes.resize(2);
        CHECK(api.load(&io,v,table));
        verify(api);
        records.at(2).bytes=std::move(saved);
        current=1;offset=0;
    }
    api.revert();
    CHECK(!api.load(&io,v,table));
    CHECK(!api.hasScale(other,true,true,node,name));
    CHECK(next(&type,&v,&length) && type==0x4143544d && v==version);
    CHECK(!api.load(&io,v,table) && current+1==records.size());
    verify(api);
}
} // namespace

int wmain(int argc,wchar_t** argv)
try {
    using namespace transform_client;
    test_support::stderrReports();
    auto& api=*static_cast<Interface*>(transformProbe());
    CHECK(api.version()==3);
    if (argc==3 && std::wstring_view(argv[1])==L"--cosave") return replay(api,argv[2]);
    CHECK(argc==1);
    for (Id i=0;i<1024;++i) {
        api.revert();
        populate(api);
        api.clear(nullptr);
        api.clear(zeroId);
        CHECK(api.hasScale(player,true,true,node,name) && api.hasScale(other,true,true,node,name));
        api.addScale(player,true,true,node,name,std::numeric_limits<float>::quiet_NaN());
        api.addMode(player,true,true,node,name,4);
        verify(api);
        roundTrip(api,1+i%3,i<3);
        api.updateAll(player);
        api.update(player,true,true,node);
        api.update(player,false,false,"");
        CHECK(transformCalls(0)==1 && transformCalls(1)==1 && !transformCalls(2));
        Report report(api);
        api.visit(player,true,true,report);
        CHECK(report.seen==15 && !api.hasScale(player,true,true,node,name));
        populate(api);
        CHECK(api.removePosition(player,true,true,node,name) && !api.hasPosition(player,true,true,node,name));
        CHECK(api.removeRotation(player,true,true,node,name) && !api.hasRotation(player,true,true,node,name));
        CHECK(api.removeScale(player,true,true,node,name) && !api.hasScale(player,true,true,node,name));
        CHECK(api.hasMode(player,true,true,node,name) && api.removeMode(player,true,true,node,name));
        CHECK(!api.removeMode(player,true,true,node,name) && api.remove(player,true,true,node,name));
        api.clear(player);
        CHECK(!api.hasScale(player,false,true,node,name) && !api.hasScale(player,true,false,node,name));
        CHECK(api.hasScale(other,true,true,node,name) && transformCalls(0)==1);
    }
    std::puts("NiTransform v3 passed all 26 slots and 1024 two-reference round trips across record versions 1, 2 and 3.");
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr,"%s\n",error.what());
    return 1;
}
