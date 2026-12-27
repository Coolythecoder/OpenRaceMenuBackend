#include "Items.h"
#include "EquipmentView.h"
#include "GameQueue.h"
#include "NativeTints.h"
#include "OverlayScene.h"
#include "Resources.h"
#include "Presets.h"
#include "orm/MenuData.h"

#include "orm/EquippedParts.h"
#include "orm/InventoryLookup.h"
#include "orm/TintFiles.h"
#include <set>

namespace orm::plugin::items {
namespace {

using namespace dyes;
using Ref = RE::TESObjectREFR;
using Shape = RE::BSGeometry;
Catalog definitions;
std::mutex definitionMutex;

Identity identity(Ref& owner, RE::TESForm* item, RE::ExtraDataList* extra, bool create)
{
    if (!item || !extra) return {};
    auto* uid = extra->GetByType<RE::ExtraUniqueID>();
    if (!uid && create) {
        auto* inventory = owner.GetInventoryChanges(true);
        if (!inventory) return {};
        inventory->SetUniqueID(extra,nullptr,item);
        uid = extra->GetByType<RE::ExtraUniqueID>();
        if (uid) owner.AddChange(Ref::ChangeFlags::kInventory);
    }
    if (!uid || !uid->uniqueID || !uid->baseID) return {};
    return {uid->baseID,item->GetFormID(),uid->uniqueID};
}

ID extraRank(RE::ExtraDataList& extra)
{
    const auto* tag=extra.GetByType<RE::ExtraRank>();
    return tag && tag->rank>0 ? static_cast<ID>(tag->rank) : 0;
}

Identity resolve(Ref* ref, Query& q, bool create)
{
    if (!ref || !ref->GetFormID()) return {};
    if (q.IsDirect() && ref->GetBaseObject()==q.form && q.extraData==&ref->extraList) q.SetSelf();
    if (q.type==Query::kTypeRank && !ref->IsActor() && ref->GetBaseObject()) {
        const auto row=store().snapshot(q.rankId);
        if (row && row->id.owner==ref->GetFormID() && row->id.base==ref->GetBaseObject()->GetFormID())
            q.SetSelf();
    }
    if (q.IsSelf()) {
        if (ref->IsActor() || !ref->GetBaseObject()) return {};
        if (auto* uid=ref->extraList.GetByType<RE::ExtraUniqueID>(); uid && uid->baseID)
            return {uid->baseID,ref->GetBaseObject()->GetFormID(),uid->uniqueID};
        if (create) {
            ref->extraList.Add(new RE::ExtraUniqueID(ref->GetFormID(),0));
            ref->AddChange(Ref::ChangeFlags::kItemExtraData);
        }
        return {ref->GetFormID(),ref->GetBaseObject()->GetFormID(),0};
    }
    // Resolve every candidate without editing inventory. An ambiguous
    // slot or copied ExtraRank must not tag the first of two instances.
    InventoryLookup lookup(store(),q);
    const auto consider=[&](RE::TESForm* base,RE::ExtraDataList* extra) {
        if (!base || !extra || base->IsDeleted()) return true;
        auto live=identity(*ref,base,extra,false);
        if (!live.owner) live={ref->GetFormID(),base->GetFormID(),0};
        return lookup.consider(base,extra,live,extraRank(*extra));
    };
    if (q.IsDirect()) {
        if (!consider(q.form,q.extraData)) return {};
    } else {
        auto* inventory=ref->GetInventoryChanges(true);
        if (!inventory || !inventory->entryList) return {};
        for (auto* entry:*inventory->entryList) {
            if (!entry || !entry->object || !entry->extraLists) continue;
            const auto* armor=entry->object->As<RE::TESObjectARMO>();
            const auto slots=armor ? armor->GetSlotMask().underlying() : 0U;
            for (auto* extra:*entry->extraLists) {
                if (!extra || !lookup.accepts(armor!=nullptr,slots,extra->HasType<RE::ExtraWornLeft>(),
                    extra->HasType<RE::ExtraWorn>())) continue;
                if (!consider(entry->object,extra)) return {};
            }
        }
    }
    const auto match=lookup.finish(q);
    if (!match.owner || match.uid || (q.type&Query::kTypeRank)) return match;
    return create ? identity(*ref,q.form,q.extraData,true) : Identity{};
}

// SKEE consumers can retain the rank in the item's extra data. Publish
// it only after the UID and corresponding store entry exist. Never claim
// a different nonzero rank on an object owned by another subsystem.
void linkRank(Ref* owner,const Query& query,Identity id,ID rank)
{
    const bool self=(query.type&Query::kTypeSelf)!=0;
    auto* list=self ? &owner->extraList : query.extraData;
    auto* base=self ? owner->GetBaseObject() : query.form;
    if (!list || !base || base->GetFormID()!=id.base || !rank || rank>=static_cast<ID>(INT32_MAX)) return;
    auto* uid=list->GetByType<RE::ExtraUniqueID>();
    if (!uid || uid->baseID!=id.owner || uid->uniqueID!=id.uid) return;
    auto* tag=list->GetByType<RE::ExtraRank>();
    if (tag && tag->rank!=0) return;
    if (tag) tag->rank=static_cast<std::int32_t>(rank);
    else list->Add(new RE::ExtraRank(static_cast<std::int32_t>(rank)));
    owner->AddChange(self ? Ref::ChangeFlags::kItemExtraData : Ref::ChangeFlags::kInventory);
}

template<class T>
T* extra(Shape& shape,const char* name)
{
    auto* data = shape.GetExtraData(name);
    return data ? netimmerse_cast<T*>(data) : nullptr;
}

interop::TintSources masks(Shape& shape,const char* model)
{
    interop::TintSources result;
    auto* paths = extra<RE::NiStringsExtraData>(shape,"MASKT");
    if (paths && paths->value && paths->size <= 128) {
        auto* colors = extra<RE::NiIntegersExtraData>(shape,"MASKC");
        auto* alphas = extra<RE::NiFloatsExtraData>(shape,"MASKA");
        for (unsigned i = 0; i < paths->size; ++i) {
            const auto* path = paths->value[i];
            std::optional<ID> color;
            std::optional<float> alpha;
            if (colors && colors->value && i < colors->size) color = colors->value[i];
            if (alphas && alphas->value && i < alphas->size) alpha = alphas->value[i];
            auto layer = embedded(static_cast<int>(i),path ? path : "",color,alpha);
            if (layer) result.embedded.emplace(std::pair{0,layer->index},std::move(*layer));
        }
    }
    if (model && *model) {
        {
            std::scoped_lock lock(definitionMutex);
            if (!definitions.contains(model)) return result;
        }
        // Match each path to its shader role. The numeric texture-set
        // index can differ from the destination for a particular material.
        TexturePaths channels;
        if (auto* light=visuals::shader::lighting(&shape)) {
            auto& material=*static_cast<RE::BSLightingShaderMaterialBase*>(light->material);
            for (int i=0;i<8;++i) channels[i]=texturePath(material,i);
        }
        std::scoped_lock lock(definitionMutex);
        result.xml=definitions.matchTextures(model,shape.name.c_str(),channels);
    }
    return result;
}

void resolveColors(RE::Actor& actor, const AppearanceData& look, Masks& masks)
{
    auto* npc = actor.GetActorBase();
    if (!npc) return;
    const auto& skin = npc->bodyTintColor;
    const auto skinColor = (ID(skin.red)<<16) | (ID(skin.green)<<8) | skin.blue;
    const auto hair=hairColor(actor,look).value_or(0xffffff);
    for (auto& [key,m] : masks) {
        if (m.source == ColorSource::fixed) continue;
        m.argb = (m.argb & 0xff000000) | (m.source == ColorSource::hair ? hair : skinColor);
    }
}

using EquipmentParts=dyes::EquippedParts<RE::TESBoundObject,RE::NiAVObject,RE::ExtraDataList>;

EquipmentParts equipped(RE::Actor& actor,RE::FormID base)
{
    EquipmentParts parts;
    const bool female=subject(actor).female;
    for (bool first : {false,true}) {
        EquipmentView biped(actor,first);
        if (!biped) continue;
        for (const auto& part:biped->objects) {
            if (!part.item || !biped.usable(part) ||
                (base && part.item->GetFormID()!=base)) continue;
            auto* armor=part.item->As<RE::TESObjectARMO>();
            RE::TESBoundObject* item=armor;
            if (!item) item=part.item->As<RE::TESObjectWEAP>();
            if (!item) continue;
            const auto* path=part.part ? part.part->GetModel() : nullptr;
            if (armor && (!path || !*path)) path=tintModel(armor,part.addon,first,female);
            parts.add(item,part.partClone.get(),path,
                      biped.tree().third,biped.tree().hands,first,biped->root,
                      [&](auto* object){return localObject(&actor,object);});
        }
    }
    return parts;
}

void identify(RE::Actor& actor,Worn& item,bool worn)
{
    auto* extra=item.extra;
    if (!extra) return;
    if (worn) {
        auto* armor=item.base->As<RE::TESObjectARMO>();
        item.query.SetSlotMask(armor ? armor->GetSlotMask().underlying() : 0,
            !armor && !extra->HasType<RE::ExtraWornLeft>() ? Query::kHandSlot_Right : Query::kHandSlot_Left);
    }
    auto id=identity(actor,item.base,extra,false);
    const auto legacy=extraRank(*extra);
    if (!id.owner) id={actor.GetFormID(),item.base->GetFormID(),0};
    if (id.uid) item.query.SetUniqueID(id.uid,id.owner);
    if (auto rank=store().inventoryRank(id,legacy)) item.query.SetRankID(rank);
}

void addSurfaces(RE::Actor& actor,Worn& item,const AppearanceData& look,bool forMenu,
                 const EquipmentParts::Branches& branches)
{
    std::set<Shape*> plain;
    const auto state=forMenu ? std::optional<dyes::Layers>{} : item.storedLayers(actor.GetFormID());
    for (const auto& [root,path]:branches) {
        RE::BSVisit::TraverseScenegraphGeometries(root,[&](Shape* shape) {
            constexpr auto next = RE::BSVisit::BSVisitControl::kContinue;
            if (!shape || !attachments::descendsFrom<RE::NiAVObject>(root,shape) ||
                !localObject(&actor,shape)) return next;
            auto* light = visuals::shader::lighting(shape);
            if (!light || visuals::layers::marked(shape)) return next;
            auto layers = masks(*shape,path).finalLayers();
            if (layers.empty()) {
                using Feature = RE::BSShaderMaterial::Feature;
                if ((forMenu || state) && item.base->As<RE::TESObjectARMO>() && !visuals::shader::skin(*shape) &&
                    light->material->GetFeature() != Feature::kHairTint && light->material->GetFeature() != Feature::kEye &&
                    static_cast<RE::BSLightingShaderMaterialBase*>(light->material)->diffuseTexture) plain.insert(shape);
                return next;
            }
            resolveColors(actor,look,layers);
            if (forMenu && !item.surfaces.contains(shape)) item.palette.append(layers);
            item.surfaces.emplace(shape,std::move(layers));
            return next;
        });
    }
    // An unmasked garment gets a single optional full-surface overlay.
    // Neutral gray is the picker default. Reset removes the private texture.
    if (item.surfaces.empty() && (forMenu || (state && state->contains({0,0})))) {
        Mask tint;
        tint.argb = 0xff808080;
        tint.type = 2;
        for (auto* shape : plain) item.surfaces[shape][{0,0}] = tint;
        if (forMenu && !plain.empty()) item.palette.append(item.surfaces.begin()->second);
    }
    for (auto& [mesh,layers] : item.surfaces) {
        if (state) merge(layers,*state);
    }
}

}  // namespace

std::optional<std::uint32_t> hairColor(RE::Actor& actor,const AppearanceData& look)
{
    if (look.hair) return *look.hair & 0xffffff;
    auto* npc=actor.GetActorBase();
    if (!npc) return {};
    const RE::BGSColorForm* form{};
    // A malformed parent chain must never trap an equipment update.
    auto* parent=npc;
    for (unsigned depth=0;parent && depth<64 && !form;++depth) {
        if (parent->headRelatedData) form=parent->headRelatedData->hairColor;
        if (parent==parent->faceNPC) break;
        parent=parent->faceNPC;
    }
    if (!form) {
        auto* race=actor.GetRace();
        if (!race) race=npc->GetRace();
        auto* data=race ? race->faceRelatedData[npc->GetSex()==RE::SEXES::kFemale ? 1 : 0] : nullptr;
        if (data) form=data->defaultHairColor;
    }
    if (!form) return {};
    const auto channel=[](std::uint32_t value) {return std::min(255U,2*value);};
    const auto& color=form->color;
    return (channel(color.red)<<16)|(channel(color.green)<<8)|channel(color.blue);
}

dyes::Masks templates(std::string_view model)
{
    std::scoped_lock lock(definitionMutex);
    return definitions.channels(model);
}

interop::TintSources geometrySources(RE::BSGeometry& shape,const char* model) {return masks(shape,model);}
dyes::Masks geometryMasks(RE::BSGeometry& shape,const char* model) {return masks(shape,model).finalLayers();}
void resolveTints(RE::Actor& actor,const AppearanceData& look,dyes::Masks& layers)
{
    resolveColors(actor,look,layers);
}

namespace {
void transferred(dyes::Identity old,RE::FormID owner)
{
    if (owner) requestRefresh(owner);
    if (owner!=old.owner) requestRefresh(old.owner);
    if (owner || !old.uid) return;
    // Notify subscribers exactly once after a confirmed removal. No
    // inventory lock or borrowed event survives the game task.
    postGame([old,world=stateGeneration()] {
        if (world!=stateGeneration() || store().find(old,false)) return;
        auto* source=SKSE::GetModCallbackEventSource();
        auto* form=RE::TESForm::LookupByID(old.base);
        if (!source || !form || form->IsDeleted()) return;
        const SKSE::ModCallbackEvent event{"NiOverride_Internal_EraseUID","",static_cast<float>(old.uid),form};
        source->SendEvent(&event);
    });
}

class Equipment final : public interop::ItemInterface {
public:
    Equipment():ItemInterface(store(),transferred) {}
    void Revert() override
    {
        const auto affected=store().owners();
        ItemInterface::Revert();
        for (auto id:affected) visuals::queueMaterials(id);
    }
    void OnAttach(Ref* owner,RE::TESObjectARMO* armor,RE::TESObjectARMA* part,RE::NiAVObject* geometry,
        bool,RE::NiNode*,RE::NiNode*) override
    {
        // Re-resolve the worn instance on the next game tick. A queued
        // attachment may have been replaced or traded before it executes.
        if (owner && armor && part && geometry && owner->IsActor())
            visuals::queueMaterials(owner);
    }
};
}  // namespace

dyes::Store& store()
{
    static dyes::Store data({resolve,[](RE::FormID id) {return RE::TESForm::LookupByID(id);},linkRank});
    return data;
}

interop::ItemInterface& nativeItems()
{
    static Equipment service;
    return service;
}

bool interested(RE::FormID actor)
{
    return actor == 0x14 || store().tracks(actor);
}

void initialize()
{
    Catalog current;
    std::vector<std::string> paths;
    try { paths=tintFiles(gameRoot() / "Data"); }
    catch (const std::exception& ex) {
        SKSE::log::warn("Kept previous TintData definitions after discovery failed: {}",ex.what());
        return;
    }
    for (const auto& path : paths) {
        try {
            if (auto bytes = resource(path,8*1024*1024)) current.read(*bytes);
            else SKSE::log::warn("Could not read tint definition {}",path);
        } catch (const std::exception& ex) {
            SKSE::log::warn("Skipped {}: {}",path,ex.what());
        }
    }
    SKSE::log::info("Dye definitions for {} equipment models",current.size());
    {
        std::scoped_lock lock(definitionMutex);
        definitions = std::move(current);
    }
    resetTemplates();
}

std::optional<dyes::Layers> Worn::storedLayers(RE::FormID actor) const
{
    if (!query.rankId || !extra || !base || !actor) return {};
    auto id=selection().item;
    // A transfer can retain the rank while changing owner and UID. Read
    // only a verified identity under the same lock as the layer copy.
    if (!id.owner) id.owner=actor;
    return store().inventoryLayers(id,query.rankId);
}

std::vector<Worn> inventory(RE::Actor& actor,const AppearanceData& look,bool forMenu,RE::FormID base)
{
    std::vector<Worn> list;
    auto* changes=actor.GetInventoryChanges(true);
    if (forMenu && (!changes || !changes->entryList)) return list;
    auto parts=equipped(actor,base);
    if (!forMenu && parts.groups().empty()) return list;
    std::map<RE::FormID,dyes::Palette> palettes;
    if (changes && changes->entryList) for (auto* entry:*changes->entryList) {
        if (!entry || !entry->object || !entry->extraLists || entry->object->IsDeleted()) continue;
        if (base && entry->object->GetFormID()!=base) continue;
        auto* armor=entry->object->As<RE::TESObjectARMO>();
        if (!armor && !entry->object->As<RE::TESObjectWEAP>()) continue;
        for (auto* extra:*entry->extraLists) {
            if (!extra) continue;
            const bool worn=extra->GetWorn();
            if (!forMenu) {
                if (worn) parts.worn(entry->object,extra);
                continue;
            }
            if (!worn && (!armor || entry->countDelta<=0)) continue;
            if (list.size()>=2048) return list;
            Worn item;
            item.base=entry->object;
            item.extra=extra;
            identify(actor,item,worn);
            if (!item.query.type) continue;
            if (worn) {
                if (const auto* roots=parts.branches(item.base)) addSurfaces(actor,item,look,true,*roots);
            }
            if (armor && item.palette.colors.empty()) {
                auto [it,fresh]=palettes.try_emplace(armor->GetFormID());
                if (fresh) it->second=armorPalette(actor,*armor);
                item.palette=it->second;
            }
            if (!item.palette.colors.empty()) list.push_back(std::move(item));
        }
    }
    if (forMenu) return list;
    // Armor may already be attached before inventory changes exist. Use
    // only template/embedded colors when there is no unique worn instance.
    // Such a fallback cannot allocate an ID, dye plain gear or enter the picker.
    for (const auto& [form,group]:parts.groups()) {
        if (group.branches.empty() || (!group.unique && !form->As<RE::TESObjectARMO>())) continue;
        Worn item;
        item.base=form;
        item.extra=group.unique;
        identify(actor,item,true);
        addSurfaces(actor,item,look,false,group.branches);
        if (!item.surfaces.empty()) list.push_back(std::move(item));
    }
    return list;
}

Plan collect(RE::Actor& actor, const AppearanceData& look)
{
    Plan result;
    for (auto& item : inventory(actor,look,false)) {
        for (auto& [mesh,layers] : item.surfaces) {
            std::erase_if(layers,[](const auto& row) {return !(row.second.argb >> 24);});
            if (!layers.empty()) result.emplace(mesh,std::move(layers));
        }
    }
    return result;
}

}  // namespace orm::plugin::items
