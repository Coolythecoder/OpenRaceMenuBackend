#include "orm/Preset.h"

#include <iostream>
#include <limits>
#include <stdexcept>

namespace {

constexpr std::string_view sample = R"({
    "version":{"signature":1163086675,"formatVersion":3},
    "mods":[{"index":0,"name":"Skyrim.esm"},{"index":1040675,"name":"Hair.esp"}],
    "modNames":["Skyrim.esm","Hair.esp"],
    "headParts":[
        {"type":0,"formId":74565,"formIdentifier":"Skyrim.esm|012345"},
        {"type":3,"formId":4262607548,"formIdentifier":"Hair.esp|123ABC"}
    ],
    "actor":{"weight":62.5,"hairColor":3626360,"headTexture":"Skyrim.esm|034567"},
    "morphs":{"default":{
        "presets":[2,-1,255,4294967295],
        "morphs":[0.25,0,-0.5,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0.125,0]
    }},
    "tintInfo":[
        {"index":0,"color":-15654349,"texture":"actors\\character\\tintmasks\\skin.dds"},
        {"index":7,"color":0,"texture":"actors\\character\\tintmasks\\paint.dds"}
    ]
})";

void check(bool ok, const char* message)
{
    if (!ok) {
        throw std::runtime_error(message);
    }
}

void expectFailure(auto operation, const char* message)
{
    try {
        operation();
    } catch (const std::exception&) {
        return;
    }
    throw std::runtime_error(message);
}

std::string changed(std::string_view before, std::string_view after)
{
    std::string json(sample);
    const auto pos = json.find(before);
    check(pos != std::string::npos, "Missing fixture field");
    json.replace(pos, before.size(), after);
    return json;
}

void testRoundTrip()
{
    const auto p = orm::parsePreset(sample);
    check(p.extra.empty() && p.mods.at(0xFE123) == "Hair.esp" && p.modNames.size() == 2,
        "Light plugin index or dependency list");
    check(p.parts.size() == 2 && p.parts[1] == orm::Part{3, 0xFE123ABCu, "Hair.esp|123ABC"},
        "Head part ordinal and identity");
    check(p.weight == 62.5f && p.hairColor == 0x375578u && p.headTexture == "Skyrim.esm|034567",
        "Actor appearance");
    check(p.presets == std::vector<std::int32_t>{2, -1, -1, -1}, "Default preset sentinels");
    check(p.morphs.size() == 19 && p.morphs[2] == -0.5f && p.morphs[17] == 0.125f, "Face morphs");
    check(p.tints.size() == 2 && p.tints[0].color == 0xFF112233u && p.tints[1].color == 0 &&
        p.tints[1].index == 7, "Signed ARGB and transparent tint");

    const auto saved = orm::serializePreset(p, 0x01064920, 0x02020060);
    const auto copy = orm::parsePreset(saved);
    check(copy.mods == p.mods && copy.modNames == p.modNames && copy.parts == p.parts &&
        copy.weight == p.weight && copy.hairColor == p.hairColor && copy.headTexture == p.headTexture &&
        copy.presets == p.presets && copy.morphs == p.morphs && copy.tints == p.tints &&
        copy.extra.empty(), "Serialized appearance changed");

    const auto extended = changed(R"("default":)", R"("custom":[{"name":"NoseTilt","value":0.25}],"default":)");
    check(!orm::parsePreset(extended).extra.empty(), "Undetected custom morph");
    const auto aliases=changed(R"("default":)",
        R"("custom":[{"name":"noseTilt","value":0.25},{"name":"NOSETILT","value":-0.5}],"default":)");
    auto aliasPreset=orm::parsePreset(aliases);
    check(aliasPreset.extra.custom==orm::MorphValues{{"noseTilt",-0.5F}} &&
        orm::parsePreset(orm::serializePreset(aliasPreset,0,0)).extra.custom==aliasPreset.extra.custom,
        "Preset channel order changed after case folding");
    const auto unset = orm::parsePreset(changed("0.125,0]", "0.125,3.402823466385289e+38]"));
    check(unset.morphs.back() == std::numeric_limits<float>::max(), "Reserved morph sentinel");
    check(orm::parsePreset(orm::serializePreset(unset, 0, 0)).morphs == unset.morphs,
        "Lost reserved morph sentinel when saving");
}

