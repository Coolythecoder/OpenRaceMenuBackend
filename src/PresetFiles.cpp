#include "orm/PresetFiles.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <fstream>
#include <format>
#include <memory>
#include <mutex>
#include <ranges>
#include <system_error>

namespace orm {
namespace {

namespace fs = std::filesystem;
constexpr std::string_view presetRoot = "Data/SKSE/Plugins/CharGen/Presets";
constexpr std::string_view headRoot = "Data/SKSE/Plugins/CharGen";
constexpr std::size_t maxMenuPath=1024;
constexpr std::size_t maxPresetSize = 32 * 1024 * 1024;
constexpr std::size_t maxHeadSize = 128 * 1024 * 1024;

bool sameAscii(std::string_view left, std::string_view right)
{
    const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c; };
    return std::ranges::equal(left, right, {}, lower, lower);
}

bool validComponent(std::string_view name)
{
    if (name.empty() || name.back() == '.' || name.back() == ' ' ||
        name.find_first_of("/\\:*?\"<>|") != std::string_view::npos ||
        std::ranges::any_of(name, [](unsigned char c) { return c < 32; })) {
        return false;
    }
    // Windows resolves device names even with an extension or intervening spaces.
    auto stem = name.substr(0, name.find('.'));
    while (stem.ends_with(' ')) {
        stem.remove_suffix(1);
    }
    for (const auto device : {"CON", "AUX", "PRN", "NUL", "CONIN$", "CONOUT$", "CLOCK$"}) {
        if (sameAscii(stem, device)) {
            return false;
        }
    }
    if (sameAscii(stem.substr(0, 3), "COM") || sameAscii(stem.substr(0, 3), "LPT")) {
        const auto number = stem.substr(3);
        if ((number.size() == 1 && number[0] >= '0' && number[0] <= '9') ||
            number == "\xc2\xb9" || number == "\xc2\xb2" || number == "\xc2\xb3") {
            return false;
        }
    }
    return true;
}

enum class Access { list, read, write };
enum class Format { preset, binaryPreset, head, tint, slot, exportedHead, exportedTint, faceGeom, faceTint, dye, tintDump };

std::string_view directory(Format format)
{
    switch (format) {
    case Format::binaryPreset:
    case Format::preset: return presetRoot;
    case Format::exportedHead: return "Data/Meshes/CharGen/Exported";
    case Format::exportedTint: return "Data/Textures/CharGen";
    case Format::faceGeom: return "Data/Meshes/Actors/Character/FaceGenData/FaceGeom";
    case Format::faceTint: return "Data/Textures/Actors/Character/FaceGenData/FaceTint";
    case Format::dye: return "Data/Textures/Interface/OpenRaceMenuBackend";
    case Format::tintDump: return "Data/SKSE/Plugins/NiOverride/Exported/TintMasks";
    default: return headRoot;
    }
}

struct PresetPath {
    fs::path disk;
    std::string menu;
};

std::optional<PresetPath> resolve(const fs::path& gameRoot, std::string_view menuPath, Access access,
    Format format = Format::preset)
{
    if (gameRoot.empty() || menuPath.size() > maxMenuPath) {
        return std::nullopt;
    }
    std::string path(menuPath);
    std::ranges::replace(path, '\\', '/');
    const auto root = directory(format);
    if (format != Format::preset && format != Format::binaryPreset && !sameAscii(std::string_view(path).substr(0,5),"Data/")) path.insert(0,"Data/");
    if (access == Access::list && path.ends_with('/')) {
        path.pop_back();
    }
    if (!sameAscii(std::string_view(path).substr(0, root.size()), root) ||
        (path.size() > root.size() && path[root.size()] != '/')) {
        return std::nullopt;
    }
    path.replace(0, root.size(), root);
    // Validate the whole request before creating even the first missing folder.
    for (auto part : path | std::views::split('/')) {
        if (!validComponent({part.begin(), part.end()})) {
            return std::nullopt;
        }
    }
    if (access != Access::list) {
        const auto file = std::string_view(path).substr(path.rfind('/') + 1);
        const bool json = file.size() > 6 && sameAscii(file.substr(file.size() - 6), ".jslot");
        const bool legacy = file.size() > 5 && sameAscii(file.substr(file.size() - 5), ".slot");
        if (format == Format::binaryPreset) {
            if (!legacy) return {};
        } else if (format == Format::preset || format == Format::slot) {
            if (!json && !(access == Access::read && legacy)) return {};
        } else {
            const bool nif = format == Format::head || format == Format::exportedHead || format == Format::faceGeom;
            if (file.size() <= 4 || !sameAscii(file.substr(file.size()-4),nif ? ".nif" : ".dds")) return {};
        }
    }

    // Keep the mod manager's virtual Data tree. Check every component before
    // descending so a symlink or junction cannot redirect a nested request.
    const fs::path relative(std::u8string(path.begin(), path.end()));
    auto disk = gameRoot;
    const auto folders = access == Access::list ? relative : relative.parent_path();
    for (const auto& part : folders) {
        disk /= part;
        auto status = fs::symlink_status(disk);
        if (access == Access::write && status.type() == fs::file_type::not_found) {
            fs::create_directory(disk);
            status = fs::symlink_status(disk);
        }
        if (!fs::is_directory(status)) {
            return std::nullopt;
        }
    }
    if (access != Access::list) {
        disk /= relative.filename();
        const auto status = fs::symlink_status(disk);
        if (!fs::is_regular_file(status) &&
            !(access == Access::write && status.type() == fs::file_type::not_found)) {
            return std::nullopt;
        }
    }
    return PresetPath{disk, path};
}

std::int64_t unixMilliseconds(fs::file_time_type time)
{
    using namespace std::chrono;
#if defined(_MSVC_STL_VERSION)
    const auto timestamp = clock_cast<system_clock>(time);
#else
    const auto timestamp = fs::file_time_type::clock::to_sys(time);
#endif
    return duration_cast<milliseconds>(timestamp.time_since_epoch()).count();
}

}  // namespace

