#include "GameQueue.h"
#include "obm/WeightPair.h"
#include "orm/AttachmentRig.h"
#include "orm/AttachmentProvider.h"
#include "orm/LatentStack.h"
#include "Services.h"
#include "Visuals.h"
#include <RE/N/NiIntegerExtraData.h>
#include <bit>
#include <RE/N/NiBooleanExtraData.h>
#include "body/Body.h"
#include "orm/Face.h"
#include "orm/interop/LegacyObjects.h"
#include "orm/Text.h"
#include <RE/N/NativeLatentFunction.h>

#include <cstdio>
#include <set>

namespace orm::plugin::services {
namespace {

using Object = RE::NiAVObject;
using Node = RE::NiNode;
using Ref = RE::TESObjectREFR*;
constexpr auto holderName = "NiAttachments [NiOA]";
constexpr auto marker = "OpenRaceMenuBackend.Attachment";

float effectiveWeight(RE::TESObjectREFR& ref)
{
    const auto* actor=ref.As<RE::Actor>();
    const auto* base=actor ? actor->GetActorBase() : nullptr;
    auto value=ref.GetWeight();
    if (base && base->faceNPC) {
        // Leveled NPCs inherit weight from the root face template. Limit
        // traversal in case a plugin supplies a cycle.
        unsigned depth=0;
        while (base->faceNPC && depth<128) {base=base->faceNPC; ++depth;}
        if (base->faceNPC) throw std::runtime_error("Invalid face template chain");
        value=base->weight;
    }
    if (!std::isfinite(value)) throw std::runtime_error("Invalid actor weight");
    return std::clamp(value/100.F,0.F,1.F);
}

Node* viewRoot(Ref ref,bool first)
{
    auto* root=ref ? ref->Get3D(first) : nullptr;
    return root ? root->AsNode() : nullptr;
}
Node* anchor(Ref ref, bool first)
{
    return orm::attachments::holderParent(viewRoot(ref,first));
}

Object* child(Node* root, const char* name)
{
    if (!root || !name) return nullptr;
    for (const auto& obj : root->children) if (obj && obj->name == name) return obj.get();
    return nullptr;
}

RE::NiPointer<Node> load(std::string_view file)
{
    if (file.empty() || file.size() > 1024 || !file.ends_with(".nif") ||
        file.find_first_of(":*?\"<>|") != file.npos ||
        std::ranges::any_of(file,[](unsigned char c) {return c < 32;})) return {};
    for (auto part : split(file,'\\')) if (part.empty() || part.ends_with('.')) return {};
    RE::NiPointer<Node> source;
    RE::BSModelDB::DBTraits::ArgsType flags{};
    RE::BSModelDB::Demand(std::string(file).c_str(),source,flags);
    return source;
}

void connect(RE::BSGeometry* original, RE::BSGeometry* shape, Node* view, Node* holder)
{
    auto& runtime = shape->GetGeometryRuntimeData();
    auto* old = original->GetGeometryRuntimeData().skinInstance.get();
    auto* skin = runtime.skinInstance.get();
    if (!old && !skin) return;
    if (!old || !skin || !skin->skinData || !old->skinData || skin==old ||
        old->skinData->GetBoneCount()!=skin->skinData->GetBoneCount()) {
        throw std::runtime_error("Invalid attachment skin or bone count");
    }
    // ApplyVertexDiff can subsequently edit the clone even when weight is
    // 100 or there is no paired model. Dynamic positions live separately
    // from the copied skin partition. Never hold two dynamic locks at once.
    auto* source=original->AsDynamicTriShape();
    auto* target=shape->AsDynamicTriShape();
    if (source || target) {
        const auto buffer=[](RE::BSDynamicTriShape& tri) {
            auto& runtime=tri.GetDynamicTrishapeRuntimeData();
            RE::BSSpinLockGuard guard(runtime.lock);
            const auto size=std::size_t(tri.GetTrishapeRuntimeData().vertexCount)*16;
            if (!size || size!=runtime.dataSize || !runtime.dynamicData)
                throw std::runtime_error("Invalid dynamic attachment positions");
            return std::pair{runtime.dynamicData,size};
        };
        if (!source || !target) throw std::runtime_error("Attachment clone changed shape type");
        const auto [from,size]=buffer(*source);
        const auto [to,bytes]=buffer(*target);
        if (size!=bytes || !obm::privatePositions(to,from,size))
            throw std::runtime_error("Shared or incomplete dynamic attachment clone");
    }
    orm::attachments::bindBones<Object>(view,holder,*old,*skin,skin->skinData->GetBoneCount());
}

// All engine references below belong to one synchronous game-thread call.
struct AttachmentScene {
    using ID=RE::FormID;
    using Held=RE::NiPointer<Object>;
    RE::NiPointer<RE::TESObjectREFR> actor;
    RE::NiPointer<Node> view,root,holder;
    ID id{};
    bool first{},created{};

