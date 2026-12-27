// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "orm/AppearanceData.h"
#include "orm/Dyes.h"

#include <algorithm>
#include <format>
#include <map>
#include <string>
#include <type_traits>
#include <vector>

namespace orm::console {

// Build an owned report under the relevant state lock. Only its caller
// touches the game console or log, after releasing all state locks.
struct Report {
    static constexpr std::size_t maxRows=4096,maxBytes=1024*1024;
    std::vector<std::string> lines;
    std::size_t bytes{};
    bool truncated{};

    template<class... Args>
    void line(std::format_string<Args...> format,Args&&... args)
    {
        if (truncated) return;
        if (lines.size()>=maxRows) {truncated=true;return;}
        auto text=std::format(format,std::forward<Args>(args)...);
        if (text.size()>maxBytes-bytes) {truncated=true;return;}
        for (auto& ch:text) if (static_cast<unsigned char>(ch)<32) ch=' ';
        bytes+=text.size();
        lines.push_back(std::move(text));
    }

    void properties(const Properties& props)
    {
        for (const auto& prop:props) {
            if (truncated) return;
            std::visit([&](const auto& value) {
                if constexpr (std::is_same_v<std::decay_t<decltype(value)>,std::monostate>)
                    line("  Property {}[{}] type {} without a value",prop.key,prop.index,prop.type);
                else line("  Property {}[{}] type {} = {}",prop.key,prop.index,prop.type,value);
            },prop.data);
        }
    }
    void transforms(const AppearanceData& data)
    {
        for (const auto& node:data.transforms) {
            if (truncated) return;
            line("{}P {} with {} keys",node.firstPerson?1:3,node.node,node.keys.size());
            for (const auto& key:node.keys.registrationOrder()) {
                if (truncated) return;
                const auto& props=node.keys.at(key);
                line(" Key '{}' with {} properties",key,props.size());
                properties(props);
            }
        }
    }
    void overrides(std::uint32_t id,bool female,const AppearanceData& data)
    {
        if (data.overrides.empty() && data.gear.empty() && data.skin.empty()) return;
        line("Reference {:08X} {}",id,female?"female":"male");
        for (const auto& row:data.overrides) {
            if (truncated) return;
            line(" Node '{}'",row.node);
            properties(row.values);
        }
        for (const auto& row:data.gear) {
            if (truncated) return;
            line(" {}P {} '{}' addon '{}' node '{}'",row.firstPerson?1:3,row.weapon?"Weapon":"Armor",
                 row.item,row.addon,row.node);
            properties(row.values);
        }
        for (const auto& row:data.skin) {
            if (truncated) return;
            line(" {}P Skin {:08X}",row.firstPerson?1:3,row.slotMask);
            properties(row.values);
        }
    }
    void item(dyes::ID rank,const dyes::Item& item)
    {
        line("Item UID {} rank {} owner {:08X} form {:08X}",item.id.uid,rank,item.id.owner,item.id.base);
        for (const auto& [index,layer]:item.layers) {
            if (truncated) return;
            line(" Tint {} channel {}",index.first,index.second);
            if (layer.color) line("  Color {:08X}",*layer.color);
            if (layer.type) line("  Type {}",*layer.type);
            if (layer.blend) line("  Blend {}",*layer.blend);
            if (layer.texture) line("  Texture {}",*layer.texture);
        }
        // User-defined item strings may contain unrelated private data.
        if (!item.values.empty()) line(" {} additional attributes",item.values.size());
    }
};

struct Counts {
    std::size_t actors{},nodes{},keys{},overlays{},strings{},stringBytes{};
};

enum class Section { transforms,overlays,strings,overrides };

// The appearance map is ordered by form ID then sex. An actor with both
// views or two matching overlay rows counts once. No scene data is needed.
template<class Subjects>
Counts inspect(const Subjects& appearances,Section section,Report* report=nullptr)
{
    Counts counts;
    std::uint32_t last{};
    const auto add=[&](const std::string& s) {
        if (!s.empty()) {++counts.strings;counts.stringBytes+=s.size();}
    };
    const auto properties=[&](const Properties& props) {
        for (const auto& p:props) if (auto* text=std::get_if<std::string>(&p.data)) add(*text);
    };
    for (const auto& [subject,data]:appearances) {
        if (report && report->truncated) break;
        if (!subject.id) continue;
        switch (section) {
        case Section::transforms:
            if (!data.transforms.empty()) {
                if (subject.id!=last) ++counts.actors;
                last=subject.id;
                counts.nodes+=data.transforms.size();
                for (const auto& row:data.transforms) counts.keys+=row.keys.size();
            }
            break;
        case Section::overlays:
            if (data.overlays.value_or(false) && subject.id!=last) {
                ++counts.overlays;
                last=subject.id;
                if (report) report->line("Reference {:08X} with overlays",subject.id);
            }
            break;
        case Section::overrides:
            if (report) report->overrides(subject.id,subject.female,data);
            break;
        case Section::strings:
            for (const auto& row:data.custom) add(row.first);
            for (const auto& row:data.sculpt) add(row.first);
            for (const auto& row:data.faceTextures) add(row.second);
            for (const auto& row:data.transforms) {
                add(row.node);
                for (const auto& [key,values]:row.keys) {add(key);properties(values);}
            }
            for (const auto& row:data.overrides) {add(row.node);properties(row.values);}
            for (const auto& row:data.skin) properties(row.values);
            for (const auto& row:data.gear) {add(row.item);add(row.addon);add(row.node);properties(row.values);}
            break;
        }
    }
    return counts;
}

} // namespace orm::console
