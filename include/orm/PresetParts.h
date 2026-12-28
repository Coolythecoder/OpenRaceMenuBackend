// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "orm/Face.h"
#include "orm/HeadParts.h"
#include "orm/Preset.h"

namespace orm::face {

enum class PresetUse { strict, browser };

// A saved type is the ordinal in the old NPC array, not a head-part category.
// If a dependency is absent, only a resolved primary face can establish that
// the missing parts are cosmetic. Never infer a face or Sculpt host from the
// player's current head, which may change between preview and confirmation.
template<class Part,class Host>
bool replaceWholeHead(const Preset& preset,std::span<Part* const> parts,bool missingTexture,
    PresetUse use,Host host)
{
    const bool full=parts.size()==preset.parts.size();
    if (full && !missingTexture) return true;
    if (use!=PresetUse::browser || preset.parts.size()>maxHeadParts ||
        std::ranges::count_if(parts,[](Part* p){return p->type.underlying()==faceType;})!=1)
        throw std::invalid_argument("Missing preset dependency without a unique primary face");
    if (!preset.extra.sculpt.empty()) {
        std::set<std::string> supplied;
        for (auto* part:parts) {
            const auto key=pathKey(host(*part));
            if (!key.empty()) supplied.insert(key);
        }
        for (const auto& [name,sculpt]:preset.extra.sculpt) {
            if (!sculpt.offsets.empty() && !supplied.contains(pathKey(name)))
                throw std::invalid_argument("Missing preset dependency for Sculpt host "+name);
        }
    }
    // A patch must not prune existing slots or fill them with race defaults.
    return full;
}

}  // namespace orm::face
