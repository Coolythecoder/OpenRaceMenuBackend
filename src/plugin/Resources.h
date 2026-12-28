#pragma once

#include <RE/Skyrim.h>
#include <optional>
#include <string>
#include <vector>

namespace orm::plugin {

std::vector<const RE::TESFile*> activeFiles();
void loadMenuTranslations();
bool translatedLabel(std::string_view key);
std::optional<std::string> resource(std::string_view path, std::size_t limit = 4 * 1024 * 1024);
std::optional<std::string> resourcePrefix(std::string_view path,std::size_t count);
RE::TESForm* assetForm(std::string_view key);
void checkCompatibilityFiles();
void logCompatibilityQuests();

}  // namespace orm::plugin
