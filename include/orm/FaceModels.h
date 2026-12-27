// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "orm/Face.h"

#include <algorithm>
#include <chrono>
#include <stdexcept>
#include <map>
#include <memory>
#include <set>
#include <utility>

namespace orm::face {

// Called under the face lock. Originals and private extensions use the
// same normalized path. A failed read during load must not persist for
// the entire session or evict working models based on its file size.
class TriCache {
public:
    using Clock=std::chrono::steady_clock;
    using Time=Clock::time_point;
    using Model=std::shared_ptr<const Tri>;
    static constexpr std::size_t limit=128U*1024*1024;

    explicit TriCache(std::size_t budget=limit,std::size_t capacity=4096)
        : budget_(budget),capacity_(capacity) {}

    template<class Read>
    Model get(const std::string& file,Read&& read,Time now=Clock::now())
    {
        auto path=pathKey(file);
        if (path.empty()) return {};
        unsigned misses{};
        if (auto it=entries_.find(path);it!=entries_.end()) {
            if (it->second.model || now<it->second.retry) return it->second.model;
            misses=it->second.misses;
            entries_.erase(it);
        }
        Model model;
        std::size_t size{};
        try {
            auto value=read(path);
            if (value) {
                size=value->size();
                if (size>limit) throw std::invalid_argument("Oversized face TRI");
                model=std::make_shared<Tri>(parseTri(*value));
            }
        } catch (const std::invalid_argument&) {
            failed(path,misses,now);
            throw;
        }
        if (!model) {
            failed(path,misses,now);
            return {};
        }
        if (!capacity_ || size>budget_) return model;
        if (entries_.size()>=capacity_ || size>budget_-used_) clear();
        if (entries_.try_emplace(std::move(path),Entry{model}).second) used_+=size;
        return model;
    }

    void clear()
    {
        entries_.clear();
        used_=0;
    }

    std::size_t bytes() const {return used_;}

private:
    struct Entry {
        Model model;
        unsigned misses{};
        Time retry{};
    };
    void failed(const std::string& path,unsigned misses,Time now)
    {
        if (entries_.size()>=capacity_) return;
        const auto delay=std::chrono::milliseconds(std::min(30000U,250U<<misses));
        entries_.try_emplace(path,Entry{{},std::min(7U,misses+1),now+delay});
    }

    std::size_t budget_,capacity_,used_{};
    std::map<std::string,Entry> entries_;
};

// One named shape can affect several parts. Resolve each target once per
// host in declared order and separately track coverage across the head.
class TargetPass {
public:
    explicit TargetPass(MorphValues wanted) : wanted_(std::move(wanted)) {}
    template<class Load>
    void apply(const std::string& host,std::span<Vec3> offsets,const Catalog& catalog,Load&& load)
    {
        if (wanted_.empty()) return;
        auto remaining=wanted_;
        const auto add=[&](const std::string& path) {
            auto model=load(path);
            if (!model || model->vertices!=offsets.size()) return;
            std::erase_if(remaining,[&](const auto& row) {
                if (!model->add(offsets,row.first,row.second)) return false;
                resolved_.insert(row.first);
                return true;
            });
        };
        for (const auto& path:catalog.extensions(host)) {
            if (remaining.empty()) break;
            add(path);
        }
        if (!remaining.empty()) add(pathKey(host));
    }
    const MorphValues& wanted() const {return wanted_;}
    std::size_t matched() const {return resolved_.size();}
    bool complete() const {return matched()==wanted_.size();}
private:
    MorphValues wanted_;
    std::set<std::string> resolved_;
};

} // namespace orm::face
