// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

namespace orm::skin {
// The editor and the preview companion read the same optional, loose
// skin.ini. Reject binary or oversized files before applying any fields.
// The section, key and value views are valid only during each callback.
template<class Callback>
bool read(const std::filesystem::path& skinPath, Callback callback)
{
    std::ifstream file(skinPath, std::ios::binary);
    if (!file) return false;
    constexpr std::size_t limit = 64 * 1024;
    std::string bytes(limit + 1, '\0');
    file.read(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    if (file.bad() || !file.eof()) return false;
    bytes.resize(static_cast<std::size_t>(file.gcount()));
    if (bytes.find('\0') != std::string::npos) return false;

    const auto trim = [](std::string_view field) {
        const auto start = field.find_first_not_of(" \t\r");
        return start == field.npos ? std::string_view{} :
            field.substr(start, field.find_last_not_of(" \t\r") - start + 1);
    };
    const auto lower = [](std::string_view field) {
        std::string result(field);
        for (auto& c : result) {
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        }
        return result;
    };
    std::string_view input(bytes);
    if (input.starts_with("\xEF\xBB\xBF")) input.remove_prefix(3);
    std::string section;
    while (!input.empty()) {
        const auto end = input.find('\n');
        auto line = input.substr(0, end);
        input.remove_prefix(end == input.npos ? input.size() : end + 1);
        line = trim(line.substr(0, line.find(';')));
        if (line.empty() || line.front() == '#') continue;
        if (line.front() == '[') {
            line = trim(line.substr(0, line.find('#')));
            section = line.back() == ']' ? lower(trim(line.substr(1, line.size() - 2))) : "";
            continue;
        }
        const auto equals = line.find('=');
        if (section.empty() || equals == line.npos) continue;
        const auto key = lower(trim(line.substr(0, equals)));
        auto value = trim(line.substr(equals + 1));
        // A leading hash can be a palette color. Later hashes begin comments.
        value = trim(value.substr(0, value.find('#', 1)));
        if (!key.empty() && !value.empty()) callback(std::string_view(section), std::string_view(key), value);
    }
    return true;
}
}  // namespace orm::skin
