// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cmath>
#include <cstdint>
#include <optional>

namespace orm {

// ActionScript passes numbers as doubles. In particular, the Sex slider uses
// -1 and must never be looked up in the race's array of native sliders.
[[nodiscard]] inline std::optional<std::uint32_t> unsignedId(double number)
{
    if (!(number >= 0 && number <= UINT32_MAX) ||
        std::trunc(number) != number) {
        return std::nullopt;
    }
    return static_cast<std::uint32_t>(number);
}

// AS2 bitwise operations produce a signed 32-bit Number. Preserve the
// same bits for form IDs and packed colors. Array indices stay unsigned.
[[nodiscard]] inline std::optional<std::uint32_t> movieBits(double number)
{
    if (!(number>=INT32_MIN && number<=UINT32_MAX) || std::trunc(number)!=number) return {};
    return static_cast<std::uint32_t>(static_cast<std::int64_t>(number));
}

}  // namespace orm
