#pragma once

#include "orm/SceneOwners.h"

namespace orm::plugin::visuals {

inline materials::SceneOwners& owners()
{
    // Retired scene rows can outlive other globals on game shutdown.
    static auto& index=*new materials::SceneOwners;
    return index;
}

}  // namespace orm::plugin::visuals
