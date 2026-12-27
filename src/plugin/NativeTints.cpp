#include "GameQueue.h"
#include "NativeTints.h"
#include "Configuration.h"
#include "Resources.h"
#include "OverlayScene.h"
#include "EquipmentView.h"
#include "orm/Face.h"
#include "orm/NifMasks.h"
#include "orm/TintMaskInterface.h"

#include <REX/W32/KERNEL32.h>
#include <set>

namespace orm::plugin::items {
namespace {

using Ref = RE::TESObjectREFR;
using Armor = RE::TESObjectARMO;
using Addon = RE::TESObjectARMA;
using Object = RE::NiAVObject;
using NiTexture = RE::NiPointer<RE::NiTexture>;
using interop::LayerTarget;
using Callback = interop::TintMaskInterface::Callback;

std::mutex cacheMutex;
std::map<std::string,dyes::Masks> known;
std::atomic<std::uint64_t> cacheRevision{};
std::size_t knownBytes{};

dyes::Masks getModel(std::string_view raw)
{
    const auto path = face::pathKey(raw);
    if (path.empty()) return {};
    const auto version = cacheRevision.load();
    {
        std::scoped_lock lock(cacheMutex);
        if (auto it = known.find(path); it != known.end()) return it->second;
    }
    auto result = templates(path);
    if (result.empty()) {
        try {
            if (auto bytes = resource("meshes\\"+path,128*1024*1024)) result = dyes::inspectMasks(*bytes);
        } catch (const std::exception& ex) {
            SKSE::log::warn("Unable to read dye information for {}: {}",path,ex.what());
        }
    }
    std::scoped_lock lock(cacheMutex);
    std::size_t bytes=128+path.size();
    for (auto& [key,layer]:result) bytes+=sizeof(layer)+64+layer.path.size()+layer.blend.size()+
        layer.extraSlots.size()*sizeof(dyes::Index);
    if (cacheRevision==version && known.size()<8192 && bytes<=32*1024*1024-knownBytes &&
        known.emplace(path,result).second) knownBytes+=bytes;
    return result;
}

dyes::Palette describeArmor(Ref* ref,Armor* armor,dyes::TemplatePalette* native=nullptr)
{
    dyes::Palette result;
    if (!armor || armor->IsDeleted()) return result;
    auto* actor = ref ? ref->As<RE::Actor>() : nullptr;
    if (native && !actor) return result;
    const auto look = actor && !native ? actorLook(*actor) : AppearanceData{};
    const bool female = actor && subject(*actor).female;
    std::set<std::string> seen;
    for (auto* part : armor->armorAddons) {
        if (!part || part->IsDeleted()) continue;
        if (actor && (!part->GetPlayable() || !actor->GetRace() || !part->IsValidRace(actor->GetRace()))) continue;
        for (bool sex : {female,!female}) {
            if (actor && sex != female) continue;
            for (bool first : {false,true}) {
                // The reference queries the wearable third-person model
                // for an actor. IsDyeable also checks first-person models.
                if (first && actor) continue;
                auto* name = dyes::tintModel(armor,part,first,sex);
                if (!name || !*name || !seen.insert(name).second) continue;
                auto layers = getModel(name);
                if (native) {native->append(layers);continue;}
                if (actor) resolveTints(*actor,look,layers);
                result.append(layers);
            }
        }
    }
    return result;
}

void apply(Ref* owner,bool first,Armor* armor,Addon* addon,Object* root,std::uint32_t flags,
    const dyes::Layers& changes,const Callback& callback,bool deferred=false)
{
    auto* actor = owner ? owner->As<RE::Actor>() : nullptr;
    if (!owner || !owner->GetFormID() || owner->IsDeleted() || !root || !(flags&3)) return;
    const auto belongs=[owner](Object* object) {return localObject(owner,object);};
    // An outside callback may unequip, rebuild the scene or release its
    // last reference. Keep the original objects alive without holding locks.
    const auto held=owner->GetHandle().get();
    if (held.get()!=owner || !belongs(root)) return;
    const auto ownerId=owner->GetFormID();
    const auto armorId=armor ? armor->GetFormID() : 0U;
    const auto addonId=addon ? addon->GetFormID() : 0U;
    RE::NiPointer<Object> branch{root},parent{root->parent},view{owner->Get3D(first)};
    const bool attached=attachments::descendsFrom(view.get(),branch.get());
    // Bind the request to its current item, addon and view. An actor's
    // detached skinned container can be current even without a scene parent.
    const auto locate=[&] {return locateBranch(*owner,first,root,deferred,armor,addon);};
    const auto binding=locate();
    if (!binding || (attached && !belongs(view.get()))) return;
    // Keep identities stable even if a callback drops the last game reference.
    RE::NiPointer<Object> part{binding.part()},skeleton{binding.skeleton()};
    const auto world=stateGeneration();
    const auto revision=cacheRevision.load();
    const auto valid=[&] {
        if (world!=stateGeneration() || revision!=cacheRevision ||
            RE::TESForm::LookupByID(ownerId)!=owner || owner->IsDeleted() ||
            owner->Get3D(first)!=view.get() || root->parent!=parent.get() || !belongs(root) ||
            attached!=attachments::descendsFrom(view.get(),branch.get()) ||
            (attached && !belongs(view.get())) || binding!=locate()) return false;
        return (!armor || (RE::TESForm::LookupByID(armorId)==armor && !armor->IsDeleted())) &&
            (!addon || (RE::TESForm::LookupByID(addonId)==addon && !addon->IsDeleted()));
    };
    if (!valid()) return;
    const auto look = actor ? actorLook(*actor) : AppearanceData{};
    const auto* name = dyes::tintModel(armor,addon,first,actor && subject(*actor).female);
    const std::string model=name ? name : "";
    struct Entry {
        RE::NiPointer<RE::BSGeometry> shape;
        interop::TintSources sources;
        RE::NiPointer<RE::BSLightingShaderProperty> property;
        std::uintptr_t material{};
        TintImages images{};
        std::uint32_t watched{};

        bool check(bool refresh)
        {
            auto* light=visuals::shader::lighting(shape.get());
            if (!light || !light->material) return false;
            const auto address=reinterpret_cast<std::uintptr_t>(light->material);
            if (!refresh && (light!=property.get() || material!=address)) return false;
            if (refresh) {
                property.reset(light);
                material=address;
            }
            auto& mat=*static_cast<RE::BSLightingShaderMaterialBase*>(light->material);
            for (unsigned i=0;i<images.size();++i) {
                if (!(watched&(1U<<i))) continue;
                const auto image=textureFor(mat,i);
                if (!refresh && image!=images[i]) return false;
                if (refresh) images[i]=image;
            }
            return true;
        }
    };
    std::vector<Entry> meshes;
    RE::BSVisit::TraverseScenegraphGeometries(root,[&](RE::BSGeometry* mesh) {
        if (mesh && visuals::shader::lighting(mesh) && !visuals::layers::marked(mesh) &&
            attachments::descendsFrom<Object>(root,mesh) && belongs(mesh)) {
            Entry entry;
            entry.shape.reset(mesh);
            entry.sources=geometrySources(*mesh,model.empty() ? nullptr : model.c_str());
            entry.watched=interop::updateSlots(entry.sources.embedded,flags)|interop::updateSlots(entry.sources.xml,flags);
            if (entry.watched && entry.check(true)) meshes.push_back(std::move(entry));
        }
        return RE::BSVisit::BSVisitControl::kContinue;
    });
    // Snapshot every target before the first callback. A listener can
    // replace the shader or an individual image between the two passes.
    interop::visitTintSources(meshes,flags,[&](Entry& entry,const dyes::Masks& layers,std::uint32_t slots) {
        auto& shape=entry.shape;
        if (!valid()) return false;
        if (!attachments::descendsFrom<Object>(root,shape.get()) || !belongs(shape.get()) ||
            !entry.check(false)) return true;
        auto live = layers;
        if (actor) resolveTints(*actor,look,live);
        dyes::merge(live,changes);
        const auto rendered = visuals::tint(owner->GetFormID(),*shape,live,slots);
        if (!entry.check(true) || !rendered || !callback) return true;
        const auto property=shape->GetGeometryRuntimeData().shaderProperty;
        // Do not hold a scene or renderer lock across a client's callback.
        struct Channel {
            TexturePtr image;
            std::string path;
            std::uintptr_t material;
            bool operator==(const Channel&) const=default;
        };
        static thread_local interop::TintNotifications notifications;
        notifications.send(root,rendered,[&](unsigned i) -> std::optional<Channel> {
            if (!valid() || !attachments::descendsFrom<Object>(root,shape.get()) || !belongs(shape.get()) ||
                shape->GetGeometryRuntimeData().shaderProperty.get()!=property.get()) return {};
            auto* light=visuals::shader::lighting(shape.get());
            if (!light || !light->material) return {};
            auto* mat=static_cast<RE::BSLightingShaderMaterialBase*>(light->material);
            auto image=textureFor(*mat,i);
            if (!image) return {};
            return Channel{std::move(image),texturePath(*mat,i),reinterpret_cast<std::uintptr_t>(mat)};
        },[&](unsigned i,const Channel& result) {
            LayerTarget layer{shape,i,0,interop::describe(layers,i)};
            callback(armor,addon,result.path.c_str(),NiTexture{result.image.get()},layer);
        });
        return true;
    });
}

// Extra virtuals in TintMaskInterface.h, in its original v0 order.
class TintService final : public interop::TintMaskInterface,public IAddonAttachmentInterface,
                          public RE::BSTEventSink<SKSE::NiNodeUpdateEvent> {
public:
    std::uint32_t GetVersion() override {return 0;}
    void ApplyMasks(Ref* owner,bool first,Armor* armor,Addon* part,Object* root,
        std::uint32_t flags,Attr attributes,Callback callback) override
    try {
        if (!owner || !root) return;
        const auto world=stateGeneration();
        const auto revision=cacheRevision.load();
        auto changes = interop::overrides(attributes.get());
        if (world!=stateGeneration() || revision!=cacheRevision) return;
        if (isGameThread()) {
            apply(owner,first,armor,part,root,flags,changes,callback);
            return;
        }
        const auto handle = owner->GetHandle();
        const auto armorId = armor ? armor->GetFormID() : 0U;
        const auto partId = part ? part->GetFormID() : 0U;
        auto held = RE::NiPointer<Object>{root};
        postGame([handle,first,armorId,partId,held,flags,revision,world,
            changes=std::move(changes),callback=std::move(callback)] {
            if (world!=stateGeneration() || revision!=cacheRevision) return;
            if (auto target = handle.get()) {
                try {
                    auto* a = armorId ? RE::TESForm::LookupByID<Armor>(armorId) : nullptr;
                    auto* p = partId ? RE::TESForm::LookupByID<Addon>(partId) : nullptr;
                    if ((!armorId || a) && (!partId || p))
                        apply(target.get(),first,a,p,held.get(),flags,changes,callback,true);
                } catch (...) {SKSE::log::warn("Deferred TintMask operation failed");}
            }
        });
    } catch (...) {SKSE::log::warn("TintMask operation failed");}
    void ManageTints() override {cache(true);}
    void ReleaseTints() override {cache(false);}
    void Revert() override {resetTemplates(); resetCache();}

    bool IsDyeable(Armor* armor) override
    try {return !describeArmor(nullptr,armor).colors.empty();} catch (...) {return false;}
    void GetTemplateColorMap(Ref* actor,Armor* armor,ColorMap& colors) override
    try {
        dyes::TemplatePalette palette;
        describeArmor(actor,armor,&palette);
        for (const auto& [key,value] : palette.colors) colors[key] = value;
    } catch (...) {SKSE::log::warn("TintMask could not retrieve the color palette");}
    void GetSlotTextureIndexMap(Ref* actor,Armor* armor,ColorMap& slots) override
    try {
        dyes::TemplatePalette palette;
        describeArmor(actor,armor,&palette);
        for (const auto& [key,value] : palette.slots) slots[key] = value;
    } catch (...) {SKSE::log::warn("TintMask could not retrieve the texture slots");}
    void LoadMods() override
    try {initialize();} catch (...) {SKSE::log::warn("TintMask could not reload the definition files");}

    void OnAttach(Ref* owner,Armor* armor,Addon* addon,Object* geometry,bool,RE::NiNode*,RE::NiNode*) override
    {
        if (!owner || !armor || !addon || !geometry || !config().tintHair) return;
        if (armor->GetSlotMask().underlying() & addon->GetSlotMask().underlying() & config().hairSlot)
            visuals::queueMaterials(owner);
    }
    RE::BSEventNotifyControl ProcessEvent(const SKSE::NiNodeUpdateEvent* event,
        RE::BSTEventSource<SKSE::NiNodeUpdateEvent>*) override
    {
        if (event && event->reference) requestRefresh(event->reference->GetFormID());
        return RE::BSEventNotifyControl::kContinue;
    }
};

}  // namespace

dyes::Palette armorPalette(RE::Actor& actor,RE::TESObjectARMO& armor)
{
    return describeArmor(&actor,&armor);
}

IPluginInterface& nativeTints()
{
    static TintService service;
    return service;
}

std::uint64_t tintRevision() {return cacheRevision.load();}

void resetTemplates()
{
    std::scoped_lock lock(cacheMutex);
    ++cacheRevision;
    known.clear();
    knownBytes=0;
    resetEffects();
}

}  // namespace orm::plugin::items
