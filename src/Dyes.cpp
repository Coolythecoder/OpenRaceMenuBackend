#include "orm/Dyes.h"
#include "orm/MenuData.h"
#include "PresetJson.h"

namespace orm::dyes {
namespace {

bool valid(std::string_view value, std::size_t limit = 1024)
{
    return value.size() <= limit && !std::ranges::any_of(value,[](unsigned char c) {return c < 32;});
}

}  // namespace

bool Selection::matches(const Selection& current) const
{
    if (item.base && item.base!=current.item.base) return false;
    if (rank && rank!=current.rank) return false;
    if (item.uid || item.owner) {
        if (!item.uid || !item.owner || item.uid!=current.item.uid || item.owner!=current.item.owner)
            return false;
    }
    if (worn && (!current.worn || slots!=current.slots || (!slots && hand!=current.hand))) return false;
    return rank || item.uid || worn;
}

void Store::Revert()
{
    std::scoped_lock guard(lock_);
    next_ = 1;
    items_.clear();
    ranks_.clear();
    dyes_.clear();
}

ID Store::find(Identity id, bool create)
{
    if (!id.owner || !id.base) return 0;
    std::scoped_lock guard(lock_);
    auto it = ranks_.find(id);
    if (it != ranks_.end()) return it->second;
    if (!create || items_.size() >= 65536 || !next_ || next_ >= INT32_MAX) return 0;
    const auto rank = next_++;
    items_.emplace(rank,Item{id,{},{}});
    ranks_.emplace(id,rank);
    return rank;
}

ID Store::GetItemUniqueID(RE::TESObjectREFR* ref, Identifier& query, bool create)
try {
    if (!ref) return 0;
    const bool requestedRank=(query.type & Identifier::kTypeRank)!=0;
    auto requested=requestedRank ? snapshot(query.rankId) : std::nullopt;
    if (requestedRank && !requested) return 0;
    // The resolver must see a bare rank as such. A missing live UID on a
    // migrated inventory copy neither means "self" nor a new item.
    auto selector=query;
    auto id=callbacks_.resolve(ref,selector,create && !requestedRank && !(query.type&Identifier::kTypeUID));
    if (!id.owner || !id.base) return 0;
    if ((query.type & Identifier::kTypeUID) && (query.ownerForm!=id.owner || query.uid!=id.uid)) return 0;
    if (!id.uid && !selector.IsSelf()) {
        if (!(selector.type&Identifier::kTypeRank)) return 0;
        const auto rank=inventoryRank(id,selector.rankId);
        if (!rank || (requested && query.rankId!=rank)) return 0;
        query.SetRankID(rank);
        return rank;
    }
    if (requested && requested->id!=id) return 0;
    const auto rank=find(id,create && !requestedRank);
    if (!rank || (requested && query.rankId!=rank)) return 0;
    query.SetRankID(rank);
    if (id.uid) query.SetUniqueID(id.uid,id.owner);
    if (create && callbacks_.link) callbacks_.link(ref,selector,id,rank);
    return rank;
} catch (...) {return 0;}

std::optional<Item> Store::snapshot(ID rank) const
{
    std::scoped_lock guard(lock_);
    const auto it = items_.find(rank);
    if (it == items_.end()) return {};
    return it->second;
}

std::optional<std::pair<ID,Item>> Store::nextItem(ID after) const
{
    std::scoped_lock guard(lock_);
    const auto it=items_.upper_bound(after);
    if (it==items_.end()) return {};
    return *it;
}

std::optional<std::pair<ID,Item>> Store::inventoryItem(Identity selection,ID legacyRank) const
{
    std::scoped_lock guard(lock_);
    if (auto rank=verifiedRank(selection,legacyRank)) return *items_.find(rank);
    return {};
}

ID Store::verifiedRank(Identity selection,ID legacyRank) const
{
    if (!selection.base) return 0;
    // Unique IDs disambiguate several copies of the same armor. Never fall
    // through to an unrelated legacy rank when an explicit ID is missing.
    if (selection.owner && selection.uid) {
        const auto row=ranks_.find(selection);
        if (row==ranks_.end()) return {};
        legacyRank=row->second;
    }
    const auto entry=items_.find(legacyRank);
    if (entry==items_.end() || entry->second.id.base!=selection.base ||
        (selection.owner && selection.owner!=entry->second.id.owner) ||
        (selection.uid && selection.uid!=entry->second.id.uid)) return {};
    return legacyRank;
}

ID Store::inventoryRank(Identity selection,ID legacyRank) const
{
    std::scoped_lock guard(lock_);
    return verifiedRank(selection,legacyRank);
}

bool Store::selectInventory(Identity live,ID legacyRank,Identifier& query) const
{
    if (!live.owner || !live.base) return false;
    if ((query.type&Identifier::kTypeUID) &&
        (!live.uid || query.uid!=live.uid || query.ownerForm!=live.owner)) return false;
    const auto rank=inventoryRank(live,legacyRank);
    if ((query.type&Identifier::kTypeRank) && (!rank || query.rankId!=rank)) return false;
    if (rank) query.SetRankID(rank);
    return true;
}

std::optional<Layers> Store::inventoryLayers(Identity selection,ID legacyRank) const
{
    std::scoped_lock guard(lock_);
    if (auto rank=verifiedRank(selection,legacyRank)) return items_.at(rank).layers;
    return {};
}

bool Store::setInventoryColors(RE::TESObjectREFR* actor,ID rank,Identity expected,const ColorChanges& edits)
{
    // Look up the rank alone across all copies, including unequipped
    // entries outside the current menu. A duplicated tag is ambiguous.
    Identifier query;
    query.SetRankID(rank);
    return rank && GetItemUniqueID(actor,query,false)==rank && setColors(rank,expected,edits);
}

bool Store::setColors(ID rank,Identity expected,const ColorChanges& edits)
{
    if (edits.empty() || edits.size()>9*128) return false;
    std::scoped_lock guard(lock_);
    auto found=items_.find(rank);
    if (found==items_.end() || found->second.id!=expected) return false;
    auto staged=found->second.layers;
    for (const auto& [key,color]:edits) {
        if (key.first<0 || key.first>=9 || key.second<0 || key.second>=128) return false;
        if (color) staged[key].color=*color;
        else if (auto it=staged.find(key);it!=staged.end()) {
            it->second.color.reset();
            if (it->second.empty()) staged.erase(it);
        }
    }
    found->second.layers.swap(staged);
    return true;
}

std::vector<ID> Store::owners() const
{
    std::scoped_lock guard(lock_);
    std::vector<ID> result;
    for (const auto& [id,rank] : ranks_) {
        if (result.empty() || result.back() != id.owner) result.push_back(id.owner);
    }
    return result;
}

bool Store::tracks(ID owner) const
{
    std::scoped_lock guard(lock_);
    auto it = ranks_.lower_bound({owner,0,0});
    return it != ranks_.end() && it->first.owner == owner;
}

void Store::change(ID rank, Index slot, Index index, const std::function<void(Layer&)>& edit)
{
    if (slot < 0 || slot >= 9 || index < 0 || index >= 128) return;
    std::scoped_lock guard(lock_);
    const auto it = items_.find(rank);
    if (it == items_.end()) return;
    auto& layers = it->second.layers;
    const auto key = std::pair{slot,index};
    auto& layer = layers[key];
    edit(layer);
    if (layer.empty()) layers.erase(key);
}

Layer Store::layer(ID rank, Index slot, Index index) const
{
    std::scoped_lock guard(lock_);
    if (auto item = items_.find(rank); item != items_.end()) {
        auto& data = item->second.layers;
        if (auto it = data.find({slot,index}); it != data.end()) return it->second;
    }
    return {};
}

void Store::SetItemTextureLayerColor(ID r,Index s,Index i,ID v)
{
    change(r,s,i,[&](Layer& l) {l.color = v;});
}
void Store::SetItemTextureLayerType(ID r,Index s,Index i,ID v)
{
    change(r,s,i,[&](Layer& l) {l.type = static_cast<std::uint8_t>(v);});
}
void Store::SetItemTextureLayerBlendMode(ID r,Index s,Index i,const char* v)
{
    if (v && valid(v,128)) change(r,s,i,[&](Layer& l) {l.blend = v;});
}
void Store::SetItemTextureLayerTexture(ID r,Index s,Index i,const char* v)
{
    if (v && menu::texture(v)) change(r,s,i,[&](Layer& l) {l.texture = v;});
}
ID Store::GetItemTextureLayerColor(ID r,Index s,Index i) {return layer(r,s,i).color.value_or(0);}
ID Store::GetItemTextureLayerType(ID r,Index s,Index i) {return layer(r,s,i).type.value_or(UINT32_MAX);}
bool Store::visitLayer(ID rank,Index slot,Index index,StringVisitor& visitor,bool texture) const
{
    std::optional<std::string> value;
    {
        std::scoped_lock guard(lock_);
        const auto item=items_.find(rank);
        if (item==items_.end()) return false;
        const auto row=item->second.layers.find({slot,index});
        if (row!=item->second.layers.end()) value=texture ? row->second.texture : row->second.blend;
    }
    // The bool reports a resolvable rank. A valid item with no layer
    // still invokes its visitor once, with an empty string.
    visitor.Visit(value ? value->c_str() : "");
    return true;
}
bool Store::GetItemTextureLayerBlendMode(ID r,Index s,Index i,StringVisitor& out)
{
    return visitLayer(r,s,i,out,false);
}
bool Store::GetItemTextureLayerTexture(ID r,Index s,Index i,StringVisitor& out)
{
    return visitLayer(r,s,i,out,true);
}
void Store::ClearItemTextureLayerColor(ID r,Index s,Index i) {change(r,s,i,[](Layer& l) {l.color.reset();});}
void Store::ClearItemTextureLayerType(ID r,Index s,Index i) {change(r,s,i,[](Layer& l) {l.type.reset();});}
void Store::ClearItemTextureLayerBlendMode(ID r,Index s,Index i) {change(r,s,i,[](Layer& l) {l.blend.reset();});}
void Store::ClearItemTextureLayerTexture(ID r,Index s,Index i) {change(r,s,i,[](Layer& l) {l.texture.reset();});}
void Store::ClearItemTextureLayer(ID rank,Index slot)
{
    std::scoped_lock guard(lock_);
    if (auto it = items_.find(rank); it != items_.end()) {
        std::erase_if(it->second.layers,[&](const auto& row) {return row.first.first == slot;});
    }
}
RE::TESForm* Store::GetFormFromUniqueID(ID rank)
{
    auto item = snapshot(rank);
    return item && callbacks_.lookup ? callbacks_.lookup(item->id.base) : nullptr;
}
RE::TESForm* Store::GetOwnerOfUniqueID(ID rank)
{
    auto item = snapshot(rank);
    return item && callbacks_.lookup ? callbacks_.lookup(item->id.owner) : nullptr;
}
bool Store::HasItemData(ID rank,const char* key)
{
    std::scoped_lock guard(lock_);
    auto it = items_.find(rank);
    return key && it != items_.end() && it->second.values.contains(key);
}
bool Store::GetItemData(ID rank,const char* key,StringVisitor& out)
{
    if (!key) return false;
    std::string value;
    {
        std::scoped_lock guard(lock_);
        const auto item=items_.find(rank);
        if (item==items_.end()) return false;
        const auto it=item->second.values.find(key);
        if (it!=item->second.values.end()) value=it->second;
    }
    out.Visit(value.c_str());
    return true;
}
void Store::SetItemData(ID rank,const char* key,const char* value)
{
    if (!key || !*key || !value || !valid(key,255) || !valid(value)) return;
    std::scoped_lock guard(lock_);
    if (auto it = items_.find(rank); it != items_.end()) {
        auto& data = it->second.values;
        if (data.size() < 1024 || data.contains(key)) data[key] = value;
    }
}
void Store::ClearItemData(ID rank,const char* key)
{
    std::scoped_lock guard(lock_);
    if (auto it = items_.find(rank); key && it != items_.end()) it->second.values.erase(key);
}

void Store::setDye(ID form, std::optional<ID> color)
{
    if (!form) return;
    std::scoped_lock guard(lock_);
    if (!color) dyes_.erase(form);
    else if (dyes_.size() < 65536 || dyes_.contains(form)) dyes_[form] = *color;
}
std::optional<ID> Store::dye(ID form) const
{
    std::scoped_lock guard(lock_);
    if (auto it = dyes_.find(form); it != dyes_.end()) return it->second;
    return {};
}
std::vector<ID> Store::supply(ID form,std::span<const ID> effects) const
{
    std::scoped_lock guard(lock_);
    if (auto it=dyes_.find(form);it!=dyes_.end()) return {it->second};
    std::vector<ID> result;
    for (auto effect:effects) {
        if (auto it=dyes_.find(effect);it!=dyes_.end()) result.push_back(it->second);
    }
    return result;
}
void Store::forget(ID form)
{
    std::scoped_lock guard(lock_);
    dyes_.erase(form);
    std::erase_if(items_,[&](const auto& pair) {
        const auto& id = pair.second.id;
        if (id.owner != form && id.base != form) return false;
        ranks_.erase(id);
        return true;
    });
}
std::optional<Identity> Store::transfer(ID oldOwner,std::uint16_t oldUID,ID owner,std::uint16_t uid,ID base)
{
    if (!oldOwner || (oldOwner==owner && oldUID==uid)) return {};
    std::scoped_lock guard(lock_);
    auto found=items_.end();
    if (base) {
        const auto rank=ranks_.find({oldOwner,base,oldUID});
        if (rank!=ranks_.end()) found=items_.find(rank->second);
    } else {
        // Older callers do not always supply a base. In particular an
        // unknown UID of zero can refer to multiple different legacy items.
        for (auto it=items_.begin();it!=items_.end();++it) {
            const auto& id=it->second.id;
            if (id.owner!=oldOwner || id.uid!=oldUID) continue;
            if (found!=items_.end()) return {};
            found=it;
        }
    }
    if (found==items_.end()) return {};
    const auto old=found->second.id;
    if (!owner) {
        ranks_.erase(old);
        items_.erase(found);
    } else {
        const Identity next{owner,old.base,uid};
        if (!ranks_.emplace(next,found->first).second) return {};
        ranks_.erase(old);
        found->second.id=next;
    }
    return old;
}

std::string Store::save() const
{
    std::scoped_lock guard(lock_);
    return itemDocument(next_,items_,dyes_);
}

std::string itemDocument(ID next,const std::map<ID,Item>& items,const std::map<ID,ID>& dyes)
{
    using namespace detail;
    Json doc = Json::object();
    {
        doc["next"] = next;
        for (const auto& [rank,item] : items) {
            Json row{{"rank",rank},{"owner",item.id.owner},{"base",item.id.base},{"uid",item.id.uid},{"data",item.values}};
            for (const auto& [key,layer] : item.layers) {
                Json p{{"slot",key.first},{"index",key.second}};
                if (layer.color) p["color"] = *layer.color;
                if (layer.type) p["type"] = *layer.type;
                if (layer.blend) p["blend"] = *layer.blend;
                if (layer.texture) p["texture"] = *layer.texture;
                row["layers"].push_back(std::move(p));
            }
            doc["items"].push_back(std::move(row));
        }
        for (auto [form,color] : dyes) doc["dyes"].push_back({form,color});
    }
    auto bytes = doc.dump();
    if (bytes.size() > 32 * 1024 * 1024) throw std::length_error("Item record too large");
    return bytes;
}

std::size_t Store::load(std::string_view bytes, const std::function<ID(ID)>& resolve)
{
    using namespace detail;
    const auto doc = parseJson(bytes);
    const auto next = integer(doc.at("next"),INT32_MAX);
    require(next > 0,"Invalid next item ID");
    std::map<ID,Item> items;
    std::map<Identity,ID> ranks;
    std::map<ID,ID> supplies;
    std::set<ID> storedRanks,storedDyes;
    std::size_t skipped{};
    for (const auto& row : array(doc,"items",65536)) {
        const auto rank = integer(row.at("rank"),next-1);
        require(rank && storedRanks.insert(rank).second,"Missing or duplicate rank ID");
        const auto owner=integer(row.at("owner")),base=integer(row.at("base"));
        require(owner && base,"Missing item owner or base");
        Identity id{resolve(owner),resolve(base),static_cast<std::uint16_t>(integer(row.at("uid"),65535))};
        // Validate the complete row even when its owner was uninstalled.
        Item item{id,{},{}};
        const auto& values = row.at("data");
        require(values.is_object() && values.size() <= 1024,"Invalid item data");
        for (auto& [key,value] : values.items()) {
            require(!key.empty() && valid(key,255),"Invalid item key");
            require(item.values.emplace(key,text(value,true)).second,"Duplicate item attribute");
        }
        for (const auto& p : array(row,"layers",9*128)) {
            const auto key = std::pair{static_cast<Index>(integer(p.at("slot"),8)),
                static_cast<Index>(integer(p.at("index"),127))};
            Layer l;
            if (p.contains("color")) l.color = integer(p.at("color"));
            if (p.contains("type")) l.type = integer(p.at("type"),255);
            if (p.contains("texture")) {
                l.texture = text(p.at("texture"),true);
                require(menu::texture(*l.texture),"Invalid item texture");
            }
            if (p.contains("blend")) {
                l.blend = text(p.at("blend"),true);
                require(valid(*l.blend,128),"Invalid item blend");
            }
            require(!l.empty() && item.layers.emplace(key,l).second,"Empty or duplicate item layer");
        }
        if (!id.base || !id.owner) {++skipped; continue;}
        require(ranks.emplace(id,rank).second,"Duplicate item identity");
        items.emplace(rank,std::move(item));
    }
    for (const auto& row : array(doc,"dyes",65536)) {
        require(row.is_array() && row.size() == 2,"Invalid dye form");
        const auto old=integer(row[0]),color=integer(row[1]);
        require(old && storedDyes.insert(old).second,"Missing or duplicate dye form");
        if (const auto id = resolve(old)) require(supplies.emplace(id,color).second,"Duplicate dye form");
        else ++skipped;
    }
    std::scoped_lock guard(lock_);
    items_.swap(items);
    ranks_.swap(ranks);
    dyes_.swap(supplies);
    next_ = next;
    return skipped;
}

}  // namespace orm::dyes
