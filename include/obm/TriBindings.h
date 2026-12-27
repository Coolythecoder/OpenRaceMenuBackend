// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "obm/Core.h"

#include <optional>
#include <set>
#include <unordered_map>

namespace obm {

// Two exporters can leave competing declarations on the same shape. A
// missing resource cannot win. Resolve a pair of first/third person names
// only when the caller knows the view and the complete relative paths agree.
template<class Available>
std::string chooseTri(std::span<const std::string_view> names,std::optional<bool> first,Available available)
{
    if (names.empty() || names.size()>16) throw Error("Invalid BODYTRI declaration count");
    if (names.size()==1) return normalizeTriPath(names.front());
    std::set<std::string> candidates;
    for (auto name:names) candidates.insert(normalizeTriPath(name));
    if (candidates.size()>1)
        std::erase_if(candidates,[&](const auto& path){return !available(path);});
    if (candidates.size()==1) return *candidates.begin();
    if (candidates.size()==2 && first) {
        for (const auto& path:candidates) {
            auto alternate=path;
            alternate.insert(path.find_last_of('\\')+1,"1stperson");
            if (candidates.contains(alternate)) return *first ? alternate : path;
        }
    }
    throw Error(candidates.empty() ? "No accessible BODYTRI candidate" : "Conflicting BODYTRI declarations");
}

// One short-lived map per held scene traversal. Skyrim can join multiple
// meshes under one biped attachment. Never choose a file by traversal order.
template<class Node>
class TriBindings {
public:
    TriBindings()=default;
    TriBindings(const TriBindings&)=delete;
    TriBindings& operator=(const TriBindings&)=delete;

    template<class Available>
    void bind(const Node* object,std::span<const std::string_view> names,std::optional<bool> first,Available available)
    {
        const std::string* path{};
        try {
            auto value=chooseTri(names,first,available);
            path=&*paths_.insert(std::move(value)).first;
        } catch (const Error&) {
            // A malformed explicit tag blocks fallback into a sibling.
            isolate_=true;
            owners_[object]=nullptr;
            throw;
        }
        const auto [it,added]=owners_.emplace(object,path);
        if (!added && it->second!=path) {
            isolate_=true;
            it->second=nullptr;
            throw Error("Conflicting BODYTRI declarations on one object");
        }
    }
    std::size_t size() const {return paths_.size();}
    bool separated() const {return paths_.size()>1 || isolate_;}

    // Call after collecting all tags, in parent-before-child order. Pointers
    // are identities only. A parent outside the traversal cannot supply a tag.
    void inherit(const Node* object,const Node* parent)
    {
        if (!separated() || !parent || owners_.contains(object)) return;
        auto it=owners_.find(parent);
        if (it!=owners_.end() && it->second) {
            const auto* path=it->second;
            owners_.emplace(object,path);
        }
    }
    const std::string* resource(const Node* object) const
    {
        // Single-file NIFs can put BODYTRI on a sibling of a target.
        if (!separated() && paths_.size()==1) return &*paths_.begin();
        const auto it=owners_.find(object);
        return it==owners_.end() ? nullptr : it->second;
    }
private:
    std::set<std::string> paths_;
    std::unordered_map<const Node*,const std::string*> owners_;
    bool isolate_{};
};

} // namespace obm
