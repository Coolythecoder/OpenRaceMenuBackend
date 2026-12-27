#include "orm/AttachmentJobs.h"
#include "orm/AttachmentRig.h"
#include "orm/EquipmentTree.h"

#include <iostream>
#include <stdexcept>

template<class F> bool rejected(F f)
{
    try { f(); } catch (const std::invalid_argument&) {return true;}
    return false;
}

namespace {
using namespace orm::attachments;
struct VM final : Runtime {
    Status state=Status::notSuspended;
    unsigned probes{},runs{},returns{},absent{};
    std::uint32_t lastStack{},lastRef{};
    bool result{};
    Queue* reenter{};
    Status probe(const Request& request,Invocation&) override {
        ++probes;
        if (!request.ref) return Status::failed;
        return state;
    }
    bool run(const Request& request) override {
        ++runs;
        lastRef=request.ref;
        if (reenter) reenter->poll(*this);
        return true;
    }
    Status confirmed=Status::ready;
    Status confirm(const Request&,Invocation&) override {return confirmed;}
    void resume(const Request& request,bool value,Invocation&) override {
        lastStack=request.stack;
        ++returns;
        result=value;
    }
    void abandoned(std::uint32_t) override {++absent;}
};
void expect(bool condition) {if (!condition) throw std::runtime_error("Attachment state transition");}

void binding()
{
    struct Node {
        std::string name;
        int world{};
        Node* parent{};
        std::vector<Node*> children{};
        Node* AsNode() {return this;}
        Node* GetObjectByName(const std::string& n) {
            if (n==name) return this;
            for (auto* child:children) if (auto* match=child->GetObjectByName(n)) return match;
            return nullptr;
        }
    } view{"Root"},anchor{"NPC Root [Root]",1,&view},sibling{"Extra",2,&view},
      holder{"Holder",3,&anchor},arm{"Arm",4,&anchor},temp{"Temp",5,&holder},other{"First"};
    view.children={&anchor,&sibling};
    anchor.children={&arm,&holder};
    holder.children={&temp};
    expect(holderParent(&view)==&anchor && holderParent(&other)==&other && !holderParent<Node>(nullptr));
    expect(inView(&view,&view,false,&anchor,&arm));
    expect(!inView(&view,&view,true,&anchor,&arm));
    expect(!inView(&view,&other,true,&anchor,&arm));
    expect(!inView(&view,&other,false,&other,&arm));
    expect(!inView(&view,&other,false,&anchor,&other));
    expect(inView(&view,&other,false,&anchor,&sibling));
    Node firstPart{"First arm",6,&other};
    expect(inView(&view,&other,true,&other,&firstPart));
    expect(descendsFrom(&other,&firstPart) && descendsFrom(&arm,&arm) && descendsFrom(&view,&temp));
    expect(!descendsFrom<Node>(nullptr,&arm) && !descendsFrom<Node>(&view,nullptr));
    firstPart.parent=&anchor;
    expect(!descendsFrom(&other,&firstPart) && descendsFrom(&view,&firstPart));
    firstPart.parent=&firstPart;
    expect(!descendsFrom(&other,&firstPart));
    expect(!inView(&view,&other,true,&other,&firstPart));
    expect(!inView<Node>(&view,&other,false,nullptr,&arm));
    EquipmentTree<Node> gear{&view,&other,false,&anchor};
    const auto own=[](Node* n) {expect(boundedParents(n));return true;};
    Node loose{"Detached"};
    expect(gear.accepts(&arm,own,true) && gear.accepts(&sibling,own,true));
    expect(gear.accepts(&loose,own) && !gear.accepts(&loose,own,true));
    expect(!gear.accepts(&firstPart,own) && !gear.accepts(&other,own));
    gear.skeleton=nullptr;
    expect(gear.accepts(&arm,own) && !gear.accepts(&arm,own,true) && !gear.accepts(&loose,own));
    gear.skeleton=&other;
    expect(!gear.accepts(&arm,own) && !gear.accepts(&loose,own));
    gear.skeleton=&anchor;
    expect(!gear.accepts(&arm,[&](Node* n){return n!=&anchor;}));
    view.parent=&firstPart;
    expect(!gear.accepts(&arm,own));
    view.parent=nullptr;
    Node a{"Arm"},b{"Extra"},c{"Temp"};
    Node* from[]{&a,&b};
    Node* to[]{&c,&c};
    const int* transforms[]{nullptr,nullptr};
    struct Skin {
        Node** bones;
        const int** boneWorldTransforms{};
        Node* rootParent{};
    } source{from},target{to,transforms};
    auto reject=[&](Node* root) {
        try {bindBones(root,&holder,source,target,2);return false;}
        catch (const std::runtime_error&) {return true;}
    };
    expect(reject(&other) && !target.rootParent);
    from[1]=&c;
    expect(reject(&view) && to[0]==&c && !transforms[0]);
    from[1]=&b;
    target.bones=from;
    expect(reject(&view) && from[0]==&a);
    target.bones=to;
    bindBones(&view,&holder,source,target,2);
    expect(target.rootParent==&view && to[0]==&arm && to[1]==&sibling);
    expect(transforms[0]==&arm.world && transforms[1]==&sibling.world);
}

void lifecycle(const List& jobs)
{
    Queue queue;
    VM vm;
    auto now=Queue::Clock::now();
    const auto ticket=queue.start(jobs[0]);
    expect(ticket && !queue.start(jobs[0]) && !queue.start(jobs[2]));
    queue.step(*ticket,vm,now);
    queue.poll(vm,now);
    expect(vm.probes==1 && !vm.runs && queue.snapshot()==List{jobs[0]});
    auto saved=decode(encode(queue.snapshot()));
    saved[0].ref=0xFE222333;
    queue.restore(saved);
    queue.step(*ticket,vm,now);
    expect(vm.probes==1);
    vm.state=Status::waitingForVM;
    queue.poll(vm,now);
    vm.state=Status::noSkeleton;
    now+=Queue::interval;
    queue.poll(vm,now);
    expect(vm.probes==3 && queue.snapshot()==saved && !vm.returns);
    vm.state=Status::ready;
    vm.reenter=&queue;
    now+=Queue::interval;
    queue.poll(vm,now);
    queue.poll(vm,now);
    expect(vm.returns==1 && vm.runs==1 && vm.lastRef==saved[0].ref && vm.result &&
        vm.lastStack==jobs[0].stack && queue.snapshot().empty());
    auto again=queue.start(jobs[0]);
    expect(again && *again!=*ticket);
    queue.step(*ticket,vm,now);
    expect(vm.returns==1);
    queue.cancel(*again);
    queue.restore({jobs[2]});
    queue.poll(vm,now);
    expect(vm.returns==2 && vm.runs==1 && !vm.result && vm.lastStack==jobs[2].stack);
    queue.restore({jobs[1]});
    expect(rejected([&]{queue.restore({jobs[0],jobs[0]});}));
    expect(queue.snapshot()==List{jobs[1]});
    vm.state=Status::noSkeleton;
    for (unsigned i=0;i<Queue::maxChecks;++i) queue.poll(vm,now+=Queue::interval);
    expect(vm.returns==3 && !vm.result && vm.lastStack==jobs[1].stack);
    vm.state=Status::notSuspended;
    queue.restore({jobs[0]});
    for (unsigned i=0;i<Queue::maxChecks;++i) queue.poll(vm,now+=Queue::interval);
    expect(vm.absent==1 && vm.returns==3 && vm.runs==1 && queue.snapshot().empty());
}
}

