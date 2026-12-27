// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "obm/SkinStream.h"

namespace obm {

// One joined snapshot from each skin. A result always uses the high mesh's
// vertex order, UVs, bone data and other attributes. Only XYZ is blended.
struct WeightMesh {
    const SkinStream& format;
    std::span<const std::uint8_t> vertices;
    std::span<const std::uint16_t> indices;
};
// Valid source models can still be unsuitable counterparts. In that case
// the engine retains the high model. Invalid stream data remains an error.
struct WeightMismatch : Error { using Error::Error; };
enum class WeightMatch { indexed, diagonal, remapped, seams };
struct WeightResult {
    Bytes vertices;
    WeightMatch match{};
};
WeightResult blendPair(const WeightMesh& low,const WeightMesh& high,float weight);

// Dynamic XYZ and bitangent X live outside the private skin partition.
// A clone must not alias either model's float4 storage, even partially.
bool privatePositions(const void* clone,const void* original,std::size_t size);
bool privatePositions(const void* clone,const void* original,const void* low,std::size_t size);
} // namespace obm
