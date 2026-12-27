#pragma once

#include <array>
#include <cstdint>

namespace orm::sculpt {
struct Range {
    bool operator==(const Range&) const = default;
    float value{}, minimum{}, maximum{}, step{};
    std::array<float,3> limits() const {return {minimum,maximum,step};}
    bool contains(float f) const {return f >= minimum && f <= maximum;}
};
struct BrushSettings {
    bool operator==(const BrushSettings&) const = default;
    Range radius{0.5F,0.01F,2.F,0.01F};
    Range strength{0.01F,0.001F,1.F,0.001F};
    Range falloff{1.F,0.F,1.F,0.001F};
};
struct Settings {
    bool operator==(const Settings&) const = default;
    float panSpeed{0.01F}, fov{45};
    std::uint32_t width{1024}, height{1024};
    std::array<float,4> background{};
    std::array<float,3> offset{};
    bool drawPoint{true}, drawRadius{true};
    std::array<BrushSettings,6> brushes{};
    Settings()
    {
        // Order matches Tool, which puts Move before Smooth.
        for (unsigned i : {0U,1U}) {
            brushes[i].strength = {};
            brushes[i].falloff = {};
        }
        brushes[5].strength.value = 0.05F;
    }
};
}  // namespace orm::sculpt