int main()
try {
    using namespace orm::attachments;
    List jobs{{0xf1234567,0xfdcdef00,true,false,true,"Meshes/Armor/Gloves_1.NIF","Gloves",{"Buckle","Trim"}},
        {23,0x14,false,true,false,"","Boots",{}},{42,0,false,true,false,"","Missing",{}}};
    binding();
    lifecycle(jobs);
    const auto bytes=encode(jobs);
    if (decode(bytes)!=jobs || !decode(encode({})).empty()) return 1;
    for (std::size_t n=0; n<bytes.size(); ++n) {
        if (!rejected([&] {decode(std::string_view(bytes).substr(0,n));})) return 2;
    }
    if (!rejected([&]{decode(bytes+"x");}) || !rejected([&]{decode(std::string(4,'\xff'));})) return 3;
    if (!rejected([&]{encode({jobs[0],jobs[0]});})) return 4;
    for (auto* bad : {"../file.nif","Meshes/../file.nif","C:\\file.nif","x.exe","", "x\\y.\\z.nif"}) {
        auto copy=jobs[0];
        copy.path=bad;
        if (copy.valid()) return 5;
    }
    jobs[1].replace=true;
    if (!rejected([&]{encode(jobs);})) return 6;
    jobs[0].filter.resize(129);
    if (jobs[0].valid()) return 7;
    std::cout<<"Papyrus attachment resume and validation passed\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 8;
}
