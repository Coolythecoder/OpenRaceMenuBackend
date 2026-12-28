#include "Resources.h"
#include "Presets.h"
#include "orm/Preset.h"
#include "orm/Text.h"
#include <SKSE/SKSE.h>
#include <SKSE/Translation.h>
#include <RE/G/GFxWStringBuffer.h>
#include <memory>

namespace orm::plugin {

std::vector<const RE::TESFile*> activeFiles()
{
    std::vector<const RE::TESFile*> result;
    if (auto* data = RE::TESDataHandler::GetSingleton()) {
        const auto collect = [&](RE::TESFile** files, std::size_t count) {
            for (std::size_t i = 0; files && i < count; ++i) {
                if (files[i] && !files[i]->GetFilename().empty()) result.push_back(files[i]);
            }
        };
        collect(data->GetLoadedMods(), data->GetLoadedModCount());
        collect(data->GetLoadedLightMods(), data->GetLoadedLightModCount());
    }
    return result;
}

static std::optional<std::string> readFile(std::string_view path, std::size_t limit,bool prefix)
{
    class Input final : public RE::BSResourceNiBinaryStream {
    public:
        using BSResourceNiBinaryStream::BSResourceNiBinaryStream;
        std::uint32_t readBlock(void* destination, std::uint32_t size)
        {
            std::uint32_t byte = 1;
            return binary_read(destination, size, &byte);
        }
    };
    if (path.empty() || path.size() > 1024 || path.find_first_of(":*?\"<>|") != path.npos ||
        std::ranges::any_of(path, [](unsigned char ch) {return ch < 32;})) return {};
    std::string file(path);
    std::ranges::replace(file, '/', '\\');
    for (auto part : split(file, '\\')) if (part.empty() || part.ends_with('.')) return {};
    Input in(file);
    if (!in.good()) return {};
    if (prefix) {
        if (!limit || limit>4096) return {};
        std::string header(limit,'\0');
        if (in.readBlock(header.data(),static_cast<std::uint32_t>(limit))!=limit) return {};
        return header;
    }
    std::string result;
    std::array<char, 32768> block{};
    for (;;) {
        const auto got = in.readBlock(block.data(), static_cast<std::uint32_t>(block.size()));
        if (got > block.size() || got > limit - result.size()) return {};
        result.append(block.data(), got);
        if (got < block.size()) break;
    }
    return result;
}

std::optional<std::string> resource(std::string_view path,std::size_t limit)
{
    return readFile(path,limit,false);
}

std::optional<std::string> resourcePrefix(std::string_view path,std::size_t count)
{
    return readFile(path,count,true);
}

RE::TESForm* assetForm(std::string_view key)
{
    const auto sep = key.find('|');
    if (sep == key.npos) return RE::TESForm::LookupByEditorID(key);
    const auto id = natural(key.substr(sep + 1), 16);
    if (!id || *id > 0xFFFFFF) return nullptr;
    auto* data = RE::TESDataHandler::GetSingleton();
    const auto* file = data ? data->LookupModByName(key.substr(0, sep)) : nullptr;
    if (!file || file->GetCompileIndex() == 0xFF) return nullptr;
    return RE::TESForm::LookupByID(runtimeFormId(*id, file->GetPartialIndex()));
}

namespace {
struct QuestFile {
    std::string_view plugin, quest, archive;
};
constexpr QuestFile optional[] {
    {"RaceMenu.esp","RaceMenu.esp|800","RaceMenu.bsa"},
    {"RaceMenuPlugin.esp","RaceMenuPlugin.esp|801","RaceMenuPlugin.bsa"}
};

template<class T> T* formAs(std::string_view key)
{
    auto* form = assetForm(key);
    return form ? form->As<T>() : nullptr;
}
} // namespace

void loadMenuTranslations()
{
    // SKSE 2.0.20 discovers translations by enabled ESP/ESM/ESL name.
    // The UI ships as loose files and the compatibility ESPs are optional.
    const auto files = activeFiles();
    for (const std::string name : {"OpenRaceMenu", "RaceMenu", "RaceMenuPlugin"}) {
        const auto stem = lower(name);
        if (std::ranges::any_of(files, [&](auto* file) {
                auto filename = file->GetFilename();
                return lower(filename.substr(0,filename.rfind('.'))) == stem;
            })) continue;
        SKSE::Translation::ParseTranslation(name);
    }
}

bool translatedLabel(std::string_view key)
{
    if (key.size() > 1024) return false;
    const auto wide = SKSE::stl::utf8_to_utf16(key);
    const auto* manager = RE::BSScaleformManager::GetSingleton();
    if (!wide || !manager || !manager->loader) return false;
    auto release = [](RE::GFxTranslator* ptr) { ptr->Release(); };
    std::unique_ptr<RE::GFxTranslator, decltype(release)> translator(
        manager->loader->GetStateAddRef<RE::GFxTranslator>(RE::GFxState::StateType::kTranslator), release);
    if (!translator) return false;
    RE::GFxWStringBuffer result;
    RE::GFxTranslator::TranslateInfo info;
    info.key = wide->c_str();
    info.result = &result;
    translator->Translate(&info);
    return !result.empty() && std::wstring_view(result.c_str()) != *wide;
}

void checkCompatibilityFiles()
{
    const auto files=activeFiles();
    for (const auto& entry : optional) {
        if (!std::ranges::any_of(files,[&](const auto* file) {
            return lower(file->GetFilename())==lower(entry.plugin);
        })) continue;
        std::error_code ec;
        if (std::filesystem::is_regular_file(gameRoot()/"Data"/entry.archive,ec)) {
            SKSE::log::warn("{} is active and Data/{} exists. A separate repack can supply this archive. Check the deployment source and asset priority.",
                entry.plugin,entry.archive);
        }
        if (!formAs<RE::TESQuest>(entry.quest) || (entry.plugin=="RaceMenu.esp" &&
            (!formAs<RE::BGSColorForm>("RaceMenu.esp|801") || !formAs<RE::TESObjectLIGH>("RaceMenu.esp|803")))) {
            SKSE::log::warn("{} is active but expected forms are missing or have different types",entry.plugin);
        } else SKSE::log::info("Found compatibility forms in {}",entry.plugin);
    }
}

void logCompatibilityQuests()
{
    for (const auto& entry : optional) {
        if (const auto* quest=formAs<RE::TESQuest>(entry.quest)) {
            const auto* status=quest->IsRunning() ? "running" : quest->IsStarting() ? "starting" : "stopped";
            SKSE::log::info("Compatibility quest {} is {}",entry.quest,status);
        }
    }
}

}  // namespace orm::plugin
