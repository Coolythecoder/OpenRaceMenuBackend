// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "orm/MovieNumbers.h"
#include "orm/Sculpt.h"
#include <algorithm>
#include <limits>

namespace orm::sculpt {

// Sculpt.hide ends a gesture before setting active=false. Its addAction
// handler drops queued history while the user is on Camera or Presets.
// Only deliver inline to the live OpenRaceMenu session. Other movies
// continue to receive the original deferred AddAction notification.
template<class Value>
bool acceptsHistory(const Value& panel)
{
    Value session,active,history,limit;
    return panel.IsObject() && !panel.IsArray() &&
        panel.GetMember("session",&session) && session.IsBool() && session.GetBool() &&
        panel.GetMember("active",&active) && active.IsBool() && active.GetBool() &&
        panel.GetMember("history",&history) && history.IsArray() &&
        panel.GetMember("limit",&limit) && limit.IsNumber() && limit.GetNumber()==Editor::limit;
}

template<class Value>
bool describeAction(Value& row,const Action& action,const Value& part)
{
    if (!row.SetMember("id",Value{double(action.id)}) ||
        !row.SetMember("type",Value{double(static_cast<Index>(action.kind))}) ||
        !row.SetMember("part",part)) return false;
    return action.kind!=Kind::stroke || (
        row.SetMember("vertices",Value{double(action.vertices)}) &&
        row.SetMember("stroke",Value{double(static_cast<Index>(action.tool)+1U)}) &&
        row.SetMember("mirror",Value{action.mirror}));
}

// Read the movie array before touching the editor. An AS getter can close
// the panel or start a different import. The caller rechecks the session.
// Clear skips unknown slots. An invalid import would shift the mapping,
// so it has to reject the entire selection.
enum class Selection { clear, importHead };
template<class Value>
std::optional<std::vector<int>> selection(const Value& array,Selection mode,Index meshCount)
{
    if (!array.IsArray()) return {};
    const auto count=array.GetArraySize();
    if (count>Editor::maxMeshes) return {};
    const auto n=mode==Selection::clear ? count : std::min<std::size_t>(count,meshCount);
    std::vector<int> result;
    result.reserve(n);
    for (Index i=0;i<n;++i) {
        Value value;
        if (!array.GetElement(i,&value) || !value.IsNumber()) {
            if (mode==Selection::clear) continue;
            return {};
        }
        const auto v=value.GetNumber();
        const auto index=unsignedId(v);
        if (mode==Selection::clear) {
            if (index && *index<meshCount) result.push_back(static_cast<int>(*index));
        } else if (v==-1) result.push_back(-1);
        else if (index && *index<=static_cast<Index>(std::numeric_limits<int>::max()))
            result.push_back(static_cast<int>(*index));
        else return {};
    }
    if (array.GetArraySize()!=count) return {};
    return result;
}

}  // namespace orm::sculpt
