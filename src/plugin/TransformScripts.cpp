#include "StateQueries.h"
#include "State.h"
#include "TransformMath.h"
#include "orm/Camera.h"
#include "orm/Text.h"

#include <cmath>

namespace orm::plugin {
namespace {
using Tag = RE::StaticFunctionTag*;
using Ref = RE::TESObjectREFR*;
using Str = RE::BSFixedString;
using Floats = std::vector<float>;

INiTransformInterface& api() { return transforms(); }

void putMatrix(Ref ref, bool first, bool female, const char* node, const char* key, const Floats& values)
{
    orm::Rotation rotation{};
    std::ranges::copy(values, rotation.begin());
    if (!validRotation(rotation)) return;
    RE::NiMatrix3 matrix;
    for (int i = 0; i < 9; ++i) matrix.entry[i / 3][i % 3] = values[i];
    const auto angles=xyzDegrees(matrix);
    INiTransformInterface::Rotation data{angles[0],angles[1],angles[2]};
    api().AddNodeTransformRotation(ref, first, female, node, key, data);
}
}  // namespace

bool registerTransforms(RE::BSScript::IVirtualMachine* vm)
{
    vm->RegisterFunction("HasNodeTransformPosition", "NiOverride", +[](Tag, Ref ref, bool first, bool female, Str node, Str key) {
        return api().HasNodeTransformPosition(ref, first, female, node.c_str(), key.c_str());
    });
    vm->RegisterFunction("AddNodeTransformPosition", "NiOverride", +[](Tag, Ref ref, bool first, bool female, Str node, Str key, Floats value) {
        if (key.empty()) return;
        if (value.size() == 3) {
            INiTransformInterface::Position data{value[0], value[1], value[2]};
            api().AddNodeTransformPosition(ref, first, female, node.c_str(), key.c_str(), data);
        }
    });
    vm->RegisterFunction("GetNodeTransformPosition", "NiOverride", +[](Tag, Ref ref, bool first, bool female, Str node, Str key) {
        if (!ref) return Floats{};
        const auto p = api().GetNodeTransformPosition(ref, first, female, node.c_str(), key.c_str());
        return Floats{p.x, p.y, p.z};
    });
    vm->RegisterFunction("RemoveNodeTransformPosition", "NiOverride", +[](Tag, Ref ref, bool first, bool female, Str node, Str key) {
        return api().RemoveNodeTransformPosition(ref, first, female, node.c_str(), key.c_str());
    });
    vm->RegisterFunction("HasNodeTransformRotation", "NiOverride", +[](Tag, Ref ref, bool first, bool female, Str node, Str key) {
        return api().HasNodeTransformRotation(ref, first, female, node.c_str(), key.c_str());
    });
    vm->RegisterFunction("AddNodeTransformRotation", "NiOverride", +[](Tag, Ref ref, bool first, bool female, Str node, Str key, Floats value) {
        if (key.empty()) return;
        if (value.size() == 3) {
            INiTransformInterface::Rotation data{value[0], value[1], value[2]};
            api().AddNodeTransformRotation(ref, first, female, node.c_str(), key.c_str(), data);
        } else if (value.size() == 9) {
            putMatrix(ref, first, female, node.c_str(), key.c_str(), value);
        }
    });
    vm->RegisterFunction("GetNodeTransformRotation", "NiOverride", +[](Tag, Ref ref, bool first, bool female, Str node, Str key, std::uint32_t type) {
        if (!ref) return Floats{};
        if (type == 0) {
            const auto r = api().GetNodeTransformRotation(ref, first, female, node.c_str(), key.c_str());
            return Floats{r.heading, r.attitude, r.bank};
        }
        if (type != 1) return Floats{};
        RE::NiTransform transform;
        api().GetOverrideNodeTransform(ref, first, female, node.c_str(), key.c_str(), 32, &transform);
        Floats values(9);
        for (int i = 0; i < 9; ++i) values[i] = transform.rotate.entry[i / 3][i % 3];
        return values;
    });
    vm->RegisterFunction("RemoveNodeTransformRotation", "NiOverride", +[](Tag, Ref ref, bool first, bool female, Str node, Str key) {
        return api().RemoveNodeTransformRotation(ref, first, female, node.c_str(), key.c_str());
    });
    vm->RegisterFunction("HasNodeTransformScale", "NiOverride", +[](Tag, Ref ref, bool first, bool female, Str node, Str key) {
        return api().HasNodeTransformScale(ref, first, female, node.c_str(), key.c_str());
    });
    vm->RegisterFunction("AddNodeTransformScale", "NiOverride", +[](Tag, Ref ref, bool first, bool female, Str node, Str key, float value) {
        if (key.empty()) return;
        return api().AddNodeTransformScale(ref, first, female, node.c_str(), key.c_str(), value);
    });
    vm->RegisterFunction("GetNodeTransformScale", "NiOverride", +[](Tag, Ref ref, bool first, bool female, Str node, Str key) {
        if (!ref) return 0.0f;
        return api().GetNodeTransformScale(ref, first, female, node.c_str(), key.c_str());
    });
    vm->RegisterFunction("RemoveNodeTransformScale", "NiOverride", +[](Tag, Ref ref, bool first, bool female, Str node, Str key) {
        return api().RemoveNodeTransformScale(ref, first, female, node.c_str(), key.c_str());
    });
    vm->RegisterFunction("HasNodeTransformScaleMode", "NiOverride", +[](Tag, Ref ref, bool first, bool female, Str node, Str key) {
        return api().HasNodeTransformScaleMode(ref, first, female, node.c_str(), key.c_str());
    });
    vm->RegisterFunction("AddNodeTransformScaleMode", "NiOverride", +[](Tag, Ref ref, bool first, bool female, Str node, Str key, std::uint32_t value) {
        if (key.empty()) return;
        return api().AddNodeTransformScaleMode(ref, first, female, node.c_str(), key.c_str(), value);
    });
    vm->RegisterFunction("GetNodeTransformScaleMode", "NiOverride", +[](Tag, Ref ref, bool first, bool female, Str node, Str key) {
        if (!ref) return 0.0f;
        const auto mode=api().GetNodeTransformScaleMode(ref,first,female,node.c_str(),key.c_str());
        return mode==std::numeric_limits<std::uint32_t>::max() ? -1.0f : static_cast<float>(mode);
    });
    vm->RegisterFunction("RemoveNodeTransformScaleMode", "NiOverride", +[](Tag, Ref ref, bool first, bool female, Str node, Str key) {
        return api().RemoveNodeTransformScaleMode(ref, first, female, node.c_str(), key.c_str());
    });
    vm->RegisterFunction("UpdateAllReferenceTransforms", "NiOverride", +[](Tag, Ref ref) {
        api().UpdateNodeAllTransforms(ref);
    });
    vm->RegisterFunction("UpdateNodeTransform", "NiOverride", +[](Tag, Ref ref, bool first, bool female, Str node) {
        if (ref && !node.empty() && node.size()<=1024)
            requestTransforms(ref->GetFormID(),TransformTarget{first,female,node.c_str(),true});
    });
    vm->RegisterFunction("RemoveAllReferenceTransforms", "NiOverride", +[](Tag, Ref ref) {
        api().RemoveAllReferenceTransforms(ref);
        api().UpdateNodeAllTransforms(ref);
    });
    vm->RegisterFunction("RemoveAllTransforms", "NiOverride", +[](Tag) { api().Revert(); });
    vm->RegisterFunction("GetNodeTransformNames", "NiOverride", +[](Tag, Ref ref, bool first, bool female) {
        std::vector<Str> names;
        if (ref) for (const auto& node:storedAppearance().transformNames({ref->GetFormID(),female},first))
            names.emplace_back(node);
        return names;
    });
    vm->RegisterFunction("GetNodeTransformKeys", "NiOverride", +[](Tag, Ref ref, bool first, bool female, Str node) {
        std::vector<Str> keys;
        if (ref) for (const auto& key:storedAppearance().transformKeys({ref->GetFormID(),female},first,node.c_str()))
            keys.emplace_back(key);
        return keys;
    });
    vm->RegisterFunction("GetInverseTransform", "NiOverride", +[](Tag, RE::reference_array<float> position,
            RE::reference_array<float> rotation, float scale) {
        return inverseTransform({position.data(),position.size()},{rotation.data(),rotation.size()},scale);
    });
    vm->RegisterFunction("ORMInverse", "NiOverride", +[](Tag, Floats p, Floats r, float scale) {
        const auto result=inverseTransform(p,r,scale);
        if (!result) return Floats{};
        Floats out{result,0,0,0};
        if (p.size()==3) std::ranges::copy(p,out.begin()+1);
        if (r.size()==3 || r.size()==9) out.insert(out.end(),r.begin(),r.end());
        return out;
    });
    return true;
}

}  // namespace orm::plugin
