// SPDX-License-Identifier: GPL-3.0-or-later
#include "orm/PresetRepair.h"
#include "orm/Characters.h"
#include "orm/Materials.h"
#include "orm/MenuData.h"
#include "orm/OverlayStyle.h"

#include <algorithm>
#include <set>
#include <stdexcept>

namespace orm::selection {

void Review::note(std::string message)
{
    if (issues.size()>=32 || std::ranges::find(issues,message)!=issues.end()) return;
    if (issues.size()==31) message="More issues omitted. Check a smaller selection.";
    issues.push_back(std::move(message));
}

Review review(Preset& incoming,std::uint32_t mask,bool repair,
    const Available& loaded,const Available& texture)
{
    if (!mask || (mask&~std::uint32_t{all})) throw std::invalid_argument("Choose at least one preset group");
    Review report;
    std::set<std::string> checked;
    const auto missing=[&](std::string_view name) {
        if (name.empty()) return false;
        if (checked.size()>=4096) throw std::invalid_argument("Too many preset dependencies");
        if (!checked.insert(lower(name)).second) return false;
        if (loaded(name)) return false;
        report.note("Missing plugin: "+std::string(name));
        return true;
    };
    for (const auto& name:incoming.modNames) missing(name);
    for (const auto& [index,name]:incoming.mods) missing(name);
    for (const auto& part:incoming.parts) missing(formKey(part,incoming).plugin);
    if (!incoming.headTexture.empty()) {
        const auto key=formKey({0,0,incoming.headTexture},incoming);
        missing(key.plugin);
        if ((mask&skin) && !key.plugin.empty() && !loaded(key.plugin)) {
            report.note("Skin: keep current head texture");
            if (repair) incoming.headTexture.clear();
            else report.allowed=false;
        }
    }

    if ((mask&body) && !incoming.extra.body.empty()) {
        // Reject an unavailable owner during review, before the engine
        // filters it from a supposedly successful body-only import.
        const auto active=[&](std::string_view name) {
            if (loaded(name)) return true;
            report.note("Body owner unavailable: "+std::string(name));
            return false;
        };
        if (repair) characters::prepareBody(incoming,active);
        else {
            Preset check;
            check.extra.body=incoming.extra.body;
            check.bodyRegistrationOrder=incoming.bodyRegistrationOrder;
            if (characters::prepareBody(check,active)) report.allowed=false;
        }
    }
    const auto relative=[](std::string_view path) {
        auto key=lower(path);
        std::ranges::replace(key,'/','\\');
        if (key.starts_with("textures\\")) key.erase(0,9);
        return key;
    };
    std::map<std::string,bool> images;
    const auto unavailable=[&](std::string_view path,std::string_view group) {
        if (path.empty()) return false;
        if (!menu::texture(path)) throw std::invalid_argument("Invalid cosmetic texture path");
        const auto key=relative(path);
        if (key==relative(materials::originalBlank) || key==relative(materials::emptyOverlay))
            return false;
        const auto [it,fresh]=images.try_emplace(key,false);
        if (fresh) {
            if (images.size()>128) throw std::invalid_argument("Too many textures. Select fewer groups.");
            it->second=texture(key);
        }
        if (it->second) return false;
        report.note(std::string(group)+" unavailable: "+std::string(path));
        if (!repair) report.allowed=false;
        return repair;
    };
    // A missing diffuse must not apply the tint/opacity of that tattoo
    // to the player's existing slot. Skip its entire material row.
    const auto broken=[&](const Properties& row,std::string_view group) {
        for (const auto& prop:row) {
            if (prop.key!=9) continue;
            const auto* path=std::get_if<std::string>(&prop.data);
            if (path && unavailable(*path,group)) return true;
        }
        return false;
    };
    auto& data=incoming.extra;
    if (mask&overlays) {
        std::set<materials::Overlay> unavailableSlots;
        for (const auto& row:data.overrides) {
            const auto slot=materials::overlay(row.node);
            if (slot && broken(row.values,"Tattoo")) unavailableSlots.insert(*slot);
        }
        const auto removed=std::erase_if(data.overrides,[&](const auto& row){
            const auto slot=materials::overlay(row.node);
            return slot && unavailableSlots.contains(*slot);
        });
        if (removed && std::ranges::none_of(data.overrides,[](const auto& row){
            return materials::overlay(row.node).has_value();
        })) data.overlays.reset();
    }
    if (mask&skin) {
        std::set<std::pair<bool,std::uint32_t>> unavailableSlots;
        for (const auto& row:data.skin) {
            if (broken(row.values,"Skin")) unavailableSlots.emplace(row.firstPerson,row.slotMask);
        }
        std::erase_if(data.skin,[&](const auto& row){
            return unavailableSlots.contains({row.firstPerson,row.slotMask});
        });
        std::erase_if(data.faceTextures,[&](const auto& item){return unavailable(item.second,"Face texture");});
    }
    if (mask&tints) {
        std::erase_if(incoming.tints,[&](const auto& row){
            return (row.color>>24) && unavailable(row.texture,"Makeup");
        });
    }
    return report;
}

} // namespace orm::selection
