#include "orm/PresetFiles.h"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <system_error>

namespace {

namespace fs = std::filesystem;
using namespace std::chrono;

constexpr std::string_view base = "Data/SKSE/Plugins/CharGen/Presets";
constexpr std::string_view both[] = {"*.jslot", "*.slot"};

void check(bool ok, const char* message)
{
    if (!ok) {
        throw std::runtime_error(message);
    }
}

struct Fixture {
    fs::path root = fs::temp_directory_path() /
        ("orm-preset-files-" + std::to_string(steady_clock::now().time_since_epoch().count()));

    Fixture() { check(fs::create_directory(root), "Could not create private test folder"); }
    ~Fixture()
    {
        std::error_code ignored;
        fs::remove_all(root, ignored);
    }
};

void writeFixture(const fs::path& path)
{
    std::ofstream file(path, std::ios::binary);
    file << "{}";
    file.close();
    check(file.good(), "Could not write test fixture");
}

void testListing(const fs::path& root)
{
    check(orm::listPresetFiles(root, base, both).empty(), "Missing preset directory");
    const auto presets = root / base;
    check(!fs::exists(presets), "Listing created a directory");
    const auto subfolder = presets / u8"H\u00e9lga";
    fs::create_directories(subfolder);
    writeFixture(subfolder / u8"\u96ea.jslot");
    writeFixture(presets / "Zara.JsLoT");
    writeFixture(presets / "Ayla.slot");
    writeFixture(presets / "Zara.jslot.bak");
    writeFixture(presets / "thumbnail.dds");
    writeFixture(presets / ".jslot");
    writeFixture(presets / ".slot");
    fs::last_write_time(presets / "Zara.JsLoT", fs::file_time_type::clock::now() - days(2));

    const auto files = orm::listPresetFiles(root, R"(data\skse\plugins\chargen\presets\)", both);
    check(files.size() == 3, "Only immediate subdirectories and matching files should be listed");
    const auto folderPath = std::string(base) + "/H\xc3\xa9lga";
    check(files[0].directory && files[0].path == folderPath && files[0].size == 0, "UTF-8 folder");
    check(files[1].name == "Ayla.slot" && files[2].name == "Zara.JsLoT", "Stable order and casing");
    check(!files[2].directory && files[2].size == 2, "File size must be in bytes");
    const auto expected = system_clock::now() - days(2);
    check(abs(sys_time<milliseconds>(milliseconds(files[2].modifiedMs)) - expected) < minutes(1),
        "Modification time must be Unix milliseconds");

    const auto nested = orm::listPresetFiles(root, files[0].path, both);
    check(nested.size() == 1 && nested[0].name == "\xe9\x9b\xaa.jslot" &&
        nested[0].path == folderPath + "/" + nested[0].name, "PresetIndex folder round trip");
    constexpr std::string_view jsonOnly[] = {"*.JSLOT", "*.jslot"};
    const auto filtered = orm::listPresetFiles(root, base, jsonOnly);
    check(filtered.size() == 2 && filtered[0].directory && filtered[1].name == "Zara.JsLoT",
        "Filters must preserve subfolders without duplicating files");
}

void testBoundaries(const fs::path& root)
{
    const auto presets = root / base;
    const auto outside = presets.parent_path() / "PresetsBackup";
    fs::create_directories(outside / "Sub");
    writeFixture(outside / "Private.jslot");
    writeFixture(outside / "Sub" / "Private.jslot");
    constexpr std::string_view wildcard[] = {"*.*"};
    check(orm::listPresetFiles(root, base, {}).empty(), "Empty filters");
    check(orm::listPresetFiles(root, base, wildcard).empty(), "Unrestricted wildcard");
    check(orm::listPresetFiles(root, "Data/SKSE/Plugins/CharGen", both).empty(), "Parent folder");
    for (const auto suffix : {"Backup", "/../PresetsBackup", "\\..\\PresetsBackup", "/.", "/.. ",
             "//", "/Ayla.slot", "/missing", "/C:/Data"}) {
        check(orm::listPresetFiles(root, std::string(base) + suffix, both).empty(), "Invalid folder path");
    }

    std::error_code ec;
    fs::create_directory_symlink(outside, presets / "Link", ec);
    if (!ec) {
        check(orm::listPresetFiles(root, base, both).size() == 3, "Directory links must stay hidden");
        check(orm::listPresetFiles(root, std::string(base) + "/Link/Sub", both).empty(), "Linked ancestor");
        const auto linked = std::string(base) + "/Link/Sub/Private.jslot";
        check(!orm::readPresetFile(root, linked) && !orm::writePresetFile(root, linked, "[]"),
            "Access through a linked directory");
    } else {
        std::cout << "Directory symlink test skipped: " << ec.message() << '\n';
    }
    fs::create_symlink(outside / "Private.jslot", presets / "Link.jslot", ec);
    if (!ec) {
        check(orm::listPresetFiles(root, base, both).size() == 3, "File links must stay hidden");
        const auto linked = std::string(base) + "/Link.jslot";
        check(!orm::readPresetFile(root, linked) && !orm::writePresetFile(root, linked, "[]"),
            "Direct file link");
        check(fs::is_symlink(presets / "Link.jslot"), "Original link was replaced");
    } else {
        std::cout << "File symlink test skipped: " << ec.message() << '\n';
    }
}

void testReadWrite(const fs::path& root)
{
    fs::create_directory(root);
    const auto presets = root / base;
    const auto path = std::string(base) + "/H\xc3\xa9lga/Player.JsLoT";
    check(!orm::readPresetFile(root, path) && !fs::exists(presets), "Read created a directory");
    for (const auto suffix : {"/file.slot", "/file.jslot.bak", "/.jslot", "/dir/../file.jslot",
             "/dir//file.jslot", "/file.jslot/", "/Nul.JsLot", "/CON .jslot", "/pRn.data.jslot",
             "/COM3/file.jslot", "/LPT\xc2\xb2.jslot", "/dir./file.jslot", "/bad /file.jslot",
             "/file:stream.jslot", "/file*.jslot", "/a\tb.jslot", "Backup/file.jslot"}) {
        const auto invalid = std::string(base) + suffix;
        check(!orm::writePresetFile(root, invalid, "{}") && !orm::readPresetFile(root, invalid),
            "Invalid preset path");
    }
    check(!fs::exists(presets), "Invalid writes created a preset folder");
    constexpr std::string_view original = "{\r\n  \"name\":\"H\xc3\xa9lga\"\r\n}\r\n";
    check(orm::writePresetFile(root, path, original), "First save must create all missing directories");
    check(orm::readPresetFile(root, path) == original, "Binary UTF-8 round trip");
    const auto legacy=std::string(base)+"/Player.SLOT";
    const std::string bytes("SKSE\x03\0\0\0",8);
    check(!orm::writePresetFile(root,path,bytes,true,true) &&
        !orm::writePresetFile(root,legacy,"{}") &&
        orm::writePresetFile(root,legacy,bytes,true,true) && orm::readPresetFile(root,legacy)==bytes &&
        orm::readPresetFile(root,path)==original,"Format-specific binary write");
    const auto folder = presets / u8"H\u00e9lga";
    const auto disk = folder / "Player.JsLoT";
    check(!orm::writePresetFile(root, path, {}), "Empty overwrite");
    check(orm::readPresetFile(root, path) == original, "Failed write changed an existing preset");

    // A locked destination may refuse replacement on Windows. On systems that
    // allow it, an already open handle must still read the complete old file.
    std::ifstream held(disk, std::ios::binary);
    check(held.good(), "Open saved file");
    const bool replaced = orm::writePresetFile(root, path, "{}");
    std::string oldBytes(original.size(), '\0');
    held.read(oldBytes.data(), static_cast<std::streamsize>(oldBytes.size()));
    check(oldBytes == original, "Write truncated the previous file in place");
    held.close();
    check(orm::readPresetFile(root, path) == (replaced ? "{}" : original), "Incorrect replacement result");
    check(orm::writePresetFile(root, path, "[]") && orm::readPresetFile(root, path) == "[]",
        "Replacement after closing the original");
    for (const auto& entry : fs::directory_iterator(folder)) {
        check(entry.path() == disk, "A staged file was left behind");
    }
    check(orm::writePresetFile(root, path, "replacement", true) &&
        orm::writePresetFile(root, path, "newer", true), "Backup on overwrite");
    std::ifstream backup(folder / "Player.JsLoT.bak", std::ios::binary);
    const std::string before{std::istreambuf_iterator<char>(backup), {}};
    check(before == "[]", "Original backup was replaced");

    constexpr std::size_t limit = 32 * 1024 * 1024;
    std::string large(limit, ' ');
    large.front() = '{';
    large.back() = '}';
    check(orm::writePresetFile(root, path, large) && orm::readPresetFile(root, path) == large,
        "Exact 32 MiB limit");
    large.push_back(' ');
    check(!orm::writePresetFile(root, path, large) && fs::file_size(disk) == limit, "Oversized write");
    fs::resize_file(disk, limit + 1);
    check(!orm::readPresetFile(root, path), "Oversized read");
}

void testHeads(const fs::path& root)
{
    fs::create_directory(root);
    const auto folder = std::string("Data/SKSE/Plugins/CharGen");
    const auto stem = folder+"/H\xc3\xa9lga/Face";
    const auto file = stem+".nif";
    constexpr std::string_view filters[]{"*.nif","*.dds"};
    constexpr std::string_view mixed[]{"*.nif","*.jslot"};
    for (const auto path : {"/../face","/folder/../other","/Nul","/folder///file","/bad./file","/bad ","/"}) {
        check(!orm::writeHeadFiles(root,folder+path,"NIF","DDS"),"Bad head path");
    }
    check(!orm::writeHeadFiles(root,"Data/SKSE/Plugins/CharGenOther/test","NIF","DDS"),"Wrong head root");
    check(orm::writeHeadFiles(root,stem,"Head 1","Tint 1"),"First head export");
    check(orm::readHeadFile(root,file.substr(5)) == "Head 1","Read using SKSE/ prefix");
    check(!orm::readHeadFile(root,stem+".dds") && !orm::readPresetFile(root,file),"File types cannot mix");
    writeFixture(root/folder/".nif");
    writeFixture(root/folder/".dds");
    check(orm::listPresetFiles(root,folder,mixed).empty(),"Mixed types");
    check(orm::listPresetFiles(root,folder,filters).size() == 1,"Head import subfolder");
    auto dir = root / folder / u8"H\u00e9lga";
    const auto read = [&](const char* name) {
        std::ifstream in(dir/name,std::ios::binary);
        return std::string{std::istreambuf_iterator<char>(in),{}};
    };
    check(orm::writeHeadFiles(root,stem,"Head 2","Tint 2"),"Head replacement");
    check(read("Face.nif.bak") == "Head 1" && read("Face.dds.bak") == "Tint 1","Head backups");
    std::ifstream locked(dir/"Face.nif",std::ios::binary);
    const auto replaced = orm::writeHeadFiles(root,stem,"Head 3","Tint 3");
    locked.close();
    check(read("Face.nif") == (replaced ? "Head 3" : "Head 2") &&
        read("Face.dds") == (replaced ? "Tint 3" : "Tint 2"),"Paired rollback on failed NIF write");
    check(orm::writeHeadFiles(root,stem,"Head 4","Tint 4") && read("Face.nif.bak") == "Head 1" &&
        read("Face.dds.bak") == "Tint 1","Keep first backup");
    check(!orm::writeHeadFiles(root,stem,"Head 5",{}) && read("Face.nif") == "Head 4","Reject incomplete export");
    check(orm::listPresetFiles(root,stem.substr(0,stem.rfind('/')),filters).size() == 2,"Restrict head browser");
    check(std::distance(fs::directory_iterator(dir),fs::directory_iterator{}) == 4,"No staged files remaining");
}

void testDye(const fs::path& root)
{
    fs::create_directories(root);
    const auto dds = "DDS "+std::string(250,'x');
    std::string previous;
    auto read = [&](const std::string& file) {
        auto relative = file;
        std::ranges::replace(relative,'\\','/');
        check(relative.starts_with("Textures/Interface/OpenRaceMenuBackend/orm-dye-"),"Unexpected temp path");
        check(previous!=relative,"Cached texture name reused");
        previous=relative;
        std::ifstream in(root/"Data"/relative,std::ios::binary);
        return std::string{std::istreambuf_iterator<char>(in),{}}==dds;
    };
    check(!orm::files::withDyeTexture(root,"DDS ",read),"Short temporary DDS");
    check(orm::files::withDyeTexture(root,dds,read),"Load temporary DDS");
    check(!fs::exists(root/"Data"/previous),"Temporary DDS survived success");
    check(!orm::files::withDyeTexture(root,dds,[&](auto& path) {return !read(path);}),"Failed load reported success");
    check(!fs::exists(root/"Data"/previous),"Temporary DDS survived failure");
    try {
        (void)orm::files::withDyeTexture(root,dds,[&](auto& path) -> bool {
            read(path);
            throw std::logic_error("failed to load");
        });
        check(false,"Expected exception");
    } catch (const std::logic_error&) {}
    check(!fs::exists(root/"Data"/previous),"Temporary DDS survived exception");
    using orm::files::writeTintDump;
    const auto folder="Data/SKSE/Plugins/NiOverride/Exported/TintMasks";
    for (auto bad:{"", "../old.dds","textures/../bad.dds","/outside.dds","c:/outside.dds",
                   "a.txt","a//b.dds","foo/NUL.dds","malformed/.dds","bar.dds:meta.dds"})
        check(!writeTintDump(root,bad,dds),"unsafe diagnostic path");
    check(!writeTintDump(root,"a.dds","bad") && !fs::exists(root/folder),"invalid output created a folder");
    auto one=writeTintDump(root,"textures\\armor\\cloth.DDS",dds);
    auto two=writeTintDump(root,"textures/armor/cloth.dds",dds+" second");
    check(one && *one==std::string(folder)+"/textures/armor/cloth.dds" &&
        two && *two==std::string(folder)+"/textures/armor/cloth-2.dds","diagnostic location or collision");
    const auto contents=[&](auto& path) {
        std::ifstream input(root/path,std::ios::binary);
        return std::string{std::istreambuf_iterator<char>(input),{}};
    };
    check(contents(*one)==dds && contents(*two)==dds+" second","earlier dump changed");
    std::error_code ec;
    fs::create_directory_symlink(root,root/folder/"alias",ec);
    if (!ec) check(!writeTintDump(root,"alias/unexpected.dds",dds) && !fs::exists(root/"unexpected.dds"),
        "linked directory redirected an export");
}

}  // namespace

int main()
try {
    const Fixture fixture;
    testListing(fixture.root);
    testBoundaries(fixture.root);
    testReadWrite(fixture.root / "io");
    testHeads(fixture.root / "heads");
    testDye(fixture.root / "dye");
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
