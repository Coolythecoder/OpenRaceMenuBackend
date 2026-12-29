#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace orm {

struct PresetFile {
    std::string path;  // Game-relative UTF-8 path with forward slashes.
    std::string name;
    bool directory;
    std::uintmax_t size;
    std::int64_t modifiedMs;  // Milliseconds since the Unix epoch.
};

// OpenRaceMenu's PresetIndex visits each returned folder itself.
[[nodiscard]] std::vector<PresetFile> listPresetFiles(
    const std::filesystem::path& gameRoot,
    std::string_view menuPath,
    std::span<const std::string_view> filters);

// The caller must opt in to binary writes. File extensions cannot cross formats.
[[nodiscard]] std::optional<std::string> readPresetFile(
    const std::filesystem::path& gameRoot, std::string_view menuPath);
[[nodiscard]] bool writePresetFile(
    const std::filesystem::path& gameRoot, std::string_view menuPath, std::string_view contents,
    bool preserveOriginal = false, bool binary = false);

// OpenRaceMenu strips Data/ when it passes an imported head to CharGen.
[[nodiscard]] std::optional<std::string> readHeadFile(
    const std::filesystem::path& gameRoot, std::string_view menuPath);
[[nodiscard]] bool writeHeadFiles(const std::filesystem::path& gameRoot,
    std::string_view stem, std::string_view nif, std::string_view dds);

namespace files {
[[nodiscard]] bool component(std::string_view name);
// Fallback for engines that cannot create an empty NiSourceTexture. Only
// the new file exists while the synchronous engine loader reads it.
[[nodiscard]] bool withDyeTexture(const std::filesystem::path& gameRoot,std::string_view dds,
    const std::function<bool(const std::string&)>& load);
// For the explicit "skee dump tints" command only. The resource path is
// relative to a dedicated diagnostics folder. Never overwrite a prior dump.
[[nodiscard]] std::optional<std::string> writeTintDump(const std::filesystem::path& gameRoot,
    std::string_view texture,std::string_view dds);
struct FaceId {
    std::string plugin;
    std::uint32_t local{};
};
// Only the specific controlled roots used by CharGen are accepted.
std::optional<std::string> readSlot(const std::filesystem::path& gameRoot,std::string_view relative);
std::optional<std::string> readTint(const std::filesystem::path& gameRoot,std::string_view relative);
bool saveSlot(const std::filesystem::path& gameRoot,std::string_view relative,std::string_view bytes,
    std::string_view tintPath = {},std::string_view dds = {},std::string_view headPath = {},std::string_view nif = {});
struct FaceInstall {
    FaceId id;
    std::string nif,dds,tintPath;
};
using FaceBuilder = bool (*)(FaceInstall& files);
std::optional<FaceInstall> prepareFace(const std::filesystem::path& gameRoot,const FaceId&,
    std::string_view name,FaceBuilder build);
// Activate the target only after both files are in place. Recheck both
// files before assigning actor data. Either step can refuse or throw.
// Only destinations we still own are restored.
bool installFace(const std::filesystem::path& gameRoot,const FaceInstall&,
    const std::function<bool()>& activate = {},const std::function<bool()>& assign = {});
std::int32_t removeFace(const std::filesystem::path& gameRoot,const FaceId&);
void removeExport(const std::filesystem::path& gameRoot,std::string_view name);
}  // namespace files

}  // namespace orm
