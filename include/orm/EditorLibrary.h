// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace orm::editor::library {

enum class Kind { look, sculpt };
enum class Save { written, exists };

// One per dialog owner. An overwrite is valid only for the exact document
// and replacement seen when the UI asked for confirmation.
struct Confirmation {
    std::filesystem::path path;
    std::uint32_t previous{},replacement{};
    bool operator==(const Confirmation&) const=default;
};

// Pass the game root and a stable race/sex identity. Names are UTF-8
// display names without an extension. Listing reads only checked headers.
[[nodiscard]] std::vector<std::string> list(const std::filesystem::path& root,
    Kind kind,std::string_view identity);
[[nodiscard]] std::string load(const std::filesystem::path& root,Kind kind,
    std::string_view identity,std::string_view name);
// A confirmed overwrite still requires a valid, matching document.
[[nodiscard]] Save save(const std::filesystem::path& root,Kind kind,
    std::string_view identity,std::string_view name,std::string_view bytes,bool overwrite,Confirmation* prompt=nullptr);

} // namespace orm::editor::library
