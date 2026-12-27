// SPDX-License-Identifier: GPL-3.0-or-later
#include "DebugReports.h"
#include <set>
#include "../src/plugin/TransformAccess.h"
#include "../src/plugin/StateQueries.h"

namespace {
using namespace orm;
using namespace orm::plugin;
std::map<Subject,AppearanceData> store;
std::mutex storeLock;
std::set<std::uint32_t> resolved;
std::uint32_t updates[3]{};
}

namespace orm::plugin {
// Only the engine boundary and owning state are simulated here. The
// entire interface is linked from the same translation unit as the DLL.
RE::FormID nodeTransforms::identity(RE::TESObjectREFR* ref)
{
    const auto id=reinterpret_cast<std::uintptr_t>(ref);
    return id==0x14 || id==0x2a ? static_cast<RE::FormID>(id) : 0;
}
bool nodeTransforms::actor(RE::FormID id) {return id==0x14 || id==0x2a || resolved.contains(id);}
bool nodeTransforms::base(RE::TESObjectREFR* ref,bool first,bool female,const char* node,RE::NiTransform& value)
{
    if (!identity(ref) || !node || lower(node)!="root") return false;
    value={};
    value.scale=female ? 1.1f : 1.0f;
    value.translate.x=first ? 42.f : 12.f;
    return true;
}
const AppearanceReader& storedAppearance()
{
    static const AppearanceReader reader(storeLock,store);
    return reader;
}
void edit(Subject key,const std::function<void(AppearanceData&)>& change)
{
    std::scoped_lock guard(storeLock);
    if (key.id) change(store[key]);
}
void editAll(const std::function<void(Subject,AppearanceData&)>& change,std::optional<RE::FormID> id)
{
    std::scoped_lock guard(storeLock);
    for (auto& [key,value]:store) if (!id || *id==key.id) change(key,value);
}
void clearTransforms()
{
    std::scoped_lock guard(storeLock);
    store.clear();
    std::ranges::fill(updates,0);
}
void requestTransforms(RE::FormID id,std::optional<TransformTarget> target)
{
    if (!id) return;
    if (!target) ++updates[0];
    else if (target->first && target->female && target->name=="Root") ++updates[1];
    else ++updates[2];
}
migration::TransformMap savedTransforms()
{
    std::scoped_lock guard(storeLock);
    migration::TransformMap result;
    for (const auto& [key,look]:store) if (!look.transforms.empty()) result.emplace(key,look.transforms);
    return result;
}
void restoreTransforms(migration::Snapshot state)
{
    std::scoped_lock guard(storeLock);
    if (state.looks.empty()) return;
    const auto id=state.looks.begin()->first.id;
    for (bool sex:{false,true}) {
        store.erase({id,sex});
        const auto found=state.looks.find({id,sex});
        if (found!=state.looks.end()) store.emplace(found->first,std::move(found->second));
    }
}
} // namespace orm::plugin

extern "C" __declspec(dllexport) void* transformProbe()
{
    test_support::stderrReports();
    return &orm::plugin::transforms();
}
extern "C" __declspec(dllexport) std::uint32_t transformCalls(unsigned index)
{
    return index<3 ? updates[index] : 0;
}

extern "C" __declspec(dllexport) bool transformLook(std::uint32_t actor,bool female,
    const char* json,std::size_t size) noexcept
try {
    auto value=orm::parseAppearance(std::string_view{json,size});
    orm::skeleton::discard(value);
    const orm::plugin::Subject key{actor,female};
    std::scoped_lock guard(storeLock);
    if (!actor || !store.emplace(key,std::move(value)).second) return false;
    resolved.insert(actor);
    return true;
} catch (...) {return false;}

extern "C" __declspec(dllexport) std::size_t transformActors()
{
    std::scoped_lock guard(storeLock);
    std::set<std::uint32_t> actors;
    for (const auto& [subject,look]:store) if (!look.transforms.empty()) actors.insert(subject.id);
    return actors.size();
}
