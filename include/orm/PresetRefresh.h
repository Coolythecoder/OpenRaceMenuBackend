// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "orm/Preset.h"

#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace orm::menu {

// A second preset can replace the same player's appearance without a
// race/sex change while OpenRaceMenu's 500 ms timer is running.
struct PresetEpoch {
    std::uint64_t world{},revision{};
    bool operator==(const PresetEpoch&) const=default;
};

struct PresetOwner {
    PresetEpoch epoch;
    std::uint32_t base{},race{},sex{};
    bool operator==(const PresetOwner&) const=default;
    bool valid() const {return base && race && sex<2;}

    // Keep 64-bit counters exact across ActionScript's double conversion.
    std::string stamp() const
    {
        return std::to_string(epoch.world)+"/"+std::to_string(epoch.revision)+"/"+
            std::to_string(base)+"/"+std::to_string(race)+"/"+std::to_string(sex);
    }
};

struct PresetTints {
    PresetOwner owner;
    std::vector<Tint> slots;

    static std::optional<PresetTints> take(std::optional<PresetTints>& pending,const PresetOwner& now)
    {
        auto saved=std::exchange(pending,std::nullopt);
        if (!saved || !now.valid() || saved->owner!=now) return {};
        return saved;
    }
};

// Presets.reloadSliders keeps a reference to sync, then reads sync.data
// *after* calling native ReloadSliders. Retire only our own stale payload.
// No GFx object is retained in C++ or passed to a game task.
inline constexpr auto presetStamp="_ormPresetOwner";
enum class SyncResult { unchanged, retired, refused };
template<class Value,class Create>
SyncResult retirePreset(Value& sync,const PresetOwner& now,Create createEmpty)
{
    Value data,stamp;
    if (!sync.IsObject() || sync.IsArray() || !sync.GetMember("data",&data) ||
        !data.IsObject() || data.IsArray() || !data.GetMember(presetStamp,&stamp) ||
        !stamp.IsString() || !stamp.GetString() || !*stamp.GetString() ||
        (now.valid() && std::string_view(stamp.GetString())==now.stamp())) return SyncResult::unchanged;
    Value empty;
    if (!createEmpty(empty) || !sync.SetMember("data",empty)) return SyncResult::refused;
    return SyncResult::retired;
}

}  // namespace orm::menu
