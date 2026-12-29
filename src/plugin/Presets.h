#pragma once

#include "Bindings.h"
#include "orm/PresetRefresh.h"

#include <filesystem>
#include <functional>

namespace orm::plugin {

const std::filesystem::path& gameRoot();
bool loadStandalonePreview(const std::string& path,RE::Actor& actor);
menu::PresetEpoch presetEpoch() noexcept;
menu::PresetOwner presetOwner();
void rebuildSliders(RE::RaceSexMenu& menu, RE::PlayerCharacter& player);
void setEntryTints(RE::PlayerCharacter& player,const std::vector<Tint>& base,const std::vector<Tint>& preview);
void setTints(RE::PlayerCharacter& player, const std::vector<Tint>& tints);
struct Appearance;
void applyPlayerPreset(const Preset& preset, const Appearance& forms,
    const std::function<void()>& beforeWrite = {});
Preset capturePreset(RE::Actor& actor, RE::TESNPC& npc);
void describePreset(Params& p, const Preset& preset,
    const std::vector<RE::BGSHeadPart*>& parts, bool applying);

// One session per movie. Only plain data survives the UI's race/sex rebuild.
class PresetSession {
public:
    void save(Params& p, RE::RaceSexMenu& menu);
    void read(Params& p, RE::RaceSexMenu& menu);
    void load(Params& p, RE::RaceSexMenu& menu);
    void reload(Params& p, RE::RaceSexMenu& menu);

private:
    struct Pending {
        std::string path;
        Preset preset;
        bool json;
        menu::PresetOwner source{};
        RE::FormID targetRace{};
        std::uint32_t targetSex{};
    };
    std::optional<Pending> pending;
    std::optional<menu::PresetTints> refresh;
};

}  // namespace orm::plugin
