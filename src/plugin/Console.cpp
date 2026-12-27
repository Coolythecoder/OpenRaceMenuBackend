#include "GameQueue.h"
#include "Services.h"
#include "ConsoleReport.h"
#include "SkeletonRuntime.h"
#include "CharacterService.h"
#include "FaceRuntime.h"
#include "Items.h"
#include "NativeTints.h"
#include "Presets.h"
#include "Visuals.h"
#include "body/Body.h"
#include "orm/Commands.h"
#include "orm/PresetFiles.h"
#include "orm/Text.h"

#include <format>
#include <set>

namespace orm::plugin::services {
namespace {
using Ref = RE::TESObjectREFR;
using Function = RE::SCRIPT_FUNCTION;
Commands commands;

void print(const std::string& message)
{
    if (auto* console = RE::ConsoleLog::GetSingleton()) console->Print("%s",message.c_str());
}

bool execute(const RE::SCRIPT_PARAMETER* params,Function::ScriptData* input,Ref* ref,Ref* container,
    RE::Script* script,RE::ScriptLocals* locals,double& result,std::uint32_t& offset)
try {
    result = 0;
    if (!input || !params) return false;
    // The engine extractor uses a 16-bit string length without a buffer size.
    std::vector<char> command(65536),argument(65536);
    if (!RE::Script::ParseParameters(params,input,offset,ref,container,script,locals,command.data(),argument.data())) return false;
    const auto name = command.front() ? command.data() : "help";
    if (!commands.execute(name,ref,argument.data())) {
        print("Unknown command or argument. Use skee help");
        return false;
    }
    result = 1;
    return true;
} catch (const std::exception& ex) {
    SKSE::log::warn("Console command failed: {}",ex.what());
    return false;
}

bool preset(Ref* target,std::string_view name,bool saving)
{
    auto* actor = target ? target->As<RE::Actor>() : nullptr;
    if (!actor || !files::component(name)) {
        print("Select an actor and specify a file name without an extension");
        return true;
    }
    auto file = std::format("SKSE\\Plugins\\CharGen\\Exported\\{}.jslot",name);
    auto texture = std::format("Textures\\CharGen\\Exported\\{}.dds",name);
    auto& api = character::provider();
    const bool ok = saving ? api.SavePreset(file.c_str(),texture.c_str(),actor) :
        api.LoadPreset(file.c_str(),texture.c_str(),actor);
    print(ok ? (saving ? "Preset saved" : "Preset applied") : "Preset operation failed. Check OpenRaceMenuBackend.log");
    return true;
}

bool erase(Ref* target,const char* argument)
{
    auto section = lower(trim(argument));
    if (section == "bodymorph-cache") {
        print(std::format("Morph cache cleared ({} bytes)",body::api().ClearMorphCache()));
        return true;
    }
    auto* actor = target ? target->As<RE::Actor>() : nullptr;
    if (!actor) {
        print("Select an actor first");
        return true;
    }
    if (section == "bodymorph") {
        body::api().ClearMorphs(actor);
        body::api().UpdateModelWeight(actor);
    } else if (section == "transforms") {
        edit(subject(*actor),[](AppearanceData& data) {data.transforms.clear();});
    } else if (section == "sculpt") {
        clearSculpt(subject(*actor));
    } else if (section == "overlays") {
        visuals::overlays().EraseOverlays(actor);
    } else return false;
    requestRefresh(actor->GetFormID());
    print(std::format("Cleared {} for {:08X}",section,actor->GetFormID()));
    return true;
}

bool attachCommand(Ref* target,const char* argument)
{
    auto* actor=target ? target->As<RE::Actor>() : nullptr;
    if (!actor) {print("Select an actor first"); return true;}
    orm::attachments::Request job{0,actor->GetFormID(),false,false,true,std::string(trim(argument)),"TestRoot",{}};
    if (!job.valid()) {print("Use a relative .nif mesh path"); return true;}
    postGame([job=std::move(job),handle=actor->GetHandle(),expected=stateGeneration()] {
        if (expected!=stateGeneration()) return;
        auto actor=handle.get();
        if (!actor || actor->GetFormID()!=job.ref) return;
        RE::NiAVObject* group{};
        char error[512]{};
        if (!attachments().AttachMesh(actor.get(),job.path.c_str(),job.name.c_str(),false,true,nullptr,0,
                group,error,sizeof(error))) print(std::string("Attachment failed. ")+error);
        else print("Attached TestRoot");
    });
    return true;
}

void dumpNodes(Ref* ref,bool first)
{
    auto* root=ref ? ref->Get3D(first) : nullptr;
    if (!root) {print("Select a reference with a loaded skeleton");return;}
    std::vector<std::pair<RE::NiAVObject*,unsigned>> pending{{root,0}};
    std::set<RE::NiAVObject*> seen;
    SKSE::log::info("Skeleton {:08X} {}P",ref->GetFormID(),first ? 1 : 3);
    while (!pending.empty() && seen.size()<16384) {
        auto [object,depth]=pending.back();
        pending.pop_back();
        if (!seen.insert(object).second) continue;
        const auto& t=object->local;
        SKSE::log::info("[{}] {} xyz ({}, {}, {}) scale {}",depth,object->name.c_str(),
            t.translate.x,t.translate.y,t.translate.z,t.scale);
        if (auto* node=object->AsNode();node && depth<512)
            for (const auto& c:node->children) if (c && pending.size()<16384) pending.emplace_back(c.get(),depth+1);
    }
    print(std::format("Logged {} nodes to OpenRaceMenuBackend.log",seen.size()));
}

void dumpBiped(RE::Actor& actor)
{
    unsigned total{};
    for (bool first:{false,true}) {
        if (first && !actor.IsPlayerRef()) break;
        const auto& biped=actor.GetBiped(first);
        if (!biped) continue;
        const auto log=[&](auto& rows,bool buffered) {
            unsigned i{};
            for (auto& part:rows) {
                if (part.item || part.addon || part.partClone) {
                    ++total;
                    SKSE::log::info("{}P {} slot {} armor {:08X} addon {:08X} shape {}",first ? 1 : 3,
                        buffered ? "buffer" : "live",i,part.item ? part.item->GetFormID() : 0,
                        part.addon ? part.addon->GetFormID() : 0,part.partClone ? part.partClone->name.c_str() : "");
                }
                ++i;
            }
        };
        log(biped->objects,false);
        log(biped->bufferedObjects,true);
    }
    print(std::format("Logged {} biped entries to OpenRaceMenuBackend.log",total));
}

void publishReport(const std::string& section,const console::Report& report)
{
    SKSE::log::info("skee dump {}",section);
    for (const auto& row:report.lines) SKSE::log::info("{}",row);
    const auto status=std::format("{} rows for {}{} in OpenRaceMenuBackend.log",report.lines.size(),
        section,report.truncated?" (truncated)":"");
    SKSE::log::info("{}",status);
    print(status);
}

void bindings(Ref& ref,console::Report& report)
{
    auto* inventory=ref.GetInventoryChanges(true);
    if (!inventory || !inventory->entryList) return;
    for (auto* entry:*inventory->entryList) {
        if (!entry || !entry->object || !entry->extraLists || entry->object->IsDeleted()) continue;
        for (auto* extra:*entry->extraLists) {
            if (report.truncated) return;
            if (!extra) continue;
            auto* tag=extra->GetByType<RE::ExtraRank>();
            const auto rank=tag && tag->rank>0 ? static_cast<dyes::ID>(tag->rank) : 0U;
            auto* uid=extra->GetByType<RE::ExtraUniqueID>();
            dyes::Identity id{ref.GetFormID(),entry->object->GetFormID(),0};
            if (uid && uid->uniqueID && uid->baseID) {
                id.uid=uid->uniqueID;
                id.owner=uid->baseID;
            } else if (!rank) continue;
            if (auto item=items::store().inventoryItem(id,rank))
                report.item(item->first,item->second);
            else if (rank)
                report.line("Unmatched rank {} form {:08X} UID {}",rank,id.base,id.uid);
        }
    }
}

bool statistics(std::string_view section)
{
    using console::Section;
    if (section=="updates") {
        constexpr std::array labels{"body","transform","overlay","node","weapon","armor addon","skin","dye"};
        const auto counts=pendingUpdates();
        static_assert(labels.size()==std::tuple_size_v<ActorUpdates::Counts>);
        for (std::size_t i=0;i<labels.size();++i) print(std::format("{} pending {} updates",counts[i],labels[i]));
    } else if (section=="bodymorph") {
        const auto bodyStats=body::values().counts();
        const auto cache=body::cacheCounts();
        const auto generators=body::templateCounts();
        print(std::format("{} actors with {} morph values",bodyStats.actors,bodyStats.usage.values));
        print(std::format("{} bytes in {} cached TRI files",cache.bytes,cache.files));
        print(std::format("BodyGen has {} templates, {} male and {} female candidates",generators.loaded,
            generators.candidates[0],generators.candidates[1]));
    } else if (section=="transforms") {
        const auto counts=inspectAppearances(Section::transforms);
        print(std::format("{} references with {} node registrations and {} keys",counts.actors,counts.nodes,counts.keys));
        print(std::format("{} skeleton templates cached",equipment::cachedSkeletons()));
    } else if (section=="overlays") {
        print(std::format("{} references with stored overlays",inspectAppearances(Section::overlays).overlays));
    } else if (section=="strings") {
        const auto look=inspectAppearances(Section::strings);
        const auto morphs=body::values().counts(true);
        print(std::format("{} appearance strings using {} bytes",look.strings,look.stringBytes));
        print(std::format("{} body names and keys using {} bytes",morphs.strings,morphs.stringBytes));
    } else return false;
    return true;
}

// Keep diagnostic readbacks out of the scene traversal and release the
// renderer lock before file I/O. Each game task reads at most one texture.
struct TintDump {
    struct Entry {
        RE::NiPointer<RE::BSGeometry> shape;
        visuals::TintImage expected;
        unsigned slot;
    };
    RE::ActorHandle owner;
    std::uint64_t world{stateGeneration()};
    std::vector<Entry> pending;
    std::size_t current{},written{},skipped{};
    std::size_t remaining=512U*1024*1024;

