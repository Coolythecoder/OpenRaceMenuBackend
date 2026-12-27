// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "obm/Core.h"
#include <algorithm>
#include <bit>
#include <cstdint>
#include <vector>

namespace obm {

// The caller owns both locks. A CPU job or external client must not hold
// up rendering. Reacquire in the original order, including on exceptions.
template<class Lock,class Work>
decltype(auto) outsideSceneLocks(Lock& renderer,Lock& skin,Work work)
{
    struct Resume {
        Lock& renderer;
        Lock& skin;
        ~Resume() {renderer.lock();skin.lock();}
    } resume{renderer,skin};
    skin.unlock();
    renderer.unlock();
    return work();
}

// A client can edit vertex contents in place. It cannot rebind a stream,
// change a layout or shorten the array out from under the next client.
// Compare the outer owner first, before dereferencing any saved address.
class PartitionBinding {
    struct Row {
        const void* buffer;
        const void* vertices;
        const void* gpu;
        const void* indices;
        const void* gpuIndices;
        const void* vertexMap;
        const void* triangles;
        const void* stripLengths;
        const void* bones;
        const void* weights;
        const void* bonePalette;
        std::uint64_t layout;
        std::uint64_t stream;
        std::uint32_t vertexCount;
        std::uint32_t triangleCount;
        std::uint32_t stripCount;
        std::uint32_t boneCount;
        std::uint32_t weightsPerVertex;
        bool operator==(const Row&) const = default;
    };
    static Row describe(const auto& part)
    {
        const auto* buffer=part.buffData;
        if (!buffer || !buffer->rawVertexData || !buffer->vertexBuffer)
            throw Error("Incomplete vertex stream binding");
        return {buffer,buffer->rawVertexData,buffer->vertexBuffer,buffer->rawIndexData,
            buffer->indexBuffer,part.vertexMap,part.triList,part.stripLengths,part.bones,part.weights,
            part.bonePalette,std::bit_cast<std::uint64_t>(part.vertexDesc),
            std::bit_cast<std::uint64_t>(buffer->vertexDesc),part.vertices,part.triangles,
            part.strips,part.numBones,part.bonesPerVertex};
    }
public:
    explicit PartitionBinding(const auto& skin)
        : table_(skin.partitions.data()), count_(skin.vertexCount)
    {
        if (!table_ || !count_ || count_>65535 || !skin.numPartitions || skin.numPartitions>128)
            throw Error("Invalid skin partition dimensions");
        rows_.reserve(skin.numPartitions);
        strips_.reserve(skin.numPartitions);
        for (std::uint32_t i=0;i<skin.numPartitions;++i) {
            const auto& part=skin.partitions[i];
            rows_.push_back(describe(part));
            auto& saved=strips_.emplace_back();
            if (part.strips) {
                if (!part.stripLengths) throw Error("Missing skin strip lengths");
                saved.assign(part.stripLengths,part.stripLengths+part.strips);
            }
        }
    }

    void verify(const auto& skin) const
    {
        if (table_!=skin.partitions.data() || count_!=skin.vertexCount || rows_.size()!=skin.numPartitions)
            throw Error("Morph callback replaced partition storage");
        for (std::uint32_t i=0;i<skin.numPartitions;++i) {
            const auto& part=skin.partitions[i];
            if (rows_[i].buffer!=part.buffData || rows_[i]!=describe(part))
                throw Error("Morph callback changed vertex stream binding");
            if (!strips_[i].empty() && !std::equal(strips_[i].begin(),strips_[i].end(),part.stripLengths))
                throw Error("Morph callback changed strip topology");
        }
    }

    // The same full CPU stream can back several private partitions. A
    // partial overlap or any overlap with the source is never safe.
    void requirePrivate(const PartitionBinding& source,std::size_t bytes) const
    {
        if (table_==source.table_ || count_!=source.count_ || rows_.size()!=source.rows_.size() || !bytes)
            throw Error("Skin copy did not isolate partition storage");
        const auto overlaps=[bytes](const Row& x,const Row& y) {
            const auto a=reinterpret_cast<std::uintptr_t>(x.vertices);
            const auto b=reinterpret_cast<std::uintptr_t>(y.vertices);
            return (a>b ? a-b : b-a)<bytes;
        };
        for (std::size_t i=0;i<rows_.size();++i) {
            const auto& copy=rows_[i];
            const auto& original=source.rows_[i];
            if (copy.stream!=original.stream || copy.layout!=original.layout ||
                copy.vertexCount!=original.vertexCount || copy.triangleCount!=original.triangleCount ||
                copy.boneCount!=original.boneCount || copy.weightsPerVertex!=original.weightsPerVertex ||
                strips_[i]!=source.strips_[i])
                throw Error("Skin copy changed vertex layout or topology");
            for (const auto& row:source.rows_)
                if (row.buffer==copy.buffer || overlaps(row,copy))
                    throw Error("Skin copy shares source vertex data");
            for (std::size_t j=0;j<i;++j)
                if (rows_[j].vertices!=copy.vertices && overlaps(rows_[j],copy))
                    throw Error("Overlapping private vertex streams");
        }
    }
private:
    const void* table_;
    std::uint32_t count_;
    std::vector<Row> rows_;
    std::vector<std::vector<std::uint16_t>> strips_;
};
} // namespace obm
