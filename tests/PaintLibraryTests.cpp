// SPDX-License-Identifier: GPL-3.0-or-later
#include "orm/PaintLibrary.h"
#include <array>
#include <fstream>
#include <iostream>
#include <set>

using namespace orm;
using namespace std::literals;
#define CHECK(x) do { if (!(x)) { std::cerr<<"Failed line "<<__LINE__<<": " #x "\n"; return 1; } } while (false)

namespace {
std::uint32_t ticket{};
bool request(std::uint32_t value) {ticket=value;return true;}
struct Probe {
    paints::Library* library;
    std::size_t count{};
    bool stable{true};
};
// Optional local add-on replay. No third-party assets in the project.
int replay(const char* path)
{
    std::ifstream input(path);
    paints::Library library(request);
    std::string line;
    std::size_t total=0,unique=0;
    std::set<unsigned> sources;
    CHECK(input && library.Request());
    while (std::getline(input,line)) {
        const auto a=line.find('\t'),b=line.find('\t',a+1);
        CHECK(a!=line.npos && b!=line.npos);
        const auto source=static_cast<unsigned>(std::stoul(line.substr(0,a)));
        const auto region=static_cast<unsigned>(std::stoul(line.substr(a+1,b-a-1)));
        const std::array row{std::string_view(line).substr(b+1)};
        sources.insert(source);
        unique+=library.record(source,region,row,ticket);
        CHECK(!library.record(source,region,row,0));
        ++total;
    }
    std::size_t count{};
    CHECK(library.Visit(&count,[](void* p,const api::PaintEntry* item) noexcept {
        if (!item->name || !item->textures || !item->sourceFormID) return false;
        ++*static_cast<std::size_t*>(p);
        return true;
    }));
    CHECK(total && count==unique);
    std::cout<<total<<" rows, "<<unique<<" source registrations, "<<sources.size()<<" quests\n";
    return 0;
}
}

int main(int argc,char** argv)
{
    if (argc==2) return replay(argv[1]);
    paints::Library library(request);
    CHECK(!library.Visit(nullptr,nullptr));
    CHECK(library.GetVersion()==1 && library.Revision()>0);
    const auto rows=std::array{"Tat;;PackA/body/One.dds"sv,"Tat;;PackB/body/One.dds"sv,
        "Alias;;PACKA\\Body\\one.DDS"sv,"Multi;;PackB/head.dds|ignore||Normal.dds"sv};
    CHECK(!library.record(10,0,rows,1));
    CHECK(library.Request() && ticket);
    CHECK(library.record(10,0,rows,ticket)==3);
    CHECK(library.record(11,0,rows,ticket)==3);
    CHECK(library.page(256,0).size()==3 && library.page(256,2)[0]==rows[3]);
    const auto before=library.Revision();
    CHECK(!library.record(10,0,rows,0) && library.Revision()==before);
    CHECK(library.record(12,4,rows,0)==3 && library.page(7,0).size()==3);
    CHECK(!library.record(10,5,rows,0) && !library.record(0,1,rows,0));
    const auto invalid=std::array{""sv,"No separator"sv,";;bad.dds"sv,"x;;"sv,"x;;ignore"sv,
        "x;;../bad.dds"sv,"x;;a.dds|..\\test.dds"sv,"x;;a.dds||||||||"sv,"x;;|x.dds"sv};
    CHECK(!library.record(10,2,invalid,ticket));
    CHECK(library.tint(20,1,1,80,"Masks/Lip_1.dds"));
    CHECK(library.tint(20,0,1,80,"Masks/Lip_1.dds"));
    CHECK(!library.tint(20,0,6,80,"Masks/skin.dds"));
    CHECK(!library.tint(20,2,4,80,"bad.dds") && !library.tint(20,1,15,80,"bad.dds"));
    CHECK(library.page(1,0).size()==1 && library.page(1,0)[0]=="Lip 1;;Masks/Lip_1.dds");
    for (unsigned i=0;i<134;++i) {
        const std::string row="Face;;Pack/makeup"+std::to_string(i)+".dds";
        CHECK(library.record(1,3,std::array{std::string_view(row)},ticket)==1);
    }
    CHECK(library.page(259,0).size()==64 && library.page(259,64).size()==64);
    CHECK(library.page(259,128).size()==6 && library.page(259,134).empty());
    Probe check{&library};
    CHECK(library.Visit(&check,[](void* p,const api::PaintEntry* entry) noexcept {
        auto& probe=*static_cast<Probe*>(p);
        if (++probe.count==1) probe.library->Revert();
        if (!*entry->textures || !probe.library->Revision()) probe.stable=false;
        if (entry->kind==1 && (entry->sourceFormID!=20 || entry->tintIndex!=80)) probe.stable=false;
        return true;
    }));
    CHECK(check.stable && check.count==145 && library.page(259,0).empty());
    const auto stale=ticket;
    CHECK(library.Request() && ticket!=stale && !library.record(5,0,rows,stale));
    CHECK(library.record(5,0,rows,ticket)==3);
    unsigned visited{};
    CHECK(library.Visit(&visited,[](void* p,const api::PaintEntry*) noexcept {
        ++*static_cast<unsigned*>(p);
        return false;
    }) && visited==1);
    return 0;
}
