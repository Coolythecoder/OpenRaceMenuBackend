#include "orm/NativeAPI.h"

#include <cstring>

namespace orm {
namespace {
using Ref = RE::TESObjectREFR*;

std::string_view nameOf(const char* text)
{
    if (!text || !*text) throw obm::Error("Empty morph name or key");
    for (std::size_t i = 1; i <= obm::Limits::stringBytes; ++i) {
        if (!text[i]) return {text, i};
    }
    throw obm::Error("Overlong morph name or key");
}
// Dynamic Papyrus arrays may contain unused strings. Empty lookup slots
// cannot refer to a stored key, and a clear must never act as a wildcard.
std::string_view query(const char* text)
{
    return text && *text ? nameOf(text) : std::string_view{};
}
}  // namespace

void Interfaces::provide(const char* name, IPluginInterface& api)
{
    std::scoped_lock lock(mutex_);
    if (!services_.emplace(nameOf(name), Service{&api, true}).second) {
        throw std::logic_error("Duplicate built-in native interface");
    }
}

IPluginInterface* Interfaces::builtin(const char* name, std::uint32_t version) noexcept
try {
    const auto key = nameOf(name);
    IPluginInterface* api;
    {
        std::scoped_lock lock(mutex_);
        const auto it = services_.find(key);
        if (it == services_.end() || !it->second.owned) return nullptr;
        api = it->second.api;
    }
    // Never call a virtual method under the registry lock. Zero is a real
    // version for both Command and TintMask, not a wildcard.
    return api->GetVersion() == version ? api : nullptr;
} catch (...) { return nullptr; }

IPluginInterface* Interfaces::QueryInterface(const char* name) noexcept
try {
    if (!name) return nullptr;
    std::scoped_lock lock(mutex_);
    const auto it = services_.find(nameOf(name));
    return it == services_.end() ? nullptr : it->second.api;
} catch (...) { return nullptr; }

bool Interfaces::AddInterface(const char* name, IPluginInterface* api) noexcept
try {
    if (!api) return false;
    const auto key = nameOf(name);
    std::scoped_lock lock(mutex_);
    return services_.emplace(key, Service{api, false}).second;
} catch (...) { return false; }

IPluginInterface* Interfaces::RemoveInterface(const char* name) noexcept
try {
    if (!name) return nullptr;
    std::scoped_lock lock(mutex_);
    const auto it = services_.find(nameOf(name));
    if (it == services_.end() || it->second.owned) return nullptr;
    auto* api = it->second.api;
    services_.erase(it);
    return api;
} catch (...) { return nullptr; }

namespace {
bool sendMap(std::uint32_t type, void* data, std::size_t size, IInterfaceMap* api) noexcept
{
    static_assert(sizeof(InterfaceExchangeMessage) == sizeof(IInterfaceMap*));
    if (type != InterfaceExchangeMessage::kMessage_ExchangeInterface ||
        !data || size < sizeof(InterfaceExchangeMessage)) return false;
    std::memcpy(data, &api, sizeof(api));
    return true;
}
}  // namespace

bool Interfaces::exchange(std::uint32_t type, void* data, std::size_t size) noexcept
{
    return sendMap(type, data, size, this);
}

bool OBodyInterfaces::exchange(std::uint32_t type, void* data, std::size_t size, const char* sender) noexcept
{
    if (sender && obm::NameEqual{}(sender, "OBody")) return sendMap(type, data, size, this);
    return services_.exchange(type, data, size);
}

IPluginInterface* OBodyInterfaces::QueryInterface(const char* name) noexcept
try {
    if (obm::NameEqual{}(query(name), "BodyMorph")) return &body_;
    return services_.QueryInterface(name);
} catch (...) { return nullptr; }

void BodyMorphAPI::Revert() noexcept
{
    run([&] { store_.clear(); });
}

void BodyMorphAPI::SetMorph(Ref actor, const char* name, const char* key, float value) noexcept
{
    run([&] { store_.set(runtime_.id(actor), nameOf(name), nameOf(key), value); });
}

float BodyMorphAPI::GetMorph(Ref actor, const char* name, const char* key) noexcept
{
    return run([&] { return store_.get(runtime_.id(actor), query(name), query(key)); });
}

void BodyMorphAPI::ClearMorph(Ref actor, const char* name, const char* key) noexcept
{
    run([&] { store_.clearMorph(runtime_.id(actor), query(name), query(key)); });
}

float BodyMorphAPI::GetBodyMorphs(Ref actor, const char* name) noexcept
{
    return run([&] { return store_.total(runtime_.id(actor),query(name)); });
}

void BodyMorphAPI::ClearBodyMorphNames(Ref actor, const char* name) noexcept
{
    run([&] { store_.clearName(runtime_.id(actor), query(name)); });
}

// Visitors can call back into the provider. Visit an owned snapshot and
// release all locks before invoking third-party code.
void BodyMorphAPI::VisitMorphs(Ref actor, MorphVisitor& visitor) noexcept
{
    run([&] {
        if (!actor) return;
        const auto world=runtime_.world();
        const auto form=runtime_.id(actor);
        runtime_.withReference(actor,[&] {
            const auto state=store_.snapshot(form,true);
            // A new actor can have no saved morphs. Signal the snapshot once
            // with the reference held, independently of how many names follow.
            if (onSnapshot_ && form && runtime_.world()==world && runtime_.current(actor,form))
                onSnapshot_(actor);
            for (const auto& [name,keys]:state.morphs) {
                if (runtime_.world()!=world || !runtime_.current(actor,form)) return;
                visitor.Visit(actor,name.c_str());
            }
        });
    });
}

void BodyMorphAPI::VisitKeys(Ref actor, const char* name, MorphKeyVisitor& visitor) noexcept
{
    run([&] {
        const auto world=runtime_.world();
        const auto state = store_.snapshot(runtime_.id(actor));
        const auto found = state.morphs.find(query(name));
        if (found != state.morphs.end()) {
            for (const auto& [key,value]:found->second) {
                if (runtime_.world()!=world) return;
                visitor.Visit(key.c_str(),value);
            }
        }
    });
}

void BodyMorphAPI::VisitMorphValues(Ref actor, MorphValueVisitor& visitor) noexcept
{
    run([&] {
        if (!actor) return;
        const auto world=runtime_.world();
        const auto form=runtime_.id(actor);
        runtime_.withReference(actor,[&] {
            const auto state=store_.snapshot(form);
            for (const auto& [name,keys]:state.morphs) for (const auto& [key,value]:keys) {
                if (runtime_.world()!=world || !runtime_.current(actor,form)) return;
                visitor.Visit(actor,name.c_str(),key.c_str(),value);
            }
        });
    });
}

void BodyMorphAPI::ClearMorphs(Ref actor) noexcept
{
    run([&] { store_.erase(runtime_.id(actor)); });
}

void BodyMorphAPI::OnAttach(Ref actor,RE::TESObjectARMO*,RE::TESObjectARMA*,RE::NiAVObject* root,
    bool,RE::NiNode*,RE::NiNode*) noexcept
{
    if (actor && root && HasMorphs(actor)) ApplyVertexDiff(actor,root,true);
}

void BodyMorphAPI::ApplyVertexDiff(Ref actor, RE::NiAVObject* root, bool attached) noexcept
{
    run([&] { if (root && actor && runtime_.morphsEnabled()) runtime_.vertices(actor, root, attached); });
}

void BodyMorphAPI::ApplyBodyMorphs(Ref actor, bool defer) noexcept
{
    run([&] { if (actor && runtime_.morphsEnabled()) runtime_.apply(actor, !defer); });
}

void BodyMorphAPI::UpdateModelWeight(Ref actor, bool immediate) noexcept
{
    run([&] { if (actor && runtime_.morphsEnabled()) runtime_.weight(actor, immediate); });
}

void BodyMorphAPI::SetCacheLimit(std::uint64_t bytes) noexcept
{
    run([&] { runtime_.limit(bytes); });
}

bool BodyMorphAPI::HasMorphs(Ref actor) noexcept
{
    return run([&] { return store_.contains(runtime_.id(actor)); });
}

std::uint32_t BodyMorphAPI::EvaluateBodyMorphs(Ref actor) noexcept
{
    return run([&] { return actor ? runtime_.evaluate(actor) : 0u; });
}

bool BodyMorphAPI::HasBodyMorph(Ref actor, const char* name, const char* key) noexcept
{
    return run([&] { return store_.has(runtime_.id(actor), query(name), query(key)); });
}

bool BodyMorphAPI::HasBodyMorphName(Ref actor, const char* name) noexcept
{
    return run([&] { return store_.hasName(runtime_.id(actor),query(name),true); });
}

bool BodyMorphAPI::HasBodyMorphKey(Ref actor, const char* key) noexcept
{
    return run([&] { return store_.hasKey(runtime_.id(actor), query(key)); });
}

void BodyMorphAPI::ClearBodyMorphKeys(Ref actor, const char* key) noexcept
{
    run([&] { store_.clearKey(runtime_.id(actor), query(key)); });
}

void BodyMorphAPI::VisitStrings(StringVisitor& visitor) noexcept
{
    run([&] {
        // The caller receives one morph name per actor and one owner for
        // each contribution, even if a string appeared in a previous row.
        const auto world=runtime_.world();
        for (const auto& value:store_.strings()) {
            if (runtime_.world()!=world) return;
            visitor.Visit(value.c_str());
        }
    });
}

void BodyMorphAPI::VisitActors(ActorVisitor& visitor) noexcept
{
    run([&] {
        const auto world=runtime_.world();
        for (auto id : store_.actors()) {
            if (runtime_.world()!=world) return;
            if (!store_.contains(id)) continue;
            if (auto* actor=runtime_.find(id)) runtime_.withReference(actor,[&] {
                if (runtime_.world()==world && runtime_.current(actor,id)) visitor.Visit(actor);
            });
        }
    });
}

std::uint64_t BodyMorphAPI::ClearMorphCache() noexcept
{
    return run([&] { return runtime_.clearCache(); });
}

std::vector<interop::FixedString> BodyMorphAPI::GetCachedMorphNames() noexcept
{
    return run([&] {
        std::vector<interop::FixedString> out;
        std::set<std::string,obm::NameLess> unique;
        for (const auto& name:runtime_.names())
            if (unique.insert(name).second) out.push_back({name,obm::NameHash{}(name)});
        return out;
    });
}

void BodyMorphAPI::AddMorphShapeCallback(MorphShapeCallback cb, std::uint64_t order) noexcept
{
    run([&] { if (cb) runtime_.callback(cb, order); });
}

}  // namespace orm
