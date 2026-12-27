#include "StateQueries.h"
#include "State.h"
#include "TransformAccess.h"
#include "TransformMath.h"
#include "orm/Camera.h"
#include "orm/interop/TransformInterface.h"
#include "orm/Skeleton.h"
#include "orm/Text.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace orm::plugin {
namespace {

using Ref = RE::TESObjectREFR*;
using API = INiTransformInterface;
constexpr float radians = std::numbers::pi_v<float> / 180;

template<class Keys>
auto findKey(Keys& keys,const char* name)
{
    auto it=keys.find(name);
    if (it!=keys.end()) return it;
    const auto folded=lower(name);
    return std::ranges::find_if(keys,[&](const auto& pair){return lower(pair.first)==folded;});
}

Properties get(Ref ref, bool first, bool female, const char* node, const char* name)
{
    if (!ref || !name || !node) return {};
    return storedAppearance().transform({nodeTransforms::identity(ref),female},first,node,name);
}

bool contains(const Properties& properties, std::uint16_t key)
{
    return std::ranges::any_of(properties, [&](const Property& p) { return p.key == key; });
}

bool remove(Ref ref, bool first, bool female, const char* node, const char* name, std::uint16_t key)
{
    if (!ref || !node || !name) return false;
    bool changed{};
    edit({nodeTransforms::identity(ref), female}, [&](AppearanceData& data) {
        changed=skeleton::removeTransform(data,first,node,name,key);
    });
    return changed;
}

void put(Ref ref, bool first, bool female, const char* node, const char* name, std::uint16_t key,
    std::span<const float> values)
{
    if (!ref || !node || !name || std::strlen(node) > 1024 || std::strlen(name) > 1024 ||
        !std::ranges::all_of(values, [](float n) { return std::abs(n) <= 10000; })) return;
    if (key == 30 && (values[0] < 0 || values[0] > 100)) return;
    if (key == 32) {
        orm::Rotation rotation{};
        if (values.size() != rotation.size()) return;
        std::ranges::copy(values, rotation.begin());
        if (!validRotation(rotation)) return;
    }
    edit({nodeTransforms::identity(ref), female}, [&](AppearanceData& data) {
        auto it = std::ranges::find_if(data.transforms, [&](const auto& r) { return nodeTransforms::match(r, first, node); });
        if (it == data.transforms.end()) {
            if (data.transforms.size() >= 4096) return;
            data.transforms.push_back({node, first, {}});
            it = std::prev(data.transforms.end());
        }
        auto keyIt=findKey(it->keys,name);
        if (it->keys.size()>=512 && keyIt==it->keys.end()) return;
        auto& props=keyIt==it->keys.end() ? it->keys[name] : keyIt->second;
        std::erase_if(props, [&](const Property& p) { return p.key == key; });
        std::int16_t i{};
        for (auto value : values) {
            if (key == 33) props.push_back({key, i++, 3, static_cast<std::int32_t>(value)});
            else props.push_back({key, i++, 4, value});
        }
    });
}

std::uint32_t mode(const Properties& props)
{
    for (const auto& p : props) {
        if (p.key == 33) {
            if (const auto* n = std::get_if<std::int32_t>(&p.data); n && *n >= 0 && *n <= 3) {
                return static_cast<std::uint32_t>(*n);
            }
        }
    }
    return std::numeric_limits<std::uint32_t>::max();
}

RE::NiTransform unpack(const Properties& props)
{
    RE::NiTransform t;
    orm::Rotation rotation{1, 0, 0, 0, 1, 0, 0, 0, 1};
    for (const auto& p : props) {
        const auto* v = std::get_if<float>(&p.data);
        if (!v || !std::isfinite(*v)) continue;
        if (p.key == 30 && *v >= 0 && *v <= 100) t.scale = *v;
        if (p.key == 31 && p.index >= 0 && p.index < 3) t.translate[static_cast<std::uint32_t>(p.index)] = *v;
        if (p.key == 32 && p.index >= 0 && p.index < 9) rotation[p.index] = *v;
    }
    if (validRotation(rotation)) {
        for (int i = 0; i < 9; ++i) t.rotate.entry[i / 3][i % 3] = static_cast<float>(rotation[i]);
    }
    return t;
}

RE::NiTransform readTransform(Ref ref,bool first,bool female,const char* node,const char* name)
{
    if (!ref || !node || !name) return {};
    if (*name) return unpack(get(ref,first,female,node,name));
    RE::NiTransform value;
    nodeTransforms::base(ref,first,female,node,value);
    return value;
}

API::Rotation euler(const RE::NiMatrix3& matrix)
{
    const auto angle=xyzDegrees(matrix);
    return {angle[0],angle[1],angle[2]};
}

void addMatrix(Ref ref, bool first, bool female, const char* node, const char* name, const RE::NiMatrix3& matrix)
{
    std::array<float, 9> values;
    for (int i = 0; i < 9; ++i) values[i] = matrix.entry[i / 3][i % 3];
    put(ref, first, female, node, name, 32, values);
}

class Service final : public interop::TransformInterface {
public:
    std::uint32_t GetVersion() override { return kCurrentPluginVersion; }
    void Revert() override { clearTransforms(); }

