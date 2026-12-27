#pragma once

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace orm {

inline std::string_view trim(std::string_view value)
{
    constexpr auto space = " \r\t\n";
    const auto first = value.find_first_not_of(space);
    return first == value.npos ? std::string_view{} :
        value.substr(first, value.find_last_not_of(space) - first + 1);
}

inline std::vector<std::string_view> split(std::string_view value, char delimiter)
{
    std::vector<std::string_view> values;
    for (;;) {
        const auto end = value.find(delimiter);
        values.push_back(trim(value.substr(0, end)));
        if (end == value.npos) break;
        value.remove_prefix(end + 1);
    }
    return values;
}

inline std::string lower(std::string_view name)
{
    std::string s(name);
    for (char& c : s) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    return s;
}

inline std::optional<float> real(std::string_view text)
{
    auto s = trim(text);
    if (s.starts_with('+')) s.remove_prefix(1);
    if (s.empty()) return {};
    float n{};
    const auto [end, err] = std::from_chars(s.data(), s.data() + s.size(), n);
    if (err != std::errc{} || end != s.data() + s.size() || !std::isfinite(n)) return {};
    return n;
}

inline std::optional<std::uint32_t> natural(std::string_view text, int base = 10)
{
    auto s = trim(text);
    if (s.starts_with("0x") || s.starts_with("0X")) {
        base = 16;
        s.remove_prefix(2);
    }
    if (s.empty() || base < 2 || base > 36) return {};
    std::uint32_t n{};
    const auto [end, err] = std::from_chars(s.data(), s.data() + s.size(), n, base);
    if (err != std::errc{} || end != s.data() + s.size()) return {};
    return n;
}

template<class F>
void eachLine(std::string_view text, F consume)
{
    if (text.starts_with("\xEF\xBB\xBF")) text.remove_prefix(3);
    while (!text.empty()) {
        const auto end = text.find('\n');
        const auto line = trim(text.substr(0, end));
        if (!line.empty() && line.size() <= 65535 && line.front() != ';' && line.front() != '#' &&
            !line.starts_with("//") && !line.contains('\0')) {
            consume(line);
        }
        if (end == text.npos) break;
        text.remove_prefix(end + 1);
    }
}

}  // namespace orm