std::vector<PresetFile> listPresetFiles(const fs::path& gameRoot, std::string_view menuPath,
    std::span<const std::string_view> filters)
try {
    if (gameRoot.empty() || filters.empty()) {
        return {};
    }
    const bool head = sameAscii(filters.front(),"*.nif") || sameAscii(filters.front(),"*.dds");
    for (const auto filter : filters) {
        if (head ? (!sameAscii(filter,"*.nif") && !sameAscii(filter,"*.dds")) :
            (!sameAscii(filter, "*.jslot") && !sameAscii(filter, "*.slot"))) {
            return {};
        }
    }

    const auto folder = resolve(gameRoot, menuPath, Access::list,head ? Format::head : Format::preset);
    if (!folder) {
        return {};
    }

    std::vector<PresetFile> entries;
    for (const auto& entry : fs::directory_iterator(folder->disk)) {
        // A neighboring file can be renamed between listing and stat.
        // Keep the valid rows and skip this entry in that case.
        try {
            const auto status=entry.symlink_status();
            const bool isFolder=fs::is_directory(status);
            if (!isFolder && !fs::is_regular_file(status)) continue;
            const auto bytes=entry.path().filename().u8string();
            const std::string name(bytes.begin(),bytes.end());
            if (!validComponent(name) || folder->menu.size()+1+name.size()>maxMenuPath) continue;
            const auto matches=[&](std::string_view filter) {
                const auto suffix=filter.substr(1);
                return name.size()>suffix.size() &&
                    sameAscii(std::string_view(name).substr(name.size()-suffix.size()),suffix);
            };
            if (isFolder || std::ranges::any_of(filters,matches)) {
                entries.push_back({folder->menu+'/'+name,name,isFolder,isFolder ? 0 : entry.file_size(),
                    unixMilliseconds(entry.last_write_time())});
            }
        } catch (const std::system_error&) {
            continue;
        }
    }
    std::ranges::sort(entries, [](const PresetFile& a, const PresetFile& b) {
        return a.directory != b.directory ? a.directory : a.name < b.name;
    });
    return entries;
} catch (const std::system_error&) {
    return {};
}

