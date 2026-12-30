#include "orm/Preset.h"
#include "orm/EditorHistory.h"
#include "orm/PresetRepair.h"
#include "orm/Characters.h"
#include "ReplayInput.h"
#include "orm/PresetFiles.h"
#include "PresetDocument.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {

// Read only the player body. The round trip takes place entirely in memory.
// Treat all owners as active so no profile lookup can hide an order change.
void checkBody(const obm::Snapshot& source)
{
    constexpr auto id=20u;
    orm::Preset p;
    p.hairColor=0x654321u;
    p.extra.body=source.morphs;
    p.bodyRegistrationOrder=true;
    const auto document=orm::serializePreset(p,1,1);
    if (openrm::presets::ParseDocument(document).hairColor!=p.hairColor)
        throw std::runtime_error("Upstream reader rejected body export");
    auto imported=orm::parsePreset(document);
    orm::characters::prepareBody(imported,[](std::string_view) {return true;});
    obm::Store target;
    target.replaceActor(id,imported.extra.body,false);
    const auto after=target.snapshot(id);
    if (after.morphs.size()!=source.morphs.size()) throw std::runtime_error("Body row count changed");
    std::size_t owners{},markers{};
    for (const auto& [name,keys]:source.morphs) {
        const auto& found=after.morphs.at(name);
        if (found.size()!=keys.size()) throw std::runtime_error("Body owner count changed");
        std::vector<std::pair<std::string,float>> initial,restored;
        keys.inOrder([&](const auto& key,float value) {initial.emplace_back(key,value);});
        found.inOrder([&](const auto& key,float value) {
            restored.emplace_back(key,value);
            ++owners;
            if (!value) ++markers;
        });
        if (initial!=restored) throw std::runtime_error("Body key or registration order changed");
    }
    for (auto mode:{obm::Merge::add,obm::Merge::average,obm::Merge::legacy})
        if (obm::Store::sum(source,mode)!=obm::Store::sum(after,mode))
            throw std::runtime_error("Body result changed after preset export");
    std::cout<<"Preset body round trip passed for "<<source.morphs.size()<<" names, "
        <<owners<<" values and "<<markers<<" zero-valued entries in three modes\n";
}

void replayBody(const std::filesystem::path& path)
{
    const test_support::ReplayInput input(path);
    std::span<const std::uint8_t> bytes;
    input.each([&](auto tag,auto version,auto record) {
        if (tag!=orm::cosave::body) return;
        if (version!=1 || !bytes.empty() || record.empty()) throw std::runtime_error("Invalid BODY");
        bytes=record;
    });
    if (bytes.empty()) throw std::runtime_error("No ORMB body data");
    obm::Store store;
    store.replace(obm::decodeState(bytes));
    const auto player=store.snapshot(20);
    if (player.morphs.empty()) throw std::runtime_error("No player body registrations");
    checkBody(player);
}

struct Scratch {
    std::filesystem::path root = std::filesystem::temp_directory_path() /
        ("orm-interop-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Scratch()
    {
        if (!std::filesystem::create_directory(root)) {
            throw std::runtime_error("Could not create test root");
        }
    }
    ~Scratch()
    {
        std::error_code ec;
        std::filesystem::remove_all(root, ec);
    }
};

}  // namespace

