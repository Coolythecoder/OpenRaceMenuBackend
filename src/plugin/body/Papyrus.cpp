#include "Body.h"

namespace orm::plugin::body {
namespace {
using Tag = RE::StaticFunctionTag*;
using Ref = RE::TESObjectREFR*;
using Str = RE::BSFixedString;

bool has(Tag, Ref ref, Str name, Str key) { return api().HasBodyMorph(ref, name.c_str(), key.c_str()); }
void set(Tag, Ref ref, Str name, Str key, float value) { api().SetMorph(ref, name.c_str(), key.c_str(), value); }
float get(Tag, Ref ref, Str name, Str key) { return api().GetMorph(ref, name.c_str(), key.c_str()); }
void clear(Tag, Ref ref, Str name, Str key) { api().ClearMorph(ref, name.c_str(), key.c_str()); }
bool hasKey(Tag, Ref ref, Str key) { return api().HasBodyMorphKey(ref, key.c_str()); }
bool hasName(Tag, Ref ref, Str name) { return api().HasBodyMorphName(ref, name.c_str()); }
void clearKeys(Tag, Ref ref, Str key) { api().ClearBodyMorphKeys(ref, key.c_str()); }
void clearNames(Tag, Ref ref, Str name) { api().ClearBodyMorphNames(ref, name.c_str()); }
void clearAll(Tag, Ref ref) { api().ClearMorphs(ref); }
void weight(Tag, Ref ref) { api().UpdateModelWeight(ref); }
std::vector<Str> allNames(Tag) { return cachedNames(); }

std::vector<Str> names(Tag, Ref ref)
{
    struct Collector final : IBodyMorphInterface::MorphVisitor {
        std::vector<Str> rows;
        void Visit(Ref, const char* name) override { rows.emplace_back(name); }
    } visitor;
    api().VisitMorphs(ref, visitor);
    return std::move(visitor.rows);
}

std::vector<Str> keys(Tag, Ref ref, Str morph)
{
    struct Collector final : IBodyMorphInterface::MorphKeyVisitor {
        std::vector<Str> rows;
        void Visit(const char* key, float) override { rows.emplace_back(key); }
    } visitor;
    api().VisitKeys(ref, morph.c_str(), visitor);
    return std::move(visitor.rows);
}

std::vector<Ref> actors(Tag)
{
    struct Collector final : IBodyMorphInterface::ActorVisitor {
        std::vector<Ref> rows;
        void Visit(Ref ref) override { rows.push_back(ref); }
    } visitor;
    api().VisitActors(visitor);
    return std::move(visitor.rows);
}

void each(Tag, Str event, RE::TESForm* listener)
{
    auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
    if (!listener || event.empty() || !vm) return;
    auto* policy = vm->GetObjectHandlePolicy();
    if (!policy) return;
    const auto handle = policy->GetHandleForObject(listener->GetFormType(), listener);
    if (handle == policy->EmptyHandle()) return;
    // Send while the provider still holds each reference. Collecting raw
    // pointers first would retain old actors across an event or reload.
    struct Sender final : IBodyMorphInterface::ActorVisitor {
        RE::BSScript::Internal::VirtualMachine* vm;
        RE::VMHandle handle;
        Str event;
        Sender(decltype(vm) machine,RE::VMHandle receiver,Str name):vm(machine),handle(receiver),event(name) {}
        void Visit(Ref actor) override {
            vm->SendEvent(handle,event,RE::MakeFunctionArguments(static_cast<Ref>(actor)));
        }
    } sender(vm,handle,event);
    api().VisitActors(sender);
}
}  // namespace

bool registerPapyrus(RE::BSScript::IVirtualMachine* vm)
{
    vm->RegisterFunction("HasBodyMorph", "NiOverride", has, true);
    vm->RegisterFunction("SetBodyMorph", "NiOverride", set, true);
    vm->RegisterFunction("GetBodyMorph", "NiOverride", get, true);
    vm->RegisterFunction("ClearBodyMorph", "NiOverride", clear, true);
    vm->RegisterFunction("HasBodyMorphKey", "NiOverride", hasKey, true);
    vm->RegisterFunction("HasBodyMorphName", "NiOverride", hasName, true);
    vm->RegisterFunction("ClearBodyMorphKeys", "NiOverride", clearKeys, true);
    vm->RegisterFunction("ClearBodyMorphNames", "NiOverride", clearNames, true);
    vm->RegisterFunction("ClearMorphs", "NiOverride", clearAll, true);
    vm->RegisterFunction("UpdateModelWeight", "NiOverride", weight);
    vm->RegisterFunction("GetMorphNames", "NiOverride", names);
    vm->RegisterFunction("GetMorphKeys", "NiOverride", keys);
    vm->RegisterFunction("GetMorphedReferences", "NiOverride", actors);
    vm->RegisterFunction("GetCachedMorphNames", "NiOverride", allNames);
    vm->RegisterFunction("ForEachMorphedReference", "NiOverride", each);
    return true;
}
}  // namespace orm::plugin::body
