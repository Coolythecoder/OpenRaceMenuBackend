#include "GameQueue.h"
#include "Services.h"
#include "Resources.h"
#include "body/Body.h"
#include "Visuals.h"
#include "orm/ActorUpdates.h"
#include "EquipmentView.h"
#include "orm/FormTags.h"
#include <REX/W32/KERNEL32.h>
#include "../PresetJson.h"

#include <mutex>
#include <set>

namespace orm::plugin::services {
namespace {

using Form = RE::TESForm*;
using ID = RE::FormID;
class Runtime final : public UpdateRuntime {
public:
    bool mainThread() const noexcept override
    {
        return isGameThread();
    }
    void defer(std::function<void()> task) override
    {
        const auto version=stateGeneration();
        postGame([version,task=std::move(task)] {
            if (version==stateGeneration()) task();
        });
    }
    void requestPlayerFace() override {queuePlayerFace();}
    bool apply(Update type,ID id,bool restored) override
    {
        if (type==Update::body || type==Update::overlay) {
            auto* actor=RE::TESForm::LookupByID<RE::Actor>(id);
            if (!actor || actor->IsDeleted()) return false;
            if (restored) return true;
            if (type==Update::body) body::api().UpdateModelWeight(actor,false);
            else visuals::queueMaterials(actor);
        } else if (type==Update::transform) {
            if (!restored || !body::options().autoTransforms) {
                auto* ref=RE::TESForm::LookupByID<RE::TESObjectREFR>(id);
                if (ref && ref->Get3D1(false)) requestTransforms(id);
            }
        } else if (!restored) {
            visuals::queueMaterials(id);
        }
        return true;
    }
    void failed(const char* operation,ID id) noexcept override
    {
        SKSE::log::warn("Actor update {} failed for {:08X}",operation,id);
    }
} runtime;
ActorUpdates updates{runtime};

class Parts {
public:
    bool tracks(ID id)
    {
        std::scoped_lock guard(lock_);
        return seen_.contains(id);
    }
    void release(ID id)
    {
        std::scoped_lock guard(lock_);
        if (id) seen_.erase(id);
        else seen_.clear();
    }
    void notify(RE::Actor& actor)
    {
        if (!updates.watching()) return;
        const auto version = stateGeneration();
        const auto held = actor.GetHandle().get();
        if (held.get() != &actor || actor.IsDeleted()) return;
        const auto id = actor.GetFormID();
        std::map<Identity,Part> current;
        for (bool first : {false,true}) {
            if (first && !actor.IsPlayerRef()) continue;
            EquipmentView biped(actor,first);
            auto* skeleton = actor.Get3D(first);
            if (!biped || !skeleton || !skeleton->AsNode()) continue;
            for (auto& entry : biped->objects) {
                if (!entry.item || !entry.addon || !entry.partClone) continue;
                auto* item = entry.item->As<RE::TESObjectARMO>();
                if (!item || !biped.accepts(entry,true)) continue;
                const Identity key{entry.partClone.get(),skeleton,biped->root,item->GetFormID(),
                    entry.addon->GetFormID(),first};
                current.try_emplace(key,Part{item,entry.addon,entry.partClone,
                    RE::NiPointer<RE::NiNode>{skeleton->AsNode()},RE::NiPointer<RE::NiNode>{biped->root}});
            }
        }
        {
            std::scoped_lock guard(lock_);
            auto& previous = seen_[id];
            std::set<Identity> next;
            for (const auto& [key,object] : current) next.insert(key);
            std::erase_if(current,[&](const auto& it) {return previous.contains(it.first);});
            previous.swap(next);
            if (previous.empty()) seen_.erase(id);
        }
        for (const auto& [key,part] : current) {
            // Earlier observers may synchronously unload the actor, replace
            // the skeleton, or equip another item in this very same slot.
            const auto valid = [&] {
                if (version != stateGeneration() || actor.IsDeleted() ||
                    RE::TESForm::LookupByID(id) != &actor || actor.Get3D(key.first) != part.skeleton.get()) return false;
                EquipmentView biped(actor,key.first);
                if (!biped || biped->root != part.root.get()) return false;
                return std::ranges::any_of(biped->objects, [&](const auto& entry) {
                    return entry.partClone.get() == part.object.get() && entry.item == part.armor &&
                        entry.addon == part.addon && biped.accepts(entry,true) &&
                        entry.item->GetFormID() == key.armor && entry.addon->GetFormID() == key.addon;
                });
            };
            updates.notifyAttachment(&actor,part.armor,part.addon,part.object.get(),key.first,
                part.skeleton.get(),part.root.get(),valid);
        }
    }
private:
    struct Identity {
        RE::NiAVObject *object,*skeleton,*root;
        ID armor,addon;
        bool first;
        auto operator<=>(const Identity&) const = default;
    };
    struct Part {
        RE::TESObjectARMO* armor;
        RE::TESObjectARMA* addon;
        RE::NiPointer<RE::NiAVObject> object;
        RE::NiPointer<RE::NiNode> skeleton,root;
    };
    std::mutex lock_;
    std::map<ID,std::set<Identity>> seen_;
} parts;

FormTags tagService{
    [](Form form) {return form->GetFormID();},
    [](ID id) {return RE::TESForm::LookupByID(id);}
};

void loadTags(const std::string& path, bool partTags)
try {
    auto text = resource(path);
    if (!text) return;
    const auto doc = detail::parseJson(*text);
    if (!doc.is_object()) return;
    if (partTags) {
        for (const auto& row : detail::array(doc,"parts",256)) {
            const auto type = detail::integer(row.at("type"));
            for (auto& tag : detail::array(row,"tags",4096)) {
                if (tag.is_object()) tagService.AddPartTag(type,detail::text(tag.at("name")).c_str(),
                    detail::text(tag.at("label")).c_str());
                else if (tag.is_string()) {
                    auto name = detail::text(tag);
                    tagService.AddPartTag(type,name.c_str(),name.c_str());
                }
            }
        }
    } else {
        for (const auto& [key,value] : doc.items()) {
            auto* form = assetForm(key);
            if (!form) continue;
            if (value.is_string()) tagService.AddTag(form,detail::text(value).c_str());
            else if (value.is_array()) for (const auto& tag : value) tagService.AddTag(form,detail::text(tag).c_str());
        }
    }
} catch (const std::exception& e) {
    SKSE::log::warn("Head part tags {}: {}",path,e.what());
}
}  // namespace

void initialize()
{
    for (auto* file : activeFiles()) {
        const auto folder = "SKSE\\Plugins\\CharGen\\Tags\\" + std::string(file->GetFilename()) + "\\";
        loadTags(folder + "tags.json",false);
        loadTags(folder + "parts.json",true);
    }
}
std::vector<std::string> tags(ID id) {return tagService.tags(id);}
FormTags::Labels labels(std::uint32_t type) {return tagService.labels(type);}
IActorUpdateManager& actorUpdates() {return updates;}
ActorUpdates::Counts pendingUpdates() {return updates.pending();}
void pollUpdates() {updates.poll();}
IFormTagInterface& formTags() {return tagService;}
void onRefresh(RE::Actor& actor) {parts.notify(actor);}
void cancelUpdates(ID id) {updates.forget(id);}
bool tracksParts(ID id) {return parts.tracks(id) || tracksAttachments(id);}
void releaseParts(ID id)
{
    parts.release(id);
    // A world reset runs resetAttachments() after the observer reset.
    if (id) releaseAttachments(id);
}
void release(ID id)
{
    if (id) updates.forget(id);
    else updates.Revert();
    releaseParts(id);
}
void restored(Update kind,ID id) {updates.restored(kind,id);}
bool watching() {return updates.watching();}

}  // namespace orm::plugin::services
