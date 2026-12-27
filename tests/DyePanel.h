// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "orm/InventoryLookup.h"
#include <nlohmann/json.hpp>
#include <stdexcept>

// Replay the menu calls against the production palette, selection and
// item store. The simulated inventory contains two copies of one armor.
inline nlohmann::json dyePanel(const nlohmann::json& calls)
{
    using namespace orm::dyes;
    using Json=nlohmann::json;
    using Query=IItemDataInterface::Identifier;
    const auto require=[](bool ok) {if (!ok) throw std::runtime_error("Unexpected dye menu call");};
    auto* actor=reinterpret_cast<RE::TESObjectREFR*>(std::uintptr_t{20});
    const Identity assigned{20,7,23},other{20,7,24};
    Store items({[&](auto* ref,Query& query,bool create) {
        require(ref==actor && !create && query.type==Query::kTypeRank);
        auto stored=items.snapshot(query.rankId);
        return stored ? stored->id : Identity{};
    },{}});
    items.setDye(300,0xff123456);
    items.setDye(301,0);
    const std::array<ID,2> effects{300,301};
    Palette palette;
    palette.colors={{0,0xff424242},{1,0xff202020}};
    palette.slots={{0,4},{1,1}};
    palette.channels={{0,0},{4,0},{1,1}};
    const auto pair=items.find(other,true);
    require(items.setColors(pair,other,{{{4,0},0xff112233}}));
    const auto before=items.snapshot(pair);
    const Selection original{{0,7,0},0,4,0,true};
    MenuTicket ticket{20,1,10,original};
    auto live=original;
    Json row{{"name","Worn copy"},{"ormSelection",88},{"type",int(Query::kTypeSlot)},{"slotMask",4},
        {"owner",0},{"uid",0},{"rankId",0},{"weaponSlot",0},{"formId",7}};
    for (auto [base,color]:palette.menuLayers(true,nullptr)) {
        row["base"].push_back(base);
        row["colors"].push_back(color);
    }
    Json result{{"items",Json::array({row})},{"supplies",Json::array({Json{{"name","Potion"},
        {"count",3},{"formId",45},{"colors",items.supply(45,effects)}}})},{"steps",Json::array()}};
    for (const auto& call:calls) {
        const auto& args=call.at(1);
        const auto& item=args.at(1);
        require(item.at("ormSelection")==88 && item.at("type")==int(Query::kTypeSlot) &&
            ticket.current(args.at(0).get<ID>(),1,item.at("formId").get<ID>()) && ticket.accepts(10,live));
        const auto read=[](const Json& value)->std::optional<ID> {
            if (value.is_null()) return {};
            return static_cast<ID>(value.get<std::int64_t>());
        };
        std::map<Index,std::optional<ID>> incoming;
        if (call.at(0)=="SetItemDyeColor") {
            require(args.size()==4);
            incoming.emplace(args.at(2).get<Index>(),read(args.at(3)));
        } else {
            require(call.at(0)=="SetItemDyeColors" && args.size()==3 && args.at(2).is_array());
            Index i{};
            for (const auto& color:args.at(2)) incoming.emplace(i++,read(color));
        }
        const auto changes=palette.changes(incoming);
        require(!changes.empty());
        if (!live.rank) {
            live.item=assigned;
            live.rank=items.find(assigned,true);
        }
        require(items.setInventoryColors(actor,live.rank,live.item,changes));
        require(ticket.remember(10,live) && !ticket.accepts(10,{other,pair,4,0,true}));
        const auto current=items.snapshot(live.rank);
        require(current && items.snapshot(pair)==before);
        const auto dynamic=palette.menuLayers(true,&current->layers);
        const auto classic=palette.menuLayers(false,&current->layers);
        require(dynamic.size()==2 && classic.size()==15);
        result["steps"].push_back({dynamic[0].second,dynamic[1].second,classic[0].second,current->layers.size()});
    }
    return result;
}
