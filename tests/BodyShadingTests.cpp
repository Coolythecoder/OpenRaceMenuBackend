#include "obm/Shading.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <iostream>

namespace {
using namespace obm;
constexpr std::uint64_t descriptor=(0x5bull<<44)|(7ull<<28)|(6ull<<20)|(5ull<<16)|(4ull<<8)|10;
constexpr std::array<std::uint16_t,3> triangle{0,1,2};
constexpr unsigned stride=40;
void position(Bytes& b,std::size_t i,std::array<float,3> v)
{
    std::memcpy(b.data()+stride*i,v.data(),12);
}
void uv(Bytes& b,std::size_t i,float u,float v)
{
    std::array pair{floatToHalf(u),floatToHalf(v)};
    std::memcpy(b.data()+stride*i+16,pair.data(),4);
}
Bytes stream()
{
    Bytes b(stride*4,0);
    position(b,1,{1,0,0});
    position(b,2,{0,1,0});
    uv(b,1,1,0);
    uv(b,2,0,1);
    for (std::size_t i=0;i<4;++i) {
        auto* p=b.data()+i*stride;
        // Authored N=(0,0,1), T=(1,0,0), B=(0,1,0).
        p[20]=p[21]=p[25]=p[26]=p[27]=128;
        p[22]=p[23]=p[24]=255;
        std::fill_n(p+28,12,0xa7);
    }
    return b;
}
} // namespace

int main()
{
    using namespace obm;
    const auto b=stream();
    auto tilted=b;
    position(tilted,2,{0,0,1});
    const auto input=tilted;
    if (shade(b,tilted,descriptor,4,triangle)!=3) return 1;
    for (std::size_t i=0;i<3;++i) {
        const auto* p=tilted.data()+i*stride;
        if (p[21]>1 || std::abs(int(p[22])-128)>1 || p[24]<254 || p[27]<254 ||
            std::abs(int(p[23])-128)>1) return 2;
        for (unsigned j=0;j<stride;++j) {
            if ((j<12 || (j>=16 && j<20) || j>=28) && p[j]!=input[i*stride+j]) return 3;
        }
    }
    if (!std::equal(tilted.end()-stride,tilted.end(),b.end()-stride)) return 4;
    auto again=input;
    if (shade(b,again,descriptor,4,triangle)!=3 || again!=tilted) return 5;
    auto twisted=b;
    uv(twisted,1,0,-1);
    uv(twisted,2,1,0);
    if (shade(b,twisted,descriptor,4,triangle)!=3 || twisted[22]<254 || twisted[25]<254) return 6;
    float bx{};
    std::memcpy(&bx,twisted.data()+12,4);
    if (std::abs(bx+1)>0.01f) return 7;
    auto translated=b;
    position(translated,0,{3,2,1});position(translated,1,{4,2,1});position(translated,2,{3,3,1});
    const auto copy=translated;
    if (shade(b,translated,descriptor,4,triangle) || translated!=copy) return 8;
    auto invalid=input;
    if (shade(b,invalid,descriptor,4,std::array<std::uint16_t,3>{1,2,4}) ||
        shade(b,invalid,descriptor,4,std::array<std::uint16_t,2>{1,2}) ||
        shade(b,invalid,descriptor^(1ull<<16),4,triangle) ||
        shade(b,invalid,descriptor|0xf0,4,triangle) ||
        shade(b,invalid,descriptor,3,triangle) || invalid!=input) return 9;
    // A UV-degenerate triangle still has a well-defined shortest normal turn.
    auto flat=b;
    uv(flat,1,0,0);uv(flat,2,0,0);
    auto rotated=flat;
    position(rotated,2,{0,0,1});
    if (shade(flat,rotated,descriptor,4,triangle)!=3 || rotated[21]>1) return 10;
    auto collapsed=b;
    position(collapsed,2,{0,0,0});
    if (shade(b,collapsed,descriptor,4,triangle)) return 11;
    auto locked=input;
    if (shade(b,locked,descriptor,4,triangle,std::array<std::int32_t,1>{1})!=2 ||
        !std::equal(locked.begin()+stride,locked.begin()+stride*2,input.begin()+stride)) return 12;
    auto broken=input;
    if (shade(b,broken,descriptor,4,triangle,std::array<std::int32_t,1>{-1}) || broken!=input) return 13;
    auto mirrored=b;
    uv(mirrored,1,-1,0);
    auto mirroredTilt=mirrored;
    position(mirroredTilt,2,{0,0,1});
    if (shade(mirrored,mirroredTilt,descriptor,4,triangle)!=3 || mirroredTilt[21]>1 ||
        mirroredTilt[24]<254 || mirroredTilt[27]<254) return 14;
    return 0;
}
