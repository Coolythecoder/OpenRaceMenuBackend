#pragma once

#include "Items.h"
#include "GameTexture.h"
#include "orm/TintAPI.h"
#include <array>

namespace orm::plugin::items {

IPluginInterface& nativeTints();
dyes::Palette armorPalette(RE::Actor& actor,RE::TESObjectARMO& armor);
dyes::Masks templates(std::string_view model);
interop::TintSources geometrySources(RE::BSGeometry& shape,const char* model);
dyes::Masks geometryMasks(RE::BSGeometry& shape,const char* model);
void resolveTints(RE::Actor& actor,const AppearanceData& look,dyes::Masks& layers);
TexturePtr textureFor(RE::BSLightingShaderMaterialBase& material,int index);
std::string texturePath(RE::BSLightingShaderMaterialBase& material,int index);
using TintImages=std::array<TexturePtr,9>;
struct PreviousTints {
    RE::BSLightingShaderProperty* property{};
    const TintImages* images{};
    std::uint32_t rendered{},unchanged{};
};
interop::TintPublication renderSlots(RE::BSLightingShaderProperty& light,const dyes::Masks& masks,
    const PreviousTints& previous);
void resetEffects();
std::uint64_t tintRevision();
void resetTemplates();

}  // namespace orm::plugin::items

namespace orm::plugin::visuals {

std::uint32_t tint(RE::FormID id,RE::BSGeometry& shape,const dyes::Masks& layers,std::uint32_t slots);
// A readback is valid only while this actor owns the same shader and image.
struct TintImage {
    TexturePtr image;
    std::string path;
};
TintImage currentTint(RE::Actor& actor,RE::BSGeometry& shape,unsigned slot);

}  // namespace orm::plugin::visuals
