#include "orm/Text.h"
#include "orm/Preset.h"
#include "orm/Cosave.h"

#include <bit>
#include <iostream>
#include <stdexcept>

namespace {

void check(bool ok, const char* what)
{
    if (!ok) throw std::runtime_error(what);
}

void rejects(auto action)
{
    try { action(); }
    catch (const std::exception&) { return; }
    throw std::runtime_error("Malformed data accepted");
}

std::string binary(std::uint32_t version,std::string_view alias={})
{
    std::string bytes;
    const auto add = [&](std::uint32_t v, int n = 1) {
        for (int i = 0; i < n; ++i) bytes.push_back(static_cast<char>(v >> (8 * i)));
    };
    const auto text = [&](std::string_view name) {
        add(static_cast<std::uint32_t>(name.size()), 2);
        bytes += name;
    };
    bytes = "SKSE";
    add(version, 4); add(0, 4); add(0, 4);
    add(1); add(0); text("Skyrim.esm");
    add(1); add(2); add(0x12000, 4);
    add(std::bit_cast<std::uint32_t>(75.25F), 4);
    add(2); add(255); add(3);
    add(1); add(std::bit_cast<std::uint32_t>(0.5F), 4);
    add(0xC0FFEE, 4);
    add(1); add(0); add(0xFF332211, 4); text("skin.dds");
    add(alias.empty() ? 1 : 2); text("Jaw"); add(std::bit_cast<std::uint32_t>(-0.75F), 4);
    if (!alias.empty()) {text(alias);add(std::bit_cast<std::uint32_t>(0.625F),4);}
    if (version == 3) {
        add(1); add(2); text("head.dds");
    }
    return bytes;
}

void testLegacy()
{
    for (const auto version : {2, 3}) {
        const auto input = binary(version);
        const auto p = orm::parseLegacyPreset(input);
        check(p.weight == 75.25F && p.hairColor == 0xC0FFEE && p.presets[0] == -1 &&
            p.tints[0].color == 0xFF332211 && p.morphs[0] == 0.5F &&
            orm::formKey(p.parts.at(0), p).localId == 0x12000 && p.extra.custom.at("Jaw") == -0.75F,
            "Binary layout");
        check(version == 3 ? p.extra.faceTextures.at(2) == "head.dds" : p.extra.faceTextures.empty(),
            "Binary texture version");
        for (std::size_t i = 0; i < input.size(); ++i) {
            rejects([&] { (void)orm::parseLegacyPreset(std::string_view(input).substr(0, i)); });
        }
        rejects([&] { (void)orm::parseLegacyPreset(input + "more"); });
    }
    rejects([] { (void)orm::parseLegacyPreset(binary(4)); });
    check(orm::parseLegacyPreset(binary(3,"JAW")).extra.custom==orm::MorphValues{{"Jaw",0.625F}},
        "Legacy duplicate spelling did not use file order");
    rejects([]{(void)orm::parseLegacyPreset(binary(3,"Jaw"));});
    const auto bytes=binary(3);
    auto value=orm::parseLegacyPreset(bytes);
    check(orm::serializeLegacyPreset(value,0,0)==bytes,"Independent v3 binary layout");
    value.parts.push_back({4,0xFE123ABC,"A.esl|123ABC"});
    value.parts.push_back({6,0xFE125ABC,"B.esl|125ABC"});
    value.extra.custom["Zero"]=0;
    const auto zones=orm::serializeLegacyPreset(value,0x07080000,0x02030000);
    auto read=orm::parseLegacyPreset(zones);
    check(read.mods.size()==3 && read.parts.size()==3 && read.extra.custom.size()==1 &&
        orm::formKey(read.parts[1],read).plugin=="A.esl" &&
        orm::formKey(read.parts[2],read).plugin=="B.esl" &&
        orm::runtimeFormId(orm::formKey(read.parts[2],read).localId,0xFE023)==0xFE023ABC,
        "Light indices must not collide or retain stale order");
    auto old=bytes;
    old[17]=static_cast<char>(0xFE);
    old[35]=static_cast<char>(0xFE);
    auto single=orm::parseLegacyPreset(old);
    check(single.mods.contains(0xFE012) && orm::formKey(single.parts[0],single).plugin=="Skyrim.esm",
        "Recovered single FE plugin");
    old[30]=2;
    old.insert(36,std::string("\x04\x10\x10\x03\xfe",5));
    rejects([&]{(void)orm::parseLegacyPreset(old);});
    value.tints.front().index=256;
    rejects([&]{(void)orm::serializeLegacyPreset(value,0,0);});
    value.tints.front().index=0;
    value.tints.front().texture=std::string(260,'T');
    rejects([&]{(void)orm::serializeLegacyPreset(value,0,0);});
    value.tints.clear();
    value.extra.custom.clear();
    for (int i=0;i<256;++i) value.extra.custom[std::to_string(i)]=1;
    rejects([&]{(void)orm::serializeLegacyPreset(value,0,0);});
    auto corrupt = binary(3);
    corrupt[18] = corrupt[19] = static_cast<char>(0xFF);
    rejects([&] { (void)orm::parseLegacyPreset(corrupt); });
}

void testExtra()
{
    const auto json = R"({
        "morphs":{"custom":[{"name":"Example","value":0.75}],"sculptDivisor":10000,
            "sculpt":[{"host":"face.tri","vertices":10,"data":[[2,1000,-500,33]]}]},
        "bodyMorphs":[{"name":"Size","keys":[{"key":"OBody","value":0},{"key":"Mod","value":0.5}]},
            {"name":"Old","value":0.25}],
        "overrides":[{"node":"Body [Ovl0]","values":[{"key":9,"index":0,"type":2,"data":"paint.dds"},
            {"key":7,"index":-1,"type":3,"data":4294967295}]}],
        "skinOverrides":[{"firstPerson":false,"slotMask":4,"values":[{"key":8,"type":4,"data":0.7}]}],
        "transforms":[{"firstPerson":true,"node":"Head","keys":[{"name":"K","values":[
            {"key":30,"type":4,"index":0,"data":1.2}]}]}],
        "faceTextures":[{"index":1,"texture":"skin_msn.dds"}],
        "future":{"abc":123},"actor":{"customName":"test"}
    })";
    auto data = orm::parseAppearance(json);
    check(data.sculpt.at("face.tri").offsets.at(2) == orm::Vec3{0.1F, -0.05F, 0.0033F}, "Sculpt divisor");
    check(data.body.at("Size").at("OBody") == 0 && data.body.at("Old").at("RSMLegacy") == 0.25F, "Keyed body");
    check(std::get<std::int32_t>(data.overrides[0].values[1].data) == -1 && data.transforms[0].firstPerson &&
        data.metadata.contains("future"), "Typed properties and metadata");
    check(orm::parseAppearance(orm::serializeAppearance(data)) == data, "Co-save round trip");
    data.sculpt.at("face.tri").offsets[4] = {0.00123567F, 0, 0};
    orm::Preset p;
    p.weight = 50.0F;
    p.extra = data;
    check(orm::parsePreset(orm::serializePreset(p, 0, 0)).extra == data, "Exact editor offset round trip");
    for (const auto* bad : {
        R"({"morphs":{"sculpt":[{"host":"a","vertices":2,"data":[[2,0,0,0]]}]}})",
        R"({"morphs":{"sculpt":[{"host":"a","data":[[0,1,2],[0,1,2,3]]}]}})",
        R"({"morphs":{"sculpt":[{"host":"a","data":[[1,0,0,0],[1,0,0,0]]}]}})",
        R"({"bodyMorphs":[{"name":"x","keys":[{"key":"OBody","value":1e30}]}]})",
        R"({"overrides":[{"node":"n","values":[{"key":9,"type":2,"data":"../mask.dds"}]}]})",
        R"({"overrides":[{"node":"n","values":[{"key":6,"type":1,"data":1234}]}]})",
        R"({"faceTextures":[{"index":1,"texture":"X:/bad.dds"}]})"}) {
        rejects([&] { (void)orm::parseAppearance(bad); });
    }
}
}

