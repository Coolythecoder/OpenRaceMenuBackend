// SPDX-License-Identifier: GPL-3.0-or-later
// Independent MSVC x64 consumer. Include only the declaration used by
// OBody NG, plus the two extra slots and observer other clients may use.
#include <bit>
#include <cstdint>
#include <filesystem>
#include "ReplayInput.h"
#include <iostream>
#include <set>
#include <string>
#include <tuple>
#include <string_view>
#include <new>
#include <cstddef>
#include <vector>

namespace RE {
class TESObjectREFR; class NiAVObject; class BSGeometry; class NiSkinPartition;
class NiBinaryExtraData; class TESObjectARMO; class TESObjectARMA; class NiNode;
}
#include "interop/OBody530.h"
#include "DebugReports.h"

extern "C" __declspec(dllimport) bool bodyExchange(std::uint32_t,void*,std::uint32_t);
extern "C" __declspec(dllimport) bool bodyLayout(void*,std::size_t);
extern "C" __declspec(dllimport) bool bodyDispatch(std::uint32_t,std::uint64_t);
extern "C" __declspec(dllimport) bool bodyImport(const std::uint8_t*,std::size_t,const std::uint8_t*,std::size_t);
extern "C" __declspec(dllimport) bool bodyMatches(const std::uint8_t*,std::size_t,const std::uint8_t*,std::size_t);
extern "C" __declspec(dllimport) bool bodyCheckpoint(bool);
#if defined(_DEBUG) && !defined(_DLL)
#include "orm/interop/FixedString.h"
extern "C" __declspec(dllimport) void bodyReleaseNames(std::vector<orm::interop::FixedString>*);
#endif

