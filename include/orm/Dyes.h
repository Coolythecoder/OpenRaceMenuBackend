#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include "orm/interop/IPluginInterface.h"
#include "obm/Core.h"

namespace orm::dyes {

using ID = std::uint32_t;
using Index = std::int32_t;
struct Identity {
    ID owner{}, base{};
    std::uint16_t uid{};
    auto operator<=>(const Identity&) const = default;
};
struct Layer {
    std::optional<ID> color;
    std::optional<ID> type;
    std::optional<std::string> blend, texture;
    bool operator==(const Layer&) const = default;
    bool empty() const {return !color && !type && !blend && !texture;}
};
using Layers = std::map<std::pair<Index,Index>, Layer>;
using ColorChanges = std::map<std::pair<Index,Index>,std::optional<ID>>;

// A menu row may carry several independent identifiers. All supplied
// identifiers must agree with the same current inventory entry.
struct Selection {
    Identity item;
    ID rank{},slots{},hand{};
    bool worn{};
    bool matches(const Selection& current) const;
};
struct Item {
    Identity id;
    Layers layers;
    std::map<std::string,std::string,obm::NameLess> values;
    bool operator==(const Item&) const = default;
};
// Shared with the original-save importer. Item IDs must survive migration.
std::string itemDocument(ID next,const std::map<ID,Item>& items,const std::map<ID,ID>& dyes);
struct Callbacks {
    std::function<Identity(RE::TESObjectREFR*,IItemDataInterface::Identifier&,bool)> resolve;
    std::function<RE::TESForm*(ID)> lookup;
    std::function<void(RE::TESObjectREFR*,const IItemDataInterface::Identifier&,Identity,ID)> link{};
};

class Store : public IItemDataInterface {
public:
    explicit Store(Callbacks callbacks) : callbacks_(std::move(callbacks)) {}
    ID GetVersion() override {return kCurrentPluginVersion;}
    void Revert() override;
    ID GetItemUniqueID(RE::TESObjectREFR*, Identifier&, bool) override;
    void SetItemTextureLayerColor(ID, Index, Index, ID) override;
    void SetItemTextureLayerType(ID, Index, Index, ID) override;
    void SetItemTextureLayerBlendMode(ID, Index, Index, const char*) override;
    void SetItemTextureLayerTexture(ID, Index, Index, const char*) override;
    ID GetItemTextureLayerColor(ID, Index, Index) override;
    ID GetItemTextureLayerType(ID, Index, Index) override;
    bool GetItemTextureLayerBlendMode(ID, Index, Index, StringVisitor&) override;
    bool GetItemTextureLayerTexture(ID, Index, Index, StringVisitor&) override;
    void ClearItemTextureLayerColor(ID, Index, Index) override;
    void ClearItemTextureLayerType(ID, Index, Index) override;
    void ClearItemTextureLayerBlendMode(ID, Index, Index) override;
    void ClearItemTextureLayerTexture(ID, Index, Index) override;
    void ClearItemTextureLayer(ID, Index) override;
    RE::TESForm* GetFormFromUniqueID(ID) override;
    RE::TESForm* GetOwnerOfUniqueID(ID) override;
    bool HasItemData(ID,const char*) override;
    bool GetItemData(ID,const char*,StringVisitor&) override;
    void SetItemData(ID,const char*,const char*) override;
    void ClearItemData(ID,const char*) override;

