#pragma once

#include <cstdint>
#include <type_traits>
#include <vector>

namespace orm::skeleton {

// Read one node in the requested view. A missing first-person root never
// redirects the request to the other skeleton. An empty name selects root.
template<class Ref,class Name,class Cast>
auto nodeExtra(Ref* ref,bool first,const Name& node,const Name& key,Cast cast)
    -> decltype(cast(ref->Get3D(first)->GetExtraData(key)))
{
    if (!ref || ref->IsDeleted() || key.empty()) return {};
    auto* root=ref->Get3D(first);
    if (!root) return {};
    auto* target=node.empty() ? root : root->GetObjectByName(node);
    if (!target) return {};
    auto* value=target->GetExtraData(key);
    if (!value || ref->IsDeleted() || ref->Get3D(first)!=root) return {};
    return cast(value);
}

template<class T,class Extra>
T extraValue(const Extra* data)
{
    if constexpr (std::is_same_v<T,bool>) return data && data->data;
    else if constexpr (std::is_arithmetic_v<T>) return data ? data->value : T{};
    else return T(data && data->value ? data->value : "");
}

template<class T,class Extra>
std::vector<T> extraValues(const Extra* data)
{
    std::vector<T> result;
    if (!data || !data->value || data->size>65535) return result;
    result.reserve(data->size);
    for (std::uint32_t i=0;i<data->size;++i) {
        if constexpr (std::is_arithmetic_v<T>) result.push_back(data->value[i]);
        else result.emplace_back(data->value[i] ? data->value[i] : "");
    }
    return result;
}

}  // namespace orm::skeleton
