// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "orm/Preset.h"

#include <functional>

namespace orm::selection {

// Browser choices, independent of the native IPresetInterface flags. Shape
// groups include only identifiable vanilla sliders. Custom sliders travel
// together with the general face group, never by guessing at their names.
enum Field : std::uint32_t {
    face=1, hair=2, eyes=4, nose=8, lips=16, tints=32, sculpt=64,
    body=128, overlays=256, skin=512, transforms=1024, all=2047
};
inline constexpr std::uint32_t blendMask=face|eyes|nose|lips|sculpt|body;

// The saved ordinal in a .jslot is not PNAM. The engine supplies the actual
// type and the rebased form identity. An absent plugin yields nullopt. An
// invalid form in an installed plugin is an error, not a missing cosmetic.
struct ResolvedPart {
    std::uint32_t type{};
    std::string host;
    std::uint32_t formId{};
    std::string plugin;
    std::uint32_t vertices{};  // zero when no count is available
};
using Resolver=std::function<std::optional<ResolvedPart>(const FormKey&)>;

struct Result {
    Preset preset;
    std::vector<std::string> skipped;
};

// Build a complete document for the current race and sex. The caller must
// still validate the result against the live player before assigning it.
// Empty selections, unavailable selections and unsafe merges throw before
// either input or the player is modified.
[[nodiscard]] Result merge(const Preset& current,const Preset& incoming,
    std::uint32_t mask,const Resolver& resolve);

// Strip discrete fields before reviewing a partial-strength import. Only
// body owner dependencies and the live Sculpt hosts can affect this blend.
void numericSource(Preset& incoming);

// Interpolate supplied numeric channels from a fresh live capture. Partial
// strengths are 1..99. A full import uses merge and its usual checks.
[[nodiscard]] Result blend(const Preset& current,const Preset& incoming,
    std::uint32_t mask,const Resolver& resolve,std::uint32_t percent);

} // namespace orm::selection
