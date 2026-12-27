// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace orm::skeleton {

// The caller holds the moved object for the entire lease. Keep its original
// parent alive, but never use that reference alone as permission to attach.
// Game and equipment nodes may have been replaced, removed or transferred.
template<class Scene>
class DestinationLease {
public:
    using Node=typename Scene::Node;
    using Object=typename Scene::Object;
    using Pointer=typename Scene::Pointer;

    bool owns(Object* object) const {return scopeOf(object)!=nullptr;}

    bool change(Object* object,Object* root,Node* target)
    {
        if (!object || !root || !under(object,root)) return false;
        if (identity(root)!=scope_ || (original_ && identity(object->parent)!=applied_)) {
            forget();
            scope_=identity(root);
        }
        if (!target) {
            if (!original_) return true;
            const bool restored=restore(object);
            forget();
            return restored;
        }
        if (object==root || !object->parent) return false;
        if (object->parent==target) return true;

        // Finish allocating before detaching anything. Consecutive destination
        // edits share a single original parent, even if a later move fails.
        if (!original_) {
            auto from=Scene::retain(object->parent);
            auto path=capture(object->parent,root);
            if (!move(object,target,root)) return false;
            original_=std::move(from);
            path_=std::move(path);
        } else if (!move(object,target,root)) {
            return false;
        }
        applied_=identity(target);
        return true;
    }

    bool restore(Object* object) const
    {
        if (!original_ || !object || identity(object->parent)!=applied_) return true;
        auto* root=scopeOf(object);
        if (!root) return false;
        auto* from=original_.get();
        if (!under(from,root)) from=resolve(root);
        return from && move(object,from,root);
    }

private:
    // These two addresses are comparison tokens only. Find the scope via the
    // current parent chain, never by dereferencing a recorded address.
    std::uintptr_t scope_{},applied_{};
    Pointer original_;
    std::vector<std::string> path_;
    static constexpr unsigned depthLimit=256;

    static std::uintptr_t identity(Object* node) {return reinterpret_cast<std::uintptr_t>(node);}
    void forget()
    {
        original_.reset();
        applied_=0;
        path_.clear();
    }
    Object* scopeOf(Object* object) const
    {
        for (unsigned i=0;object && i<=depthLimit;++i,object=object->parent)
            if (identity(object)==scope_) return object;
        return nullptr;
    }
    static bool under(Object* node,Object* root)
    {
        for (unsigned i=0;node && i<=depthLimit;++i,node=node->parent)
            if (node==root) return true;
        return false;
    }
    static Node* unique(Node* parent,std::string_view name)
    {
        if (!parent) return nullptr;
        Node* match{};
        for (const auto& child:parent->children) {
            if (!child || std::string_view(child->name)!=name) continue;
            if (match || child->parent!=parent) return nullptr;
            match=Scene::asNode(child.get());
            if (!match) return nullptr;
        }
        return match;
    }
    // Only an unambiguous sequence of direct children can identify a
    // replacement. A global search by bone name can pick the other hand,
    // an equipment clone or another skeleton under the same scene root.
    static std::vector<std::string> capture(Node* node,Object* root)
    {
        std::vector<std::string> path;
        std::size_t available=4096;
        for (;node && node!=root;node=node->parent) {
            const std::string_view name=node->name;
            if (path.size()>=depthLimit || name.empty() || name.size()>available ||
                unique(node->parent,name)!=node) return {};
            available-=name.size();
            path.emplace_back(name);
        }
        return path;
    }
    Node* resolve(Object* root) const
    {
        if (path_.empty()) return nullptr;
        auto* node=Scene::asNode(root);
        for (auto i=path_.rbegin();node && i!=path_.rend();++i) node=unique(node,*i);
        return node;
    }
    static bool valid(Object* object,Node* to,Object* root)
    {
        Object* p=to;
        for (unsigned depth=0;p && p!=root;++depth,p=p->parent)
            if (p==object || depth>=depthLimit-1) return false;
        return p && object!=root;
    }
    static bool move(Object* object,Node* to,Object* root)
    {
        if (!object->parent || !valid(object,to,root)) return false;
        if (object->parent==to) return true;
        auto from=Scene::retain(object->parent);
        auto target=Scene::retain(to);
        Scene::detach(from.get(),object);
        if (!object->parent && valid(object,target.get(),root)) Scene::attach(target.get(),object);
        // If either operation was intercepted, leave any intervening parent
        // alone. A refused attach must not strand a previously visible node.
        if (!object->parent && valid(object,from.get(),root)) Scene::attach(from.get(),object);
        return object->parent==to && under(to,root);
    }
};
} // namespace orm::skeleton
