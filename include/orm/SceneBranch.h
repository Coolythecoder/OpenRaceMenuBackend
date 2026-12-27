// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "orm/EquipmentTree.h"

namespace orm::attachments {

// The native API also accepts a caller-owned preview. A queued request
// needs positive evidence that the supplied object is still live.
template<class Object>
class SceneBranch {
public:
    enum class State { invalid, preview, scene, equipment };
    SceneBranch(Object* third,Object* hands,bool first,Object* branch,bool deferred) :
        branch_(branch),scene_(first ? hands : third),first_(first),deferred_(deferred)
    {
        if (!branch || !boundedParents(branch)) return;
        if (inView<Object>(third,hands,first,scene_,branch)) state_=State::scene;
        else if (!descendsFrom(third,branch) && !descendsFrom(hands,branch))
            state_=State::preview;
    }

    // Match by containment rather than by name. The same geometry can
    // appear in several worn slots. Conflicting owners invalidate the pass.
    template<class Check>
    void slot(bool first,Object* part,Object* skeleton,const void* item,const void* addon,Check check)
    {
        if (state_==State::invalid || !part || !descendsFrom(part,branch_)) return;
        if (first!=first_ || !check() || (part_ &&
            (part_!=part || skeleton_!=skeleton || item_!=item || addon_!=addon))) {
            state_=State::invalid;
            return;
        }
        part_=part;
        skeleton_=skeleton;
        item_=item;
        addon_=addon;
        state_=State::equipment;
    }

    State state() const {return state_==State::preview && deferred_ ? State::invalid : state_;}
    explicit operator bool() const {return state()!=State::invalid;}
    Object* scene() const {return scene_;}
    Object* part() const {return part_;}
    Object* skeleton() const {return skeleton_;}
    bool operator==(const SceneBranch&) const=default;

private:
    Object *branch_{},*scene_{},*part_{},*skeleton_{};
    const void *item_{},*addon_{};
    bool first_{},deferred_{};
    State state_{State::invalid};
};

} // namespace orm::attachments
