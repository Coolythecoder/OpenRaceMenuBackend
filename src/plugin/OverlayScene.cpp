#include "StateQueries.h"
#include "GameQueue.h"
#include "OverlayScene.h"
#include "EquipmentView.h"
#include "NativeTints.h"
#include "VisualOwners.h"
#include "FaceRuntime.h"
#include "Resources.h"
#include "orm/Dyes.h"
#include "orm/GameTask.h"
#include "orm/MenuData.h"
#include "orm/OverlayLink.h"
#include "orm/HeadParts.h"

#include <REX/W32/KERNEL32.h>
#include <atomic>
#include <cstring>
#include <set>

namespace orm::plugin::visuals::layers {
namespace {
using Mesh=RE::NiPointer<Shape>;
using Light=RE::BSLightingShaderProperty;
using Feature=RE::BSShaderMaterial::Feature;
using PathKey=std::pair<Node*,std::string>;
using Style=std::shared_ptr<const OverlayStyle>;
using TextureSet=RE::BSTextureSet;
static_assert(std::tuple_size_v<TexturePaths> == TextureSet::Textures::kTotal);

struct Entry {
    Mesh source,mesh;
    RE::NiPointer<Light> light;
    RE::BSGraphics::TriShape* geometry{};
    Style style;
    Properties requested,live;
    TexturePaths base;
    std::string path;
    std::optional<Overlay> slot;
    bool managed{},pending{},reset{};
};
// Keep the exact source, view and parents alive while external callbacks run.
struct Origin {
    bool first;
    SceneBranch branch;
    bool operator==(const Origin&) const=default;
};
struct Pending {
    RE::NiPointer<Node> parent;
    Mesh mesh;
    std::string key;
    std::uint64_t version,world;
    Origin origin;
    Mesh source;
    RE::NiPointer<Node> sourceParent,anchorParent;
    RE::NiPointer<Object> view,part,skeleton;
};
using Entries=std::map<PathKey,Entry>;
using PendingList=std::vector<Pending>;
std::recursive_mutex lock;
auto& objects=*new std::map<RE::FormID,SceneOwners::Group<Entries>>;
std::map<std::pair<std::string,bool>,Style> templates;
std::map<std::string,bool> defaults;
std::atomic<std::uint64_t> generation{};
std::atomic<bool> hasAnimated{};
tasks::PumpGate animation;
constexpr char marker[]="ORM_Backend_Overlay";

bool local(Object* object,Ref ref)
{
    return localObject(ref,object);
}

std::optional<Origin> origin(Ref ref,Node* parent,Object* source,bool deferred)
{
    if (!local(parent,ref) || !local(source,ref)) return {};
    auto* third=ref->Get3D(false);
    auto* hands=ref->IsPlayerRef() ? ref->Get3D(true) : nullptr;
    const bool first=attachments::inView<Object>(third,hands,true,hands,parent);
    if (deferred && !first && !attachments::inView<Object>(third,hands,false,third,parent)) return {};
    auto branch=locateBranch(*ref,first,source,deferred);
    if (!branch || (branch.scene() && !local(branch.scene(),ref))) return {};
    return Origin{first,branch};
}

template<class Fn>
void dispatch(Ref ref,bool immediate,Fn fn)
{
    if (!ref || !ref->GetFormID() || ref->IsDeleted()) return;
    const auto run=[fn=std::move(fn)](Ref target) {
        try {fn(target);}
        catch (const std::exception& e) {SKSE::log::warn("Overlay operation failed: {}",e.what());}
        catch (...) {SKSE::log::warn("Overlay operation failed");}
    };
    if (immediate && onMain()) {run(ref);return;}
    auto handle=ref->GetHandle();
    postGame([handle,version=generation.load(),world=stateGeneration(),run] {
        if (version!=generation || world!=stateGeneration()) return;
        if (auto current=handle.get();current && !current->IsDeleted()) run(current.get());
    });
}

Style resolve(std::string_view file,bool spell)
{
    const auto key=std::pair{lower(file),spell};
    if (auto it=templates.find(key);it!=templates.end()) return it->second;
    std::optional<OverlayStyle> result;
    if (overlayPath(file)) {
        auto path=std::string(file);
        std::ranges::replace(path,'/','\\');
        if (!lower(path).starts_with("meshes\\")) path="meshes\\"+path;
        if (auto bytes=resource(path,8*1024*1024)) {
            result=inspectOverlay(*bytes);
            if (!result) SKSE::log::warn("Incompatible overlay template {}",path);
            else if (result->truncated) SKSE::log::warn("Stopped at unsupported overlay controller {} in {}",
                result->tracks.size(),path);
        }
    }
    Style style=std::make_shared<OverlayStyle>(result.value_or(defaultStyle(spell)));
    if (templates.size()<128) templates.emplace(key,style);
    return style;
}

std::string physical(std::string path)
{
    const auto original=dyes::textureKey(originalBlank);
    const auto fallback=blankTexture();
    if (path.empty() || dyes::textureKey(path)==original) path=fallback;
    const auto key=dyes::textureKey(path);
    if (key!=dyes::textureKey(fallback)) return path;
    auto found=defaults.find(key);
    if (found!=defaults.end()) return found->second ? path : emptyOverlay;
    const auto header=resourcePrefix("textures\\"+key,4);
    const bool usable=header && *header=="DDS ";
    if (defaults.size()<64) defaults.emplace(key,usable);
    return usable ? path : emptyOverlay;
}

TexturePaths paths(Shape& source,TextureSet* overrideSet)
{
    TexturePaths result;
    auto* light=shader::lighting(&source);
    if (!light) return result;
    auto* mat=static_cast<RE::BSLightingShaderMaterialBase*>(light->material);
    TextureSet* donor=overrideSet ? overrideSet : mat->textureSet.get();
    if (donor) for (int i=0;i<TextureSet::Textures::kTotal;++i) {
        auto* path=donor->GetTexturePath(static_cast<TextureSet::Texture>(i));
        if (path && menu::texture(path)) result[i]=path;
    }
    return result;
}

Properties installedValues(const OverlayStyle& style,const TexturePaths& donor,const Properties& requested)
{
    Properties result;
    if (!get(requested,6)) {
        put(result,string(9,physical(style.diffuse),0));
        if (!style.effect) {
            for (Index i=1;i<TextureSet::Textures::kTotal;++i) put(result,string(9,donor[i],i));
        }
    }
    for (auto p:requested) {
        if (p.key==9 && p.index==0) {
            if (auto* path=std::get_if<std::string>(&p.data)) *path=physical(*path);
        }
        put(result,std::move(p));
    }
    return result;
}

void detach(Entry& row,Node* parent,RE::FormID id)
{
    // A client can adopt or reparent the supplied mesh. Drop tracking
    // without removing it from a different actor or a different parent.
    orm::overlays::unlink(parent,row.mesh.get(),[id](Node* anchor,Shape* shape) {
        if (!attachments::boundedParents<Object>(shape)) return false;
        for (Object* object:{static_cast<Object*>(anchor),static_cast<Object*>(shape)}) {
            auto* owner=object->GetUserData();
            if (owner && owner->IsActor() && owner->GetFormID()!=id) return false;
        }
        return true;
    });
    row.mesh.reset();
}

// Some dynamic clones own their own float4 array. Snapshot and update them
// under separate locks. Never transfer an allocation or alias a raw buffer.
void follow(Entry& row,std::vector<std::byte>& bytes)
{
    if (!row.source || !row.mesh) return;
    auto* source=row.source->AsDynamicTriShape();
    auto* overlayMesh=row.mesh->AsDynamicTriShape();
    if (!source || !overlayMesh) return;
    auto& src=source->GetDynamicTrishapeRuntimeData();
    auto& dst=overlayMesh->GetDynamicTrishapeRuntimeData();
    const auto count=source->GetTrishapeRuntimeData().vertexCount;
    if (!count || count!=overlayMesh->GetTrishapeRuntimeData().vertexCount) return;
    bytes.resize(std::size_t(count)*16);
    const void* borrowed{};
    std::uint32_t frame{};
    {
        RE::BSSpinLockGuard guard(src.lock);
        if (!src.dynamicData || src.dataSize!=bytes.size()) return;
        borrowed=src.dynamicData;
        std::memcpy(bytes.data(),src.dynamicData,bytes.size());
        frame=src.frameCount;
    }
    RE::BSSpinLockGuard guard(dst.lock);
    if (!dst.dynamicData || dst.dynamicData==borrowed || dst.dataSize!=bytes.size()) return;
    if (std::memcmp(bytes.data(),dst.dynamicData,bytes.size())!=0) {
        std::memcpy(dst.dynamicData,bytes.data(),bytes.size());
        dst.frameCount=frame;
    }
}

void publish(Ref ref,PendingList& pending,bool closing=false)
{
    // RaceMenu invokes installers on the prepared node before AttachChild.
    // A callback may unregister itself, replace the node, or remove the
    // whole overlay set. No scene lock is held across foreign code.
    if (!ref || pending.empty()) return;
    const RE::NiPointer<RE::TESObjectREFR> held{ref};
    const auto id=ref->GetFormID();
    for (auto& p:pending) {
        const PathKey key{p.parent.get(),p.key};
        const auto current=[&]() -> Entry* {
            if (p.version!=generation) return nullptr;
            auto owner=objects.find(id);
            if (owner==objects.end()) return nullptr;
            auto it=owner->second.value.find(key);
            if (it==owner->second.value.end() || it->second.mesh!=p.mesh || !it->second.pending) return nullptr;
            return &it->second;
        };
        const auto prepared=[&] {
            std::scoped_lock guard(lock);
            const auto* row=current();
            if (!row || p.world!=stateGeneration() || ref->IsDeleted() ||
                RE::TESForm::LookupByID(id)!=ref || p.mesh->parent || !local(p.mesh.get(),ref) ||
                row->source!=p.source || p.source->parent!=p.sourceParent.get() ||
                p.parent->parent!=p.anchorParent.get() || p.source->GetGeometryRuntimeData().rendererData!=row->geometry ||
                p.mesh->GetGeometryRuntimeData().skinInstance!=p.source->GetGeometryRuntimeData().skinInstance ||
                p.mesh->name.empty() || lower(p.mesh->name.c_str())!=p.key ||
                p.parent->GetObjectByName(p.mesh->name)) return false;
            const auto now=origin(ref,p.parent.get(),p.source.get(),false);
            return now && *now==p.origin;
        };
        // The loading-menu event can hold Skyrim's UI lock. Never enter
        // client code here, even if a new installer registered mid-pass.
        const bool defer=closing && hasInstallers();
        if (!closing && prepared()) installed(ref,p.mesh.get(),prepared);
        std::scoped_lock guard(lock);
        if (!current()) continue;
        const bool attached=!defer && prepared() && orm::overlays::link(p.parent.get(),p.mesh.get(),static_cast<Shape*>(nullptr),
            [ref](Node* anchor,Shape* mesh){return local(anchor,ref) && local(mesh,ref);});
        auto* row=current();
        if (!row) continue;
        if (!attached) {
            auto owner=objects.find(id);
            if (owner!=objects.end()) {
                owner->second.value.erase(key);
                if (owner->second.value.empty()) objects.erase(owner);
            }
            continue;
        }
        row->pending=false;
        RE::NiUpdateData update{};
        p.mesh->Update(update);
    }
}

Shape* firstSkin(Object* root,Feature desired=Feature::kFaceGenRGBTint)
{
    Shape* result{};
    if (root) RE::BSVisit::TraverseScenegraphGeometries(root,[&](Shape* mesh) {
        if (!result && mesh && !marked(mesh)) {
            auto* light=shader::lighting(mesh);
            if (light && light->material->GetFeature()==desired) result=mesh;
        }
        return RE::BSVisit::BSVisitControl::kContinue;
    });
    return result;
}

Node* anchor(RE::Actor& actor,bool first)
{
    auto* model=actor.Get3D1(first);
    if (!model) return nullptr;
    auto* root=model->GetObjectByName("NPC Root [Root]");
    return root && root->AsNode() ? root->AsNode() : model->AsNode();
}

Shape* bodySurface(RE::Actor& actor,bool first,unsigned armor,unsigned addon,bool reset=false)
{
    Armor selected{};
    Addon partToReset{};
    if (reset) {
        selected=currentSkin(actor,armor);
        auto* race=actor.GetRace();
        if (!race && actor.GetActorBase()) race=actor.GetActorBase()->GetRace();
        partToReset=orm::overlays::resetAddon<RE::TESObjectARMA>(race,selected,addon);
        if (!partToReset) return nullptr;
    }
    EquipmentView biped(actor,first);
    if (!biped) return nullptr;
    for (const auto& part:biped->objects) {
        auto* item=part.item ? part.item->As<RE::TESObjectARMO>() : nullptr;
        if (!item || !part.addon || !biped.accepts(part)) continue;
        if (reset) {
            if (item!=selected || part.addon!=partToReset) continue;
        } else if (!(item->GetSlotMask().underlying()&armor) ||
                   !(part.addon->GetSlotMask().underlying()&addon)) continue;
        if (auto* result=firstSkin(part.partClone.get());localObject(&actor,result)) return result;
    }
    return nullptr;
}

Shape* headSurface(RE::Actor& actor,unsigned partType,unsigned shaderType)
{
    auto* npc=actor.GetActorBase();
    auto* root=actor.GetFaceNodeSkinned();
    if (!npc || !root || partType>6) return nullptr;
    auto* part=face::currentPrimary<RE::BGSHeadPart>(*npc,partType);
    if (part && !part->formEditorID.empty()) {
        if (auto* mesh=firstSkin(root->GetObjectByName(part->formEditorID),static_cast<Feature>(shaderType))) return mesh;
    }
    for (const auto& mesh:headMeshes(actor)) {
        if (!mesh.part || mesh.part->type!=static_cast<RE::BGSHeadPart::HeadPartType>(partType)) continue;
        auto* light=shader::lighting(mesh.shape.get());
        if (light && static_cast<unsigned>(light->material->GetFeature())==shaderType) return mesh.shape.get();
    }
    return nullptr;
}

Set* faceDetails(RE::Actor& actor)
{
    const auto* base=actor.GetActorBase();
    return base && base->headRelatedData ? base->headRelatedData->faceDetails : nullptr;
}

Shape* surface(RE::Actor& actor,bool first,unsigned region)
{
    if (region!=3) return bodySurface(actor,first,masks[region],masks[region]);
    const auto part=static_cast<unsigned>(RE::BGSHeadPart::HeadPartType::kFace);
    if (auto* head=headSurface(actor,part,static_cast<unsigned>(Feature::kFaceGen))) return head;
    // A user skin-tint override may have changed the private face shader type.
    return headSurface(actor,part,static_cast<unsigned>(Feature::kFaceGenRGBTint));
}

bool currentPaint(const Entry& row,const Properties& values)
{
    // Animated and client-managed materials can deliberately diverge.
    if (row.style->effect || !row.style->tracks.empty() || hasInstallers()) return true;
    return matchesPaint(values,shader::read(*row.mesh,9,0),shader::read(*row.mesh,8,255));
}

void apply(Ref ref,Action action,const std::string& name,const std::string& path,Shape* source,Node* parent,
    Set* textureSet,bool diffuse,const Properties& values,bool automatic,PendingList& pending,bool* paintUpdated=nullptr)
{
    if (!local(parent,ref) || name.empty() || name.size()>255 ||
        std::ranges::any_of(name,[](unsigned char c){return c<32;})) return;
    const auto key=PathKey{parent,lower(name)};
    const auto id=ref->GetFormID();
    if (action!=Action::install && !objects.contains(id)) return;
    SceneOwners::Edit edit(objects,id,owners(),id);
    auto& scene=edit.rows();
    auto it=scene.find(key);
    if (action==Action::remove) {
        if (it!=scene.end()) {detach(it->second,parent,id);scene.erase(it);}
        return;
    }
    if (!local(source,ref) || marked(source)) return;
    auto* light=shader::lighting(source);
    if (!light) return;
    auto& data=source->GetGeometryRuntimeData();
    if (action==Action::reset) {
        if (it==scene.end()) return;
        auto& entry=it->second;
        if (!entry.mesh || !entry.style) return;
        auto next=resetTextures(entry.live,paths(*source,textureSet),physical(blankTexture()),diffuse);
        if (shader::replace(*entry.mesh,*light,next,true,false,entry.style.get())) {
            entry.live=std::move(next);
            entry.reset=true;
        }
        return;
    }
    const bool relink=action==Action::relink;
    if (relink && it==scene.end()) return;
    if (it==scene.end() && (scene.size()>=2048 || parent->GetObjectByName(RE::BSFixedString(name)))) return;
    if (it!=scene.end() && it->second.mesh && !it->second.pending && it->second.mesh->parent &&
        it->second.mesh->parent!=parent) return;
    const auto slot=overlay(name);
    // A native installation can assign a custom template to a standard slot.
    // Keep that choice across automatic equipment and appearance refreshes.
    const auto& selected=automatic && it!=scene.end() && !it->second.path.empty() ? it->second.path : path;
    const auto style=relink ? it->second.style : resolve(selected,slot && slot->spell);
    const auto donor=relink ? it->second.base : paths(*source,textureSet);
    const auto& requested=relink ? it->second.requested : values;
    const auto* prior=it!=scene.end() ? &it->second : nullptr;
    const bool reuse=prior && prior->source.get()==source && prior->mesh && (prior->pending || prior->mesh->parent==parent) &&
        prior->geometry==data.rendererData && prior->mesh->GetGeometryRuntimeData().skinInstance==data.skinInstance;
    if (relink && (reuse || prior->pending)) return;
    if (reuse && automatic && prior->light.get()==light && prior->requested==requested &&
        prior->style==style && prior->base==donor && prior->path==selected && !prior->reset &&
        (!paintUpdated || prior->pending || currentPaint(*prior,requested))) return;
    if (!style) return;
    std::optional<Origin> binding;
    if (!reuse && !relink) {
        binding=origin(ref,parent,source,false);
        if (!binding) return;
    }
    auto next=relink ? prior->live : installedValues(*style,donor,requested);
    Mesh mesh;
    if (reuse) mesh=prior->mesh;
    else {
        RE::NiPointer<RE::NiObject> copy{source->Clone()};
        mesh.reset(copy ? copy->AsGeometry() : nullptr);
        if (!mesh || mesh.get()==source || mesh->parent || (mesh->AsDynamicTriShape()!=nullptr) !=
            (source->AsDynamicTriShape()!=nullptr)) return;
        mesh->name=name;
        mesh->flags.set(RE::NiAVObject::Flag::kAlwaysDraw);
        mesh->RemoveExtraData("BODYTRI");
        mesh->RemoveExtraData("FOD");
        mesh->RemoveExtraData("MASKT");
        mesh->RemoveExtraData("MASKC");
        mesh->RemoveExtraData("MASKA");
        const RE::NiPointer<RE::NiBooleanExtraData> tag{RE::NiBooleanExtraData::Create(marker,true)};
        if (!tag || !mesh->AddExtraData(tag.get())) return;
        mesh->GetGeometryRuntimeData().skinInstance=data.skinInstance;
        if (source->parent!=parent && std::isfinite(parent->world.scale) && std::abs(parent->world.scale)>1.e-6F)
            mesh->local=parent->world.Invert()*source->world;
    }
    if (!shader::replace(*mesh,*light,next,true,false,style.get())) return;
    if (paintUpdated) *paintUpdated=true;
    // A failed clone or shader must not consume an empty slot.
    auto& entry=scene[key];
    if (!reuse && relink) {
        if (!orm::overlays::link(parent,mesh.get(),entry.mesh.get(),
            [ref](Node* anchor,Shape* shape){return local(anchor,ref) && local(shape,ref);})) return;
    } else if (!reuse) detach(entry,parent,id);
    entry.source.reset(source);
    entry.mesh=mesh;
    entry.light.reset(light);
    entry.geometry=data.rendererData;
    entry.style=style;
    entry.live=std::move(next);
    entry.base=donor;
    if (!relink) {
        entry.requested=values;
        entry.slot=slot;
        entry.path=selected;
        entry.managed=automatic || slot.has_value();
        entry.reset=false;
    }
    if (source->AsDynamicTriShape()) {
        hasAnimated=true;
        std::vector<std::byte> scratch;
        follow(entry,scratch);
    }
    if (!reuse) {
        if (relink) {
            RE::NiUpdateData update{};
            mesh->Update(update);
        } else {
            const auto& branch=binding->branch;
            pending.push_back({RE::NiPointer<Node>{parent},mesh,key.second,generation.load(),stateGeneration(),
                *binding,entry.source,RE::NiPointer<Node>{source->parent},RE::NiPointer<Node>{parent->parent},
                RE::NiPointer<Object>{branch.scene()},RE::NiPointer<Object>{branch.part()},
                RE::NiPointer<Object>{branch.skeleton()}});
            entry.pending=true;
        }
    }
}

const Properties& named(const Inputs& overrides,const std::string& key)
{
    const auto it=overrides.find(key);
    static const Properties empty;
    return it==overrides.end() ? empty : it->second;
}

Inputs inputs(Ref ref)
{
    Inputs result;
    auto* actor=ref->As<RE::Actor>();
    const auto data=storedAppearance().materialsFor({ref->GetFormID(),actor && subject(*actor).female},materials::Kind::node);
    for (const auto& row:data.overrides) result[lower(row.node)]=row.values;
    return result;
}
}  // namespace

bool onMain()
{
    return isGameThread();
}

bool marked(Shape* mesh)
{
    return mesh && (mesh->GetExtraData(marker) || overlay(mesh->name.c_str()));
}

std::optional<TexturePaths> skinTextures(RE::Actor* actor,bool first,int region)
{
    if (!onMain() || !actor || !actor->GetFormID() || actor->IsDeleted() ||
        !skinView(actor->IsPlayerRef(),first,region) || !actor->Get3D(first)) return {};
    auto* npc=actor->GetActorBase();
    if (!npc || npc->IsDeleted()) return {};
    // Use the currently attached skin donor, even if overlays are disabled.
    // Never return a decal, a foreign character's geometry or a template.
    auto* mesh=surface(*actor,first,static_cast<unsigned>(region));
    if (!mesh || marked(mesh) || !localObject(actor,mesh)) return {};
    auto* light=shader::lighting(mesh);
    if (!light) return {};
    auto& material=*static_cast<RE::BSLightingShaderMaterialBase*>(light->material);
    auto result=paths(*mesh,nullptr);
    const bool face=material.GetFeature()==Feature::kFaceGen;
    if (!face && material.GetFeature()!=Feature::kFaceGenRGBTint) return {};
    const auto named=[&](unsigned slot)->std::string {
        // GameTexture uses rendering channels. On RGB tint materials the
        // rim-lighting image is channel 2 but occupies TXST slot 3.
        if (!face && slot==2) return {};
        const int channel=!face && slot==3 ? 2 : static_cast<int>(slot);
        const auto image=items::textureFor(material,channel);
        if (!image || image->name.empty()) return {};
        return image->name.c_str();
    };
    if (!completeSkinTextures(result,named)) return {};
    return result;
}

bool contains(Ref ref,std::string_view name,bool first)
{
    auto* actor=ref ? ref->As<RE::Actor>() : nullptr;
    if (!actor) return false;
    std::scoped_lock guard(lock);
    auto rows=objects.find(ref->GetFormID());
    if (rows==objects.end()) return false;
    const auto it=rows->second.value.find({anchor(*actor,first),lower(name)});
    return it!=rows->second.value.end() && it->second.mesh;
}

// The early load pass must never prune unrelated slots or create blank ones.
// Reacquire the current view and donor after publication since installers
// can change the scene. No mesh pointers survive into the next check.
PaintReport restorePaint(RE::Actor& actor,const NodeViews& views,bool closing)
{
    PaintReport report;
    if (!onMain() || !actor.IsPlayerRef() || (closing && hasInstallers())) {
        report.deferred=true;
        return report;
    }
    const auto world=stateGeneration();
    PendingList pending;
    const auto visit=[&](bool verify) {
        std::scoped_lock guard(lock);
        for (bool first:{false,true}) {
            auto* parent=anchor(actor,first);
            if (first && (!parent || parent==anchor(actor,false))) continue;
            auto& view=report.views[first];
            std::map<unsigned,Shape*> donors;
            for (const auto& [key,values]:views[first]) {
                const auto slot=loadPaintSlot(settings(),key,values);
                if (!slot || (first && slot->region==3)) continue;
                if (verify) ++view.requested;
                if (!parent) continue;
                auto [donor,fresh]=donors.try_emplace(slot->region,nullptr);
                if (fresh) donor->second=surface(actor,first,slot->region);
                auto* source=donor->second;
                if (!source) continue;
                if (!verify) {
                    apply(&actor,Action::install,name(*slot),overlayMesh(*slot),source,parent,
                        slot->region==3 ? faceDetails(actor) : nullptr,false,values,true,pending,&report.updated);
                    continue;
                }
                ++view.surfaces;
                const auto owner=objects.find(actor.GetFormID());
                if (owner==objects.end()) continue;
                const auto it=owner->second.value.find({parent,key});
                if (it==owner->second.value.end()) continue;
                const auto& row=it->second;
                const auto& data=source->GetGeometryRuntimeData();
                if (!row.pending && !row.reset && row.mesh && row.mesh->parent==parent &&
                    row.source.get()==source && row.geometry==data.rendererData && row.style &&
                    row.mesh->GetGeometryRuntimeData().skinInstance==data.skinInstance &&
                    local(row.mesh.get(),&actor) && row.requested==values && currentPaint(row,values))
                    ++view.matched;
            }
        }
    };
    visit(false);
    publish(&actor,pending,closing);
    if (stateGeneration()==world && !actor.IsDeleted()) visit(true);
    else report.deferred=true;
    return report;
}

void sync(RE::Actor& actor,const NodeViews& views,bool enabled,bool armor,bool face)
{
    const auto id=actor.GetFormID();
    const auto& cfg=settings();
    PendingList pending;
    {
        std::scoped_lock guard(lock);
        std::set<PathKey> keep;
        if (enabled && cfg.enabled) for (bool first:{false,true}) {
            if (first && !actor.IsPlayerRef()) break;
            auto* parent=anchor(actor,first);
            if (!parent || (first && parent==anchor(actor,false))) continue;
            const auto& overrides=views[first];
            for (unsigned region=0;region<4;++region) {
                const bool head=region==3;
                if (head ? (first || !face || !cfg.face) : !armor) continue;
                if (!cfg.count(region,false) && !cfg.count(region,true)) continue;
                auto* source=surface(actor,first,region);
                if (!source) continue;
                for (bool spell:{false,true}) for (unsigned index=0;index<cfg.count(region,spell);++index) {
                    Overlay slot{region,index,spell};
                    const auto label=name(slot);
                    const auto key=lower(label);
                    keep.emplace(parent,key);
                    apply(&actor,Action::install,label,overlayMesh(slot),source,parent,head?faceDetails(actor):nullptr,
                        false,named(overrides,key),true,pending);
                }
            }
        }
        auto owner=objects.find(id);
        if (owner==objects.end()) return;
        auto& entries=owner->second.value;
        for (auto it=entries.begin();it!=entries.end();) {
            auto& [key,row]=*it;
            const bool relevant=!row.slot || (row.slot->region==3 ? face : armor);
            bool remove=!row.mesh || (!row.pending && row.mesh->parent!=key.first);
            if (!remove && relevant && row.managed) remove=!keep.contains(key);
            if (!remove && !row.managed && !row.pending && relevant) {
                // A custom node may live below a caller-supplied branch.
                // Reapply overrides without ever editing a namesake on a foreign branch.
                const bool fp=actor.IsPlayerRef() && key.first==anchor(actor,true) && key.first!=anchor(actor,false);
                const auto& overrides=views[fp];
                if (!row.source || !row.source->parent || !local(row.source.get(),&actor)) remove=true;
                else if (row.requested!=named(overrides,key.second) || row.reset) {
                    apply(&actor,Action::install,row.mesh->name.c_str(),row.path,row.source.get(),key.first,
                        nullptr,false,named(overrides,key.second),false,pending);
                }
            }
            if (!remove) {++it;continue;}
            detach(row,key.first,id);
            it=entries.erase(it);
        }
        if (entries.empty()) objects.erase(owner);
    }
    publish(&actor,pending);
}

void reapply(Ref ref,const NodeProperties& changes,Object* branch)
{
    if (!ref || !onMain()) return;
    std::scoped_lock guard(lock);
    auto owner=objects.find(ref->GetFormID());
    if (owner==objects.end()) return;
    for (auto& [key,row]:owner->second.value) {
        const auto& props=named(changes,key.second);
        if (props.empty() || row.pending || !row.mesh || !row.style || !row.light ||
            row.mesh->parent!=key.first || !local(row.mesh.get(),ref) ||
            (branch && !attachments::descendsFrom<Object>(branch,row.mesh.get()))) continue;
        auto values=row.live;
        for (auto p:props) {
            if (p.key==9 && p.index==0)
                if (auto* path=std::get_if<std::string>(&p.data)) *path=physical(*path);
            put(values,std::move(p));
        }
        if (shader::replace(*row.mesh,*row.light,values,true,false,row.style.get())) {
            row.live=std::move(values);
            for (const auto& p:props) put(row.requested,p);
        }
    }
}

void release(RE::FormID id)
{
    std::scoped_lock guard(lock);
    if (!id) {
        ++generation;
        animation.cancel();
        templates.clear();
        defaults.clear();
        hasAnimated=false;
        if (!isGameThread()) {
            // Do not follow raw parents or detach meshes on a load worker.
            retireCollection(objects);
            return;
        }
    }
    for (auto it=objects.begin();it!=objects.end();) {
        if (id && it->first!=id) {++it;continue;}
        for (auto& [key,row]:it->second.value) detach(row,key.first,it->first);
        it=objects.erase(it);
    }
}

void resetMembership()
{
    // Overlay membership is independent of stored NiOverride properties.
    setOverlayMembership(0,false);
    const auto version=generation.load();
    auto clear=[version] {
        if (version!=generation) return;
        std::scoped_lock guard(lock);
        for (auto it=objects.begin();it!=objects.end();) {
            if (it->first==0x14) {++it;continue;}
            for (auto& [key,row]:it->second.value) detach(row,key.first,it->first);
            it=objects.erase(it);
        }
    };
    if (onMain()) clear();
    else postGame(clear);
}

void reset(Ref ref,Region region,const char* label,unsigned first,unsigned second,bool diffuse,bool immediate)
{
    if (label && (!*label || std::char_traits<char>::length(label)>255)) return;
    const auto key=label?lower(label):std::string{};
    dispatch(ref,immediate,[=](Ref owner) {
        auto* actor=owner->As<RE::Actor>();
        if (!actor) return;
        PendingList pending;
        std::scoped_lock guard(lock);
        auto it=objects.find(owner->GetFormID());
        if (it==objects.end()) return;
        auto* third=anchor(*actor,false);
        auto* hands=actor->IsPlayerRef() ? anchor(*actor,true) : nullptr;
        std::map<orm::overlays::ResetSource,Shape*> donors;
        for (auto& [address,row]:it->second.value) {
            if (!row.mesh || row.mesh->parent!=address.first ||
                (key.empty() ? !row.slot : key!=address.second)) continue;
            const bool head=row.slot ? row.slot->region==3 : region==Region::head;
            if ((region==Region::head && !head) || (region==Region::body && head)) continue;
            const bool fp=hands && hands!=third &&
                attachments::descendsFrom<Node>(hands,address.first);
            if (!fp && !attachments::descendsFrom<Node>(third,address.first)) continue;
            const auto facePart=static_cast<unsigned>(RE::BGSHeadPart::HeadPartType::kFace);
            const auto request=orm::overlays::resetSource(settings(),row.slot,!key.empty(),head,fp,
                key.empty() ? facePart : first,key.empty() ? static_cast<unsigned>(Feature::kFaceGen) : second);
            if (!request) continue;
            auto [donor,fresh]=donors.try_emplace(*request,nullptr);
            if (fresh) {
                const auto a=request->armorOrPart,b=request->addonOrShader;
                donor->second=head ? headSurface(*actor,a,b) : bodySurface(*actor,fp,a,b,true);
                if (head && key.empty() && !donor->second)
                    donor->second=headSurface(*actor,facePart,static_cast<unsigned>(Feature::kFaceGenRGBTint));
            }
            if (auto* source=donor->second;source && local(source,owner))
                apply(owner,Action::reset,row.mesh->name.c_str(),{},source,address.first,
                    head?faceDetails(*actor):nullptr,diffuse,{},false,pending);
        }
    });
}

void single(Action action,const char* label,const char* path,Ref ref,Shape* source,Node* parent,
    Set* textureSet,bool diffuse)
{
    if (!label || !*label || !parent || (action!=Action::remove && !source) ||
        (path && *path && !overlayPath(path))) return;
    const std::string name(label),file(path?path:"");
    const auto id=textureSet ? textureSet->GetFormID() : 0U;
    const bool deferred=!onMain();
    dispatch(ref,true,[=,root=RE::NiPointer<Node>{parent},shape=Mesh{source}](Ref owner) {
        auto* set=id ? RE::TESForm::LookupByID<Set>(id) : nullptr;
        if (id && (!set || set->IsDeleted())) return;
        if (action!=Action::remove && !origin(owner,root.get(),shape.get(),deferred)) return;
        const auto values=inputs(owner);
        PendingList pending;
        {
            std::scoped_lock guard(lock);
            apply(owner,action,name,file,shape.get(),root.get(),set,diffuse,named(values,lower(name)),false,pending);
        }
        publish(owner,pending);
    });
}

void batch(Ref ref,Node* parent,Object* object,Batch normal,Batch spell,bool relink)
{
    if (!parent || !object || normal.count>127 || spell.count>127) return;
    const bool deferred=!onMain();
    dispatch(ref,true,[=,root=RE::NiPointer<Node>{parent},branch=RE::NiPointer<Object>{object}](Ref owner) {
        if (!origin(owner,root.get(),branch.get(),deferred)) return;
        auto* source=firstSkin(branch.get());
        if (!source && relink) return;
        const auto values=inputs(owner);
        PendingList pending;
        {
            std::scoped_lock guard(lock);
            for (const auto* group:{&normal,&spell}) {
                if (!group->path.empty() && !overlayPath(group->path)) continue;
                for (unsigned i=0;i<group->count;++i) {
                    const auto label=overlayName(group->format,i);
                    if (label.empty()) continue;
                    auto action=relink ? Action::relink : source ? Action::install : Action::remove;
                    apply(owner,action,label,group->path,source,root.get(),nullptr,false,
                        named(values,lower(label)),false,pending);
                }
            }
        }
        publish(owner,pending);
    });
}

void build(Ref ref,Node* parent,Object* object,unsigned armor,unsigned addon,bool relink)
{
    for (unsigned i=0;i<3;++i) {
        if (!(armor&addon&masks[i])) continue;
        auto group=[i](bool spell) {
            return Batch{settings().count(i,spell),std::string(parts[i])+(spell?" [SOvl{}]":" [Ovl{}]"),
                overlayMesh({i,0,spell})};
        };
        batch(ref,parent,object,group(false),group(true),relink);
    }
}

void syncAnimated()
{
    if (!hasAnimated) return;
    animation.schedule(true,[](auto job) {postGame(std::move(job));},[version=generation.load()](bool) {
        std::scoped_lock guard(lock);
        if (version!=generation) return;
        bool any=false;
        std::vector<std::byte> bytes;
        for (auto& [id,scene]:objects) for (auto& [key,row]:scene.value) {
            if (!row.source || !row.mesh || !row.source->AsDynamicTriShape() || !row.mesh->parent) continue;
            if (!row.source->parent || row.mesh->parent!=key.first) continue;
            if (const auto* diffuse=get(row.live,9,0)) {
                if (const auto* path=std::get_if<std::string>(&diffuse->data);path && *path==emptyOverlay) continue;
            }
            any=true;
            follow(row,bytes);
        }
        hasAnimated=any;
    });
}

}  // namespace orm::plugin::visuals::layers
