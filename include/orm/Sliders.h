#pragma once

#include "orm/Text.h"
#include "orm/MovieNumbers.h"

#include <cstdint>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace orm {

// OpenRaceMenu Model.as appends each accepted add-on and resets nextCustomId
// when SetOptionSliders rebuilds the native array. The caller must still verify
// the selected row's actual id, addon flag and callback before using it.
inline std::optional<std::uint32_t> addonRow(double id, double next, std::uint32_t size)
{
    const auto requested = unsignedId(id);
    const auto limit = unsignedId(next);
    if (!requested || !limit || *requested < 1000 || *requested >= *limit ||
        *limit - 1000 > size) return std::nullopt;
    return size - (*limit - *requested);
}

// Copy the callback while its movie object is still alive. The accessor is
// shared by GFx and the read-only frontend model used by the interop test.
template <class Value>
std::string addonCallback(const Value& model, std::uint32_t id)
{
    Value next, rows, row, addon, rowID, callback;
    if (!model.IsObject() || !model.GetMember("nextCustomId", &next) || !next.IsNumber() ||
        !model.GetMember("sliders", &rows) || !rows.IsArray()) return {};
    const auto i = addonRow(id, next.GetNumber(), rows.GetArraySize());
    if (!i || !rows.GetElement(*i, &row) || !row.IsObject() ||
        !row.GetMember("addon", &addon) || !addon.IsBool() || !addon.GetBool() ||
        !row.GetMember("id", &rowID) || !rowID.IsNumber() || rowID.GetNumber() != id ||
        !row.GetMember("callback", &callback) || !callback.IsString() || !callback.GetString()) return {};
    return callback.GetString();
}

template <class Part>
Part* selectHeadPart(std::span<Part* const> slots, double value, Part* current, Part* fallback)
{
    // The reset slot is separate from the array. SKEE only resets an existing
    // head part when a race default for this sex is available.
    if (value == -1) return current ? fallback : nullptr;
    const auto index = unsignedId(value);
    return index && *index < slots.size() ? slots[*index] : nullptr;
}

// Accept both CommonLib's menu data and plain test fixtures. Resolve the
// current race on every call, since changing race rebuilds the arrays.
template <class MenuData>
[[nodiscard]] auto nativeSlider(const MenuData& data, std::uint32_t sex, double id)
    -> decltype(&data.sliderData[0][0].sliders[0])
{
    const auto index = unsignedId(id);
    if (!index || sex >= std::size(data.sliderData)) {
        return nullptr;
    }
    const auto& races = data.sliderData[sex];
    if (data.unk188 >= races.size()) {
        return nullptr;
    }
    const auto& sliders = races[static_cast<std::uint32_t>(data.unk188)].sliders;
    return *index < sliders.size() ? &sliders[*index] : nullptr;
}

template <class Slots, class Visitor>
void visitParts(const Slots& slots, Visitor visit)
{
    // The menu passes this index back to the game's vanilla slider callback.
    // Compacting or sorting would cause the wrong part to be applied.
    for (std::uint32_t i = 0; i < slots.size(); ++i) {
        if (slots[i]) {
            visit(i, *slots[i]);
        }
    }
}

[[nodiscard]] inline std::string partLabel(std::string_view name, std::string_view editorId, bool rich=false)
{
    if (name.empty()) {
        return std::string(editorId);
    }
    if (editorId.empty() || lower(name) == lower(editorId)) {
        return std::string(name);
    }
    if (rich) return std::string(name)+" <font size='14' color='#666666'>["+std::string(editorId)+"]</font>";
    return std::string(name) + " [" + std::string(editorId) + "]";
}

}  // namespace orm
