// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "orm/PresetFiles.h"

#include <chrono>
#include <fstream>
#include <iterator>

namespace test {
// Feed the bytes read from the exported file into DirectXTex in the caller.
inline std::string dumped(std::string_view source)
{
    namespace fs=std::filesystem;
    const auto stamp=std::chrono::steady_clock::now().time_since_epoch().count();
    auto root=fs::temp_directory_path()/("orm-tint-report-"+std::to_string(stamp));
    if (!fs::create_directory(root)) return {};
    struct Owned {
        const fs::path& root;
        ~Owned() {std::error_code ignored;fs::remove_all(root,ignored);}
    } cleanup{root};
    const auto path=orm::files::writeTintDump(root,"textures/armor/test.dds",source);
    if (!path) return {};
    std::ifstream in(root / *path,std::ios::binary);
    std::string data{std::istreambuf_iterator<char>(in),{}};
    return data==source ? data : std::string{};
}
}
