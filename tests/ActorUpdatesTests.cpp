#include "orm/ActorUpdates.h"
#include "orm/FormTags.h"

#include <algorithm>
#include <chrono>
#include <future>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <tuple>

namespace RE {
class TESForm {public: skee_u32 id;};
}

namespace {
using ID=skee_u32;
using orm::Update;
using IDs=std::vector<ID>;
using Row=std::tuple<Update,ID,bool>;
using Rows=std::vector<Row>;

void check(bool ok,const char* message)
{
    if (!ok) throw std::runtime_error(message);
}

struct Runtime final : orm::UpdateRuntime {
    unsigned faces{},errors{};
    Rows rows;
    const std::thread::id main=std::this_thread::get_id();
    bool reject{};
    std::vector<std::function<void()>> tasks;
    bool mainThread() const noexcept override {return main==std::this_thread::get_id();}
    void defer(std::function<void()> f) override
    {
        if (reject) throw std::runtime_error("queue closed");
        tasks.push_back(std::move(f));
    }
    void requestPlayerFace() override {check(mainThread(),"face on worker"); ++faces;}
    bool apply(Update type,ID form,bool replay) override
    {
        if (!mainThread() || form==123) throw std::runtime_error("invalid actor");
        rows.emplace_back(type,form,replay);
        return form!=42 || (type!=Update::body && type!=Update::overlay);
    }
    void failed(const char*,ID) noexcept override {++errors;}
    void tick()
    {
        auto tasksNow=std::move(tasks);
        tasks.clear();
        for (auto& task:tasksNow) task();
    }
};

IActorUpdateManager* manager{};
std::vector<IDs> history;
bool validEmpty{},nested{},unexpected{};
void record(ID* ids,ID n)
{
    if (n) history.emplace_back(ids,ids+n);
    else {validEmpty=ids==nullptr;history.emplace_back();}
}
void mutate(ID* ids,ID n)
{
    if (n) ids[0]=0;
    manager->UnregisterFlushCallback("alpha");
    manager->UnregisterFlushCallback("other");
    manager->AddOverlayUpdate(9);
    if (nested) manager->Flush();
}
void other(ID*,ID) {unexpected=true;}

struct Listener final : IAddonAttachmentInterface {
    IDs& calls;
    ID id;
    Listener* cancel{};
    Listener(IDs& out,ID key):calls(out),id(key) {}
    void OnAttach(RE::TESObjectREFR*,RE::TESObjectARMO*,RE::TESObjectARMA*,RE::NiAVObject*,bool first,
        RE::NiNode*,RE::NiNode*) override
    {
        calls.push_back(id+(first ? 100U : 0U));
        if (cancel) {
            manager->RemoveInterface(cancel);
            manager->AddInterface(cancel);
        }
        if (id==3) throw std::runtime_error("observer");
    }
};

void exercise()
{
    Runtime runtime;
    orm::ActorUpdates backend(runtime);
    manager=&backend;
    check(manager->GetVersion()==2 && !backend.watching(),"actor update ABI");
    check(manager->RegisterFlushCallback("trace",record) && !manager->RegisterFlushCallback("trace",record) &&
        !manager->RegisterFlushCallback("empty",nullptr),"callback registration");
    manager->RegisterFlushCallback("other",other);
    manager->RegisterFlushCallback("alpha",mutate);
    manager->AddSkinOverrideUpdate(12);
    manager->AddAddonOverrideUpdate(11);
    manager->AddOverlayUpdate(7);
    manager->AddOverlayUpdate(42);
    manager->AddNodeOverrideUpdate(7);
    manager->AddTransformUpdate(42);
    manager->AddBodyUpdate(42);
    manager->AddBodyUpdate(6);
    manager->AddBodyUpdate(6);
    manager->AddBodyUpdate(0);
    manager->AddWeaponOverrideUpdate(10);
    backend.restored(Update::body,6);
    backend.restored(Update::dye,20);
    manager->AddTransformUpdate(30);
    backend.forget(30);
    manager->Flush();
    check(runtime.rows==Rows{{Update::body,6,false},{Update::body,42,false},{Update::transform,42,false},
        {Update::overlay,7,false},{Update::overlay,42,false},{Update::node,7,false},{Update::weapon,10,false},
        {Update::addon,11,false},{Update::skin,12,false},{Update::dye,20,true}},"typed groups");
    check(history==std::vector<IDs>{{6,42,7,10,11,12,20}} && !unexpected && runtime.faces==1,
        "ordered deduplication, isolated form arrays, unregister during flush");
    manager->Flush();
    check(history.back()==IDs{9},"request queued by a callback survived");
    const auto beforeEmpty=runtime.rows;
    manager->Flush();
    check(validEmpty && history.back().empty(),"empty flush");
    check(runtime.faces==3 && runtime.rows==beforeEmpty,
        "empty flush needs a player face request without another body update");

    nested=true;
    manager->RegisterFlushCallback("alpha",mutate);
    manager->AddBodyUpdate(1);
    manager->Flush();
    check(history.back()==IDs{1} && runtime.tasks.size()==1,"recursive flush must be deferred");
    runtime.tick();
    check(history.back()==IDs{9},"recursive request delivered");
    const auto before=history.size();
    std::thread([&]{manager->AddBodyUpdate(99);manager->Flush();}).join();
    check(history.size()==before,"worker did not invoke game callbacks");
    manager->Revert();
    runtime.tick();
    check(history.size()==before,"stale dispatch after revert");
    manager->AddBodyUpdate(123);
    manager->AddBodyUpdate(100);
    std::thread([&]{manager->Flush();}).join();
    manager->UnregisterFlushCallback("trace");
    manager->RegisterFlushCallback("trace",other);
    runtime.tick();
    check(!unexpected && runtime.errors==1,"callback reuse or failed actor interrupted delivery");
    manager->UnregisterFlushCallback("trace");
    manager->RegisterFlushCallback("trace",record);
    runtime.reject=true;
    std::thread([&]{manager->AddTransformUpdate(88);manager->Flush();}).join();
    runtime.reject=false;
    manager->Flush();
    check(history.back()==IDs{88} && runtime.errors==2,"failed queue restored");

    IDs calls;
    Listener first(calls,1),second(calls,2),third(calls,3);
    first.cancel=&second;
    manager->AddInterface(&first);
    manager->AddInterface(&third);
    manager->AddInterface(&second);
    manager->AddInterface(&third);
    check(backend.watching(),"missing observers");
    orm::interop::UpdateManager& interop=backend;
    interop.OnAttach(nullptr,nullptr,nullptr,nullptr,true,nullptr,nullptr);
    first.cancel=nullptr;
    interop.OnAttach(nullptr,nullptr,nullptr,nullptr,false,nullptr,nullptr);
    check(calls==IDs{101,103,1,3,2} && runtime.errors==4,"observer order, exceptions and lifetime");
    calls.clear();
    backend.notifyAttachment(nullptr,nullptr,nullptr,nullptr,false,nullptr,nullptr,
        [&] { return calls.empty(); });
    check(calls==IDs{1} && runtime.errors==4,"later listener received a retired part");
    backend.notifyAttachment(nullptr,nullptr,nullptr,nullptr,true,nullptr,nullptr,[] {return false;});
    check(calls==IDs{1},"delivered stale part");
    manager->RemoveInterface(&first);
    manager->RemoveInterface(&second);
    manager->RemoveInterface(&third);
    check(!backend.watching(),"leaked observers");

    std::vector<std::jthread> senders;
    for (unsigned i=0;i<6;++i) senders.emplace_back([&] {
        for (ID n=1000;n<5000;++n) {
            manager->AddTransformUpdate(n);
            manager->AddBodyUpdate(n);
        }
    });
    senders.clear();
    manager->Flush();
    check(history.back().size()==4000 && std::ranges::is_sorted(history.back()),"concurrent requests lost");
}

unsigned retriggers{};
void repeat(ID*,ID)
{
    ++retriggers;
    manager->AddBodyUpdate(42);
    manager->Flush();
}
void nestedEmpty(ID*,ID) {++retriggers;manager->Flush();}
void workerRegistration(ID*,ID)
{
    // A client may wait for a worker using an unrelated subscription.
    std::thread worker([] {
        check(manager->RegisterFlushCallback("worker",other),"worker registration failed");
        check(manager->UnregisterFlushCallback("worker"),"worker removal failed");
    });
    worker.join();
}
orm::ActorUpdates* activeBackend{};
void unload(ID*,ID) {activeBackend->forget(77);}


// A client can change its own registration while equipping another
// part. Re-registering must not bypass recursion protection.
void attachmentRecursion()
{
    Runtime runtime;
    orm::ActorUpdates updates(runtime);
    struct Observer final : IAddonAttachmentInterface {
        orm::ActorUpdates& owner;
        unsigned count{};
        explicit Observer(orm::ActorUpdates& updates):owner(updates) {}
        void OnAttach(RE::TESObjectREFR* ref,RE::TESObjectARMO* armor,RE::TESObjectARMA* addon,
            RE::NiAVObject* mesh,bool first,RE::NiNode* skeleton,RE::NiNode* root) override
        {
            ++count;
            owner.RemoveInterface(this);
            owner.AddInterface(this);
            if (count<32) owner.OnAttach(ref,armor,addon,mesh,first,skeleton,root);
        }
    } observer(updates);
    updates.AddInterface(&observer);
    for (unsigned n=1;n<=1024;++n) {
        updates.OnAttach(nullptr,nullptr,nullptr,nullptr,false,nullptr,nullptr);
        check(observer.count==n,"re-registering an active observer bypassed recursion protection");
    }
    updates.RemoveInterface(&observer);
    check(!updates.watching() && runtime.errors==0,"reentrant observer state leaked");
}

void unloading()
{
    Runtime runtime;
    orm::ActorUpdates backend(runtime);
    activeBackend=&backend;
    manager=&backend;
    history.clear();
    manager->RegisterFlushCallback("trace",record);
    // The task is already owned by SKSE when a transient actor leaves.
    std::thread([&]{
        manager->AddTransformUpdate(76);
        manager->AddBodyUpdate(77);
        manager->Flush();
    }).join();
    backend.forget(77);
    manager->AddBodyUpdate(77);
    runtime.tick();
    check(history==std::vector<IDs>{{76}} && runtime.rows==Rows{{Update::transform,76,false}},
          "deferred delivery retained an unloaded actor");
    manager->Flush();
    check(history.back()==IDs{77},"a replacement actor inherited cancellation");
    manager->RegisterFlushCallback("earlier",unload);
    manager->AddBodyUpdate(77);
    manager->AddBodyUpdate(78);
    manager->Flush();
    check(history.back()==IDs{78},"later callback got a released actor");
    manager->UnregisterFlushCallback("earlier");
    activeBackend=nullptr;
}
// One delayed dispatch can accumulate several client requests. A listener
// that registered between them must see the successful part it subscribed to.
std::vector<IDs> laterHistory,lastHistory;
void laterRecord(ID* ids,ID n)
{
    if (n) laterHistory.emplace_back(ids,ids+n);
    else laterHistory.emplace_back();
}
void lastRecord(ID* ids,ID n)
{
    if (n) lastHistory.emplace_back(ids,ids+n);
    else lastHistory.emplace_back();
}
void accumulate(ID*,ID)
{
    manager->UnregisterFlushCallback("prepare");
    manager->AddBodyUpdate(10);
    manager->AddBodyUpdate(20);
    manager->AddTransformUpdate(42);
    manager->Flush();
    manager->RegisterFlushCallback("later",laterRecord);
    manager->AddBodyUpdate(20);
    manager->AddOverlayUpdate(42); // fails, even though the earlier transform succeeded
    manager->AddSkinOverrideUpdate(30);
    manager->AddSkinOverrideUpdate(10); // reported later for the new subscription
    manager->Flush();
    manager->RegisterFlushCallback("last",lastRecord);
    manager->AddBodyUpdate(40);
    manager->AddTransformUpdate(50);
    manager->Flush();
}

void subscriptions()
{
    Runtime runtime;
    orm::ActorUpdates backend(runtime);
    manager=&backend;
    history.clear();
    unexpected=false;
    manager->RegisterFlushCallback("prepare",accumulate);
    manager->RegisterFlushCallback("original",record);
    std::thread([&]{manager->AddTransformUpdate(1);manager->Flush();}).join();
    check(backend.pending()==orm::ActorUpdates::Counts{0,1},"issued transform diagnostic");
    runtime.tick();
    check(history==std::vector<IDs>{{1}} && laterHistory.empty() && lastHistory.empty(),
          "client saw requests submitted before registration");
    manager->RegisterFlushCallback("after",other);
    backend.forget(50);
    check(backend.pending()==orm::ActorUpdates::Counts{3,1,1,0,0,0,2},"deferred counts or removed actor");
    backend.poll();
    check(backend.pending()==orm::ActorUpdates::Counts{},"dispatch left pending entries");
    check(history.back()==IDs{10,20,40,42,30} && !unexpected && runtime.faces==2 && runtime.rows.size()==8,
          "merged update order, duplication or actor removal");
    check(laterHistory==std::vector<IDs>{{20,40,10,30}},
          "new client lost its own later updates or inherited a successful earlier group");
    check(lastHistory==std::vector<IDs>{{40}},"last client saw the wrong actor list");
    backend.AddAddonOverrideUpdate(40);
    backend.AddAddonOverrideUpdate(40);
    backend.AddWeaponOverrideUpdate(41);
    backend.AddNodeOverrideUpdate(42);
    backend.restored(Update::dye,43);
    check(backend.pending()==orm::ActorUpdates::Counts{0,0,0,1,1,1,0,1},"coalesced pending counts");
    backend.Revert();
    check(backend.pending()==orm::ActorUpdates::Counts{},"revert left pending entries");
}

void attachmentGeneration()
{
    Runtime runtime;
    orm::ActorUpdates backend(runtime);
    IDs calls;
    Listener listener(calls,1);
    backend.AddInterface(&listener);
    // The scene check can race with a world change. Its true result alone is
    // insufficient to authorize a callback on the old set of pointers.
    backend.notifyAttachment(nullptr,nullptr,nullptr,nullptr,false,nullptr,nullptr,[&] {
        std::thread([&] {backend.Revert();}).join();
        return true;
    });
    backend.RemoveInterface(&listener);
    check(calls.empty(),"attachment notification survived a world change during validation");
}

// Two clients can each remove the other from a callback. Check that no
// callbacks overlap without actually deadlocking an unfixed test process.
std::promise<void> flushEntry;
void concurrentFlush(ID*,ID) {flushEntry.set_value();}
void differentClients()
{
    Runtime runtime;
    orm::ActorUpdates backend(runtime);
    manager=&backend;
    struct Cross final : IAddonAttachmentInterface {
        std::promise<void> entered;
        bool overlapped{};
        void OnAttach(RE::TESObjectREFR*,RE::TESObjectARMO*,RE::TESObjectARMA*,RE::NiAVObject*,bool,
                      RE::NiNode*,RE::NiNode*) override
        {
            auto flush=flushEntry.get_future();
            entered.set_value();
            overlapped=flush.wait_for(std::chrono::milliseconds(100))==std::future_status::ready;
            manager->UnregisterFlushCallback("cross");
        }
    } observer;
    backend.AddInterface(&observer);
    backend.RegisterFlushCallback("cross",concurrentFlush);
    backend.AddBodyUpdate(55);
    auto ready=observer.entered.get_future();
    std::thread notify([&] { backend.OnAttach(nullptr,nullptr,nullptr,nullptr,false,nullptr,nullptr); });
    ready.wait();
    manager->Flush();
    notify.join();
    backend.RemoveInterface(&observer);
    check(!observer.overlapped && !backend.watching() && !runtime.errors,
          "concurrent client invocations could block each other's removal");
}

void stability()
{
    Runtime runtime;
    orm::ActorUpdates backend(runtime);
    manager=&backend;
    check(manager->RegisterFlushCallback("repeat",repeat),"cannot set up recurring client");
    manager->AddBodyUpdate(1);
    manager->Flush();
    runtime.tick();
    check(retriggers==2 && runtime.tasks.empty(),"recurring client refilled game queue");
    for (unsigned i=0;i<2000;++i) {
        backend.poll();
        check(retriggers==3+i && runtime.tasks.empty(),"more than one dispatch per input pulse");
    }
    manager->Revert();
    backend.poll();
    check(retriggers==2002,"callback survived generation change");
    manager->UnregisterFlushCallback("repeat");
    manager->RegisterFlushCallback("empty",nestedEmpty);
    manager->RegisterFlushCallback("manager",workerRegistration);
    manager->Flush();
    backend.poll();
    check(retriggers==2003 && runtime.tasks.empty(),"empty recursive flush repeated");
    check(!runtime.errors,"unexpected failed dispatch");
}

RE::TESForm form{7},missing{8};
void tags()
{
    orm::FormTags impl{[](RE::TESForm* f){return f->id;},[](ID i){return i==7 ? &form : nullptr;}};
    IFormTagInterface& api=impl;
    RE::TESForm invalid{0},secondInvalid{0};
    check(!api.AddTag(&invalid,"A") && !api.HasTag(&secondInvalid,"A") &&
          api.AddPartTag(0,"Misc","Miscellaneous") && api.HasPartTag(0,"Misc"),
          "zero form identity must not alias another form or suppress part type zero");
    check(api.GetVersion()==1 && api.AddTag(&form,"Zulu") && !api.AddTag(&form,"zulu") &&
        api.AddTag(&form,"A") && api.AddTag(&missing,"B") && api.HasTag(&form,"a"),"form tag identity");
    check(api.AddPartTag(1,"Hair","H") && api.AddPartTag(1,"A","Alpha") &&
        api.AddPartTag(1,"HAIR","Hair styles") && api.HasPartTag(1,"hair"),"relabel");
    api.Revert();
    check(api.HasTags(&form) && api.HasPartTags(1),"metadata must survive a game load");
    struct Visitor final : IFormTagInterface::TagVisitor,IFormTagInterface::PartTagVisitor,
        IFormTagInterface::FormVisitor {
        IFormTagInterface& api;
        std::vector<std::string> names;
        orm::FormTags::Labels labels;
        IDs forms;
        explicit Visitor(IFormTagInterface& service):api(service){}
        void Visit(RE::TESForm* f) override {forms.push_back(f->id);}
        void Visit(const char* tag) override {names.emplace_back(tag);api.RemoveTag(&form,tag);}
        void Visit(const char* name,const char* label) override {labels.emplace_back(name,label);}
    } visitor(api);
    api.GetForms(visitor);
    api.GetTags(&form,visitor);
    api.GetPartTags(1,visitor);
    check(visitor.forms==IDs{7} && visitor.names==std::vector<std::string>{"Zulu","A"} &&
        !api.HasTags(&form),"snapshot visitors");
    check(visitor.labels==orm::FormTags::Labels{{"HAIR","Hair styles"},{"A","Alpha"}} &&
        api.RemovePartTag(1,"hair") && !api.HasPartTag(1,"Hair") && !api.RemovePartTag(1,"hair"),
        "part order and removal");
}
}  // namespace

int main()
try {
    exercise();
    attachmentRecursion();
    unloading();
    subscriptions();
    attachmentGeneration();
    differentClients();
    stability();
    tags();
    return 0;
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
