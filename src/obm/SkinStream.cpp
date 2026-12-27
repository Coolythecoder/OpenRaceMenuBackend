// SPDX-License-Identifier: GPL-3.0-or-later
#include "obm/SkinStream.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <unordered_map>

namespace obm {
namespace {
using Byte = std::uint8_t;

Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 operator*(Vec3 a, float f) { return {a.x * f, a.y * f, a.z * f}; }
float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 cross(Vec3 a, Vec3 b)
{
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
bool normalize(Vec3& v)
{
    const float n = dot(v, v);
    if (!(n > 1.e-20F && std::isfinite(n))) return false;
    v = v * (1.F / std::sqrt(n));
    return true;
}
void validate(Vec3 v)
{
    if (!(dot(v, v) < 1.e14F)) throw Error("Invalid mesh coordinates");
}
template<class T>
T read(const Byte* p)
{
    T value;
    std::memcpy(&value, p, sizeof value);
    return value;
}
float unpackHalf(const Byte* p) { return halfToFloat(read<std::uint16_t>(p)); }
Vec3 position(const Byte* p, bool full)
{
    if (full) return {read<float>(p), read<float>(p + 4), read<float>(p + 8)};
    return {unpackHalf(p), unpackHalf(p + 2), unpackHalf(p + 4)};
}
Byte component(float x)
{
    return static_cast<Byte>(std::lround((std::clamp(x, -1.F, 1.F) + 1.F) * 127.5F));
}
void pack(Byte* p, Vec3 v)
{
    p[0] = component(v.x);
    p[1] = component(v.y);
    p[2] = component(v.z);
}

using Cell = std::array<std::int64_t, 3>;
struct HashCell {
    std::size_t operator()(const Cell& c) const noexcept
    {
        std::size_t h = 0;
        for (const auto x : c) h ^= std::hash<std::int64_t>{}(x) + 0x9e3779b9U + (h << 6) + (h >> 2);
        return h;
    }
};

// Position comparison is in game units (the reference uses 1e-4 at 0.1 scale).
// A cell is twice that tolerance. Only the nearer boundary on each axis can
// contain another match. Group by direction as well to retain sharp edges.
void smoothSeams(std::span<const Vec3> points, std::vector<Basis>& frame)
{
    std::unordered_map<Cell, std::vector<std::size_t>, HashCell> cells;
    cells.reserve(points.size());
    std::vector<std::size_t> group(points.size());
    std::vector<Vec3> sums(points.size());
    for (std::size_t i = 0; i < points.size(); ++i) {
        if (!frame[i].valid) continue;
        const Vec3 p = points[i];
        const std::array<double, 3> scaled{p.x * 500., p.y * 500., p.z * 500.};
        Cell cell{}, delta{};
        for (std::size_t j = 0; j < 3; ++j) {
            const auto v = std::floor(scaled[j]);
            cell[j] = static_cast<std::int64_t>(v);
            delta[j] = (scaled[j] - v < .5) ? -1 : 1;
        }
        std::size_t first = i;
        for (unsigned mask = 0; mask < 8 && first == i; ++mask) {
            auto key = cell;
            for (unsigned j = 0; j < 3; ++j)
                if (mask & (1U << j)) key[j] += delta[j];
            auto found = cells.find(key);
            if (found == cells.end()) continue;
            for (const auto g : found->second) {
                const auto diff = p - points[g];
                if (std::abs(diff.x) < .001F && std::abs(diff.y) < .001F && std::abs(diff.z) < .001F &&
                    dot(frame[g].normal, frame[i].normal) > .5F) {
                    first = g;
                    break;
                }
            }
        }
        if (first == i) cells[cell].push_back(i);
        group[i] = first;
        sums[first] = sums[first] + frame[i].normal;
    }
    for (std::size_t i = 0; i < frame.size(); ++i) {
        if (!frame[i].valid) continue;
        auto n = sums[group[i]];
        if (normalize(n)) frame[i].normal = n;
    }
}
} // namespace

std::vector<Basis> surfaceBasis(std::span<const Vec3> points, std::span<const Vec2> uv,
    std::span<const std::uint16_t> indices, bool smooth)
{
    if (points.empty() || points.size() > 65535 || (!uv.empty() && uv.size() != points.size()) ||
        indices.empty() || indices.size() % 3 || indices.size() > 3 * 1024 * 1024)
        throw Error("Unsupported surface topology");
    for (auto p : points) validate(p);
    for (auto t : uv)
        if (!(std::abs(t.u) <= 65504.F && std::abs(t.v) <= 65504.F)) throw Error("Invalid surface UV");
    std::vector<Basis> result(points.size());
    for (std::size_t i = 0; i < indices.size(); i += 3) {
        const auto a = indices[i], b = indices[i + 1], c = indices[i + 2];
        if (std::max({a, b, c}) >= points.size()) throw Error("Triangle index out of bounds");
        const auto p = points[b] - points[a], q = points[c] - points[a];
        const auto n = cross(p, q);
        if (!(dot(n, n) > 1.e-20F)) continue;
        Vec3 t{}, s{};
        if (!uv.empty()) {
            const float u1 = uv[b].u - uv[a].u, u2 = uv[c].u - uv[a].u;
            const float v1 = uv[b].v - uv[a].v, v2 = uv[c].v - uv[a].v;
            const float det = u1 * v2 - u2 * v1;
            if (std::abs(det) > 1.e-12F) {
                const float sign = std::copysign(1.F, det);
                t = (q * u1 - p * u2) * sign;
                s = (p * v2 - q * v1) * sign;
                if (!normalize(t) || !normalize(s)) t = s = {};
            }
        }
        for (auto index : {a, b, c}) {
            auto& frame = result[index];
            frame.normal = frame.normal + n;
            frame.tangent = frame.tangent + t;
            frame.bitangent = frame.bitangent + s;
        }
    }
    for (auto& v : result) v.valid = normalize(v.normal);
    if (smooth) smoothSeams(points, result);
    for (auto& v : result) {
        if (!v.valid) continue;
        const auto n = v.normal;
        auto t = v.tangent - n * dot(v.tangent, n);
        if (!normalize(t)) {
            // Degenerate UVs have no unique direction. Pick a stable, orthogonal basis.
            t = Vec3{n.y, n.z, n.x};
            t = t - n * dot(n, t);
            if (!normalize(t)) {
                t = cross(n, std::abs(n.z) < .8F ? Vec3{0, 0, 1} : Vec3{1, 0, 0});
                if (!normalize(t)) { v.valid = false; continue; }
            }
        }
        const auto b = cross(n, t);
        v.tangent = t;
        v.bitangent = dot(b, v.bitangent) < 0 ? b * -1.F : b;
    }
    return result;
}

SkinStream::SkinStream(std::uint64_t descriptor, std::uint32_t vertices) : descriptor_(descriptor)
{
    const auto flags = descriptor >> 44;
    if (!vertices || vertices > 65535 || !(flags & 64) || (flags & ~std::uint64_t{0x57f}) ||
        ((flags & 16) && !(flags & 8))) throw Error("Unsupported skinned vertex flags");
    packedStride_ = static_cast<unsigned>(descriptor & 15) * 4;
    separate_ = !(flags & 1);
    const auto dynamicSize = (descriptor >> 4) & 15;
    if (dynamicSize != (separate_ ? 4u : 0u)) throw Error("Conflicting dynamic position descriptor");
    const auto offset = [&](unsigned i) { return static_cast<unsigned>((descriptor >> (i * 4 + 2)) & 0x3c); };
    unsigned words{};
    for (unsigned i = 1; i <= 8; ++i) if (flags & (1ULL << i)) words += i == 6 ? 3 : 1;
    if (words * 4 > packedStride_) throw Error("Truncated vertex attributes");
    const auto positionSize = packedStride_ - words * 4;
    // Skyrim SE frequently clears VF_FULLPREC even on full float streams.
    // Only use half XYZ if the exact stride and every attribute offset agree.
    if (separate_ ? positionSize != 0 : (positionSize != 16 && (positionSize != 8 || (flags & 0x400))))
        throw Error("Unsupported position encoding");
    unsigned next = positionSize;
    for (unsigned i = 1; i <= 8; ++i) {
        if (!(flags & (1ULL << i))) continue;
        if (offset(i) != next) throw Error("Overlapping or noncanonical vertex attributes");
        next += i == 6 ? 12u : 4u;
    }
    const unsigned prefix = separate_ ? 16 : 0;
    layout_ = {vertices, packedStride_ + prefix, 0, positionSize != 8, (flags & 2) != 0,
               (flags & 2) ? offset(1) + prefix : 0};
    normal_ = (flags & 8) ? offset(3) + prefix : 0;
    tangent_ = (flags & 16) ? offset(4) + prefix : 0;
    if (!separate_) ranges_[0]={0,tangents() ? positionSize : (positionSize*3/4)};
    if (layout_.hasUV) ranges_[1]={offset(1),4};
    if (normals()) ranges_[2]={offset(3),tangents() ? 8u : 3u};
}

void PartitionStreams::add(std::span<const Byte> first,std::span<const Byte> current)
{
    if (groups_.size()>=128 || first.size()!=format.packedBytes() || current.size()!=first.size())
        throw Error("Invalid partition stream dimensions");
    if (first.data()==current.data() || !std::memcmp(first.data(),current.data(),first.size())) {
        groups_.push_back(0);
        return;
    }
    if (groups_.empty()) throw Error("Missing primary partition");
    for (std::size_t i=0;i<private_.size();++i) {
        if (!std::memcmp(current.data(),private_[i].data(),current.size())) {
            groups_.push_back(i+1);
            return;
        }
    }
    constexpr auto limit=32u*1024u*1024u;
    if ((private_.size()+1)*first.size()>limit) throw Error("Private partition budget exceeded");
    for (std::size_t pos=0;pos<first.size();pos+=format.packedStride_) {
        for (const auto field:format.ranges_)
            if (field.size && std::memcmp(first.data()+pos+field.offset,current.data()+pos+field.offset,field.size))
                throw Error("Partition geometry or shading differs");
    }
    private_.emplace_back(current.begin(),current.end());
    groups_.push_back(private_.size());
}

std::size_t PartitionStreams::group(std::size_t part) const
{
    if (part>=groups_.size()) throw Error("Invalid partition ordinal");
    return groups_[part];
}

bool PartitionStreams::matches(std::size_t part,std::span<const Byte> joinedFirst,
    std::span<const Byte> live) const
{
    const auto g=group(part);
    if (!g) return format.matchesPacked(joinedFirst,live);
    return live.size()==format.packedBytes() && !std::memcmp(private_[g-1].data(),live.data(),live.size());
}

std::vector<Bytes> PartitionStreams::project(std::span<const Byte> edited) const
{
    if (groups_.empty() || edited.size()!=format.packedBytes()) throw Error("Invalid edited partition");
    auto outputs=private_;
    for (auto& out:outputs)
        for (std::size_t pos=0;pos<edited.size();pos+=format.packedStride_)
            for (const auto field:format.ranges_)
                if (field.size) std::memcpy(out.data()+pos+field.offset,edited.data()+pos+field.offset,field.size);
    return outputs;
}

Bytes SkinStream::join(std::span<const Byte> packed, std::span<const Byte> dynamicData) const
{
    if (packed.size() != packedBytes() || dynamicData.size() != dynamicBytes())
        throw Error("Skin stream size mismatch");
    if (!separate_) return {packed.begin(), packed.end()};
    Bytes joined(packed.size() + dynamicData.size());
    for (std::size_t i = 0; i < layout_.vertices; ++i) {
        auto* row = joined.data() + i * layout_.stride;
        std::memcpy(row, dynamicData.data() + i * 16, 16);
        std::memcpy(row + 16, packed.data() + i * packedStride_, packedStride_);
    }
    return joined;
}

bool SkinStream::matchesPacked(std::span<const Byte> joined,std::span<const Byte> packed) const
{
    if (packed.size()!=packedBytes() || joined.size()!=packedBytes()+dynamicBytes()) return false;
    if (!separate_) return std::memcmp(joined.data(),packed.data(),packed.size())==0;
    for (std::size_t i=0;i<layout_.vertices;++i)
        if (std::memcmp(joined.data()+i*layout_.stride+16,packed.data()+i*packedStride_,packedStride_)) return false;
    return true;
}

SkinStream::Parts SkinStream::split(std::span<const Byte> joined) const
{
    if (joined.size() != packedBytes() + dynamicBytes()) throw Error("Incomplete skin stream");
    if (!separate_) return {{joined.begin(), joined.end()}, {}};
    Parts parts{Bytes(packedBytes()), Bytes(dynamicBytes())};
    for (std::size_t i = 0; i < layout_.vertices; ++i) {
        const auto* row = joined.data() + i * layout_.stride;
        std::memcpy(parts.positions.data() + i * 16, row, 16);
        std::memcpy(parts.packed.data() + i * packedStride_, row + 16, packedStride_);
    }
    return parts;
}

std::size_t morphCacheAllowance(std::size_t limit,std::size_t used,std::size_t retiring,
    std::size_t history,std::size_t positions)
{
    if (used>limit || retiring>used) throw Error("Invalid body baseline accounting");
    const auto available=limit-(used-retiring);
    if (history>available || positions>available-history)
        throw Error("Body baseline budget exhausted");
    return available-history-positions;
}

std::array<SkinStream::Range,10> SkinStream::morphFields() const
{
    // The constructor validated the canonical order and sizes. A shape
    // callback may also change skin, color or eye data. Treat independent
    // channels separately, including the pad byte beside a normal-only row.
    std::array<Range,10> fields{};
    std::size_t count{};
    unsigned cursor{};
    const auto add=[&](unsigned size) {
        fields[count++]={cursor,size};
        cursor+=size;
    };
    const auto flags=descriptor_>>44;
    const auto unit=layout_.fullPrecision ? 4u : 2u;
    add(3*unit);
    add(unit);
    if (layout_.hasUV) add(4);
    if (flags&4) add(4);
    if (tangents()) add(8);
    else if (normals()) { add(3); add(1); }
    if (flags&32) add(4);
    add(8); // bone weights
    add(4); // bone indices
    if (flags&256) add(4);
    if (cursor!=layout_.stride) throw Error("Incomplete morph field layout");
    return fields;
}

MorphEdit SkinStream::trackMorph(std::span<const Byte> before,std::span<const Byte> applied) const
{
    if (before.size()!=packedBytes()+dynamicBytes() || before.size()!=applied.size())
        throw Error("Invalid morph tracking stream size");
    MorphEdit edit;
    edit.descriptor_=descriptor_;
    edit.vertices_=layout_.vertices;
    const auto fields=morphFields();
    edit.fields_.resize(layout_.vertices);
    std::size_t total{};
    for (std::size_t i=0;i<layout_.vertices;++i) {
        const auto pos=i*layout_.stride;
        if (!std::memcmp(before.data()+pos,applied.data()+pos,layout_.stride)) continue;
        for (std::size_t index=0;index<fields.size();++index) {
            const auto [offset,size]=fields[index];
            if (!size) break;
            const auto start=pos+offset;
            if (std::memcmp(before.data()+start,applied.data()+start,size)) {
                edit.fields_[i]|=static_cast<std::uint16_t>(1u<<index);
                total+=2*size;
            }
        }
    }
    edit.pairs_.resize(total);
    std::size_t cursor{};
    for (std::size_t i=0;i<layout_.vertices;++i) {
        const auto mask=edit.fields_[i];
        if (!mask) continue;
        for (std::size_t index=0;index<fields.size();++index) {
            if (!(mask&(1u<<index))) continue;
            const auto [offset,size]=fields[index];
            const auto start=i*layout_.stride+offset;
            std::memcpy(edit.pairs_.data()+cursor,before.data()+start,size);
            std::memcpy(edit.pairs_.data()+cursor+size,applied.data()+start,size);
            cursor+=2*size;
        }
    }
    return edit;
}

Bytes SkinStream::restoreMorph(std::span<const Byte> current,const MorphEdit& edit,
    bool* alreadyRestored) const
{
    if (descriptor_!=edit.descriptor_ || layout_.vertices!=edit.vertices_ ||
        edit.fields_.size()!=layout_.vertices || current.size()!=packedBytes()+dynamicBytes())
        throw Error("Tracked body vertex layout changed");
    const auto fields=morphFields();
    Bytes neutral(current.begin(),current.end());
    bool reverted=false;
    std::size_t cursor{};
    for (std::size_t i=0;i<layout_.vertices;++i) {
        const auto mask=edit.fields_[i];
        if (!mask) continue;
        for (std::size_t index=0;index<fields.size();++index) {
            if (!(mask&(1u<<index))) continue;
            const auto [offset,size]=fields[index];
            if (!size || 2*size>edit.pairs_.size()-cursor)
                throw Error("Truncated body edit history");
            auto* live=neutral.data()+i*layout_.stride+offset;
            const auto* old=edit.pairs_.data()+cursor;
            const auto* published=old+size;
            if (!std::memcmp(live,published,size)) std::memcpy(live,old,size);
            else if (std::memcmp(live,old,size))
                throw Error("Another writer changed a tracked body vertex field");
            else reverted=true;
            cursor+=2*size;
        }
    }
    if (cursor!=edit.pairs_.size()) throw Error("Inconsistent body edit history");
    if (alreadyRestored) *alreadyRestored=reverted;
    return neutral;
}

std::size_t SkinStream::rebuild(std::span<Byte> joined, std::span<const std::uint16_t> triangles,
                              std::span<const std::int32_t> locked) const
{
    if (joined.size() != packedBytes() + dynamicBytes() || locked.size() > layout_.vertices)
        throw Error("Invalid shading inputs");
    if (!normals() || triangles.empty()) return 0;
    std::vector<bool> skip(layout_.vertices);
    for (auto index : locked) {
        if (index < 0 || static_cast<unsigned>(index) >= layout_.vertices) throw Error("Invalid locked normal");
        skip[index] = true;
    }
    std::vector<Vec3> points(layout_.vertices);
    std::vector<Vec2> uv(layout_.hasUV ? layout_.vertices : 0);
    for (std::size_t i = 0; i < points.size(); ++i) {
        const auto* row = joined.data() + i * layout_.stride;
        points[i] = position(row, layout_.fullPrecision);
        if (layout_.hasUV) uv[i] = {unpackHalf(row + layout_.uvOffset), unpackHalf(row + layout_.uvOffset + 2)};
    }
    const auto frames = surfaceBasis(points, uv, triangles);
    std::size_t written{};
    for (std::size_t i = 0; i < frames.size(); ++i) {
        const auto& basis = frames[i];
        if (skip[i] || !basis.valid) continue;
        auto* row = joined.data() + i * layout_.stride;
        pack(row + normal_, basis.normal);
        if (tangents()) {
            pack(row + tangent_, basis.tangent);
            const auto& bit = basis.bitangent;
            if (layout_.fullPrecision) std::memcpy(row + 12, &bit.x, 4);
            else {
                const auto half = floatToHalf(bit.x);
                std::memcpy(row + 6, &half, 2);
            }
            row[normal_ + 3] = component(bit.y);
            row[tangent_ + 3] = component(bit.z);
        }
        ++written;
    }
    return written;
}

// Keep a complete tangent frame together. Its fourth normal and tangent
// bytes encode bitangent Y and Z. X lives beside XYZ, sometimes in a
// different allocation. The fourth normal byte is opaque without tangents.
LightingEdit::Frame SkinStream::readLighting(const std::uint8_t* row) const
{
    LightingEdit::Frame frame{};
    std::memcpy(frame.data(),row+normal_,tangents() ? 4 : 3);
    if (tangents()) {
        std::memcpy(frame.data()+4,row+tangent_,4);
        std::memcpy(frame.data()+8,row+(layout_.fullPrecision ? 12 : 6),layout_.fullPrecision ? 4 : 2);
    }
    return frame;
}

LightingEdit SkinStream::trackLighting(std::span<const Byte> before,std::span<const Byte> after,
    const LightingEdit& previous) const
{
    if (!normals() || before.size()!=packedBytes()+dynamicBytes() || after.size()!=before.size())
        throw Error("Invalid lighting capture");
    const bool same=previous.descriptor==descriptor_ && previous.changes.size()==layout_.vertices;
    LightingEdit next;
    next.descriptor=descriptor_;
    next.changes.resize(layout_.vertices);
    for (std::size_t i=0;i<layout_.vertices;++i) {
        auto& edit=next.changes[i];
        const auto current=readLighting(before.data()+i*layout_.stride);
        edit.original=same && previous.changes[i].published==current ? previous.changes[i].original : current;
        edit.published=readLighting(after.data()+i*layout_.stride);
    }
    return next;
}

std::size_t SkinStream::restoreLighting(std::span<Byte> live,const LightingEdit& edit) const
{
    if (!normals() || live.size()!=packedBytes()+dynamicBytes() ||
        edit.descriptor!=descriptor_ || edit.changes.size()!=layout_.vertices)
        throw Error("Mismatched lighting restore");
    std::size_t restored{};
    for (std::size_t i=0;i<layout_.vertices;++i) {
        auto* row=live.data()+i*layout_.stride;
        const auto& change=edit.changes[i];
        if (change.original==change.published || readLighting(row)!=change.published) continue;
        std::memcpy(row+normal_,change.original.data(),tangents() ? 4 : 3);
        if (tangents()) {
            std::memcpy(row+tangent_,change.original.data()+4,4);
            std::memcpy(row+(layout_.fullPrecision ? 12 : 6),change.original.data()+8,layout_.fullPrecision ? 4 : 2);
        }
        ++restored;
    }
    return restored;
}

float SkinStream::displacement(std::span<const Byte> before, std::span<const Byte> after) const
{
    if (before.size() != packedBytes() + dynamicBytes() || before.size() != after.size())
        throw Error("Invalid displacement input");
    float squared{};
    for (std::size_t i = 0; i < layout_.vertices; ++i) {
        const auto a = position(before.data() + i * layout_.stride, layout_.fullPrecision);
        const auto b = position(after.data() + i * layout_.stride, layout_.fullPrecision);
        validate(a);
        validate(b);
        squared = std::max(squared, dot(a - b, a - b));
    }
    return std::sqrt(squared);
}
} // namespace obm
