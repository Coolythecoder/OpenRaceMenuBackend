// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "obm/Core.h"
#include <map>
#include <mutex>
#include <utility>

namespace obm {

// Callers on loading threads cannot inspect mesh or shader references.
// Mirror the IDs currently owned by the game thread. A form deletion
// requests one cleanup only for a resident actor. Reusing the ID invalidates
// a delayed cleanup and retires the previous actor before the next update.
class ActorResidency {
public:
    using Ticket=std::uint64_t;
    [[nodiscard]] bool begin(FormID id)
    {
        if (!id) return false;
        std::scoped_lock guard(lock_);
        return std::exchange(actors_[id],0)!=0;
    }
    [[nodiscard]] Ticket retiring(FormID id)
    {
        std::scoped_lock guard(lock_);
        auto it=actors_.find(id);
        if (it==actors_.end() || it->second) return 0;
        return it->second=++serial_;
    }
    [[nodiscard]] bool claim(FormID id,Ticket ticket)
    {
        std::scoped_lock guard(lock_);
        const auto it=actors_.find(id);
        if (!ticket || it==actors_.end() || it->second!=ticket) return false;
        actors_.erase(it);
        return true;
    }
    void drop(FormID id)
    {
        std::scoped_lock guard(lock_);
        actors_.erase(id);
    }
    void clear()
    {
        std::scoped_lock guard(lock_);
        actors_.clear();
    }
private:
    std::mutex lock_;
    std::map<FormID,Ticket> actors_;
    Ticket serial_{};
};

// Merge requests made by an equip event, BodyGen and explicit clients.
// Keep the cursor by value so removal and re-use cannot invalidate it.
class ActorWork {
public:
    struct Request {bool notify{},generate{};};
    using Batch=std::map<FormID,Request>;

    void queue(FormID id,bool notify,bool generate)
    {
        if (!id) return;
        std::scoped_lock guard(lock_);
        auto& slot=pending_[id];
        slot.notify|=notify;
        slot.generate|=generate;
    }
    void forget(FormID id)
    {
        std::scoped_lock guard(lock_);
        pending_.erase(id);
    }
    void clear()
    {
        Batch retired;
        std::scoped_lock guard(lock_);
        retired.swap(pending_);
        cursor_=0;
    }
    [[nodiscard]] bool empty() const
    {
        std::scoped_lock guard(lock_);
        return pending_.empty();
    }

    // Start after the previous batch, even if low FormIDs are submitted on
    // every frame. Reserve a slot for an interactive player slider request.
    [[nodiscard]] Batch take(std::size_t budget,FormID player)
    {
        Batch work;
        std::scoped_lock guard(lock_);
        if (budget>1 && player) {
            if (auto it=pending_.find(player); it!=pending_.end())
                work.insert(pending_.extract(it));
        }
        while (!pending_.empty() && work.size()<budget) {
            auto it=pending_.upper_bound(cursor_);
            if (it==pending_.end()) it=pending_.begin();
            cursor_=it->first;
            work.insert(pending_.extract(it));
        }
        return work;
    }
private:
    mutable std::mutex lock_;
    Batch pending_;
    FormID cursor_{};
};
} // namespace obm
