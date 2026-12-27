// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "orm/AttachmentRig.h"

namespace orm::attachments {

// GetUserData can climb the entire parent chain, past the scene node.
template<class Object>
bool boundedParents(const Object* node)
{
    for (unsigned depth=0; node && depth<256; ++depth) node=node->parent;
    return !node;
}

// Borrowed pointers for a synchronous scan. An attached part must match
// the requested view even if its slot still points to an old biped. An
// unparented skinned part needs a matching biped as evidence of ownership.
template<class Object>
struct EquipmentTree {
    Object *third{},*hands{};
    bool first{};
    Object* skeleton{};

    Object* scene() const {return first ? hands : third;}

    template<class Owned>
    bool valid(Owned owned) const
    {
        auto* view=scene();
        return view && (!first || third!=hands) && boundedParents(view) && owned(view) &&
            (!skeleton || skeleton==view ||
             (inView<Object>(third,hands,first,view,skeleton) && owned(skeleton)));
    }

    template<class Owned>
    bool accepts(Object* part,Owned owned,bool requireAttached=false) const
    {
        if (!part || part==third || part==hands || part==skeleton ||
            (requireAttached && !skeleton) || !valid(owned)) return false;
        if (part->parent) {
            if (!inView<Object>(third,hands,first,scene(),part)) return false;
        } else if (requireAttached || !skeleton) return false;
        return owned(part);
    }
};

} // namespace orm::attachments
