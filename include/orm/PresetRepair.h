// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "orm/PresetSelection.h"

namespace orm::selection {

struct Review {
    bool allowed{true};
    std::vector<std::string> issues;
    void note(std::string message);
};

using Available=std::function<bool(std::string_view)>;
// Only the in-memory copy of the incoming document may be repaired.
// Missing plugins in the summary are informational. Resolved forms and
// selected texture slots determine whether an import can proceed.
Review review(Preset& incoming,std::uint32_t mask,bool repair,
    const Available& loaded,const Available& texture);

} // namespace orm::selection
