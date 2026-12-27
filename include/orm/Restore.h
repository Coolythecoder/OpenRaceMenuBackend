#pragma once

#include "orm/AttachmentJobs.h"
#include "orm/Camera.h"
#include "orm/Dyes.h"
#include "orm/Migration.h"

#include <mutex>
#include <set>

namespace orm::cosave {

using ID = migration::ID;
using Looks = std::map<migration::Subject,AppearanceData>;
using Bases = std::set<ID>;
using Sources = std::map<migration::Subject,migration::Subject>;
using Resolve = std::function<ID(ID)>;

// Canonical JSON lengths, excluding the five-byte subject header. Drop
// entries on edit. Missing lengths are recomputed on a private snapshot.
using LookSizes=std::map<migration::Subject,std::size_t>;
void invalidateLooks(LookSizes& sizes,ID actor);

// Snapshot only unmeasured data while holding the state lock. Resolve
// the replacement row, mirrored NPC membership and retired face base
// exactly as assign() will. Validation runs outside all engine locks.
class AppearanceProjection {
public:
    AppearanceProjection(const Looks& looks,const LookSizes& known,const Bases& transient,
        migration::Subject target,const AppearanceData& incoming,std::size_t bytes,
        bool npc,std::optional<migration::Subject> retired);
    std::size_t validate() const;
private:
    AppearanceBudget budget_;
    Looks pending_;
};

// All state protected by the last lock belongs to the same world. The SKSE
// revert callback has already invalidated scheduled work for the old world.
struct Target {
    obm::Store& morphs;
    dyes::Store& items;
    attachments::Queue& jobs;
    std::mutex& lock;
    Looks& looks;
    Bases& bases;
    Sources& sources;
    Position& offsets;
    LookSizes* sizes{};
};

struct Counts : migration::Diagnostics {
    std::size_t keys{},names{},appearances{},requests{},retiredTransforms{};
};

// Three little-endian doubles in x, y, z order. Never store scene coordinates,
// a camera object, player yaw, zoom mode or a character preset here.
using ViewBytes=std::array<std::uint8_t,24>;
[[nodiscard]] ViewBytes encodeView(const Position& offsets);
[[nodiscard]] Position decodeView(std::span<const std::uint8_t> bytes);

// Check the declared size before allocating SKSE's scratch buffer.
void validateSize(ID type,std::size_t size);

// A failed stage cannot be published or reused. Only the committing thread
// can see these private stores. Callbacks and live service objects stay put.
class Transaction final {
public:
    bool backend(migration::Next next,const Resolve& form);
    void legacy(migration::Snapshot snapshot);
    void publish(Target target);
    [[nodiscard]] const Counts& report() const noexcept {return counts_;}

private:
    void stage(migration::Snapshot data,const Resolve& form,attachments::List requests);
    void exchange(Target target) noexcept;

    obm::Store morphs_;
    dyes::Store dyes_{{}};
    attachments::Queue jobs_;
    Looks looks_;
    LookSizes sizes_;
    Bases bases_;
    Sources sources_;
    Position offsets_{};
    Counts counts_;
    bool started_{},ready_{};
};

}  // namespace orm::cosave
