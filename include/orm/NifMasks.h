#pragma once

#include "orm/Dyes.h"

namespace orm::dyes {

// Optional embedded tint metadata on a Skyrim equipment model.
Masks inspectMasks(std::string_view nif);

}  // namespace orm::dyes
