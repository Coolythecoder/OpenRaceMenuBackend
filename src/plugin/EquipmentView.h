// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "orm/SceneBranch.h"
#include <RE/Skyrim.h>

namespace orm::plugin {

inline bool localObject(const RE::TESObjectREFR* ref,const RE::NiAVObject* object)
{
    if (!ref || !object || !attachments::boundedParents(object)) return false;
    auto* owner=object->GetUserData();
    return !owner || !owner->IsActor() || owner==ref;
}

// One game-thread scan. Reacquire after any external callback. Keep the
// biped alive while enumerating its current slots, never bufferedObjects.
class EquipmentView {
public:
    using Object=RE::NiAVObject;
    using Tree=attachments::EquipmentTree<Object>;

    EquipmentView(RE::Actor& actor,bool first) : actor_(actor)
    {
        if (actor.IsDeleted() || (first && !actor.IsPlayerRef())) return;
        const auto& current=actor.GetBiped(first);
        if (!current || (first && current.get()==actor.GetBiped(false).get())) return;
        if (current->actorRef && current->actorRef.get().get()!=&actor) return;
        tree_={actor.Get3D(false),actor.IsPlayerRef() ? actor.Get3D(true) : nullptr,first,current->root};
        if (tree_.valid([&](auto* node){return localObject(&actor_,node);})) biped_=current;
    }

    explicit operator bool() const {return static_cast<bool>(biped_);}
    const RE::BipedAnim* operator->() const {return biped_.get();}
    const Tree& tree() const {return tree_;}

    bool usable(const RE::BIPOBJECT& slot) const
    {
        if (!biped_ || !slot.partClone || (slot.item && slot.item->IsDeleted())) return false;
        return !slot.addon || !slot.item || !slot.item->Is(RE::FormType::Armor) || !slot.addon->IsDeleted();
    }

    bool accepts(const RE::BIPOBJECT& slot,bool requireAttached=false) const
    {
        return usable(slot) && tree_.accepts(slot.partClone.get(),[&](auto* node){return localObject(&actor_,node);},requireAttached);
    }

    // A detached skinned container is only current while this exact part
    // remains listed. Used for deferred writes and renderer readback.
    bool containsDetached(const Object* object) const
    {
        if (!biped_ || !tree_.skeleton || !object) return false;
        for (const auto& slot:biped_->objects) {
            auto* part=slot.partClone.get();
            if (part && !part->parent && attachments::descendsFrom<Object>(part,object) &&
                accepts(slot)) return true;
        }
        return false;
    }

private:
    RE::Actor& actor_;
    Tree tree_;
    RE::BSTSmartPointer<RE::BipedAnim> biped_;
};

using SceneBranch=attachments::SceneBranch<RE::NiAVObject>;

// Inspect even conflicting slots by pointer identity. An obsolete slot
// must not make a worn branch look like an independent client preview.
inline SceneBranch locateBranch(RE::TESObjectREFR& owner,bool first,RE::NiAVObject* root,bool deferred,
                                RE::TESObjectARMO* armor=nullptr,RE::TESObjectARMA* addon=nullptr)
{
    auto* actor=owner.As<RE::Actor>();
    auto* third=actor || !first ? owner.Get3D(false) : nullptr;
    auto* hands=(actor ? actor->IsPlayerRef() : first) ? owner.Get3D(true) : nullptr;
    SceneBranch scope(third,hands,first,root,deferred);
    if (!actor) return scope;
    for (bool armView:{false,true}) {
        if (armView && !actor->IsPlayerRef()) break;
        const auto& slots=actor->GetBiped(armView);
        if (!slots || (armView && slots.get()==actor->GetBiped(false).get())) continue;
        EquipmentView current(*actor,armView);
        for (const auto& slot:slots->objects)
            scope.slot(armView,slot.partClone.get(),slots->root,slot.item,slot.addon,[&] {
                return (!armor || armor==slot.item) && (!addon || addon==slot.addon) &&
                    current.accepts(slot);
            });
    }
    return scope;
}

} // namespace orm::plugin
