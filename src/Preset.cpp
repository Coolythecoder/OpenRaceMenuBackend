#include "PresetJson.h"

namespace orm {
using namespace detail;

std::uint32_t runtimeFormId(std::uint32_t local, std::uint32_t partialIndex)
{
    if (partialIndex < 0xFE) {
        return (partialIndex << 24) | (local & 0xFFFFFFu);
    }
    if ((partialIndex >> 12) == 0xFE) {
        return (partialIndex << 12) | (local & 0xFFFu);
    }
    throw std::invalid_argument("Unloaded or invalid appearance plugin index");
}

std::uint32_t colorDistance(std::uint32_t first, std::uint32_t second)
{
    std::uint32_t total{};
    for (int shift : {0, 8, 16}) {
        const int delta = static_cast<int>((first >> shift) & 0xFF) -
            static_cast<int>((second >> shift) & 0xFF);
        total += static_cast<std::uint32_t>(delta * delta);
    }
    return total;
}

std::string formIdentifier(std::string_view plugin, std::uint32_t formId)
{
    require(pluginName(plugin), "Invalid source plugin");
    return std::format("{}|{:06X}", plugin, formId & 0xFFFFFFu);
}

FormKey formKey(const Part& part, const Preset& preset)
{
    const std::string_view id = part.identifier;
    if (id.empty()) {
        const bool light = (part.formId >> 24) == 0xFE;
        const auto index = part.formId >> (light ? 12 : 24);
        const auto found = preset.mods.find(index);
        require(part.formId && found != preset.mods.end(), "Head part lacks a source plugin");
        return {found->second, part.formId & (light ? 0xFFFu : 0xFFFFFFu), {}};
    }
    const auto split = id.find('|');
    if (split == id.npos) {
        return {{}, 0, part.identifier};
    }
    const auto hex = id.substr(split + 1);
    std::uint32_t local{};
    const auto [end, error] = std::from_chars(hex.data(), hex.data() + hex.size(), local, 16);
    require(pluginName(id.substr(0, split)) && error == std::errc{} && end == hex.data() + hex.size() &&
        local <= 0xFFFFFF, "Invalid plugin-qualified form identifier");
    return {part.identifier.substr(0, split), local, {}};
}

Preset parsePreset(std::string_view bytes)
{
    const auto root = parseJson(bytes);
    const auto& version = root.at("version");
    require(integer(version.at("signature")) == signature &&
        integer(version.at("formatVersion"), 3) >= 1, "Unsupported RaceMenu preset");

    Preset out;
    out.bodyRegistrationOrder=version.value("ormBodyRegistrationOrder",false);
    for (const auto& mod : array(root, "mods", 4352)) {
        const auto name = text(mod.at("name"));
        require(pluginName(name) && out.mods.emplace(integer(mod.at("index"), 0xFFFFF), name).second,
            "Invalid or duplicate mod index");
    }
    for (const auto& mod : array(root, "modNames", 4352)) {
        auto name = text(mod);
        require(pluginName(name), "Invalid mod name");
        out.modNames.push_back(std::move(name));
    }
    for (const auto& row : array(root, "headParts", 256)) {
        Part part;
        part.ordinal = row.contains("type") ? integer(row.at("type"), 255) :
            static_cast<std::uint32_t>(out.parts.size());
        if (row.contains("formId")) {
            part.formId = integer(row.at("formId"), UINT32_MAX, true);
        }
        if (row.contains("formIdentifier")) {
            part.identifier = text(row.at("formIdentifier"), true);
        }
        (void)formKey(part, out);
        out.parts.push_back(std::move(part));
    }
    if (root.contains("actor")) {
        const auto& actor = root.at("actor");
        require(actor.is_object(), "Invalid actor fields");
        if (actor.contains("weight")) {
            out.weight = static_cast<float>(number(actor.at("weight"), 0, 100));
        }
        if (actor.contains("hairColor")) {
            out.hairColor = integer(actor.at("hairColor"), UINT32_MAX, true) & 0xFFFFFF;
        }
        if (actor.contains("headTexture")) {
            out.headTexture = text(actor.at("headTexture"));
            (void)formKey({0, 0, out.headTexture}, out);
        }
    }
    if (root.contains("morphs") && !root.at("morphs").is_null()) {
        const auto& morphs = root.at("morphs");
        require(morphs.is_object(), "Invalid morph data");
        if (morphs.contains("default") && !morphs.at("default").is_null()) {
            const auto& face = morphs.at("default");
            require(face.is_object(), "Invalid default face data");
            for (const auto& value : array(face, "presets", 4)) {
                const auto n = integer(value, UINT32_MAX, true);
                const bool unset = n == 255 || n == UINT32_MAX || n == 0x7F7FFFFF;
                require(unset || n < 255, "Invalid face preset index");
                out.presets.push_back(unset ? -1 : static_cast<std::int32_t>(n));
            }
            for (const auto& value : array(face, "morphs", 19)) {
                // RaceMenu JSON rounds the engine's FLT_MAX unset marker a
                // little above the exact floating-point value in slot 19.
                constexpr float unset = std::numeric_limits<float>::max();
                if (out.morphs.size() == 18 && value.is_number() &&
                    std::abs(value.get<double>() / unset - 1.0) < 1e-7) {
                    out.morphs.push_back(unset);
                } else {
                    out.morphs.push_back(static_cast<float>(number(value, -10, 10)));
                }
            }
        }
    }
    out.extra = readExtras(root,true);
    std::set<std::uint32_t> indices;
    for (const auto& row : array(root, "tintInfo", 1024)) {
        Tint tint;
        tint.index = integer(row.at("index"), 1023);
        require(indices.insert(tint.index).second, "Duplicate tint index");
        tint.color = integer(row.at("color"), UINT32_MAX, true);
        if (row.contains("texture")) {
            tint.texture = text(row.at("texture"), true);
            checkTexture(tint.texture);
        }
        out.tints.push_back(std::move(tint));
    }
    require(out.weight || out.hairColor || !out.parts.empty() || !out.headTexture.empty() ||
        !out.presets.empty() || !out.morphs.empty() || !out.tints.empty(), "No native appearance data");
    return out;
}

std::string serializePreset(const Preset& preset, std::uint32_t runtime, std::uint32_t skse)
{
    auto root = writeExtras(preset.extra);
    root["version"] = {{"signature", signature}, {"formatVersion", 3},
        {"runtimeVersion", runtime}, {"skseVersion", skse}};
    if (preset.bodyRegistrationOrder && !preset.extra.body.empty())
        root["version"]["ormBodyRegistrationOrder"]=true;
    root["modNames"] = preset.modNames;
    root["mods"] = Json::array();
    for (const auto& [index, name] : preset.mods) {
        root["mods"].push_back({{"index", index}, {"name", name}});
        if (preset.modNames.empty()) {
            root["modNames"].push_back(name);
        }
    }
    root["headParts"] = Json::array();
    for (const auto& part : preset.parts) {
        Json row = {{"type", part.ordinal}, {"formId", part.formId}};
        if (!part.identifier.empty()) {
            row["formIdentifier"] = part.identifier;
        }
        root["headParts"].push_back(std::move(row));
    }
    auto& actor = root["actor"];
    if (actor.is_null()) actor = Json::object();
    if (preset.weight) {
        actor["weight"] = *preset.weight;
    }
    if (preset.hairColor) {
        actor["hairColor"] = *preset.hairColor;
    }
    if (!preset.headTexture.empty()) {
        actor["headTexture"] = preset.headTexture;
    }
    auto& face = root["morphs"]["default"];
    face["presets"] = Json::array();
    for (auto n : preset.presets) {
        face["presets"].push_back(static_cast<std::uint32_t>(n));
    }
    face["morphs"] = preset.morphs;
    root["tintInfo"] = Json::array();
    for (const auto& tint : preset.tints) {
        root["tintInfo"].push_back({{"index", tint.index}, {"color", tint.color}, {"texture", tint.texture}});
    }
    auto bytes = root.dump(2);
    (void)parsePreset(bytes); // Never replace a working file with an unreadable snapshot.
    return bytes;
}

}  // namespace orm
