#include "orm/HeadFiles.h"
#include "orm/MenuData.h"
#include "orm/PresetFiles.h"
#include "DyePanel.h"
#include "MovieValue.h"
#include "orm/PresetRefresh.h"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <iostream>
#include <stdexcept>

int main()
try {
    using Json=nlohmann::json;
    const auto request=Json::parse(std::cin);
    const auto method=request.at("method").get<std::string>();
    const auto& args=request.at("args");
    const auto root=std::filesystem::current_path();
    Json result=Json::array();
    if (method=="GetExternalFiles") {
        const auto filters=args.at(1).get<std::vector<std::string>>();
        std::vector<std::string_view> patterns(filters.begin(),filters.end());
        for (const auto& item:orm::listPresetFiles(root,args.at(0).get<std::string>(),patterns)) {
            result.push_back({{"path",item.path},{"name",item.name},{"directory",item.directory},{"size",item.size}});
        }
    } else if (method=="presetTimer") {
        using namespace orm::menu;
        using orm::testing::Value;
        PresetOwner owner{{7,1ULL<<54},7,0x13746,1};
        Value sync{args.at(0)};
        const auto mode=args.at(1).get<std::string>();
        if (mode!="foreign") sync.data["data"][presetStamp]=owner.stamp();
        if (mode=="replace" || mode=="refuse") ++owner.epoch.revision;
        if (mode=="reload") ++owner.epoch.world;
        if (mode=="sex") owner.sex=0;
        if (mode=="race") ++owner.race;
        if (mode=="refuse") sync.data["reject"]="data";
        const auto outcome=retirePreset(sync,owner,[](Value& value) {
            value.data={{"tints",Json::array()}};
            return true;
        });
        result={{"sync",sync.data},{"retired",outcome==SyncResult::retired},
                {"refused",outcome==SyncResult::refused}};
    } else if (method=="dyePanel") {
        result=dyePanel(args);
    } else if (method=="ImportHead") {
        const auto bytes=orm::readHeadFile(root,args.at(0).get<std::string>());
        if (bytes) {
            for (const auto& [index,mesh]:orm::head::readImport(*bytes))
                result.push_back({{"name",mesh.name},{"gIndex",index},{"vertices",mesh.points.size()}});
        }
    } else if (method=="basePaints") {
        orm::menu::Warpaints catalog;
        orm::menu::Warpaints::Files files;
        const auto existing=args.at(0).get<std::set<std::string>>();
        catalog.supplement(files,args.at(1).get<bool>(),[&](const auto& path) {
            return existing.contains(orm::lower(path));
        });
        result=catalog.rows;
    } else if (method=="warpaints") {
        orm::menu::Warpaints catalog;
        for (const auto& item:args) catalog.add(item.get<std::string>());
        result=catalog.rows;
    } else if (method=="warpaintDelta") {
        orm::menu::WarpaintDelivery delivery;
        for (const auto& batch:args.at(0)) {
            const auto rows=batch.get<std::vector<std::string>>();
            delivery.accepted(rows);
        }
        auto next=args.at(1).get<std::vector<std::string>>();
        delivery.filter(next);
        result=next;
    } else if (method=="hair") {
        orm::menu::HairReadback session;
        for (const auto& event:args) {
            const auto name=event.at(0).get<std::string>();
            if (name=="RSM_Initialized" || name=="RSM_Reinitialized")
                session.published(name=="RSM_Initialized",true);
            else if (name=="RSM_SliderChange" && event.at(1)=="ChangeHairColorPreset")
                result.push_back(session.changesPalette(event.at(2).get<float>()));
            else throw std::invalid_argument("Unexpected menu event");
        }
    } else throw std::invalid_argument("Unknown menu test command");
    std::cout<<result.dump(-1,' ',true)<<'\n';
    return 0;
} catch (const std::exception& ex) {
    std::cerr<<ex.what()<<'\n';
    return 1;
}