namespace {
using API=SKEE::IBodyMorphInterface;
using Ref=RE::TESObjectREFR;
using Node=RE::NiAVObject;
using Exchange=SKEE::InterfaceExchangeMessage;
using Callback=void(*)(Ref*,Node*,RE::BSGeometry*,RE::NiSkinPartition*,RE::NiBinaryExtraData*);
struct ClientString {std::string text;std::size_t hash;};
#if defined(_DEBUG) && !defined(_DLL)
using String=orm::interop::FixedString;
static_assert(sizeof(String)==sizeof(ClientString) && alignof(String)==alignof(ClientString));
#else
using String=ClientString;
#endif
struct Attached {
    virtual void OnAttach(Ref*,RE::TESObjectARMO*,RE::TESObjectARMA*,Node*,bool,RE::NiNode*,RE::NiNode*)=0;
};
struct FullClient : API,Attached {
    virtual void AddMorphShapeCallback(Callback,std::uint64_t)=0;
    virtual std::vector<String> GetCachedMorphNames()=0;
};

API* api{};
auto* const player=reinterpret_cast<Ref*>(std::uintptr_t{0x14});
auto* const preview=reinterpret_cast<Ref*>(std::uintptr_t{0xFF000008});
auto* const mesh=reinterpret_cast<Node*>(std::uintptr_t{0x1010});
unsigned calls{};
void shape(Ref* actor,Node* node,RE::BSGeometry* geometry,RE::NiSkinPartition* part,RE::NiBinaryExtraData* base)
{
    if (actor==player && node==mesh && !geometry && !part && !base &&
        api->HasBodyMorph(actor,"obody_blacklisted","OBody")) ++calls;
}

using Row=std::tuple<std::uintptr_t,std::string,std::string,std::uint32_t>;
struct Inspect : API::ActorVisitor,API::MorphValueVisitor {
    std::vector<Row> rows;
    std::set<Ref*> actors;
    bool valid{true};
    void Visit(Ref* ref) override
    {
        if (!ref || !actors.insert(ref).second) valid=false;
        else api->VisitMorphValues(ref,*this);
    }
    void Visit(Ref* ref,const char* name,const char* key,float value) override
    {
        const auto bits=std::bit_cast<std::uint32_t>(value);
        if (!api->HasBodyMorph(ref,name,key) || std::bit_cast<std::uint32_t>(api->GetMorph(ref,name,key))!=bits)
            valid=false;
        rows.emplace_back(reinterpret_cast<std::uintptr_t>(ref),name,key,bits);
    }
};
struct Copy : API::MorphVisitor,API::MorphKeyVisitor,API::StringVisitor {
    std::string current;
    std::set<std::string> keys;
    void Visit(Ref* actor,const char* name) override
    {
        current=name;
        api->VisitKeys(actor,name,*this);
    }
    void Visit(const char* key,float value) override {api->SetMorph(preview,current.c_str(),key,value);}
    void Visit(const char* key) override {keys.insert(key);}
};

bool roundtrip(const Inspect& before)
{
    if (!before.valid || !bodyCheckpoint(false)) return false;
    api->Revert();
    Inspect empty;
    api->VisitActors(empty);
    if (!empty.actors.empty() || !bodyCheckpoint(true)) return false;
    Inspect after;
    api->VisitActors(after);
    return after.valid && before.actors==after.actors && before.rows==after.rows;
}

int replay(std::span<const std::uint8_t> data,std::span<const std::uint8_t> names)
{
    if (!bodyImport(data.data(),data.size(),names.data(),names.size())) return 22;
    Inspect current;
    api->VisitActors(current);
    if (!roundtrip(current)) return 23;
    if (!bodyMatches(data.data(),data.size(),names.data(),names.size())) {
        std::cerr<<"Body record bytes differ after a checkpoint. Check alias spelling and key order.\n";
        return 26;
    }
    // A truncated replacement may not erase a valid previous assignment.
    if (bodyImport(data.data(),data.size()-1,names.data(),names.size())) return 24;
    if (!names.empty() && bodyImport(data.data(),data.size(),names.data(),names.size()-1)) return 27;
    Inspect retained;
    api->VisitActors(retained);
    if (!retained.valid || retained.rows!=current.rows || retained.actors!=current.actors) return 25;
    std::size_t zeros{},players{},obody{};
    for (const auto& [id,morph,key,bits]:retained.rows) {
        if ((bits&0x7FFFFFFFu)==0) ++zeros;
        if (id==0x14) ++players;
        if (key=="OBody") ++obody;
    }
    std::cout<<retained.actors.size()<<" actors, "<<retained.rows.size()<<" entries, "<<players
             <<" player, "<<obody<<" OBody, "<<zeros<<" zero. BODY and optional BNAM bytes preserved.\n";
    return 0;
}
// Select just the two native body records. CosaveCheck remains the
// whole-container validation and load-order comparison tool.
int fromSave(const std::filesystem::path& path)
try {
    namespace wire=orm::cosave;
    test_support::ReplayInput input(path);
    std::span<const std::uint8_t> body,names;
    input.each([&](auto tag,auto version,auto record) {
        if (tag!=wire::body && tag!=wire::emptyNames) return;
        auto& target=tag==wire::body ? body : names;
        if (!target.empty() || version!=1 || record.empty()) throw std::runtime_error("Invalid body record");
        target=record;
    });
    if (body.empty()) return 37;
    return replay(body,names);
} catch (const std::exception& e) {
    std::cerr<<"Cannot read co-save. "<<e.what()<<"\n";
    return 38;
}
} // namespace