static std::optional<std::string> readBytes(const fs::path& gameRoot, std::string_view menuPath,Format format)
try {
    const auto file = resolve(gameRoot, menuPath, Access::read,format);
    if (!file) {
        return std::nullopt;
    }
    std::ifstream input(file->disk, std::ios::binary | std::ios::ate);
    const std::streamoff size = input.tellg();
    const bool slot = format == Format::preset || format == Format::slot;
    if (size <= 0 || size > static_cast<std::streamoff>(slot ? maxPresetSize : maxHeadSize)) {
        return std::nullopt;
    }
    std::string bytes(static_cast<std::size_t>(size), '\0');
    if (!input.seekg(0).read(bytes.data(), size)) {
        return std::nullopt;
    }
    return bytes;
} catch (const std::system_error&) {
    return std::nullopt;
}

std::optional<std::string> readPresetFile(const fs::path& gameRoot, std::string_view menuPath)
{
    return readBytes(gameRoot,menuPath,Format::preset);
}

std::optional<std::string> readHeadFile(const fs::path& gameRoot, std::string_view menuPath)
{
    return readBytes(gameRoot,menuPath,Format::head);
}

bool writePresetFile(const fs::path& gameRoot, std::string_view menuPath, std::string_view contents,
    bool preserveOriginal, bool binary)
try {
    if (contents.empty() || contents.size() > maxPresetSize) {
        return false;
    }
    const auto file = resolve(gameRoot, menuPath, Access::write,binary ? Format::binaryPreset : Format::preset);
    if (!file) {
        return false;
    }
    if (preserveOriginal && fs::exists(file->disk)) {
        auto backup = file->disk;
        backup += ".bak";
        const auto status = fs::symlink_status(backup);
        if (status.type() == fs::file_type::not_found) {
            if (fs::file_size(file->disk) > maxPresetSize || !fs::copy_file(file->disk, backup)) return false;
        } else if (!fs::is_regular_file(status)) {
            return false;
        }
    }
    // Exclusive same-directory staging. Never truncate or delete the old file,
    // even if closing the stream or replacing a locked destination fails.
    const auto tick = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto temp = file->disk.parent_path() / (".orm-" + std::to_string(tick) + ".tmp");
    std::ofstream output(temp, std::ios::binary | std::ios::noreplace);
    if (!output) {
        return false;
    }
    output.write(contents.data(), static_cast<std::streamsize>(contents.size()));
    output.close();
    std::error_code error;
    if (output) {
        fs::rename(temp, file->disk, error);
        if (!error) {
            return true;
        }
    }
    fs::remove(temp, error);
    return false;
} catch (const std::system_error&) {
    return false;
}

