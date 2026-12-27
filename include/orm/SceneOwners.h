#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <utility>

namespace orm::materials {

// Unload and delete notifications can arrive on a worker. Query a small
// numeric index there without taking either renderer lock or touching a mesh.
// An actor can own several independent groups, including retired scene data.
class SceneOwners {
    using Id=std::uint32_t;
    mutable std::mutex mutex;
    std::map<Id,std::size_t> counts;

    class Lease {
        SceneOwners& index;
        const Id id;
    public:
        Lease(SceneOwners& owners,Id actor):index(owners),id(actor)
        {
            std::scoped_lock guard(index.mutex);
            ++index.counts[id];
        }
        Lease(const Lease&)=delete;
        Lease& operator=(const Lease&)=delete;
        ~Lease()
        {
            std::scoped_lock guard(index.mutex);
            auto it=index.counts.find(id);
            if (!--it->second) index.counts.erase(it);
        }
    };

public:
    bool contains(Id id) const
    {
        std::scoped_lock guard(mutex);
        return counts.contains(id);
    }

    template<class T> struct Group {
        Lease owner;
        T value{};
        Group(SceneOwners& owners,Id id):owner(owners,id) {}
    };

    // The caller holds its own scene lock. Failed installs, empty removals
    // and exceptions should never leave an actor with an empty group.
    template<class Table> class Edit {
        Table& table;
        const typename Table::key_type key;
    public:
        Edit(Table& data,const typename Table::key_type& address,SceneOwners& owners,Id id):
            table(data),key(address)
        {
            table.try_emplace(key,owners,id);
        }
        Edit(const Edit&)=delete;
        Edit& operator=(const Edit&)=delete;
        auto& rows() {return table.at(key).value;}
        ~Edit()
        {
            auto it=table.find(key);
            if (it!=table.end() && it->second.value.empty()) table.erase(it);
        }
    };
};

// Coalesce a refresh only for the same reference and world. Posting can
// throw or run reentrantly. Neither that call nor rendering may hold our
// lock, and a failed post must not consume its replacement's ticket.
class SceneJobs {
    using Id=std::uint32_t;
    using Token=std::uint64_t;
    struct Request {Token ticket{},world{};Id handle{};};
    std::mutex mutex;
    Token next{};
    std::map<Id,SceneOwners::Group<Request>> pending;

    bool take(Id id,Token ticket)
    {
        std::scoped_lock guard(mutex);
        auto it=pending.find(id);
        if (it==pending.end() || it->second.value.ticket!=ticket) return false;
        pending.erase(it);
        return true;
    }

public:
    void cancel(Id id)
    {
        std::scoped_lock guard(mutex);
        if (id) pending.erase(id);
        else pending.clear();
    }

    template<class Post,class Work>
    void submit(SceneOwners& owners,Id id,Token world,Id handle,Post post,Work work)
    {
        if (!id) return;
        Token ticket;
        {
            std::scoped_lock guard(mutex);
            auto [it,fresh]=pending.try_emplace(id,owners,id);
            auto& queued=it->second.value;
            // A numeric-only request must not weaken a captured handle.
            if (!fresh && (queued.world>world ||
                (queued.world==world && (!handle || handle==queued.handle)))) return;
            ticket=++next;
            queued={ticket,world,handle};
        }
        try {
            post([this,id,ticket,work=std::move(work)] {
                if (take(id,ticket)) work();
            });
        } catch (...) {
            take(id,ticket);
            throw;
        }
    }
};

}  // namespace orm::materials
