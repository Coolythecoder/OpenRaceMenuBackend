#pragma once

#include "State.h"
#include "orm/Text.h"

namespace orm::plugin::nodeTransforms {

// Keep form resolution, skeleton access and scene ownership separate from
// registration, native dispatch, visitors and the legacy record codec.
RE::FormID identity(RE::TESObjectREFR* ref);
bool actor(RE::FormID id);
bool base(RE::TESObjectREFR* ref,bool first,bool female,const char* node,RE::NiTransform& result);
RE::NiTransform combined(const NodeTransform& row,bool single,unsigned policy);

inline bool match(const NodeTransform& row, bool first, const char* node)
{
    return row.firstPerson == first && node && lower(row.node)==lower(node);
}

}  // namespace orm::plugin::nodeTransforms
