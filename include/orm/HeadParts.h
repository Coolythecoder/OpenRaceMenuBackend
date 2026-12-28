// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <set>
#include <span>
#include <stdexcept>
#include <vector>

namespace orm::face {

inline constexpr std::size_t primaryTypes=7;
inline constexpr std::uint32_t maxSliderType=255;
inline constexpr std::uint32_t faceType=1;
inline constexpr std::size_t maxHeadParts=std::numeric_limits<std::int8_t>::max();

// Skyrim uses PNAM to index seven RaceSexMenu arrays, before the movie or
// add-on callbacks run. Preserve the original eligibility separately so the
// backend can enumerate extended slider choices without indexing those arrays.
template<class Part>
class ExtendedParts {
    std::set<Part*> hidden_;
public:
    bool isolate(Part* part)
    {
        using Flag=typename Part::Flag;
        if (!part || part->IsDeleted() || part->type.underlying()<primaryTypes ||
            !part->flags.any(Flag::kPlayable)) return false;
        hidden_.insert(part);
        part->flags.reset(Flag::kPlayable);
        return true;
    }

    bool selectable(Part* part,std::uint32_t type) const
    {
        using Flag=typename Part::Flag;
        if (!part || type>maxSliderType || part->type.underlying()!=type ||
            part->IsDeleted() || part->IsExtraPart()) return false;
        return type<primaryTypes ? part->flags.any(Flag::kPlayable) : hidden_.contains(part);
    }

