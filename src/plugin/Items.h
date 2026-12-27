#pragma once

#include "Bindings.h"
#include "State.h"
#include "orm/Dyes.h"
#include "orm/interop/ItemInterface.h"
#include "orm/TexturePool.h"

namespace orm::plugin::items {

using Plan = std::map<RE::BSGeometry*,dyes::Masks>;
using Query = IItemDataInterface::Identifier;
struct Worn {
    RE::TESBoundObject* base{};
    RE::ExtraDataList* extra{};
    Query query;
    Plan surfaces;
    dyes::Palette palette;
    [[nodiscard]] dyes::Selection selection() const
    {
        return {{query.ownerForm,base ? base->GetFormID() : 0,query.uid},query.rankId,
            query.slotMask,query.weaponSlot,(query.type&Query::kTypeSlot)!=0};
    }
    [[nodiscard]] std::optional<dyes::Layers> storedLayers(RE::FormID actor) const;
};

dyes::Store& store();
interop::ItemInterface& nativeItems();
void initialize();
void inventoryMenu(const RE::MenuOpenCloseEvent& event);
void inventoryPulse(std::uint64_t now);
void inventoryChanged();
bool interested(RE::FormID actor);
// Menu rows also include identifiable unequipped armor with a mask template.
std::vector<Worn> inventory(RE::Actor& actor,const AppearanceData& look,bool forMenu,RE::FormID base=0);
std::optional<std::uint32_t> hairColor(RE::Actor& actor,const AppearanceData& look);
Plan collect(RE::Actor& actor, const AppearanceData& look);
std::uint32_t render(RE::BSLightingShaderProperty& light, const dyes::Masks& layers);
bool registerScripts(RE::BSScript::IVirtualMachine* vm);
bool registerMenu(RE::GFxMovieView*,RE::GFxValue*);
void cache(bool enable,dyes::TextureUse owner=dyes::TextureUse::client);
void resetCache();

}  // namespace orm::plugin::items
