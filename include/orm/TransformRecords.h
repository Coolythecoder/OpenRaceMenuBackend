#pragma once

#include "orm/Migration.h"

namespace orm::migration {

// The public SKSE co-save uses ORMB. A direct caller of the extra native
// serialization slots gets a standalone string table and ACTM trees.
using TransformMap=std::map<Subject,std::vector<NodeTransform>>;
struct OwnedRecord {
    ID type{},version{};
    std::vector<std::uint8_t> bytes;
    Record view() const {return {type,version,bytes};}
};
std::vector<OwnedRecord> encodeTransforms(const TransformMap& transforms,ID version);

}  // namespace orm::migration
