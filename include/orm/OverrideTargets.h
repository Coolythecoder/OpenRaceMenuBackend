// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "orm/Materials.h"
#include "orm/Text.h"

namespace orm::materials {

enum class SkinQuery { worn, stored, live };

// A live read or write addresses all skin geometries on the selected
// garment. A stored set also filters the addon's slot mask. An explicit
// ApplySkinOverrides call instead requires both forms to cover all bits.
inline bool skinBranch(SkinQuery query,bool selected,std::uint32_t armor,
                       std::uint32_t addon,std::uint32_t mask)
{
    if (query==SkinQuery::live) return selected;
    if (query==SkinQuery::stored) return selected && (addon&mask);
    return (armor&addon&mask)!=0;
}
inline bool coversSkin(std::uint32_t armor,std::uint32_t addon,std::uint32_t mask)
{
    return mask && (armor&addon&mask)==mask;
}

// Direct writes use the same exact object lookup as live reads. A group
// node does not pass its properties on to all of its descendants.
template<class Object>
auto directShape(Object* root,const std::string& name) -> decltype(root->AsGeometry())
{
    auto* object=root && !name.empty() ? root->GetObjectByName(name.c_str()) : root;
    return object ? object->AsGeometry() : nullptr;
}

// Applying to a supplied object visits every geometry, including repeated
// names. Armor uses the empty key for a branch with exactly one shape.
template<class Shapes,class Apply>
void applyShapes(Kind kind,const Shapes& shapes,const NodeProperties& stored,Apply apply,bool refresh=false)
{
    if (stored.empty()) return;
    // A full refresh also replays named Set*Properties registrations.
    const bool single=(kind==Kind::armor || kind==Kind::weapon) && shapes.size()==1 &&
        (!refresh || stored.contains(""));
    for (auto* shape:shapes) {
        const auto name=single || shape->name.empty() ? std::string{} : lower(shape->name.c_str());
        if (auto row=stored.find(name);row!=stored.end()) apply(shape,row->second);
    }
}

} // namespace orm::materials
