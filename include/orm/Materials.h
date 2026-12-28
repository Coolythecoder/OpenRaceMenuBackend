#pragma once

#include "orm/AppearanceData.h"
#include "orm/MenuData.h"
#include <functional>
#include <cmath>
#include <limits>
#include <optional>
#include <type_traits>

namespace orm::materials {

enum class Kind { node, skin, armor, weapon };
struct Target {
    Kind kind{};
    std::string item, addon, node;
    std::uint32_t mask{};
    bool first{};
    auto operator<=>(const Target&) const = default;
};
enum class Scope { kind, item, addon, node };
struct Overlay {
    unsigned region{}, index{};
    bool spell{};
    auto operator<=>(const Overlay&) const = default;
};
struct Settings {
    std::array<unsigned, 4> slots{3,3,3,3}, spells{1,1,1,1};
    bool enabled{true}, face{true};
    bool playerOnly{true}, immediateArmor{true}, immediateFace{};
    bool alphaOverride{true}, forceDecal{true};
    std::uint16_t alphaFlags{4845};
    std::uint8_t alphaThreshold{};
    std::string defaultTexture{"textures\\actors\\character\\overlays\\default.dds"};
    bool operator==(const Settings&) const = default;
    void parse(std::string_view ini);
    unsigned configured(unsigned region,bool spell) const;
    unsigned count(unsigned region, bool spell) const;
};
struct Paint {
    std::string texture;
    std::uint32_t color{}, glow{};
    bool operator==(const Paint&) const = default;
};
constexpr std::array<std::string_view, 4> parts{"Body","Hands","Feet","Face"};
constexpr std::array<std::uint32_t, 4> masks{4,8,128,1};

std::string name(Overlay slot);
std::optional<Overlay> overlay(std::string_view node);
Target target(Overlay slot);
// The VM passes signed 32-bit arguments. RaceMenu treats the index as
// unsigned and saturates at 255 before packing. In saved properties -1
// and 255 denote the same unindexed value. Never wrap 256 to slot zero.
constexpr std::int16_t propertyIndex(std::uint16_t key,std::int32_t index)
{
    const bool indexed=key==9 || (key>=20 && key<=24) || (key>=30 && key<=32);
    return indexed && index>=0 && index<255 ? static_cast<std::int16_t>(index) : -1;
}
struct ScriptKey {
    std::uint16_t key;
    std::uint8_t index;
};
constexpr std::optional<ScriptKey> scriptKey(std::int32_t key,std::int32_t index)
{
    if (key<0 || key>UINT16_MAX) return {};
    const auto k=static_cast<std::uint16_t>(key);
    return ScriptKey{k,static_cast<std::uint8_t>(propertyIndex(k,index))};
}

Property number(std::uint16_t key, float value, std::int16_t index = -1);
Property integer(std::uint16_t key, std::int32_t value, std::int16_t index = -1);
Property string(std::uint16_t key, std::string value, std::int16_t index = -1);
// A named live query is for that one NiAVObject. It must not borrow the
// shader of its first child or invent a diffuse map for a missing overlay.
// A non-geometry node attempts PackValue<uint32_t>(0), which is valid
// only for the two color keys and the transform scale mode.
template<class Object,class Read>
std::optional<Property> liveProperty(Object* root,const Target& t,std::uint16_t key,Read&& read)
{
    if (!root) return {};
    auto* object=t.node.empty() ? root : root->GetObjectByName(t.node.c_str());
    if (!object) return {};
    if (auto* shape=object->AsGeometry()) return read(*shape);
    if (key==0 || key==7 || key==33) return integer(key,0);
    return {};
}

// First-person geometry is player-only and has no independent FaceGen head.
inline constexpr bool skinView(bool player,bool first,int region)
{
    return region>=0 && region<4 && (!first || (player && region!=3));
}

// Keep the original TXST indices, including the reserved ninth entry.
// A runtime replacement may supply a named image without a source path.
template<class Named>
bool completeSkinTextures(std::array<std::string,9>& slots,Named named)
{
    bool found{};
    for (unsigned i=0;i<slots.size();++i) {
        auto& path=slots[i];
        if (!path.empty() && !menu::texture(path)) path.clear();
        if (path.empty()) {
            const auto fallback=named(i);
            if (!fallback.empty() && menu::texture(fallback)) path=fallback;
        }
        if (!path.empty()) found=true;
    }
    return found;
}

template<class Armor>
Armor* baseSkin(Armor* npc,Armor* race)
{
    if (npc && !npc->IsDeleted()) return npc;
    return race && !race->IsDeleted() ? race : nullptr;
}

// The first worn item covering any requested slot precedes the NPC's skin.
// The race skin is a last resort, including for a templated NPC.
template<class Armor,class Inventory>
Armor* skinForRead(std::uint32_t slots,Inventory& worn,Armor* base,Armor* race)
{
    for (auto* entry:worn) {
        if (!entry || !entry->object || !entry->extraLists) continue;
        auto* armor=entry->object->template As<Armor>();
        if (!armor || armor->IsDeleted() || !(armor->GetSlotMask().underlying() & slots)) continue;
        for (auto* extra:*entry->extraLists) if (extra && extra->GetWorn()) return armor;
    }
    return baseSkin(base,race);
}

// Papyrus permits numeric getters to read any of the three numeric variants.
template<class T>
T numeric(const Property& p)
{
    static_assert(std::is_same_v<T,float> || std::is_same_v<T,std::int32_t> || std::is_same_v<T,bool>);
    if (const auto* value=std::get_if<std::int32_t>(&p.data)) return static_cast<T>(*value);
    if (const auto* value=std::get_if<bool>(&p.data)) return static_cast<T>(*value);
    if (const auto* value=std::get_if<float>(&p.data);value && std::isfinite(*value)) {
        if constexpr (std::is_same_v<T,std::int32_t>) {
            const double n=*value;
            if (n<std::numeric_limits<T>::min() || n>std::numeric_limits<T>::max()) return {};
        }
        return static_cast<T>(*value);
    }
    return {};
}

const Property* get(const Properties& props, std::uint16_t key, std::int16_t index = -1);
const Properties* get(const AppearanceData& data, const Target& address);
void mergeProperties(Properties& values,const Properties& incoming);
bool put(Properties& props, Property prop);
bool put(AppearanceData& data, const Target& address, Property prop);
bool record(AppearanceData& data,const Target& address,Property prop);

using StoredVisitor=std::function<void(const Target&,const Properties&)>;
void visitStored(const AppearanceData&,Kind,bool player,const StoredVisitor&);

using Temporary=std::map<Target,Properties>;
using NodeProperties=std::map<std::string,Properties>;
using NodeViews=std::array<NodeProperties,2>;
bool setTemporary(Temporary&,const Target&,Property);
void supersede(Temporary&,const Target&,const Property&);
NodeViews nodeViews(const AppearanceData&,const Temporary*,bool player);
bool erase(AppearanceData& data, const Target& address, Scope scope = Scope::node,
    std::optional<std::uint16_t> key = {}, std::int16_t index = -1);
Paint paint(const AppearanceData& data, Overlay slot);
bool setPaint(AppearanceData& data, Overlay slot, const Paint& change);
// Multi-texture registrations use eight pipe-separated DDS paths, but the
// preview browser expects a single diffuse texture for each row.
class PaintCatalog {
public:
    std::optional<std::string> registerRow(unsigned region,std::string_view row);
    bool select(AppearanceData& data,Overlay slot,std::string_view selection) const;
private:
    using Key = std::pair<unsigned,std::string>;
    using Channels = std::array<std::string,8>;
    std::map<Key,Channels> entries_;
    static std::optional<Channels> parse(std::string_view text);
    static Key key(unsigned region,std::string_view path);
};
bool active(const AppearanceData& data, bool player);
bool visible(const AppearanceData&,bool player,bool playerOnly,bool attachment);

}  // namespace orm::materials
