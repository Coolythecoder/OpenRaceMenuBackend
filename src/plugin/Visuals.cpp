#include "StateQueries.h"
#include "GameQueue.h"
#include "Visuals.h"
#include "EquipmentView.h"
#include "VisualOwners.h"
#include "OverlayScene.h"
#include "Configuration.h"
#include "Items.h"
#include "NativeTints.h"
#include "FaceRuntime.h"
#include "Resources.h"
#include "body/Body.h"
#include "orm/Preset.h"
#include "orm/OverrideTargets.h"
#include "orm/GameTask.h"
#include "orm/Text.h"
#include "orm/TintAPI.h"
#include "orm/AttachmentRig.h"

#include <mutex>
#include <set>

namespace orm::plugin::visuals {
namespace {

using Object = RE::NiAVObject;
using ObjectPtr = RE::NiPointer<Object>;
using Mesh = RE::NiPointer<Shape>;
struct Change {
    Mesh shape;
    RE::NiPointer<RE::BSShaderProperty> original, replacement;
    Properties values;
    dyes::Masks dyes;
    std::uint32_t rendered{};
    items::TintImages images{};
    std::uint64_t tintRevision{};
    bool tangentSpace{};
    bool reloadTint{};
};
using Scene=std::map<Shape*,Change>;
std::recursive_mutex mutex;
// Release under engine ownership on unload/revert, never from CRT teardown.
auto& scenes = *new std::map<RE::FormID,SceneOwners::Group<Scene>>;
std::map<Subject,SceneOwners::Group<Temporary>> temporary;
std::atomic<std::uint64_t> epoch{};
SceneJobs scheduled;

bool female(Ref ref)
{
    auto* actor = ref ? ref->As<RE::Actor>() : nullptr;
    return actor && subject(*actor).female;
}

void visit(Object* root, const std::string& name, const std::function<void(Shape*)>& callback,
    bool includeLayers = true,bool* found=nullptr)
{
    if (!root) return;
    if (!name.empty()) root = root->GetObjectByName(RE::BSFixedString(name));
    if (!root) return;
    if (found) {*found=true;return;}
    RE::BSVisit::TraverseScenegraphGeometries(root,[&](Shape* shape) {
        if (shape && (includeLayers || !layers::marked(shape))) callback(shape);
        return RE::BSVisit::BSVisitControl::kContinue;
    });
}

// Visit once per armor addon or weapon branch. A live property query
// resolves its own exact name. Stored registrations can still apply to a
// branch of geometry and skin properties still select the eligible surfaces.
void forBranches(Ref ref,const Target& t,const std::function<void(Object*)>& callback,
    SkinQuery skinQuery=SkinQuery::worn)
{
    if (t.kind==Kind::node) {
        if (auto* root=ref->Get3D(t.first)) callback(root);
        return;
    }
    auto* actor=ref->As<RE::Actor>();
    auto* item=!t.item.empty() ? assetForm(t.item) : nullptr;
    auto* addon=!t.addon.empty() ? assetForm(t.addon) : nullptr;
    std::set<Object*> visited;
    if (t.kind==Kind::weapon && item) {
        auto* weapon=item->As<RE::TESObjectWEAP>();
        auto* root=ref->Get3D(t.first);
        if (weapon && root) {
            char key[260]{};
            weapon->GetNodeName(key);
            key[sizeof(key)-1]=0;
            if (*key) if (auto* object=root->GetObjectByName(key);localObject(ref,object)) {
                visited.insert(object);
                callback(object);
            }
        }
    }
    if (!actor) return;
    EquipmentView biped(*actor,t.first);
    if (!biped) return;
    Armor selected{};
    if (t.kind==Kind::skin && skinQuery!=SkinQuery::worn) {
        selected=currentSkin(*actor,t.mask);
        if (!selected) return;
    }
    for (const auto& part:biped->objects) {
        auto* root=part.partClone.get();
        if (!part.item || !biped.accepts(part)) continue;
        if (t.kind==Kind::skin) {
            auto* armor=part.item->As<RE::TESObjectARMO>();
            if (!armor || !part.addon || !skinBranch(skinQuery,armor==selected,armor->GetSlotMask().underlying(),
                part.addon->GetSlotMask().underlying(),t.mask)) continue;
        } else if (part.item!=item || (t.kind==Kind::armor && (!addon || part.addon!=addon))) continue;
        if (visited.insert(root).second) callback(root);
    }
}

void forTarget(Ref ref,const Target& t,const std::function<void(Shape*)>& callback,bool* found=nullptr)
{
    forBranches(ref,t,[&](Object* root) {
        if (found && *found) return;
        visit(root,t.node,[&](Shape* shape) {
            if (t.kind!=Kind::skin || shader::skin(*shape)) callback(shape);
        },t.kind==Kind::node,found);
    });
}

void restore(Change& change)
{
    if (!change.shape || !change.original) return;
    auto& current = change.shape->GetGeometryRuntimeData().shaderProperty;
    if (current.get() == change.replacement.get()) {
        current = change.original;
        shader::setup(*change.shape);
    }
}


bool replace(Scene& scene, Shape* shape, const Properties& values, const dyes::Masks& masksToApply = {},
             std::optional<bool> tangent = {},std::uint32_t* published=nullptr)
{
    if (published) *published=0;
    auto* light=shape ? shape->GetGeometryRuntimeData().shaderProperty.get() : nullptr;
    if (!light || !light->material) return false;
    // Allocate the node before engine setup. If setup rejects the layout,
    // keep the previous entry intact and discard a new one without publishing it.
    Scene pending;
    const auto prior=scene.find(shape);
    auto& row=prior==scene.end() ? pending[shape] : prior->second;
    bool corrected = tangent.value_or(row.replacement.get()==light && row.tangentSpace);
    // A private NiOverride TXST can use a different normal space from both
    // the race and the NPC skin. Read the original flags, never our last clone.
    if (const auto* prop=get(values,6); prop && body::options().tangentCorrection) {
        auto* source=row.replacement.get()==light ? row.original.get() : light;
        if (source && source->material &&
            source->material->GetFeature()==RE::BSShaderMaterial::Feature::kFaceGenRGBTint) {
            const auto* id=std::get_if<std::string>(&prop->data);
            auto* form=id ? assetForm(*id) : nullptr;
            auto* set=form && !form->IsDeleted() ? form->As<RE::BGSTextureSet>() : nullptr;
            if (set) corrected=source->flags.any(RE::BSShaderProperty::EShaderPropertyFlag::kModelSpaceNormals) &&
                !set->flags.any(RE::BGSTextureSet::Flag::kHasModelSpaceNormalMap);
        }
    }
    if (values.empty() && masksToApply.empty() && !corrected) {
        restore(row);
        scene.erase(shape);
        return true;
    }
    const auto revision=items::tintRevision();
    const bool own=row.replacement.get()==light;
    const bool compatible=own && row.values==values && row.tangentSpace==corrected && row.tintRevision==revision;
    items::PreviousTints previous;
    if (compatible && row.rendered) {
        previous={shader::lighting(shape),&row.images,row.rendered,interop::matchingSlots(row.dyes,masksToApply)};
        // A different mod can replace an image on the same property.
        // Do not reuse such an image as output from a prior dye request.
        if (previous.property && previous.property->material) {
            auto& material=*static_cast<RE::BSLightingShaderMaterialBase*>(previous.property->material);
            for (unsigned i=0;i<row.images.size();++i)
                if ((previous.rendered&(1U<<i)) && (!row.images[i] ||
                    items::textureFor(material,i).get()!=row.images[i].get())) previous.rendered&=~(1U<<i);
        } else previous.rendered=0;
    }
    if (own && !row.reloadTint && row.values==values && row.dyes==masksToApply && row.tangentSpace==corrected &&
        (masksToApply.empty() || (compatible && previous.rendered==interop::updateSlots(masksToApply,3)))) {
        if (published) *published=previous.rendered;
        return true;
    }
    // Hold the old private property until the new material owns every
    // retained image. Composite from the untouched donor on every change.
    Change next;
    next.shape.reset(shape);
    next.original.reset(own ? row.original.get() : light);
    next.tangentSpace=corrected;
    next.values=values;
    next.dyes=masksToApply;
    next.tintRevision=revision;
    if (!next.original || !shader::replace(*shape,*next.original,values,false,corrected)) return false;
    next.replacement=shape->GetGeometryRuntimeData().shaderProperty;
    try {
        if (auto* replacement=shader::lighting(shape);replacement && !masksToApply.empty()) {
            const auto slots=items::renderSlots(*replacement,masksToApply,previous);
            next.rendered=slots.active();
            if (slots.retained)
                next.dyes=interop::updateLayers(masksToApply,row.dyes,slots.retained);
            if (next.rendered) {
                auto& material=*static_cast<RE::BSLightingShaderMaterialBase*>(replacement->material);
                for (unsigned i=0;i<next.images.size();++i)
                    if (next.rendered&(1U<<i)) next.images[i]=items::textureFor(material,i);
                shader::setup(*shape);
            }
            if (published) *published=slots.ready;
        }
    } catch (...) {
        auto& current=shape->GetGeometryRuntimeData().shaderProperty;
        if (current.get()==next.replacement.get()) {
            current=own ? row.replacement : next.original;
            shader::setup(*shape);
        }
        throw;
    }
    row=std::move(next);
    scene.merge(pending);
    return true;
}


using Requests = std::map<Shape*,Properties>;
bool skinSurface(Shape* shape)
{
    auto* light=shader::lighting(shape);
    return light && light->material->GetFeature()==RE::BSShaderMaterial::Feature::kFaceGenRGBTint;
}

void collect(Ref ref,const Target& address,const Properties& props,Requests& result,bool live=false)
{
    const auto add=[&](Shape* mesh) {
        if (!mesh || layers::marked(mesh) || !localObject(ref,mesh)) return;
        for (const auto& p:props) if (p.key<=24) put(result[mesh],p);
    };
    forBranches(ref,address,[&](Object* root) {
        if (address.kind==Kind::skin) {
            visit(root,{},[&](Shape* mesh){if (skinSurface(mesh)) add(mesh);},false);
        } else add(directShape(root,address.node));
    },live ? SkinQuery::live : SkinQuery::stored);
}

std::vector<Shape*> branchShapes(Ref ref,Object* root)
{
    std::vector<Shape*> shapes;
    visit(root,{},[&](Shape* shape) {
        if (attachments::descendsFrom<Object>(root,shape) && localObject(ref,shape))
            shapes.push_back(shape);
    },false);
    return shapes;
}

// A biped update supplies a model branch, not one object per registration.
// Traverse it once so all repeated names get their properties and an empty
// name targets a single-shape model without coloring an entire multimesh.
void collectGear(Ref ref,const AppearanceData& data,Kind kind,Requests& changes)
{
    std::map<Target,NodeProperties> rows;
    visitStored(data,kind,ref->IsPlayerRef(),[&](Target t,const Properties& props) {
        const auto name=lower(t.node);
        t.node.clear();
        rows[std::move(t)][name]=props;
    });
    for (const auto& [target,names]:rows)
        forBranches(ref,target,[&](Object* root) {
            const auto shapes=branchShapes(ref,root);
            applyShapes(kind,shapes,names,[&](Shape* shape,const Properties& props) {
                for (const auto& p:props) if (p.key<=24) put(changes[shape],p);
            },true);
        });
}

std::set<Shape*> surfaces(RE::Actor& actor, unsigned region)
{
    std::set<Shape*> result;
    if (region == 3) {
        for (auto& mesh : headMeshes(actor)) {
            if (mesh.part->type == RE::BGSHeadPart::HeadPartType::kFace) result.insert(mesh.shape.get());
        }
    } else if (region < masks.size()) {
        for (bool first : {false,true}) {
            if (first && !actor.IsPlayerRef()) break;
            forTarget(&actor, skin(first,masks[region]), [&](Shape* shape) { result.insert(shape); });
        }
    }
    return result;
}

// Skin textures selected by the NPC or race can be tangent-space even when an armor
// mesh requests model-space normals. Change only our private lighting clone.
std::set<Shape*> tangentCorrections(RE::Actor& actor)
{
    std::set<Shape*> targets;
    auto* npc=actor.GetActorBase();
    auto* race=actor.GetRace();
    if (!race && npc) race=npc->GetRace();
    if (!race || race->IsDeleted() || !npc || npc->IsDeleted() || npc->GetSex()>=RE::SEXES::kTotal) return targets;
    auto* skinArmor=baseSkin(npc->skin,race->skin);
    if (!skinArmor) return targets;
    const auto female=npc->GetSex()==RE::SEXES::kFemale;
    std::set<Object*> visited;
    for (bool first : {false,true}) {
        if (first && !actor.IsPlayerRef()) break;
        EquipmentView biped(actor,first);
        if (!biped) continue;
        for (const auto& part:biped->objects) {
            auto* root=part.partClone.get();
            if (!part.item || !part.item->Is(RE::FormType::Armor) || !part.addon ||
                !biped.accepts(part) || !visited.insert(root).second) continue;
            RE::BGSTextureSet* textures{};
            const auto mask=part.addon->GetSlotMask().underlying();
            for (auto* addon:skinArmor->armorAddons) {
                if (addon && !addon->IsDeleted() && (mask & addon->GetSlotMask().underlying()) && addon->IsValidRace(race)) {
                    textures=addon->skinTextures[female ? 1 : 0];
                    break;
                }
            }
            if (!textures || textures->IsDeleted() ||
                textures->flags.any(RE::BGSTextureSet::Flag::kHasModelSpaceNormalMap)) continue;
            visit(root,{},[&](Shape* shape) {
                auto* light=shader::lighting(shape);
                if (!light) return;
                // Re-evaluate the source flag, including after a prior correction.
                auto scene=scenes.find(actor.GetFormID());
                if (scene!=scenes.end()) {
                    auto row=scene->second.value.find(shape);
                    if (row!=scene->second.value.end() && row->second.replacement.get()==light)
                        light=netimmerse_cast<RE::BSLightingShaderProperty*>(row->second.original.get());
                }
                if (light && light->material &&
                    light->flags.any(RE::BSShaderProperty::EShaderPropertyFlag::kModelSpaceNormals) &&
                    light->material->GetFeature()==RE::BSShaderMaterial::Feature::kFaceGenRGBTint)
                    targets.insert(shape);
            },false);
        }
    }
    return targets;
}

void hairColors(RE::Actor& actor,const AppearanceData& look,Requests& changes)
{
    if (!config().tintHair || !config().hairSlot) return;
    auto rgb=items::hairColor(actor,look);
    if (!rgb) return;
    std::set<Object*> seen;
    for (bool first : {false,true}) {
        if (first && !actor.IsPlayerRef()) break;
        EquipmentView biped(actor,first);
        if (!biped) continue;
        for (const auto& part:biped->objects) {
            auto* armor=part.item ? part.item->As<RE::TESObjectARMO>() : nullptr;
            auto* root=part.partClone.get();
            if (!armor || !part.addon || !biped.accepts(part) || !(armor->GetSlotMask().underlying() &
                part.addon->GetSlotMask().underlying() & config().hairSlot) || !seen.insert(root).second) continue;
            visit(root,{},[&](Shape* shape) {
                auto* light=shader::lighting(shape);
                if (light && light->material && light->material->GetFeature()==RE::BSShaderMaterial::Feature::kHairTint)
                    put(changes[shape],integer(7,static_cast<std::int32_t>(*rgb)));
            },false);
        }
    }
}

struct Regions {
    bool armor{true}, face{true}, attachment{};
};

void refreshVisuals(Ref ref, const AppearanceData& data,Regions regionsToUpdate={})
{
    const auto id = ref->GetFormID();
    if (!id) return;
    auto* actor = ref->As<RE::Actor>();
    const Subject key{id,female(ref)};
    NodeViews inputs;
    const auto plans = regionsToUpdate.armor && actor ? items::collect(*actor,data) : items::Plan{};
    {
        std::scoped_lock guard(mutex);
        auto extra = temporary.find(key);
        if (actor) inputs=nodeViews(data,extra==temporary.end() ? nullptr : &extra->second.value,actor->IsPlayerRef());
        const auto corrected = regionsToUpdate.armor && actor && body::options().tangentCorrection ?
            tangentCorrections(*actor) : std::set<Shape*>{};
        Requests changes;
        if (actor && regionsToUpdate.armor) hairColors(*actor,data,changes);
        if (actor && !data.faceTextures.empty()) {
            for (auto* shape : surfaces(*actor,3)) {
                for (const auto& [index,path] : data.faceTextures) {
                    if (!path.empty() && index < 9) put(changes[shape],string(9,path,static_cast<std::int16_t>(index)));
                }
            }
        }
        for (auto group:{Kind::skin,Kind::armor,Kind::weapon,Kind::node}) {
            if (group==Kind::armor || group==Kind::weapon) collectGear(ref,data,group,changes);
            else visitStored(data,group,ref->IsPlayerRef(),[&](const Target& t,const Properties& props) {
                if (t.kind!=Kind::node || !overlay(t.node)) collect(ref,t,props,changes);
            });
        }
        if (extra != temporary.end()) {
            for (const auto& [address,props] : extra->second.value) {
                if (address.kind==Kind::node) {
                    if (overlay(address.node)) continue;
                }
                collect(ref,address,props,changes,true);
            }
        }
        for (const auto& [shape,plan] : plans) changes.try_emplace(shape);
        for (auto* shape:corrected) changes.try_emplace(shape);
        if (regionsToUpdate.armor && (!changes.empty() || scenes.contains(id))) {
            // A borrowed head or equipment mesh may have changed owners
            // since gathering its dyes, hair, normals or texture inputs.
            std::erase_if(changes,[&](const auto& request) {
                return !localObject(ref,request.first);
            });
            SceneOwners::Edit edit(scenes,id,owners(),id);
            auto& scene=edit.rows();
            for (auto& [shape, row] : scene) if (!changes.contains(shape)) restore(row);
            std::erase_if(scene,[&](const auto& item) { return !changes.contains(item.first); });
            for (const auto& [mesh,props] : changes) {
                if (auto it = plans.find(mesh); it != plans.end()) replace(scene,mesh,props,it->second,corrected.contains(mesh));
                else replace(scene,mesh,props,{},corrected.contains(mesh));
            }
        }
    }
    if (actor) {
        const bool enabled=visible(data,ref->IsPlayerRef(),settings().playerOnly,regionsToUpdate.attachment);
        layers::sync(*actor,inputs,enabled,regionsToUpdate.armor,regionsToUpdate.face);
    }
}

}  // namespace

Armor currentSkin(RE::Actor& actor,std::uint32_t mask)
{
    auto* base=actor.GetActorBase();
    if (base && base->IsDeleted()) base=nullptr;
    auto* race=actor.GetRace();
    if (!race && base) race=base->GetRace();
    if (race && race->IsDeleted()) race=nullptr;
    auto* changes=actor.GetInventoryChanges(true);
    static constexpr std::array<RE::InventoryEntryData*,0> none{};
    auto* npcSkin=base ? base->skin : nullptr;
    auto* raceSkin=race ? race->skin : nullptr;
    auto* selected=changes && changes->entryList ? skinForRead(mask,*changes->entryList,npcSkin,raceSkin)
        : skinForRead(mask,none,npcSkin,raceSkin);
    return selected && !selected->IsDeleted() ? selected : nullptr;
}

std::string identifier(const RE::TESForm* form)
{
    if (!form) return {};
    const auto* file = form->GetFile(0);
    if (file && !file->GetFilename().empty() && !form->IsDynamicForm()) {
        const auto local = form->GetFormID() & (file->IsLight() ? 0xfffU : 0xffffffU);
        return formIdentifier(file->GetFilename(),local);
    }
    auto* editor = form->GetFormEditorID();
    return editor ? editor : "";
}

Target node(const char* name, bool first) {return {Kind::node,{},{},name ? name : "",0,first};}
Target skin(bool first,std::uint32_t mask) {return {Kind::skin,{},{},{},mask,first};}
Target armor(Armor item, Addon part, const char* name, bool first)
{
    return {Kind::armor,identifier(item),identifier(part),name ? name : "",0,first};
}
Target weapon(Weapon item, const char* name, bool first)
{
    return {Kind::weapon,identifier(item),{},name ? name : "",0,first};
}

void apply(RE::Actor& actor, const AppearanceData& data) { refreshVisuals(&actor,data); }

PaintReport restorePlayerPaint(RE::Actor& actor,const AppearanceData& data,bool closing)
{
    NodeViews inputs;
    {
        std::scoped_lock guard(mutex);
        const auto extra=temporary.find(subject(actor));
        inputs=nodeViews(data,extra==temporary.end() ? nullptr : &extra->second.value,true);
    }
    return layers::restorePaint(actor,inputs,closing);
}

void onEquipment(RE::Actor& actor,const AppearanceData& data)
{
    const auto& cfg=settings();
    const bool updateFace=config().hooks.faceOverlays && cfg.enabled && cfg.face;
    Regions now{cfg.immediateArmor,updateFace && cfg.immediateFace,true};
    Regions later{!cfg.immediateArmor,updateFace && !cfg.immediateFace,true};
    if (now.armor || now.face) refreshVisuals(&actor,data,now);
    if (!later.armor && !later.face) return;
    if (!later.armor && !actor.IsPlayerRef() && cfg.playerOnly && !data.overlays) return;
    postGame([expected=epoch.load(),handle=actor.GetHandle(),later] {
        if (epoch!=expected) return;
        if (auto target=handle.get(); target && target->Is3DLoaded()) {
            try {refreshVisuals(target.get(),actorLook(*target),later);}
            catch (const std::exception& e) {SKSE::log::warn("Deferred equipment materials: {}",e.what());}
        }
    });
}

std::uint32_t tint(RE::FormID id,Shape& shape,const dyes::Masks& layers,std::uint32_t slots)
{
    if (!id || !slots || layers.empty() || !shader::lighting(&shape)) return 0;
    if (!attachments::boundedParents<Object>(&shape)) return 0;
    if (auto* owner=shape.GetUserData();owner && owner->IsActor() && id!=owner->GetFormID()) return 0;
    std::scoped_lock lock(mutex);
    SceneOwners::Edit edit(scenes,id,owners(),id);
    auto& scene=edit.rows();
    const auto it=scene.find(&shape);
    auto* row=it==scene.end() ? nullptr : &it->second;
    const bool own=row && row->replacement.get()==shape.GetGeometryRuntimeData().shaderProperty.get();
    const auto current=own ? row->values : Properties{};
    // A skin-only or hair-only update must retain previously rendered
    // channels in other textures. A zero-opacity layer restores its slot.
    const auto next=own ? interop::updateLayers(row->dyes,layers,slots) : interop::updateLayers({},layers,slots);
    const auto restored=own ?
        interop::restoredSlots(row->rendered,slots,interop::updateSlots(next,3)) : 0U;
    if (next.empty() && current.empty() && (!own || !row->tangentSpace)) {
        if (row) restore(*row);
        scene.erase(&shape);
        return restored;
    }
    std::uint32_t published{};
    if (!replace(scene,&shape,current,next,own && row->tangentSpace,&published)) return 0;
    return slots & (published|restored);
}

TintImage currentTint(RE::Actor& actor,RE::BSGeometry& shape,unsigned slot)
{
    if (!isGameThread() || actor.IsDeleted() || slot>=9) return {};
    if (!localObject(&actor,&shape)) return {};
    const auto currentPart=[&](bool first) {
        auto* scene=actor.Get3D(first);
        return (localObject(&actor,scene) && attachments::descendsFrom<Object>(scene,&shape)) ||
            EquipmentView(actor,first).containsDetached(&shape);
    };
    if (!currentPart(false) && !(actor.IsPlayerRef() && currentPart(true))) return {};
    std::scoped_lock lock(mutex);
    const auto scene=scenes.find(actor.GetFormID());
    if (scene==scenes.end()) return {};
    const auto row=scene->second.value.find(&shape);
    if (row==scene->second.value.end()) return {};
    const auto& change=row->second;
    auto* light=shader::lighting(&shape);
    if (!(change.rendered&(1U<<slot)) || !change.images[slot] || !light || !light->material ||
        change.replacement.get()!=light || change.tintRevision!=items::tintRevision()) return {};
    auto& material=*static_cast<RE::BSLightingShaderMaterialBase*>(light->material);
    if (items::textureFor(material,slot).get()!=change.images[slot].get()) return {};
    return {change.images[slot],items::texturePath(material,slot)};
}

void invalidateFaceTint(RE::FormID id)
{
    // Reset3D can retain the same shape and slot values during a rebind.
    std::scoped_lock guard(mutex);
    if (const auto scene=scenes.find(id);scene!=scenes.end()) {
        for (auto& [shape,row]:scene->second.value)
            if (get(row.values,9,6)) row.reloadTint=true;
    }
}

void release(RE::FormID id)
{
    layers::release(id);
    std::scoped_lock guard(mutex);
    if (!id) {
        ++epoch;
        scheduled.cancel(0);
        if (!isGameThread()) {
            // The departing world no longer has a live renderer contract.
            // Drop the old references later without running shader setup.
            retireCollection(scenes);
            temporary.clear();
            return;
        }
    } else scheduled.cancel(id);
    for (auto& [actor,scene] : scenes) {
        if (id && actor != id) continue;
        for (auto& [mesh,edit] : scene.value) restore(edit);
    }
    std::erase_if(scenes,[&](const auto& item) {return !id || item.first == id;});
    std::erase_if(temporary,[&](const auto& item) {return !id || item.first.id == id;});
}

namespace {
void enqueueMaterials(RE::FormID id,RE::ObjectRefHandle handle,std::uint64_t world)
try {
    scheduled.submit(owners(),id,world,handle.native_handle(),postGame,[id,handle,world] {
        if (world!=stateGeneration()) return;
        try {
            auto held=handle ? handle.get() : RE::NiPointer<RE::TESObjectREFR>{};
            auto* ref=RE::TESForm::LookupByID<RE::TESObjectREFR>(id);
            if (handle && held.get()!=ref) return;
            if (ref && !ref->IsDeleted() && (ref->Get3D1(false) || (ref->IsPlayerRef() && ref->Get3D1(true))))
                refreshVisuals(ref,storedAppearance().materialsFor({id,female(ref)}));
        } catch (const std::exception& e) {
            SKSE::log::warn("Material update {:08X}: {}",id,e.what());
        }
    });
} catch (...) {SKSE::log::warn("Could not queue material update {:08X}",id);}
} // namespace

void queueMaterials(RE::FormID id)
{
    enqueueMaterials(id,{},stateGeneration());
}

void queueMaterials(Ref ref)
{
    const auto world=stateGeneration();
    if (!ref || ref->IsDeleted()) return;
    if (auto handle=ref->GetHandle()) enqueueMaterials(ref->GetFormID(),handle,world);
}

void schedule(Ref ref, bool immediate)
{
    if (!ref) return;
    const auto id = ref->GetFormID();
    if (immediate && layers::onMain()) {
        refreshVisuals(ref,storedAppearance().materialsFor({id,female(ref)}));
    } else queueMaterials(ref);
}

bool contains(Ref ref, const Target& t,bool debug)
{
    bool result=ref && t.kind==Kind::node && layers::contains(ref,t.node,t.first);
    if (ref && !result) forTarget(ref,t,{},&result);
    if (debug) SKSE::log::debug("Node search on {:08X} firstPerson={} item={} addon={} name='{}' found={}",
        ref ? ref->GetFormID() : 0U,t.first,t.item,t.addon,t.node,result);
    return result;
}

std::optional<Property> read(Ref ref, bool sex, const Target& t, Key key, Index index, bool live)
{
    if (!ref) return {};
    if (live) {
        std::optional<Property> result;
        const bool skinQuery=t.kind==Kind::skin;
        forBranches(ref,t,[&](Object* root) {
            if (skinQuery) {
                visit(root,{},[&](Shape* mesh) {
                    if (localObject(ref,mesh) && skinSurface(mesh))
                        if (auto value=shader::read(*mesh,key,index)) result=std::move(value);
                },false);
            } else if (auto value=liveProperty(root,t,key,[&](Shape& mesh) {
                return localObject(ref,&mesh) ? shader::read(mesh,key,index) : std::nullopt;
            })) result=std::move(value);
        },SkinQuery::live);
        return result;
    }
    return storedAppearance().property({ref->GetFormID(),sex},t,key,index);
}

void write(Ref ref, bool sex, const Target& t, Property value, bool persist, bool immediate)
{
    if (!ref || !ref->GetFormID()) return;
    const Subject id{ref->GetFormID(),sex};
    bool changed{};
    // Transient changes never allocate a persistent appearance or revive a removed NPC layer.
    if (persist) edit(id,[&](auto& data) {changed=record(data,t,value);});
    {
        std::scoped_lock guard(mutex);
        if (!persist) {
            SceneOwners::Edit group(temporary,id,owners(),id.id);
            changed=setTemporary(group.rows(),t,value);
        } else if (auto it=temporary.find(id);changed && it!=temporary.end()) {
            supersede(it->second.value,t,value);
            if (it->second.value.empty()) temporary.erase(it);
        }
    }
    if (changed && value.key<=24) schedule(ref,immediate);
}

void remove(Ref ref, bool sex, const Target& t, Scope scope, std::optional<Key> key, Index index)
{
    if (!ref) return;
    bool changed{};
    edit({ref->GetFormID(),sex},[&](auto& data) { changed = erase(data,t,scope,key,index); });
    if (changed) schedule(ref);
}

void clear(Ref ref, Kind kind)
{
    const auto id=ref ? std::optional<RE::FormID>(ref->GetFormID()) : std::nullopt;
    if (id && !*id) return;
    Target all{};
    all.kind = kind;
    std::set<RE::FormID> changed;
    editAll([&](Subject owner,auto& look) {
        if (erase(look,all,Scope::kind)) changed.insert(owner.id);
    },id);
    {
        std::scoped_lock guard(mutex);
        for (auto& [key,rows] : temporary) {
            if (id && *id!=key.id) continue;
            if (std::erase_if(rows.value,[&](const auto& it){return it.first.kind==kind;})) changed.insert(key.id);
        }
        std::erase_if(temporary,[](const auto& row){return row.second.value.empty();});
        for (auto& [actor,scene] : scenes) if (!id || actor==*id) changed.insert(actor);
    }
    for (auto actor : changed) requestRefresh(actor);
}

namespace {
void mergeChanges(Ref ref,Requests& changes)
{
    if (changes.empty()) return;
    std::scoped_lock guard(mutex);
    const auto id=ref->GetFormID();
    SceneOwners::Edit edit(scenes,id,owners(),id);
    auto& scene=edit.rows();
    for (auto& [mesh,props]:changes) {
        if (!localObject(ref,mesh)) continue;
        const auto old=scene.find(mesh);
        // Separate ApplyNode/Armor/Skin callbacks may target the same
        // geometry. Preserve properties and tints applied by earlier calls.
        if (old==scene.end() || old->second.replacement!=mesh->GetGeometryRuntimeData().shaderProperty) {
            replace(scene,mesh,props);
        } else {
            auto merged=old->second.values;
            auto activeDyes=old->second.dyes;
            for (const auto& property:props) put(merged,property);
            replace(scene,mesh,merged,activeDyes);
        }
    }
}

void applyStoredNow(Ref ref,Kind kind)
{
    const Subject key{ref->GetFormID(),female(ref)};
    const auto data=storedAppearance().materialsFor(key,kind);
    Requests changes;
    NodeProperties overrides;
    {
        std::scoped_lock guard(mutex);
        auto extra=temporary.find(key);
        visitStored(data,kind,ref->IsPlayerRef(),[&](const Target& t,const Properties& props) {
            if (extra!=temporary.end()) for (const auto& p:props) supersede(extra->second.value,t,p);
            if (kind==Kind::node && !t.first) overrides[lower(t.node)]=props;
            if (kind!=Kind::node || !overlay(t.node)) collect(ref,t,props,changes);
        });
        if (extra!=temporary.end() && extra->second.value.empty()) temporary.erase(extra);
    }
    mergeChanges(ref,changes);
    if (!overrides.empty()) layers::reapply(ref,overrides);
}

void applyObjectNow(Ref ref,Object* object,std::optional<bool> first,Armor item,Addon part,
                    Kind kind,std::uint32_t mask,bool deferred)
{
    if (!localObject(ref,object) || (item && item->IsDeleted()) || (part && part->IsDeleted())) return;
    // The public node and armor applicators have no camera argument.
    // Resolve either current view for those calls. The observer and skin
    // applicator supply an explicit view, which must match exactly.
    auto binding=locateBranch(*ref,first.value_or(false),object,deferred,item,part);
    if (!binding && !first.has_value() && ref->IsPlayerRef())
        binding=locateBranch(*ref,true,object,deferred,item,part);
    if (!binding) return;
    const auto data=storedAppearance().materialsFor({ref->GetFormID(),female(ref)},kind);
    NodeProperties names;
    const Properties* skinValues{};
    if (kind==Kind::node) {
        for (const auto& row:data.overrides) names[lower(row.node)]=row.values;
    } else if (kind==Kind::armor && item && part) {
        for (const auto& row:data.gear)
            if (!row.weapon && assetForm(row.item)==item && assetForm(row.addon)==part)
                names[lower(row.node)]=row.values;
    } else if (kind==Kind::skin && item && part && first.has_value() &&
        coversSkin(item->GetSlotMask().underlying(),part->GetSlotMask().underlying(),mask)) {
        for (const auto& row:data.skin)
            if (row.firstPerson==*first && row.slotMask==mask) skinValues=&row.values;
    }
    if (!skinValues && names.empty()) return;
    Requests changes;
    const auto shapes=branchShapes(ref,object);
    const auto add=[&](Shape* shape,const Properties& values) {
        for (const auto& p:values) if (p.key<=24) put(changes[shape],p);
    };
    if (skinValues) {
        for (auto* shape:shapes) if (skinSurface(shape)) add(shape,*skinValues);
    } else applyShapes(kind,shapes,names,add);
    mergeChanges(ref,changes);
    if (kind==Kind::node) layers::reapply(ref,names,object);
}

void postMaterial(std::function<void()> task)
{
    postGame([task=std::move(task)] {
        try {
            task();
        } catch (const std::exception& e) {
            SKSE::log::warn("Material task failed: {}",e.what());
        }
    });
}
} // namespace

void applyStored(Ref ref,Kind kind,bool immediate)
{
    if (!ref || !ref->GetFormID()) return;
    tasks::onReference(ref,immediate && layers::onMain(),postMaterial,
        [expected=epoch.load(),world=stateGeneration()] {return expected==epoch && world==stateGeneration();},
        [kind](Ref current) {applyStoredNow(current,kind);});
}

void applyObject(Ref ref,Object* object,std::optional<bool> first,Armor item,Addon part,bool immediate,Kind kind,std::uint32_t mask)
{
    if (!ref || !object || ref->IsDeleted()) return;
    if (immediate && layers::onMain()) {
        applyObjectNow(ref,object,first,item,part,kind,mask,false);
        return;
    }
    const ObjectPtr keep{object};
    const auto armorId=item ? item->GetFormID() : 0U;
    const auto addonId=part ? part->GetFormID() : 0U;
    tasks::onReference(ref,false,postMaterial,
        [expected=epoch.load(),world=stateGeneration()] {return expected==epoch && world==stateGeneration();},
        [keep,first,armorId,addonId,kind,mask](Ref current) {
            auto* a=armorId ? RE::TESForm::LookupByID<RE::TESObjectARMO>(armorId) : nullptr;
            auto* b=addonId ? RE::TESForm::LookupByID<RE::TESObjectARMA>(addonId) : nullptr;
            if ((!armorId || a) && (!addonId || b))
                applyObjectNow(current,keep.get(),first,a,b,kind,mask,true);
        });
}

}  // namespace orm::plugin::visuals
