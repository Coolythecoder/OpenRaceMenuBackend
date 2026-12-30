// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "Bindings.h"
#include "orm/EditorLibrary.h"

namespace orm::plugin::documents {

struct Choice {
    std::string name;
    bool overwrite{};
};

Choice choice(Params& p,bool saving);
std::string identity(RE::Actor& actor);
void names(Params& p,const std::vector<std::string>& files);

} // namespace orm::plugin::documents
