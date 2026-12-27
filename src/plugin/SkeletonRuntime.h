#pragma once

#include "State.h"
#include "orm/Skeleton.h"

namespace orm::plugin::equipment {

// Scene and biped operations are confined to SKSE game tasks.
void requestSkeleton(RE::FormID id,bool onLoad=false);
std::size_t cachedSkeletons();
void applyBindings(Subject key,const skeleton::Nodes& third,const skeleton::Nodes& first);
void clearBindings(RE::FormID id);
bool baseTransform(RE::TESObjectREFR& ref,bool first,bool female,std::string_view name,RE::NiTransform& out);
void invalidateTemplates(RE::FormID id);
void leaveScene();
void inspect(RE::Actor& actor,bool force);
void poll();
void release(RE::FormID id);
void reset();

} // namespace orm::plugin::equipment
