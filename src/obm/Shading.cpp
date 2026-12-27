// SPDX-License-Identifier: GPL-3.0-or-later
#include "obm/Shading.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace obm {
namespace {
using Byte=std::uint8_t;
using Index=std::uint16_t;
struct Vector {
    float x{},y{},z{};
    Vector operator+(Vector b) const {return {x+b.x,y+b.y,z+b.z};}
    Vector operator-(Vector b) const {return {x-b.x,y-b.y,z-b.z};}
    Vector operator*(float w) const {return {x*w,y*w,z*w};}
    float dot(Vector b) const {return x*b.x+y*b.y+z*b.z;}
    Vector cross(Vector b) const {return {y*b.z-z*b.y,z*b.x-x*b.z,x*b.y-y*b.x};}
    bool unit()
    {
        const float n=dot(*this);
        if (!(n>1.e-18f && std::isfinite(n))) return false;
        *this=*this*(1/std::sqrt(n));
        return true;
    }
    bool plausible() const
    {
        const auto n=dot(*this);
        return n>0.75f && n<1.25f;
    }
};
float unpack(Byte b) {return static_cast<float>(b)*(2.f/255)-1.f;}
Byte pack(float f) {return static_cast<Byte>(std::lround(std::clamp(f+1.f,0.f,2.f)*127.5f));}
Vector unpack3(const Byte* p) {return {unpack(p[0]),unpack(p[1]),unpack(p[2])};}
void pack3(Byte* p,Vector v) {p[0]=pack(v.x);p[1]=pack(v.y);p[2]=pack(v.z);}
float real(const Byte* p)
{
    float value;
    std::memcpy(&value,p,sizeof value);
    return value;
}
float half(const Byte* p)
{
    Index h;
    std::memcpy(&h,p,sizeof h);
    return halfToFloat(h);
}

struct Frame {
    Vector normal{},tangent{},bitangent{};
    bool finish()
    {
        if (!normal.unit()) return false;
        tangent=tangent-normal*normal.dot(tangent);
        if (tangent.unit()) bitangent=normal.cross(tangent);
        else tangent={};
        return true;
    }
};
struct Vertex {
    Vector position;
    float u{},v{};
    Frame frame;
};

// Accumulate area-weighted contributions. Keep the author's existing smoothing
// and UV splits by transferring the change in frame to the packed directions.
std::vector<Vertex> frames(std::span<const Byte> bytes,Layout layout,std::span<const Index> indices)
{
    std::vector<Vertex> vertices(layout.vertices);
    for (std::size_t i=0;i<vertices.size();++i) {
        auto& v=vertices[i];
        const auto* p=bytes.data()+i*layout.stride;
        v.position={real(p),real(p+4),real(p+8)};
        if (!(v.position.dot(v.position)<1.e14f)) return {};
        if (layout.hasUV) {
            v.u=half(p+layout.uvOffset);
            v.v=half(p+layout.uvOffset+2);
            if (!std::isfinite(v.u) || !std::isfinite(v.v)) return {};
        }
    }
    for (std::size_t i=0;i<indices.size();i+=3) {
        auto& a=vertices[indices[i]];
        auto& b=vertices[indices[i+1]];
        auto& c=vertices[indices[i+2]];
        auto p=b.position-a.position, q=c.position-a.position;
        const auto n=p.cross(q);
        Vector t{};
        if (layout.hasUV) {
            const float s=(b.u-a.u)*(c.v-a.v)-(c.u-a.u)*(b.v-a.v);
            if (std::abs(s)>1.e-12f) {
                t=p*(c.v-a.v)-q*(b.v-a.v);
                if (t.unit()) t=t*std::copysign(std::sqrt(n.dot(n)),s);
                else t={};
            }
        }
        for (auto* v : {&a,&b,&c}) {
            v->frame.normal=v->frame.normal+n;
            v->frame.tangent=v->frame.tangent+t;
        }
    }
    return vertices;
}

struct Rotation {
    Frame from,to;
    bool full{};
    Vector axis;
    float factor{};

