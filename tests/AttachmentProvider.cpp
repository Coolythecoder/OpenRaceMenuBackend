// SPDX-License-Identifier: GPL-3.0-or-later
#include "DebugReports.h"
#include "interop/AttachmentWire.h"
#include "orm/NativeAPI.h"
#include "orm/AttachmentProvider.h"

#include <array>
#include <functional>
#include <memory>
#include <thread>

namespace {
AttachmentTrace trace;
bool fail(AttachmentFault op)
{
    if (trace.fault!=op) return false;
    trace.fault=AttachmentFault::none;
    return true;
}
}
namespace RE {
class TESObjectREFR {
public:
    std::uint32_t id;
};
class NiAVObject : public std::enable_shared_from_this<NiAVObject> {
public:
    NiAVObject(std::string n,std::uint32_t epoch) : name(std::move(n)),mark(epoch) {++trace.live;}
    ~NiAVObject() {--trace.live;}
    std::string name;
    std::uint32_t mark;
};
}

namespace {
using ID=std::uint32_t;
using Ref=RE::TESObjectREFR*;
using Object=RE::NiAVObject;
using Held=std::shared_ptr<Object>;
struct Root {
    std::vector<Held> children;
    bool ours{true};
};
RE::TESObjectREFR player{20},npc{256};
std::array<std::shared_ptr<Root>,4> roots;
std::vector<std::function<void()>> queue;
const auto mainID=std::this_thread::get_id();
std::uint64_t generation=10;
orm::Interfaces interfaces;

struct Scene {
    ID id{};
    std::shared_ptr<Root> holder;
    std::shared_ptr<Root>* slot{};
    bool created{};

    static std::uint64_t world() {return generation;}
    static bool mainThread() {return std::this_thread::get_id()==mainID;}
    static Ref find(ID key) {return key==player.id ? &player : key==npc.id ? &npc : nullptr;}
    static void failure(const char*,ID) noexcept {++trace.failures;}
    static void defer(std::function<void()> fn) {queue.push_back(std::move(fn));}
    static ID stamp(Object* object) {return object ? object->mark : 0;}
    static void refresh(ID) {++trace.refreshes;}
    Scene(Ref ref,bool first,bool create)
    {
        if (!mainThread()) throw std::runtime_error("Worker scene access");
        if (ref!=&player && ref!=&npc) return;
        id=ref->id;
        slot=&roots[(ref==&npc ? 2:0)+(first ? 1:0)];
        holder=*slot;
        if (!holder && create) {
            holder=std::make_shared<Root>();
            created=true;
        }
    }
    bool available() const {return created ? slot && !*slot : live();}
    bool live() const {return hasHolder() && *slot==holder;}
    bool hasHolder() const {return slot && *slot;}
    Held named(const char* name) const
    {
        if (holder) for (auto& c:holder->children) if (c->name==name) return c;
        return {};
    }
    std::vector<Held> marked(ID epoch) const
    {
        std::vector<Held> selected;
        for (const auto& c:holder->children) if (c->mark==epoch) selected.push_back(c);
        return selected;
    }
    bool containsMark(ID epoch) const {return !marked(epoch).empty();}
    void prune()
    {
        if (live() && holder->ours && holder->children.empty()) slot->reset();
    }
    Held prepare(const char* path,const char* name,const std::set<std::string>& omit,ID epoch)
    {
        ++trace.preparations;
        if (std::string_view(path)!="source.nif" || omit.contains("body"))
            throw std::runtime_error("Shape cannot be prepared");
        if (omit.contains("boots")) ++trace.filtered;
        return std::make_shared<Object>(name,epoch);
    }
    void link() {if (created && !fail(AttachmentFault::link)) *slot=holder;}
    bool insert(Object* object)
    {
        if (!live() || fail(AttachmentFault::insert)) return false;
        holder->children.push_back(object->shared_from_this());
        return true;
    }
    bool remove(Object* object)
    {
        return live() && std::erase_if(holder->children,[&](auto& c){return c.get()==object;})==1;
    }
    void update(Object*)
    {
        if (fail(AttachmentFault::update)) throw std::runtime_error("Rejected update");
        ++trace.updates;
    }
    void morph(Object*)
    {
        ++trace.morphs;
        if (auto callback=std::exchange(trace.onMorph,nullptr)) callback();
        if (fail(AttachmentFault::morph)) throw std::runtime_error("Rejected morph");
    }
    void apply(Object*)
    {
        if (fail(AttachmentFault::material)) throw 1;
        ++trace.materials;
    }
};
orm::attachments::Provider<Scene> provider;
} // namespace

extern "C" __declspec(dllexport) AttachmentTrace* attachmentProbe(InterfaceExchangeMessage* message)
{
    test_support::stderrReports();
    trace.player=&player;
    trace.npc=&npc;
    interfaces.provide("Attachment",provider);
    return interfaces.exchange(static_cast<std::uint32_t>(InterfaceExchangeMessage::kMessage_ExchangeInterface),
                               message,sizeof(*message)) ? &trace : nullptr;
}

extern "C" __declspec(dllexport) void attachmentState(Ref ref,bool first,const char* name,AttachmentState* out)
{
    Scene view(ref,first,false);
    *out={};
    out->tracked=provider.tracks(view.id);
    out->deferred=static_cast<unsigned>(queue.size());
    if (!view.live()) return;
    out->holder=true;
    out->group=view.named(name).get();
    for (const auto& group:view.holder->children)
        if (!group->mark) ++out->others;
        else ++out->marked;
}

extern "C" __declspec(dllexport) void attachmentWorld(bool abandon,bool foreign)
{
    if (abandon) {
        provider.abandonWorld();
        ++generation;
        roots={};
    }
    if (foreign) {
        auto& root=roots[0];
        if (!root) {
            root=std::make_shared<Root>();
            root->ours=false;
        }
        root->children.push_back(std::make_shared<Object>("Other",0));
    }
}

extern "C" __declspec(dllexport) void attachmentUnload(Ref ref)
{
    for (bool first:{false,true}) {
        Scene view(ref,first,false);
        if (view.slot) view.slot->reset();
    }
    provider.forget(ref->id);
}

extern "C" __declspec(dllexport) void attachmentTick()
{
    auto tasks=std::exchange(queue,{});
    for (const auto& task:tasks) task();
}
