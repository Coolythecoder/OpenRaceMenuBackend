#include "orm/NativeAPI.h"
#include "interop/OBody530.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cmath>
#include <iostream>
#include <iomanip>
#include <sstream>
#include <limits>
#include <unordered_map>

namespace RE {
class TESObjectREFR { public: std::uint32_t id; };
class NiAVObject {};
}

namespace {
using Ref = RE::TESObjectREFR;

void check(bool ok, const char* reason)
{
    if (!ok) throw std::runtime_error(reason);
}

struct Runtime final : orm::BodyRuntime {
    Ref player{0x14}, other{0xDA}, copy{0xFF000808};
    bool enabled{true};
    bool morphsEnabled() const noexcept override { return enabled; }
    unsigned rejected{}, jobs{}, reads{}, callbacks{};
    std::uint64_t capacity{},worldId{1};
    std::uint64_t world() const noexcept override {return worldId;}
    Ref* retired{};
    unsigned holds{};
    void withReference(Ref*,const std::function<void()>& visit) override
    {
        ++holds;
        try {visit();}
        catch (...) {--holds;throw;}
        --holds;
    }
    bool current(Ref* actor,std::uint32_t form) const noexcept override {return actor!=retired && id(actor)==form;}
    std::uint32_t id(Ref* actor) const noexcept override { return actor ? actor->id : 0; }
    Ref* find(std::uint32_t value) override
    {
        for (auto* p : {&player, &other, &copy}) if (value == p->id) return p;
        return nullptr;
    }
    void apply(Ref*, bool immediate) override { jobs += immediate ? 10 : 1; }
    void weight(Ref*, bool immediate) override { jobs += immediate ? 1000 : 100; }
    void vertices(Ref*, RE::NiAVObject*, bool preload) override { reads += preload ? 2 : 1; }
    void limit(std::uint64_t bytes) override { capacity = bytes; }
    std::vector<std::string> names() override {return {"Hips","hips","Chest"};}
    std::uint64_t clearCache() override { return capacity; }
    void callback(IBodyMorphInterface::MorphShapeCallback, std::uint64_t) override { ++callbacks; }
    std::uint32_t evaluate(Ref*) override { return 3; }
    void failed(const char*) noexcept override { ++rejected; }
};

using Client = SKEE::IBodyMorphInterface;

// Match the public x64 SKSE layout. Keep these checks independent from
// any private data members of the providers.
using Id = IItemDataInterface::Identifier;
using Position = INiTransformInterface::Position;
using Rotation = INiTransformInterface::Rotation;
static_assert(sizeof(skee_u64)==8 && sizeof(skee_i32)==4 && sizeof(skee_u16)==2 && sizeof(skee_u8)==1);
static_assert(std::is_standard_layout_v<Id> && std::is_trivially_copyable_v<Id>);
static_assert(offsetof(Id,type)==0 && offsetof(Id,uid)==2 && offsetof(Id,ownerForm)==4);
static_assert(offsetof(Id,weaponSlot)==8 && offsetof(Id,slotMask)==12 && offsetof(Id,rankId)==16);
static_assert(sizeof(void*)!=8 || (sizeof(Id)==40 && alignof(Id)==8 &&
    offsetof(Id,form)==24 && offsetof(Id,extraData)==32));
static_assert(sizeof(Position)==12 && alignof(Position)==4 && offsetof(Position,z)==8);
static_assert(sizeof(Rotation)==12 && alignof(Rotation)==4 && offsetof(Rotation,heading)==0 &&
    offsetof(Rotation,attitude)==4 && offsetof(Rotation,bank)==8);
static_assert(sizeof(InterfaceExchangeMessage)==sizeof(SKEE::InterfaceExchangeMessage) &&
    offsetof(InterfaceExchangeMessage,interfaceMap)==0 && offsetof(SKEE::InterfaceExchangeMessage,interfaceMap)==0);
static_assert(sizeof(IPluginInterface)==sizeof(void*) && sizeof(IInterfaceMap)==sizeof(void*));
static_assert(std::has_virtual_destructor_v<IPluginInterface> && !std::has_virtual_destructor_v<IInterfaceMap>);
static_assert(sizeof(IBodyMorphInterface)==sizeof(Client) && sizeof(orm::CachedBodyMorphs)==2*sizeof(void*));
static_assert(IBodyMorphInterface::kCurrentPluginVersion==5 && INiTransformInterface::kCurrentPluginVersion==3);
static_assert(IItemDataInterface::kCurrentPluginVersion==3 && IActorUpdateManager::kCurrentPluginVersion==2);
static_assert(IOverlayInterface::kCurrentPluginVersion==2 && IOverrideInterface::kCurrentPluginVersion==2);
static_assert(IPresetInterface::kCurrentPluginVersion==1 && IFormTagInterface::kCurrentPluginVersion==1);
static_assert(IPresetInterface::kPresetApplyFace==0 && IPresetInterface::kPresetApplyAll==15);
static_assert(std::is_same_v<IActorUpdateManager::FlushCallback,void(*)(std::uint32_t*,std::uint32_t)>);
static_assert(std::is_same_v<ICommandInterface::CommandCallback,bool(*)(RE::TESObjectREFR*,const char*)>);
static_assert(std::is_same_v<IOverlayInterface::OverlayInstallCallback,void(*)(RE::TESObjectREFR*,RE::NiAVObject*)>);
static_assert(std::is_same_v<decltype(&IAttachmentInterface::AttachMesh),
    bool(IAttachmentInterface::*)(RE::TESObjectREFR*,const char*,const char*,bool,bool,const char**,
        std::uint32_t,RE::NiAVObject*&,char*,std::uint64_t)>);

void testExchangeNames()
{
    // Test routing and lifetime only. These probes do not provide the
    // services themselves, which have independent behavioral tests.
    struct Probe final : IPluginInterface {
        std::uint32_t GetVersion() override { return 0; }
        void Revert() override {}
    };
    constexpr std::array names{"BodyMorph","NiTransform","Attachment","ItemData",
        "Command","ActorUpdateManager","Overlay","Override","Preset","FormTag","FaceMorph","TintMask"};
    std::array<Probe,names.size()> services{};
    orm::Interfaces map;
    for (std::size_t i=0; i<names.size(); ++i) map.provide(names[i],services[i]);
    for (std::size_t i=0; i<names.size(); ++i)
        check(map.builtin(names[i],0)==&services[i] && !map.builtin(names[i],1),
            "Direct query requires the service's exact version including zero");
    check(!map.builtin(nullptr,0) && !map.builtin("",0) && !map.builtin("Unknown",0) &&
        !map.builtin(std::string(8192,'X').c_str(),0),"Invalid direct request");
    orm::Interfaces partial;
    check(partial.AddInterface("Command",&services[0]) &&
        partial.QueryInterface("Command")==&services[0] && !partial.builtin("Command",0),
        "A third-party registration cannot impersonate a missing built-in");
    struct Extended {
        InterfaceExchangeMessage exchange;
        std::uint64_t tail{0x8877665544332211ULL};
    } request;
    constexpr auto type = static_cast<std::uint32_t>(InterfaceExchangeMessage::kMessage_ExchangeInterface);
    check(map.exchange(type, &request, sizeof(request)) && request.exchange.interfaceMap == &map &&
        request.tail == 0x8877665544332211ULL, "Exchange overwrote message extension");
    auto* api = request.exchange.interfaceMap;
    for (std::size_t i=0; i<names.size(); ++i) {
        std::string alternate{names[i]};
        for (auto& c : alternate) c=static_cast<char>(c ^ 0x20);
        check(api->QueryInterface(alternate.c_str()) == &services[i] &&
            !api->AddInterface(alternate.c_str(), &services[(i+1)%names.size()]) &&
            !api->RemoveInterface(alternate.c_str()), "Folded service name or ownership");
    }
    check(!api->QueryInterface(nullptr) && !api->RemoveInterface(nullptr) &&
        !api->AddInterface(nullptr,&services[0]) && !api->AddInterface("",&services[0]) &&
        !api->AddInterface("client",nullptr),"Rejected map inputs");
    std::string owned="AnExample";
    check(api->AddInterface(owned.c_str(),&services[0]),"Optional service registration");
    owned.assign("changed");
    check(api->QueryInterface("ANEXAMPLE")==&services[0] &&
        !api->AddInterface("anexample",&services[1]) &&
        api->RemoveInterface("anExample")==&services[0] &&
        !api->QueryInterface("AnExample"),"Owned registration and case-insensitive removal");
}

void testOBodySnapshots()
{
    Runtime runtime;
    obm::Store store;
    static unsigned snapshots{};
    static Ref* last{};
    orm::BodyMorphAPI ordinary(store,runtime);
    orm::BodyMorphAPI observed(store,runtime,[](Ref* actor) noexcept {
        ++snapshots;
        last=actor;
    });
    orm::Interfaces shared;
    shared.provide("BodyMorph",ordinary);
    check(shared.builtin("bodymorph",5)==&ordinary && !shared.builtin("BodyMorph",4) &&
        !shared.builtin("BodyMorph",6) && !shared.builtin("BodyMorph",0),
        "Direct client received the wrong BodyMorph service or version");
    orm::OBodyInterfaces clients(shared,observed);
    constexpr auto type=SKEE::InterfaceExchangeMessage::kExchangeInterface;
    InterfaceExchangeMessage message{};
    check(!clients.exchange(0,&message,sizeof(message),"OBody") &&
        !clients.exchange(type,&message,1,"OBody") && !clients.exchange(type,nullptr,sizeof(message),"OBody") &&
        !message.interfaceMap, "OBody exchange skipped message validation");
    for (const auto* sender : std::array<const char*,5>{nullptr,"","Body","OBodyExtra","AnotherMod"}) {
        check(clients.exchange(type,&message,sizeof(message),sender) && message.interfaceMap==&shared &&
            message.interfaceMap->QueryInterface("BodyMorph")==&ordinary,"OBody observer leaked to a client");
    }
    check(clients.exchange(type,&message,sizeof(message),"oBoDy") && message.interfaceMap==&clients &&
        message.interfaceMap->QueryInterface("bOdYmOrPh")==&observed,"Missing OBody view");
    check(!clients.QueryInterface(nullptr) && !clients.AddInterface("bodymorph",&ordinary) &&
        !clients.RemoveInterface("BODYMORPH") && clients.AddInterface("Extra",&ordinary) &&
        shared.RemoveInterface("Extra")==&ordinary && shared.AddInterface("Other",&ordinary) &&
        clients.QueryInterface("Other")==&ordinary && clients.RemoveInterface("Other")==&ordinary,
        "OBody view split registry or ownership");

    // Use the actual OBody NG declarations for both populated and empty snapshots.
    SKEE::InterfaceExchangeMessage request{};
    check(clients.exchange(type,&request,sizeof(request),"OBody") && request.interfaceMap,"OBody request failed");
    auto* api=static_cast<Client*>(request.interfaceMap->QueryInterface("BodyMorph"));
    check(api && api->GetVersion()==5,"OBody lost v5");
    struct Names final : Client::MorphVisitor, IBodyMorphInterface::MorphVisitor {
        unsigned count{};
        void Visit(Ref*,const char*) override {++count;}
    } names;
    auto* player=&runtime.player;
    ordinary.VisitMorphs(player,names);
    api->VisitMorphs(nullptr,names);
    runtime.retired=player;
    api->VisitMorphs(player,names);
    runtime.retired=nullptr;
    check(!snapshots && !names.count,"Unrelated or retired actor triggered a preview");
    api->VisitMorphs(player,names);
    check(snapshots==1 && last==player && !names.count && !ordinary.HasMorphs(player),
        "Empty player snapshot was skipped or created data");
    api->SetMorph(player,"Waist","OBody",.5F);
    ordinary.SetMorph(player,"Hips","Other",.25F);
    ordinary.VisitMorphs(player,names);
    check(snapshots==1 && names.count==2 && ordinary.GetMorph(player,"Waist","OBody")==.5F &&
        api->GetMorph(player,"Hips","Other")==.25F,"Views lost shared morphs or observer isolation");
    api->VisitMorphs(player,names);
    check(snapshots==2 && last==player && names.count==4,"Expected one preview notification per snapshot");
    api->VisitMorphs(&runtime.other,names);
    check(snapshots==3 && last==&runtime.other && names.count==4 && !runtime.holds && !runtime.rejected,
        "NPC target switch or actor lifetime lost");
    last=nullptr;
}

// The consumer uses the real, unmodified OBody NG 5.3.0 declaration. The
// provider lives in a different translation unit using the full v5 interface.
void exerciseClient(SKEE::InterfaceExchangeMessage& message, Runtime& runtime)
{
    auto* map = message.interfaceMap;
    check(map && !map->QueryInterface("Missing"), "Invalid interface map");
    auto* api = static_cast<Client*>(map->QueryInterface("bodyMORPH"));
    check(api && api->GetVersion() == 5, "OBody cannot discover BodyMorph");
    check(!map->RemoveInterface("BodyMorph") && !map->AddInterface("BodyMorph", api), "Built-in replaced");
    check(map->AddInterface("Example", api) && map->QueryInterface("Example") == api &&
        map->RemoveInterface("Example") == api, "Third-party registration");
    auto* player = &runtime.player;
    auto* copy = &runtime.copy;
    RE::NiAVObject node;
    api->ApplyVertexDiff(player, &node, true);
    check(runtime.reads == 2, "Skin TRI cache preload");
    runtime.enabled=false;
    api->SetMorph(player, "Test", "OBody", 0);
    api->ApplyVertexDiff(player,&node,true);
    api->ApplyVertexDiff(player,&node,false);
    api->ApplyBodyMorphs(player,true);
    api->ApplyBodyMorphs(player,false);
    api->UpdateModelWeight(player,true);
    api->UpdateModelWeight(player,false);
    check(runtime.reads==2 && !runtime.jobs, "Disabled morphs still preloaded a TRI or scheduled a mesh");
    check(api->HasBodyMorph(player,"Test","OBody") && api->EvaluateBodyMorphs(player)==3,
        "Disabling deformation suppressed zero keys or independent BodyGen queries");
    api->ClearMorphs(player);
    runtime.enabled=true;
    api->SetMorph(player, "obody_blacklisted", "OBody", 0);
    api->SetMorph(player, "Waist", "OBody", 0.75F);
    api->SetMorph(player, "Waist", "OClothe", -0.25F);
    api->SetMorph(player, "Waist", "AnotherMod", 0.125F);
    check(api->HasBodyMorph(player, "obody_blacklisted", "OBody") &&
        api->HasBodyMorphName(player, "Waist") && api->HasBodyMorphKey(player, "OClothe"), "Lost marker");
    check(api->GetBodyMorphs(player, "Waist") == 0.625F &&
        api->GetMorph(player, "Waist", "OBody") == 0.75F, "Separate key and total values");

    struct Names : Client::MorphVisitor {
        std::vector<std::string> names;
        void Visit(Ref*, const char* name) override { names.emplace_back(name); }
    } names;
    struct Keys : Client::MorphKeyVisitor {
        Client* api{};
        Ref* copy{};
        std::string name;
        void Visit(const char* key, float value) override { api->SetMorph(copy, name.c_str(), key, value); }
    } keys;
    keys.api = api;
    keys.copy = copy;
    api->VisitMorphs(player, names);
    for (const auto& name : names.names) {
        keys.name = name;
        api->VisitKeys(player, name.c_str(), keys);
    }
    check(names.names.size() == 2 && api->GetBodyMorphs(copy, "Waist") == 0.625F, "Preview clone");
    api->ClearBodyMorphKeys(copy, "OClothe");
    api->ClearBodyMorphKeys(copy, "OBody");
    check(api->GetBodyMorphs(copy, "Waist") == 0.125F &&
        api->HasBodyMorphKey(player, "OClothe"), "Clearing affected unrelated keys or actor");
    api->ApplyBodyMorphs(copy, true);
    api->ApplyBodyMorphs(player, false);
    api->UpdateModelWeight(player, true);
    check(runtime.jobs == 1011 && api->EvaluateBodyMorphs(player) == 3, "Incorrect update dispatch");
    api->ClearMorphs(copy);
    check(!api->HasMorphs(copy) && api->HasMorphs(player), "Clone retained after clear");

    struct Actors : Client::ActorVisitor {
        std::vector<Ref*> seen;
        void Visit(Ref* ref) override { seen.push_back(ref); }
    } actors;
    struct Strings : Client::StringVisitor {
        std::set<std::string> seen;
        void Visit(const char* s) override { seen.emplace(s); }
    } strings;
    struct Values : Client::MorphValueVisitor {
        unsigned count{};
        void Visit(Ref*, const char*, const char*, float) override { ++count; }
    } values;
    api->VisitActors(actors);
    api->VisitStrings(strings);
    api->VisitMorphValues(player, values);
    check(actors.seen == std::vector<Ref*>{player} && strings.seen.contains("OClothe") &&
        values.count == 4, "Visitor slots");
    api->SetCacheLimit(12345);
    check(api->ClearMorphCache() == 12345, "Cache slots");
    api->ClearMorph(player, "Waist", "AnotherMod");
    api->ClearBodyMorphNames(player, "Waist");
    // The reference clears the inner key table and retains the name.
    check(api->HasBodyMorphName(player,"Waist") && api->HasMorphs(player) &&
        !api->HasBodyMorphKey(player,"OClothe") && api->GetBodyMorphs(player,"Waist")==0, "Name clear");
    api->SetMorph(player, "Invalid", "OBody", std::numeric_limits<float>::quiet_NaN());
    api->SetMorph(player, nullptr, "OBody", 1);
    api->SetMorph(nullptr, "Invalid", "OBody", 1);
    check(runtime.rejected == 3 && !api->HasBodyMorphName(player, "Invalid"), "Invalid client data accepted");
    api->ClearMorph(player,"",nullptr);
    api->ClearBodyMorphKeys(player,"");
    api->ClearBodyMorphNames(player,nullptr);
    check(api->HasMorphs(player) && !api->HasBodyMorphKey(player,"") && !api->HasBodyMorphName(player,nullptr) &&
        api->GetBodyMorphs(player,"")==0 && api->GetMorph(player,"",nullptr)==0 && runtime.rejected==3,
        "Unused Papyrus parameters changed state or raised an error");
    api->Revert();
    check(!api->HasMorphs(player), "Revert");
}

void interruptedVisit(Client& api,Runtime& runtime,obm::Store& store)
{
    store.replace({{20,"Hips","A",1.f},{20,"Hips","B",2.f},{20,"Waist","A",.5f},{218,"Waist","B",1.f}});
    struct Abort : Client::ActorVisitor,Client::MorphVisitor,Client::MorphKeyVisitor,
        Client::MorphValueVisitor,Client::StringVisitor {
        Runtime& runtime;
        int calls{};
        explicit Abort(Runtime& r):runtime(r) {}
        void stop() {++calls;++runtime.worldId;}
        void Visit(Ref*) override {stop();}
        void Visit(Ref*,const char*) override {stop();}
        void Visit(const char*,float) override {stop();}
        void Visit(Ref*,const char*,const char*,float) override {stop();}
        void Visit(const char*) override {stop();}
    } abort(runtime);
    api.VisitActors(abort);
    check(abort.calls==1,"Delivered actor after a world switch");
    api.VisitMorphs(&runtime.player,abort);
    check(abort.calls==2,"Delivered morph after a world switch");
    api.VisitKeys(&runtime.player,"Hips",abort);
    check(abort.calls==3,"Delivered key after a world switch");
    api.VisitMorphValues(&runtime.player,abort);
    check(abort.calls==4,"Delivered value after a world switch");
    api.VisitStrings(abort);
    check(abort.calls==5,"Delivered string after a world switch");
    struct Retire : Client::MorphValueVisitor {
        Runtime& runtime;
        int calls{};
        bool pinned{};
        explicit Retire(Runtime& r):runtime(r) {}
        void Visit(Ref* actor,const char*,const char*,float) override
        {
            ++calls;
            pinned=runtime.holds==1;
            runtime.retired=actor;
        }
    } retire(runtime);
    api.VisitMorphValues(&runtime.player,retire);
    check(retire.calls==1 && retire.pinned && !runtime.holds,"Retired actor reused or not held for visit");
    runtime.retired=nullptr;
    api.Revert();
}

void visitorOrder(Client& api,Runtime& runtime,obm::Store& store)
{
    struct Collector : Client::MorphKeyVisitor,Client::MorphValueVisitor,Client::StringVisitor {
        std::vector<std::string> keys,values,strings;
        float legacy{};
        void Visit(const char* key,float value) override {
            keys.emplace_back(key);
            legacy=value>legacy ? value : legacy+value;
        }
        void Visit(Ref*,const char* name,const char* key,float) override {
            if (std::string_view(name)=="Hips") values.emplace_back(key);
        }
        void Visit(const char* name) override {strings.emplace_back(name);}
    };
    auto* ref=&runtime.player;
    store.setMerge(obm::Merge::legacy);
    std::unordered_map<std::string,float,obm::NameHash,obm::NameEqual> reference;
    for (int i=0;i<96;++i) {
        const auto key="client"+std::to_string(i);
        const float part=(i%9-4)*0.125F;
        api.SetMorph(ref,"Hips",key.c_str(),part);
        reference[key]=part;
        Collector c;
        api.VisitKeys(ref,"hips",c);
        api.VisitMorphValues(ref,c);
        api.VisitStrings(c);
        std::vector<std::string> order;
        for (const auto& [name,_]:reference) order.push_back(name);
        check(c.keys==order && c.values==order && c.legacy==api.GetBodyMorphs(ref,"HIPS"),
            "Native key visitors did not follow the calculation order");
        order.insert(order.begin(),"Hips");
        check(c.strings==order,"String visitor owner order");
    }
    store.replace({{20,"Hips","OBody",0.75f},{20,"Waist","Third",0.5f},{20,"hips","CBBE",-0.25f}},
        std::array<obm::EmptyName,1>{{{20,"Zero"}}});
    Collector aliases;
    api.VisitStrings(aliases);
    check(aliases.strings.size()==6 && aliases.strings.front()=="Hips" &&
        aliases.strings.back()=="Zero" && std::ranges::count(aliases.strings,"hips")==0,
        "Aliases yielded duplicate morph names");
    api.Revert();
    store.setMerge(obm::Merge::add);
}

// Feed actual compiled client arguments through the same v5 calls used by
// the Papyrus bindings. Exercise both zero-valued markers and ordinary keys.
void replay(std::istream& rows,Client& api,Runtime& runtime,obm::Store& store)
{
    api.Revert();
    auto* actor=&runtime.player;
    std::size_t count{};
    for (std::string line;std::getline(rows,line);) {
        std::istringstream input(line);
        std::string name,key;
        float value{};
        int refresh{};
        check(bool(input>>std::quoted(name)>>std::quoted(key)>>value>>refresh) &&
            !name.empty() && !key.empty() && name.size()<=1024 && key.size()<=1024 && std::isfinite(value) &&
            (refresh==0 || refresh==1) && (input>>std::ws).eof() && ++count<=10000,"invalid replay request");
        api.SetMorph(actor,name.c_str(),key.c_str(),value);
        const auto before=runtime.jobs;
        if (refresh) api.UpdateModelWeight(actor,false);
        check(runtime.jobs==before+(refresh ? 100U : 0U),"client weight change did not reach runtime");
        check(!api.HasBodyMorph(&runtime.other,name.c_str(),key.c_str()),"client changed another actor");
        const auto data=obm::encodeState(store.entries());
        api.Revert();
        store.replace(obm::decodeState(data));
        check(api.HasBodyMorph(actor,name.c_str(),key.c_str()) && api.HasBodyMorphKey(actor,key.c_str()) &&
            api.GetMorph(actor,name.c_str(),key.c_str())==value && obm::encodeState(store.entries())==data,
            "client morph disappeared across a restore");
    }
    check(count!=0,"no client requests for replay");
    api.Revert();
    std::cout<<count<<" v5 client writes, updates and serialized values verified\n";
}
}

