// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "orm/Text.h"
#include <array>

namespace orm::menu {
// Only tint chrome. Don't recolor the actor, swatches, Sculpt or asset previews.
class PanelTints {
public:
    using Color=std::array<float,3>;
    static constexpr std::array<const char*,5> paths{
        "navigation","settings.title","status","bottom","dialog.background"
    };
    void setting(std::string_view section,std::string_view key,std::string_view value)
    {
        if (section!="paneltints" || !value.starts_with('#') || value.size()!=7) return;
        value.remove_prefix(1);
        if (value.find_first_not_of("0123456789ABCDEFabcdef")!=value.npos) return;
        const auto rgb=natural(value,16);
        if (!rgb) return;
        constexpr std::array<std::string_view,5> keys{"snavigation","stitle","sstatus","sbottom","sdialog"};
        const auto it=std::ranges::find(keys,key);
        if (it==keys.end()) return;
        colors_[static_cast<std::size_t>(it-keys.begin())]=Color{
            float(*rgb>>16)/255.f,float((*rgb>>8)&255)/255.f,float(*rgb&255)/255.f};
    }

    // Delayed clips can appear after the first publication. Do not multiply
    // the same panel repeatedly when switching race or sex.
    template<class Apply>
    void pending(Apply apply)
    {
        for (std::size_t i=0;i<paths.size();++i) {
            auto& color=colors_[i];
            if (color && apply(paths[i],*color)) color.reset();
        }
    }
private:
    std::array<std::optional<Color>,paths.size()> colors_{};
};
} // namespace orm::menu
