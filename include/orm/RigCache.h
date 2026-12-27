// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "orm/SkeletonFile.h"
#include "orm/Text.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <map>
#include <utility>

namespace orm::skeleton {

// Only the scene owner reads resources. Workers receive immutable RigLists.
class RigCache {
public:
    using Clock=std::chrono::steady_clock;
    using Time=Clock::time_point;
    struct Result {
        std::shared_ptr<const Rig> rig;
        Time retry{Time::max()};
    };
    static constexpr std::size_t capacity=64;
    std::size_t loaded() const
    {
        return static_cast<std::size_t>(std::ranges::count_if(entries_,[](const auto& entry) {
            return bool(entry.second.value.rig);
        }));
    }

    template<class Load>
    Result read(const std::string& path,Load&& load,Time now=Clock::now())
    {
        auto key=lower(path);
        unsigned misses{};
        if (auto it=entries_.find(key);it!=entries_.end()) {
            auto& entry=it->second;
            if (entry.value.rig || now<entry.value.retry) {
                entry.used=++serial_;
                return entry.value;
            }
            misses=entry.misses;
        }
        // Do not keep map iterators across calls into the resource manager.
        Result result{load(path)};
        if (!result.rig) {
            result.retry=now+std::chrono::seconds(std::min(30U,1U<<misses));
            misses=std::min(5U,misses+1);
        } else misses=0;
        if (entries_.size()>=capacity && !entries_.contains(key)) {
            const auto oldest=std::ranges::min_element(entries_,{},[](const auto& row) {return row.second.used;});
            entries_.erase(oldest);
        }
        entries_.insert_or_assign(std::move(key),Entry{result,misses,++serial_});
        return result;
    }

private:
    struct Entry {
        Result value;
        unsigned misses{};
        std::uint64_t used{};
    };
    std::map<std::string,Entry> entries_;
    std::uint64_t serial_{};
};

// Keep a slot for a missing base or extension. A late base must take its
// original precedence, even after an extension has supplied the same bone.
class RigSources {
public:
    using Time=RigCache::Time;
    void add(const std::string& path)
    {
        if (path.empty()) return;
        slots_.push_back({path,{{},Time::min()}});
        retry_=Time::min();
    }

    bool due(Time now=RigCache::Clock::now()) const {return now>=retry_;}

    template<class Load>
    void update(RigCache& cache,Load&& load,Time now=RigCache::Clock::now())
    {
        auto next=Time::max();
        for (auto& slot:slots_) {
            if (slot.value.rig) continue;
            if (slot.value.retry<=now) slot.value=cache.read(slot.path,load,now);
            next=std::min(next,slot.value.retry);
        }
        retry_=next;
    }

    RigList snapshot() const
    {
        RigList tables;
        for (const auto& slot:slots_) tables.add(slot.value.rig);
        return tables;
    }

private:
    struct Slot {
        std::string path;
        RigCache::Result value;
    };
    std::vector<Slot> slots_;
    Time retry_{Time::max()};
};

} // namespace orm::skeleton