    void Save(SKSE::SerializationInterface* output,std::uint32_t version) override
    try {
        if (!output) return;
        const auto records=migration::encodeTransforms(savedTransforms(),version);
        for (const auto& r:records) {
            if (!output->WriteRecord(r.type,r.version,r.bytes.data(),static_cast<std::uint32_t>(r.bytes.size())))
                throw std::runtime_error("SKSE rejected a transform record");
        }
    } catch (const std::exception& e) {
        SKSE::log::error("Native transform save: {}",e.what());
    }

    bool Load(SKSE::SerializationInterface* input,std::uint32_t version,const interop::StringIdMap& strings) override
    try {
        if (!input || !version || version>3) return true;
        const auto actor=[](std::uint32_t id) {
            return nodeTransforms::actor(id) ? id : 0U;
        };
        migration::Remap remap{
            [&](auto old) {
                RE::FormID id{};
                return input->ResolveFormID(old,id) ? actor(id) : 0U;
            },
            [&](auto old) {
                RE::VMHandle handle{};
                return input->ResolveHandle(old,handle) ? actor(static_cast<RE::FormID>(handle)) : 0U;
            },
            [](auto) {return std::string{};}
        };
        bool first=true;
        std::vector<std::uint8_t> bytes;
        auto next=[&]() -> std::optional<migration::Record> {
            if (first) {
                first=false;
                // ACTM is already open. At most two genders and two
                // perspectives precede the first NOTM child (33 bytes).
                bytes.resize(34);
                bytes.resize(input->ReadRecordData(bytes.data(),34));
                return migration::Record{0x4143544D,version,bytes};
            }
            std::uint32_t type{},childVersion{},length{};
            if (!input->GetNextRecordInfo(type,childVersion,length)) return {};
            if (length>4096) throw std::length_error("Oversized native transform child");
            bytes.resize(length);
            if (length && input->ReadRecordData(bytes.data(),length)!=length)
                throw std::runtime_error("Truncated native transform child");
            return migration::Record{type,childVersion,bytes};
        };
        auto lookup=[&](std::uint32_t id)->std::optional<std::string> {
            auto it=strings.find(id);
            if (it==strings.end() || !it->second || it->second->text.size()>1024) return {};
            return it->second->text;
        };
        restoreTransforms(migration::readTransforms(next,remap,lookup));
        return false; // This slot returns an error flag.
    } catch (const std::exception& e) {
        SKSE::log::error("Native transform load: {}",e.what());
        return true;
    }

    bool HasNodeTransformPosition(Ref ref, bool first, bool female, const char* node, const char* name) override
    {
        return contains(get(ref, first, female, node, name), 31);
    }
    bool RemoveNodeTransformPosition(Ref ref, bool first, bool female, const char* node, const char* name) override
    {
        return remove(ref, first, female, node, name, 31);
    }
    bool HasNodeTransformRotation(Ref ref, bool first, bool female, const char* node, const char* name) override
    {
        return contains(get(ref, first, female, node, name), 32);
    }
    bool RemoveNodeTransformRotation(Ref ref, bool first, bool female, const char* node, const char* name) override
    {
        return remove(ref, first, female, node, name, 32);
    }
    bool HasNodeTransformScale(Ref ref, bool first, bool female, const char* node, const char* name) override
    {
        return contains(get(ref, first, female, node, name), 30);
    }
    bool RemoveNodeTransformScale(Ref ref, bool first, bool female, const char* node, const char* name) override
    {
        return remove(ref, first, female, node, name, 30);
    }
    bool HasNodeTransformScaleMode(Ref ref, bool first, bool female, const char* node, const char* name) override
    {
        return contains(get(ref, first, female, node, name), 33);
    }
    bool RemoveNodeTransformScaleMode(Ref ref, bool first, bool female, const char* node, const char* name) override
    {
        return remove(ref, first, female, node, name, 33);
    }