int main(int argc, char** argv)
try {
    if (argc>=2 && std::string_view(argv[1])=="--body") {
        if (argc<3) throw std::runtime_error("Expected an ORMB co-save");
        for (int i=2;i<argc;++i) replayBody(argv[i]);
        return 0;
    }
    // Exercise the actual frontend reader against an on-disk backend export.
    Scratch scratch;
    const std::string path = "Data/SKSE/Plugins/CharGen/Presets/Test/Nord Female.jslot";
    orm::Preset p;
    p.mods = {{0, "Skyrim.esm"}, {0xFE123, "Hair.esp"}};
    p.parts = {{0, 0x12345, orm::formIdentifier("Skyrim.esm", 0x12345)},
        {3, 0xFE123ABC, orm::formIdentifier("Hair.esp", 0xFE123ABC)}};
    p.weight = 43.25F;
    p.hairColor = 0xABCDEF;
    p.tints = {{0, 0xFF775544, "textures/skin.dds"}, {2, 0, "textures/paint.dds"}};
    p.presets = {1, -1, 3, 5};
    p.morphs.resize(19);
    p.morphs[6] = -0.25F;
    p.bodyRegistrationOrder=true;
    p.extra.body["Hips"]={{"OBody",0.75F},{"CBBE",-0.25F}};
    p.extra.body["Marker"]={{"OClothe",0.F}};
    checkBody({p.extra.body,1});
    if (!openrm::presets::PresetPath(path) || !orm::writePresetFile(scratch.root, path,
            orm::serializePreset(p, 0x01070680, 0x02030010))) {
        throw std::runtime_error("Failed to export a compatible preset");
    }
    const auto file = orm::readPresetFile(scratch.root, path).value();
    const auto doc = openrm::presets::ParseDocument(file);
    if (doc.parts.size() != 2 || doc.tints.size() != 2 || doc.tints.at(1).color != 0 ||
        doc.SkinTone() != 0x775544 || doc.hairColor != p.hairColor || doc.mods != p.mods) {
        throw std::runtime_error("OpenRaceMenu read different appearance data");
    }
    const auto hair = openrm::presets::ResolveIdentity(doc.parts.at(1), doc);
    const auto loaded = orm::parsePreset(file);
    if (!hair.valid || hair.plugin != "Hair.esp" || hair.localID != 0x123ABC ||
        loaded.extra.body!=p.extra.body || !loaded.bodyRegistrationOrder ||
        loaded.morphs != p.morphs || loaded.presets != p.presets || loaded.weight != p.weight) {
        throw std::runtime_error("Lost plugin identity or native face settings");
    }
    // Check a native preview repair against a full current capture. A
    // missing active mask must retain its original slot and owner data.
    const auto checkEdits=[&](orm::Preset donor) {
        namespace s=orm::selection;
        donor.presets={2,-1,2,2};
        donor.morphs.resize(19);
        donor.morphs[0]=0.125F;
        donor.tints={{0,0xff112233,"textures/missing.dds"},{2,0xff102030,"textures/ok.dds"}};
        const auto mask=s::nose|s::tints;
        const auto report=s::review(donor,mask,true,[](auto){return true;},
            [](auto name){return name=="ok.dds";});
        const auto merged=s::merge(loaded,donor,mask,{}).preset;
        if (!report.allowed || report.issues.empty() || merged.presets[0]!=2 ||
            merged.morphs[0]!=0.125F || merged.presets[2]!=loaded.presets[2] ||
            merged.parts!=loaded.parts || merged.tints[0]!=loaded.tints[0] ||
            merged.tints[1].color!=0xff102030 || merged.extra!=loaded.extra)
            throw std::runtime_error("Repair or selection changed an unrelated field");
        return orm::serializePreset(merged,0x01070680,0x02030010);
    };
    const auto changed=checkEdits(loaded);
    orm::editor::History session;
    session.begin(scratch.root,{0x13746,1});
    session.checkpoint(file);
    session.checkpoint(changed);
    orm::editor::History reopened;
    reopened.begin(scratch.root,{0x13746,1});
    reopened.checkpoint(file);
    const auto recover=reopened.prepare(orm::editor::Action::recover);
    if (!recover || recover->json!=changed || !reopened.commit(*recover))
        throw std::runtime_error("Recovery lost a selected change");
    const auto undo=reopened.prepare(orm::editor::Action::undo);
    if (!undo || undo->json!=file || !reopened.commit(*undo) ||
        !reopened.status().redo || !reopened.finish() || orm::readPresetFile(scratch.root,path)!=file)
        throw std::runtime_error("Undo did not return to the original or rewrote a preset");
    // Additional reference .jslot files can be checked locally without being
    // included in the test suite or modified on disk.
    for (int i = 1; i < argc; ++i) {
        std::ifstream stream(argv[i], std::ios::binary);
        if (!stream) {
            throw std::runtime_error("Could not open reference preset");
        }
        const std::string bytes(std::istreambuf_iterator<char>(stream), {});
        const auto original = openrm::presets::ParseDocument(bytes);
        const auto parsed = orm::parsePreset(bytes);
        (void)checkEdits(parsed);
        const auto exported = orm::serializePreset(parsed, 0x01070680, 0x02030010);
        const auto result = openrm::presets::ParseDocument(exported);
        const auto again = orm::parsePreset(exported);
        if (original.parts.size() != result.parts.size() || original.hairColor != result.hairColor ||
            original.SkinTone() != result.SkinTone() || original.mods != result.mods ||
            parsed.parts != again.parts || parsed.tints != again.tints || parsed.morphs != again.morphs ||
            parsed.presets != again.presets || parsed.weight != again.weight ||
            parsed.bodyRegistrationOrder!=again.bodyRegistrationOrder ||
            parsed.headTexture != again.headTexture || parsed.extra != again.extra) {
            throw std::runtime_error("Reference preset lost native appearance data");
        }
        std::cout << "Round trip passed for " << argv[i] << '\n';
    }
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
