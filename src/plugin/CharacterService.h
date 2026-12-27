#pragma once

#include "State.h"

namespace orm::plugin::character {

IPresetInterface& provider();
bool registerScripts(RE::BSScript::IVirtualMachine* vm);
void restoreMappedFace(RE::Actor& actor);
void forget(RE::FormID actor);

}  // namespace orm::plugin::character
