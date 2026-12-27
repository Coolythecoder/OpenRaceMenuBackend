// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "orm/Materials.h"

namespace orm::overlays {

// The reset path chooses the first compatible addon for the complete mask.
// This differs from the intersection used to decide which slots to build.
template<class Addon,class Race,class Armor>
Addon* resetAddon(Race* race,Armor* armor,std::uint32_t mask)
{
    if (race && armor) for (auto* addon:armor->armorAddons) {
        if (addon && !addon->IsDeleted() && (addon->GetSlotMask().underlying()&mask)==mask &&
            addon->IsValidRace(race)) return addon;
    }
    return nullptr;
}

struct ResetSource {
    bool head{},firstPerson{};
    unsigned armorOrPart{},addonOrShader{};
    auto operator<=>(const ResetSource&) const = default;
};

inline std::optional<ResetSource> resetSource(const materials::Settings& config,
    std::optional<materials::Overlay> slot,bool named,bool head,bool firstPerson,
    unsigned first,unsigned second)
{
    if (named) return ResetSource{head,firstPerson,first,second};
    if (!slot || slot->region>=materials::masks.size() ||
        slot->index>=config.configured(slot->region,slot->spell)) return {};
    if (slot->region==3) return firstPerson ? std::nullopt : std::optional{ResetSource{true,false,first,second}};
    const auto mask=materials::masks[slot->region];
    return ResetSource{false,firstPerson,mask,mask};
}

// A client may adopt the mesh in its install callback or move it later.
// Never detach through a newly discovered parent.
template<class Node,class Shape,class Owned>
bool unlink(Node* parent,Shape* mesh,Owned owned)
{
    if (!parent || !mesh || mesh->parent!=parent || !owned(parent,mesh)) return false;
    parent->DetachChild(mesh);
    return !mesh->parent;
}

// The scene entry holds a strong reference to the original through this
// call. NiNode reports neither attach nor detach failure in its return type.
template<class Node,class Shape,class Owned>
bool link(Node* parent,Shape* mesh,Shape* prior,Owned owned)
{
    if (!parent || !mesh || mesh->parent || mesh==prior || !owned(parent,mesh)) return false;
    const bool replace=prior && prior->parent;
    if (replace && !unlink(parent,prior,owned)) return false;
    if (!mesh->parent && owned(parent,mesh)) parent->AttachChild(mesh,true);
    if (mesh->parent==parent) return true;
    if (replace && !prior->parent && owned(parent,prior)) parent->AttachChild(prior,true);
    return false;
}

} // namespace orm::overlays
