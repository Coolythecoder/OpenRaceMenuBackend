#include "TransformAccess.h"
#include "GameQueue.h"
#include "SkeletonRuntime.h"
#include "body/Body.h"
#include "orm/SkeletonDestination.h"

#include <atomic>
#include <set>

namespace orm::plugin {

RE::FormID nodeTransforms::identity(RE::TESObjectREFR* ref)
{
    return ref ? ref->GetFormID() : 0;
}

bool nodeTransforms::actor(RE::FormID id)
{
    return RE::TESForm::LookupByID<RE::Actor>(id)!=nullptr;
}

bool nodeTransforms::base(RE::TESObjectREFR* ref,bool first,bool female,const char* node,RE::NiTransform& value)
{
    return ref && equipment::baseTransform(*ref,first,female,node,value);
}

namespace {
struct DestinationScene {
    using Object=RE::NiAVObject;
    using Node=RE::NiNode;
    using Pointer=RE::NiPointer<Node>;
    static Node* asNode(Object* object) {return object->AsNode();}
    static Pointer retain(Node* node) {return Pointer{node};}
    static void detach(Node* parent,Object* child) {parent->DetachChild(child);}
    static void attach(Node* parent,Object* child) {parent->AttachChild(child,true);}
};

struct Baseline {
    RE::NiPointer<RE::NiAVObject> object;
    skeleton::DestinationLease<DestinationScene> destination;
    bool first{};
    std::string name;
    RE::NiTransform original;
    RE::NiTransform last;
};

void failedDestination(RE::FormID id,const std::string& name)
{
    static unsigned warnings{};
    if (warnings<8) {
        ++warnings;
        SKSE::log::warn("Actor {:08X}: could not safely move or restore node '{}'",id,name);
    }
}

bool reparent(Baseline& saved,const NodeTransform& row,RE::NiAVObject* root,RE::FormID id)
{
    RE::NiNode* dest = nullptr;
    for (auto& [key,props] : row.keys) {
        for (const auto& p : props) {
            if (p.key != 40) continue;
            dest = nullptr;
            if (auto* name = std::get_if<std::string>(&p.data); name && !name->empty()) {
                auto* found = root->GetObjectByName(RE::BSFixedString(*name));
                if (found) dest = found->AsNode();
            }
        }
    }
    if (saved.destination.change(saved.object.get(),root,dest)) return true;
    failedDestination(id,saved.name);
    return saved.destination.owns(saved.object.get());
}

void restore(RE::FormID id,const Baseline& saved,RE::NiUpdateData& update)
{
    auto* node=saved.object.get();
    if (!saved.destination.owns(node)) return;
    if (!saved.destination.restore(node)) {
        failedDestination(id,saved.name);
        if (!saved.destination.owns(node)) return;
    }
    auto base=saved.original;
    skeleton::observe(base,saved.last,node->local);
    node->local=base;
    if (node->parent) node->Update(update);
}

using Nodes = std::map<RE::NiAVObject*, Baseline>;
using OriginalNodes=std::map<RE::FormID,Nodes>;
std::atomic<std::shared_ptr<OriginalNodes>>& originals()
{
    // Only the game thread traverses a map. A worker can exchange the
    // entire world without invalidating a game operation already in flight.
    static auto* cache=new std::atomic<std::shared_ptr<OriginalNodes>>(std::make_shared<OriginalNodes>());
    return *cache;
}

}  // namespace

void releaseTransforms(RE::FormID id)
{
    if (!id) {
        retireGameObjects(originals().exchange(std::make_shared<OriginalNodes>()));
        return;
    }
    const auto world=originals().load();
    auto entries=world->extract(id);
    if (!entries) return;
    RE::NiUpdateData update{};
    update.flags.set(RE::NiUpdateData::Flag::kDirty,RE::NiUpdateData::Flag::kDisableCollision);
    for (const auto& entry:entries.mapped()) restore(id,entry.second,update);
}

void applyTransforms(RE::TESObjectREFR& actor,const AppearanceData& data,const TransformTarget* target)
{
    const auto id = actor.GetFormID();
    const auto world=originals().load();
    if (data.transforms.empty() && !world->contains(id)) return;
    auto& nodes=(*world)[id];
    std::set<RE::NiAVObject*> seen;
    RE::NiUpdateData update{};
    update.flags.set(RE::NiUpdateData::Flag::kDirty, RE::NiUpdateData::Flag::kDisableCollision);
    for (const auto& row : data.transforms) {
        if (target && !nodeTransforms::match(row,target->first,target->name.c_str())) continue;
        // A bare registration is enumerable but needs no live scene lease.
        // Falling through to the cleanup below also restores a removed key.
        if (row.keys.empty()) continue;
        if (row.firstPerson && !actor.IsPlayerRef()) continue;
        auto* root = actor.Get3D1(row.firstPerson);
        if (!root || row.node.empty()) continue;
        auto* object = root->GetObjectByName(RE::BSFixedString(row.node));
        if (!object || !seen.insert(object).second) continue;
        auto [it, fresh] = nodes.try_emplace(object);
        auto& saved = it->second;
        if (fresh) saved.object.reset(object);
        saved.first=row.firstPerson;
        saved.name=lower(row.node);
        if (!reparent(saved,row,root,id)) {
            nodes.erase(it);
            continue;
        }
        if (fresh) saved.original = object->local;
        else skeleton::observe(saved.original,saved.last,object->local);
        saved.last = saved.original * nodeTransforms::combined(row,target!=nullptr,body::options().scaleMode);
        object->local = saved.last;
        object->Update(update);
    }
    std::erase_if(nodes, [&](const auto& entry) {
        const auto& [node, saved] = entry;
        if (seen.contains(node) || (target && (saved.first!=target->first || saved.name!=lower(target->name)))) return false;
        restore(id,saved,update);
        return true;
    });
    if (nodes.empty()) world->erase(id);
}

}  // namespace orm::plugin
