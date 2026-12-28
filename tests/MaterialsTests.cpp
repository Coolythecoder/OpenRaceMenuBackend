#include "orm/OverlayStyle.h"
#include "orm/OverlayLink.h"
#include "orm/OverrideTargets.h"
#include "orm/ControllerChain.h"
#include "orm/ShaderBinding.h"
#include "orm/SceneOwners.h"
#include <atomic>
#include <functional>
#include <vector>
#include <thread>
#include <memory>

#include <iostream>
#include <limits>
#include <stdexcept>
#include <set>

namespace {
using namespace orm;
using namespace orm::materials;
struct QueryObject {
    std::string name;
    bool geometry{};
    QueryObject* child{};
    QueryObject* AsGeometry() {return geometry ? this : nullptr;}
    QueryObject* GetObjectByName(std::string_view request) {
        return name==request ? this : child ? child->GetObjectByName(request) : nullptr;
    }
};
struct Armor {
    std::uint32_t slots;
    bool deleted{};
    bool IsDeleted() const {return deleted;}
    template<class T> T* As() {return this;}
    Armor GetSlotMask() const {return *this;}
    std::uint32_t underlying() const {return slots;}
};
struct Wear {bool equipped;bool GetWorn() const {return equipped;}};
struct Entry {Armor* object;std::vector<Wear*>* extraLists;};

bool colorOwnership()
{
    struct Color { int intensity{}; };
    Color original{17};
    auto* clone = &original;
    auto fail = []() -> Color* { return nullptr; };
    if (ownEmissiveColor(clone, &original, fail) || clone || original.intensity != 17) return false;
    if (ownEmissiveColor(clone, &original, fail) || clone) return false;
    alignas(Color) std::byte buffer[sizeof(Color)];
    auto allocate = [&] { return reinterpret_cast<Color*>(buffer); };
    clone = &original;
    if (!ownEmissiveColor(clone, &original, allocate) || clone != allocate() || clone->intensity != 17) return false;
    clone->intensity = 42;
    if (original.intensity != 17 || !ownEmissiveColor(clone, &original, fail) || clone->intensity != 42) return false;
    std::destroy_at(clone);
    clone = nullptr;
    if (!ownEmissiveColor(clone, &original, allocate) || clone->intensity != 0) return false;
    std::destroy_at(clone);
    return true;
}

bool shaderBindings()
{
    using Handle=std::shared_ptr<int>;
    Handle live,opacity;
    for (unsigned i=0;i<1024;++i) {
        const auto previous=live;
        const auto previousAlpha=opacity;
        auto shader=std::make_shared<int>(int(i));
        auto alpha=std::make_shared<int>(-int(i));
        unsigned calls{};
        const auto reject=[&](int* value) {
            ++calls;
            if (value!=live.get() || (value==shader.get() ? alpha : previousAlpha)!=opacity)
                throw std::logic_error("Mismatched shader and alpha during setup");
            return false;
        };
        if (bindShader(live,opacity,shader,alpha,reject) || live!=previous || opacity!=previousAlpha ||
            calls!=(previous ? 2U : 1U)) return false;
        try {
            bindShader(live,opacity,shader,alpha,[](int*)->bool {throw std::runtime_error("Rejected shader");});
            return false;
        } catch (const std::runtime_error&) {}
        if (live!=previous || opacity!=previousAlpha) return false;
        if (!bindShader(live,opacity,shader,alpha,[](int*){return true;}) || live!=shader || opacity!=alpha)
            return false;
        if (bindShader(live,opacity,shader,alpha,reject)) return false;
        // A second owner published a pair before our setup returned.
        auto replacement=std::make_shared<int>(333);
        if (bindShader(live,opacity,std::make_shared<int>(11),Handle{},[&](int*) {
            live=replacement;
            opacity=previousAlpha;
            return bool(i%2);
        }) || live!=replacement || opacity!=previousAlpha || shader.use_count()!=1 || alpha.use_count()!=1)
            return false;
        opacity=alpha;
    }
    return true;
}

bool tensionCurves()
{
    using Track=OverlayTrack;
    Track animation;
    animation.field=Track::Field::emissive;
    animation.start=-1;
    animation.stop=3;
    animation.keys={{-1,{0,1,5}},{0,{2,0,5}},{3,{6,3,5}}};
    std::array<Track::TBC,3> p{};
    if (!animation.setTBC(p) || animation.interpolation!=Track::Interpolation::cubic ||
        animation.keys[1].in!=Track::Values{1.5F,.5F,0} ||
        animation.keys[1].out!=Track::Values{4.5F,1.5F,0} ||
        animation.sample(-.5F)!=Track::Values{1.0625F,.3125F,5} ||
        animation.sample(1.5F)!=Track::Values{4.0625F,1.3125F,5}) return false;
    // With bias +1 only the previous chord contributes. Positive
    // continuity scales the outgoing tangent and suppresses the incoming.
    p[1]={.5F,1.F,.5F};
    if (!animation.setTBC(p) || animation.keys[1].in!=Track::Values{.25F,-.125F,0} ||
        animation.keys[1].out!=Track::Values{2.25F,-1.125F,0}) return false;
    p[1]={1,0,0};
    if (!animation.setTBC(p) || animation.keys[1].in!=Track::Values{} ||
        animation.keys[1].out!=Track::Values{}) return false;
    const auto saved=animation;
    p[1].tension=std::numeric_limits<float>::quiet_NaN();
    if (animation.setTBC(p) || animation!=saved || animation.setTBC(std::span{p}.first(2))) return false;
    p[1]={0,1.01F,0};
    if (animation.setTBC(p) || animation!=saved) return false;
    p[1]={0,0,0};
    animation.keys[1].time=-1;
    if (animation.setTBC(p)) return false;
    animation.keys.resize(1);
    return animation.setTBC(std::span{p}.first(1)) && animation.sample(2)==Track::Values{0,1,5};
}

bool managedChain()
{
    struct Property;
    struct Node {
        Property* target{};
        std::shared_ptr<Node> next;
        int index{};
    };
    struct Property {std::shared_ptr<Node> controllers;};
    using Track=OverlayTrack;
    Track managed;
    managed.flags=0x6c;
    managed.blend=Track::Blend{2,.2F};
    auto direct=defaultStyle(true).tracks.at(0);
    if (!managed.valid() || managed.setTBC({}) || !direct.valid()) return false;
    auto unbound=direct;
    unbound.keys.clear();
    if (unbound.valid()) return false;
    unbound.unbound=true;
    if (!unbound.valid() || unbound.update(0) || unbound.setTBC({}) || managed.update(0) ||
        direct.update(0)!=direct.sample(0) || direct.update(std::numeric_limits<float>::infinity())) return false;
    unbound.flags|=0x20;
    if (unbound.valid()) return false;
    unbound=direct;
    unbound.unbound=true;
    if (unbound.valid()) return false;
    unbound=managed;
    unbound.unbound=true;
    if (unbound.valid()) return false;
    for (unsigned n=0;n<7;++n) {
        auto bad=managed;
        if (n==0) bad.blend->threshold=std::numeric_limits<float>::quiet_NaN();
        if (n==1) bad.blend->slots=0;
        if (n==2) bad.blend->slots=33;
        if (n==3) bad.flags=0x4a;
        if (n==4) bad.keys=direct.keys;
        if (n==5) bad.flags=0x6e;
        if (n==6) bad.blend->threshold=1.01F;
        if (bad.valid()) return false;
    }
    const auto create=[](const Track&) {return std::make_shared<Node>(Node{nullptr,{},2});};
    const auto valid=[](const Node& node,const Track&) {return node.index==1 || node.index==3;};
    Property target,source;
    auto prior=target.controllers=std::make_shared<Node>();
    for (int cycle=0;cycle<512;++cycle) {
        auto first=source.controllers=std::make_shared<Node>(Node{&source,{},1});
        auto last=first->next=std::make_shared<Node>(Node{&source,{},3});
        std::array list{managed,direct,managed};
        const auto intact=[&] {
            return target.controllers==prior && source.controllers==first && first->next==last &&
                first->target==&source && last->target==&source;
        };
        if (installControllers(target,&source,std::array{managed},valid,create) || !intact()) return false;
        last->index=4;
        if (installControllers(target,&source,list,valid,create) || !intact()) return false;
        last->index=3;
        last->next=first;
        if (installControllers(target,&source,list,valid,create) || !intact()) return false;
        last->next.reset();
        if (installControllers(target,&source,list,valid,[](const Track&){return std::shared_ptr<Node>{};}) ||
            !intact()) return false;
        if (!installControllers(target,&source,list,valid,create) || source.controllers ||
            target.controllers!=first || first->target!=&target || !first->next || first->next->target!=&target ||
            first->next->index!=2 || first->next->next!=last || last->target!=&target || last->next) return false;
        target.controllers=prior;
    }
    return true;
}

bool controllerIsolation()
{
    struct Property;
    struct Node {
        Property* target{};
        std::shared_ptr<Node> next;
        int value{};
    };
    struct Property {std::shared_ptr<Node> controllers;};
    Property owner,other,destination;
    auto head=owner.controllers=std::make_shared<Node>();
    auto tail=head->next=std::make_shared<Node>();
    head->target=tail->target=&owner;
    head->value=3;
    tail->value=4;
    auto prior=destination.controllers=std::make_shared<Node>();
    int calls{};
    auto clone=[&](const Node& node) {++calls;return std::make_shared<Node>(node);};
    const auto untouched=[&] {
        return destination.controllers==prior && owner.controllers==head && head->target==&owner &&
            tail->target==&owner && head->next==tail && !tail->next && head->value==3 && tail->value==4;
    };
    if (copyControllers(owner,owner,clone) || calls!=0 || !untouched()) return false;
    tail->next=head;
    if (copyControllers(destination,owner,clone) || calls!=0) return false;
    tail->next.reset();
    if (copyControllers(destination,owner,[&](const Node&) {return tail;}) || !untouched()) return false;
    auto alias=std::make_shared<Node>(*head);
    if (copyControllers(destination,owner,[&](const Node&) {return alias;}) || !untouched() ||
        alias->target!=&owner || alias->next!=tail) return false;
    alias->target=&other;
    if (copyControllers(destination,owner,[&](const Node&) {return alias;}) || alias->target!=&other ||
        alias->next!=tail || !untouched()) return false;
    if (copyControllers(destination,owner,[&](const Node& n) {
            return n.value==4 ? std::shared_ptr<Node>{} : clone(n);
        }) || !untouched()) return false;
    for (int i=0;i<2048;++i) {
        if (!copyControllers(destination,owner,clone)) return false;
        auto a=destination.controllers;
        auto b=a->next;
        if (!b || a==head || b==tail || a->value!=3 || b->value!=4 || b->next ||
            a->target!=&destination || b->target!=&destination) return false;
        a->value=55;
        b->value=99;
        destination.controllers=prior;
        if (!untouched()) return false;
    }
    auto last=tail;
    for (int i=2;i<128;++i) last=last->next=std::make_shared<Node>();
    if (!copyControllers(destination,owner,clone)) return false;
    last->next=std::make_shared<Node>();
    calls=0;
    if (copyControllers(destination,owner,clone) || calls!=0) return false;
    return copyControllers(destination,other,clone) && !destination.controllers;
}

void variantKeys()
{
    if (scriptKey(-1,0) || scriptKey(65536,0))
        throw std::runtime_error("Invalid script override key wrapped");
    for (int k=0;k<=65535;++k) {
        const bool indexed=k==9 || (k>=20 && k<=24) || (k>=30 && k<=32);
        for (int i:{INT32_MIN,-256,-2,-1,0,1,8,127,128,254,255,256,65536,INT32_MAX}) {
            const auto slot=scriptKey(k,i);
            const auto expected=indexed && i>=0 && i<255 ? i : 255;
            if (!slot || slot->key!=k || slot->index!=expected ||
                propertyIndex(slot->key,slot->index)!=(expected==255 ? -1 : expected))
                throw std::runtime_error("Script property lost index saturation or key width");
        }
    }
    Properties high{integer(UINT16_MAX,1234)};
    auto highKey=scriptKey(UINT16_MAX,256);
    if (!highKey || get(high,highKey->key,highKey->index)!=&high.front())
        throw std::runtime_error("Imported high override key became unreachable");
    AppearanceData data;
    for (const auto& t:std::vector<Target>{{Kind::node,{},{},"Named"},
        {Kind::armor,"a.esp|1","a.esp|2","Named"},{Kind::weapon,"a.esp|3",{},"Grip",0,true},
        {Kind::skin,{},{},{},4,true}}) {
        if (!record(data,t,number(30,1.5f,0)) || !record(data,t,number(31,1.f,0)) ||
            !record(data,t,number(31,2.f,1)) || !record(data,t,number(32,1.f,8)) ||
            !record(data,t,integer(33,2,0)) || !record(data,t,string(40,"Spine",9)))
            throw std::runtime_error("Generic override variant rejected");
        auto* props=get(data,t);
        if (!props || props->size()!=6 || !get(*props,31,0) || !get(*props,31,1) ||
            get(*props,31,2) || !get(*props,33) || !get(*props,40) || *get(*props,33)!=integer(33,2) || *get(*props,40)!=string(40,"Spine"))
            throw std::runtime_error("Generic override index normalization");
        if (put(data,t,number(31,3.f,0)) || record(data,t,integer(31,1,0)) ||
            record(data,t,string(40,"bad\nname")) || record(data,t,number(22,std::numeric_limits<float>::infinity(),0)) ||
            record(data,t,number(41,1.f,0)) || !erase(data,t,Scope::node,31,0) ||
            get(*get(data,t),31,0) || !get(*get(data,t),31,1) || !data.transforms.empty())
            throw std::runtime_error("Generic registration leaked into shader or transform data");
    }
    const auto restored=parseAppearance(serializeAppearance(data));
    if (restored!=data) throw std::runtime_error("Generic registration failed appearance round trip");
}

void liveQueries()
{
    QueryObject mesh{"Body [Ovl0]",true},parent{"Group",false,&mesh};
    Target address;
    unsigned reads{};
    auto read=[&](QueryObject& obj) {++reads;return string(9,obj.name+".dds",0);};
    address.node="Body [Ovl1]";
    if (liveProperty(&parent,address,9,read) || reads)
        throw std::runtime_error("Missing overlay returned a fake texture");
    address.node="Group";
    if (liveProperty(&parent,address,9,read) || liveProperty(&parent,address,7,read)!=integer(7,0) || reads)
        throw std::runtime_error("Non-geometry node returned its child's shader");
    address.node=mesh.name;
    if (liveProperty(&parent,address,9,read)!=string(9,"Body [Ovl0].dds",0) || reads!=1)
        throw std::runtime_error("Named shape not read exactly once");

    Armor race{4},npc{4},clothes{4|8},boots{128};
    Wear worn{true},stored{false};
    std::vector<Wear*> unworn{&stored},equipped{nullptr,&stored,&worn};
    Entry a{&clothes,&unworn},b{&boots,&equipped},c{&clothes,&equipped};
    std::vector<Entry*> gear{nullptr,&a,&b};
    if (skinForRead(4,gear,&npc,&race)!=&npc || skinForRead<Armor>(4,gear,nullptr,&race)!=&race ||
        skinForRead<Armor>(4,gear,nullptr,nullptr) || skinForRead(128,gear,&npc,&race)!=&boots)
        throw std::runtime_error("Skin lookup ignored worn status, slot or NPC before race precedence");
    gear.push_back(&c);
    if (skinForRead(8,gear,&npc,&race)!=&clothes || skinForRead(4|128,gear,&npc,&race)!=&boots)
        throw std::runtime_error("Skin lookup has to use the first worn overlapping form");
    clothes.deleted=true;
    if (baseSkin(&npc,&race)!=&npc || skinForRead(8,gear,&npc,&race)!=&npc)
        throw std::runtime_error("Deleted armor masked a custom NPC skin");
    npc.deleted=true;
    if (baseSkin(&npc,&race)!=&race || skinForRead(8,gear,&npc,&race)!=&race)
        throw std::runtime_error("Deleted NPC skin masked the race fallback");
    race.deleted=true;
    if (baseSkin(&npc,&race) || skinForRead(8,gear,&npc,&race))
        throw std::runtime_error("Deleted race and NPC skins must not resolve");

    for (bool player:{false,true}) for (int region=-1;region<=4;++region) {
        if (skinView(player,false,region)!=(region>=0 && region<4) ||
            skinView(player,true,region)!=(player && region>=0 && region<3))
            throw std::runtime_error("Unexpected camera or region for skin lookup");
    }
    TexturePaths paths{R"(actors\character\female\femalebody_1.dds)", "", "bad.txt", "../bad.dds"};
    paths[8]="extra.dds";
    TexturePaths named{"wrong.dds", "body_msn.dds", "body_sk.dds", "../bad.dds", "", "", "", "body_s.dds"};
    if (!completeSkinTextures(paths,[&](unsigned i){return named[i];}) ||
        paths!=TexturePaths{R"(actors\character\female\femalebody_1.dds)", "body_msn.dds", "body_sk.dds",
            "", "", "", "", "body_s.dds", "extra.dds"})
        throw std::runtime_error("Skin path lookup lost a TXST index or replaced a valid file");
    paths={};
    if (completeSkinTextures(paths,[](unsigned){return std::string_view("unnamed render target");}))
        throw std::runtime_error("A render target without a DDS name was reported as a skin");
}

// Mimic two independent view/overlay maps, a deferred ticket and a
// temporary property. Unload can run concurrently with any of these.
bool overrideTargets()
{
    QueryObject left{"Sleeve",true},right{"sleeve",true},group{"Coat",false,&left},torso{"Torso",true};
    if (directShape(&group,"Coat") || directShape(&group,"") || directShape(&group,"Sleeve")!=&left ||
        directShape(&left,"")!=&left || directShape(&left,"Torso")) return false;
    NodeProperties props{{"",{integer(7,1)}},{"sleeve",{integer(7,2)}},{"coat",{integer(7,3)}}};
    using Hit=std::pair<QueryObject*,int>;
    std::vector<Hit> hits;
    const auto record=[&](QueryObject* shape,const Properties& values) {
        hits.emplace_back(shape,numeric<std::int32_t>(values.front()));
    };
    const std::vector<QueryObject*> one{&left},many{&left,&right,&torso};
    applyShapes(Kind::armor,one,props,record);
    applyShapes(Kind::node,one,props,record);
    applyShapes(Kind::armor,many,props,record);
    applyShapes(Kind::node,many,props,record);
    if (hits!=std::vector<Hit>{{&left,1},{&left,2},{&left,2},{&right,2},{&left,2},{&right,2}}) return false;
    hits.clear();
    applyShapes(Kind::weapon,one,props,record,true);
    props.erase("");
    applyShapes(Kind::armor,one,props,record);
    applyShapes(Kind::armor,one,props,record,true);
    applyShapes(Kind::weapon,many,props,record,true);
    if (hits!=std::vector<Hit>{{&left,1},{&left,2},{&left,2},{&right,2}}) return false;
    for (unsigned a=0;a<16;++a) for (unsigned b=0;b<16;++b) for (unsigned m=1;m<16;++m) {
        if (coversSkin(a,b,m)!=((a&m)==m && (b&m)==m)) return false;
        for (bool match:{false,true}) {
            if (skinBranch(SkinQuery::live,match,a,b,m)!=match ||
                skinBranch(SkinQuery::stored,match,a,b,m)!=(match && (b&m)) ||
                skinBranch(SkinQuery::worn,match,a,b,m)!=bool(a&b&m)) return false;
        }
    }
    return !coversSkin(0xffffffffu,0xffffffffu,0) &&
        coversSkin(0x80000001u,0x80000008u,0x80000000u);
}

bool overlayDonors()
{
    using namespace orm::overlays;
    struct Race {} race;
    struct Addon {
        Armor mask;
        bool valid,deleted;
        bool IsDeleted() const {return deleted;}
        Armor GetSlotMask() const {return mask;}
        bool IsValidRace(Race*) const {return valid;}
    } partial{{4},true,false},other{{12},false,false},gone{{12},true,true},
      both{{12},true,false},later{{140},true,false};
    struct Item {std::vector<Addon*> armorAddons;} worn{{nullptr,&partial,&other,&gone,&both,&later}};
    if (resetAddon<Addon>(&race,&worn,4)!=&partial || resetAddon<Addon>(&race,&worn,12)!=&both ||
        resetAddon<Addon>(&race,&worn,128)!=&later || resetAddon<Addon>(&race,&worn,32)) return false;
    Settings cfg;
    for (bool first:{false,true}) for (bool spell:{false,true}) for (unsigned region=0;region<4;++region) {
        const Overlay slot{region,0,spell};
        auto query=resetSource(cfg,slot,false,region==3,first,16,20);
        if (first && region==3) {if (query) return false;continue;}
        if (!query || query->firstPerson!=first || query->head!=(region==3) ||
            query->armorOrPart!=(region==3 ? 16 : masks[region]) ||
            query->addonOrShader!=(region==3 ? 20 : masks[region])) return false;
    }
    return !resetSource(cfg,{},false,false,false,0,0) &&
        !resetSource(cfg,Overlay{0,3,false},false,false,false,0,0) &&
        resetSource(cfg,{},true,false,true,8,12)==ResetSource{false,true,8,12};
}

bool overlayLinks()
{
    struct Parent;
    struct Shape {Parent* parent{};bool foreign{};};
    struct Parent {
        Shape* refuse{};
        Parent* adopt{};
        bool frozen{},foreign{};
        void AttachChild(Shape* shape,bool) {if (shape!=refuse) shape->parent=this;}
        void DetachChild(Shape* shape) {if (!frozen) shape->parent=adopt;}
    } root,other;
    Shape old{&root},next;
    const auto owned=[](Parent* p,Shape* m){return !p->foreign && !m->foreign;};
    const auto swap=[&]{return orm::overlays::link(&root,&next,&old,owned);};
    for (unsigned i=0;i<1024;++i) {
        root.refuse=&next;
        if (swap() || next.parent || old.parent!=&root) return false;
        root.refuse=nullptr;
        root.frozen=true;
        if (swap() || next.parent || old.parent!=&root) return false;
        root.frozen=false;
        old.foreign=true;
        if (swap() || next.parent || old.parent!=&root) return false;
        old.foreign=false;
        root.adopt=&other;
        if (swap() || next.parent || old.parent!=&other) return false;
        if (orm::overlays::unlink(&root,&old,owned) || old.parent!=&other) return false;
        root.adopt=nullptr;
        old.parent=&root;
        next.parent=&other;
        if (swap() || next.parent!=&other || old.parent!=&root) return false;
        next.parent=nullptr;
        if (!swap() || next.parent!=&root || old.parent) return false;
        std::swap(old,next);
    }
    return orm::overlays::unlink(&root,&old,owned) && !old.parent;
}

bool materialJobs()
{
    std::vector<std::function<void()>> tasks;
    const auto defer=[&](auto job) {tasks.emplace_back(std::move(job));};
    SceneOwners index;
    SceneJobs jobs;
    constexpr unsigned id=77;
    unsigned calls{};
    auto run=[&]{++calls;};
    for (unsigned i=0;i<1024;++i) {
        const auto world=10U+i;
        jobs.submit(index,id,world,5,defer,run);
        jobs.submit(index,id,world,5,defer,run);
        jobs.submit(index,id,world,0,defer,run);
        jobs.submit(index,id,world-1,6,defer,run);
        if (tasks.size()!=1 || !index.contains(id)) return false;
        jobs.submit(index,id,world,6,defer,run);
        if (tasks.size()!=2) return false;
        tasks[0]();
        if (calls!=i || !index.contains(id)) return false;
        tasks[1]();
        tasks[1]();
        if (calls!=i+1 || index.contains(id)) return false;
        tasks.clear();
    }
    jobs.submit(index,id,33,0,defer,run);
    jobs.submit(index,id,34,0,defer,run);
    jobs.submit(index,id,34,4,defer,run);
    if (tasks.size()!=3) return false;
    tasks[0]();
    tasks[1]();
    if (calls!=1024 || !index.contains(id)) return false;
    jobs.cancel(id);
    tasks[2]();
    tasks.clear();
    if (calls!=1024 || index.contains(id)) return false;
    for (bool replace:{false,true}) {
        try {
            jobs.submit(index,id,35,5,[&](auto) {
                if (replace) jobs.submit(index,id,35,6,defer,run);
                throw std::runtime_error("post failed");
            },run);
            return false;
        } catch (const std::runtime_error&) {}
        if (index.contains(id)!=replace) return false;
    }
    if (tasks.size()!=1) return false;
    tasks.front()();
    if (calls!=1025 || index.contains(id)) return false;
    const auto now=[](auto job) {job();};
    jobs.submit(index,id,36,9,now,[&] {jobs.submit(index,id,36,9,now,run);});
    jobs.submit(index,id,37,5,defer,run);
    jobs.submit(index,id+1,37,5,defer,run);
    jobs.cancel(0);
    for (auto& job:tasks) job();
    return calls==1026 && !index.contains(id) && !index.contains(id+1);
}

bool transientOwners()
{
    using Rows=std::map<unsigned,int>;
    using Groups=std::map<unsigned,SceneOwners::Group<Rows>>;
    SceneOwners index;
    Groups meshes,layers,retired;
    std::map<unsigned,SceneOwners::Group<std::uint64_t>> tickets;
    std::atomic<bool> done{},lost{};
    constexpr unsigned player=20;
    tickets.try_emplace(player,index,player);
    std::jthread observer([&](std::stop_token stop) {
        while (!done.load() && !stop.stop_requested()) {
            if (!index.contains(player)) lost=true;
            std::this_thread::yield();
        }
    });
    const auto run=[&] {
        for (unsigned n=0;n<4096;++n) {
            const unsigned id=0xff000000U+n;
            try {
                SceneOwners::Edit declined(meshes,id,index,id);
                if (n%2) throw std::runtime_error("rejected mesh");
            } catch (const std::runtime_error&) {}
            if (index.contains(id) || !meshes.empty()) return false;
            {
                SceneOwners::Edit first(meshes,id,index,id);
                first.rows().emplace(1,42);
                SceneOwners::Edit second(layers,id,index,id);
                second.rows().emplace(2,12);
            }
            if (!index.contains(id)) return false;
            retired.swap(meshes);
            {SceneOwners::Edit clear(layers,id,index,id); clear.rows().erase(2);}
            if (!layers.empty() || !index.contains(id)) return false;
            tickets.try_emplace(id,index,id).first->second.value=n;
            retired.clear();
            if (!index.contains(id)) return false;
            tickets.erase(id);
            if (index.contains(id)) return false;
        }
        return true;
    };
    const bool ok=run();
    done=true;
    observer.join();
    tickets.clear();
    return ok && !lost && !index.contains(player);
}
} // namespace

