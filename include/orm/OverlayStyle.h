#pragma once

#include "orm/Materials.h"

#include <cmath>
#include <span>

namespace orm::materials {

inline constexpr char emptyOverlay[]="textures\\interface\\OpenRaceMenuBackend\\ORMEmptyOverlay.dds";
inline constexpr char originalBlank[]="textures\\actors\\character\\overlays\\default.dds";
// BSTextureSet exposes nine slots, including the reserved last entry.
using TexturePaths=std::array<std::string,9>;

struct OverlayTrack {
    using Values=std::array<float,3>;
    enum class Field {
        alpha,refraction,gloss,strength,emit,uOffset,uScale,vOffset,vScale,specular,emissive,
        startAngle,stopAngle,startOpacity,stopOpacity,environmentScale
    };
    struct Key {
        float time{};
        Values value{},out{},in{};
        bool operator==(const Key&) const = default;
    };
    std::vector<Key> keys;
    std::uint16_t flags{};
    float frequency{1},phase{},start{},stop{};
    enum class Interpolation {linear,constant,cubic} interpolation{};
    Field field{Field::alpha};
    // A manager supplies the live values. Store only its empty, typed
    // blend slot and timing, never a sequence or a link to a template.
    struct Blend {
        std::uint8_t slots{};
        float threshold{};
        bool operator==(const Blend&) const = default;
    };
    std::optional<Blend> blend{};
    // A valid non-managed controller can have a null interpolator.
    // It still owns a clock and an index, but never writes a value.
    bool unbound{};
    struct TBC {float tension{},bias{},continuity{};};
    bool setTBC(std::span<const TBC> parameters);
    bool valid() const;
    Values sample(float scaledTime) const;
    std::optional<Values> update(float time) const
    {
        if (unbound || blend || keys.empty() || !std::isfinite(time)) return {};
        return sample(time);
    }
    float value(float time) const {return sample(time)[0];}
    bool operator==(const OverlayTrack&) const = default;
};

// Data only. A template never owns an engine pointer or contributes its
// geometry, skin, skeleton or texture objects to the player's scene.
struct OverlayStyle {
    // SE lighting feature numbers. Effects use a separate property class.
    enum class Shader : std::uint8_t {
        standard=0, environment=1, glow=2, parallax=3, face=4, skin=5, hair=6,
        occlusion=7, multilayer=11, snow=14, eye=16, effect=255
    };
    Shader shader{Shader::skin};
    // Preserve the template feature unless key 7 requires a tint layer.
    // A hair material already owns an independent color field.
    Shader selected(bool tintOverride) const noexcept
    {
        return tintOverride && shader!=Shader::hair && shader!=Shader::effect ? Shader::skin : shader;
    }
    struct Geometry {
        bool eyeData{},skinInstance{},skinnedShader{};
        bool uv{},normal{},tangent{};
    };
    bool acceptsGeometry(bool tintOverride,Geometry geometry) const noexcept
    {
        switch (selected(tintOverride)) {
        case Shader::eye:
            // Eye reflection requires a skinned mesh and a skinned shader.
            return geometry.eyeData && geometry.skinInstance && geometry.skinnedShader;
        case Shader::parallax:
        case Shader::occlusion:
        case Shader::multilayer:
            // VertexDesc stores tangent data only when normals are present.
            return geometry.uv && geometry.normal && geometry.tangent;
        default: return true;
        }
    }
    struct Parallax {
        float passes{1},scale{1},thickness{},refraction{1},u{1},v{1};
        bool operator==(const Parallax&) const = default;
    } parallax;
    std::array<float,4> sparkle{};
    std::array<float,3> leftEye{},rightEye{};
    bool eyeEnvironment{},snow{};
    struct Shadows {
        bool receive{},cast{};
        bool operator==(const Shadows&) const = default;
    };
    std::optional<Shadows> shadows;
    struct Effect {
        std::string greyscale;
        std::array<float,4> falloff{};
        std::uint32_t flags1{},flags2{},clamp{};
        float depth{};
        bool operator==(const Effect&) const = default;
    };
    std::optional<Effect> effect;
    std::string diffuse;
    std::array<float,3> tint{1,1,1},emissive{},specular{1,1,1};
    std::array<float,2> offset{},scale{1,1};
    float alpha{1},strength{3},gloss{30},emit{1},subsurface{.4F},rim{2};
    std::uint16_t alphaFlags{4845};
    std::uint8_t threshold{};
    bool decal{},twoSided{},zWrite{true},zTest{true},ownEmit{true},softLight{true},rimLight{},specularEnabled{true};
    float refractionPower{},environmentScale{1};
    std::uint32_t clamp{3};
    bool refraction{},truncated{};
    std::vector<OverlayTrack> tracks;
    bool operator==(const OverlayStyle&) const = default;
};

std::string overlayMesh(Overlay slot);
std::string overlayName(std::string_view format,unsigned index);
bool overlayPath(std::string_view path);
OverlayStyle defaultStyle(bool spell);
std::optional<OverlayStyle> inspectOverlay(std::string_view bytes);
// Emit one new SSE shader property for the engine. Never pass template
// geometry, pointers, extra data or a foreign controller chain to NiStream.
std::string effectProperty(const OverlayStyle& style,std::string_view diffuse,std::uint64_t geometryFlags);
// Emit a fresh anonymous shader with typed, unbound manager slots only.
// The game supplies external animation values, never the source scene.
std::string managedProperty(const OverlayStyle& style);
Properties resetTextures(const Properties& live,const TexturePaths& from,std::string_view blank,bool diffuse);

}  // namespace orm::materials
