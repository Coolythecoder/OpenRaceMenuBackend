// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "orm/QuestAppearance.h"
#include <array>
#include <optional>
#include <utility>
#include <vector>

namespace orm::menu {

// An editor can rebuild native face data before the first RSM_Initialized.
// Hold the actual gameplay values, including changes made since a preset
// was applied. This contains no forms, scene references or preset paths.
struct PlayerFace {
    struct Identity {
        std::uint64_t world{};
        std::uint32_t actor{},base{},race{},sex{};
        bool operator==(const Identity&) const=default;
    };
    Identity identity;
    std::array<float,19> morphs{};
    std::array<std::int32_t,4> presets{};
    std::array<std::uint32_t,7> parts{};
    std::uint32_t texture{},palette{};
    float weight{};
    std::vector<quest::Mask> masks;
    // The engine may keep distinct colors in its active tint array. A
    // preview can also alias the whole primary mask or just its texture.
    struct Preview {
        quest::Mask mask;
        bool alias{},sharedTexture{};
    };
    std::vector<Preview> preview;

    bool valid() const
    {
        const auto& id=identity;
        if (id.actor!=0x14 || !id.base || !id.race || id.sex>1 || masks.size()>128 || preview.size()>128 ||
            !(weight>=0 && weight<=100)) return false;
        for (auto f:morphs) if (!std::isfinite(f)) return false;
        return true;
    }
};

struct FaceDiff {
    bool morphs{},presets{},weight{},texture{},palette{};
    std::vector<std::pair<std::size_t,std::uint32_t>> parts;
    std::vector<Tint> tints,preview;
    std::size_t skipped{};
    bool rebuild() const {return morphs || presets || weight || texture || !parts.empty();}
    bool changed() const {return rebuild() || palette || !tints.empty() || !preview.empty();}
};

inline FaceDiff faceDifferences(const PlayerFace& saved,const PlayerFace& now)
{
    if (!saved.valid() || !now.valid() || saved.identity!=now.identity)
        throw std::invalid_argument("Cannot compare different player faces");
    FaceDiff diff;
    diff.morphs=saved.morphs!=now.morphs;
    diff.presets=saved.presets!=now.presets;
    diff.weight=saved.weight!=now.weight;
    diff.texture=saved.texture && saved.texture!=now.texture;
    diff.palette=saved.palette && saved.palette!=now.palette;
    for (std::size_t i=0;i<saved.parts.size();++i) {
        if (saved.parts[i] && saved.parts[i]!=now.parts[i]) diff.parts.emplace_back(i,saved.parts[i]);
    }
    // A transparent tint is an actual saved choice, including color zero.
    // Reject missing or reassigned slots, even on a matching race.
    for (std::uint32_t i=0;i<saved.masks.size();++i) {
        const auto& old=saved.masks[i];
        if (old.type==UINT32_MAX) continue;
        if (i>=now.masks.size() || old.type>=15 || old.type!=now.masks[i].type ||
            (!old.texture.empty() && !texture(old.texture))) {
            ++diff.skipped;
            continue;
        }
        if (old.color!=now.masks[i].color || (!old.texture.empty() && old.texture!=now.masks[i].texture))
            diff.tints.push_back({i,old.color,old.texture});

        if (i>=now.preview.size() || now.preview[i].alias) continue;
        const auto& view=now.preview[i];
        // If opening the editor created the secondary list, start from
        // the matching gameplay tint. Preserve an existing separate value.
        const auto& wanted=i<saved.preview.size() ? saved.preview[i].mask : old;
        if (view.mask.type!=old.type || wanted.type!=old.type || !texture(wanted.texture)) {
            ++diff.skipped;
            continue;
        }
        // Only the primary edit owns a shared texture. Never let a
        // secondary path replace the player's saved texture through it.
        if (view.sharedTexture && wanted.texture!=old.texture) ++diff.skipped;
        if (wanted.color!=view.mask.color ||
            (!view.sharedTexture && !wanted.texture.empty() && wanted.texture!=view.mask.texture))
            diff.preview.push_back({i,wanted.color,view.sharedTexture ? std::string{} : wanted.texture});
    }
    return diff;
}

// Caller synchronizes transitions. A load, an intentional edit or an
// unrelated movie invalidates the pending snapshot. New Game has no
// gameplay appearance to restore until the first editor has closed.
class EditorEntry {
public:
    void reset(bool playing=false)
    {
        retry_.reset();
        playing_=playing;
        inMenu_=false;
        before_.reset();
        ++revision_;
    }
    std::optional<std::uint64_t> sampling() const
    {
        if (!playing_ || inMenu_) return {};
        return revision_;
    }
    void observe(std::uint64_t revision,std::optional<PlayerFace> value,std::int64_t now)
    {
        if (!playing_ || inMenu_ || revision!=revision_) return;
        if (value && !value->valid()) value.reset();
        before_=std::move(value);
        sampled_=now;
    }
    void open(std::uint64_t session,std::int64_t now)
    {
        if (inMenu_ || sampled_<0 || now<sampled_ || now-sampled_>5000) before_.reset();
        retry_.reset();
        inMenu_=true;
        session_=session;
        ++revision_;
    }
    void cancel(bool possibleReadback=false)
    {
        // A zero hair palette request can be a readback only after
        // initialization. A real palette edit is confirmed by the handler.
        if (possibleReadback && retry_) return;
        retry_.reset();
        before_.reset();
        ++revision_;  // Ignore a sample which began before this edit.
    }
    std::uint64_t revision() const noexcept {return revision_;}
    bool current(std::uint64_t session,std::uint64_t revision) const noexcept
    {
        return inMenu_ && session_==session && revision_==revision;
    }
    std::optional<PlayerFace> take(std::uint64_t session,const PlayerFace::Identity& id)
    {
        if (!inMenu_ || session!=session_) return {};
        auto result=std::exchange(before_,std::nullopt);
        if (result && result->identity!=id) return {};
        if (result) retry_=Retry{id,session_,revision_};
        return result;
    }
    // Only a successful first comparison can request more geometry checks.
    // Retain the identity, never the old preset, arrays or engine objects.
    struct Retry {
        PlayerFace::Identity identity;
        std::uint64_t session{},revision{};
        std::int64_t started{-1},last{-1};
        unsigned attempts{};
    };
    bool waitForGeometry(std::uint64_t session,std::int64_t now)
    {
        if (!retry_ || retry_->session!=session || retry_->started>=0 || now<0) return false;
        retry_->started=now;
        return true;
    }
    std::optional<Retry> probe(std::int64_t now)
    {
        if (!retry_ || retry_->started<0) return {};
        auto& r=*retry_;
        if (!current(r.session,r.revision) || now<r.started || now-r.started>2500 || r.attempts>=8) {
            retry_.reset();
            return {};
        }
        if (r.last>=0 && (now<r.last || now-r.last<200)) return {};
        r.last=now;
        ++r.attempts;
        return r;
    }
    bool accepts(const Retry& probe,const PlayerFace::Identity& actual) const
    {
        return retry_ && current(probe.session,probe.revision) && retry_->identity==actual &&
            probe.identity==actual && retry_->attempts==probe.attempts;
    }
    void complete(const Retry& probe)
    {
        if (accepts(probe,probe.identity)) retry_.reset();
    }
private:
    std::optional<Retry> retry_;
    bool playing_{},inMenu_{};
    std::uint64_t revision_{},session_{};
    std::int64_t sampled_{};
    std::optional<PlayerFace> before_;
};
} // namespace orm::menu
