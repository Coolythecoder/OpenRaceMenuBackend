#pragma once

#include "orm/Camera.h"
#include <RE/N/NiTransform.h>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <span>

namespace orm::plugin {

// Invert SetEulerAnglesXYZ directly. CommonLib's fast atan approximation
// reverses the sign in some octants. Keep a consistent branch at gimbal lock.
inline std::array<float,3> xyzDegrees(const RE::NiMatrix3& matrix)
{
    constexpr float degrees=180.f/std::numbers::pi_v<float>;
    const auto& m=matrix.entry;
    const float cy=std::hypot(m[0][0],m[0][1]);
    const float sy=-m[0][2];
    const float y=std::atan2(sy,cy);
    const bool locked=cy<1e-6f;
    const float x=locked ? std::atan2(sy>=0 ? m[1][0] : -m[1][0],m[1][1]) : std::atan2(m[1][2],m[2][2]);
    const float z=locked ? 0.f : std::atan2(m[0][1],m[0][0]);
    return {x*degrees,y*degrees,z*degrees};
}

// Papyrus GetInverseTransform mutates the caller's arrays and returns the
// reciprocal scale. Validate all outputs before changing either argument.
inline float inverseTransform(std::span<float> position,std::span<float> rotation,float scale)
{
    const auto finite=[](float n){return std::isfinite(n);};
    if (!finite(scale) || std::abs(scale)<1e-6f ||
        !std::ranges::all_of(position,finite) || !std::ranges::all_of(rotation,finite)) return 0;
    RE::NiTransform value;
    value.scale=scale;
    if (position.size()==3) value.translate={position[0],position[1],position[2]};
    constexpr float degrees=180.f/std::numbers::pi_v<float>;
    if (rotation.size()==3) value.rotate.SetEulerAnglesXYZ(rotation[0]/degrees,rotation[1]/degrees,rotation[2]/degrees);
    if (rotation.size()==9) {
        orm::Rotation test{};
        std::ranges::copy(rotation,test.begin());
        if (!validRotation(test)) return 0;
        for (int i=0;i<9;++i) value.rotate.entry[i/3][i%3]=rotation[i];
    }
    const auto inv=value.Invert();
    const auto& p=inv.translate;
    if (!finite(p.x) || !finite(p.y) || !finite(p.z)) return 0;
    std::array<float,3> angles{};
    if (rotation.size()==3) {
        angles=xyzDegrees(inv.rotate);
        if (!std::ranges::all_of(angles,finite)) return 0;
    }
    if (position.size()==3) {
        position[0]=p.x;
        position[1]=p.y;
        position[2]=p.z;
    }
    if (rotation.size()==3) std::ranges::copy(angles,rotation.begin());
    if (rotation.size()==9) for (int i=0;i<9;++i) rotation[i]=inv.rotate.entry[i/3][i%3];
    return inv.scale;
}
} // namespace orm::plugin
