#pragma once

#include <string>
#include <string_view>

namespace orm::menu {

// The movie bypasses its English fallback for strings beginning with '$'.
// Keep real translation keys intact. Only the visible column may change.
inline std::string displayLabel(std::string_view label, bool implicitKey, auto&& translated)
{
    if (label.empty() || (!implicitKey && !label.starts_with('$'))) return std::string(label);
    while (label.starts_with('$')) label.remove_prefix(1);
    if (label.empty()) return "$";
    auto key = "$" + std::string(label);
    return translated(key) ? key : std::string(label);
}

inline std::string displayRow(std::string_view row, bool category, auto&& translated)
{
    const auto delimiter = row.find(";;");
    if (delimiter == row.npos) return std::string(row);
    const auto start = category ? delimiter + 2 : 0;
    const auto end = row.find(";;", start);
    if (end == row.npos || !row.substr(start).starts_with('$')) return std::string(row);
    auto label = displayLabel(row.substr(start,end-start), false, translated);
    return std::string(row.substr(0,start)) + label + std::string(row.substr(end));
}

}  // namespace orm::menu
