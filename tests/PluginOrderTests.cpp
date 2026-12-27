// SPDX-License-Identifier: GPL-3.0-or-later
#include "../tools/PluginOrder.h"
#include <iostream>
#include <sstream>

namespace {
using namespace offline;
using Bytes=std::vector<std::uint8_t>;
void check(bool ok,const char* message) {if (!ok) throw std::logic_error(message);}
template <class Try>
void reject(Try fn)
{
    try { fn(); } catch (const std::runtime_error&) {return;}
    throw std::logic_error("Invalid SKSE load order accepted");
}
void append(Bytes& out,ID value,unsigned size=4)
{
    for (unsigned i=0;i<size;++i) out.push_back(static_cast<std::uint8_t>(value>>(8*i)));
}
void plugin(Bytes& out,ID index,const std::string& name)
{
    append(out,index<=255 ? index : 254,1);
    if (index>255) append(out,index&4095,2);
    append(out,static_cast<ID>(name.size()),2);
    out.insert(out.end(),name.begin(),name.end());
}
Bytes archive(const Bytes& table)
{
    Bytes bytes;
    const auto size=static_cast<ID>(table.size());
    for (ID word:{0x45534b53u,1u,0u,0u,2u,10u,0u,0u,0u,1u,size+12,0x504C474Eu,0u,size})
        append(bytes,word);
    bytes.insert(bytes.end(),table.begin(),table.end());
    return bytes;
}
void verify()
{
    Bytes table;
    append(table,3,2);
    plugin(table,0,"Skyrim.esm");
    plugin(table,0x18,"RaceMENU.esp");
    plugin(table,0xFE000,"Sample.esl");
    auto data=archive(table);
    const auto source=plugins({data});
    check(source.at("skyrim.esm")==0 && source.at("racemenu.esp")==0x18000000 &&
        source.at("sample.esl")==0xFE000000,"incorrect old indices");
    for (std::size_t i=0;i<data.size();++i)
        reject([&]{plugins({std::span(data).first(i)});});
    data.push_back(42);
    reject([&]{plugins({data});});
    for (bool sameSlot:{true,false}) {
        auto bad=table;
        bad[0]=4;
        plugin(bad,sameSlot ? 0x18 : 0x01,sameSlot ? "other.esp" : "Racemenu.esp");
        reject([&]{plugins({archive(bad)});});
    }
    table[0]=4;
    plugin(table,0xFF,"no.esp");
    reject([&]{plugins({archive(table)});});
    auto log=[&](const std::string& rows) {
        std::istringstream input("Loading plugin list:\n\t(0 -> 0)\tOld.esm\nother message\n"
            "Loading plugin list:\r\n\t(0 -> 0)\tSkyrim.esm\r\n"+rows);
        return fromLog(source,input);
    };
    const std::string full="\t(24 -> 28)\tRaceMenu.esp\n";
    const std::string light="\t(1040384 -> 1044479)\tSAMPLE.ESL\n";
    const auto target=log(full+light);
    Comparison map(source,target);
    check(map.light==1 && map.full==1 && !map.missing && !map.added &&
        map.form(0x14)==0x14 && map.form(0x18FEDCBA)==0x1CFEDCBA &&
        map.form(0xFE000ABC)==0xFEFFFABC && map.form(0xFF000111)==0xFF000111 &&
        !map.form(0x02012345) && !map.form(0) && map.dynamic.size()==1 &&
        map.unresolved.size()==1 && map.moved.size()==2,"incorrect full, light or dynamic translation");
    Comparison absent(source,log(full+"\t(1040384 -> 255)\tSample.esl\n"));
    check(absent.missing==1 && !absent.form(0xFE000ABC),"missing mod mapped to a live index");
    reject([&]{log(full);});
    reject([&]{log(light+light);});
    reject([&]{log(full+"\t(1040384 -> 28)\tSample.esl\n");});
    reject([&]{log(full+"\t(1040384 -> 512)\tSample.esl\n");});
    reject([&]{log(full+"\t(1040384 -> 1040400)\tUnknown.esl\n");});
    reject([&]{Comparison swapped(source,log(full+"\t(1040384 -> 19)\tSample.esl\n"));});
}
} // namespace
int main()
try {
    verify();
    return 0;
} catch (const std::exception& ex) {
    std::cerr<<ex.what()<<'\n';
    return 1;
}
