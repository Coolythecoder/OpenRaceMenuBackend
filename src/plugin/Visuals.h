#pragma once

#include "State.h"
#include "orm/OverlayStyle.h"

namespace orm::plugin::visuals {

using namespace materials;
using Ref = RE::TESObjectREFR*;
using Armor = RE::TESObjectARMO*;
using Addon = RE::TESObjectARMA*;
using Weapon = RE::TESObjectWEAP*;
using Key = std::uint16_t;
using Index = std::uint8_t;
using Shape = RE::BSGeometry;

const Settings& settings();
Armor currentSkin(RE::Actor& actor,std::uint32_t mask);
std::string blankTexture();
void initialize();
void release(RE::FormID id);
void invalidateFaceTint(RE::FormID id);
void apply(RE::Actor& actor, const AppearanceData& data);
void onEquipment(RE::Actor& actor, const AppearanceData& data);
void schedule(Ref ref, bool immediate = false);
void queueMaterials(RE::FormID id);
void queueMaterials(Ref ref);
void applyObject(Ref ref, RE::NiAVObject* object, std::optional<bool> first, Armor armor, Addon addon,bool immediate,
    Kind kind=Kind::node,std::uint32_t mask=0);
void publish(RE::Actor& actor);
void resetPaintCatalog();
IPluginInterface& paintLibrary();
void collectMakeup();
bool change(RE::Actor& actor, std::string_view event, std::string_view text, float value);
bool registerScaleform(RE::GFxMovieView*, RE::GFxValue*);
bool registerScripts(RE::BSScript::IVirtualMachine* vm);
bool registerOverrides(RE::BSScript::IVirtualMachine* vm);
IOverlayInterface& overlays();
IOverrideInterface& overrides();
void installed(Ref ref,RE::NiAVObject* node,const std::function<bool()>& current);
std::string identifier(const RE::TESForm* form);
Target node(const char* name, bool first = false);
Target skin(bool first, std::uint32_t mask);
Target armor(Armor item, Addon part, const char* name, bool first = false);
Target weapon(Weapon item, const char* name, bool first);
bool contains(Ref ref, const Target& t,bool debug=false);
std::optional<Property> read(Ref ref, bool female, const Target&, Key, Index, bool live = false);
void applyStored(Ref,Kind,bool immediate=false);
void write(Ref ref, bool female, const Target&, Property, bool persist = true, bool immediate = false);
void remove(Ref ref, bool female, const Target&, Scope, std::optional<Key> key = {}, Index index = 255);
void clear(Ref ref, Kind kind);

namespace shader {
RE::BSLightingShaderProperty* lighting(Shape* shape);
bool skin(Shape& shape);
bool replace(Shape& shape, RE::BSShaderProperty& property, const Properties& props, bool overlay,
    bool tangentSpace = false,const OverlayStyle* style=nullptr);
std::optional<Property> read(Shape& shape, Key key, Index index);
void setup(Shape& shape);
}  // namespace shader
}  // namespace orm::plugin::visuals
