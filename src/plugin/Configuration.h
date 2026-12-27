#pragma once

#include "orm/Configuration.h"
#include <REL/Module.h>

namespace orm::plugin {
// No SKSE resource calls during early registration. Resolve the executable's
// directory once, including virtualized loose INIs exposed by a mod manager.
inline const Configuration& config()
{
    static const Configuration settings = Configuration::load(
        std::filesystem::path(REL::Module::get().filePath().data()).parent_path() / "Data/SKSE/Plugins");
    return settings;
}
}  // namespace orm::plugin
