#include "SkeletonRuntime.h"
#include "EquipmentView.h"
#include "GameQueue.h"
#include "body/Body.h"
#include "Resources.h"
#include "orm/RigCache.h"
#include "orm/RigRequests.h"
#include "orm/SkeletonBinding.h"
#include "orm/SkeletonExtensions.h"
#include "orm/AttachmentRig.h"
#include "orm/Text.h"

#include <mutex>

#include <chrono>
#include <cstring>
#include <set>
#include <unordered_set>

namespace orm::plugin::equipment {
namespace {
using Object=RE::NiAVObject;
using Node=RE::NiNode;
using Strings=RE::NiStringsExtraData;
using ID=RE::FormID;
using namespace skeleton;

bool strings(Strings& block,std::vector<std::string>& names,std::size_t limit);

struct BindingStore {
    using Object=RE::NiAVObject;
    using Owner=RE::NiPointer<Object>;
    using Block=RE::NiPointer<Strings>;
    static Owner retain(Object& owner) {return Owner{&owner};}
    static Block retain(Strings& data) {return Block{&data};}
    static Strings* find(Object& owner)
    {
        auto* record=owner.GetExtraData("BNDT");
        auto* data=record ? netimmerse_cast<Strings*>(record) : nullptr;
        if (record && !data) throw std::invalid_argument("Unexpected BNDT type");
        return data;
    }
    static bool matches(Object& owner,Strings* data) {return owner.GetExtraData("BNDT")==data;}
    static bool matchesNames(Strings& data,const BindingNames& names)
    {
        if (data.size!=names.size() || (data.size && !data.value)) return false;
        for (std::size_t i=0;i<names.size();++i) {
            if (!data.value[i] || strnlen(data.value[i],1025)!=names[i].size() ||
                std::memcmp(data.value[i],names[i].data(),names[i].size())) return false;
        }
        return true;
    }
    static bool read(Strings& data,BindingNames& names) {return strings(data,names,4096);}
    static bool exclusive(Strings& data,std::uint32_t expected) {return data.GetRefCount()==expected;}
    static Block create(const BindingNames& names)
    {
        if (names.empty()) {
            Block data{RE::NiExtraData::Create<Strings>()};
            if (data) {data->name="BNDT";data->size=0;data->value=nullptr;}
            return data;
        }
        std::vector<RE::BSFixedString> values;
        values.reserve(names.size());
        for (const auto& name:names) values.emplace_back(name.c_str());
        return Block{Strings::Create("BNDT",values)};
    }
    static void swapValues(Strings& a,Strings& b)
    {
        std::swap(a.size,b.size);
        std::swap(a.value,b.value);
    }
    static void replace(Object& owner,Strings* old,Strings* data)
    {
        if (!matches(owner,old) || (old && !owner.RemoveExtraData(old)))
            throw std::runtime_error("BNDT owner changed");
        if (data && !owner.AddExtraData(data)) {
            if (old) owner.AddExtraData(old);
            throw std::runtime_error("Could not attach BNDT");
        }
    }
};

struct Part {
    RE::NiPointer<Object> clone;
    ID item,addon;
    bool operator==(const Part&) const = default;
};
struct Signature {
    Object* scene{};
    Node* root{};
    ID race{};
    std::string model;
    bool female{};
    std::vector<Part> parts;
    bool operator==(const Signature&) const = default;
};
struct ExtensionScene {
    using Node=RE::NiNode;
    using Pointer=RE::NiPointer<Node>;
    static Pointer retain(Node* parent) {return Pointer{parent};}
    static Node* parent(Node* child) {return child->parent;}
    static Object* source(Node* parent,const std::string& name)
    {
        return parent->GetObjectByName(name.c_str());
    }
    static Node* target(Node* root,const std::string& name)
    {
        auto* object=source(root,name);
        return object ? object->AsNode() : nullptr;
    }
    static Pointer load(const Extension& spec)
    {
        Pointer source;
        RE::BSModelDB::DBTraits::ArgsType flags{};
        RE::BSModelDB::Demand(spec.path.c_str(),source,flags);
        if (!source) return {};
        RE::NiPointer<RE::NiObject> copy{source->Clone()};
        auto* node=copy ? copy->AsNode() : nullptr;
        return node && node!=source.get() ? Pointer{node} : Pointer{};
    }
    static void attach(Node* parent,Node* child)
    {
        parent->AttachChild(child,false);
        if (child->parent!=parent) return;
        RE::NiUpdateData update{};
        update.flags.set(RE::NiUpdateData::Flag::kDirty,RE::NiUpdateData::Flag::kDisableCollision);
        child->Update(update);
    }
    static void detach(Node* parent,Node* child) {parent->DetachChild(child);}
};
RigRequests requested;
struct View {
    Signature signature;
    std::vector<Part> order;
    RE::NiPointer<Object> scene;
    RE::NiPointer<Node> root;
    BindingLease<BindingStore> binding;
    ExtensionGraph<ExtensionScene> extensions;
    RigSources sources;
    RigRequests::Ticket published;
    bool needsPublication() const
    {
        return signature.scene && !requested.published(published,stateGeneration());
    }
    bool changed() const {return binding.changed() || extensions.changed(root.get());}
    Nodes nodes;
};
struct ActorState {
    std::array<View,2> views;
    bool warned{};
};
std::recursive_mutex sceneLock;

struct Manager {
    RigCache templates;
    std::map<ID,ActorState> actors;
    std::size_t cursor{};
    ID sweep{};
    std::chrono::steady_clock::time_point next{};
};
Manager& manager()
{
    static auto* value=new Manager;
    return *value;
}

std::shared_ptr<const Rig> loadTemplate(const std::string& path)
{
    try {
        if (auto bytes=resource("meshes\\"+path,32U*1024*1024)) return std::make_shared<Rig>(readRig(*bytes));
    } catch (const std::exception& e) {
        SKSE::log::warn("Cannot read skeleton template {}: {}",path,e.what());
    }
    return {};
}

std::shared_ptr<const Rig> readTemplate(const std::string& path)
{
    return manager().templates.read(path,loadTemplate).rig;
}

std::string rootModel(RE::TESObjectREFR& ref,bool first,bool female)
{
    const char* path=nullptr;
    if (auto* actor=ref.As<RE::Actor>()) {
        if (first) {
            auto* settings=RE::GameSettingCollection::GetSingleton();
            auto* setting=settings ? settings->GetSetting("sFirstPersonSkeleton") : nullptr;
            if (setting && setting->GetType()==RE::Setting::Type::kString) path=setting->GetString();
        }
        if (!path || !*path) {
            auto* race=actor->GetRace();
            if (!race) {
                auto* npc=actor->GetActorBase();
                if (npc) race=npc->GetRace();
            }
            if (race) path=race->skeletonModels[female].GetModel();
        }
    } else if (auto* base=ref.GetBaseObject()) {
        if (auto* model=base->As<RE::TESModel>()) path=model->GetModel();
    }
    if (!path || strnlen(path,513)>512) return {};
    return modelPath(path).value_or("");
}

RigRequests::Ticket beginRig(Subject key,bool first,const Signature& signature)
{
    return requested.beginView({key.id,first,key.female},stateGeneration(),
        reinterpret_cast<std::uintptr_t>(signature.scene),signature.model);
}

void publishRig(RigRequests::Ticket ticket,View& view)
{
    if (!ticket) return;
    // Resource loads can trigger an invalidation or another inspection.
    // Keep the sources local until this ticket wins publication.
    auto sources=view.sources;
    sources.update(manager().templates,loadTemplate);
    if (requested.publishView(ticket,stateGeneration(),sources.snapshot())) {
        view.sources=std::move(sources);
        view.published=ticket;
    }
}

void rememberRig(RigRequests::Ticket ticket,View& view)
{
    view.sources={};
    if (view.signature.scene) {
        view.sources.add(view.signature.model);
        view.extensions.visitTemplates([&](const auto& path) {view.sources.add(path);});
    }
    publishRig(ticket,view);
}

Signature capture(RE::Actor& actor,bool first)
{
    Signature out;
    if (first && !actor.IsPlayerRef()) return out;
    auto* third=actor.Get3D1(false);
    auto* hands=actor.IsPlayerRef() ? actor.Get3D1(true) : nullptr;
    auto* scene=first ? hands : third;
    if (!localObject(&actor,scene) || (first && scene==third)) return out;
    out.scene=scene;
    if (auto* race=actor.GetRace()) out.race=race->GetFormID();
    out.female=subject(actor).female;
    out.model=rootModel(actor,first,out.female);
    out.root=scene->AsNode();
    EquipmentView biped(actor,first);
    if (!biped) return out;
    if (biped->root) out.root=biped->root;
    for (const auto& slot:biped->objects) {
        if (!slot.item || !biped.accepts(slot)) continue;
        const ID addon=slot.addon && slot.item->Is(RE::FormType::Armor) ? slot.addon->GetFormID() : 0;
        out.parts.push_back({slot.partClone,slot.item->GetFormID(),addon});
    }
    return out;
}

// Read untrusted mesh metadata without casting unrelated extra data types.
template<class T>
T* extra(Object* node,const RE::BSFixedString& key)
{
    auto* record=node->GetExtraData(key);
    return record ? netimmerse_cast<T*>(record) : nullptr;
}
bool strings(Strings& block,std::vector<std::string>& names,std::size_t limit)
{
    if (block.size>limit || (!block.value && block.size)) return false;
    for (std::uint32_t i=0;i<block.size;++i) {
        const auto* value=block.value[i];
        if (!value || strnlen(value,1025)>1024) return false;
        names.emplace_back(value);
    }
    return true;
}

struct Scanner {
    bool transforms;
    bool malformed{};
    Object* binding{};
    std::unordered_set<Object*> seen,skip;
    Plan plan;