int wmain(int argc,wchar_t** argv)
{
    test_support::stderrReports();
    struct Message {Exchange view;std::uint64_t end{0x0123456789ABCDEFULL};} message;
    if (bodyExchange(Exchange::kExchangeInterface,&message,4) || message.view.interfaceMap ||
        !bodyExchange(Exchange::kExchangeInterface,&message,sizeof message) ||
        message.end!=0x0123456789ABCDEFULL || !message.view.interfaceMap) return 1;
    auto* map=message.view.interfaceMap;
    api=static_cast<API*>(map->QueryInterface("BodyMorph"));
    if (!api || api->GetVersion()!=5 || map->RemoveInterface("BodyMorph") ||
        !map->AddInterface("TestAlias",api) || map->QueryInterface("testalias")!=api ||
        map->RemoveInterface("TestAlias")!=api) return 2;
    if (argc==3 && std::wstring_view(argv[1])==L"--cosave") return fromSave(argv[2]);
    if (argc!=1) {
        std::cerr<<"Usage: BodyHost [--cosave file.skse]\n";
        return 40;
    }
    auto* full=static_cast<FullClient*>(api);
    auto* observer=static_cast<Attached*>(full);
    if (!bodyLayout(observer,sizeof(String))) return 3;
    constexpr std::uint64_t priority=0x1122334455667788ULL;
    full->AddMorphShapeCallback(shape,priority);
    constexpr unsigned rounds=1024;
    for (unsigned i=0;i<rounds;++i) {
        api->Revert();
        const float part=(i+1)/1024.0F;
        api->SetMorph(player,"obody_blacklisted","OBody",0);
        api->SetMorph(player,"Hips","OBody",part);
        api->SetMorph(player,"Hips","OClothe",-0.25F);
        api->SetMorph(player,"Hips","Independent",0.5F);
        api->SetMorph(player,"Empty","Removed",0.75F);
        api->ClearBodyMorphNames(player,"empty");
        if (!api->HasMorphs(player) || !api->HasBodyMorphName(player,"EMPTY") ||
            api->GetBodyMorphs(player,"Hips")!=part+0.25F || api->HasBodyMorphKey(player,"Removed")) return 4;
        Copy copy;
        api->VisitMorphs(player,copy);
        api->VisitStrings(copy);
        if (copy.keys.size()!=6 || !copy.keys.contains("Empty") || !copy.keys.contains("OClothe") ||
            !api->HasBodyMorph(preview,"obody_blacklisted","OBody")) return 5;
        api->ClearBodyMorphKeys(preview,"OBody");
        api->ClearMorph(preview,"Hips","OClothe");
        if (api->GetBodyMorphs(preview,"hips")!=0.5F || api->HasBodyMorphKey(preview,"OBody")) return 6;
        Inspect original;
        api->VisitActors(original);
        if (original.rows.size()!=5 || !roundtrip(original) || !api->HasBodyMorphName(player,"Empty")) return 7;
        api->ClearMorphs(preview);
        if (api->HasMorphs(preview) || !api->HasBodyMorphKey(player,"OClothe")) return 8;
        api->ApplyVertexDiff(player,mesh,false);
        observer->OnAttach(player,nullptr,nullptr,mesh,true,nullptr,nullptr);
        api->ApplyBodyMorphs(player,true);
        api->ApplyBodyMorphs(player,false);
        api->UpdateModelWeight(player,true);
        api->UpdateModelWeight(player,false);
        api->SetCacheLimit(priority+i);
        if (calls!=i+1 || !bodyDispatch(calls,priority) ||
            api->ClearMorphCache()!=priority+i || api->EvaluateBodyMorphs(player)!=43) return 9;
#if defined(_DEBUG) && !defined(_DLL)
        // Construct the result directly in a caller-provided slot. Returning
        // an owning STL vector is outside the public OBody API. In /MTd the
        // DLL's debug heap cannot be freed by the executable's debug heap.
        using Names=std::vector<String>;
        alignas(Names) std::byte slot[sizeof(Names)];
        auto* result=::new (static_cast<void*>(slot)) Names(full->GetCachedMorphNames());
        struct Release { Names* p; ~Release() {bodyReleaseNames(p);} } release{result};
        const auto& names=*result;
#else
        const auto names=full->GetCachedMorphNames();
#endif
        if (names.size()!=2 || names[0].text!="Hips" || names[1].text!="FixtureWithNonInlineStorage") return 10;
        std::uint64_t hash=14695981039346656037ULL;
        for (unsigned char c:std::string_view("fixturewithnoninlinestorage")) hash=(hash^c)*1099511628211ULL;
        if (names[1].hash!=hash) return 11;
    }
#if defined(_DLL)
    std::cout<<"Shared runtime. Cached names destroyed by the client.\n";
#elif defined(_DEBUG)
    std::cout<<"Static debug runtimes. Cached names destroyed by their provider.\n";
#else
    std::cout<<"Static release runtimes. Cached names destroyed by the client.\n";
#endif
    std::cout<<rounds<<" cross-DLL OBody 5.3.0 preview copies, co-save cycles and v5 callbacks passed.\n";
}
