#pragma once

#include "orm/AppearanceData.h"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace orm {

struct Part {
    std::uint32_t ordinal{};
    std::uint32_t formId{};
    std::string identifier;
    bool operator==(const Part&) const = default;
};

struct Tint {
    std::uint32_t index{};
    std::uint32_t color{}; // AARRGGBB
    std::string texture;
    bool operator==(const Tint&) const = default;
};

struct Preset {
    std::map<std::uint32_t, std::string> mods;
    std::vector<std::string> modNames;
    std::vector<Part> parts;
    std::optional<float> weight;
    std::optional<std::uint32_t> hairColor;
    std::string headTexture;
    std::vector<std::int32_t> presets;
    std::vector<float> morphs;
    std::vector<Tint> tints;
    AppearanceData extra;
    // True for a live capture or an already resolved document. Older
    // files use the reference preset table's traversal before application.
    bool bodyRegistrationOrder{};
};

struct FormKey {
    std::string plugin; // Empty for an editor ID.
    std::uint32_t localId{};
    std::string editorId;
};

// Invalid or unsupported input throws before any game data is touched.
[[nodiscard]] Preset parsePreset(std::string_view bytes);
[[nodiscard]] Preset parseLegacyPreset(std::string_view bytes);
// The v3 binary format has no body morphs, sculpt offsets or overrides.
[[nodiscard]] std::string serializeLegacyPreset(const Preset& preset,std::uint32_t runtime,std::uint32_t skse);
[[nodiscard]] std::string serializePreset(const Preset& preset, std::uint32_t runtime, std::uint32_t skse);
[[nodiscard]] FormKey formKey(const Part& part, const Preset& preset);
[[nodiscard]] std::string formIdentifier(std::string_view plugin, std::uint32_t formId);

// Light identifiers can retain the old twelve-bit load-order prefix. Keep
// only the local object number when rebasing onto the active plugin.
[[nodiscard]] std::uint32_t runtimeFormId(std::uint32_t local, std::uint32_t partialIndex);
[[nodiscard]] std::uint32_t colorDistance(std::uint32_t first, std::uint32_t second);

}  // namespace orm