int main()
try {
    using orm::cosave::AppearanceBudget;
    using orm::cosave::maxJson;
    AppearanceBudget saving, loading;
    for (int i=0; i<4; ++i) {
        const auto n = maxJson - AppearanceBudget::header;
        saving.json(n);
        loading.record(n + AppearanceBudget::header);
        check(saving.used() == loading.used(),"LOOK and FACE sizes diverged");
    }
    check(saving.used() == AppearanceBudget::limit,"Exact 128 MiB boundary");
    rejects([&] { saving.json(1); });
    rejects([&] { loading.record(AppearanceBudget::header+1); });
    AppearanceBudget reset;
    rejects([&] { reset.json(0); });
    rejects([&] { reset.json(SIZE_MAX); });
    rejects([&] { reset.json(maxJson+1); });
    rejects([&] { reset.record(AppearanceBudget::header); });
    rejects([&] { reset.record(SIZE_MAX); });
    check(reset.used()==0,"Invalid lengths must not consume budget");
    reset.json(maxJson);
    check(reset.used()==maxJson+AppearanceBudget::header,"Single maximum-size payload");
    check(!orm::real("") && !orm::natural("0x",16) && !orm::natural("5",1),"Empty numeric fields");
    testLegacy();
    testExtra();
    return 0;
} catch (const std::exception& ex) {
    std::cerr << ex.what() << '\n';
    return 1;
}
