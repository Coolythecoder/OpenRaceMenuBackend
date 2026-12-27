// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace obm {
struct IndexRead {
    std::uint32_t words{};
    bool strips{};
};

// A renderer can retain NiSkinPartition strip metadata but upload a triangle
// list. Only choose a representation when the declared counts and actual
// byte width agree. D3D buffers may have 32-bit padding.
inline std::optional<IndexRead> indexRead(std::uint32_t width,std::uint32_t triangles,
    std::span<const std::uint16_t> lengths)
{
    if (!triangles || triangles>65535 || lengths.size()>65535) return {};
    const auto fits=[width](std::uint32_t count) {
        const auto bytes=2U*count;
        return width==bytes || width==((bytes+3U)&~3U);
    };
    const bool list=fits(3*triangles);
    if (lengths.empty()) {
        if (!list) return {};
        return IndexRead{3*triangles,false};
    }
    std::uint32_t count{};
    for (const auto length:lengths) {
        if (length<3 || count+length>3U*65535U) return {};
        count+=length;
    }
    if (count-2*lengths.size()<triangles) return {};
    if (fits(count)) {
        if (list && count!=3*lengths.size()) return {};
        return IndexRead{count,true};
    }
    if (list) return IndexRead{3*triangles,false};
    return {};
}

// Reset winding at each boundary. Degenerate connectors still advance the
// parity of the next face. Accept counts including or excluding connectors.
inline std::vector<std::uint16_t> stripTriangles(std::span<const std::uint16_t> source,
    std::span<const std::uint16_t> lengths,std::uint32_t triangles,std::uint32_t vertices)
{
    if (!vertices || vertices>65535 || !triangles || triangles>65535 || lengths.empty() ||
        lengths.size()>65535 || source.size()>3U*65535U ||
        std::ranges::any_of(source,[vertices](auto i){return i>=vertices;})) return {};
    std::vector<std::uint16_t> result;
    result.reserve(triangles*3U);
    std::size_t consumed{};
    for (const auto n:lengths) {
        if (n<3 || n>source.size()) return {};
        for (std::size_t i=2;i<n;++i) {
            ++consumed;
            auto a=source[i-2],b=source[i-1],c=source[i];
            if (a==b || b==c || a==c) continue;
            if (result.size()>=3U*triangles) return {};
            if (i&1) std::swap(a,b);
            result.insert(result.end(),{a,b,c});
        }
        source=source.subspan(n);
    }
    if (!source.empty() || (consumed!=triangles && result.size()!=3U*triangles)) return {};
    return result;
}
} // namespace obm
