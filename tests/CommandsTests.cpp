#include "orm/Commands.h"
#include "orm/ConsoleReport.h"
#include "orm/Migration.h"

#include <iostream>
#include <stdexcept>

namespace RE {class TESObjectREFR {};}

namespace {
orm::Commands service;
RE::TESObjectREFR player;
std::string order;
bool stop(RE::TESObjectREFR* target,const char* argument)
{
    order += 'S';
    return target == &player && argument && std::string_view(argument) == "Test 1";
}
bool first(RE::TESObjectREFR*,const char* argument)
{
    order += argument ? '1' : '?';
    service.RegisterCommand("new",nullptr,stop);
    service.RegisterCommand("echo","Handler",stop);
    return false;
}
bool bad(RE::TESObjectREFR*,const char*)
{
    order += 'E';
    throw std::runtime_error("Plugin exception");
}
bool last(RE::TESObjectREFR*,const char*)
{
    order += 'L';
    return false;
}
void reports()
{
    using namespace orm;
    using namespace orm::console;
    const auto check=[](bool result) {
        if (!result) throw std::runtime_error("Unexpected console diagnostic");
    };
    obm::Store body;
    body.set(20,"Shape","Owner",0);
    body.set(20,"shape","B",2);
    body.set(30,"Toe","C",1);
    const auto bodyReport=body.counts(true);
    check(bodyReport.actors==2 && bodyReport.usage.values==3 && bodyReport.strings==5 &&
          bodyReport.stringBytes==15 && !body.counts().strings);
    std::map<migration::Subject,AppearanceData> actors;
    auto& male=actors[{20,false}];
    male.overlays=true;
    male.transforms.push_back({"Hip",false,{{"A",{{40,-1,6,std::string{"Back"}}}},{"B",{}}}});
    male.overrides.push_back({"Arm",{{9,0,6,std::string{"path"}}}});
    auto& female=actors[{20,true}];
    female.overlays=true;
    female.transforms.push_back({"Hand",true,{}});
    female.skin.push_back({2,false,{{3,-1,4,1.5F}}});
    auto& second=actors[{21,true}];
    second.overlays=false;
    second.gear.push_back({"Blade","","Edge",true,false,{{5,-1,2,std::int32_t{42}}}});
    second.custom={{"Nose",1.0F}};
    second.sculpt["Head"]={};
    second.faceTextures.emplace(1,"t.dds");
    auto totals=inspect(actors,Section::transforms);
    check(totals.actors==1 && totals.nodes==2 && totals.keys==2);
    auto names=inspect(actors,Section::strings);
    check(names.strings==12 && names.stringBytes==42);
    Report log;
    check(inspect(actors,Section::overlays,&log).overlays==1 && log.lines.size()==1);
    log.transforms(male);
    inspect(actors,Section::overrides,&log);
    auto includes=[&](std::string_view key) {
        return std::ranges::any_of(log.lines,[&](const auto& line){return line.find(key)!=line.npos;});
    };
    check(includes("3P Hip") && includes("'B' with 0") && includes("Back") &&
        includes("Skin 00000002") && includes("Weapon 'Blade'") && includes("path"));

    dyes::Store items({});
    const dyes::Identity selection{20,95,3};
    auto rank=items.find(selection,true);
    auto next=items.find({20,95,4},true);
    check(rank && next>rank);
    items.SetItemTextureLayerTexture(rank,1,0,"texture.dds");
    items.SetItemTextureLayerType(rank,1,0,0);
    items.SetItemTextureLayerColor(rank,1,0,0xF0000112);
    items.SetItemTextureLayerBlendMode(rank,1,0,"multiply");
    items.SetItemData(rank,"note","private marker");
    auto firstItem=items.nextItem(0);
    check(firstItem && firstItem->first==rank && items.nextItem(rank)->first==next && !items.nextItem(next));
    check(items.inventoryItem(selection,next)==firstItem && !items.inventoryItem({20,95,7},rank));
    log.item(rank,firstItem->second);
    check(includes("texture.dds") && includes("Color F0000112") && includes("Type 0") &&
        includes("multiply") && !includes("private marker"));
    log.line("{}",std::string("one\ntwo"));
    check(includes("one two") && !includes("\n") && !log.truncated);
    log.line("{}",std::string(Report::maxBytes+1,'a'));
    check(log.truncated && log.bytes<Report::maxBytes);
    log={};
    for (std::size_t i=0;i<=Report::maxRows;++i) log.line("{}",i);
    check(log.truncated && log.lines.size()==Report::maxRows);
}
}  // namespace

int main()
{
    ICommandInterface* api = &service;
    if (api->GetVersion() || api->RegisterCommand(nullptr,"",first) ||
        api->RegisterCommand("","",first) || api->RegisterCommand("HELP","",nullptr) ||
        api->RegisterCommand("two words","",first)) return 1;
    if (!api->RegisterCommand("Echo","echo",first) || api->RegisterCommand("ECHO","duplicate",first) ||
        !api->RegisterCommand("echo","bad",bad)) return 2;
    if (service.execute("echo",&player,"Test 1") || order != "1E") return 3;
    order.clear();
    if (!api->RegisterCommand("Echo","last",last) || !service.execute("EcHo",&player,"Test 1") || order != "1ES") return 4;
    api->Revert();
    order.clear();
    if (service.execute("echo",nullptr,nullptr) || order != "1ESL" || service.execute("unknown",nullptr,"")) return 5;
    if (service.help().size() != 5 || !service.execute("new",&player,"Test 1")) return 6;
    reports();
    std::cout << "Command compatibility passed\n";
    return 0;
}
