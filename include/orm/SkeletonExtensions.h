// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "orm/Skeleton.h"

#include <chrono>
#include <cstdint>
#include <map>
#include <utility>

namespace orm::skeleton {

// Each EXTN triple asks for a named object below a target. Only own a
// subtree when the backend actually attached the template to that parent.
// Parent and child stay alive until both unbinding and detachment finish.
template<class Scene>
class ExtensionGraph {
public:
    using Node=typename Scene::Node;
    using Pointer=typename Scene::Pointer;
    using Clock=std::chrono::steady_clock;
    struct Edge {
        Extension spec;
        Pointer parent,child;
    };

    const auto& owned() const {return attached_;}

    // A node supplied by another provider satisfies an EXTN request too.
    // Its declared template still participates in base-pose lookup.
    template<class Visit>
    void visitTemplates(Visit visit) const
    {
        for (std::size_t i=0;i<requests_.size();++i)
            if (observed_[i].state==State::present) visit(requests_[i].path);
    }

    void clear()
    {
        for (auto it=attached_.rbegin();it!=attached_.rend();++it) detach(*it);
        *this={};
    }

    // Called by the bounded actor poll. Missing targets only need a name
    // lookup. A failed template load gets a finite number of timed retries.
    bool changed(Node* root,Clock::time_point now=Clock::now()) const
    {
        if (!root) return !attached_.empty();
        if (retryAt_!=Clock::time_point::max() && now>=retryAt_) return true;
        for (const auto& edge:attached_) if (!connected(root,edge)) return true;
        for (std::size_t i=0;i<requests_.size();++i)
            if (status(root,requests_[i])!=observed_[i]) return true;
        return false;
    }

    template<class Restore>
    bool sync(Node* root,const std::vector<Extension>& specs,Restore restore,
        Clock::time_point now=Clock::now())
    {
        // A forced equipment scan is not itself a retry. Retain each
        // request's deadline across unrelated equips, reorderings and scans.
        std::erase_if(retries_,[&](const auto& row) {
            if (!root || std::ranges::find(specs,row.first)==specs.end()) return true;
            // A newly equipped dependent can require a fresh attach of
            // a valid model previously refused by its parent. A missing
            // resource still waits for its own next read.
            return row.second.refused && std::ranges::any_of(specs,[&](const auto& dependent) {
                return dependent.target==row.first.source &&
                    std::ranges::find(requests_,dependent)==requests_.end();
            });
        });
        const auto stale=[&](const Edge& edge) {
            return !root || std::ranges::find(specs,edge.spec)==specs.end() ||
                !connected(root,edge);
        };
        if (std::ranges::any_of(attached_,stale)) {
            // Restoring transforms may reparent a bone. Recheck connectivity
            // after that, and again after each pass that removed a parent.
            restore();
            while (std::erase_if(attached_,[&](const Edge& edge) {
                if (!stale(edge)) return false;
                detach(edge);
                return true;
            })) {}
        }
        auto requests=specs;
        auto pending=specs;
        attached_.reserve(specs.size());
        if (root) {
            bool progress=true;
            while (progress && !pending.empty()) {
                progress=false;
                std::erase_if(pending,[&](const Extension& spec) {
                    auto* parent=Scene::target(root,spec.target);
                    if (!parent) return false;
                    if (Scene::source(parent,spec.source)) return true;
                    auto& retry=retries_[spec];
                    const auto owner=reinterpret_cast<std::uintptr_t>(parent);
                    if (retry.owner!=owner) retry={owner};
                    if (retry.attempts>retryLimit || (retry.attempts && now<retry.next)) return true;
                    retry.next=now+std::chrono::milliseconds(500U<<retry.attempts);
                    ++retry.attempts;
                    retry.refused=false;
                    auto child=Scene::load(spec);
                    if (!child || Scene::parent(child.get()) || !Scene::source(child.get(),spec.source))
                        return true;
                    // Allocate everything before making the scene edit.
                    attached_.push_back({spec,Scene::retain(parent),std::move(child)});
                    const auto& edge=attached_.back();
                    Scene::attach(parent,edge.child.get());
                    if (!connected(root,edge)) {
                        retry.refused=true;
                        detach(edge);
                        attached_.pop_back();
                        return true;
                    }
                    progress=true;
                    return true;
                });
            }
        }
        std::vector<Observation> observed;
        observed.reserve(specs.size());
        retryAt_=Clock::time_point::max();
        bool complete=true;
        for (const auto& spec:specs) {
            const auto info=status(root,spec);
            observed.push_back(info);
            if (info.state!=State::present) complete=false;
            // A dependency or another provider may have satisfied a failed
            // request during this very pass. Missing parents cost no retries.
            if (info.state!=State::missingSource) retries_.erase(spec);
            else if (const auto it=retries_.find(spec);
                    it!=retries_.end() && it->second.attempts<=retryLimit)
                retryAt_=std::min(retryAt_,it->second.next);
        }
        requests_=std::move(requests);
        observed_=std::move(observed);
        return complete;
    }

private:
    static constexpr unsigned retryLimit=4;
    struct Retry {
        std::uintptr_t owner{};
        unsigned attempts{};
        Clock::time_point next{};
        bool refused{};
    };
    enum class State : std::uint8_t { missingTarget, missingSource, present };
    struct Observation {
        State state;
        // A replacement parent may make a previously refused attach work.
        // Retain the address for comparison only. Never dereference it.
        std::uintptr_t owner{};
        bool operator==(const Observation&) const=default;
    };
    static Observation status(Node* root,const Extension& spec)
    {
        auto* parent=root ? Scene::target(root,spec.target) : nullptr;
        if (!parent) return {State::missingTarget};
        if (Scene::source(parent,spec.source)) return {State::present};
        return {State::missingSource,reinterpret_cast<std::uintptr_t>(parent)};
    }
    static bool connected(Node* root,const Edge& edge)
    {
        if (!root || !edge.child || !edge.parent || Scene::parent(edge.child.get())!=edge.parent.get() ||
            Scene::target(root,edge.spec.target)!=edge.parent.get()) return false;
        auto* source=Scene::source(edge.child.get(),edge.spec.source);
        return source && Scene::source(edge.parent.get(),edge.spec.source)==source;
    }
    static void detach(const Edge& edge)
    {
        if (edge.child && edge.parent && Scene::parent(edge.child.get())==edge.parent.get())
            Scene::detach(edge.parent.get(),edge.child.get());
    }

    std::vector<Edge> attached_;
    std::vector<Extension> requests_;
    std::vector<Observation> observed_;
    std::map<Extension,Retry> retries_;
    Clock::time_point retryAt_{Clock::time_point::max()};
};
} // namespace orm::skeleton
