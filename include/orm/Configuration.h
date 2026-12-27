#pragma once

#include "orm/BodySettings.h"
#include "orm/Materials.h"
#include "orm/SculptSettings.h"

#include <filesystem>

namespace orm {
struct FaceSettings {
    bool operator==(const FaceSettings&) const = default;
    std::string templateRace{"NordRace"};
    float sliderMultiplier{1}, sliderInterval{0.01F};
    bool disableCache{true}, externalHeads{}, extendedMorphs{true}, allowAllMorphs{true};
    bool allowAnyRacePart{}, allowAnyGenderPart{}, exportSkinToBone{true};
};
struct Hooks {
    bool operator==(const Hooks&) const = default;
    bool bipedAttach{true}, nativeSliders{true}, morphUpdates{true}, morphExtensions{true};
    bool sliderCallbacks{true}, tintInventory{true}, headPreprocessing{true}, faceOverlays{true}, tinting{true};
};
struct Configuration {
    bool operator==(const Configuration&) const = default;
    static constexpr std::array<const char*,3> names{"skee64.ini","skee64_custom.ini","OpenRaceMenuBackend.ini"};
    static constexpr unsigned fileLimit = 1024 * 1024;
    using Layers = std::array<std::string_view,names.size()>;
    BodySettings body;
    materials::Settings overlays;
    FaceSettings face;
    sculpt::Settings sculpt;
    Hooks hooks;
    bool rememberCameraOffsets{true};
    bool sculpting{true}, headExport{true}, earlyRegistration{};
    bool tintSync{true}, tintInventory{true}, tintHair{true};
    std::uint32_t hairSlot{1};
    std::array<bool,names.size()> loaded{};
    std::vector<std::string> warnings;
    // Embedded gear masks are part of the attachment path regardless of
    // hair tint, tangent-space correction or overlay visibility.
    bool equipmentVisuals() const {
        return hooks.bipedAttach || body.tangentCorrection || tintHair || (overlays.enabled && !overlays.playerOnly);
    }
    bool inventoryEnabled() const {return tintInventory && hooks.tintInventory;}
    bool syncEnabled() const {return tintSync && hooks.tinting;}
    bool extensionsEnabled() const {return face.extendedMorphs && hooks.morphExtensions;}
    bool preprocessHeads() const {return hooks.headPreprocessing && !face.externalHeads;}
    // Resolve nonempty overrides per key before interpreting the winning string.
    void apply(Layers layers);
    static Configuration load(const std::filesystem::path& plugins);
};
}  // namespace orm
