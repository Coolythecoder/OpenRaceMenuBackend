// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "orm/interop/FixedString.h"
#include "orm/interop/IPluginInterface.h"

namespace RE { class TESNPC; }

namespace orm::interop {

// FaceMorph v2 uses the two slots after IPluginInterface on MSVC x64.
struct FaceMorphs : IPluginInterface {
    virtual float GetMorphValueByName(RE::TESNPC*,const FixedString&) = 0;
    virtual void SetMorphValue(RE::TESNPC*,const FixedString&,float) = 0;
};

}  // namespace orm::interop