void testResolution()
{
    const auto p = orm::parsePreset(sample);
    check(orm::formIdentifier("Skyrim.esm", 0x02012345) == "Skyrim.esm|012345", "Plugin identity");
    const auto full = orm::formKey(p.parts[0], p);
    check(full.plugin == "Skyrim.esm" && full.localId == 0x12345, "Full plugin ID");
    const auto light = orm::formKey(p.parts[1], p);
    check(light.plugin == "Hair.esp" && light.localId == 0x123ABC, "Explicit light ID preserves prefix");
    check(orm::runtimeFormId(light.localId, 0xFE777) == 0xFE777ABCu,
        "Do not reuse an old light-plugin prefix");
    check(orm::runtimeFormId(full.localId, 0x11) == 0x11012345u, "Rebase a regular plugin");
    expectFailure([] { (void)orm::runtimeFormId(0x100, 0xFF); }, "Unloaded mod resolved");
    check(orm::colorDistance(0xFF123456u, 0x123456u) == 0 &&
        orm::colorDistance(0, 0xFFFFFFu) == 3 * 255 * 255 &&
        orm::colorDistance(0x010101u, 0x020304u) == 14, "Palette color matching");
    const auto editor = orm::formKey({0, 0, "NordBrow03"}, p);
    check(editor.plugin.empty() && editor.editorId == "NordBrow03", "Editor ID");

    const auto legacy = orm::formKey({0, 74565, ""}, p);
    check(legacy.plugin == "Skyrim.esm" && legacy.localId == 0x12345, "Legacy full plugin");
    const auto legacyLight = orm::formKey({3, 0xFE123ABCu, ""}, p);
    check(legacyLight.plugin == "Hair.esp" && (legacyLight.localId & 0xFFF) == 0xABC, "Legacy light plugin");
    expectFailure([&] { (void)orm::formKey({0, 0x02012345, ""}, p); }, "Unmapped plugin accepted");
}

void testRejections()
{
    const auto reject = [](const std::string& json, const char* message) {
        expectFailure([&] { (void)orm::parsePreset(json); }, message);
    };
    reject("{", "Truncated JSON");
    reject(changed("1163086675", "1234"), "Wrong signature");
    reject(changed(R"("formatVersion":3)", R"("formatVersion":4)"), "Future format");
    reject(changed(R"(74565,"formIdentifier":"Skyrim.esm|012345")", "33628997"), "Unmapped legacy form");
    reject(changed("Hair.esp|123ABC", "Hair.esp|123XYZ"), "Invalid hex identifier");
    reject(changed("62.5", "101"), "Out-of-range weight");
    reject(changed("0.25", "1e999"), "Non-finite morph");
    reject(changed("0.125,0]", "0.125,1e20]"), "Arbitrary huge number treated as unset");
    reject(changed("4294967295]", "4294967295,0]"), "Too many face presets");
    reject(changed("0.125,0]", "0.125,0,0]"), "Too many face morphs");
    reject(changed(R"("index":7)", R"("index":0)"), "Duplicate tint slot");
    reject(changed("skin.dds", R"(..\\skin.dds)"), "Texture traversal");
    reject(changed(R"(actors\\character\\tintmasks\\skin.dds)", R"(C:\\skin.dds)"), "Absolute texture");
    const auto nested = std::string(65, '[') + "0" + std::string(65, ']');
    reject(changed("{", R"({"extra":)" + nested + ","), "Excessive nesting in unknown field");
}

}  // namespace

int main()
try {
    testRoundTrip();
    testResolution();
    testRejections();
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
