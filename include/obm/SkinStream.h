// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "obm/Core.h"

#include <array>

namespace obm {

struct Basis {
    Vec3 normal{}, tangent{}, bitangent{};
    bool valid{};
};

// Skyrim's packed tangent follows V. Bitangent follows U. A zero-area face
// contributes nothing, and a vertex without a valid normal retains its data.
std::vector<Basis> surfaceBasis(std::span<const Vec3> points, std::span<const Vec2> uv,
    std::span<const std::uint16_t> triangles, bool smooth = true);

// Exact changed fields for an actor's latest private body publication.
// Retain neither buffer addresses nor unrelated skin palette bytes.
class MorphEdit {
public:
    std::size_t memory() const {return fields_.capacity()*sizeof(std::uint16_t)+pairs_.capacity();}
    bool empty() const {return pairs_.empty();}
private:
    friend class SkinStream;
    std::uint64_t descriptor_{};
    std::uint32_t vertices_{};
    std::vector<std::uint16_t> fields_;
    Bytes pairs_;
};

// Replacing a record can grow or shrink its edit history. Determine the
// optional topology cache allowance before publishing any scene changes.
std::size_t morphCacheAllowance(std::size_t limit,std::size_t used,std::size_t retiring,
    std::size_t history,std::size_t positions);

struct LightingEdit {
    using Frame=std::array<std::uint8_t,12>;
    struct Change {Frame original,published;};
    std::uint64_t descriptor{};
    std::vector<Change> changes;
};

// Keep the two engine buffers separate outside the private working copy.
// Each dynamic vertex is XYZ and bitangent X in a separate float4.
class SkinStream {
public:
    SkinStream(std::uint64_t descriptor, std::uint32_t vertices);
    const Layout& layout() const { return layout_; }
    bool dynamic() const { return separate_; }
    // Four half-precision bone weights in the joined CPU stream.
    unsigned weightOffset() const { return unsigned((descriptor_>>28)&15)*4+(separate_ ? 16u : 0u); }
    bool weightCompatible(const SkinStream& other) const
    {
        // VF_FULLPREC can be absent on a full-width SSE position. Compare
        // decoded precision and all other attribute flags independently.
        return layout_.vertices==other.layout_.vertices && layout_.stride==other.layout_.stride &&
            layout_.fullPrecision==other.layout_.fullPrecision && layout_.positionOffset==other.layout_.positionOffset &&
            ((descriptor_^other.descriptor_)>>44 & ~0x400ULL)==0;
    }
    bool normals() const { return normal_ != 0; }
    bool tangents() const { return tangent_ != 0; }
    std::size_t packedBytes() const { return std::size_t(layout_.vertices) * packedStride_; }
    std::size_t dynamicBytes() const { return separate_ ? 16u * layout_.vertices : 0; }
    Bytes join(std::span<const std::uint8_t> packed, std::span<const std::uint8_t> dynamicData = {}) const;
    struct Parts { Bytes packed, positions; };
    Parts split(std::span<const std::uint8_t> joined) const;
    bool matchesPacked(std::span<const std::uint8_t> joined,std::span<const std::uint8_t> packed) const;
    std::size_t rebuild(std::span<std::uint8_t> joined, std::span<const std::uint16_t> triangles,
        std::span<const std::int32_t> locked = {}) const;
    MorphEdit trackMorph(std::span<const std::uint8_t> before,std::span<const std::uint8_t> applied) const;
    // Neutralize only our last changes. Reject an intervening write to the
    // same field rather than replacing another provider's data.
    Bytes restoreMorph(std::span<const std::uint8_t> current,const MorphEdit& edit,
        bool* alreadyRestored=nullptr) const;
    LightingEdit trackLighting(std::span<const std::uint8_t> before,std::span<const std::uint8_t> after,
        const LightingEdit& previous) const;
    std::size_t restoreLighting(std::span<std::uint8_t> live,const LightingEdit& edit) const;
    float displacement(std::span<const std::uint8_t> before, std::span<const std::uint8_t> after) const;
private:
    friend class PartitionStreams;
    // The only packed fields owned by deformation and lighting.
    struct Range { std::uint32_t offset{}, size{}; };
    std::array<Range,3> ranges_{};
    std::array<Range,10> morphFields() const;
    LightingEdit::Frame readLighting(const std::uint8_t* row) const;
    std::uint64_t descriptor_{};
    Layout layout_{};
    std::uint32_t packedStride_{}, normal_{}, tangent_{};
    bool separate_{};
};

// All partitions use global vertex numbering. Keep an exact independent
// snapshot only when a stream actually has private attributes (bone
// palette, extra UVs, colors or other opaque payload). Never conflate a
// different position, primary UV or tangent frame with a palette change.
class PartitionStreams {
public:
    explicit PartitionStreams(SkinStream stream) : format(stream) {}
    const SkinStream format;
    void add(std::span<const std::uint8_t> first,std::span<const std::uint8_t> current);
    std::size_t count() const {return groups_.size();}
    std::size_t group(std::size_t part) const;
    bool matches(std::size_t part,std::span<const std::uint8_t> joinedFirst,
        std::span<const std::uint8_t> live) const;
    // Group zero uses the supplied bytes. Nonzero groups use element g-1.
    std::vector<Bytes> project(std::span<const std::uint8_t> edited) const;
private:
    std::vector<std::size_t> groups_;
    std::vector<Bytes> private_;
};
} // namespace obm
