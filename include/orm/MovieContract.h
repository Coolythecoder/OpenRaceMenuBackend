#pragma once

#include "orm/AppearanceData.h"
#include <algorithm>
#include <array>
#include <string_view>

namespace orm::movie {

// AS2 values crossing the CharGen and NiOverride boundary. A trailing '?'
// is an optional color. Both undefined and null remove a layer.
enum class Value : char {
    number='n', boolean='b', object='o', array='a', string='s', empty='-', invalid='!'
};
enum class Result { none, number, object, string, array, error, success, brush, history };

struct Signature {
    std::string_view name;
    std::string_view arguments;
    Result result;
    constexpr std::size_t minimum() const {return arguments.size()-arguments.ends_with('?');}
    constexpr std::size_t used(std::size_t supplied) const {return std::min(supplied,arguments.size());}

    // SKEE consumes a prefix of the argument list. Never inspect an extra
    // argument and never infer a missing required field from a type default.
    constexpr bool accepts(std::size_t count,auto classify) const
    {
        if (count < minimum()) return false;
        for (std::size_t i=0;i<used(count);++i) {
            const auto type=classify(i);
            if (arguments[i]=='?') {
                if (type!=Value::empty && type!=Value::number) return false;
            } else if (arguments[i]!=static_cast<char>(type)) return false;
        }
        return true;
    }
};

inline constexpr Signature signatures[]{
    {"GetSliderData", "nn", Result::object},
    {"GetSliderPartData", "n", Result::object},
    {"GetModName", "n", Result::string},
    {"GetRaceSexCameraPos", "", Result::object},
    {"GetRaceSexCameraRot", "", Result::array},
    {"SetRaceSexCameraPos", "o", Result::none},
    {"GetPlayerPosition", "", Result::object},
    {"GetPlayerRotation", "", Result::array},
    {"SetPlayerRotation", "a", Result::none},
    {"GetExternalFiles", "sa", Result::array},
    {"ReadPreset", "sob", Result::error},
    {"SavePreset", "sb", Result::error},
    {"LoadPreset", "sob", Result::error},
    {"EditorAction", "so", Result::error},
    {"ReloadSliders", "", Result::none},
    {"CreateMorphEditor", "", Result::object},
    {"ReleaseMorphEditor", "", Result::none},
    {"GetActionLimit", "", Result::number},
    {"GetBrushes", "", Result::array},
    {"GetCurrentBrush", "", Result::brush},
    {"SetCurrentBrush", "n", Result::success},
    {"SetBrushData", "no", Result::success},
    {"GetMeshes", "", Result::array},
    {"SetMeshData", "no", Result::success},
    {"GetMeshCameraRadius", "", Result::number},
    {"SetMeshCameraRadius", "n", Result::none},
    {"DoHoverMesh", "nn", Result::none},
    {"BeginPaintMesh", "nn", Result::success},
    {"DoPaintMesh", "nn", Result::none},
    {"EndPaintMesh", "", Result::none},
    {"BeginRotateMesh", "nn", Result::none},
    {"DoRotateMesh", "nn", Result::none},
    {"EndRotateMesh", "", Result::none},
    {"BeginPanMesh", "nn", Result::none},
    {"DoPanMesh", "nn", Result::none},
    {"EndPanMesh", "", Result::none},
    {"UndoAction", "", Result::history},
    {"RedoAction", "", Result::history},
    {"GoToAction", "n", Result::history},
    {"ClearSculptData", "a", Result::none},
    {"ExportHead", "s", Result::none},
    {"ImportHead", "s", Result::array},
    {"LoadImportedHead", "a", Result::none},
    {"ReleaseImportedHead", "", Result::none},
    {"GetDyeableItems", "n", Result::array},
    {"GetDyeItems", "n", Result::array},
    {"SetItemDyeColor", "non?", Result::none},
    {"SetItemDyeColors", "noa", Result::none},
};

constexpr const Signature* lookup(std::string_view name)
{
    for (const auto& signature : signatures) if (signature.name==name) return &signature;
    return nullptr;
}

// ReadPreset reports a raw per-name sum independently of the mode used
// when deforming a live body. Each morph group restarts its own index.
inline void visitExtraMorphs(const AppearanceData& data,auto visit)
{
    std::size_t index=0;
    for (const auto& [name,value]:data.custom) {
        const auto label="$"+name;
        visit(label.c_str(),value,2U,index++);
    }
    index=0;
    for (const auto& [name,keys]:data.body) {
        float sum=0;
        keys.inOrder([&](const auto&,float value) {sum+=value;});
        visit(name.c_str(),sum,3U,index++);
    }
}

}  // namespace orm::movie