namespace {

class Staged {
public:
    explicit Staged(const fs::path& dest,std::string_view tag) : target(dest)
    {
        auto tick = std::chrono::steady_clock::now().time_since_epoch().count();
        temp = dest.parent_path()/(".orm-"+std::to_string(tick)+"-"+std::string(tag)+".tmp");
    }
    ~Staged()
    {
        std::error_code ignored;
        if (owned) fs::remove(temp,ignored);
    }
    bool prepare(std::string_view data)
    {
        if (fs::exists(target)) {
            auto backup = target;
            backup += ".bak";
            auto status = fs::symlink_status(backup);
            if (status.type() == fs::file_type::not_found) {
                if (fs::file_size(target) > maxHeadSize || !fs::copy_file(target,backup)) return false;
            } else if (!fs::is_regular_file(status)) return false;
        }
        std::ofstream output(temp,std::ios::binary | std::ios::noreplace);
        if (!output) return false;
        owned = true;
        output.write(data.data(),static_cast<std::streamsize>(data.size()));
        output.close();
        return bool(output);
    }
    bool snapshot()
    {
        // Preserve a mod manager's original link on rollback. Neither the
        // staged file nor the snapshot is ever opened for writing.
        if (fs::hard_link_count(target)>1) {
            fs::create_hard_link(target,temp);
            owned=true;
        } else {
            owned=fs::copy_file(target,temp);
        }
        return owned;
    }
    bool publish()
    {
        std::error_code error;
        fs::rename(temp,target,error);
        owned = bool(error);
        return !error;
    }
    void retain() {owned = false;}
private:
    fs::path target,temp;
    bool owned{};
};

std::mutex transactionLock;
struct Output {
    fs::path target;
    std::string_view bytes;
    Staged next{target,"next"},prior{target,"previous"};
    bool existed{};
    Output(fs::path file,std::string_view contents) : target(std::move(file)),bytes(contents) {}
    bool prepare()
    {
        if (!next.prepare(bytes)) return false;
        existed = fs::exists(target);
        return !existed || prior.snapshot();
    }
    // Another writer may have replaced the file during an engine call
    // while our transaction mutex was unlocked.
    bool stillPublished() const noexcept
    try {
        if (!fs::is_regular_file(fs::symlink_status(target)) || fs::hard_link_count(target)!=1 ||
            fs::file_size(target)!=bytes.size()) return false;
        std::ifstream input(target,std::ios::binary);
        std::array<char,16384> chunk;
        auto remaining=bytes;
        while (!remaining.empty()) {
            const auto n=std::min(remaining.size(),chunk.size());
            if (!input.read(chunk.data(),static_cast<std::streamsize>(n)) ||
                !remaining.starts_with(std::string_view(chunk.data(),n))) return false;
            remaining.remove_prefix(n);
        }
        return input.peek()==std::char_traits<char>::eof() && !input.bad();
    } catch (...) {return false;}

    void restore()
    {
        if (existed) {
            if (!prior.publish()) prior.retain();
        } else {
            std::error_code ec;
            fs::remove(target,ec);
        }
    }
};
struct Destination {Format format; std::string name; std::string_view contents;};

bool transaction(const fs::path& root,std::initializer_list<Destination> files,
    const std::function<bool()>& activate = {},const std::function<bool()>& assign = {})
{
    std::unique_lock guard(transactionLock);
    std::vector<std::unique_ptr<Output>> outputs;
    for (const auto& file : files) {
        if (file.contents.empty() && file.name.empty()) continue;
        if (file.contents.empty() || file.contents.size() > (file.format == Format::slot ? maxPresetSize : maxHeadSize)) return false;
        const auto value = resolve(root,file.name,Access::write,file.format);
        if (!value) return false;
        outputs.push_back(std::make_unique<Output>(value->disk,file.contents));
    }
    for (auto& output : outputs) if (!output->prepare()) return false;
    for (std::size_t i=0; i<outputs.size(); ++i) {
        if (!outputs[i]->next.publish()) {
            while (i) outputs[--i]->restore();
            return false;
        }
    }
    if (outputs.empty()) return false;
    if (!activate && !assign) return true;

    // The engine can re-enter CharGen. Only the FaceGen reservation stays
    // active here. Unrelated preset and texture operations may proceed.
    guard.unlock();
    const auto rollback=[&] {
        guard.lock();
        for (auto& output:outputs | std::views::reverse)
            if (output->stillPublished()) output->restore();
    };
    try {
        if (!activate || activate()) {
            if (!assign) return true;
            // Switching race can run another plugin. Do not assign an
            // appearance if either source has been replaced in that call.
            if (std::ranges::all_of(outputs,[](const auto& output){return output->stillPublished();}) &&
                assign()) return true;
        }
    } catch (...) {
        rollback();
        throw;
    }
    rollback();
    return false;
}

}  // namespace

