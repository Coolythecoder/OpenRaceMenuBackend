// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "Settings.h"
#include "SkinIni.h"
#include "TextUtil.h"

#include <charconv>

namespace orm::skin {
inline void apply(openrm::Settings& settings, const std::filesystem::path& ini)
{
    if (ini.filename() != "openrm.ini") return;
    read(ini.parent_path() / "skin.ini", [&](std::string_view section, std::string_view key, std::string_view value) {
        const auto flag = [&](bool& field) {
            if (value == "1" || openrm::text::iequals(value, "true")) field = true;
            if (value == "0" || openrm::text::iequals(value, "false")) field = false;
        };
        // Only these presentation settings belong to the skin. Invalid
        // overrides leave the player's value or the last valid override.
        if (section == "text") {
            if (key == "buppercasecategories") flag(settings.uppercaseCategories);
            else if (key == "buppercasetitles") flag(settings.uppercaseTitles);
            else if (key == "buppercasetabs") flag(settings.uppercaseTabs);
        } else if (section == "colors") {
            if (key == "bdiamondswatches") flag(settings.diamondSwatches);
        } else if (section == "thumbnails") {
            if (key == "sheadcolor") openrm::Settings::ParseColor(std::string(value), settings.thumbnailHead);
            else if (key == "shaircolor") openrm::Settings::ParseColor(std::string(value), settings.thumbnailHair);
            else if (key == "sbackgroundcolor") openrm::Settings::ParseColor(std::string(value), settings.thumbnailBackground);
        } else if (section == "bottombar") {
            const auto number = [&](auto& field, auto low, auto high) {
                decltype(low) parsed{};
                const auto end = value.data() + value.size();
                const auto result = std::from_chars(value.data(), end, parsed);
                if (result.ec == std::errc{} && result.ptr == end && parsed >= low && parsed <= high)
                    field = parsed;
            };
            if (key == "fbuttonscale") number(settings.bottomBarButtonScale, 0.5f, 2.0f);
            else if (key == "iwrapwidth") number(settings.bottomBarWrapWidth, 0, 1000000);
            else if (key == "irowspacing") number(settings.bottomBarRowSpacing, 0, 100);
        }
    });
}
}  // namespace orm::skin