    void collect(RE::Actor& actor,RE::BSGeometry& shape,unsigned slots)
    {
        for (unsigned i=0;i<9;++i) {
            if (!(slots&(1U<<i))) continue;
            auto data=visuals::currentTint(actor,shape,i);
            if (!data.image || pending.size()>=128) {++skipped;continue;}
            pending.push_back({RE::NiPointer<RE::BSGeometry>{&shape},std::move(data),i});
        }
    }

    bool write(RE::Actor& actor,const Entry& entry)
    {
        auto active=visuals::currentTint(actor,*entry.shape,entry.slot);
        if (!active.image || active.image!=entry.expected.image || active.path!=entry.expected.path) return false;
        auto* renderer=RE::BSGraphics::Renderer::GetSingleton();
        if (!renderer) return false;
        std::string dds;
        {
            RenderLock guard(*renderer);
            auto* data=active.image->rendererTexture;
            if (!data || !data->resourceView) return false;
            dds=graphics::captureTextureDDS(data->resourceView);
        }
        if (dds.empty() || dds.size()>remaining || world!=stateGeneration()) return false;
        if (active.path.empty()) active.path=std::format("{:08X}/slot-{}.dds",actor.GetFormID(),entry.slot);
        const auto path=files::writeTintDump(gameRoot(),active.path,dds);
        if (!path) return false;
        remaining-=dds.size();
        SKSE::log::info("Tint export {:08X} shape '{}' slot {} saved to {}",actor.GetFormID(),
            entry.shape->name.c_str(),entry.slot,*path);
        return true;
    }

