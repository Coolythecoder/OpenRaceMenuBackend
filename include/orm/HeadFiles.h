#pragma once

#include "orm/Sculpt.h"

#include <expected>
#include <functional>
#include <map>

namespace orm::head {

using Textures = std::array<std::string,9>;
struct Material {
    struct Alpha {std::uint16_t flags; std::uint8_t threshold;};
    struct Specular {Vec3 color; float strength,gloss;};
    std::optional<Alpha> alpha;
    std::optional<Specular> specular;
    std::optional<float> opacity;
    std::optional<Vec3> tint;
};
using Source = std::function<std::optional<std::string>(std::string_view model)>;

// A .nif is decoded independently of the game. Only geometric data from
// an imported file can reach the live sculpt editor.
std::vector<sculpt::Surface> read(std::string_view nif);
// A FaceGen gIndex is a child index, including gaps for non-mesh nodes.
// Validate all selected pairs before the first undo record is created.
using Imported = std::map<sculpt::Index,sculpt::Surface>;
Imported readImport(std::string_view nif);
bool compatible(const sculpt::Surface& target,const sculpt::Surface& incoming);
enum class ImportError { incompatible, splitEyes };
std::expected<std::vector<sculpt::Action>,ImportError> applyImport(sculpt::Editor&,const Imported&,
    std::span<const int> selection,std::optional<sculpt::Index> eyes={});
// Bind one unambiguous model shape to the live character's neutral FaceGen
// coordinates. The engine owns neither the triangles nor the UVs used here.
std::optional<sculpt::Surface> capture(std::string_view nif,std::string_view name,
    std::size_t vertices,std::span<const Vec3> neutral);
// Authoring fixtures may explicitly supply rigid shapes. Game exports use
// the strict policy and never substitute single-bone weights for a lost rig.
enum class Binding { allowRigid, requireTemplate };
std::string encode(const sculpt::Editor&,std::span<const Textures> materials,const Source& lookup,
    std::string_view tint = {},bool exportSkinToBone = true,Binding binding=Binding::allowRigid,
    std::span<const Material> properties={});
// Prepare a copy for a unique NPC, retaining the original export unchanged.
// Reject incomplete skin, lighting or geometry before installing either file.
std::string forNPC(std::string_view nif,std::string_view tint,std::uint32_t localId);

}  // namespace orm::head
