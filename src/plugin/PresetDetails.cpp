#include "Presets.h"
#include "Resources.h"
#include "orm/MenuLabels.h"
#include "orm/MovieContract.h"
#include "orm/Sliders.h"

#include <algorithm>
#include <cctype>
#include <limits>
#include <unordered_set>

namespace orm::plugin {
namespace {

constexpr const char* presetNames[] = {"Nose type", "Brow type", "Eye type", "Mouth type"};
constexpr const char* morphNames[] = {
    "Nose length", "Nose height", "Jaw height", "Jaw width", "Jaw forward",
    "Cheekbone height", "Cheekbone width", "Eye height", "Eye spacing",
    "Brow height", "Brow width", "Brow forward", "Mouth height", "Mouth forward",
    "Chin width", "Chin length", "Chin forward", "Eye depth", "Face morph 19"
};
constexpr const char* presetKeys[]{"sRSMNoseTypes","sRSMBrowTypes","sRSMEyeTypes","sRSMMouthTypes"};
constexpr const char* morphKeys[]{
    "sRSMNoseLength","sRSMNoseHeight","sRSMJawHeight","sRSMJawWidth","sRSMJawForward",
    "sRSMCheekboneHeight","sRSMCheekboneWidth","sRSMEyeHeight","sRSMEyeDepth",
    "sRSMBrowHeight","sRSMBrowWidth","sRSMBrowForward","sRSMMouthHeight","sRSMMouthForward",
    "sRSMChinWidth","sRSMChinLength","sRSMChinForward","sRSMEyeDepth",nullptr
};
static_assert(std::size(presetKeys)==std::size(presetNames));
static_assert(std::size(morphKeys)==std::size(morphNames));

const char* localized(const char* key,const char* fallback)
{
    auto* settings=RE::GameSettingCollection::GetSingleton();
    auto* value=settings && key ? settings->GetSetting(key) : nullptr;
    if (value && value->GetType()==RE::Setting::Type::kString) {
        if (auto* label=value->GetString();label && *label) return label;
    }
    return fallback;
}

static_assert(std::size(presetNames) == RE::TESNPC::FaceData::Parts::kTotal);
static_assert(std::size(morphNames) == RE::TESNPC::FaceData::Morphs::kTotal);

void describeMods(Params& p, const Preset& preset)
{
    RE::GFxValue mods;
    p.movie->CreateArray(&mods);
    auto* data = RE::TESDataHandler::GetSingleton();
    std::unordered_set<std::string> seen;
    const auto append = [&](const std::string& name) {
        auto key = name;
        std::ranges::transform(key, key.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });
        if (!seen.insert(key).second) {
            return;
        }

        // PresetHost compares loadedIndex to 255. Saved indices belong to a
        // potentially different load order, including the light plugin slots.
        const auto* file = data ? data->LookupLoadedModByName(name) : nullptr;
        if (!file && data) {
            file = data->LookupLoadedLightModByName(name);
        }
        RE::GFxValue row;
        p.movie->CreateObject(&row);
        setString(p, row, "name", name.c_str());
        row.SetMember("loadedIndex", file ? file->GetPartialIndex() : 255u);
        mods.PushBack(row);
    };
    for (const auto& name : preset.modNames) {
        append(name);
    }
    for (const auto& [index, name] : preset.mods) {
        append(name);
    }
    // Some exports omit light plugins from the legacy dependency tables.
    // Report them in the browser even when we can keep the current cosmetic.
    for (const auto& part : preset.parts) {
        const auto key = formKey(part,preset);
        if (!key.plugin.empty()) append(key.plugin);
    }
    if (!preset.headTexture.empty()) {
        const auto key = formKey({0,0,preset.headTexture},preset);
        if (!key.plugin.empty()) append(key.plugin);
    }
    p.args[1].SetMember("mods", mods);
}

}  // namespace

void describePreset(Params& p, const Preset& preset,
    const std::vector<RE::BGSHeadPart*>& parts, bool applying)
{
    auto& out = p.args[1];
    RE::GFxValue tints;
    p.movie->CreateArray(&tints);
    for (const auto& tint : preset.tints) {
        RE::GFxValue row;
        p.movie->CreateObject(&row);
        row.SetMember("index", tint.index);
        row.SetMember("color", tint.color);
        setString(p, row, "texture", tint.texture.c_str());
        tints.PushBack(row);
    }
    out.SetMember("tints", tints);
    if (applying) {
        if (preset.hairColor) {
            out.SetMember("hairColor", *preset.hairColor);
        }
        return;
    }

    describeMods(p, preset);
    RE::GFxValue headParts;
    p.movie->CreateArray(&headParts);
    for (const auto* part : parts) {
        const auto label = partLabel(part->fullName.c_str(), part->formEditorID.c_str());
        RE::GFxValue text;
        p.movie->CreateString(&text, label.c_str());
        headParts.PushBack(text);
    }
    out.SetMember("headParts", headParts);

    const auto namedValue = [&](const char* name, double value) {
        RE::GFxValue row;
        p.movie->CreateObject(&row);
        setString(p, row, "name", name);
        row.SetMember("value", value);
        return row;
    };
    if (preset.weight) {
        out.SetMember("weight", namedValue(localized("sRSMWeight","Weight"), *preset.weight));
    }
    if (preset.hairColor) {
        out.SetMember("hair", namedValue(localized("sRSMHairColorPresets","Hair color"), *preset.hairColor));
    }

    RE::GFxValue morphs;
    p.movie->CreateArray(&morphs);
    const auto appendMorph = [&](const char* name, double value, unsigned type, std::size_t index) {
        auto row = namedValue(name, value);
        row.SetMember("type", type);
        row.SetMember("index", static_cast<double>(index));
        morphs.PushBack(row);
    };
    for (std::size_t i = 0; i < preset.presets.size() && i < std::size(presetNames); ++i) {
        appendMorph(localized(presetKeys[i],presetNames[i]), preset.presets[i], 0, i);
    }
    for (std::size_t i = 0; i < preset.morphs.size() && i < std::size(morphNames); ++i) {
        if (preset.morphs[i] != (std::numeric_limits<float>::max)()) {
            appendMorph(localized(morphKeys[i],morphNames[i]), preset.morphs[i], 1, i);
        }
    }
    movie::visitExtraMorphs(preset.extra,[&](const char* name,double value,unsigned type,std::size_t index) {
        const auto label = menu::displayLabel(name,false,translatedLabel);
        appendMorph(label.c_str(),value,type,index);
    });
    out.SetMember("morphs", morphs);
}

}  // namespace orm::plugin