    void AddNodeTransformPosition(Ref ref, bool first, bool female, const char* node, const char* name, Position& p) override
    {
        put(ref, first, female, node, name, 31, std::array{p.x, p.y, p.z});
    }
    void AddNodeTransformRotation(Ref ref, bool first, bool female, const char* node, const char* name, Rotation& r) override
    {
        RE::NiMatrix3 matrix;
        matrix.SetEulerAnglesXYZ(r.heading * radians, r.attitude * radians, r.bank * radians);
        addMatrix(ref, first, female, node, name, matrix);
    }
    void AddNodeTransformScale(Ref ref, bool first, bool female, const char* node, const char* name, float scale) override
    {
        put(ref, first, female, node, name, 30, std::array{scale});
    }
    void AddNodeTransformScaleMode(Ref ref, bool first, bool female, const char* node, const char* name, std::uint32_t policy) override
    {
        if (policy <= 3) put(ref, first, female, node, name, 33, std::array{static_cast<float>(policy)});
    }
    Position GetNodeTransformPosition(Ref ref, bool first, bool female, const char* node, const char* name) override
    {
        const auto t = readTransform(ref,first,female,node,name);
        return {t.translate.x, t.translate.y, t.translate.z};
    }
    Rotation GetNodeTransformRotation(Ref ref, bool first, bool female, const char* node, const char* name) override
    {
        return euler(readTransform(ref,first,female,node,name).rotate);
    }
    float GetNodeTransformScale(Ref ref, bool first, bool female, const char* node, const char* name) override
    {
        return readTransform(ref,first,female,node,name).scale;
    }
    std::uint32_t GetNodeTransformScaleMode(Ref ref, bool first, bool female, const char* node, const char* name) override
    {
        return mode(get(ref, first, female, node, name));
    }
    bool RemoveNodeTransform(Ref ref, bool first, bool female, const char* node, const char* name) override
    {
        return remove(ref, first, female, node, name, 0);
    }
    void RemoveAllReferenceTransforms(Ref ref) override
    {
        if (const auto id=nodeTransforms::identity(ref))
            editAll([](Subject,auto& data) {data.transforms.clear();},id);
    }
    bool GetOverrideNodeTransform(Ref ref, bool first, bool female, const char* node, const char* name,
        std::uint16_t key, RE::NiTransform* result) override
    {
        if (!result || !ref || !node || !name) return false;
        if (!*name) return nodeTransforms::base(ref,first,female,node,*result);
        const auto props = get(ref, first, female, node, name);
        if (!contains(props,key)) return false;
        const auto value = unpack(props);
        switch (key) {
        case 30: result->scale = value.scale; return true;
        case 31: result->translate = value.translate; return true;
        case 32: result->rotate = value.rotate; return true;
        default: return false;
        }
    }
    void UpdateNodeAllTransforms(Ref ref) override { if (ref) requestTransforms(nodeTransforms::identity(ref)); }
    void UpdateNodeTransforms(Ref ref,bool first,bool female,const char* node) override
    {
        if (ref && node && *node && strnlen(node,1025)<=1024)
            requestTransforms(nodeTransforms::identity(ref),TransformTarget{first,female,node});
    }
    void VisitNodes(Ref ref, bool first, bool female, NodeVisitor& visitor) override
    {
        if (!ref) return;
        const auto data=storedAppearance().transformsFor({nodeTransforms::identity(ref),female},first);
        for (const auto& row : data.transforms) {
            for (const auto& [name, props] : row.keys) {
                const auto val = unpack(props);
                Position p{val.translate.x, val.translate.y, val.translate.z};
                auto r = euler(val.rotate);
                const auto* n = row.node.c_str();
                const auto* k = name.c_str();
                if (skeleton::visits(props,30)) visitor.VisitScale(n, k, val.scale);
                if (skeleton::visits(props,31)) visitor.VisitPosition(n, k, p);
                if (skeleton::visits(props,32)) visitor.VisitRotation(n, k, r);
                if (skeleton::visits(props,33)) visitor.VisitScaleMode(n, k, mode(props));
            }
        }
    }
} service;

}  // namespace

INiTransformInterface& transforms() { return service; }

RE::NiTransform nodeTransforms::combined(const NodeTransform& row,bool single,unsigned policy)
{
    if (const auto* owner=row.keys.scaleOwner(); owner && contains(*owner,33)) policy=mode(*owner);
    const auto result=skeleton::compose<RE::NiTransform>(row.keys,single,policy,unpack);
    if (!(result.scale >= 0 && result.scale <= 100) ||
        !validPosition({result.translate.x, result.translate.y, result.translate.z})) return {};
    return result;
}

}  // namespace orm::plugin