    bool initialize()
    {
        if (!from.finish() || !to.finish()) return false;
        full=from.tangent.dot(from.tangent)>0.5f && to.tangent.dot(to.tangent)>0.5f;
        const float cosine=from.normal.dot(to.normal);
        if (cosine>0.999999f && (!full || from.tangent.dot(to.tangent)>0.999999f)) return false;
        if (!full) {
            if (cosine < -0.9999f) return false;
            axis=from.normal.cross(to.normal);
            factor=1.f/(1.f+cosine);
        }
        return true;
    }
    Vector turn(Vector v) const
    {
        if (full) return to.tangent*from.tangent.dot(v)+to.bitangent*from.bitangent.dot(v)+to.normal*from.normal.dot(v);
        const auto perpendicular=axis.cross(v);
        return v+perpendicular+axis.cross(perpendicular)*factor;
    }
};
} // namespace

std::size_t shade(std::span<const Byte> original,std::span<Byte> deformed,
    std::uint64_t descriptor,std::uint32_t vertices,std::span<const Index> indices,
    std::span<const std::int32_t> locked)
{
    if (indices.empty() || indices.size()%3 || indices.size()>3*1024*1024 ||
        original.size()!=deformed.size() || original.data()==deformed.data()) return 0;
    const auto flags=descriptor>>44;
    if (!(flags&8) || (flags & ~std::uint64_t{0x57f})) return 0;
    Layout layout;
    try {layout=skyrimSELayout(descriptor,vertices);} catch (const Error&) {return 0;}
    if (layout.stride*std::size_t(vertices)!=original.size()) return 0;
    const auto offset=[&](int i) {return static_cast<unsigned>((descriptor>>(i*4+2))&0x3c);};
    // Every enabled four-byte field must be distinct. Skinning uses 12 bytes.
    unsigned used=15;
    for (int i=1;i<=8;++i) {
        if (!(flags&(std::uint64_t{1}<<i))) continue;
        const auto start=offset(i);
        const auto size=i==6 ? 12u : 4u;
        const auto bits=((1u<<(size/4))-1)<<(start/4);
        if (start+size>layout.stride || (used&bits)) return 0;
        used|=bits;
    }
    if (!(used&16) || locked.size()>vertices ||
        std::ranges::any_of(indices,[&](auto i) {return i>=vertices;})) return 0;
    std::vector<bool> skip(vertices);
    for (auto index : locked) {
        if (index<0 || static_cast<unsigned>(index)>=vertices) return 0;
        skip[index]=true;
    }
    if (std::ranges::equal(original,deformed)) return 0;
    auto before=frames(original,layout,indices);
    auto after=frames(deformed,layout,indices);
    if (before.empty() || after.empty()) return 0;
    std::size_t changed{};
    const unsigned normal=offset(3),tangent=offset(4);
    for (std::size_t i=0;i<vertices;++i) {
        if (skip[i]) continue;
        Rotation rotation{before[i].frame,after[i].frame,false,{},0};
        if (!rotation.initialize()) continue;
        const auto* input=original.data()+i*layout.stride;
        auto* output=deformed.data()+i*layout.stride;
        auto n=unpack3(input+normal);
        if (!n.plausible()) continue;
        n=rotation.turn(n);
        if (!n.unit()) continue;
        if (flags&16) {
            auto t=unpack3(input+tangent);
            Vector b{real(input+12),unpack(input[normal+3]),unpack(input[tangent+3])};
            if (!t.plausible() || !b.plausible()) continue;
            t=rotation.turn(t);
            b=rotation.turn(b);
            if (!t.unit() || !b.unit()) continue;
            pack3(output+tangent,t);
            std::memcpy(output+12,&b.x,sizeof b.x);
            output[normal+3]=pack(b.y);
            output[tangent+3]=pack(b.z);
        }
        pack3(output+normal,n);
        ++changed;
    }
    return changed;
}
}  // namespace obm
