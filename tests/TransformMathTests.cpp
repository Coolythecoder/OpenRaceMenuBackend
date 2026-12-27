#include <RE/Skyrim.h>
#include "../src/plugin/TransformMath.h"
#include "orm/Skeleton.h"

#include <iostream>

int main()
{
    using orm::plugin::inverseTransform;
    constexpr float deg=std::numbers::pi_v<float>/180;
    for (int i=-360;i<=360;++i) {
        const orm::Vec3 degrees{i*.5f,i*1.f,i*1.7f};
        const auto expected=orm::skeleton::matrix(degrees);
        auto matrix=expected;
        RE::NiTransform t;
        t.rotate.SetEulerAnglesXYZ(degrees.x*deg,degrees.y*deg,degrees.z*deg);
        auto angles=orm::plugin::xyzDegrees(t.rotate);
        const auto recovered=orm::skeleton::matrix({angles[0],angles[1],angles[2]});
        for (int n=0;n<9;++n) if (std::abs(recovered[n]-matrix[n])>1e-5f) return 9;
        for (int n=0;n<9;++n)
            if (std::abs(t.rotate.entry[n/3][n%3]-matrix[n])>1e-5f) return 1;
        std::array p{1.f,3.f,-9.f};
        t.translate={p[0],p[1],p[2]};
        t.scale=1.25f;
        const auto s=inverseTransform(p,matrix,t.scale);
        if (s!=.8f) return 2;
        const auto identity=t*RE::NiPoint3{p[0],p[1],p[2]};
        if (identity.Length()>1e-4f) return 3;
        for (int n=0;n<9;++n) if (matrix[n]!=expected[n%3*3+n/3]) return 4;
        std::array euler{degrees.x,degrees.y,degrees.z};
        if (inverseTransform({},euler,t.scale)!=.8f) return 5;
        const auto approx=orm::skeleton::matrix({euler[0],euler[1],euler[2]});
        for (int n=0;n<9;++n) if (std::abs(approx[n]-matrix[n])>1e-5f) return 6;
    }
    std::array p{2.f,3.f,4.f};
    auto original=p;
    std::array<float,9> zero{};
    if (inverseTransform(p,{},0)!=0 || inverseTransform(p,zero,3)!=0 || p!=original) return 7;
    if (inverseTransform({},{},4)!=.25f) return 8;
    std::cout<<"Engine matrix, reference array output values and inverse identities passed\n";
    return 0;
}
