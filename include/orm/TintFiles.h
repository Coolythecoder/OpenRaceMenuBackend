// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace orm::dyes {
inline constexpr auto tintRoot="SKSE/Plugins/NiOverride/TintData";

// Discovery uses the Data directory visible to the process. Open the
// returned paths through the game's resource manager, in this order.
std::vector<std::string> tintFiles(const std::filesystem::path& data);
} // namespace orm::dyes
