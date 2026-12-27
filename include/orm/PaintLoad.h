// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "orm/Dyes.h"
#include "orm/MenuData.h"
#include "orm/OverlayStyle.h"

namespace orm::materials {

// Limit the early player pass to actual saved images. A membership flag,
// an empty slot or an unrelated NiOverride registration is not a tattoo.
inline std::optional<Overlay> loadPaintSlot(const Settings& cfg,std::string_view node,const Properties& values)
{
    const auto slot=overlay(node);
    if (!slot || slot->index>=cfg.count(slot->region,slot->spell) || lower(node)!=lower(name(*slot))) return {};
    const auto* diffuse=get(values,9,0);
    const auto* path=diffuse ? std::get_if<std::string>(&diffuse->data) : nullptr;
    if (!path || path->empty() || !menu::texture(*path)) return {};
    const auto key=dyes::textureKey(*path);
    if (key==dyes::textureKey(originalBlank) || key==dyes::textureKey(emptyOverlay) ||
        key==dyes::textureKey(cfg.defaultTexture)) return {};
    if (const auto* prop=get(values,8)) {
        const auto* alpha=std::get_if<float>(&prop->data);
        if (!alpha || !std::isfinite(*alpha) || *alpha<=0) return {};
    }
    return slot;
}

struct PlayerLayers {
    bool face{};
    std::size_t paints{};
    explicit operator bool() const {return face || paints;}
};

inline PlayerLayers playerLayers(const Settings& cfg,const AppearanceData& data)
{
    PlayerLayers layers{!data.sculpt.empty() || !data.custom.empty()};
    if (cfg.enabled) for (const auto& row:data.overrides)
        if (loadPaintSlot(cfg,row.node,row.values)) ++layers.paints;
    return layers;
}

// Compare the live shader to the current node values, including temporary
// per-view edits. The cached request alone cannot detect a material reset.
inline bool matchesPaint(const Properties& expected,const std::optional<Property>& texture,
                         const std::optional<Property>& alpha)
{
    const auto* diffuse=get(expected,9,0);
    const auto* path=diffuse ? std::get_if<std::string>(&diffuse->data) : nullptr;
    const auto* live=texture && texture->key==9 && texture->index==0 ?
        std::get_if<std::string>(&texture->data) : nullptr;
    if (!path || path->empty() || !live || dyes::textureKey(*path)!=dyes::textureKey(*live)) return false;
    const auto* prop=get(expected,8);
    if (!prop) return true;
    const auto* value=std::get_if<float>(&prop->data);
    const auto* actual=alpha && alpha->key==8 ? std::get_if<float>(&alpha->data) : nullptr;
    return value && actual && std::abs(*actual-std::clamp(*value,0.F,1.F))<=1.e-4F;
}

struct PaintReport {
    struct View {unsigned requested{},surfaces{},matched{};};
    std::array<View,2> views{};
    bool deferred{},updated{};
    // A first-person skeleton often has hands without a torso or feet.
    // Check all eligible first-person surfaces, never invent missing skin.
    bool complete() const {
        return !deferred && views[0].matched==views[0].requested && views[1].matched==views[1].surfaces;
    }
};

} // namespace orm::materials