    static bool resetPart(Part& part)
    {
        if (part.type.underlying()<primaryTypes) return false;
        const auto* model=part.GetModel();
        return !model || !*model;
    }
};

// Use the same active list for slider display, edit and texture reset.
// The engine overlay list can differ from the actor base's original list.
template<class Part,class NPC>
Part* currentPrimary(NPC& npc,std::uint32_t type)
{
    if (type>maxSliderType) return nullptr;
    const bool overlays=npc.HasOverlays();
    auto** parts=overlays ? npc.GetBaseOverlays() : npc.headParts;
    const auto count=overlays ? npc.GetNumBaseOverlays() : static_cast<std::uint32_t>(npc.numHeadParts);
    if (!parts || count>(overlays ? 256U : maxHeadParts)) return nullptr;
    for (std::uint32_t i=0;i<count;++i) {
        auto* part=parts[i];
        if (part && !part->IsDeleted() && !part->IsExtraPart() && part->type.underlying()==type)
            return part;
    }
    return nullptr;
}

template<class Part>
int currentIndex(std::span<Part* const> slots,Part* current)
{
    if (!current) return -1;
    int alias=-1;
    for (std::size_t i=0;i<slots.size();++i) {
        auto* part=slots[i];
        if (current==part) return static_cast<int>(i);
        if (alias<0 && part && !current->formEditorID.empty() && current->formEditorID==part->formEditorID)
            alias=static_cast<int>(i);
    }
    return alias;
}

// A part offered by the custom slider must survive a subsequent save and
// load with the same options. Flags never authorize deleted or extra parts.
inline bool partAllowed(bool playable,bool sex,bool race,bool anySex,bool anyRace)
{
    return (sex || (playable && anySex)) && (race || (playable && anyRace));
}

template<class Part>
struct HeadPlan {
    std::vector<Part*> retained;
    std::vector<Part*> changes;
    bool partial{};
    // Compact in place only on the original, private NPC array. Perform
    // all checks before the first pointer write and never free that array.
    void trim(std::span<Part*> live,std::int8_t& count) const
    {
        if (retained.size()==live.size()) return;
        if (retained.size()>live.size() || count<0 || static_cast<std::size_t>(count)!=live.size())
            throw std::invalid_argument("Head part storage changed before compaction");
        auto end=std::copy(retained.begin(),retained.end(),live.begin());
        std::fill(end,live.end(),nullptr);
        count=static_cast<std::int8_t>(retained.size());
    }
};

// Work entirely on borrowed form identities before the first engine edit.
// A full face selects race defaults for missing categories. A patch such
// as an editor-entry repair or a hair-only document changes only its list.
template<class Part>
HeadPlan<Part> planHeadParts(std::span<Part* const> current,std::span<Part* const> defaults,
    std::span<Part* const> requested,bool full,bool canTrim)
{
    if (current.size()>maxHeadParts || defaults.size()>maxHeadParts || requested.size()>maxHeadParts)
        throw std::invalid_argument("Head part count exceeds the NPC list");
    HeadPlan<Part> result;
    const auto type=[](Part* p) {
        if (!p || p->IsDeleted() || p->type.underlying()>=primaryTypes)
            throw std::invalid_argument("Invalid head part in preset plan");
        return p->type.underlying();
    };
    std::array<bool,primaryTypes> supplied{},standard{};
    for (auto* part:requested) {
        const auto index=type(part);
        if (part->IsExtraPart()) throw std::invalid_argument("Expected primary head part");
        supplied[index]=true;
    }
    full=full && supplied[faceType] && !defaults.empty();
    if (full) {
        for (auto* part:defaults) {
            const auto index=type(part);
            if (part->IsExtraPart()) continue;
            // A custom race can define several primaries for a single
            // type. The typed engine API cannot recreate that grouping.
            if (standard[index]) {full=false;result.partial=true;break;}
            standard[index]=true;
        }
        if (!standard[faceType]) {full=false;result.partial=true;}
    }
    std::set<Part*> remove,orphaned,used;
    for (auto* part:current) {
        // Leave existing custom categories attached during a stock edit.
        // They cannot be indexed through supplied[] or standard[].
        if (part && !part->IsDeleted() && part->type.underlying()>=primaryTypes) continue;
        const auto index=type(part);
        if (!full || part->IsExtraPart() || supplied[index] || standard[index]) continue;
        if (canTrim) remove.insert(part);
        else result.partial=true;
    }
    const auto extras=[&](Part* parent,std::set<Part*>& output) {
        std::set<Part*> active;
        const auto visit=[&](auto&& self,Part* part)->void {
            if (part->extraParts.size()>maxHeadParts)
                throw std::invalid_argument("Oversized extra head part list");
            active.insert(part);
            for (auto* child:part->extraParts) {
                if (!child || child->IsDeleted() || !child->IsExtraPart() || active.contains(child))
                    throw std::invalid_argument("Invalid or cyclic extra head part");
                if (output.insert(child).second) {
                    if (output.size()>maxHeadParts) throw std::invalid_argument("Too many extra head parts");
                    self(self,child);
                }
            }
            active.erase(part);
        };
        visit(visit,parent);
    };
    if (!remove.empty()) for (auto* part:current)
        if (!part->IsExtraPart()) extras(part,remove.contains(part) ? orphaned : used);
    for (auto* part:current) {
        if (remove.contains(part) || (orphaned.contains(part) && !used.contains(part))) continue;
        result.retained.push_back(part);
    }
    if (full) for (auto* part:defaults) {
        if (part->IsExtraPart() || supplied[type(part)]) continue;
        if (std::ranges::find(result.retained,part)==result.retained.end()) result.changes.push_back(part);
    }
    result.changes.insert(result.changes.end(),requested.begin(),requested.end());

    // Bound peak growth as well as the final number of parts. Skyrim owns
    // expansion and lifetime of each replacement, including its hairline.
    std::set<Part*> possible(result.retained.begin(),result.retained.end());
    std::size_t peak=result.retained.size();
    for (auto* part:result.changes) {
        std::set<Part*> linked;
        extras(part,linked);
        linked.insert(part);
        for (auto* item:linked) if (possible.insert(item).second) ++peak;
        if (peak>maxHeadParts) throw std::invalid_argument("Too many linked head parts");
    }
    return result;
}

} // namespace orm::face
