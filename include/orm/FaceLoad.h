// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "orm/FaceLayer.h"

#include <chrono>
#include <cstddef>
#include <cstring>
#include <optional>

namespace orm::face {

// During a rebuild the actor's cached head can belong to an old tree.
// A name lookup is a fallback only and must still lead to the same root.
template<class Node,class Head,class Find>
Head* attachedHead(Node* third,Head* cached,Find find)
{
    if (!third) return nullptr;
    const auto attached=[&](Node* item) {
        for (unsigned depth=0;item && depth<256;++depth,item=item->parent)
            if (item==third) return true;
        return false;
    };
    if (attached(cached)) return cached;
    auto* current=find(*third);
    return attached(current) ? current : nullptr;
}

// Compare only vertices this layer actually displaced. FaceGen's dynamic
// stream stores float4 records. The fourth component is renderer metadata.
// An expression can move vertices between checks. Do not treat an arbitrary
// difference as evidence that Skyrim removed the sculpt layer.
struct MeshCheck {
    std::size_t edited{},matching{},neutral{},other{};
    bool available{};
    [[nodiscard]] bool reset() const {return available && neutral && !other;}
    [[nodiscard]] bool exact() const {return available && matching==edited;}
};

template<class Point>
MeshCheck checkMesh(std::span<const std::byte> stream,const std::vector<Point>& base,
                    const std::vector<Point>& result)
{
    constexpr auto stride=sizeof(float)*4;
    if (base.empty() || base.size()>65535 || result.size()!=base.size() || stream.size()!=base.size()*stride)
        return {};
    MeshCheck check;
    check.available=true;
    for (std::size_t i=0;i<base.size();++i) {
        const auto& original=base[i];
        const auto& expected=result[i];
        if (original==expected) continue;
        ++check.edited;
        float p[3];
        std::memcpy(p,stream.data()+stride*i,sizeof(p));
        const auto equal=[&](const Point& value) {
            return p[0]==value.x && p[1]==value.y && p[2]==value.z;
        };
        if (equal(expected)) ++check.matching;
        else if (equal(original)) ++check.neutral;
        else ++check.other;
    }
    return check;
}

struct MeshReport {
    std::size_t edited{},matching{},neutral{},other{},missing{},failed{},repairs{};
    bool alternateHead{};
    void observe(const MeshCheck& mesh,bool refreshed,bool repair)
    {
        edited+=mesh.edited;
        matching+=mesh.matching;
        neutral+=mesh.neutral;
        other+=mesh.other;
        missing+=!mesh.available;
        failed+=mesh.available && (refreshed ? !mesh.exact() : mesh.reset());
        repairs+=repair;
    }
    [[nodiscard]] bool complete() const {return !missing && !failed;}
};

// A load check holds only identities and counters. Always obtain the current
// player, selected hosts and offsets on the game thread at the time of use.
struct LoadReport {
    std::size_t requested{},matched{},parts{},rebuilt{},changed{},inherited{};
    std::size_t targets{},resolved{};
    MeshReport mesh;
    bool ready{};
    void count(const AppearanceData& data)
    {
        requested=0;
        for (const auto& [_,host]:data.sculpt) requested+=host.offsets.size();
    }
    [[nodiscard]] bool complete() const {return ready && matched==requested && resolved==targets && mesh.complete();}
};

class LoadWatch {
public:
    using Millis=std::chrono::milliseconds;
    using ID=std::uint64_t;
    static constexpr unsigned limit=32;
    struct Pass {
        ID world{},revision{};
        unsigned number{};
        bool first{};
        bool operator==(const Pass&) const=default;
    };

    void begin(ID world,ID revision,unsigned sexes)
    {
        *this={};
        world_=world;
        revision_=revision;
        sexes_=sexes;
        pending_=sexes_!=0;
    }

    void cancel() {*this={};}

    // An explicit camera or cell transition may reveal previously hidden 3D.
    // Never interrupt an active retry or resurrect a cancelled editor session.
    bool transition(ID world,ID revision)
    {
        if (!valid(world,revision) || pending_) return false;
        pending_=true;
        attempts_=stable_=0;
        return true;
    }

    // Loading can close before the scheduled task ever reaches the
    // game thread. Allow that event to service a pending first check.
    bool loadingClosed(ID world,ID revision)
    {
        return valid(world,revision) && (pending_ || transition(world,revision));
    }

    [[nodiscard]] std::optional<Pass> current(ID world,ID revision) const
    {
        if (!pending_ || !valid(world,revision)) return {};
        return Pass{world,revision,attempts_+1,!observed_};
    }

    bool select(Pass pass,LayerOwner owner)
    {
        if (current(pass.world,pass.revision)!=pass || !owner.base || !owner.race ||
            owner.sex>1 || !(sexes_ & (1U<<owner.sex))) return false;
        if (owner_ && *owner_!=owner) {
            cancel();
            return false;
        }
        owner_=owner;
        return true;
    }

    // A ready head can be replaced again while the rest of the scene is
    // attached. Confirm it on spaced passes. Never poll a missing part forever.
    [[nodiscard]] Millis finish(Pass pass,const LoadReport& report,bool paintReady=true,bool paintChanged=false)
    {
        if (current(pass.world,pass.revision)!=pass) return {};
        ++attempts_;
        // A late biped must not cause a completed Sculpt to be replayed.
        if (report.rebuilt || (owner_ && report.complete())) observed_=true;
        if (owner_ && report.complete() && paintReady) {
            if (report.changed || report.rebuilt || paintChanged) stable_=0;
            ++stable_;
        } else stable_=0;
        if (stable_>=4 || attempts_>=limit) {
            pending_=false;
            return {};
        }
        if (stable_==2) return Millis{500};
        if (stable_==3) return Millis{1500};
        return Millis{stable_==1 ? 125 : 250};
    }
private:
    bool valid(ID world,ID revision) const
    {
        return sexes_ && world==world_ && revision==revision_;
    }
    std::optional<LayerOwner> owner_;
    ID world_{},revision_{};
    unsigned attempts_{},stable_{},sexes_{};
    bool pending_{},observed_{};
};

} // namespace orm::face
