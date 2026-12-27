// SPDX-License-Identifier: GPL-3.0-or-later
#include "orm/SkeletonBinding.h"
#include "orm/SkeletonDestination.h"
#include "orm/SkeletonExtensions.h"

#include "orm/RigCache.h"
#include "orm/RigRequests.h"
#include <atomic>
#include <thread>
#include <iostream>
#include <memory>
#include <stdexcept>

namespace {
using namespace orm::skeleton;
#define CHECK(...) do { if (!(__VA_ARGS__)) throw std::runtime_error("Failed at " + std::to_string(__LINE__) + " " #__VA_ARGS__); } while (false)

void publishedRigs()
{
    RigRequests requests;
    using Read=RigRequests::Read;
    constexpr RigRequests::Key third{0x14,false,true},hands{0x14,true,true},male{0x14,false,false};
    const auto tables=[](float z) {
        auto base=std::make_shared<Rig>(),extension=std::make_shared<Rig>();
        (*base)["npc"].position.z=z;
        (*extension)["gear"].scale=4;
        RigList result;
        result.add(base);
        result.add(extension);
        return result;
    };
    const auto now=RigRequests::Clock::now();
    auto cold=requests.request(third,1).pending;
    auto t=requests.beginView(third,1,10,"skeleton.nif");
    auto h=requests.beginView(hands,1,20,"first.nif");
    CHECK(t && h && !requests.current(cold,1) && !requests.publish(cold,1,{}));
    CHECK(!requests.request(third,1).pending && !requests.published(t,1));
    CHECK(requests.publishView(t,1,tables(3)) && requests.publishView(h,1,tables(7)));
    CHECK(requests.published(t,1) && !requests.publishView(t,1,tables(4)));
    auto snapshot=requests.request(third,1).view;
    CHECK(snapshot && snapshot->find("npc")->position.z==3 && snapshot->find("gear")->scale==4);
    CHECK(requests.request(third,1,now,Read::main,10,"skeleton.nif").view==snapshot);

    // A main-thread query sees a changed path before the next actor scan.
    auto fresh=requests.request(third,1,now,Read::main,10,"replacement.nif");
    CHECK(!fresh.view && fresh.pending && !requests.published(t,1));
    auto base=std::make_shared<Rig>();
    (*base)["npc"].position.z=12;
    CHECK(requests.publish(fresh.pending,1,base));
    auto worker=requests.request(third,1);
    CHECK(!worker.view && worker.rig && worker.rig->at("npc").position.z==12);
    CHECK(requests.published(h,1) && snapshot->find("npc")->position.z==3);
    // A pending read must not republish the old scene. Reusing the same
    // addresses after unload does not give the earlier ticket ownership.
    t=requests.beginView(third,1,10,"replacement.nif");
    CHECK(!requests.request(third,1).rig);
    auto replace=requests.request(third,1,now,Read::main,11,"replacement.nif");
    CHECK(replace.pending && !requests.publishView(t,1,tables(3)));
    t=requests.beginView(third,1,11,"replacement.nif");
    requests.forget(0x14);
    auto next=requests.beginView(third,1,11,"replacement.nif");
    CHECK(!requests.publishView(t,1,tables(2)) && requests.publishView(next,1,tables(4)));
    CHECK(!requests.published(h,1) && !requests.publish(replace.pending,1,base));
    auto swap=requests.beginView(male,1,11,"male.nif");
    CHECK(!requests.published(next,1) && requests.publishView(swap,1,tables(5)));
    CHECK(!requests.request(male,2).view && !requests.beginView(third,1,12,"old.nif"));
    CHECK(!requests.published(swap,2) && !requests.publishView(swap,2,tables(1)));
    requests.reset();
    // A reader can keep the immutable table while a later scan retires it.
    std::atomic<bool> stop{},valid=true;
    std::atomic<unsigned> reads{};
    const auto initial=requests.beginView(third,2,10,"base.nif");
    CHECK(requests.publishView(initial,2,tables(3)));
    std::jthread reader([&](std::stop_token token) {
        while (!stop && !token.stop_requested()) {
            auto read=requests.request(third,2);
            if (read.view) {
                if (read.view->find("npc")->position.z!=3 || read.view->find("gear")->scale!=4)
                    valid=false;
                ++reads;
            }
        }
    });
    while (!reads) std::this_thread::yield();
    for (unsigned i=0;i<1024;++i) {
        auto ticket=requests.beginView(third,2,10,"base.nif");
        CHECK(requests.publishView(ticket,2,tables(3)));
        if (i%2) requests.forget(0x14);
    }
    stop=true;
    reader.join();
    CHECK(valid && reads);
}

void requestedRigs()
{
    using namespace std::chrono_literals;
    RigRequests cache;
    const auto now=RigRequests::Clock::time_point{};
    const RigRequests::Key third{0x14,false,true},hands{0x14,true,true},other{0x14,false,false};
    auto rig=std::make_shared<Rig>();
    (*rig)["npc"].position.z=12;
    CHECK(!cache.request({},2,now).pending);
    auto original=cache.request(third,2,now).pending;
    CHECK(original && !cache.request(third,2,now).pending);
    auto first=cache.request(hands,2,now).pending;
    auto male=cache.request(other,2,now).pending;
    CHECK(first && male && !cache.publish(original,3,rig,now));
    CHECK(cache.publish(original,2,rig,now) && !cache.publish(original,2,rig,now));
    CHECK(cache.request(third,2,now).rig->at("npc").position.z==12);
    CHECK(!cache.request(hands,2,now).rig);
    CHECK(cache.publish(first,2,{},now) && !cache.request(hands,2,now+500ms).pending);
    CHECK(cache.request(hands,2,now+1s).pending);
    cache.forget(0x14);
    CHECK(!cache.current(male,2) && !cache.publish(male,2,rig,now));
    CHECK(!cache.request(third,2,now).rig);
    auto later=cache.request(third,3,now).pending;
    CHECK(later && !cache.request(third,2,now).pending && cache.current(later,3));
    CHECK(cache.publish(later,3,rig,now));
    CHECK(rig.use_count()==1);
    rig.reset();
    CHECK(cache.request(third,3,now).pending);
    cache.reset();
    for (std::uint32_t i=1;i<=RigRequests::maxPending;++i)
        CHECK(cache.request({i,false,false},3,now).pending);
    CHECK(!cache.request(third,3,now).pending);
    CHECK(!cache.request(third,3,now+1h).pending);
    cache.forget(1);
    auto retry=cache.request(third,3,now+6s).pending;
    CHECK(retry && cache.current(retry,3));
    cache.reset();
    CHECK(!cache.current(retry,3));
    rig=std::make_shared<Rig>();
    for (std::uint32_t i=1;i<=RigRequests::capacity+1;++i) {
        auto ticket=cache.request({i,false,false},3,now).pending;
        CHECK(ticket && cache.publish(ticket,3,rig,now));
    }
    CHECK(cache.request({1,false,false},3,now).pending);
    cache.reset();
    std::atomic<unsigned> claimed{};
    std::vector<std::thread> readers;
    for (int i=0;i<8;++i) readers.emplace_back([&] {
        for (int repeat=0;repeat<1024;++repeat) {
            auto reply=cache.request(third,3,now);
            if (reply.pending) {
                ++claimed;
                cache.publish(reply.pending,3,rig,now);
            }
        }
    });
    for (auto& reader:readers) reader.join();
    CHECK(claimed==1 && cache.request(third,3,now).rig==rig);
    CHECK(rig.use_count()==1);
}

void mainLookup()
{
    using namespace std::chrono_literals;
    RigRequests cache;
    const auto now=RigRequests::Clock::time_point{};
    const RigRequests::Key key{0x14,false,true};
    auto original=std::make_shared<Rig>(),replacement=std::make_shared<Rig>();
    auto pending=cache.request(key,1,now).pending;
    CHECK(cache.publish(pending,1,original,now));
    // The game thread sees a new race before an equipment scan. A cached
    // worker table must not prevent the new selection from taking effect.
    auto fresh=cache.request(key,1,now,RigRequests::Read::main).pending;
    CHECK(fresh && cache.publish(fresh,1,replacement,now));
    CHECK(cache.request(key,1,now).rig==replacement);
    cache.forget(key.reference);
    auto queued=cache.request(key,1,now).pending;
    fresh=cache.request(key,1,now,RigRequests::Read::main).pending;
    CHECK(fresh && !cache.publish(queued,1,original,now));
    CHECK(cache.publish(fresh,1,{},now));
    CHECK(!cache.request(key,1,now+500ms).pending);
    fresh=cache.request(key,1,now+500ms,RigRequests::Read::main).pending;
    CHECK(fresh && cache.publish(fresh,1,replacement,now));
    CHECK(cache.request(key,1,now+500ms).rig==replacement);
    CHECK(!cache.request(key,0,now,RigRequests::Read::main).pending);
    CHECK(cache.request(key,1,now).rig==replacement);
    cache.reset();
    auto failed=cache.request(key,1,now).pending;
    bool threw=false;
    try {cache.attempt(failed,[]{throw std::runtime_error("queue failed");});}
    catch (const std::runtime_error&) {threw=true;}
    CHECK(threw && !cache.current(failed,1));
    auto next=cache.request(key,1,RigRequests::Clock::now()+2s).pending;
    CHECK(next && next.serial!=failed.serial);
    try {cache.attempt(failed,[]{throw std::runtime_error("old job failed");});}
    catch (const std::runtime_error&) {}
    CHECK(cache.current(next,1));
    CHECK(cache.publish(next,1,replacement,now));
}

void templateRecovery()
{
    using namespace std::chrono_literals;
    const auto now=RigCache::Time{};
    RigCache cache;
    RigSources sources;
    sources.add("");
    sources.add("Base.nif");
    sources.add("Extra.nif");
    sources.add("Later.nif");
    auto base=std::make_shared<Rig>(),extra=std::make_shared<Rig>(),later=std::make_shared<Rig>();
    (*base)["root"].scale=1;
    (*extra)["root"].scale=2;
    (*extra)["boot"].scale=3;
    (*later)["heel"].scale=4;
    unsigned tries{},boots{},heels{};
    const auto load=[&](const std::string& path)->std::shared_ptr<const Rig> {
        if (path=="Base.nif") return ++tries==3 ? base : nullptr;
        if (path=="Extra.nif") {++boots;return extra;}
        if (path=="Later.nif") return ++heels==2 ? later : nullptr;
        throw std::runtime_error("unexpected lookup");
    };
    CHECK(sources.due(now));
    sources.update(cache,load,now);
    auto first=sources.snapshot();
    CHECK(cache.loaded()==1);
    CHECK(first.find("root")->scale==2 && first.find("boot")->scale==3 && !first.find("heel"));
    CHECK(!sources.due(now+999ms) && sources.due(now+1s));
    CHECK(!cache.read("BASE.NIF",load,now+300ms).rig && tries==1);
    sources.update(cache,load,now+1s);
    CHECK(!sources.due(now+2999ms) && sources.due(now+3s));
    auto middle=sources.snapshot();
    CHECK(middle.find("root")->scale==2 && middle.find("heel")->scale==4);
    CHECK(boots==1 && tries==2 && heels==2);
    sources.update(cache,load,now+3s);
    CHECK(!sources.due(now+1h));
    auto final=sources.snapshot();
    CHECK(cache.loaded()==3);
    CHECK(final.find("root")->scale==1 && final.find("boot")->scale==3 && final.find("heel")->scale==4);
    CHECK(first.find("root")->scale==2 && !first.find("heel"));
    CHECK(middle.find("root")->scale==2);
    CHECK(cache.read("bAse.NIF",load,now+8s).rig==base && tries==3);
    CHECK(boots==1 && heels==2);

    // Repeated failures use the shared cooldown for the path. A later
    // retry after cache eviction cannot invalidate an active snapshot.
    RigSources missing;
    missing.add("Never.nif");
    unsigned count{};
    const auto absent=[&](const std::string&) {++count;return std::shared_ptr<const Rig>{};};
    for (int i=0;i<=120000;i+=250) {
        const auto t=now+std::chrono::milliseconds(i);
        if (missing.due(t)) missing.update(cache,absent,t);
        CHECK(!cache.read("never.nif",absent,t).rig);
    }
    CHECK(count==8); // 0, 1, 3, 7, 15, 31, 61, 91 seconds.
    for (std::size_t i=0;i<RigCache::capacity*2;++i)
        CHECK(!cache.read(std::to_string(i),absent,now+122s).rig);
    CHECK(!cache.read("base.nif",absent,now+123s).rig);
    CHECK(final.find("root")->scale==1 && first.find("boot")->scale==3);
    CHECK(!RigSources{}.due(now+1h));
}

struct Data : std::enable_shared_from_this<Data> {
    BindingNames names;
    bool invalid{};
};
struct Scene : std::enable_shared_from_this<Scene> {
    std::shared_ptr<Data> block;
    bool reject{};
};
struct Store {
    using Object=Scene;
    using Owner=std::shared_ptr<Scene>;
    using Block=std::shared_ptr<Data>;
    static Owner retain(Object& owner) {return owner.shared_from_this();}
    static Block retain(Data& data) {return data.shared_from_this();}
    static Data* find(Scene& owner) {return owner.block.get();}
    static bool matches(Scene& owner,Data* data) {return find(owner)==data;}
    static bool matchesNames(Data& data,const BindingNames& names) {return data.names==names;}
    static bool read(Data& data,BindingNames& names)
    {
        names=data.names;
        return !data.invalid;
    }
    static bool exclusive(Data& data,std::uint32_t count)
    {
        return data.weak_from_this().use_count()==static_cast<long>(count);
    }
    static Block create(const BindingNames& names)
    {
        auto v=std::make_shared<Data>();
        v->names=names;
        return v;
    }
    static void swapValues(Data& a,Data& b) {a.names.swap(b.names);}
    static void replace(Scene& owner,Data* previous,Data* next)
    {
        CHECK(owner.block.get()==previous);
        if (owner.reject) throw std::runtime_error("Refusing replacement");
        owner.block=next ? next->shared_from_this() : Block{};
    }
};
template<class F>
void rejects(F call)
{
    try {call();}
    catch (const std::exception&) {return;}
    throw std::runtime_error("Expected rejection");
}

void privateData()
{
    auto actor=std::make_shared<Scene>();
    BindingLease<Store> lease;
    lease.update(*actor,{});
    CHECK(!actor->block && !lease.changed());
    for (int i=0;i<2000;++i) {
        lease.update(*actor,BindingNames{"NPC","Tail"});
        CHECK(actor->block && !lease.changed());
        auto* id=actor->block.get();
        lease.update(*actor,BindingNames{"NPC","Hip","hip"});
        CHECK(actor->block.get()==id && actor->block->names==BindingNames{"NPC","Hip"});
        lease.update(*actor,{});
        CHECK(!actor->block && actor.use_count()==1);
    }
    const BindingNames original{"Foreign","Npc","Foreign"};
    actor->block=Store::create(original);
    auto* id=actor->block.get();
    lease.update(*actor,{});
    CHECK(actor->block->names==original);
    lease.update(*actor,BindingNames{"NPC","Tail"});
    CHECK(id==actor->block.get() && actor->block->names==BindingNames{"Foreign","Npc","Foreign","Tail"});
    lease.update(*actor,BindingNames{"NPC"});
    CHECK(id==actor->block.get() && actor->block->names==original);
    lease.update(*actor,BindingNames{"Tail"});
    lease.clear();
    CHECK(id==actor->block.get() && actor->block->names==original && actor->block.use_count()==1);
    actor->block=Store::create({});
    id=actor->block.get();
    lease.update(*actor,BindingNames{"Heel"});
    lease.clear();
    CHECK(id==actor->block.get() && actor->block->names.empty());
}

void sharedData()
{
    auto actor=std::make_shared<Scene>();
    auto other=std::make_shared<Scene>();
    BindingLease<Store> lease;
    auto asset=Store::create({"Existing"});
    actor->block=other->block=asset;
    lease.update(*actor,BindingNames{"NPC"});
    CHECK(actor->block!=asset && other->block==asset && asset->names==BindingNames{"Existing"});
    auto* copy=actor->block.get();
    lease.update(*actor,BindingNames{"Tail"});
    CHECK(actor->block.get()==copy && actor->block->names==BindingNames{"Existing","Tail"});
    lease.clear();
    CHECK(actor->block==asset && other->block==asset);

    // The initially private block is shared between two skeletons later.
    actor->block=Store::create({"Back"});
    lease.update(*actor,BindingNames{"NPC"});
    other->block=actor->block;
    lease.update(*actor,BindingNames{"Head"});
    CHECK(actor->block!=other->block && other->block->names==BindingNames{"Back","NPC"});
    CHECK(actor->block->names==BindingNames{"Back","Head"});
    lease.clear();
    CHECK(actor->block->names==BindingNames{"Back"} && other->block->names==BindingNames{"Back","NPC"});
    actor->block=asset;
    actor->reject=true;
    rejects([&] {lease.update(*actor,BindingNames{"Leg"});});
    CHECK(actor->block==asset && asset->names==BindingNames{"Existing"});
}

void foreignWrites()
{
    auto actor=std::make_shared<Scene>();
    auto other=std::make_shared<Scene>();
    BindingLease<Store> lease;
    actor->block=Store::create({"Original"});
    lease.update(*actor,BindingNames{"NPC","Hand"});
    actor->block->names={"Hand","NPC","Other"};
    CHECK(lease.changed());
    lease.update(*actor,BindingNames{"Foot"});
    CHECK(!lease.changed() && actor->block->names==BindingNames{"Other","Foot"});
    lease.clear();
    CHECK(actor->block->names==BindingNames{"Other"});

    lease.update(*actor,BindingNames{"Tail"});
    actor->block->names.push_back("Tail");
    actor->block->names.push_back("Second");
    lease.update(*other,BindingNames{"Hip"});
    CHECK(actor->block->names==BindingNames{"Other","Tail","Second"});
    CHECK(other->block->names==BindingNames{"Hip"});
    other->block=Store::create({"Substitute"});
    CHECK(lease.changed());
    lease.update(*other,BindingNames{"Hip"});
    CHECK(other->block->names==BindingNames{"Substitute","Hip"});
    other->block=Store::create({"Third"});
    lease.clear();
    CHECK(other->block->names==BindingNames{"Third"});
    lease.update(*other,BindingNames{"Third"});
    other->block.reset();
    CHECK(lease.changed());
    lease.update(*other,BindingNames{"Third"});
    CHECK(other->block->names==BindingNames{"Third"});
    lease.clear();
    CHECK(!other->block);

    // A provider adds a binding to a block first created by this plugin.
    lease.update(*other,BindingNames{"A"});
    other->block->names.push_back("B");
    lease.clear();
    CHECK(other->block->names==BindingNames{"B"});
    auto shared=other->block;
    lease.update(*other,BindingNames{"A"});
    other->block->names.push_back("C");
    lease.clear();
    CHECK(other->block->names==BindingNames{"B","C"} && shared->names==BindingNames{"B"});
}

void invalidData()
{
    auto actor=std::make_shared<Scene>();
    BindingLease<Store> lease;
    actor->block=Store::create({"Active"});
    actor->block->invalid=true;
    rejects([&] {lease.update(*actor,BindingNames{"NPC"});});
    CHECK(actor->block->names==BindingNames{"Active"});
    actor->block=Store::create({""});
    rejects([&] {lease.update(*actor,BindingNames{"NPC"});});
    actor->block=Store::create(BindingNames(4096,"Shared"));
    rejects([&] {lease.update(*actor,BindingNames{"NPC"});});
    CHECK(actor->block->names.size()==4096);
    lease.update(*actor,BindingNames{"SHARED"});
    lease.clear();
    CHECK(actor->block->names.size()==4096);
    rejects([&] {planBindings({}, {},BindingNames{std::string(1025,'x')});});
    rejects([&] {planBindings({}, {},BindingNames{std::string("a\0b",3)});});
}

struct Bone : std::enable_shared_from_this<Bone> {
    explicit Bone(std::string n):name(std::move(n)) {}
    std::string name;
    Bone* parent{};
    std::vector<std::shared_ptr<Bone>> children;
};
struct Tree {
    using Node=Bone;
    using Pointer=std::shared_ptr<Node>;
    static inline unsigned loads{},edits{};
    static inline bool refuse{};
    static Pointer retain(Node* node) {return node->shared_from_this();}
    static Node* parent(Node* node) {return node->parent;}
    static Node* source(Node* node,const std::string& name)
    {
        if (node->name==name) return node;
        for (auto& child:node->children) if (auto* result=source(child.get(),name)) return result;
        return nullptr;
    }
    static Node* target(Node* node,const std::string& name) {return source(node,name);}
    static Pointer load(const Extension& spec)
    {
        ++loads;
        if (spec.path=="missing.nif") return {};
        auto wrapper=std::make_shared<Node>(spec.path);
        auto sourceNode=std::make_shared<Node>(spec.path=="bad.nif" ? "Other" : spec.source);
        sourceNode->parent=wrapper.get();
        wrapper->children.push_back(std::move(sourceNode));
        return wrapper;
    }
    static void attach(Node* parent,Node* child)
    {
        if (refuse) return;
        CHECK(!child->parent);
        child->parent=parent;
        parent->children.push_back(retain(child));
        ++edits;
    }
    static void detach(Node* parent,Node* child)
    {
        CHECK(child->parent==parent);
        child->parent=nullptr;
        CHECK(std::erase(parent->children,retain(child))==1);
        ++edits;
    }
};
// Simulate both a refused operation and an outside change between the two
// calls. The production adapter uses NiNode and also permits geometry leaves.
struct MoveTree : Tree {
    using Object=Node;
    static inline Node* refused{};
    static inline Node* redirected{};
    static inline Node* withdraw{};
    static inline bool rejectDetach{};
    static Node* asNode(Object* o) {return o;}
    static void detach(Node* parent,Object* child)
    {
        if (!rejectDetach) {
            Tree::detach(parent,child);
            if (withdraw) Tree::detach(withdraw->parent,withdraw);
            if (redirected) Tree::attach(redirected,child);
        }
    }
    static void attach(Node* parent,Object* child)
    {
        if (parent!=refused) Tree::attach(parent,child);
    }
};

using Destination=DestinationLease<MoveTree>;

struct Equipment {
    using Ptr=std::shared_ptr<Bone>;
    static Ptr add(const Ptr& parent,const std::string& name)
    {
        auto child=std::make_shared<Bone>(name);
        Tree::attach(parent.get(),child.get());
        return child;
    }
    Ptr root=std::make_shared<Bone>("Third");
    Ptr hand=add(root,"LHand"),other=add(root,"RHand");
    Ptr parent=add(hand,"Slot"),unrelated=add(other,"Slot");
    Ptr item=add(parent,"Sword"),gem=add(item,"Gem");
    Ptr back=add(root,"Back"),hip=add(root,"Hip");
    Destination lease;
    bool move(const Ptr& where={}) {return lease.change(item.get(),root.get(),where.get());}
};

void moves()
{
    Equipment e;
    Tree::edits=0;
    CHECK(e.move(e.parent) && e.lease.owns(e.item.get()));
    CHECK(!e.move(e.item) && !e.move(e.gem) && !Tree::edits);
    CHECK(!e.lease.change(e.root.get(),e.root.get(),e.back.get()));
    const auto other=std::make_shared<Bone>("First");
    CHECK(!e.move(other) && !Tree::edits);
    for (int i=0;i<1000;++i) {
        CHECK(e.move(e.back) && e.move(e.back) && e.move(e.hip));
        CHECK(e.item->parent==e.hip.get());
        CHECK(e.move() && e.move() && e.item->parent==e.parent.get());
    }
    CHECK(Tree::edits==6000 && e.parent.use_count()==2 && e.item.use_count()==2);
    // An external move within the same model wins on release.
    CHECK(e.move(e.back));
    Tree::detach(e.back.get(),e.item.get());
    Tree::attach(e.other.get(),e.item.get());
    CHECK(e.lease.restore(e.item.get()) && e.item->parent==e.other.get());
    CHECK(e.move(e.hip) && e.move() && e.item->parent==e.other.get());
    // The entire destination passes to another model. Never move the item
    // out of its new tree or write a previous model's local transform to it.
    CHECK(e.move(e.back));
    Tree::detach(e.root.get(),e.back.get());
    Tree::attach(other.get(),e.back.get());
    CHECK(!e.lease.owns(e.item.get()) && !e.lease.restore(e.item.get()));
    CHECK(!e.move() && e.item->parent==e.back.get());
    CHECK(e.lease.change(e.item.get(),other.get(),nullptr));
    CHECK(e.lease.owns(e.item.get()) && e.item->parent==e.back.get());
    CHECK(e.lease.change(e.item.get(),other.get(),other.get()));
    CHECK(e.lease.restore(e.item.get()) && e.item->parent==e.back.get());
}

void rerouting()
{
    for (bool release:{false,true}) {
        Equipment e;
        CHECK(e.move(e.back));
        // Replace an entire branch. The other hand has its own Slot.
        Tree::detach(e.root.get(),e.hand.get());
        auto replacement=Equipment::add(Equipment::add(e.root,"LHand"),"Slot");
        CHECK(release ? e.lease.restore(e.item.get()) : e.move());
        CHECK(e.item->parent==replacement.get());
        CHECK(e.parent->children.empty() && e.unrelated->children.empty());
        CHECK(e.lease.restore(e.item.get()) && e.item->parent==replacement.get());
    }
    for (int scenario=0;scenario<7;++scenario) {
        Equipment e;
        auto actor=std::make_shared<Bone>("OtherActor");
        if (scenario==3) Equipment::add(e.hand,"Slot"); // ambiguous when captured
        if (scenario==4) e.hand->name.clear();
        if (scenario==5) e.hand->name=std::string(4096,'A');
        CHECK(e.move(e.back));
        Tree::detach(e.hand.get(),e.parent.get());
        if (scenario==1) Tree::attach(actor.get(),e.parent.get());
        if (scenario==2) {Equipment::add(e.hand,"Slot");Equipment::add(e.hand,"Slot");}
        if (scenario==4 || scenario==5) Equipment::add(e.hand,"Slot");
        if (scenario==6) {Equipment::add(e.hand,"Slot");Equipment::add(e.root,"LHand");}
        CHECK(!e.move() && e.item->parent==e.back.get());
        CHECK(e.parent->children.empty() && e.unrelated->children.empty());
    }
}

void refusedMoves()
{
    Equipment e;
    MoveTree::rejectDetach=true;
    CHECK(!e.move(e.back) && e.item->parent==e.parent.get());
    MoveTree::rejectDetach=false;
    MoveTree::refused=e.back.get();
    CHECK(!e.move(e.back) && e.item->parent==e.parent.get());
    CHECK(e.move(e.hip) && !e.move(e.back) && e.item->parent==e.hip.get());
    CHECK(e.move() && e.item->parent==e.parent.get());
    MoveTree::refused=e.parent.get();
    CHECK(e.move(e.back) && !e.move() && e.item->parent==e.back.get());
    MoveTree::refused=nullptr;
    MoveTree::redirected=e.other.get();
    CHECK(!e.move(e.hip) && e.item->parent==e.other.get());
    MoveTree::redirected=nullptr;
    CHECK(e.move() && e.item->parent==e.other.get());
    MoveTree::withdraw=e.back.get();
    CHECK(!e.move(e.back) && e.item->parent==e.other.get() && !e.back->parent);
    MoveTree::withdraw=nullptr;
    auto bad=std::make_shared<Bone>("Cycle");
    bad->parent=bad.get();
    CHECK(!e.move(bad) && !e.lease.owns(bad.get()));
    bad->parent=nullptr;
    auto deep=e.hand;
    for (int i=1;i<256;++i) deep=Equipment::add(deep,"Deep");
    CHECK(!e.move(deep) && e.item->parent==e.other.get());
    CHECK(e.move(deep->parent->shared_from_this()) && e.lease.owns(e.item.get()) && e.move());
}

using Graph=ExtensionGraph<Tree>;
const Extension tail{"Root","Tail","tail.nif"};
const Extension ribbon{"Tail","Ribbon","ribbon.nif"};
const Extension bell{"Ribbon","Bell","bell.nif"};

void dependencies()
{
    auto root=std::make_shared<Bone>("Root");
    Tree::loads=Tree::edits=0;
    Graph graph;
    const auto now=Graph::Clock::time_point{};
    unsigned restores=0;
    auto restore=[&]{++restores;};
    const std::vector<Extension> reverse{bell,ribbon,tail};
    CHECK(graph.sync(root.get(),reverse,restore,now) && graph.owned().size()==3);
    auto* original=Tree::source(root.get(),"Bell");
    CHECK(original && !graph.changed(root.get(),now));
    for (int i=0;i<500;++i) {
        CHECK(graph.sync(root.get(),reverse,restore,now));
        CHECK(Tree::source(root.get(),"Bell")==original);
    }
    CHECK(Tree::loads==3 && Tree::edits==3 && !restores);
    auto detached=graph.owned()[0].child;
    CHECK(!graph.sync(root.get(),{bell,ribbon},restore,now));
    CHECK(restores==1 && graph.owned().empty() && root->children.empty());
    CHECK(!Tree::source(detached.get(),"Ribbon") && !graph.changed(root.get(),now));
    CHECK(Tree::loads==3 && Tree::edits==6);

    // Another provider supplies a formerly missing target without any
    // equipment or root pointer change. The provider's subtree must stay.
    auto foreign=std::make_shared<Bone>("Tail");
    Tree::attach(root.get(),foreign.get());
    CHECK(graph.changed(root.get(),now));
    CHECK(graph.sync(root.get(),reverse,restore,now) && graph.owned().size()==2);
    CHECK(Tree::loads==5 && !graph.changed(root.get(),now));
    std::vector<std::string> paths;
    graph.visitTemplates([&](auto& path) {paths.push_back(path);});
    CHECK(paths==BindingNames{"bell.nif","ribbon.nif","tail.nif"});
    graph.clear();
    CHECK(foreign->parent==root.get() && foreign->children.empty());
    CHECK(graph.sync(root.get(),{tail},restore,now) && graph.owned().empty());
    Tree::detach(root.get(),foreign.get());
    CHECK(graph.changed(root.get(),now));
    CHECK(graph.sync(root.get(),{tail},restore,now) && graph.owned().size()==1);

    // Replace only the requested source inside an intact template.
    auto wrapper=graph.owned().front().child;
    Tree::detach(wrapper.get(),wrapper->children.front().get());
    CHECK(graph.changed(root.get(),now));
    CHECK(graph.sync(root.get(),{tail},restore,now) && !wrapper->parent);
    CHECK(Tree::source(root.get(),"Tail") && !graph.changed(root.get(),now));
    // A mod moves a subtree. Relinquish it without editing its new parent.
    wrapper=graph.owned().front().child;
    Tree::detach(root.get(),wrapper.get());
    Tree::attach(foreign.get(),wrapper.get());
    CHECK(graph.changed(root.get(),now));
    CHECK(graph.sync(root.get(),{tail},restore,now) && wrapper->parent==foreign.get());
    CHECK(root->children.size()==1 && root->children.front()!=wrapper);
    graph.clear();
    CHECK(root->children.empty() && wrapper->parent==foreign.get());
}

void separateRetries()
{
    using namespace std::chrono_literals;
    auto root=std::make_shared<Bone>("Root");
    const Extension missing{"Root","Missing","missing.nif"};
    const Extension extra{"Root","Badge","badge.nif"};
    const auto now=Graph::Clock::time_point{};
    const auto restore=[]{};
    Graph graph;
    Tree::loads=Tree::edits=0;
    // Rapid equip events force scans even when the timed poll is not due.
    // They cannot spend the retry budget or restart another file's delay.
    for (int i=0;i<128;++i)
        CHECK(!graph.sync(root.get(),{missing},restore,now+1ms*i));
    CHECK(Tree::loads==1 && !graph.changed(root.get(),now+499ms));
    CHECK(!graph.sync(root.get(),{missing,extra},restore,now+499ms));
    CHECK(Tree::loads==2 && graph.owned().size()==1);
    CHECK(graph.changed(root.get(),now+500ms));
    CHECK(!graph.sync(root.get(),{missing,extra},restore,now+500ms));
    CHECK(Tree::loads==3);
    CHECK(!graph.sync(root.get(),{missing},restore,now+501ms));
    CHECK(Tree::loads==3 && graph.owned().empty());
    CHECK(!graph.changed(root.get(),now+1499ms));
    for (const auto delta:{1500ms,3500ms,7500ms}) {
        CHECK(graph.changed(root.get(),now+delta));
        CHECK(!graph.sync(root.get(),{missing},restore,now+delta));
    }
    CHECK(Tree::loads==6 && !graph.changed(root.get(),now+24h));
    // An exhausted, unrelated request cannot suppress a new attachment.
    Tree::refuse=true;
    CHECK(!graph.sync(root.get(),{missing,extra},restore,now+24h));
    Tree::refuse=false;
    CHECK(Tree::loads==7 && graph.owned().empty());
    CHECK(!graph.changed(root.get(),now+24h+499ms));
    CHECK(graph.changed(root.get(),now+24h+500ms));
    CHECK(!graph.sync(root.get(),{missing,extra},restore,now+24h+500ms));
    CHECK(Tree::loads==8 && graph.owned().size()==1);
    CHECK(graph.sync(root.get(),{},restore,now+24h+501ms));
    CHECK(!graph.sync(root.get(),{missing,missing},restore,now+24h+502ms));
    CHECK(Tree::loads==9 && root->children.empty());
    // A replacement parent has its own readiness, even with the same name.
    auto fresh=std::make_shared<Bone>("Root");
    CHECK(graph.changed(fresh.get(),now+24h+503ms));
    CHECK(!graph.sync(fresh.get(),{missing},restore,now+24h+503ms));
    CHECK(Tree::loads==10);
    graph.clear();
    CHECK(!graph.changed(fresh.get(),now+48h));
}

void failures()
{
    auto root=std::make_shared<Bone>("Root");
    Graph graph;
    Tree::loads=0;
    auto now=Graph::Clock::time_point{};
    auto restore=[]{};
    const Extension broken{"Root","Tail","missing.nif"};
    CHECK(!graph.sync(root.get(),{broken},restore,now));
    graph.visitTemplates([](auto&) {throw std::runtime_error("Missing file was published");});
    for (int i=0;i<4;++i) {
        now+=std::chrono::milliseconds((500U<<i)-1);
        CHECK(!graph.changed(root.get(),now));
        now+=std::chrono::milliseconds(1);
        CHECK(graph.changed(root.get(),now));
        CHECK(!graph.sync(root.get(),{broken},restore,now));
    }
    CHECK(Tree::loads==5 && !graph.changed(root.get(),now+std::chrono::hours(24)));
    CHECK(!graph.sync(root.get(),{{"Root","Tail","bad.nif"}},restore,now));
    CHECK(root->children.empty() && graph.changed(root.get(),now+std::chrono::seconds(1)));
    Tree::refuse=true;
    CHECK(!graph.sync(root.get(),{tail},restore,now) && graph.owned().empty());
    Tree::refuse=false;
    CHECK(graph.sync(root.get(),{tail,ribbon},restore,now));
    CHECK(!graph.sync(nullptr,{tail},restore,now));
    CHECK(root->children.empty() && graph.owned().empty());
    CHECK(graph.sync(nullptr,{},restore,now));
    for (int i=0;i<1500;++i) {
        CHECK(graph.sync(root.get(),{ribbon,tail,tail},restore,now));
        CHECK(graph.owned().size()==2 && root->children.size()==1);
        CHECK(graph.sync(root.get(),{},restore,now));
        CHECK(graph.owned().empty() && root->children.empty() && root.use_count()==1);
    }
}
} // namespace

int main()
try {
    publishedRigs();
    requestedRigs();
    mainLookup();
    templateRecovery();
    privateData();
    sharedData();
    foreignWrites();
    invalidData();
    moves();
    rerouting();
    refusedMoves();
    dependencies();
    failures();
    separateRetries();
    std::cout<<"Skeleton binding ownership, destinations, dependencies, retries and 4,500 equipment cycles passed\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
