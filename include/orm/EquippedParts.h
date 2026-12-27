// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "orm/EquipmentTree.h"
#include <map>
#include <string_view>

namespace orm::dyes {

// A single, synchronous equipment scan. All pointers are borrowed. A biped
// can list a model in several slots or before its extra data is observable.
template<class Item,class Object,class Extra>
class EquippedParts {
public:
    using Branches=std::map<Object*,const char*>;
    struct Group {
        Branches branches;
        Extra* unique{};
        bool ambiguous{};
    };

    template<class Owned>
    void add(Item* item,Object* root,const char* model,Object* third,Object* hands,
             bool first,Object* skeleton,Owned owned)
    {
        const attachments::EquipmentTree<Object> view{third,hands,first,skeleton};
        if (!item || !view.accepts(root,owned)) return;
        auto [branch,inserted]=owners_.try_emplace(root,item);
        if (!inserted && branch->second!=item) {
            // Never assign one shape to two different items in the same pass.
            if (auto* old=branch->second) {
                groups_.at(old).branches.erase(root);
                branch->second=nullptr;
            }
            return;
        }
        auto [it,fresh]=groups_[item].branches.try_emplace(root,model);
        if (!fresh && model && it->second && std::string_view(it->second)!=model)
            it->second=nullptr; // Embedded masks only for conflicting model paths.
    }

    void worn(Item* item,Extra* instance)
    {
        auto it=groups_.find(item);
        if (!instance || it==groups_.end()) return;
        auto& group=it->second;
        if (group.ambiguous || group.unique==instance) return;
        if (!group.unique) group.unique=instance;
        else {
            group.unique=nullptr;
            group.ambiguous=true;
        }
    }
    const auto& groups() const {return groups_;}
    const Branches* branches(Item* item) const
    {
        auto it=groups_.find(item);
        return it!=groups_.end() && !it->second.branches.empty() ? &it->second.branches : nullptr;
    }
private:
    std::map<Object*,Item*> owners_;
    std::map<Item*,Group> groups_;
};

} // namespace orm::dyes
