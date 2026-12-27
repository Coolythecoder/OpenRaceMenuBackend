#pragma once

#include "orm/Skeleton.h"

#include <memory>

namespace orm::skeleton {
struct Local {
    Vec3 position;
    std::array<float,9> rotation;
    float scale{1};
    bool operator==(const Local&) const=default;
};
// Keys are normalized node names. There are no game objects in a rig.
using Rig=std::map<std::string,Local,std::less<>>;
Rig readRig(std::string_view bytes);

// The base model precedes the resolved EXTN templates in declaration order.
// Lookups return a copy so a scene update can release its table immediately.
class RigList {
public:
    void add(std::shared_ptr<const Rig> rig)
    {
        if (rig && std::ranges::find(tables_,rig)==tables_.end()) tables_.push_back(std::move(rig));
    }
    std::optional<Local> find(std::string_view folded) const
    {
        for (const auto& table:tables_) {
            const auto it=table->find(folded);
            if (it!=table->end()) return it->second;
        }
        return {};
    }
private:
    std::vector<std::shared_ptr<const Rig>> tables_;
};
} // namespace orm::skeleton