    static bool mainThread() {return isGameThread();}
    static std::uint64_t world() {return stateGeneration();}
    static Ref find(ID id) {return RE::TESForm::LookupByID<RE::TESObjectREFR>(id);}
    static void defer(std::function<void()> fn) {postGame(std::move(fn));}
    static void failure(const char* step,ID id) noexcept
    {
        SKSE::log::warn("Attachment {} failed for {:08X}",step,id);
    }
    static void refresh(ID id) {requestRefresh(id);}
    static ID stamp(Object* object)
    {
        auto* mark=object ? object->GetExtraData(marker) : nullptr;
        auto* tag=mark ? netimmerse_cast<RE::NiIntegerExtraData*>(mark) : nullptr;
        return tag ? std::bit_cast<ID>(tag->value) : 0;
    }

    AttachmentScene(Ref ref,bool firstPerson,bool create) : first(firstPerson)
    {
        if (!ref || ref->IsDeleted() || !ref->GetFormID()) return;
        actor=ref->GetHandle().get();
        if (actor.get()!=ref) return;
        id=ref->GetFormID();
        view.reset(viewRoot(ref,first));
        root.reset(orm::attachments::holderParent(view.get()));
        if (!sameView()) return;
        auto* existing=child(root.get(),holderName);
        if (existing) holder.reset(existing->AsNode());
        else if (create) {
            holder.reset(Node::Create());
            if (!holder) throw std::runtime_error("Cannot allocate attachment holder");
            holder->name=holderName;
            const RE::NiPointer<RE::NiBooleanExtraData> tag{RE::NiBooleanExtraData::Create(marker,true)};
            if (!tag || !holder->AddExtraData(tag.get())) throw std::runtime_error("Cannot mark attachment holder");
            created=true;
        }
    }

