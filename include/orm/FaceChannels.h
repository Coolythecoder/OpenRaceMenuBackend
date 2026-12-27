// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "orm/AppearanceData.h"
#include "orm/Text.h"
#include <set>

namespace orm::face {

// A RaceMenu preset visits its rows in order. StringTable retains the
// first spelling and ValueSet replaces its value on a later assignment.
// Retain the existing malformed-file check for exact duplicate entries.
class PresetChannels {
    std::set<std::string> seen;
    std::map<std::string,std::string> keys;
public:
    bool add(MorphValues& values,const std::string& name,float value)
    {
        if (!seen.insert(name).second) return false;
        auto it=keys.try_emplace(lower(name),name).first;
        values.insert_or_assign(it->second,value);
        return true;
    }
};

// Existing backend co-saves can contain several spellings. Keep all rows
// on disk and resolve them exactly as the menu did before this fix.
inline MorphValues channels(const MorphValues& values)
{
    MorphValues out;
    for (const auto& [name,value]:values) out[lower(name)]=value;
    return out;
}

} // namespace orm::face
