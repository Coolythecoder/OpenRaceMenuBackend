// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "obm/Core.h"

namespace obm {
// Rotate authored normals, tangents and bitangents with the local surface.
// The inputs use one full SSE vertex stream and global triangle indices.
// Unsupported streams are left untouched. Returns vertices updated.
std::size_t shade(std::span<const std::uint8_t> original,std::span<std::uint8_t> deformed,
    std::uint64_t descriptor,std::uint32_t vertices,std::span<const std::uint16_t> indices,
    std::span<const std::int32_t> locked={});
}  // namespace obm
