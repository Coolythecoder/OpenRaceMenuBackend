#pragma once

#include "orm/Preset.h"
#include "orm/interop/IPluginInterface.h"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <optional>
#include <utility>

namespace orm::characters {

using Flags = IPresetInterface::ApplyTypes;

// DeleteFaceGenData reserves -1 for a null ActorBase. A non-null but
// unverifiable owner has no retired files, so neither bit may be set.
constexpr std::int32_t faceRemovalResult(bool hasBase,std::int32_t removed)
{
    if (!hasBase) return -1;
    return removed>=0 && removed<=3 ? removed : 0;
}

// A staged NPC may be running a different race from its template. Both
// must be ready before the face can be applied to the rebuilt actor.
template<class Race>
struct ActorRaces {
    Race* base{};
    Race* active{};
    bool matches(Race* race) const {return race && base==race && active==race;}
    bool operator==(const ActorRaces&) const=default;
};

// Return an empty pair for a retired actor or a different game session.
template<class Race,class Current,class Switch>
class RaceSelection {
    ActorRaces<Race> original_;
    Race* target_;
    Current current_;
    Switch change_;
    bool pending_{};
public:
    RaceSelection(ActorRaces<Race> original,Race* target,Current current,Switch change)
        :original_(original),target_(target),current_(std::move(current)),change_(std::move(change)) {}
    RaceSelection(const RaceSelection&)=delete;
    RaceSelection& operator=(const RaceSelection&)=delete;

    bool activate()
    {
        if (!original_.base || !original_.active || !target_ || current_()!=original_) return false;
        if (original_.matches(target_)) return true;
        // SwitchRace can restore a single race. Never write a transient
        // runtime-only staging race back to an unrelated base on rollback.
        pending_=original_.base==original_.active;
        change_(target_);
        return current_().matches(target_);
    }

    // Further engine edits are not reversible by a race change.
    void beginEdit() noexcept {pending_=false;}
    ~RaceSelection()
    {
        if (!pending_) return;
        try {
            if (current_().matches(target_)) change_(original_.base);
        } catch (...) {
            // Preserve the original import failure during unwinding.
        }
    }
};

// A mapped preset owns the NPC's face only on the race it was applied to.
// Recover a missing or completely reset face after a reload. Other changes
// can belong to a different provider and must survive a cell transition.
template<class Face>
struct MappedFace {
    std::uint32_t race{};
    std::optional<Face> original,applied;

    void record(std::uint32_t currentRace,const std::optional<Face>& before,const Face* after)
    {
        if (!currentRace || !after) {
            *this={};
            return;
        }
        if (currentRace!=race) {
            race=currentRace;
            original=before;
        }
        applied=*after;
    }

    [[nodiscard]] std::optional<Face> recovery(std::uint32_t currentRace,const Face* live) const
    {
        if (!applied || !race || race!=currentRace) return {};
        if (live) {
            const auto same=[live](const Face& face) {
                return std::ranges::equal(live->morphs,face.morphs) && std::ranges::equal(live->parts,face.parts);
            };
            if (same(*applied) || !original || !same(*original)) return {};
        }
        return applied;
    }
};

// ClearPreset may release its own colors. Later writes to the same
// reference belong to the current owner of each individual channel.
class MappedColors {
    struct Fields {
        std::optional<std::uint32_t> hair;
        std::map<std::uint32_t,std::string> textures;
    };
    Fields before_,applied_;
    Fields released(const AppearanceData& current) const;
public:
    void record(const AppearanceData& before,const AppearanceData& after);
    void restore(AppearanceData& current) const;
};

// Native LoadPreset and LoadCharacterEx register a mapped face.
// LoadCharacterPresetEx writes once. It must not create a ClearPreset
// target or allow recovery of a previously mapped face over the direct edit.
enum class ApplySource {native,character,direct,external};
template<class Face>
struct Mapping {
    std::uint32_t base{};
    MappedColors colors;
    MappedFace<Face> face;

    void record(ApplySource source,std::uint32_t id,std::uint32_t race,
        const AppearanceData& before,const AppearanceData& after,
        const std::optional<Face>& original,const Face* applied)
    {
        if (source==ApplySource::external || !id || id!=base) *this={};
        if (source==ApplySource::external || !id) return;
        if (source==ApplySource::direct) {
            colors={};
            face={};
            return;
        }
        base=id;
        colors.record(before,after);
        face.record(race,original,applied);
    }
};

struct File {
    std::string slot;
    std::string tint;
    bool binary{};
    static std::optional<File> parse(std::string_view path,std::string_view tint = {});
};

using ReadBytes=std::function<std::optional<std::string>(const std::string&)>;
std::optional<Preset> readPreset(const File& file,bool allowFallback,const ReadBytes& read);

// Resolve the body values for an actual game profile. Keep raw JSON
// parsing, legacy save migration and native registrations profile neutral.
using ActivePlugin=std::function<bool(std::string_view)>;
std::size_t prepareBody(Preset& preset,const ActivePlugin& active);
struct Callbacks {
    std::function<bool(const File&,RE::Actor&)> save;
    std::function<bool(const File&,RE::Actor&,Flags)> load;
    std::function<void()> reset;
    // The standalone browser owns its tint image and its isolated actor.
    // Pass only the validated preset path to the transient preview service.
    std::function<bool(const std::string&,RE::Actor&)> preview{};
};

class Provider final : public IPresetInterface {
public:
    explicit Provider(Callbacks callbacks) : callbacks_(std::move(callbacks)) {}
    std::uint32_t GetVersion() override {return kCurrentPluginVersion;}
    void Revert() override;
    bool SavePreset(const char*,const char*,RE::Actor*) override;
    bool LoadPreset(const char*,const char*,RE::Actor*,Flags) override;
private:
    Callbacks callbacks_;
};

// Body values are applied separately to the keyed morph store. An empty
// incoming body leaves that store alone and never clears other mods' keys.
AppearanceData select(const AppearanceData& before,const AppearanceData& incoming,Flags flags);

enum class Destination {player,npc,preview};
struct Assignment {
    AppearanceData look;
    BodyMorphs body;
    Destination target;
    std::size_t jsonBytes{};
    // Undo, redo and A/B recalls use a complete capture from this editor session.
    bool restoreBody{};
};
// Check the exact persistent projection before switching race, publishing
// FaceGen files or editing the live face. A hover preview never enters a save.
Assignment prepare(AppearanceData selected,Destination target);

}  // namespace orm::characters
