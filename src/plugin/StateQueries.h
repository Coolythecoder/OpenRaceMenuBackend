#pragma once

#include "orm/AppearanceReader.h"

namespace orm::plugin {
const AppearanceReader& storedAppearance();
bool transientPreview(std::uint32_t id);
bool hasStoredAppearance(std::uint32_t id);
}