int main()
try {
    using namespace orm;
    using namespace orm::materials;
    if (!overrideTargets()) return 66;
    if (!overlayDonors()) return 65;
    if (!overlayLinks()) return 64;
    if (!materialJobs()) return 63;
    if (!transientOwners()) return 62;
    if (!shaderBindings()) return 61;
    if (!colorOwnership()) return 62;
    if (!tensionCurves()) return 60;
    if (!controllerIsolation()) return 59;
    if (!managedChain()) return 60;
    variantKeys();
    liveQueries();
    Settings s;
    s.parse("[Features]\nbEnableFaceOverlays=0\n");
    if (s.count(3,true) || s.count(3,false) || s.count(2,false)!=3) return 18;
    s.parse("[FEATURES]\nbEnableFaceOverlays=1\nbEnableOverlays=0\n");
    if (s.configured(1,false)!=3 || s.configured(0,true)!=1 || s.count(1,false) || s.count(0,true)) return 19;
    s.parse("[Features]\nbEnableOverlays=1\n");
    if (s.count(3,true)!=1) return 20;
    s.parse("[Overlays/Body]\niNumOverlays=12\n[Overlays/Hands]\niSpellOverlays=200 ; clamp\n[Overlays/Face]\niNumOverlays = 0");
    if (s.count(0,false) != 12 || s.count(1,true) != 127 || s.count(3,false) || s.count(4,true)) return 1;
    for (unsigned region = 0; region < 4; ++region) {
        for (bool spell : {true, false}) {
            Overlay slot{region, 126, spell};
            if (overlay(name(slot)) != slot) return 2;
        }
    }
    if (overlay("Body [Ovl127]") || overlay("BODY [bad]") || overlay("Face [Ovl-1]") ||
        overlay("Feet [SOvl0]") != Overlay{2,0,true}) return 3;
    AppearanceData data;
    data.hair = 0;
    Paint p{"actors/bodypaint.dds",0x80ff00bb,0x55001122};
    Overlay body{0,1,false};
    if (active(data,false) || !setPaint(data, body, p) || !active(data,false) ||
        paint(data,body) != p || setPaint(data,body,{"../a.dds",0,0})) return 4;
    Target t{Kind::armor,"a.esp|0032","b.esm|ff","Mesh"};
    Target w{Kind::weapon,"a.esp|0032",{},"Shape",0,true};
    Target skin{Kind::skin,{},{},{},4,false};
    if (!put(data,t,number(8,0.7F,255)) || !put(data,w,integer(7,0x00ff00)) ||
        !put(data,skin,string(9,"Skin.dds",0)) || !put(data,skin,string(9,"Skin_n.dds",1))) return 5;
    if (parseAppearance(serializeAppearance(data)) != data) return 6;
    if (!erase(data,skin,Scope::node,9,1) || !get(data,skin) || get(data,skin)->size() != 1 ||
        !erase(data,t,Scope::item) || get(data,t) || !get(data,w)) return 7;
    if (!put(data,target(body),number(8,0,0)) || (paint(data,body).color >> 24) ||
        get(data,target(body))->size() != 5 || !erase(data,target(body),Scope::kind) || !data.overrides.empty()) return 8;
    data.overlays = false;
    if (active(data,true) || parseAppearance(serializeAppearance(data)) != data) return 9;
    PaintCatalog catalog;
    if (catalog.registerRow(0,"Marks;;body/base.dds|body/n.dds|IGNORE|body/glow.dds") != "Marks;;body/base.dds" ||
        catalog.registerRow(0,"Bad;;base.dds|../invalid.dds") || catalog.registerRow(4,"X;;base.dds") ||
        catalog.registerRow(0,"Bad;;base.dds||||||||")) return 11;
    if (!catalog.select(data,body,"BODY\\BASE.dds")) return 12;
    auto* layer = get(data,target(body));
    if (!layer || !get(*layer,9,1) || get(*layer,9,2) || !get(*layer,9,3)) return 13;
    if (!put(data,target(body),string(9,"mine.dds",1)) || !catalog.select(data,body,"simple.dds")) return 14;
    layer = get(data,target(body));
    if (!layer || !get(*layer,9,1) || get(*layer,9,3)) return 15;
    if (!catalog.select(data,{1,0,false},"body/base.dds") ||
        get(*get(data,target({1,0,false})),9,3)) return 16;
    const auto saved = data;
    if (catalog.select(data,body,"base.dds|bad.txt") || saved != data ||
        parseAppearance(serializeAppearance(data)) != data) return 17;
    using Shader=OverlayStyle::Shader;
    auto templateStyle=defaultStyle(false);
    if (templateStyle.shadows || templateStyle.selected(false)!=Shader::skin) return 48;
    for (auto kind:{Shader::standard,Shader::face,Shader::skin,Shader::hair,Shader::effect,Shader::environment,
            Shader::eye,Shader::multilayer,Shader::parallax,Shader::glow,Shader::snow,Shader::occlusion}) {
        templateStyle.shader=kind;
        if (templateStyle.selected(false)!=kind ||
            templateStyle.selected(true)!=((kind==Shader::hair || kind==Shader::effect) ? kind : Shader::skin)) return 49;
        const bool layers=kind==Shader::multilayer || kind==Shader::parallax || kind==Shader::occlusion;
        using Geometry=OverlayStyle::Geometry;
        const Geometry full{.eyeData=true,.skinInstance=true,.skinnedShader=true,.uv=true,.normal=true,.tangent=true};
        if (!templateStyle.acceptsGeometry(false,full) || !templateStyle.acceptsGeometry(true,{})) return 49;
        for (auto field:{&Geometry::eyeData,&Geometry::skinInstance,&Geometry::skinnedShader}) {
            auto missing=full;
            missing.*field=false;
            if (templateStyle.acceptsGeometry(false,missing)!=(kind!=Shader::eye)) return 49;
        }
        for (auto field:{&Geometry::uv,&Geometry::normal,&Geometry::tangent}) {
            auto missing=full;
            missing.*field=false;
            if (templateStyle.acceptsGeometry(false,missing)==layers) return 49;
        }
    }
    for (auto field:{OverlayTrack::Field::startOpacity,OverlayTrack::Field::stopOpacity,
                     OverlayTrack::Field::startAngle,OverlayTrack::Field::stopAngle}) {
        OverlayTrack bounded{{{0,{-10}},{1,{10}}},74,1,0,0,1};
        bounded.field=field;
        const auto angle=field==OverlayTrack::Field::startAngle || field==OverlayTrack::Field::stopAngle;
        if (bounded.value(0)!=(angle ? -1.F : 0.F) || bounded.value(1)!=1.F) return 50;
    }
    auto spell=defaultStyle(true);
    if (spell.tracks.size()!=1) return 21;
    auto* track=&spell.tracks.front();
    if (!track->valid() || track->value(-1)!=0 || track->value(5)!=.5F ||
        track->value(11)!=1 || track->frequency!=8 || !defaultStyle(false).tracks.empty()) return 21;
    track->interpolation=OverlayTrack::Interpolation::constant;
    if (track->value(9)!=0 || track->value(10)!=1) return 22;
    track->interpolation=OverlayTrack::Interpolation::cubic;
    if (track->value(2.5F)!=.15625F) return 23;
    track->keys[0].value={-1,1,2};
    if (track->value(-1)!=0) return 24;
    track->field=OverlayTrack::Field::specular;
    if (track->sample(-1)!=std::array{-1.F,1.F,2.F}) return 24;
    track->keys[1].in[2]=std::numeric_limits<float>::quiet_NaN();
    if (track->valid()) return 24;
    track->keys[1].in[2]=0;
    track->keys[1].time=0;
    if (track->valid()) return 24;
    if (overlayName("A [S{}]",11)!="A [S11]" || overlayName("A [%d]",3)!="A [3]" ||
        !overlayName("{}{}",1).empty() || !overlayName("X",5).empty() ||
        !overlayName("{:1024}",1).empty() || !overlayName("X{}",127).empty()) return 25;
    if (!overlayPath(overlayMesh({0,1,false})) || !overlayMesh({1,0,true}).ends_with("hands_magicoverlay.nif") ||
        overlayPath("..\\a.nif") || overlayPath("c:/x.nif") || overlayPath("a/b/../x.nif") ||
        overlayPath("/root.nif") || overlayPath("file.dds")) return 26;
    const Properties live{integer(0,42),integer(7,55),number(8,.625F),number(23,3,0),string(6,"m.esp|10"),
        string(9,"paint.dds",0),string(9,"wrong_n.dds",1)};
    TexturePaths donor{"actor.dds","actor_n.dds"};
    static_assert(std::tuple_size_v<TexturePaths> == 9);
    donor[8]="extra.dds";
    auto reset=resetTextures(live,donor,originalBlank,false);
    if (get(reset,6) || *get(reset,9,0)!=live[5] || *get(reset,9,1)!=string(9,"actor_n.dds",1) ||
        *get(reset,23,0)!=live[3] || *get(reset,0)!=live[0]) return 27;
    auto invisible=resetTextures(live,donor,originalBlank,true);
    if (*get(invisible,9,0)!=string(9,originalBlank,0) || *get(invisible,8)!=live[2] ||
        *get(live,9,0)!=string(9,"paint.dds",0) || data!=saved) return 28;
    for (auto* state:{&reset,&invisible}) {
        auto* last=get(*state,9,8);
        if (!last || *last!=string(9,"extra.dds",8)) return 49;
    }
    AppearanceData full;
    full.overrides.emplace_back(name(body),Properties{});
    for (unsigned i=0;i<1021;++i) full.overrides.front().values.push_back(number(23,2,0));
    const auto before=full;
    if (catalog.select(full,body,"a.dds|normal.dds") || full!=before ||
        setPaint(full,body,p) || full!=before) return 29;
    AppearanceData base;
    base.overlays=false;
    auto view=target(body);
    auto first=view;
    first.first=true;
    first.node="BoDy [oVl1]";
    Temporary temps;
    if (!put(base,view,number(8,.25F)) || !setTemporary(temps,first,number(8,.75F)) ||
        !setTemporary(temps,view,string(9,"other.dds",0)) || active(base,false)) return 30;
    const auto cameras=nodeViews(base,&temps,true);
    const auto& third=cameras[0].at("body [ovl1]");
    const auto& fp=cameras[1].at("body [ovl1]");
    if (*get(third,8)!=number(8,.25F) || *get(fp,8)!=number(8,.75F) ||
        get(fp,9,0) || !get(third,9,0) || !nodeViews(base,&temps,false)[1].empty()) return 31;
    if (!put(base,view,number(8,1.F))) return 32;
    supersede(temps,view,number(8,1.F,0));
    auto refreshed=nodeViews(base,&temps,true);
    if (temps.size()!=1 || *get(refreshed[1].at("body [ovl1]"),8)!=number(8,1.F) ||
        *get(refreshed[0].at("body [ovl1]"),9,0)!=string(9,"other.dds",0)) return 33;
    auto w3=w;
    w3.first=false;
    if (!setTemporary(temps,w,integer(7,1)) || !setTemporary(temps,w3,integer(7,2))) return 34;
    supersede(temps,w,integer(7,0));
    if (temps.size()!=2 || setTemporary(temps,{Kind::armor},integer(7,0)) ||
        setTemporary(temps,view,string(9,"../bad.dds",0)) || temps.size()!=2) return 35;
    AppearanceData stored;
    if (!put(stored,view,integer(7,1)) || visible(stored,false,true,true) ||
        !visible(stored,false,false,true) || !visible(stored,true,true,false)) return 36;
    stored.overlays=true;
    if (!visible(stored,false,true,false)) return 37;
    stored.overlays=false;
    if (visible(stored,false,true,true) || visible(stored,false,false,false) ||
        !visible(stored,true,true,false) || !visible(stored,false,false,true) || !get(stored,view)) return 38;
    if (!put(stored,t,integer(7,2)) || !put(stored,w,integer(7,3)) || !put(stored,skin,integer(7,4))) return 39;
    auto fpSkin=skin;
    fpSkin.first=true;
    if (!put(stored,fpSkin,integer(7,5))) return 40;
    for (bool player:{false,true}) for (auto group:{Kind::armor,Kind::skin,Kind::node,Kind::weapon}) {
        std::set<bool> views;
        visitStored(stored,group,player,[&](const Target& addr,const Properties& props) {
            if (group!=addr.kind || !views.emplace(addr.first).second || !get(props,7) ||
                (group==Kind::weapon && !addr.first)) throw std::logic_error("Wrong material group or view");
        });
        if (views.contains(true)!=player || views.contains(false)!=(group!=Kind::weapon)) return 41;
    }
    if (numeric<int>(number(8,-2.75F))!=-2 || !numeric<bool>(number(8,-.25F)) ||
        numeric<bool>(integer(7,0)) || numeric<float>(integer(0,-7))!=-7.F ||
        numeric<float>({20,0,5,true})!=1.F || numeric<int>(string(9,"t.dds",0))!=0 ||
        numeric<int>(number(8,std::numeric_limits<float>::infinity()))!=0 ||
        numeric<int>(number(8,2147483648.F))!=0) return 42;
    const auto original=stored;
    if (put(stored,view,integer(8,7)) || put(stored,view,number(7,1)) ||
        put(stored,view,{8,0,5,true}) || stored!=original ||
        !put(stored,view,{20,0,5,true})) return 43;
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 10;
}
