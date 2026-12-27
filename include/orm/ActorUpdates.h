#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "orm/interop/IPluginInterface.h"

namespace orm {

enum class Update : unsigned { body, transform, overlay, node, weapon, addon, skin, dye, count };

struct UpdateRuntime {
    virtual ~UpdateRuntime() = default;
    virtual bool mainThread() const noexcept = 0;
    virtual void defer(std::function<void()> task) = 0;
    virtual void requestPlayerFace() = 0;
    virtual bool apply(Update type, skee_u32 form, bool restored) = 0;
    virtual void failed(const char* operation, skee_u32 form) noexcept = 0;
};

namespace interop {
// The concrete manager has one more slot following UnregisterFlushCallback.
class UpdateManager : public IActorUpdateManager {
public:
    virtual void OnAttach(RE::TESObjectREFR*, RE::TESObjectARMO*, RE::TESObjectARMA*,
        RE::NiAVObject*, bool, RE::NiNode*, RE::NiNode*) = 0;
};
}

// The plugin owns this provider for the lifetime of the SKSE task queue.
class ActorUpdates final : public interop::UpdateManager {
public:
    explicit ActorUpdates(UpdateRuntime& runtime) : runtime_(runtime) {}
    skee_u32 GetVersion() override;
    void Revert() override;
    void AddBodyUpdate(skee_u32) override;
    void AddTransformUpdate(skee_u32) override;
    void AddOverlayUpdate(skee_u32) override;
    void AddNodeOverrideUpdate(skee_u32) override;
    void AddWeaponOverrideUpdate(skee_u32) override;
    void AddAddonOverrideUpdate(skee_u32) override;
    void AddSkinOverrideUpdate(skee_u32) override;
    void Flush() override;
    void AddInterface(IAddonAttachmentInterface*) override;
    void RemoveInterface(IAddonAttachmentInterface*) override;
    bool RegisterFlushCallback(const char*,FlushCallback) override;
    bool UnregisterFlushCallback(const char*) override;
    void OnAttach(RE::TESObjectREFR*, RE::TESObjectARMO*, RE::TESObjectARMA*,
        RE::NiAVObject*, bool, RE::NiNode*, RE::NiNode*) override;

    // Nonvirtual adapter for live scene delivery. A client may replace the
    // equipment before the remainder of the observer list runs.
    void notifyAttachment(RE::TESObjectREFR*, RE::TESObjectARMO*, RE::TESObjectARMA*,
        RE::NiAVObject*, bool, RE::NiNode*, RE::NiNode*, const std::function<bool()>& current);

    // Restored requests participate in the callback even for distant actors.
    // The normal 3D load path handles their visual work when they become visible.
    void restored(Update, skee_u32);
    void forget(skee_u32);
    // A callback that requests work on every flush must not keep the SKSE
    // queue draining forever. Continue its work only on a later game pulse.
    void poll();
    using Counts=std::array<std::size_t,static_cast<unsigned>(Update::count)>;
    // Pending, queued game tasks and the next pulse. A batch already inside
    // client code has been taken out of the queue and must not be counted.
    Counts pending();
    bool watching() const noexcept {return watching_.load();}
private:
    struct Request {
        bool replay;
        std::uint64_t registered{};
    };
    using Groups = std::array<std::map<skee_u32,Request>,static_cast<unsigned>(Update::count)>;
    struct Batch {
        Groups pending;
        std::uint64_t generation{}, registered{};
    };
    struct Subscription {
        // Unregister waits for this subscriber only. A callback is allowed
        // to remove itself and to use unrelated registrations on a worker.
        std::recursive_mutex call;
        std::atomic<bool> live{true};
    };
    struct Client {
        FlushCallback callback;
        std::uint64_t serial;
        std::shared_ptr<Subscription> lease;
    };
    struct Observer {IAddonAttachmentInterface* target; std::shared_ptr<Subscription> lease;};
    enum class Phase { idle, direct, deferred };

    void queue(Update, skee_u32, bool restored = false);
    void run(Batch&,Phase);
    static void merge(Groups& into,Groups& from);
    void postpone(Batch&);

    UpdateRuntime& runtime_;
    std::mutex queueMutex_;
    Groups pending_;
    // An SKSE handoff can outlive an actor even within the same world.
    // Only the queued closure owns its batch. Once running it is immutable.
    std::map<Batch*,std::weak_ptr<Batch>> issued_;
    std::set<skee_u32> retired_;
    std::atomic<std::uint64_t> generation_{};
    // Plugins own these pointers. Removal must synchronize with a dispatch,
    // including a plugin unregistering itself or another observer mid-call.
    std::mutex dispatch_;
    // Serialize client calls as in the original manager. Acquire before a
    // subscription lock so two callbacks cannot wait for each other's
    // removal. Registration and unrelated removals never enter this gate.
    std::recursive_mutex invocation_;
    std::map<std::string,Client,std::less<>> callbacks_;
    std::atomic<std::uint64_t> registered_{};
    std::vector<Observer> observers_;
    std::atomic<bool> watching_{};
    std::optional<Batch> later_;
    std::atomic<Phase> phase_{Phase::idle};
};

}  // namespace orm
