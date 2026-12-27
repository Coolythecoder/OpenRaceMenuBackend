#pragma once

#include "orm/AppearanceData.h"
#include "orm/BodySettings.h"

#include <algorithm>
#include <compare>
#include <span>

namespace orm::skeleton {

// A single node update prepends each local transform. A full update
// appends it, then replaces the final scale for modes 1 through 3.
template<class Transform,class Read>
Transform compose(const TransformKeys& keys,bool single,unsigned policy,Read&& read)
{
    Transform result{};
    Scale scales;
    for (const auto& [name,props]:keys) {
        const auto t=read(props);
        result=single ? t*result : result*t;
        scales.add(t.scale);
    }
    if (!single) result.scale=scales.result(policy,result.scale);
    return result;
}

// Papyrus UpdateNodeTransform filters by the actor base's sex.
// The native API explicitly selects a registration and has no such filter.
struct NodeUpdate {
    bool first{},female{};
    std::string name;
    bool requireMatch{};
    bool accepts(bool currentFemale) const {
        return !name.empty() && name.size()<=1024 && (!requireMatch || female==currentFemale);
    }
};

struct Extension {
    std::string target,source,path;
    auto operator<=>(const Extension&) const = default;
};
struct Transform {
    std::string node;
    std::optional<Vec3> position,rotation; // Local XYZ translation and angles in degrees.
    std::optional<float> scale;
    bool operator==(const Transform&) const = default;
};
struct Metadata {
    std::vector<Extension> extensions;
    std::vector<Transform> changes;
    // Each extra data block is validated before it contributes any changes.
    bool extend(std::span<const std::string> triples);
    bool read(std::string_view sdta);
    bool heel(float height);
};

// Native VisitNodes uses component zero to announce each vector or matrix.
// An imported Y-only translation is usable but has no position callback.
inline bool visits(const Properties& props,std::uint16_t channel)
{
    return std::ranges::any_of(props,[channel](const Property& p) {
        return p.key==channel && (channel==30 || channel==33 ||
            ((channel==31 || channel==32) && p.index==0));
    });
}

// Component removal leaves the owner visible to GetNodeTransformKeys.
// Key zero removes the owner itself, retaining the named node.
bool removeTransform(AppearanceData&,bool first,std::string_view node,std::string_view owner,std::uint16_t key);

// The Papyrus destination is component 40 of the NodeDestination owner.
std::string destination(const AppearanceData&,bool first,std::string_view node);
bool setDestination(AppearanceData&,bool first,std::string_view node,std::string_view parent);

using Nodes=std::map<std::string,Transform>;
struct Plan {
    std::vector<Extension> extensions;
    Nodes nodes;
    void add(const Metadata& block);
    std::vector<std::string> names() const;
};

// Keep the order in which equipped objects became visible. Biped slot order
// alone cannot tell whether the newly equipped item is the first or last slot.
template <class T>
void reconcile(std::vector<T>& order,std::span<const T> visible)
{
    std::erase_if(order,[&](const auto& item){return std::ranges::find(visible,item)==visible.end();});
    for (const auto& item:visible)
        if (std::ranges::find(order,item)==order.end()) order.push_back(item);
}

// Only recapture components changed by another system. Animation of a bone's
// rotation must never promote our existing scale or heel offset into its base.
template<class TransformT>
void observe(TransformT& base,const TransformT& last,const TransformT& live)
{
    if (last.scale!=live.scale) base.scale=live.scale;
    if (last.rotate!=live.rotate) base.rotate=live.rotate;
    for (unsigned i=0;i<3;++i) if (last.translate[i]!=live.translate[i]) base.translate[i]=live.translate[i];
}

std::optional<std::string> modelPath(std::string_view path);
std::array<float,9> matrix(Vec3 degrees);
bool reserved(std::string_view key);
// Reconstruct the equipment-owned channels. Other mod keys and the opposite
// view have independent lifetimes and must survive every transition.
bool update(AppearanceData& data,bool firstPerson,const Nodes& wanted);
void discard(AppearanceData& data);

} // namespace orm::skeleton
