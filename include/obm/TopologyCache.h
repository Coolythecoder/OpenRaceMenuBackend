// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

namespace obm {
// Cache a validated draw list only for immutable buffers. Owning a COM
// reference prevents address reuse between two scene updates. Raw skin
// partition, strip and geometry pointers never enter the cache.
template<class Buffer>
class TopologyCache {
    struct Release {
        void operator()(Buffer* value) const noexcept { value->Release(); }
    };
    struct Draw {
        std::unique_ptr<Buffer,Release> buffer;
        std::uint32_t triangles{};
        std::uint32_t strips{};
    };
    using Indices=std::vector<std::uint16_t>;
    std::uint32_t vertices_{};
    std::vector<Draw> draws_;
    Indices lengths_,indices_;
public:
    const Indices& indices() const { return indices_; }
    std::size_t memory() const {
        return draws_.capacity()*sizeof(Draw)+(indices_.capacity()+lengths_.capacity())*sizeof(std::uint16_t);
    }
    bool matches(const auto& skin) const {
        if (indices_.empty() || !skin.partitions.data() || vertices_!=skin.vertexCount ||
            draws_.size()!=skin.numPartitions) return false;
        std::size_t offset{};
        for (std::size_t i=0;i<draws_.size();++i) {
            const auto& part=skin.partitions[static_cast<std::uint32_t>(i)];
            const auto& saved=draws_[i];
            if (!part.buffData || part.buffData->indexBuffer!=saved.buffer.get() ||
                part.triangles!=saved.triangles || part.strips!=saved.strips) return false;
            if (part.strips && (!part.stripLengths ||
                !std::equal(lengths_.data()+offset,lengths_.data()+offset+part.strips,part.stripLengths))) return false;
            offset+=part.strips;
        }
        return true;
    }

    // Make a candidate before the publication point. An unavailable or
    // mutable draw is still valid for this frame, just never reused.
    static TopologyCache capture(const auto& skin,Indices&& indices,auto immutable) {
        if (indices.empty() || !skin.vertexCount || skin.vertexCount>65535 || !skin.numPartitions ||
            skin.numPartitions>128 || !skin.partitions.data()) return {};
        TopologyCache next;
        next.vertices_=skin.vertexCount;
        next.draws_.reserve(skin.numPartitions);
        std::size_t lengths{};
        for (std::uint32_t i=0;i<skin.numPartitions;++i) {
            const auto& part=skin.partitions[i];
            auto* buffer=part.buffData ? part.buffData->indexBuffer : nullptr;
            if (!buffer || !part.triangles || (part.strips && !part.stripLengths) ||
                !immutable(buffer)) return {};
            lengths+=part.strips;
            if (lengths>1024u*1024u) return {};
            auto& draw=next.draws_.emplace_back();
            buffer->AddRef();
            draw.buffer.reset(buffer);
            draw.triangles=part.triangles;
            draw.strips=part.strips;
        }
        next.lengths_.reserve(lengths);
        for (std::uint32_t i=0;i<skin.numPartitions;++i) {
            const auto& part=skin.partitions[i];
            if (part.strips)
                next.lengths_.insert(next.lengths_.end(),part.stripLengths,part.stripLengths+part.strips);
        }
        next.indices_=std::move(indices);
        return next;
    }
};
} // namespace obm
