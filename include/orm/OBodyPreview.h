#pragma once

#include <chrono>
#include <cmath>
#include <cstdint>
#include <optional>

namespace orm::obody {
using MenuAPIVersion = std::uint32_t (*)();
using MenuVersion = float (*)();

// RegisterEventPriority and kAfterRender are part of API 1. Early 3.x
// versions only exported a float. Never override an explicit API mismatch.
inline bool compatibleMenuEvents(MenuAPIVersion api, MenuVersion legacy)
{
    if (api) return api() == 1;
    if (!legacy) return false;
    const auto version = legacy();
    return std::isfinite(version) && version >= 3.f && version < 4.f;
}

enum class View { first, free, other };
enum class Action { none, reveal, restore };

struct Changes {
    Action hidden{Action::none};
    Action fade{Action::none};
    bool operator==(const Changes&) const = default;
};

struct Frame {
    View view;
    bool frozen;
    bool idleDisabled;
    bool firstOnStack;
    const void* root;  // Identity only. The adapter pins it while observed.
    bool hidden;
    float fade{-1.f};  // No BSFadeNode when unavailable.
};

// OBody 5.3 takes its snapshot either side of the free camera transition.
// Follow only that snapshot's player, for the lifetime of the same model.
class Preview {
public:
    using Time = std::chrono::steady_clock::time_point;
    void snapshot(bool player, Time now) noexcept
    {
        fresh_ = player_ = player;
        requested_ = now;
    }

    void camera(View from, View to) noexcept
    {
        if (to == View::free) {
            if (from != View::free) origin_ = from;
            return;
        }
        origin_.reset();
        fresh_ = player_ = false;
        if (to != View::first || (!changed_ && !raised_)) clearRoot();
    }

    bool pending() const noexcept { return player_ || root_; }
    const void* root() const noexcept { return root_; }
    auto delay(Time now) const noexcept { return std::chrono::duration_cast<std::chrono::milliseconds>(now - requested_); }
    bool fromFirst(const Frame& f) const noexcept
    {
        return origin_ ? *origin_ == View::first : f.firstOnStack;
    }

    Changes update(const Frame& f, Time now) noexcept
    {
        // The hidden bit and BSFadeNode are independent. Never undo a
        // different fade value written by the game or another mod.
        if (raised_ && (f.root != root_ || f.fade != 1.f)) raised_ = false;
        if (root_ && f.view != View::free) {
            const bool same = f.view == View::first && f.root == root_;
            Changes result;
            if (same && changed_ && !f.hidden) result.hidden = Action::restore;
            if (same && raised_) result.fade = Action::restore;
            origin_.reset();
            clearRoot();
            player_ = fresh_;
            return result;
        }
        if (root_ && root_ != f.root) {
            // A character rebuild needs a new snapshot. Never write into its replacement.
            clearRoot();
            player_ = fresh_;
        }
        if (!root_ && now - requested_ > std::chrono::seconds(1)) fresh_ = player_ = false;
        if (!player_ || f.view != View::free || !fromFirst(f) || !f.frozen || !f.idleDisabled || !f.root) {
            if (root_) fresh_ = player_ = false;
            // OBody may switch to an NPC without leaving its free camera.
            // Give back only the player's borrowed fade, never unhide them.
            if (raised_ && f.view == View::free && fromFirst(f) && f.frozen && f.idleDisabled) {
                raised_ = false;
                return {Action::none, Action::restore};
            }
            return {};
        }
        fresh_ = false;
        root_ = f.root;
        Changes result;
        if (f.hidden) {
            changed_ = true;
            result.hidden = Action::reveal;
        }
        // A camera update can fade the root after the opening snapshot.
        // Leave partial fades, invalid samples and actor alpha untouched.
        if (f.fade == 0.f) {
            raised_ = true;
            result.fade = Action::reveal;
        }
        return result;
    }

private:
    void clearRoot() noexcept { root_ = nullptr; changed_ = raised_ = false; }
    std::optional<View> origin_;
    Time requested_{};
    const void* root_{};
    bool player_{}, fresh_{}, changed_{}, raised_{};
};
}  // namespace orm::obody
