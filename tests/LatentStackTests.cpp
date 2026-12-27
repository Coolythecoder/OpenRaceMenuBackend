// SPDX-License-Identifier: GPL-3.0-or-later
#include "orm/LatentStack.h"

#include <iostream>
#include <functional>
#include <map>
#include <memory>
#include <stdexcept>

namespace {
using namespace orm::attachments;
using ID=std::uint32_t;
void check(bool value) {if (!value) throw std::runtime_error("Latent stack ownership");}

struct Guard {
    bool& owned;
    explicit Guard(bool& active):owned(active) {check(!owned);owned=true;}
    ~Guard() {owned=false;}
};
struct Function {
    bool* lock{};
    bool native{true},global{true};
    std::string owner="NiOverride",method="AttachMesh";
    unsigned count{6};
    bool GetIsNative() const {check(lock && !*lock);return native;}
    bool GetIsStatic() const {return global;}
    const auto& GetObjectTypeName() const {return owner;}
    const auto& GetName() const {return method;}
    unsigned GetParamCount() const {return count;}
};
struct Ref {
    ID id{0xfe123fed};
    bool deleted{};
    ID GetFormID() const {return id;}
    bool IsDeleted() const {return deleted;}
};
struct Slot {
    enum class Type { kNone,kObject,kBool,kString,kNoneArray,kStringArray,kIntArray };
    Type kind{Type::kNone};
    Ref* actor{};
    bool state{};
    std::string text;
    std::shared_ptr<std::vector<Slot>> elements;
    bool IsObject() const {return kind==Type::kObject;}
    bool IsBool() const {return kind==Type::kBool;}
    bool IsString() const {return kind==Type::kString;}
    std::function<void()> unpacked;
    template<class T> T Unpack() const {check(IsObject());if (unpacked) unpacked();return actor;}
    bool GetBool() const {check(IsBool());return state;}
    std::string_view GetString() const {check(IsString());return text;}
    const Slot& GetType() const {return *this;}
    Type GetRawType() const {return kind;}
    const auto& GetArray() const {return elements;}
};
struct Page {
    const void* frame{};
    bool IsInRange(const void* x) const {return x==frame;}
};
struct Entry {std::shared_ptr<Page> page;};
struct Stack;
struct Frame {
    Stack* parent{};
    std::shared_ptr<Function> owningFunction{};
    unsigned size{6},reads{};
    std::array<Slot,6> slots{};
    const Slot& GetStackFrameVariable(unsigned index,unsigned page) {
        check(*owningFunction->lock && page==1 && index<size);
        ++reads;
        return slots.at(index);
    }
};
struct Stack {
    ID stackID{52},frames{1};
    Frame* top{};
    std::vector<Entry> pages;
};
struct VM {
    bool runningStacksLock{};
    std::map<ID,std::shared_ptr<Stack>> allRunningStacks,waitingLatentReturns;
};

void identity()
{
    VM vm;
    auto s=std::make_shared<Stack>();
    auto f=std::make_shared<Function>();
    f->lock=&vm.runningStacksLock;
    Frame frame{s.get(),f};
    auto test=[&](Status expected,bool remove=false) {
        check(waitingForMesh<Guard>(&vm,52,remove)==expected);
        check(!vm.runningStacksLock);
    };
    check(waitingForMesh<Guard>(static_cast<VM*>(nullptr),52,false)==Status::waitingForVM);
    test(Status::notSuspended);
    vm.waitingLatentReturns.emplace(52,s);
    test(Status::notSuspended);
    vm.allRunningStacks.emplace(52,s);
    test(Status::notSuspended);
    s->top=&frame;
    test(Status::ready);
    test(Status::wrongFunction,true);
    f->owner="NIOvERRide"; f->method="dEtAcHmEsH"; f->count=3;
    test(Status::ready,true);
    test(Status::wrongFunction);
    f->native=false;test(Status::wrongFunction,true);f->native=true;
    f->global=false;test(Status::wrongFunction,true);f->global=true;
    f->count=2;test(Status::wrongFunction,true);f->count=3;
    f->owner="Other";test(Status::wrongFunction,true);f->owner="NiOverride";
    f->method="DetachMeshExtra";test(Status::wrongFunction,true);f->method="DetachMesh";
    s->frames=0;test(Status::notSuspended,true);s->frames=1;
    s->stackID=99;test(Status::notSuspended,true);s->stackID=52;
    frame.parent=nullptr;test(Status::notSuspended,true);frame.parent=s.get();
    frame.owningFunction.reset();test(Status::notSuspended,true);frame.owningFunction=f;
    vm.allRunningStacks[52]=std::make_shared<Stack>();
    test(Status::notSuspended,true);
    vm.allRunningStacks[52]=s;
    const auto captured=waitingFunction<Guard>(vm,52);
    vm.waitingLatentReturns.clear();vm.allRunningStacks.clear();frame.owningFunction.reset();
    check(captured==f && captured->GetIsNative());
    test(Status::notSuspended,true);
}

void arguments()
{
    VM vm;
    auto stack=std::make_shared<Stack>();
    vm.waitingLatentReturns.emplace(52,stack);
    vm.allRunningStacks.emplace(52,stack);
    auto function=std::make_shared<Function>();
    function->lock=&vm.runningStacksLock;
    Frame frame{stack.get(),function};
    stack->top=&frame;
    Ref actor;
    using Type=Slot::Type;
    auto& slots=frame.slots;
    slots[0].kind=Type::kObject;slots[0].actor=&actor;
    slots[1].kind=Type::kBool;slots[1].state=true;
    slots[2].kind=Type::kString;slots[2].text="armor/test.nif";
    slots[3].kind=Type::kString;slots[3].text="Sleeve";
    slots[4].kind=Type::kBool;
    slots[5].kind=Type::kStringArray;
    slots[5].elements=std::make_shared<std::vector<Slot>>();
    auto& filter=slots[5].elements->emplace_back();
    filter.kind=Type::kString;filter.text="Trim";
    std::array<Slot,6> args{};
    const auto copy=[&] {return copyArguments<Guard>(vm,52,false,args);};
    check(!copy());
    stack->pages.push_back({});
    stack->pages.push_back({std::make_shared<Page>()});
    check(!copy());
    stack->pages[1].page->frame=&frame;
    frame.size=5;
    check(!copy());
    frame.size=6;check(copy());
    check(!vm.runningStacksLock && frame.reads==6);
    auto job=decodeArguments<Ref>(args,52,false);
    check(job && job->stack==52 && job->ref==actor.id && job->first && !job->remove &&
        !job->replace && job->name=="Sleeve" && job->path=="armor/test.nif" &&
        job->filter==std::vector<std::string>{"Trim"});
    filter.text="Changed";
    check(job->filter.front()=="Trim");
    filter.kind=Type::kBool;
    check(!decodeArguments<Ref>(args,52,false));
    filter.kind=Type::kString;
    actor.deleted=true;
    check(!decodeArguments<Ref>(args,52,false));
    actor.deleted=false;
    for (unsigned i=0;i<6;++i) {
        auto malformed=args;
        malformed[i].kind=Type::kIntArray;
        check(!decodeArguments<Ref>(malformed,52,false));
    }
    args[5].elements->resize(129);
    check(!decodeArguments<Ref>(args,52,false));
    args[5].kind=Type::kNone;
    const auto empty=decodeArguments<Ref>(args,52,false);
    check(empty && empty->filter.empty());
    args[2].text="../invalid.nif";check(!decodeArguments<Ref>(args,52,false));
    function->method="DetachMesh";function->count=3;frame.size=3;
    slots[2].text="Other";
    check(!copy() && copyArguments<Guard>(vm,52,true,args) && frame.reads==9);
    auto other=decodeArguments<Ref>(args,52,true);
    check(other && other->remove && other->name=="Other" && other->path.empty() && other->filter.empty());
}

void reusedMethod()
{
    VM vm;
    auto stack=std::make_shared<Stack>();
    auto function=std::make_shared<Function>();
    function->lock=&vm.runningStacksLock;
    Frame frame{stack.get(),function};
    stack->top=&frame;
    vm.waitingLatentReturns.emplace(52,stack);
    vm.allRunningStacks.emplace(52,stack);
    stack->pages={{},{std::make_shared<Page>(Page{&frame})}};
    const auto verify=[&](const Request& input) {return waitingForRequest<Guard,Ref,Slot>(&vm,input);};
    auto& slots=frame.slots;
    using Type=Slot::Type;
    Ref actor;
    slots[0].kind=Type::kObject;slots[0].actor=&actor;
    slots[1].kind=Type::kBool;slots[1].state=true;
    slots[2].kind=Type::kString;slots[2].text="armor/test.nif";
    slots[3].kind=Type::kString;slots[3].text="Sleeve";
    slots[4].kind=Type::kBool;
    slots[5].kind=Type::kStringArray;
    slots[5].elements=std::make_shared<std::vector<Slot>>();
    Request attach{52,actor.id,true,false,false,"armor/test.nif","Sleeve",{}};
    check(verify(attach)==Status::ready);
    slots[2].text="MeSheS\\Armor\\Test.NIF";
    slots[3].text="sleeVE";
    check(verify(attach)==Status::ready);
    auto replacement=std::make_shared<Stack>();
    Frame otherFrame{replacement.get(),function};
    otherFrame.slots=slots;
    replacement->top=&otherFrame;
    replacement->pages={{},{std::make_shared<Page>(Page{&otherFrame})}};
    slots[0].unpacked=[&] {
        check(!vm.runningStacksLock);
        vm.waitingLatentReturns[52]=replacement;
        vm.allRunningStacks[52]=replacement;
    };
    if (verify(attach)==Status::ready)
        throw std::runtime_error("Accepted a replacement stack while resolving a Papyrus handle");
    slots[0].unpacked={};
    vm.waitingLatentReturns[52]=stack;
    vm.allRunningStacks[52]=stack;
    ++actor.id;
    if (verify(attach)==Status::ready) throw std::runtime_error("AttachMesh accepted the same stack and method for a different actor");
    --actor.id;
    for (unsigned change=0;change<5;++change) {
        auto old=attach;
        switch (change) {
        case 0: old.ref=0; break;
        case 1: old.path="armor/other.nif"; break;
        case 2: old.name="Collar"; break;
        case 3: old.first=false; break;
        case 4: old.replace=true; break;
        }
        check(verify(old)==Status::wrongRequest && !vm.runningStacksLock);
    }
    // A Papyrus array can change while its owner waits. Compare the
    // captured scalar arguments only and keep the submitted filter.
    attach.filter={"Face"};
    check(verify(attach)==Status::ready && attach.filter.front()=="Face");
    frame.size=0;
    check(verify(attach)==Status::ready);
    frame.size=3;
    function->method="DetachMesh";
    function->count=3;
    slots[2].text="Boots";
    Request detach{52,actor.id,true,true,false,"","Boots",{}};
    check(verify(detach)==Status::ready && verify(attach)==Status::wrongFunction);
    slots[2].text="Sleeve";
    check(verify(detach)!=Status::ready);
    slots[2].text="Boots";
    slots[1].state=false;
    check(verify(detach)!=Status::ready);
    slots[1].state=true;
    ++actor.id;
    check(verify(detach)!=Status::ready && !vm.runningStacksLock);
    struct Calls final : Runtime {
        VM& vm;
        Ref& actor;
        bool retarget{},missing{},outage{},offline{};
        std::function<void()> onRun;
        unsigned runs{},resumes{},ignored{};
        Calls(VM& host,Ref& ref):vm(host),actor(ref){}
        Status probe(const Request& request,Invocation& wait) override {
            auto status=confirm(request,wait);
            return status==Status::ready && missing ? Status::noSkeleton : status;
        }
        Status confirm(const Request& request,Invocation& wait) override {
            if (offline) return Status::waitingForVM;
            return waitingForRequest<Guard,Ref,Slot>(&vm,request,&wait);
        }
        bool run(const Request&) override {
            ++runs;
            if (retarget) ++actor.id;
            if (onRun) onRun();
            offline=outage;
            return true;
        }
        void resume(const Request&,bool success,Invocation&) override {check(success);++resumes;}
        void abandoned(ID id) override {check(id==52);++ignored;}
    } calls{vm,actor};
    // Two real wire round trips per request. A callback may change
    // the VM after execution but before the result is handed back.
    Queue first,reloaded;
    --actor.id;
    const auto now=Queue::Clock::now();
    for (int i=0;i<1024;++i) {
        for (int phase=0;phase<3;++phase) {
            actor.id=detach.ref;
            first.restore(decode(encode({detach})));
            reloaded.restore(decode(encode(first.snapshot())));
            calls.retarget=phase==1;
            if (phase==0) ++actor.id;
            reloaded.poll(calls,now);
            reloaded.poll(calls,now+Queue::interval);
            check(reloaded.snapshot().empty() && !vm.runningStacksLock);
        }
    }
    check(calls.runs==2048 && calls.ignored==2048 && calls.resumes==1024);
    // Both waits have identical methods and arguments. Replace the stack
    // within run, during a skeleton wait, during VM recovery and following
    // adoption by the SKSE delay object.
    otherFrame.slots=frame.slots;
    otherFrame.size=frame.size;
    auto replace=[&] {
        vm.waitingLatentReturns[52]=replacement;
        vm.allRunningStacks[52]=replacement;
    };
    for (int phase=0;phase<4;++phase) {
        vm.waitingLatentReturns[52]=stack;
        vm.allRunningStacks[52]=stack;
        Calls test(vm,actor);
        if (phase==3) {
            Invocation live;
            check(waitingForRequest<Guard,Ref,Slot>(&vm,detach,&live)==Status::ready);
            check(reloaded.adopt(52,detach,live)==Queue::Adoption::accepted);
            replace();
        } else reloaded.restore({detach});
        if (phase==0) test.onRun=replace;
        test.missing=phase==1;
        test.outage=phase==2;
        reloaded.poll(test,now);
        if (test.missing || test.outage) {
            check(reloaded.snapshot()==List{detach});
            replace();
            test.missing=test.offline=false;
            reloaded.poll(test,now+Queue::interval);
        }
        check(test.runs==unsigned(phase==0 || phase==2) && test.ignored==1 && !test.resumes);
        check(reloaded.snapshot().empty());
    }
    // A new world must not inherit process-local identities.
    reloaded.restore(decode(encode({detach})));
    Calls next(vm,actor);
    reloaded.poll(next,now);
    check(next.runs==1 && next.resumes==1 && !next.ignored);
}

struct Host final : Runtime {
    Queue queue;
    Status state=Status::ready,after=Status::ready;
    ID probes{},runs{},returned{},abandonedCount{},lastID{};
    bool value{},success{true},resetDuringRun{},repeatOnReturn{};
    Status probe(const Request&,Invocation&) override {++probes;return state;}
    bool run(const Request&) override {
        ++runs;
        if (resetDuringRun) queue.restore({});
        queue.poll(*this); // nested dispatch must respect the ordinary poll budget
        return success;
    }
    Status confirm(const Request&,Invocation&) override {return after;}
    void resume(const Request& request,bool result,Invocation&) override {
        ++returned;value=result;lastID=request.stack;
        if (repeatOnReturn) check(queue.start(request).has_value());
    }
    void abandoned(ID) override {++abandonedCount;}
};
Request make(ID id) {return {id,0x14,false,true,false,"","Sleeve",{}};}

void delivery()
{
    Host host;
    auto now=Queue::Clock::now();
    auto tick=[&] {host.queue.poll(host,now+=Queue::interval);};
    host.state=Status::wrongFunction;
    host.queue.restore({make(1)});
    tick();
    check(host.abandonedCount==1 && !host.runs && !host.returned);
    host.state=Status::ready;host.after=Status::wrongFunction;
    host.queue.restore({make(2)});tick();
    check(host.abandonedCount==2 && host.runs==1 && !host.returned);
    host.after=Status::waitingForVM;
    host.queue.restore({make(3)});tick();tick();tick();
    check(host.runs==2 && !host.returned && host.queue.snapshot()==List{make(3)});
    host.after=Status::ready;host.repeatOnReturn=true;
    tick();
    check(host.runs==2 && host.returned==1 && host.lastID==3 && host.value);
    host.repeatOnReturn=false;host.success=false;host.after=Status::waitingForVM;
    tick();tick();
    check(host.runs==3 && host.returned==1);
    host.after=Status::ready;
    tick();
    check(host.runs==3 && host.returned==2 && !host.value);
    host.resetDuringRun=true;
    host.queue.restore({make(4)});tick();
    check(host.runs==4 && host.returned==2 && host.queue.snapshot().empty());
    host.state=Status::waitingForVM;
    host.queue.restore({make(5)});
    for (unsigned i=0;i<Queue::maxChecks;++i) tick();
    check(host.abandonedCount==3 && host.runs==4 && host.queue.snapshot().empty());
}

void burst()
{
    Host host;
    List jobs;
    for (unsigned n=1;n<=maxPending;++n) jobs.push_back(make(n));
    host.queue.restore(jobs);
    auto now=Queue::Clock::now();
    host.state=Status::noSkeleton;
    host.queue.poll(host,now);
    const auto first=host.probes;
    check(first && first<=Queue::batchLimit && !host.runs);
    host.state=Status::ready;
    host.queue.poll(host,now+=Queue::interval);
    check(host.lastID>first && host.runs<=Queue::batchLimit);
    for (unsigned i=0;i<maxPending && host.returned!=maxPending;++i) {
        const auto before=host.runs;
        host.queue.poll(host,now+=Queue::interval);
        check(host.runs-before<=Queue::batchLimit);
    }
    check(host.returned==maxPending && host.runs==maxPending && host.queue.snapshot().empty());
}
}
int main()
try {
    identity();
    arguments();
    reusedMethod();
    delivery();
    burst();
    std::cout<<"Latent method identity, stale waits, interrupted delivery and bounded retries passed\n";
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