    static void schedule(std::shared_ptr<TintDump> job)
    {
        postGame([job=std::move(job)] {
            if (job->world!=stateGeneration()) return;
            auto actor=job->owner.get();
            if (!actor || actor->IsDeleted()) return;
            if (job->current<job->pending.size()) {
                auto& entry=job->pending[job->current++];
                if (job->write(*actor,entry)) ++job->written;
                else ++job->skipped;
                entry={};
            }
            if (job->current<job->pending.size()) schedule(job);
            else {
                const auto message=std::format("Tint export saved {} DDS files and skipped {} slots. See OpenRaceMenuBackend.log",
                    job->written,job->skipped);
                print(message);
                SKSE::log::info("{}",message);
            }
        });
    }
};

bool tintReport(RE::Actor& actor)
{
    if (!isGameThread()) {print("Tint export needs a game frame");return true;}
    static std::weak_ptr<TintDump> active;
    if (!active.expired()) {print("A tint export is still running");return true;}
    auto job=std::make_shared<TintDump>();
    job->owner=actor.GetHandle();
    console::Report report;
    const auto look=actorLook(actor);
    for (const auto& [index,path]:look.faceTextures) report.line("Face texture {} = {}",index,path);
    std::set<RE::BSGeometry*> seen;
    for (const auto& item:items::inventory(actor,look,false)) {
        for (const auto& [shape,layers]:item.surfaces) {
            if (!item.base || !shape || !seen.insert(shape).second) continue;
            report.line("Item {:08X} shape '{}'",item.base->GetFormID(),shape->name.c_str());
            for (const auto& [key,mask]:layers)
                report.line(" Slot {} channel {} ARGB {:08X} {} {}",key.first,key.second,mask.argb,mask.blend,mask.path);
            job->collect(actor,*shape,interop::updateSlots(layers,3));
        }
    }
    publishReport("tints",report);
    if (job->pending.empty()) print("No active equipment tint textures to export");
    else {
        active=job;
        print(std::format("Queued {} tint textures for export",job->pending.size()));
        TintDump::schedule(std::move(job));
    }
    return true;
}

bool details(Ref* target,const char* argument)
{
    const auto section=lower(trim(argument));
    if (section=="updates" || section=="strings") return statistics(section);
    if (section=="skeleton_1p" || section=="skeleton_3p") {
        dumpNodes(target,section=="skeleton_1p");
        return true;
    }
    if (section=="morphnames") {
        const auto names=body::cachedNames();
        print(std::format("{} cached morph names",names.size()));
        for (const auto& name:names) print(name.c_str());
        return true;
    }
    console::Report report;
    if (section=="overrides" || section=="overlays") {
        inspectAppearances(section=="overrides" ? console::Section::overrides : console::Section::overlays,&report);
        publishReport(section,report);
        return true;
    }
    if (section=="itemdata") {
        dyes::ID after{};
        while (!report.truncated) {
            auto item=items::store().nextItem(after);
            if (!item) break;
            after=item->first;
            report.item(after,item->second);
        }
        publishReport(section,report);
        return true;
    }
    if (section=="itembinding") {
        if (!target) target=RE::PlayerCharacter::GetSingleton();
        if (!target || target->IsDeleted()) {print("Select a reference with an inventory");return true;}
        bindings(*target,report);
        publishReport(section,report);
        return true;
    }
    auto* actor=target ? target->As<RE::Actor>() : RE::PlayerCharacter::GetSingleton();
    if (!actor || actor->IsDeleted()) {print("Select an actor first");return true;}
    if (section=="equipped") {dumpBiped(*actor);return true;}
    const auto id=actor->GetFormID();
    if (section=="bodymorph") {
        const auto morphs=body::capture(id);
        print(std::format("{:08X} has {} body morph channels",id,morphs.size()));
        for (const auto& [name,keys]:morphs)
            for (const auto& [key,weight]:keys) print(std::format("{} [{}] = {}",name,key,weight));
        return true;
    }
    if (section.empty()) {
        const auto look=snapshot(subject(*actor));
        const auto morphs=body::capture(id);
        print(std::format("OpenRaceMenuBackend {}.{}.{} / {:08X} / 3D {}",ORM_VERSION_MAJOR,
            ORM_VERSION_MINOR,ORM_VERSION_PATCH,id,actor->Get3D1(false) ? "loaded" : "unloaded"));
        print(std::format("{} body channels, {} transforms, {} custom sliders, {} sculpt hosts",
            morphs.size(),look.transforms.size(),look.custom.size(),look.sculpt.size()));
    } else if (section=="transforms") {
        const auto look=snapshot(subject(*actor));
        print(std::format("{} node transforms on {:08X}",look.transforms.size(),id));
        report.transforms(look);
        publishReport(section,report);
    } else if (section=="tints") return tintReport(*actor);
    else return false;
    return true;
}

bool diagnostics(Ref* target,const char* argument)
{
    return statistics(lower(trim(argument))) || details(target,argument);
}

void builtins()
{
    commands.RegisterCommand("help","List registered commands",[](Ref*,const char*) {
        for (const auto& [name,description] : commands.help()) print("skee "+name+" "+description);
        return true;
    });
    commands.RegisterCommand("preset-save","<name>",[](Ref* r,const char* n) {return preset(r,n,true);});
    commands.RegisterCommand("preset-load","<name>",[](Ref* r,const char* n) {return preset(r,n,false);});
    commands.RegisterCommand("attach","<object>",attachCommand);
    commands.RegisterCommand("diagnostics","[bodymorph|transforms|strings|updates|overlays]",diagnostics);
    commands.RegisterCommand("dump","<bodymorph|morphnames|transforms|tints|overrides|overlays|equipped|itemdata|itembinding|skeleton_3p|skeleton_1p>",details);
    commands.RegisterCommand("erase","<bodymorph|transforms|sculpt|overlays|bodymorph-cache>",erase);
    commands.RegisterCommand("reload","tints",[](Ref* r,const char* argument) {
        if (lower(trim(argument)) != "tints") return false;
        items::initialize();
        for (auto id : items::store().owners()) requestRefresh(id);
        if (r) requestRefresh(r->GetFormID());
        print("Reloaded equipment tint definitions");
        return true;
    });
}
}  // namespace

ICommandInterface* installCommands()
{
    // Respect another mod that has already claimed this console name or the
    // legacy JobListTool slot. Do not write to any executable code.
    auto* table = Function::GetFirstConsoleCommand();
    if (!table) return nullptr;
    Function* slot{};
    for (std::size_t i=0; i<Function::Commands::kConsoleCommandsEnd; ++i) {
        auto& entry = table[i];
        if (!entry.functionName || !*entry.functionName) continue;
        if (lower(entry.functionName) == "skee" || (entry.shortName && lower(entry.shortName) == "skee")) return nullptr;
        if (std::string_view(entry.functionName) == "JobListTool") slot = &entry;
    }
    if (!slot) return nullptr;
    static RE::SCRIPT_PARAMETER parameters[] = {
        {"Command",RE::SCRIPT_PARAM_TYPE::kChar,true},
        {"Argument",RE::SCRIPT_PARAM_TYPE::kChar,true}
    };
    const auto prior = *slot;
    auto replacement = prior;
    replacement.functionName = "skee";
    replacement.shortName = "skee";
    replacement.helpString = "skee help";
    replacement.referenceFunction = false;
    replacement.SetParameters(parameters);
    replacement.executeFunction = execute;
    replacement.editorFilter = replacement.invalidatesCellList = false;
    if (!REL::safe_write(reinterpret_cast<std::uintptr_t>(slot),&replacement,sizeof(replacement),&prior,sizeof(prior))) return nullptr;
    builtins();
    return &commands;
}
}  // namespace orm::plugin::services
