// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "obm/Core.h"
#include <algorithm>
#include <chrono>
#include <memory>
#include <mutex>
#include <vector>
#include <tuple>
#include <utility>

namespace obm {
// Only the outcome of a lookup survives an idle poll. In particular this
// does not hold a decoded TRI, scene object or string borrowed from Skyrim.
class MappingCache {
public:
    struct Result {bool matched{},active{},alias{};};
    void begin(std::uint64_t revision,std::uint64_t generation)
    {
        if (revision_!=revision || generation_!=generation) {
            revision_=revision;
            generation_=generation;
            results_.clear();
        }
    }
    template<class Resolve>
    Result get(const std::string& path,std::string_view name,bool root,Resolve resolve)
    {
        if (path.size()>512 || name.size()>256) return resolve();
        Key key{path,std::string(name),root};
        if (auto it=results_.find(key);it!=results_.end()) return it->second;
        auto result=resolve();
        if (results_.size()<64) results_.emplace(std::move(key),result);
        return result;
    }
private:
    using Key=std::tuple<std::string,std::string,bool>;
    std::map<Key,Result> results_;
    std::uint64_t revision_{},generation_{};
};
// Thread-safe cache for immutable resources. Loading a file may call back
// into a game resource manager. Never hold the index lock across that call,
// or across a visitor. Concurrent misses can decode independently.
template<class T> class ResourceCache {
public:
    using Clock=std::chrono::steady_clock;
    using TimePoint=Clock::time_point;
    struct Loaded {std::shared_ptr<const T> value;std::size_t bytes;};
    ResourceCache(std::size_t byteLimit,std::size_t entryLimit,std::size_t failureLimit,
                  Clock::duration retryDelay=std::chrono::seconds(30)) :
        byteLimit_(byteLimit),entryLimit_(entryLimit),failureLimit_(failureLimit),retryDelay_(retryDelay) {
        if(!byteLimit_||!entryLimit_||!failureLimit_||retryDelay_<=Clock::duration::zero())
            throw Error("Invalid resource cache limits");
    }
    template<class Loader> std::shared_ptr<const T> get(const std::string& path,Loader&& loader,
                                                      TimePoint now=Clock::now(),bool allowUncached=false) {
        std::uint64_t generation;
        {
            std::scoped_lock guard(lock_);
            if (auto existing=hit(path)) return existing;
            if(auto it=failures_.find(path);it!=failures_.end()) {
                if(now<it->second.retryAfter) {
                    it->second.tick=++tick_;
                    throw Error(it->second.message);
                }
                failures_.erase(it);
            }
            generation=generation_;
        }
        Loaded loaded{};
        std::vector<std::shared_ptr<const T>> displaced;
        try {
            loaded=std::forward<Loader>(loader)();
            if(!loaded.value) throw Error("Missing decoded resource");
            std::scoped_lock guard(lock_);
            // Clear, transient release or a change of budget invalidates an
            // in-progress publication. Its original caller can still use it.
            if (generation!=generation_) return loaded.value;
            if (auto existing=hit(path)) return existing;
            failures_.erase(path);
            const auto overhead=path.size()+sizeof(Entry)+96;
            if(overhead>byteLimit_||loaded.bytes>byteLimit_-overhead) {
                if (allowUncached) return loaded.value;
                throw Error("Decoded resource exceeds cache limit");
            }
            const auto cost=loaded.bytes+overhead;
            while(!entries_.empty() && (bytes_>byteLimit_-cost || entries_.size()>=entryLimit_))
                evict(displaced);
            entries_.emplace(path,Entry{loaded.value,cost,++tick_});
            bytes_+=cost;
            return loaded.value;
        } catch(const Error& error) {
            std::scoped_lock guard(lock_);
            if (generation==generation_) {
                if (auto existing=hit(path)) return existing;
                if(!failures_.contains(path) && failures_.size()>=failureLimit_)
                    failures_.erase(leastRecent(failures_));
                failures_.insert_or_assign(path,Failure{std::string(error.what()).substr(0,512),now+retryDelay_,++tick_});
            }
            throw;
        }
    }
    void limit(std::size_t bytes) {
        std::vector<std::shared_ptr<const T>> displaced;
        std::scoped_lock guard(lock_);
        ++generation_;
        byteLimit_=bytes;
        while(bytes_>byteLimit_ && !entries_.empty()) evict(displaced);
        failures_.clear();
    }
    void discardDecoded() {discard(false);}
    std::size_t clear() {return discard(true);}
    template<class F> void visit(F visitor) const {
        std::vector<std::shared_ptr<const T>> snapshot;
        {
            std::scoped_lock guard(lock_);
            snapshot.reserve(entries_.size());
            for(const auto& [path, entry] : entries_) snapshot.push_back(entry.value);
        }
        for (const auto& value:snapshot) visitor(*value);
    }
    std::size_t bytes() const {std::scoped_lock guard(lock_);return bytes_;}
    std::size_t size() const {std::scoped_lock guard(lock_);return entries_.size();}
    std::size_t failures() const {std::scoped_lock guard(lock_);return failures_.size();}
private:
    struct Entry {std::shared_ptr<const T> value;std::size_t bytes;std::uint64_t tick;};
    struct Failure {std::string message;TimePoint retryAfter;std::uint64_t tick;};
    template<class Entries> static auto leastRecent(Entries& entries) {
        return std::min_element(entries.begin(),entries.end(),[](const auto& a,const auto& b){return a.second.tick<b.second.tick;});
    }
    std::shared_ptr<const T> hit(const std::string& path)
    {
        auto it=entries_.find(path);
        if (it==entries_.end()) return {};
        it->second.tick=++tick_;
        return it->second.value;
    }
    void evict(std::vector<std::shared_ptr<const T>>& displaced)
    {
        auto oldest=leastRecent(entries_);
        displaced.push_back(std::move(oldest->second.value));
        bytes_-=oldest->second.bytes;
        entries_.erase(oldest);
    }
    std::size_t discard(bool all)
    {
        decltype(entries_) removed;
        std::scoped_lock guard(lock_);
        ++generation_;
        removed.swap(entries_);
        if (all) {failures_.clear();tick_=0;}
        return std::exchange(bytes_,0);
    }

    mutable std::mutex lock_;
    std::uint64_t generation_{};
    std::size_t byteLimit_,entryLimit_,failureLimit_,bytes_{};
    Clock::duration retryDelay_;
    std::uint64_t tick_{};
    std::map<std::string,Entry> entries_;
    std::map<std::string,Failure> failures_;
};
}
