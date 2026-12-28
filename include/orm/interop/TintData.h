// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "orm/interop/FixedString.h"

#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <unordered_map>

namespace orm::interop {

// MSVC x64 release layouts passed across the extra TintMask v0 virtuals.
// The caller owns the shared pointers. Only unmodified copies of the values
// are read while holding the client's lock.
struct TintAttributes {
    using String = std::shared_ptr<FixedString>;
    struct Group {
        std::map<std::int32_t,String> paths;
        std::map<std::int32_t,std::uint32_t> colors;
        std::map<std::int32_t,String> blends;
        std::map<std::int32_t,std::uint8_t> types;
    };
    std::mutex mutex;
    std::unordered_map<std::int32_t,Group> layers;
    std::unordered_map<String,String> properties;
};

struct TintLayerData {
    std::unordered_map<std::int32_t,FixedString> textures;
    std::unordered_map<std::int32_t,std::int32_t> colors;
    std::unordered_map<std::int32_t,float> alphas;
    std::unordered_map<std::int32_t,FixedString> blends;
    std::unordered_map<std::int32_t,std::uint8_t> types;
    std::unordered_multimap<std::int32_t,std::int32_t> slots;
};

}  // namespace orm::interop
