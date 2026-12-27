#pragma once

#include "obm/Core.h"

#include <array>
#include <initializer_list>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace orm {

struct Vec3 {
    float x{}, y{}, z{};
    bool operator==(const Vec3&) const = default;
};

struct SculptHost {
    std::uint32_t vertices{};
    std::map<std::uint32_t, Vec3> offsets;
    bool operator==(const SculptHost&) const = default;
};

// RaceMenu serializes a separate type and optional data. Identifiers (1)
// are not stable pointers and must not be interpreted as engine objects.
struct Property {
    std::uint16_t key{};
    std::int16_t index{-1};
    std::uint8_t type{};
    std::variant<std::monostate, std::string, std::int32_t, float, bool> data;
    bool operator==(const Property&) const = default;
};

using Properties = std::vector<Property>;

struct NodeOverride {
    std::string node;
    Properties values;
    bool operator==(const NodeOverride&) const = default;
};

struct SkinOverride {
    std::uint32_t slotMask{};
    bool firstPerson{};
    Properties values;
    bool operator==(const SkinOverride&) const = default;
};

struct GearOverride {
    // Full plugin name and local FormID survive load order changes.
    std::string item, addon, node;
    bool weapon{}, firstPerson{};
    Properties values;
    bool operator==(const GearOverride&) const = default;
};

// Wire order is registration order. Runtime traversal follows the same
// folded name hash and STL container as SKEE's node registration table.
// Exact spelling stays available for older presets with case aliases.
class TransformKeys {
    using Table=std::unordered_map<std::string,Properties,obm::NameHash>;
    Table values_;
    std::vector<std::string> names_;
public:
    TransformKeys()=default;
    TransformKeys(const TransformKeys& other);
    TransformKeys(TransformKeys&&)=default;
    TransformKeys& operator=(const TransformKeys& other);
    TransformKeys& operator=(TransformKeys&&)=default;
    TransformKeys(std::initializer_list<Table::value_type> initial);
    std::pair<Table::iterator,bool> emplace(std::string key,Properties values);
    Properties& operator[](const std::string& key) {return emplace(key,{}).first->second;}
    const Properties& at(const std::string& key) const {return values_.at(key);}
    auto find(const std::string& key) {return values_.find(key);}
    auto find(const std::string& key) const {return values_.find(key);}
    bool contains(const std::string& key) const {return values_.contains(key);}
    bool empty() const {return values_.empty();}
    std::size_t size() const {return values_.size();}
    auto begin() {return values_.begin();}
    auto end() {return values_.end();}
    auto begin() const {return values_.begin();}
    auto end() const {return values_.end();}
    const auto& registrationOrder() const {return names_;}
    void erase(Table::iterator entry);
    void erase(const std::string& key) {if (auto i=find(key);i!=end()) erase(i);}
    const Properties* scaleOwner() const;
    bool operator==(const TransformKeys&) const = default;
};

struct NodeTransform {
    std::string node;
    bool firstPerson{};
    TransformKeys keys;
    // An equipment update borrowed a name already registered without owners.
    // Restore that name when the temporary "internal" key is retired.
    bool keepEmpty{};
    bool operator==(const NodeTransform&) const = default;
};

using MorphValues = std::map<std::string, float>;
// Insertion order affects the legacy body calculation. Do not alphabetize
// the owner names when moving between presets and the live morph store.
using BodyMorphs = obm::Morphs;

struct AppearanceData {
    MorphValues custom;
    std::map<std::string, SculptHost> sculpt;
    BodyMorphs body;
    std::vector<NodeOverride> overrides;
    std::vector<SkinOverride> skin;
    std::vector<GearOverride> gear;
    std::optional<bool> overlays;
    std::vector<NodeTransform> transforms;
    std::map<std::uint32_t, std::string> faceTextures;
    // Exact hair tint for the actor's co-save. Presets carry this in actor.hairColor.
    std::optional<std::uint32_t> hair;
    // Unrecognized metadata stays inert across import, save and export.
    std::string metadata;
    [[nodiscard]] bool empty() const;
    bool operator==(const AppearanceData&) const = default;
};

[[nodiscard]] std::string serializeAppearance(const AppearanceData& data);
[[nodiscard]] AppearanceData parseAppearance(std::string_view bytes);

}  // namespace orm