    bool sameView() const
    {
        auto* ref=actor.get();
        if (!ref || !root || !view || ref->IsDeleted() || find(id)!=ref ||
            viewRoot(ref,first)!=view.get() || anchor(ref,first)!=root.get()) return false;
        auto* owner=view->GetUserData();
        if (owner && owner!=ref && owner->IsActor()) return false;
        return orm::attachments::inView<Object>(ref->Get3D(false),ref->Get3D(true),first,view.get(),root.get());
    }
    bool hasHolder() const
    {
        auto* ref=find(id);
        return ref && !ref->IsDeleted() && child(anchor(ref,first),holderName);
    }
    bool live() const
    {
        return holder && sameView() && holder->parent==root.get() && child(root.get(),holderName)==holder.get();
    }
    bool available() const
    {
        if (!created) return live();
        return holder && !holder->parent && sameView() && !child(root.get(),holderName);
    }
    Held named(const char* name) const
    {
        auto* object=child(holder.get(),name);
        if (object && object->parent!=holder.get()) throw std::runtime_error("Invalid attachment parent");
        return Held{object};
    }
    std::vector<Held> marked(ID value) const
    {
        std::vector<Held> result;
        for (const auto& group:holder->children)
            if (group && stamp(group.get())==value) result.push_back(group);
        return result;
    }
    bool containsMark(ID value) const
    {
        return std::ranges::any_of(holder->children,[&](const auto& obj){return obj && stamp(obj.get())==value;});
    }
    void link()
    {
        if (created && available()) root->AttachChild(holder.get(),true);
    }
    bool insert(Object* group)
    {
        if (!group || group->parent || !live()) return false;
        holder->AttachChild(group,true);
        return group->parent==holder.get();
    }
    bool remove(Object* group)
    {
        if (!group || !live() || group->parent!=holder.get()) return false;
        holder->DetachChild(group);
        return !group->parent;
    }
    void prune()
    {
        if (!live() || std::ranges::any_of(holder->children,[](const auto& entry){return bool(entry);})) return;
        auto* extra=holder->GetExtraData(marker);
        auto* tag=extra ? netimmerse_cast<RE::NiBooleanExtraData*>(extra) : nullptr;
        if (tag && tag->data) root->DetachChild(holder.get());
    }
    Held prepare(const char* path,const char* name,const std::set<std::string>& omit,ID mark)
    {
        auto file = face::pathKey(path);
        auto source = load(file);
        if (!source) throw std::runtime_error("Cannot load attachment NIF");
        RE::NiPointer<Node> low;
        const auto weight=effectiveWeight(*actor);
        if (weight < 1 && file.ends_with("_1.nif")) {
            file[file.size()-5] = '0';
            low = load(file);
        }
        RE::NiPointer<Node> group{Node::Create()};
        if (!group) throw std::runtime_error("Cannot allocate attachment");
        group->name = name;
        const RE::NiPointer<RE::NiIntegerExtraData> tag{
            RE::NiIntegerExtraData::Create(marker,std::bit_cast<std::int32_t>(mark))};
        if (!tag || !group->AddExtraData(tag.get())) throw std::runtime_error("Cannot mark attachment");
        std::vector<RE::BSGeometry*> shapes;
        RE::BSVisit::TraverseScenegraphGeometries(source.get(),[&](RE::BSGeometry* shape) {
            if (shape && !omit.contains(lower(shape->name.c_str()))) shapes.push_back(shape);
            return RE::BSVisit::BSVisitControl::kContinue;
        });
        if (shapes.empty() || shapes.size() > 4096) throw std::runtime_error("No usable attachment shapes");
        std::map<std::string,RE::BSGeometry*> partners;
        if (low) {
            RE::BSVisit::TraverseScenegraphGeometries(low.get(),[&](RE::BSGeometry* shape) {
                if (shape && !shape->name.empty()) {
                    auto [row,unique]=partners.try_emplace(lower(shape->name.c_str()),shape);
                    if (!unique && row->second!=shape) row->second=nullptr;
                }
                return RE::BSVisit::BSVisitControl::kContinue;
            });
        }
        for (auto* shape : shapes) {
            RE::NiPointer<RE::NiObject> copy{shape->Clone()};
            auto* mesh = copy ? copy->AsGeometry() : nullptr;
            if (!mesh || mesh == shape || mesh->parent) throw std::runtime_error("Cannot isolate attachment shape");
            connect(shape,mesh,view.get(),holder.get());
            if (low && !mesh->name.empty()) {
                if (auto match=partners.find(lower(mesh->name.c_str()));match!=partners.end()) {
                    if (!match->second) throw std::runtime_error("Ambiguous attachment weight partner");
                    try {
                        body::blendAttachment(*match->second,*shape,*mesh,weight);
                    } catch (const obm::WeightMismatch& e) {
                        SKSE::log::warn("Keeping high-weight attachment {} shape {}. {}",
                            path,mesh->name.c_str(),e.what());
                    }
                }
            }
            group->AttachChild(mesh,true);
            if (mesh->parent!=group.get()) throw std::runtime_error("Cannot attach cloned shape");
        }
        if (auto* tri=source->GetExtraData("BODYTRI")) group->AddExtraData(tri);
        return Held{group};
    }
    void update(Object* object)
    {
        RE::NiUpdateData data{};
        object->Update(data);
    }
    void morph(Object* object)
    {
        if (auto* current=actor->As<RE::Actor>()) body::api().ApplyVertexDiff(current,object,false);
    }
    void apply(Object* object)
    {
        visuals::applyObject(actor.get(),object,first,nullptr,nullptr,true);
    }
};

orm::attachments::Provider<AttachmentScene> service;

namespace jobs = orm::attachments;
using VM = RE::BSScript::Internal::VirtualMachine;
using Str = RE::BSFixedString;
jobs::Queue queue;

jobs::Status waiting(VM* vm,std::uint32_t stack,bool detach,jobs::Invocation& call)
{
    const auto status=jobs::waitingForMesh<RE::BSSpinLockGuard>(vm,stack,detach,&call);
    if (status==jobs::Status::wrongFunction)
        SKSE::log::warn("Papyrus stack {} no longer waits for NiOverride.{}",stack,detach ? "DetachMesh" : "AttachMesh");
    return status;
}

struct LegacyBridge {
    // The raw SKSE callback pointer is the same interface CommonLib wraps.
    struct Source final : jobs::legacy::Input {
        const SKSE::SerializationInterface* io;
        explicit Source(SKSESerializationInterface* raw)
            : io(reinterpret_cast<const SKSE::SerializationInterface*>(raw)) {}
        bool read(void* out,std::uint32_t count) override {return io->ReadRecordData(out,count)==count;}
        std::uint32_t resolve(std::uint32_t saved) override
        {
            // Resolve dynamic references at execution, after form loading.
            if ((saved>>24)==0xFF) return saved;
            RE::FormID current{};
            if (io->ResolveFormID(saved,current)) return current;
            SKSE::log::warn("Saved mesh operation has unresolved reference {:08X}",saved);
            return 0;
        }
    };
    static bool save(SKSESerializationInterface* raw,std::string_view bytes)
    {
        return reinterpret_cast<const SKSE::SerializationInterface*>(raw)->WriteRecordData(
            bytes.data(),static_cast<std::uint32_t>(bytes.size()));
    }
    static jobs::Queue& queue() {return attachmentQueue();}
    static void conflict(std::uint32_t stack) noexcept
    {
        SKSE::log::warn("Skipped saved mesh operation with different arguments on stack {}",stack);
    }
    static void invalid(const char* type,std::uint32_t version) noexcept
    {
        SKSE::log::warn("Rejected invalid or unsupported SKSE object {} v{}",type,version);
    }
    static std::optional<jobs::Request> arguments(std::uint32_t stack,bool detach,jobs::Invocation& call)
    {
        auto* vm=VM::GetSingleton();
        if (!vm || !isGameThread() || waiting(vm,stack,detach,call)!=jobs::Status::ready) return {};
        std::array<RE::BSScript::Variable,6> args{};
        if (!jobs::copyArguments<RE::BSSpinLockGuard>(*vm,stack,detach,args,&call)) return {};
        auto request=jobs::decodeArguments<RE::TESObjectREFR>(args,stack,detach);
        if (waiting(vm,stack,detach,call)!=jobs::Status::ready) return {};
        return request;
    }
    static bool fail(VMValue& result,std::uint32_t stack,bool detach,jobs::Invocation& call) noexcept
    {
        auto* vm=VM::GetSingleton();
        SKSE::log::warn("Cannot recover saved mesh data or accept another operation for stack {}",stack);
        if (waiting(vm,stack,detach,call)!=jobs::Status::ready) return false;
        reinterpret_cast<RE::BSScript::Variable&>(result).SetBool(false);
        return true;
    }
};

bool execute(const jobs::Request& job)
{
    auto* ref = job.ref ? RE::TESForm::LookupByID<RE::TESObjectREFR>(job.ref) : nullptr;
    if (!ref || ref->IsDeleted()) return false;
    if (job.remove) return service.DetachMesh(ref,job.name.c_str(),job.first);
    std::vector<const char*> filter;
    for (const auto& name : job.filter) filter.push_back(name.c_str());
    Object* out{};
    char error[512]{};
    if (service.AttachMesh(ref,job.path.c_str(),job.name.c_str(),job.first,job.replace,filter.data(),
        static_cast<skee_u32>(filter.size()),out,error,sizeof(error))) return true;
    SKSE::log::warn("AttachMesh failed on {:08X} for {}: {}",job.ref,job.name,error);
    return false;
}

class JobRuntime final : public jobs::Runtime {
public:
    jobs::Status probe(const jobs::Request& job,jobs::Invocation& call) override
    {
        const auto status=confirm(job,call);
        if (status!=jobs::Status::ready) return status;
        auto* ref=job.ref ? RE::TESForm::LookupByID<RE::TESObjectREFR>(job.ref) : nullptr;
        if (!ref || ref->IsDeleted()) return jobs::Status::failed;
        return anchor(ref,job.first) ? jobs::Status::ready : jobs::Status::noSkeleton;
    }
    bool run(const jobs::Request& job) override {return execute(job);}
    jobs::Status confirm(const jobs::Request& job,jobs::Invocation& call) override
    {
        if (!isGameThread()) return jobs::Status::waitingForVM;
        const auto status=jobs::waitingForRequest<RE::BSSpinLockGuard,RE::TESObjectREFR,RE::BSScript::Variable>(
            VM::GetSingleton(),job,&call);
        if (status==jobs::Status::wrongRequest) LegacyBridge::conflict(job.stack);
        return status;
    }
    void resume(const jobs::Request& job,bool value,jobs::Invocation& call) override
    {
        auto* vm=VM::GetSingleton();
        if (!vm || confirm(job,call)!=jobs::Status::ready) return;
        vm->ReturnLatentResult(job.stack,value);
        SKSE::log::debug("Returned attachment result {} to stack {}",value,job.stack);
    }
    void abandoned(RE::VMStackID stack) override
    {
        SKSE::log::warn("Discarded attachment without a matching Papyrus wait on stack {}",stack);
    }
} runner;

bool start(jobs::Request job)
{
    auto* tasks=SKSE::GetTaskInterface();
    if (!tasks) return false;
    auto ticket=queue.start(std::move(job));
    if (!ticket) return false;
    try {
        postGame([id=*ticket] {queue.step(id,runner);});
        return true;
    } catch (...) {
        queue.cancel(*ticket);
        return false;
    }
}

bool attach(VM*,RE::VMStackID stack,RE::StaticFunctionTag*,Ref ref,bool first,Str path,Str name,
    bool replace,std::vector<Str> filter)
{
    jobs::Request job{stack,ref ? ref->GetFormID() : 0,first,false,replace,path.c_str(),name.c_str(),{}};
    for (const auto& s : filter) job.filter.emplace_back(s.c_str());
    return start(std::move(job));
}
bool detach(VM*,RE::VMStackID stack,RE::StaticFunctionTag*,Ref ref,bool first,Str name)
{
    return start({stack,ref ? ref->GetFormID() : 0,first,true,false,"",name.c_str(),{}});
}

// This CommonLib revision's latent adapter assigns the GetRawType functor
// itself. The ordinary long callback already packs both the start flag
// and our eventual result as Bool, so only its latent bit needs changing.
template<class F>
bool bindLatentBool(const char* method,const char* script,RE::BSScript::IVirtualMachine* vm,F* callback)
{
    struct Latent final : RE::NativeFunction<F> {
        Latent(const char* name,const char* type,F* f) : RE::NativeFunction<F>(name,type,f)
        {
            this->_isLatent = true;
        }
    };
    return vm->BindNativeMethod(new Latent(method,script,callback));
}
}  // namespace

IAttachmentInterface& attachments() {return service;}
bool tracksAttachments(RE::FormID id) {return service.tracks(id);}
void releaseAttachments(RE::FormID id) {service.forget(id);}
bool registerAttachments(RE::BSScript::IVirtualMachine* vm)
{
    if (auto* api=SKSE::GetObjectInterface(); api && api->Version()>=SKSE::ObjectInterface::kVersion) {
        auto& registry=api->GetObjectRegistry();
        const auto attaching=jobs::legacy::install<LegacyBridge,false>(registry);
        const auto detaching=jobs::legacy::install<LegacyBridge,true>(registry);
        SKSE::log::info("Registered SKSE mesh save readers: attach={}, detach={}",attaching,detaching);
    } else SKSE::log::warn("SKSE object registry unavailable for legacy mesh operations");
    return bindLatentBool("AttachMesh", "NiOverride", vm,attach) &&
        bindLatentBool("DetachMesh", "NiOverride", vm,detach);
}

jobs::List pendingAttachments() {return queue.snapshot();}
jobs::Queue& attachmentQueue() {return queue;}
void cancelAttachments() {queue.restore({});}
void resetAttachments()
{
    cancelAttachments();
    // A queued ID lookup from a departing save could find the new
    // character's attachments. Only detach a scene we can visit now.
    if (isGameThread()) service.Revert();
    else service.abandonWorld();
}
void pollAttachments() {queue.poll(runner);}
void resumeAttachments()
{
    const auto count=queue.snapshot().size();
    if (!count) return;
    SKSE::log::info("Resuming {} saved mesh attachment requests",count);
    postGame([expected=stateGeneration()] {
        if (expected==stateGeneration()) pollAttachments();
    });
}
}  // namespace orm::plugin::services
