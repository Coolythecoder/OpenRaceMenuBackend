#include "Presets.h"
#include "orm/PresetFiles.h"

#include <array>
#include <filesystem>

namespace orm::plugin {

const std::filesystem::path& gameRoot()
{
    // The process working directory can change after a file dialog.
    static const auto root = std::filesystem::path(REL::Module::get().filePath().data()).parent_path();
    return root;
}

void getExternalFiles(Params& p)
{
    p.movie->CreateArray(p.retVal);
    const auto& path = p.args[0];
    const auto& filters = p.args[1];
    if (!path.IsString() || !path.GetString() || !filters.IsArray()) {
        return;
    }
    const auto count = filters.GetArraySize();
    std::array<RE::GFxValue, 2> values;
    std::array<std::string_view, 2> patterns;
    if (!count || count > patterns.size()) {
        return;
    }
    for (std::uint32_t i = 0; i < count; ++i) {
        if (!filters.GetElement(i, &values[i]) || !values[i].IsString() || !values[i].GetString()) {
            return;
        }
        patterns[i] = values[i].GetString();
    }

    for (const auto& item : listPresetFiles(gameRoot(), path.GetString(), std::span(patterns).first(count))) {
        RE::GFxValue row;
        p.movie->CreateObject(&row);
        setString(p, row, "path", item.path.c_str());
        setString(p, row, "name", item.name.c_str());
        row.SetMember("directory", item.directory);
        row.SetMember("size", static_cast<double>(item.size));
        RE::GFxValue date;
        const RE::GFxValue timestamp(static_cast<double>(item.modifiedMs));
        p.movie->CreateObject(&date, "Date", &timestamp, 1);
        row.SetMember("lastModified", date);
        p.retVal->PushBack(row);
    }
}

}  // namespace orm::plugin
