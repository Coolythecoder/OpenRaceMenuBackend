// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "orm/Text.h"

#include <new>
#include <set>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

namespace orm::skeleton {
using BindingNames=std::vector<std::string>;

struct BindingPlan {
    BindingNames names;
    BindingNames added;
};

// A BNDT may already belong to a skeleton or another provider. Remove only
// entries we appended, once each, and keep the spelling and order of the rest.
inline BindingPlan planBindings(const BindingNames& current,const BindingNames& added,
    std::span<const std::string> wanted)
{
    constexpr std::size_t limit=4096;
    if (current.size()>limit || added.size()>limit || wanted.size()>limit)
        throw std::length_error("Excessive BNDT names");
    std::set<std::string_view> ours(added.begin(),added.end());
    std::set<std::string,std::less<>> present;
    BindingPlan next;
    next.names.reserve(current.size());
    for (const auto& name:current) {
        if (name.empty() || name.size()>1024 || name.find('\0')!=name.npos)
            throw std::invalid_argument("Invalid BNDT name");
        if (ours.erase(name)) continue;
        next.names.push_back(name);
        present.insert(lower(name));
    }
    for (const auto& name:wanted) {
        if (name.empty() || name.size()>1024 || name.find('\0')!=name.npos)
            throw std::invalid_argument("Invalid equipment node name");
        if (!present.insert(lower(name)).second) continue;
        if (next.names.size()==limit) throw std::length_error("Excessive BNDT names");
        next.names.push_back(name);
        next.added.push_back(name);
    }
    return next;
}

// Store abstracts the scene's extra-data operations so ownership transitions
// can be exercised without a game process. The lease never mutates a shared
// data block, including one that became shared after its initial publication.
template<class Store>
class BindingLease {
    using Owner=typename Store::Owner;
    using Block=typename Store::Block;
    using Object=typename Store::Object;
public:
    bool changed() const
    {
        return owner_ && (!Store::matches(*owner_,block_.get()) ||
            !Store::matchesNames(*block_,published_));
    }

    void clear()
    {
        if (owner_ && !added_.empty() && Store::matches(*owner_,block_.get()))
            publish(*owner_,{});
        *this={};
    }

    void update(Object& owner,std::span<const std::string> wanted)
    {
        if (owner_ && owner_.get()!=&owner) clear();
        if (owner_ && !Store::matches(owner,block_.get())) *this={};
        if (wanted.empty()) {
            clear();
            return;
        }
        publish(owner,wanted);
    }

private:
    void publish(Object& owner,std::span<const std::string> wanted)
    {
        auto* existing=Store::find(owner);
        BindingNames current;
        if (existing && !Store::read(*existing,current))
            throw std::invalid_argument("Invalid BNDT block");
        auto next=planBindings(current,added_,wanted);
        const bool edited=!added_.empty() && (edited_ || current!=published_);
        // A private block has one owner and, after publication, our lease.
        // Resolve this before taking any additional references to the block.
        if (current!=next.names) {
            const bool inPlace=existing && Store::exclusive(*existing,block_ ? 2U : 1U);
            const bool restoring=next.added.empty() && !added_.empty() &&
                (!edited || (original_ && Store::matchesNames(*original_,next.names)));
            const bool remove=next.names.empty() && !original_ && !added_.empty();
            if (remove || (restoring && replaced_ && original_)) {
                Store::replace(owner,existing,remove ? nullptr : original_.get());
            } else {
                auto data=restoring && original_ && !replaced_ ? original_ : Store::create(next.names);
                if (!data) throw std::bad_alloc();
                if (inPlace) {
                    Store::swapValues(*existing,*data);
                    // Reuse the old array during restoration.
                    if (added_.empty()) original_=std::move(data);
                } else {
                    Block previous;
                    if (existing) previous=Store::retain(*existing);
                    Store::replace(owner,existing,data.get());
                    if (added_.empty()) original_=std::move(previous);
                    replaced_=true;
                }
            }
        }
        if (next.added.empty()) {
            original_.reset();
            replaced_=false;
        }
        if (!wanted.empty()) {
            auto* active=Store::find(owner);
            if (!active) throw std::runtime_error("Missing published BNDT");
            owner_=Store::retain(owner);
            block_=Store::retain(*active);
            published_=std::move(next.names);
            added_=std::move(next.added);
            edited_=!added_.empty() && edited;
        }
    }

    Owner owner_;
    Block block_,original_;
    BindingNames published_,added_;
    bool replaced_{},edited_{};
};
} // namespace orm::skeleton