int main(int argc,char** argv)
try {
    testExchangeNames();
    testOBodySnapshots();
    obm::Store store;
    Runtime runtime;
    orm::BodyMorphAPI provider(store, runtime);
    orm::Interfaces map;
    map.provide("BodyMorph", provider);
    SKEE::InterfaceExchangeMessage request{};
    const auto type = SKEE::InterfaceExchangeMessage::kExchangeInterface;
    check(!map.exchange(type, nullptr, sizeof(request)) && !map.exchange(type, &request, 1) &&
        !map.exchange(0, &request, sizeof(request)) && !request.interfaceMap, "Invalid message mutated client");
    check(map.exchange(type, &request, sizeof(request)), "Exchange failed");
    exerciseClient(request, runtime);
    auto* client=static_cast<Client*>(request.interfaceMap->QueryInterface("BodyMorph"));
    visitorOrder(*client,runtime,store);
    interruptedVisit(*client,runtime,store);
    if (argc==2 && std::string_view(argv[1])=="--trace") replay(std::cin,*client,runtime,store);
    else {
        check(argc==1,"unexpected client option");
        std::istringstream samples(
            "obody_processed OBody 0 0\n"
            "Waist RaceMenuMorphsCBBE.esp -0.125 1\n"
            "Waist RaceMenuMorphsHIMBO.esp 0.5 1\n"
            "Waist OClothe 0 0\n");
        replay(samples,*client,runtime,store);
    }
    provider.AddMorphShapeCallback([](Ref*, RE::NiAVObject*, RE::BSGeometry*, RE::NiSkinPartition*,
        RE::NiBinaryExtraData*) {}, 2);
    check(runtime.callbacks == 1, "v5 callback slot");
    auto* extra=static_cast<orm::CachedBodyMorphs*>(map.QueryInterface("BodyMorph"));
    RE::NiAVObject root;
    auto* attachment=static_cast<IAddonAttachmentInterface*>(extra);
    const auto reads=runtime.reads;
    attachment->OnAttach(&runtime.player,nullptr,nullptr,&root,false,nullptr,nullptr);
    check(runtime.reads==reads,"attached without a registered morph");
    provider.SetMorph(&runtime.player,"Temp","A",0.5f);
    attachment->OnAttach(&runtime.player,nullptr,nullptr,&root,false,nullptr,nullptr);
    check(runtime.reads==reads+2,"attachment route");
    provider.ClearMorphs(&runtime.player);
    auto cached=extra->GetCachedMorphNames();
    check(cached.size()==2 && cached[0].text=="Hips" && cached[0].hash==obm::NameHash{}("hips")
        && cached[1].text=="Chest","Concrete cached names slot");
    struct Strings : IBodyMorphInterface::StringVisitor {
        std::vector<std::string> values;
        void Visit(const char* name) override {values.emplace_back(name);}
    } strings;
    provider.SetMorph(&runtime.player,"A","K",0);
    provider.SetMorph(&runtime.player,"B","K",1);
    provider.SetMorph(&runtime.other,"A","K",0);
    provider.VisitStrings(strings);
    check(strings.values==std::vector<std::string>{"A","K","B","K","A","K"},"Per-morph strings visit");
    provider.Revert();
    store.replaceActor(1, {{"Test", {{"K", 0.2F}}}});
    try {
        store.replaceActor(1, {{"Invalid", {{"", 3.0F}}}});
        return 1;
    } catch (const obm::Error&) {}
    check(store.get(1, "Test", "K") == 0.2F, "Failed replacement mutated state");
    std::cout << "OBody NG 5.3.0 exchange, keyed values, preview copy, clear and update calls passed\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