    ID find(Identity item, bool create);
    std::optional<Item> snapshot(ID rank) const;
    // The console reads one item at a time and never holds the store
    // mutex while resolving an inventory entry or writing a report.
    std::optional<std::pair<ID,Item>> nextItem(ID after) const;
    std::optional<std::pair<ID,Item>> inventoryItem(Identity selection,ID legacyRank) const;
    ID inventoryRank(Identity selection,ID legacyRank) const;
    // Validate live UID and rank constraints before any creation. Carry a
    // confirmed ExtraRank to the caller without inventing a live UID.
    bool selectInventory(Identity selection,ID legacyRank,Identifier& query) const;
    std::optional<Layers> inventoryLayers(Identity selection,ID legacyRank) const;
    bool setColors(ID rank,Identity expected,const ColorChanges& edits);
    bool setInventoryColors(RE::TESObjectREFR* actor,ID rank,Identity expected,const ColorChanges& edits);
    std::vector<ID> owners() const;
    bool tracks(ID owner) const;
    void setDye(ID form, std::optional<ID> color);
    std::optional<ID> dye(ID form) const;
    std::vector<ID> supply(ID form,std::span<const ID> effects) const;
    void forget(ID form);
    std::optional<Identity> transfer(ID oldOwner,std::uint16_t oldUID,ID newOwner,
        std::uint16_t newUID,ID base=0);
    std::string save() const;
    std::size_t load(std::string_view bytes, const std::function<ID(ID)>& resolve);
private:
    friend class orm::cosave::Transaction;
    ID verifiedRank(Identity selection,ID legacyRank) const;
    void change(ID rank, Index slot, Index index, const std::function<void(Layer&)>& edit);
    Layer layer(ID rank, Index slot, Index index) const;
    bool visitLayer(ID,Index,Index,StringVisitor&,bool texture) const;
    Callbacks callbacks_;
    mutable std::mutex lock_;
    ID next_{1};
    std::map<ID,Item> items_;
    std::map<Identity,ID> ranks_;
    std::map<ID,ID> dyes_;
};

enum class ColorSource { fixed, skin, hair };
// Only a declared remapping appears in native callbacks. A texture path
// can select a geometry but cannot supply a numeric texture slot.
enum class Binding { direct, unmapped, numeric, diffuse };
// A native LayerTarget describes the source channels before rendering.
// Preserve omission, packed preset values and full precision independently
// of the 8-bit material color. This is internal and never serialized.
struct DeclaredTint {
    std::optional<ID> color;
    std::optional<float> alpha;
    bool embedded{};
    bool operator==(const DeclaredTint&) const = default;
};
struct Mask {
    Index slot{}, index{}, colorIndex{};
    ID argb{0xffffffff};
    ID type{1};
    std::string path, blend{"overlay"};
    ColorSource source{};
    Binding binding{};
    // Other slots pointing to this same physical mask, in ascending order.
    std::vector<Index> extraSlots;
    std::optional<DeclaredTint> declaration;
    template<class F> void eachColor(F&& visit) const {
        if (colorIndex>=0) visit(colorIndex);
        for (auto alias:extraSlots) visit(alias);
    }
    bool operator==(const Mask&) const = default;
};
using Masks = std::map<std::pair<Index,Index>, Mask>;
std::optional<Mask> embedded(Index index,std::string_view texture,std::optional<ID> color,std::optional<float> alpha);
struct TemplatePalette {
    std::map<Index,ID> colors,slots;
    void append(const Masks&);
};
struct Palette {
    std::map<Index,ID> colors,slots;
    std::set<std::pair<Index,Index>> channels;
    void append(const Masks& masks);
    void append(const Palette& palette);
    std::map<Index,ID> current(const Layers& changes) const;
    std::vector<std::pair<ID,ID>> menuLayers(bool dynamic,const Layers* edits) const;
    ColorChanges changes(const std::map<Index,std::optional<ID>>& incoming) const;
};
// The XML lookup uses the armor addon's selected model. A missing
// first-person mesh falls back to third person for the same sex and
// only then to the common male body. Ground models belong to the armor.
template<class Armor,class Addon>
const char* tintModel(Armor* armor,Addon* addon,bool first,bool female)
{
    if (addon) {
        if (first) {
            const auto* arms=addon->bipedModel1stPersons[female].GetModel();
            if (arms && *arms) return arms;
        }
        const auto* body=addon->bipedModels[female].GetModel();
        if (body && *body) return body;
        if (first && female) {
            const auto* shared=addon->bipedModels[0].GetModel();
            if (shared && *shared) return shared;
        }
    } else if (armor) {
        const auto* world=armor->worldModels[female].GetModel();
        if ((!world || !*world) && female) world=armor->worldModels[0].GetModel();
        if (world && *world) return world;
    }
    return nullptr;
}

using TexturePaths=std::array<std::string,9>;
class Catalog {
public:
    void read(std::string_view xml);
    Masks match(std::string_view model, std::string_view shape, std::string_view diffuse) const;
    Masks matchTextures(std::string_view model,std::string_view shape,const TexturePaths& paths) const;
    bool contains(std::string_view model) const;
    Masks all(std::string_view model) const;
    Masks channels(std::string_view model) const;
    std::size_t size() const {return definitions_.size();}
private:
    struct Entry {
        std::string shape, selector;
        Index slot{};
        Masks masks;
        std::map<Index,std::set<Index>> links;
    };
    struct Model {
        std::vector<Entry> entries;
        bool remappable{};
    };
    std::map<std::string,Model> definitions_;
};

std::string textureKey(std::string_view value);
void merge(Masks& masks, const Layers& changes);
unsigned blendMode(std::string_view name);

}  // namespace orm::dyes
