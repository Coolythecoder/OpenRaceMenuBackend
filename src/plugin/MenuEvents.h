#pragma once

#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>

namespace orm::plugin {

void installMenuEvents();
void beginQuestRecovery(std::uint64_t generation);
void finishQuestRecovery(std::uint64_t generation,bool imported);
bool registerMenuScripts(RE::BSScript::IVirtualMachine* vm);
void resetMenu();
enum class MenuTransition {bind,close,reset};
void beginMenu(MenuTransition mode=MenuTransition::bind);
void flushMenu(RE::RaceSexMenu& menu);
enum class MenuRows { all, batched, newWarpaints };
void sendMenu(std::string method, std::vector<std::string> rows = {}, MenuRows mode = MenuRows::all);
void updateTints(RE::PlayerCharacter& player);

}  // namespace orm::plugin