bool writeHeadFiles(const fs::path& root,std::string_view stem,std::string_view nif,std::string_view dds)
try {
    if (nif.empty() || dds.empty() || nif.size() > maxHeadSize || dds.size() > maxHeadSize ||
        !validComponent(stem.substr(stem.find_last_of("/\\")+1))) return false;
    return transaction(root,{{Format::tint,std::string(stem)+".dds",dds},{Format::head,std::string(stem)+".nif",nif}});
} catch (const std::system_error&) {
    return false;
}

namespace files {
bool component(std::string_view name) {return validComponent(name);}

std::optional<std::string> writeTintDump(const fs::path& root,std::string_view texture,std::string_view dds)
try {
    if (texture.size()<=4 || texture.size()>960 || !sameAscii(texture.substr(texture.size()-4),".dds") ||
        !dds.starts_with("DDS ") || dds.size()<128 || dds.size()>352U*1024*1024) return {};
    const auto stem=texture.substr(0,texture.size()-4);
    for (unsigned attempt=1;attempt<=64;++attempt) {
        const auto suffix=attempt==1 ? std::string{} : std::format("-{}",attempt);
        auto file=std::format("{}/{}{}.dds",directory(Format::tintDump),stem,suffix);
        auto location=resolve(root,file,Access::write,Format::tintDump);
        if (!location) return {};
        std::ofstream out(location->disk,std::ios::binary|std::ios::noreplace);
        if (!out) {
            if (fs::is_regular_file(fs::symlink_status(location->disk))) continue;
            return {};
        }
        out.write(dds.data(),static_cast<std::streamsize>(dds.size()));
        out.close();
        if (out) return location->menu;
        std::error_code ignored;
        fs::remove(location->disk,ignored);
        return {};
    }
    return {};
} catch (const std::system_error&) {return {};}

bool withDyeTexture(const fs::path& root,std::string_view dds,const std::function<bool(const std::string&)>& load)
try {
    // A full 8192² RGBA8 mip chain is a little over 341 MiB. This cap
    // applies only to single-use generated materials, never preset inputs.
    constexpr std::size_t maxMaterialSize=352*1024*1024;
    if (!load || !dds.starts_with("DDS ") || dds.size()<128 || dds.size()>maxMaterialSize) return false;
    static std::atomic<std::uint64_t> serial{};
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    auto file=std::format("{}/orm-dye-{}-{}.dds",directory(Format::dye),stamp,++serial);
    auto location=resolve(root,file,Access::write,Format::dye);
    if (!location) return false;
    struct Temp {
        const fs::path& path;
        ~Temp() { std::error_code ec; fs::remove(path,ec); }
    };
    std::ofstream out(location->disk,std::ios::binary|std::ios::noreplace);
    if (!out) return false;
    Temp cleanup{location->disk};
    out.write(dds.data(),static_cast<std::streamsize>(dds.size()));
    out.close();
    if (!out) return false;
    file.erase(0,5); // Data-relative resource name
    std::ranges::replace(file,'/','\\');
    return load(file);
} catch (const std::system_error&) {return false;}

namespace {

// The game-thread race switch can cause a nested install or removal.
// Reject it without blocking the engine or other CharGen file operations.
struct FaceWrite {
    inline static std::atomic_flag busy{};
    const bool acquired{!busy.test_and_set()};
    FaceWrite()=default;
    FaceWrite(const FaceWrite&)=delete;
    ~FaceWrite() {if (acquired) busy.clear();}
};

bool validId(const FaceId& face)
{
    if (!face.local || face.local > 0xffffff || !validComponent(face.plugin) || face.plugin.size() <= 4) return false;
    auto ext = std::string_view(face.plugin).substr(face.plugin.size()-4);
    return sameAscii(ext,".esm") || sameAscii(ext,".esl") || sameAscii(ext,".esp");
}
std::string target(const FaceId& id,Format type)
{
    return std::format("{}/{}/{:08X}{}",directory(type),id.plugin,id.local,type == Format::faceGeom ? ".nif" : ".dds");
}
bool retire(const fs::path& root,std::string_view relative,Format type)
{
    auto file = resolve(root,relative,Access::read,type);
    if (!file) return false;
    auto backup = file->disk;
    const auto tick = std::chrono::steady_clock::now().time_since_epoch().count();
    backup += ".removed-"+std::to_string(tick)+".bak";
    if (fs::symlink_status(backup).type() != fs::file_type::not_found) return false;
    std::error_code ec;
    fs::rename(file->disk,backup,ec);
    return !ec;
}

}  // namespace

std::optional<std::string> readSlot(const fs::path& root,std::string_view path)
{
    return readBytes(root,path,Format::slot);
}

std::optional<std::string> readTint(const fs::path& root,std::string_view path)
{
    return readBytes(root,path,Format::exportedTint);
}

bool saveSlot(const fs::path& root,std::string_view path,std::string_view bytes,std::string_view tintPath,
    std::string_view dds,std::string_view headPath,std::string_view nif)
try {
    if (path.empty() || bytes.empty()) return false;
    return transaction(root,{{Format::exportedHead,std::string(headPath),nif},
        {Format::exportedTint,std::string(tintPath),dds},{Format::slot,std::string(path),bytes}});
} catch (const std::system_error&) {return false;}

std::optional<FaceInstall> prepareFace(const fs::path& root,const FaceId& id,std::string_view name,FaceBuilder build)
try {
    if (!build || !validComponent(name) || !validId(id)) return {};
    auto nif = readBytes(root,"Meshes/CharGen/Exported/"+std::string(name)+".nif",Format::exportedHead);
    auto dds = readTint(root,"Textures/CharGen/Exported/"+std::string(name)+".dds");
    if (!nif || !dds) return {};
    auto path = target(id,Format::faceTint).substr(5); // relative to Data
    std::ranges::replace(path,'/','\\');
    FaceInstall install{id,std::move(*nif),std::move(*dds),std::move(path)};
    if (!build(install) || install.nif.empty() || install.dds.empty()) return {};
    return install;
} catch (const std::system_error&) {return {};}

bool installFace(const fs::path& root,const FaceInstall& files,const std::function<bool()>& activate,
                 const std::function<bool()>& assign)
try {
    FaceWrite write;
    if (!write.acquired || !validId(files.id)) return false;
    return transaction(root,{{Format::faceGeom,target(files.id,Format::faceGeom),files.nif},
        {Format::faceTint,target(files.id,Format::faceTint),files.dds}},activate,assign);
} catch (const std::system_error&) {return false;}

std::int32_t removeFace(const fs::path& root,const FaceId& id)
try {
    if (!validId(id)) return -1;
    FaceWrite write;
    if (!write.acquired) return 0;
    std::scoped_lock guard(transactionLock);
    const auto attempt=[&](Format format) {
        try {return retire(root,target(id,format),format);}
        catch (const std::system_error&) {return false;}
    };
    const auto geom = attempt(Format::faceGeom);
    const auto tint = attempt(Format::faceTint);
    return (geom ? 1 : 0) | (tint ? 2 : 0);
} catch (const std::system_error&) {return -1;}

void removeExport(const fs::path& root,std::string_view name)
try {
    if (!validComponent(name)) return;
    std::scoped_lock guard(transactionLock);
    const auto slot = "SKSE/Plugins/CharGen/Exported/"+std::string(name);
    retire(root,slot+".jslot",Format::slot);
    retire(root,slot+".slot",Format::slot);
    retire(root,"Meshes/CharGen/Exported/"+std::string(name)+".nif",Format::exportedHead);
    retire(root,"Textures/CharGen/Exported/"+std::string(name)+".dds",Format::exportedTint);
} catch (const std::system_error&) {}

}  // namespace files

}  // namespace orm