    void read(Object* start,bool extensions,bool findBinding=false)
    {
        if (!start) return;
        std::vector<Object*> stack{start};
        while (!stack.empty()) {
            auto* obj=stack.back();
            stack.pop_back();
            if (!obj || skip.contains(obj) || !seen.insert(obj).second) continue;
            if (seen.size()>32768) throw std::length_error("Excessive skeleton object count");
            if (obj->GetExtraDataSize()) {
                Metadata metadata;
                if (findBinding && !binding && extra<Strings>(obj,"BNDT")) binding=obj;
                if (extensions) {
                    if (auto* ext=extra<Strings>(obj,"EXTN")) {
                        std::vector<std::string> values;
                        if (!strings(*ext,values,384) || !metadata.extend(values)) malformed=true;
                    }
                }
                if (transforms) {
                    if (auto* sdta=extra<RE::NiStringExtraData>(obj,"SDTA")) {
                        if (!sdta->value || !metadata.read({sdta->value,strnlen(sdta->value,1024*1024+1)})) malformed=true;
                    }
                    if (auto* offset=extra<RE::NiFloatExtraData>(obj,"HH_OFFSET"))
                        if (!metadata.heel(offset->value)) malformed=true;
                }
                plan.add(metadata);
            }
            if (auto* node=obj->AsNode()) {
                const auto& children=node->children;
                if (children.size()+stack.size()>32768) throw std::length_error("Excessive skeleton children");
                for (std::size_t i=children.size();i>0;--i)
                    if (auto& child=children[static_cast<std::uint16_t>(i-1)]) stack.push_back(child.get());
            }
        }
    }
};

void clear(View& view)
{
    try {view.binding.clear();}
    catch (const std::exception& e) {SKSE::log::warn("Cannot restore skeleton binding: {}",e.what());}
    view.extensions.clear();
    view={};
}

void sync(ID id,View& view,Signature next,bool first,bool& warned)
{
    if (view.signature.scene!=next.scene || view.signature.root!=next.root ||
        view.signature.race!=next.race || view.signature.model!=next.model || view.signature.female!=next.female) {
        if (view.scene) releaseTransforms(id);
        clear(view);
    }
    if (!next.scene) return;
    view.scene.reset(next.scene);
    view.root.reset(next.root);
    reconcile<Part>(view.order,next.parts);
    Scanner scan{body::options().equippableTransforms};
    for (auto& edge:view.extensions.owned()) scan.skip.insert(edge.child.get());
    for (auto& part:view.order) scan.skip.insert(part.clone.get());
    scan.read(next.scene,true,true);
    scan.read(next.root,true,true);
    for (auto& part:view.order) {
        scan.skip.erase(part.clone.get());
        scan.read(part.clone.get(),true);
    }
    const bool loaded=view.extensions.sync(view.root.get(),scan.plan.extensions,[&] {releaseTransforms(id);});
    // A template can carry SDTA. Its own EXTN cannot keep its parent alive.
    scan.skip.clear();
    for (auto& edge:view.extensions.owned()) scan.read(edge.child.get(),false);
    if (!warned && (scan.malformed || !loaded)) {
        SKSE::log::warn("Actor {:08X}: invalid skeleton metadata {}, unresolved EXTN {}",
            id,scan.malformed,!loaded);
        warned=true;
    }
    try {
        if (scan.transforms) view.binding.update(*(scan.binding ? scan.binding : view.scene.get()),scan.plan.names());
        else view.binding.clear();
    } catch (const std::exception& e) {
        if (!warned) SKSE::log::warn("Actor {:08X}: {}",id,e.what());
        warned=true;
    }
    if (view.nodes!=scan.plan.nodes) {
        SKSE::log::info("Actor {:08X}: equipment bindings {} -> {} on {} {} skeleton, {} extensions",
            id,view.nodes.size(),scan.plan.nodes.size(),next.female ? "female" : "male",
            first ? "first-person" : "third-person",view.extensions.owned().size());
    }
    view.nodes=std::move(scan.plan.nodes);
    view.signature=std::move(next);
}

void resolveRig(RigRequests::Ticket ticket)
{
    requested.attempt(ticket,[&] {
        if (!requested.current(ticket,stateGeneration())) return;
        std::scoped_lock guard(sceneLock);
        if (!requested.current(ticket,stateGeneration())) return;
        std::shared_ptr<const Rig> rig;
        const auto& k=ticket.key;
        auto* target=RE::TESForm::LookupByID<RE::TESObjectREFR>(k.reference);
        if (target && !target->IsDeleted()) {
            const auto path=rootModel(*target,k.first,k.female);
            if (!path.empty()) rig=readTemplate(path);
        }
        requested.publish(ticket,stateGeneration(),rig);
    });
}

void check(RE::Actor& actor)
{
    const auto id=actor.GetFormID();
    if (!id || actor.IsDeleted() || !actor.Get3D1(false)) return;
    auto& cache=manager().actors;
    auto it=cache.find(id);
    if (it==cache.end() || capture(actor,false)!=it->second.views[0].signature ||
        capture(actor,true)!=it->second.views[1].signature ||
        it->second.views[0].changed() || it->second.views[1].changed() ||
        it->second.views[0].needsPublication() || it->second.views[1].needsPublication()) {
        requestSkeleton(id,it==cache.end());
        return;
    }
    // A resource can become available without any change to the actor.
    // Retry missing files only, leaving bindings and live bones alone.
    const auto now=RigCache::Clock::now();
    for (bool first:{false,true}) {
        auto& view=it->second.views[first];
        if (view.sources.due(now))
            publishRig(beginRig({id,view.signature.female},first,view.signature),view);
    }
}
} // namespace

std::size_t cachedSkeletons()
{
    std::scoped_lock guard(sceneLock);
    return manager().templates.loaded();
}

bool baseTransform(RE::TESObjectREFR& ref,bool first,bool female,std::string_view name,RE::NiTransform& out)
try {
    if (name.empty() || name.size()>1024) return false;
    const RigRequests::Key key{ref.GetFormID(),first,female};
    const auto world=stateGeneration();
    const auto lookup=lower(name);
    const bool main=isGameThread();
    // Never resolve a base form, acquire a resource or inspect 3D on a worker.
    const auto model=main ? rootModel(ref,first,female) : std::string{};
    const auto scene=main ? reinterpret_cast<std::uintptr_t>(ref.Get3D1(first)) : 0;
    std::optional<Local> result;
    using Read=RigRequests::Read;
    auto reply=requested.request(key,world,RigRequests::Clock::now(),main ? Read::main : Read::worker,scene,model);
    if (reply.view) {
        result=reply.view->find(lookup);
    } else {
        // The caller may have a different sex, a non-actor model or a
        // just-loaded actor before the initial equipment scan.
        const auto ticket=reply.pending;
        if (main) {
            requested.attempt(ticket,[&] {
                std::scoped_lock guard(sceneLock);
                if (world!=stateGeneration()) return;
                reply.rig=model.empty() ? nullptr : readTemplate(model);
                if (ticket && !requested.publish(ticket,stateGeneration(),reply.rig)) reply.rig.reset();
            });
        } else if (ticket) {
            requested.attempt(ticket,[ticket] {postGame([ticket] {resolveRig(ticket);});});
        }
        if (reply.rig) {
            if (const auto it=reply.rig->find(lookup);it!=reply.rig->end()) result=it->second;
        }
    }
    if (!result || world!=stateGeneration()) return false;
    out.translate={result->position.x,result->position.y,result->position.z};
    out.scale=result->scale;
    for (int i=0;i<9;++i) out.rotate.entry[i/3][i%3]=result->rotation[i];
    return true;
} catch (const std::exception& e) {
    SKSE::log::warn("Base transform lookup: {}",e.what());
    return false;
}

void inspect(RE::Actor& actor,bool force)
{
    std::scoped_lock scene(sceneLock);
    auto key=subject(actor);
    if (!key.id || actor.IsDeleted()) return;
    auto& state=manager().actors[key.id];
    for (bool first:{false,true}) {
        auto& view=state.views[first];
        auto next=capture(actor,first);
        if (force || next!=view.signature || view.changed() || view.needsPublication()) {
            const auto ticket=beginRig(key,first,next);
            sync(key.id,view,std::move(next),first,state.warned);
            rememberRig(ticket,view);
        }
    }
    applyBindings(key,state.views[0].nodes,state.views[1].nodes);
}

void invalidateTemplates(ID id)
{
    if (!id) return;
    requested.forget(id);
}

void release(ID id)
{
    std::scoped_lock scene(sceneLock);
    invalidateTemplates(id);
    auto& actors=manager().actors;
    auto it=actors.find(id);
    if (it==actors.end()) return;
    for (auto& view:it->second.views) clear(view);
    actors.erase(it);
    clearBindings(id);
}

void leaveScene()
{
    requested.reset();
    std::scoped_lock scene(sceneLock);
    while (!manager().actors.empty()) {
        const auto id=manager().actors.begin()->first;
        releaseTransforms(id);
        release(id);
    }
}

void reset()
{
    std::scoped_lock scene(sceneLock);
    requested.reset();
    // Revert may run on the loading thread. Do not traverse a departing scene.
    retireCollection(manager().actors);
    manager()={};
}

void poll()
{
    std::scoped_lock scene(sceneLock);
    auto& state=manager();
    const auto now=std::chrono::steady_clock::now();
    if (now<state.next) return;
    state.next=now+std::chrono::milliseconds(250);
    if (auto* player=RE::PlayerCharacter::GetSingleton()) check(*player);
    if (auto* processes=RE::ProcessLists::GetSingleton()) {
        auto& visible=processes->highActorHandles;
        for (std::size_t n=0;n<std::min<std::size_t>(8,visible.size());++n) {
            if (state.cursor>=visible.size()) state.cursor=0;
            auto actor=visible[static_cast<std::uint32_t>(state.cursor++)].get();
            if (actor && !actor->IsPlayerRef()) check(*actor);
        }
    }
    // Some 3D changes have no matching object unload notification.
    const auto count=std::min<std::size_t>(state.actors.size(),8);
    for (std::size_t n=0;n<count && !state.actors.empty();++n) {
        auto it=state.actors.upper_bound(state.sweep);
        if (it==state.actors.end()) it=state.actors.begin();
        state.sweep=it->first;
        auto* actor=RE::TESForm::LookupByID<RE::Actor>(state.sweep);
        if (!actor || actor->IsDeleted() || !actor->Get3D1(false)) {
            releaseTransforms(state.sweep);
            release(state.sweep);
        }
    }
}

} // namespace orm::plugin::equipment
