#pragma once

#include "orm/AppearanceData.h"

#include <functional>
#include <span>

namespace orm::face {

struct Slider {
    enum class Kind { continuous = 0, preset = 1, headPart = 2 };
    std::string name, negative, positive;
    Kind kind{};
    std::uint32_t category{}, count{};
    float minimum(float multiplier=1) const;
    float maximum(float multiplier=1) const;
    float step(float interval=0.01F) const;
    std::pair<std::string, float> target(float value) const;
};

using Sliders = std::map<std::string, Slider>;
inline constexpr std::string_view callbackPrefix = "ORM.Face.";
inline constexpr std::uint32_t morphIndexBase = 200;
struct SliderInfo {
    std::uint32_t index{};
    Slider::Kind subType{};
    std::optional<std::uint32_t> partType;
};

// Movie IDs are assigned to all add-ons together. A callback identifies the
// definition within this character's catalog even if other mods published first.
std::optional<SliderInfo> sliderInfo(const Sliders& definitions, std::string_view callback);

struct CatalogOptions {
    bool extendedMorphs{true};
    bool morphExtensions{true};
};

using Reader = std::function<std::optional<std::string>(std::string_view)>;

std::string pathKey(std::string_view path);
class Catalog {
public:
    // Paths are relative to meshes\actors\character\FaceGenMorphs.
    void load(std::string_view plugin, const Reader& read, CatalogOptions options = {});
    bool inherit(std::string_view race,std::string_view source,bool female);
    bool bindHost(std::string_view host,std::string_view source,std::uint32_t vertices,std::uint32_t sourceVertices);
    const Sliders& sliders(std::string_view race, bool female) const;
    const std::vector<std::string>& extensions(std::string_view host) const;
    std::size_t raceCount() const { return races_.size(); }
    std::size_t hostCount() const { return extensions_.size(); }
    const auto& hosts() const { return extensions_; }
private:
    std::map<std::string, std::array<Sliders, 2>> races_;
    std::map<std::string, std::vector<std::string>> extensions_;
};

struct Delta {
    std::int16_t x, y, z;
};
struct Shape {
    float scale{};
    std::vector<Delta> deltas;
};
struct Tri {
    std::uint32_t vertices{};
    std::map<std::string, Shape> shapes;
    bool add(std::span<Vec3> output, std::string_view name, float value) const;
};

Tri parseTri(std::string_view bytes);
bool addSculpt(std::span<Vec3> output, const SculptHost& sculpt);
MorphValues weights(const Sliders& sliders, const MorphValues& custom);
const SculptHost* findSculpt(const AppearanceData& data, std::string_view host);

}  // namespace orm::face
