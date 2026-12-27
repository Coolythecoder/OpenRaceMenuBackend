#pragma once

#include "orm/Preset.h"
#include "orm/Cosave.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>
#include <limits>
#include <set>
#include <stdexcept>

namespace orm::detail {

using Json = nlohmann::json;
constexpr std::uint32_t signature = 0x45534b53;

inline void require(bool ok, const char* reason)
{
    if (!ok) {
        throw std::invalid_argument(reason);
    }
}

inline double number(const Json& value, double min, double max)
{
    require(value.is_number(), "Expected a preset number");
    const auto n = value.get<double>();
    require(n >= min && n <= max, "Preset number outside its supported range");
    return n;
}

inline std::uint32_t integer(const Json& value, std::uint32_t max = UINT32_MAX, bool allowSigned = false)
{
    const auto n = number(value, allowSigned ? INT32_MIN : 0, max);
    require(std::trunc(n) == n, "Fractional preset index or color");
    return static_cast<std::uint32_t>(static_cast<std::int64_t>(n));
}

inline std::string text(const Json& value, bool empty = false)
{
    const auto& s = value.get_ref<const std::string&>();
    require((empty || !s.empty()) && s.size() <= 1024 &&
        std::ranges::none_of(s, [](unsigned char c) { return c < 32; }), "Invalid preset string");
    return s;
}

inline bool pluginName(std::string_view s)
{
    return !s.empty() && s.size() <= 255 && s != "." && s != ".." &&
        s.find_first_of("/\\:*?\"<>|") == std::string_view::npos;
}

inline void checkTexture(std::string_view path)
{
    if (path.empty()) {
        return;
    }
    require(path.find_first_of(":*?\"<>|") == std::string_view::npos &&
        path.size() > 4 && path[path.size() - 4] == '.' &&
        std::string_view("dD").contains(path[path.size() - 3]) &&
        std::string_view("dD").contains(path[path.size() - 2]) &&
        std::string_view("sS").contains(path.back()), "Expected a relative DDS texture");
    while (true) {
        const auto end = path.find_first_of("/\\");
        const auto part = path.substr(0, end);
        require(!part.empty() && part.back() != '.' && part.back() != ' ', "Invalid tint texture path");
        if (end == path.npos) {
            break;
        }
        path.remove_prefix(end + 1);
    }
}

inline const Json& array(const Json& obj, const char* key, std::size_t limit)
{
    static const Json empty = Json::array();
    if (!obj.contains(key) || obj.at(key).is_null()) {
        return empty;
    }
    const auto& values = obj.at(key);
    require(values.is_array() && values.size() <= limit, "Invalid preset array type or size");
    return values;
}


inline Json parseJson(std::string_view bytes)
{
    require(!bytes.empty() && bytes.size() <= cosave::maxJson, "Invalid preset size");
    // Bound work during parsing, including ignored extensions such as sculpt meshes.
    std::size_t nodes = 0;
    return Json::parse(bytes, [&](int depth, Json::parse_event_t event, Json&) {
        require(depth < 64 || (depth == 64 && event == Json::parse_event_t::value),
            "Preset exceeds nesting limit");
        require(++nodes <= 2'000'000, "Preset exceeds element limit");
        return true;
    });
}

AppearanceData readExtras(const Json& root,bool preset=false);
Json writeExtras(const AppearanceData& extra);

}  // namespace orm::detail
