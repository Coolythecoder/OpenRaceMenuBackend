#include "orm/TransformRecords.h"

#include <iostream>
#include <limits>

namespace {
using namespace orm;
using namespace orm::migration;
using Stream=std::vector<OwnedRecord>;

void check(bool ok,const char* message)
{
    if (!ok) throw std::runtime_error(message);
}
template<class F>
void reject(F&& fn)
{
    try {fn();} catch (const std::exception&) {return;}
    throw std::runtime_error("Invalid transform data accepted");
}

struct Cursor {
    const Stream& data;
    std::size_t at{};
    std::optional<Record> next()
    {
        if (at>=data.size()) return {};
        return data[at++].view();
    }
};

void exercise(ID version)
{
    const Subject a{1,false},b{1,true},c{2,true};
    TransformMap saved;
    saved[a].push_back({"Spine",false,{{"B",{{31,1,4,12.0f},{30,0,4,2.0f}}}}});
    saved[a].push_back({"Hand",true,{{"HandFix",{{40,-1,2,std::string("Wrist")}}}}});
    saved[b].push_back({"Hip",false,{{"A",{{33,-1,3,2}}},{"internal",{{30,0,4,3.0f}}}}});
    saved[c].push_back({"Foot",true,{{"Shoe",{{31,2,4,-3.5f}}}}});
    const Remap remap{
        [](ID id){return id+10;},[](auto){return 0U;},[](auto){return std::string{};}};
    auto records=encodeTransforms(saved,version);
    check(records.size()==20 && records[0].type==0x53545442 && records[1].type==0x4143544D &&
        records[2].type==0x4E4F544D && records[3].type==0x4E4F454E && records[4].type==0x4F565354 &&
        records[5].type==0x4F565256,"wrong record sequence");
    check(records[1].bytes==std::vector<std::uint8_t>{1,0,0,0,0,0,0,0,2,0,2,0,1,0,0,0},"ACTM layout");
    const std::vector<std::string> strings=version>=3 ?
        std::vector<std::string>{"Spine","B","Hand","HandFix","Wrist","Hip","A","Foot","Shoe"} :
        std::vector<std::string>{"Spine","B","Hand","HandFix","Hip","A","Foot","Shoe"};
    check(records[0].bytes.at(0)==strings.size(),"unexpected string table");
    const TransformMap bare{{c,{{"WEAPON",false,{}},{"SHIELD",true,{{"XPMSE.esp",{}}}}}}};
    const auto registrationRecords=encodeTransforms(bare,version);
    Cursor registrations{registrationRecords};
    auto roundTrip=read([&]{return registrations.next();},remap);
    check(roundTrip.looks.at({12,true}).transforms==bare.at(c),"lost empty node or owner");
    Cursor full{records};
    auto all=read([&]{return full.next();},remap);
    saved[b][0].keys.erase("internal");
    check(all.looks.at({11,false}).transforms==saved[a] && all.looks.at({11,true}).transforms==saved[b] &&
        all.looks.at({12,true}).transforms==saved[c],"round trip or transient key");
    const auto external=[&](ID id){return strings.at(id);};
    Cursor one{records,1};
    auto first=readTransforms([&]{return one.next();},remap,external);
    check(first.looks.size()==2 && first.looks.at({11,true}).transforms==saved[b] &&
        records.at(one.at).type==0x4143544D,"read consumed next actor");
    auto second=readTransforms([&]{return one.next();},remap,external);
    check(second.looks.size()==1 && second.looks.at({12,true}).transforms==saved[c] &&
        one.at==records.size(),"second actor");
    auto missing=remap;
    missing.form=[](ID){return 0U;};
    Cursor skipped{records,1};
    auto ignored=readTransforms([&]{return skipped.next();},missing,external);
    check(ignored.looks.empty() && ignored.unresolved==1 && records.at(skipped.at).type==0x4143544D,
        "missing actor must still consume its children");
    reject([&]{Cursor r{records,1};readTransforms([&]{return r.next();},remap,
        [](ID){return std::optional<std::string>{};});});
    records.back().bytes.pop_back();
    reject([&]{Cursor r{records};read([&]{return r.next();},remap);});
    saved[a][0].keys["B"][0].data=std::numeric_limits<float>::quiet_NaN();
    reject([&]{encodeTransforms(saved,version);});
}
}  // namespace

int main()
try {
    for (ID v:{1,2,3}) exercise(v);
    reject([]{encodeTransforms({},4);});
    return 0;
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
