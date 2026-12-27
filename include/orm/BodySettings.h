#pragma once

#include "obm/Core.h"
#include "orm/Text.h"

#include <algorithm>
#include <optional>

namespace orm {
struct BodySettings {
    obm::Merge merge{obm::Merge::add};
    unsigned scaleMode{};
    std::optional<std::uint64_t> cacheBytes;
    bool parallel{true}, deferred{};
    bool autoTransforms{true}, equippableTransforms{true};
    bool bodyGen{true}, bodyMorph{true}, recalculateNormals{true};
    bool faceNormals{true}, tangentCorrection{true}, gpuCopy{true}, rebind{true};

    bool operator==(const BodySettings&) const = default;
    void parse(std::string_view text);
};

// The transform starts with an identity contribution. Every transform key,
// including a translation-only key, contributes its local scale.
struct Scale {
    float sum{1}, largest{1};
    unsigned count{1};
    void add(float value)
    {
        sum+=value;
        ++count;
        largest=(std::max)(largest,value);
    }
    float result(unsigned mode,float product) const
    {
        switch (mode) {
        case 1: return sum/static_cast<float>(count);
        case 2: return sum;
        case 3: return largest;
        default: return product;
        }
    }
};
}  // namespace orm
