// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "orm/SkeletonFile.h"

#include <chrono>
#include <compare>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <string_view>

namespace orm::skeleton {

// A cold worker cannot call the game's resource, setting or form APIs.
// Request the missing base model once. Subsequent reads can borrow the
// immutable table until its owner evicts it or the scene changes.
class RigRequests {
public:
    enum class Read { worker, main };
    using Clock=std::chrono::steady_clock;
    struct Key {
        std::uint32_t reference{};
        bool first{},female{};
        auto operator<=>(const Key&) const=default;
    };
    struct Ticket {
        Key key;
        std::uint64_t world{},serial{};
        explicit operator bool() const {return serial!=0;}
    };
    struct Result {
        std::shared_ptr<const Rig> rig;
        Ticket pending;
        std::shared_ptr<const RigList> view{};
    };
    static constexpr std::size_t capacity=64;
    static constexpr std::size_t maxPending=8;

    // Scene publications and one-off base queries share a single lock.
    // A main-thread observation of a changed model must also take effect
    // for the next worker, including during an in-flight extension read.
    Ticket beginView(Key key,std::uint64_t world,std::uintptr_t scene,std::string model)
    {
        if (!key.reference) return {};
        std::scoped_lock guard(lock_);
        if (!advance(world)) return {};
        const Key other{key.reference,key.first,!key.female};
        views_.erase(other);
        entries_.erase(other);
        entries_.erase(key);
        views_.erase(key);
        if (!scene) return {};
        Ticket ticket{key,world,++serial_};
        views_.emplace(key,View{ticket.serial,scene,std::move(model),{}});
        return ticket;
    }

    bool publishView(Ticket ticket,std::uint64_t world,RigList tables)
    {
        auto value=std::make_shared<const RigList>(std::move(tables));
        std::scoped_lock guard(lock_);
        if (!ticket || world_!=world || ticket.world!=world) return false;
        auto it=views_.find(ticket.key);
        if (it==views_.end() || it->second.serial!=ticket.serial || it->second.tables) return false;
        entries_.erase(ticket.key);
        it->second.tables=std::move(value);
        return true;
    }

    bool published(Ticket ticket,std::uint64_t world) const
    {
        std::scoped_lock guard(lock_);
        if (!ticket || world_!=world || ticket.world!=world) return false;
        auto it=views_.find(ticket.key);
        return it!=views_.end() && it->second.serial==ticket.serial && it->second.tables;
    }

    Result request(Key key,std::uint64_t world,Clock::time_point now=Clock::now(),Read read=Read::worker,
        std::uintptr_t scene=0,std::string_view model={})
    {
        if (!key.reference) return {};
        std::scoped_lock guard(lock_);
        if (!advance(world)) return {};
        if (auto found=views_.find(key);found!=views_.end()) {
            const auto& view=found->second;
            if (read==Read::worker || (view.scene==scene && view.model==model)) {
                if (view.tables || read==Read::worker) return {{},{},view.tables};
            } else views_.erase(found);
        }
        auto it=entries_.find(key);
        if (it!=entries_.end()) {
            // A synchronous main-thread read knows the current model. Retire
            // any stale result or earlier worker ticket before resolving it.
            if (read==Read::worker) {
                const auto& value=it->second;
                if (auto rig=value.rig.lock()) return {std::move(rig),{}};
                if (value.pending || now<value.retry) return {};
            }
            entries_.erase(it);
        }
        std::size_t pending{};
        auto oldest=entries_.end();
        for (auto i=entries_.begin();i!=entries_.end();++i) {
            if (i->second.pending) ++pending;
            else if (oldest==entries_.end() || i->second.serial<oldest->second.serial) oldest=i;
        }
        if (pending>=maxPending) return {};
        if (entries_.size()>=capacity) {
            if (oldest==entries_.end()) return {};
            entries_.erase(oldest);
        }
        Ticket ticket{key,world,++serial_};
        entries_.emplace(key,Entry{world,ticket.serial,true,{},{}});
        return {{},ticket};
    }

    bool current(Ticket ticket,std::uint64_t world) const
    {
        std::scoped_lock guard(lock_);
        return matches(ticket,world);
    }

    bool publish(Ticket ticket,std::uint64_t world,const std::shared_ptr<const Rig>& rig,
                 Clock::time_point now=Clock::now())
    {
        std::scoped_lock guard(lock_);
        if (!matches(ticket,world)) return false;
        auto& item=entries_.at(ticket.key);
        item.rig=rig;
        item.pending=false;
        item.retry=rig ? now : now+std::chrono::seconds(1);
        return true;
    }

    // Scheduling a task and executing the actual read can fail separately.
    // Either exception must free only the ticket that triggered it.
    template<class Action>
    void attempt(Ticket ticket,Action action)
    {
        try {action();}
        catch (...) {
            if (ticket) publish(ticket,ticket.world,{});
            throw;
        }
    }

    void forget(std::uint32_t reference)
    {
        std::scoped_lock guard(lock_);
        const auto remove=[&](auto& records) {
            auto i=records.lower_bound(Key{reference,false,false});
            while (i!=records.end() && i->first.reference==reference) i=records.erase(i);
        };
        remove(entries_);
        remove(views_);
    }

    void reset()
    {
        std::scoped_lock guard(lock_);
        entries_.clear();
        views_.clear();
    }

private:
    struct View {
        std::uint64_t serial{};
        std::uintptr_t scene{};
        std::string model;
        std::shared_ptr<const RigList> tables;
    };
    bool advance(std::uint64_t world)
    {
        if (world<world_) return false;
        if (world>world_) {
            views_.clear();
            entries_.clear();
            world_=world;
        }
        return true;
    }
    struct Entry {
        std::uint64_t world{},serial{};
        bool pending{};
        std::weak_ptr<const Rig> rig;
        Clock::time_point retry{};
    };
    bool matches(Ticket ticket,std::uint64_t world) const
    {
        if (!ticket || ticket.world!=world) return false;
        auto it=entries_.find(ticket.key);
        return it!=entries_.end() && it->second.pending && it->second.world==ticket.world &&
            it->second.serial==ticket.serial;
    }

    mutable std::mutex lock_;
    std::map<Key,Entry> entries_;
    std::map<Key,View> views_;
    std::uint64_t serial_{},world_{};
};

} // namespace orm::skeleton
