#pragma once

#include "obm/Core.h"
#include "orm/interop/IPluginInterface.h"
#include "orm/interop/FixedString.h"

#include <functional>
#include <mutex>
#include <set>
#include <type_traits>

namespace orm {

// Exchange the published interface map through SKSE messaging. Third-party
// registrations may not replace or remove any service owned by the backend.
class Interfaces final : public IInterfaceMap {
public:
    void provide(const char* name, IPluginInterface& api);
    // Only process-lifetime providers owned by this backend have a known ABI.
    IPluginInterface* builtin(const char* name, std::uint32_t version) noexcept;
    IPluginInterface* QueryInterface(const char* name) noexcept override;
    bool AddInterface(const char* name, IPluginInterface* api) noexcept override;
    IPluginInterface* RemoveInterface(const char* name) noexcept override;
    bool exchange(std::uint32_t type, void* data, std::size_t size) noexcept;

private:
    std::mutex mutex_;
    struct Service { IPluginInterface* api; bool owned; };
    std::map<std::string, Service, obm::NameLess> services_;
};

// OBody 5.3 snapshots the preview target through VisitMorphs. Give that
// client a separate entry point while sharing the registry and morph store.
class OBodyInterfaces final : public IInterfaceMap {
public:
    OBodyInterfaces(Interfaces& services, IBodyMorphInterface& body) noexcept :
        services_(services), body_(body) {}
    bool exchange(std::uint32_t type, void* data, std::size_t size, const char* sender) noexcept;
    IPluginInterface* QueryInterface(const char* name) noexcept override;
    bool AddInterface(const char* name, IPluginInterface* api) noexcept override
        { return services_.AddInterface(name, api); }
    IPluginInterface* RemoveInterface(const char* name) noexcept override
        { return services_.RemoveInterface(name); }

private:
    Interfaces& services_;
    IBodyMorphInterface& body_;
};

// Keep the ABI and morph store testable without loading Skyrim or SKSE.
struct BodyRuntime {
    virtual bool morphsEnabled() const noexcept = 0;
    virtual obm::FormID id(RE::TESObjectREFR*) const noexcept = 0;
    virtual RE::TESObjectREFR* find(obm::FormID id) = 0;
    // Internal adapter only. Hold a live reference while third-party
    // visitors are allowed to retire actors or replace a world.
    virtual std::uint64_t world() const noexcept = 0;
    virtual void withReference(RE::TESObjectREFR* actor,const std::function<void()>& visit) = 0;
    virtual bool current(RE::TESObjectREFR* actor,obm::FormID form) const noexcept = 0;
    virtual void apply(RE::TESObjectREFR*, bool immediate) = 0;
    virtual void weight(RE::TESObjectREFR*, bool immediate) = 0;
    virtual void vertices(RE::TESObjectREFR*, RE::NiAVObject*, bool attached) = 0;
    virtual void limit(std::uint64_t bytes) = 0;
    virtual std::uint64_t clearCache() = 0;
    virtual std::vector<std::string> names() = 0;
    virtual void callback(IBodyMorphInterface::MorphShapeCallback, std::uint64_t order) = 0;
    virtual std::uint32_t evaluate(RE::TESObjectREFR*) = 0;
    virtual void failed(const char* reason) noexcept = 0;

protected:
    ~BodyRuntime() = default;
};

// First extra slot on the concrete BodyMorphInterface, after the v5 API.
class CachedBodyMorphs : public IBodyMorphInterface,public IAddonAttachmentInterface {
public:
    virtual std::vector<interop::FixedString> GetCachedMorphNames() = 0;
};

class BodyMorphAPI final : public CachedBodyMorphs {
public:
    using SnapshotObserver = void (*)(RE::TESObjectREFR*) noexcept;
    BodyMorphAPI(obm::Store& store, BodyRuntime& runtime, SnapshotObserver onSnapshot = nullptr) :
        store_(store), runtime_(runtime), onSnapshot_(onSnapshot) {}
    std::uint32_t GetVersion() noexcept override { return kCurrentPluginVersion; }
    void Revert() noexcept override;
    void OnAttach(RE::TESObjectREFR*,RE::TESObjectARMO*,RE::TESObjectARMA*,RE::NiAVObject*,
        bool,RE::NiNode*,RE::NiNode*) noexcept override;
    void SetMorph(RE::TESObjectREFR*, const char*, const char*, float) noexcept override;
    float GetMorph(RE::TESObjectREFR*, const char*, const char*) noexcept override;
    void ClearMorph(RE::TESObjectREFR*, const char*, const char*) noexcept override;
    float GetBodyMorphs(RE::TESObjectREFR*, const char*) noexcept override;
    void ClearBodyMorphNames(RE::TESObjectREFR*, const char*) noexcept override;
    void VisitMorphs(RE::TESObjectREFR*, MorphVisitor&) noexcept override;
    void VisitKeys(RE::TESObjectREFR*, const char*, MorphKeyVisitor&) noexcept override;
    void VisitMorphValues(RE::TESObjectREFR*, MorphValueVisitor&) noexcept override;
    void ClearMorphs(RE::TESObjectREFR*) noexcept override;
    void ApplyVertexDiff(RE::TESObjectREFR*, RE::NiAVObject*, bool) noexcept override;
    void ApplyBodyMorphs(RE::TESObjectREFR*, bool) noexcept override;
    void UpdateModelWeight(RE::TESObjectREFR*, bool) noexcept override;
    void SetCacheLimit(std::uint64_t) noexcept override;
    bool HasMorphs(RE::TESObjectREFR*) noexcept override;
    std::uint32_t EvaluateBodyMorphs(RE::TESObjectREFR*) noexcept override;
    bool HasBodyMorph(RE::TESObjectREFR*, const char*, const char*) noexcept override;
    bool HasBodyMorphName(RE::TESObjectREFR*, const char*) noexcept override;
    bool HasBodyMorphKey(RE::TESObjectREFR*, const char*) noexcept override;
    void ClearBodyMorphKeys(RE::TESObjectREFR*, const char*) noexcept override;
    void VisitStrings(StringVisitor&) noexcept override;
    void VisitActors(ActorVisitor&) noexcept override;
    std::uint64_t ClearMorphCache() noexcept override;
    void AddMorphShapeCallback(MorphShapeCallback, std::uint64_t) noexcept override;
    std::vector<interop::FixedString> GetCachedMorphNames() noexcept override;

private:
    obm::Store& store_;
    BodyRuntime& runtime_;
    SnapshotObserver onSnapshot_;

    template<class F>
    auto run(F operation) noexcept -> decltype(operation())
    {
        try {
            return operation();
        } catch (const std::exception& e) {
            runtime_.failed(e.what());
        } catch (...) {
            runtime_.failed("Unexpected client or body morph exception");
        }
        if constexpr (!std::is_void_v<decltype(operation())>) {
            return {};
        }
    }
};

}  // namespace orm
