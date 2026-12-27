#include "obm/Core.h"
#include "PluginOrder.h"
#include "orm/AppearanceData.h"
#include "orm/AttachmentJobs.h"
#include "orm/Dyes.h"
#include "orm/Cosave.h"
#include "orm/Migration.h"
#include "orm/PaintLoad.h"
#include "orm/Restore.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <span>
#include <tuple>

// Read-only check of backend records or an original SKEE migration.
namespace {
using ID = std::uint32_t;
using Reader=offline::Input;

// Exercise the same all-or-nothing publication path as the plugin, using
// detached stores and no SKSE calls. The byte comparisons below are a
// separate check that loading and saving did not change the wire data.
struct World {
    obm::Store morphs;
    orm::dyes::Store items{{}};
    orm::attachments::Queue jobs;
    std::mutex lock;
    orm::cosave::Looks looks;
    orm::cosave::Bases bases;
    orm::cosave::Sources sources;
    orm::Position offsets{};
    orm::cosave::Target target() {return {morphs,items,jobs,lock,looks,bases,sources,offsets};}
};

// Model an immediate save and reload of the committed, non-preview state.
// Hold every ORMB record in memory. No path or save stream is opened for output.
using Blocks=std::vector<std::pair<ID,obm::Bytes>>;
Blocks encode(World& world)
{
    using namespace orm::cosave;
    auto word=[](ID value) {
        obm::Bytes bytes;
        for (unsigned i=0;i<4;++i) bytes.push_back(static_cast<std::uint8_t>(value>>(8*i)));
        return bytes;
    };
    Blocks records{{plan,{}}};
    std::vector<obm::EmptyName> names;
    records.emplace_back(body,obm::encodeState(world.morphs.entries(&names)));
    if (!names.empty()) records.emplace_back(emptyNames,obm::encodeEmptyNames(names));
    AppearanceBudget budget;
    std::size_t appearances{};
    for (const auto& [subject,data]:world.looks) {
        if (data.empty()) continue;
        auto payload=word(subject.id);
        payload.push_back(subject.female ? 1 : 0);
        auto json=orm::serializeAppearance(data);
        budget.json(json.size());
        payload.insert(payload.end(),json.begin(),json.end());
        records.emplace_back(world.bases.contains(subject.id) ? face : look,std::move(payload));
        ++appearances;
    }
    auto add=[&](ID tag,const std::string& text) {
        validateSize(tag,text.size());
        records.emplace_back(tag,obm::Bytes(text.begin(),text.end()));
    };
    add(item,world.items.save());
    const auto pending=world.jobs.snapshot();
    if (!pending.empty()) add(attachment,orm::attachments::encode(pending));
    const bool hasView=world.offsets!=orm::Position{};
    if (hasView) {
        const auto data=encodeView(world.offsets);
        records.emplace_back(view,obm::Bytes(data.begin(),data.end()));
    }
    records.front().second=word(plannedRecords(appearances,!names.empty(),!pending.empty(),hasView));
    return records;
}

void cycle(World& source)
{
    const auto blocks=encode(source);
    World restored;
    orm::cosave::Transaction next;
    auto input=[&,i=std::size_t{}]() mutable -> std::optional<orm::migration::Record> {
        if (i==blocks.size()) return {};
        const auto& b=blocks[i++];
        return orm::migration::Record{b.first,1,b.second};
    };
    if (!next.backend(input,[](ID id){return id;})) throw std::runtime_error("Empty simulated restore");
    next.publish(restored.target());
    if (next.report().skipped || next.report().unresolved || encode(restored)!=blocks)
        throw std::runtime_error("Simulated ORMB re-save changed after load");
    std::cout<<blocks.size()<<" ORMB records stable across an in-memory save, reload and second save.\n";
}

void restore(Reader records,ID count,const orm::cosave::Resolve& form,bool resave,World& world)
{
    orm::cosave::Transaction tx;
    auto next=[&]() -> std::optional<orm::migration::Record> {
        if (!count) return {};
        --count;
        const auto tag=records.word(),version=records.word();
        return orm::migration::Record{tag,version,records.take(records.word())};
    };
    if (!tx.backend(next,form) || !records.bytes.empty())
        throw std::runtime_error("Mismatched ORMB section length");
    tx.publish(world.target());
    if (resave) cycle(world);
    const auto& r=tx.report();
    std::cout<<"ORMB dry run, "<<r.imported()<<" records imported, "<<r.skipped<<" skipped, "
        <<r.names<<" empty morph names, "<<r.requests<<" pending attachments, "
        <<r.unresolved<<" unresolved.\n";
}

void migrate(Reader input,ID count,const orm::cosave::Resolve& form,offline::Comparison* mapping,bool female,World& world)
{
    // Skyrim alone knows which dynamic forms survived and can resolve
    // texture names. Use opaque numeric identifiers during this dry run.
    const orm::migration::Remap remap{form,
        [&](std::uint64_t h){return form(static_cast<ID>(h));},
        [&](ID id){if (mapping) ++mapping->identifiers;return std::to_string(id);},female};
    auto state = orm::migration::read([&]() -> std::optional<orm::migration::Record> {
        if (!count) return {};
        --count;
        const auto type = input.word();
        const auto version = input.word();
        return orm::migration::Record{type,version,input.take(input.word())};
    },remap);
    if (!input.bytes.empty() || count) throw std::runtime_error("Mismatched SKEE section length");
    obm::Store values;
    values.replace(state.body,state.emptyNames);
    std::vector<obm::EmptyName> names;
    const auto encoded = obm::encodeState(values.entries(&names));
    const auto cleared=obm::encodeEmptyNames(names);
    obm::Store reloaded;
    reloaded.replace(obm::decodeState(encoded),obm::decodeEmptyNames(cleared));
    if (encoded!=obm::encodeState(reloaded.entries(&names)) || cleared!=obm::encodeEmptyNames(names)) throw std::runtime_error("Migrated BODY changed");
    std::size_t zeros{},nodes{},keys{},sculpts{},custom{};
    for (const auto& e : state.body) if (e.value==0.F) ++zeros;
    for (const auto& [actor,data] : state.looks) {
        custom+=data.custom.size();
        sculpts+=data.sculpt.size();
        nodes+=data.transforms.size();
        for (const auto& node : data.transforms) keys+=node.keys.size();
    }
    std::cout << (mapping ? "SKEE migration dry run, translated IDs. " : "SKEE migration dry run, original IDs. ") << state.records << " records, "
        << state.body.size() << " keyed values (" << zeros << " zero) on " << values.actors().size()
        << " actors, " << custom << " face sliders, " << sculpts << " sculpt hosts, " << nodes
        << " nodes, " << keys << " transform keys, " << state.looks.size() << " looks, "
        << names.size() << " empty morph names, " << state.unknown << " unknown, " << state.skippedBlends << " missing blend names, "
        << state.unresolved << " unresolved, " << state.skippedBodyValues << " skipped body values, "
        << state.imported() << " imported, " << state.skipped << " skipped, " << state.unsupported
        << " unsupported, " << state.rejected << " rejected, " << state.missingItems << " missing items, "
        << state.discardedProperties << " discarded properties.\n";
    orm::cosave::Transaction tx;
    tx.legacy(std::move(state));
    tx.publish(world.target());
    if (mapping) {
        std::cout<<tx.report().retiredTransforms<<" transient equipment transform keys retired.\n";
        cycle(world);
    }
    if (encoded!=obm::encodeState(world.morphs.entries(&names)) || cleared!=obm::encodeEmptyNames(names))
        throw std::runtime_error("Published state differs from migration");
}

obm::Bytes read(const std::filesystem::path& file)
{
    const auto size = std::filesystem::file_size(file);
    if (size > 512*1024*1024 || size < 20) throw std::runtime_error("Unexpected co-save size");
    obm::Bytes bytes(static_cast<std::size_t>(size));
    std::ifstream stream(file,std::ios::binary);
    if (!stream.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(size))) {
        throw std::runtime_error("Cannot read co-save");
    }
    return bytes;
}

void inspect(std::span<const std::uint8_t> bytes,offline::Comparison* mapping,bool female,World& world)
{
    const orm::cosave::Resolve form=[mapping](ID id) {return mapping ? mapping->form(id) : id;};
    Reader input{bytes};
    if (input.word() != 0x45534b53 || input.word() != 1) throw std::runtime_error("Expected SKSE v1 co-save");
    input.take(8);
    auto plugins = input.word();
    bool body = false, items = false, pending = false;
    std::optional<Reader> legacy;
    ID legacyCount{};
    bool own{},sawBackend{},sawNames{};
    std::vector<obm::Entry> values;
    std::vector<obm::EmptyName> names;
    std::set<std::pair<ID,bool>> subjects;
    orm::cosave::AppearanceBudget budget;
    while (plugins--) {
        auto id = input.word();
        auto count = input.word();
        Reader records{input.take(input.word())};
        if (id == orm::migration::provider) {
            if (legacy) throw std::runtime_error("Duplicate SKEE section");
            legacy = records;
            legacyCount = count;
        }
        if (id != orm::cosave::provider) continue;
        if (sawBackend) throw std::runtime_error("Duplicate ORMB section");
        sawBackend = true;
        own = count!=0;
        if (own) restore(records,count,form,mapping!=nullptr,world);
        while (count--) {
            const auto type = records.word();
            const auto version = records.word();
            auto payload = records.take(records.word());
            if (version!=1) continue; // The transaction already checked known types.
            if (type == orm::cosave::body) {
                if (body) throw std::runtime_error("Duplicate BODY");
                body = true;
                values = obm::decodeState(payload);
                obm::Store store;
                store.replace(values);
                const auto encoded = obm::encodeState(store.entries());
                if (!std::ranges::equal(encoded,payload)) throw std::runtime_error("Morph round trip changed bytes");
                std::cout << "Round-tripped " << values.size() << " keyed values on " << store.actors().size()
                          << " actors, byte for byte.\n";
            } else if (type==orm::cosave::emptyNames) {
                if (sawNames) throw std::runtime_error("Duplicate BNAM");
                sawNames=true;
                names=obm::decodeEmptyNames(payload);
                if (!std::ranges::equal(obm::encodeEmptyNames(names),payload)) throw std::runtime_error("BNAM changed");
            } else if (type == orm::cosave::look || type == orm::cosave::face) {
                budget.record(payload.size());
                Reader record{payload};
                auto actor = record.word();
                auto sex = record.take(1).front();
                if (!actor || sex > 1 || !subjects.emplace(actor,sex != 0).second) throw std::runtime_error("Invalid LOOK");
                const auto look = orm::parseAppearance({reinterpret_cast<const char*>(record.bytes.data()),record.bytes.size()});
                if (orm::parseAppearance(orm::serializeAppearance(look)) != look) throw std::runtime_error("LOOK changed");
            } else if (type == orm::cosave::view) {
                const auto& offsets=world.offsets;
                if (!std::ranges::equal(orm::cosave::encodeView(offsets),payload))
                    throw std::runtime_error("VIEW changed");
                std::cout<<"Editor offsets: Horizontal "<<offsets[0]<<", Distance "<<offsets[1]
                         <<", Height "<<offsets[2]<<'\n';
            } else if (type == orm::cosave::attachment) {
                if (pending) throw std::runtime_error("Duplicate ATTA");
                pending = true;
                std::string_view bytesView{reinterpret_cast<const char*>(payload.data()),payload.size()};
                auto jobs = orm::attachments::decode(bytesView);
                if (orm::attachments::encode(jobs)!=bytesView) throw std::runtime_error("ATTA changed");
            } else if (type == orm::cosave::item) {
                if (items) throw std::runtime_error("Duplicate ITEM");
                items = true;
                orm::dyes::Store data({});
                data.load({reinterpret_cast<const char*>(payload.data()),payload.size()},[](ID value) {return value;});
                const auto check = data.save();
                data.load(check,[](ID value) {return value;});
                if (data.save() != check) throw std::runtime_error("ITEM changed");
            }
        }
        if (!records.bytes.empty()) throw std::runtime_error("Unexpected trailing backend bytes");
    }
    if (!input.bytes.empty()) throw std::runtime_error("Unexpected trailing SKSE bytes");
    if (sawNames) {
        obm::Store store;
        store.replace(values,names);
    }
    if (orm::migration::preferOriginal(own,legacyCount!=0)) return migrate(*legacy,legacyCount,form,mapping,female,world);
    if (!body) throw std::runtime_error("No backend BODY or original SKEE section found");
    std::cout << "Actor appearance records " << subjects.size() << ", item record " << (items ? "present" : "absent") << '\n';
}
// Differences are measurements. Gameplay can legitimately add, clear or
// replace a value. A node key with no properties has no transform to apply.
bool onlyEmptyNodes(orm::AppearanceData look)
{
    if (look.transforms.empty()) return false;
    for (auto& node:look.transforms)
        for (auto& [_,values]:node.keys) if (!values.empty()) return false;
    look.transforms.clear();
    return look.empty();
}

// Count transform properties independently of node order. An absent node
// with no values and a removed scale, rotation or parent are distinct cases.
using Key=std::tuple<bool,std::string,std::string,std::uint16_t,std::int16_t>;
using Channels=std::map<Key,orm::Property>;
Channels channels(const orm::AppearanceData& look)
{
    Channels out;
    for (const auto& node:look.transforms)
        for (const auto& [owner,values]:node.keys)
            for (const auto& value:values) {
                const auto inserted=out.emplace(Key{node.firstPerson,node.node,owner,value.key,value.index},value);
                if (!inserted.second) throw std::runtime_error("Ambiguous duplicate transform channel");
            }
    return out;
}

// Count logical host/index pairs instead of relying on the length of the
// surrounding JSON. Avoid printing names from a save or any mesh data.
void playerSummary(const World& world)
{
    std::size_t subjects{},hosts{},vertices{},sliders{},tints{},textures{},paints{};
    const orm::materials::Settings defaults;
    for (const auto& [subject,look]:world.looks) {
        if (subject.id!=0x14) continue;
        ++subjects;
        hosts+=look.sculpt.size();
        for (const auto& [_,host]:look.sculpt) vertices+=host.offsets.size();
        sliders+=look.custom.size();
        tints+=look.hair.has_value();
        textures+=look.faceTextures.size();
        paints+=orm::materials::playerLayers(defaults,look).paints;
    }
    std::cout<<"Player appearance: "<<subjects<<" records, "<<hosts<<" sculpt hosts, "
             <<vertices<<" vertex offsets, "<<sliders<<" custom sliders, "<<tints<<" hair tints, "
             <<textures<<" face textures.\n";
    if (paints) std::cout<<"Player paint slots eligible for early restore with default settings: "<<paints<<".\n";
}

struct Drift {
    std::map<std::string,std::size_t> counts;
    void examine(ID id,const orm::AppearanceData& before,const orm::AppearanceData& after)
    {
        const std::string who=id==0x14 ? "Player " : "Other ";
        const auto left=channels(before),right=channels(after);
        auto changes=[&](const auto& oldValues,const auto& newValues,const char* channel) {
            const auto prefix=who+channel;
            for (const auto& [key,value]:oldValues) {
                const auto it=newValues.find(key);
                if (it==newValues.end()) ++counts[prefix+" removed"];
                else if (value!=it->second) ++counts[prefix+" modified"];
            }
            for (const auto& [key,_]:newValues)
                if (!oldValues.contains(key)) ++counts[prefix+" added"];
        };
        changes(before.custom,after.custom,"custom slider");
        changes(before.faceTextures,after.faceTextures,"face texture");
        if (before.hair!=after.hair) ++counts[who+"hair tint changed"];
        if (before.overlays!=after.overlays) ++counts[who+"overlay membership changed"];
        const orm::SculptHost empty;
        for (const auto& [name,host]:before.sculpt) {
            const auto it=after.sculpt.find(name);
            if (it==after.sculpt.end()) {
                ++counts[who+"sculpt host removed"];
                changes(host.offsets,empty.offsets,"sculpt vertex");
            } else {
                if (host.vertices!=it->second.vertices) ++counts[who+"sculpt host size changed"];
                changes(host.offsets,it->second.offsets,"sculpt vertex");
            }
        }
        for (const auto& [name,host]:after.sculpt) if (!before.sculpt.contains(name)) {
            ++counts[who+"sculpt host added"];
            changes(empty.offsets,host.offsets,"sculpt vertex");
        }
        auto label=[&](const Key& key) {
            const auto& owner=std::get<2>(key);
            const auto kind=owner=="XPMSE.esp" ? "XPMSE" : owner=="NodeDestination" ? "destination" : "other";
            return who+kind+" #"+std::to_string(std::get<3>(key));
        };
        for (const auto& [key,value]:left) {
            auto it=right.find(key);
            if (it==right.end()) ++counts[label(key)+" removed"];
            else if (it->second!=value) ++counts[label(key)+" modified"];
        }
        for (const auto& [key,_]:right) if (!left.contains(key)) ++counts[label(key)+" added"];
        auto a=before,b=after;
        a.transforms.clear();
        b.transforms.clear();
        if (a!=b) ++counts[who+"appearance changed outside transforms"];
        if (a==b && left==right) ++counts[who+"empty keys or node ordering only"];
    }
};

void compare(const World& previous,const World& current)
{
    if (previous.offsets!=current.offsets) std::cout<<"Editor offsets changed.\n";
    Drift detail;
    std::size_t missing{},empty{},updated{},added{},same{},newEmpty{},changedPlayer{};
    for (const auto& [subject,data]:previous.looks) {
        const auto it=current.looks.find(subject);
        if (it==current.looks.end()) {
            ++missing;
            if (onlyEmptyNodes(data)) ++empty;
        } else if (it->second!=data) ++updated;
        else {++same;continue;}
        detail.examine(subject.id,data,it==current.looks.end() ? orm::AppearanceData{} : it->second);
        if (subject.id==0x14) ++changedPlayer;
    }
    for (const auto& [subject,data]:current.looks) {
        if (!previous.looks.contains(subject)) {
            ++added;
            if (onlyEmptyNodes(data)) ++newEmpty;
            detail.examine(subject.id,{},data);
            if (subject.id==0x14) ++changedPlayer;
        }
    }
    std::cout<<"Appearance subjects: "<<same<<" identical, "<<updated<<" changed, "
        <<missing<<" absent ("<<empty<<" empty transform keys only), "<<added<<" new ("
        <<newEmpty<<" empty transform keys only). Player differences: "<<changedPlayer<<".\n";

    if (previous.bases!=current.bases) ++detail.counts["Different FACE base membership"];
    if (previous.items.save()!=current.items.save()) ++detail.counts["Different ITEM data"];
    if (previous.jobs.snapshot()!=current.jobs.snapshot()) ++detail.counts["Different ATTA queue"];
    std::vector<obm::EmptyName> oldNames,newNames;
    auto owner=[](const std::string& name) -> std::string {
        // Keep arbitrary owner names and actor identifiers out of the report.
        for (const auto* key:{"OBody","OClothe","XPMSE.esp","RaceMenuMorphsCBBE.esp","RaceMenuMorphsHIMBO.esp"})
            if (obm::NameEqual{}(name,key)) return key;
        return "unclassified";
    };
    auto field=[&](const obm::Entry& e,const char* change) {
        const std::string who=e.actor==0x14 ? "Player " : "Other ";
        ++detail.counts[who+owner(e.key)+" body "+change];
    };
    std::size_t equal{},removed{},zeros{},different{},playerChanges{},created{};
    for (const auto& entry:previous.morphs.entries(&oldNames)) {
        if (!current.morphs.has(entry.actor,entry.morph,entry.key)) {
            ++removed;
            field(entry,"removed");
            if (!entry.value) {++zeros;field(entry,"removed at zero");}
        } else if (current.morphs.get(entry.actor,entry.morph,entry.key)!=entry.value) {
            ++different;
            field(entry,"changed");
        } else {++equal;field(entry,"retained");continue;}
        if (entry.actor==0x14) ++playerChanges;
    }
    for (const auto& entry:current.morphs.entries(&newNames)) {
        if (!previous.morphs.has(entry.actor,entry.morph,entry.key)) {
            ++created;
            field(entry,"added");
            if (!entry.value) field(entry,"added at zero");
            if (entry.actor==0x14) ++playerChanges;
        }
    }
    auto registrations=[&](const auto& names,const obm::Store& other,const char* missing,const char* restored) {
        for (const auto& name:names) {
            const std::string who=name.actor==0x14 ? "Player " : "Other ";
            if (!other.hasName(name.actor,name.morph,true)) ++detail.counts[who+missing];
            else if (other.hasName(name.actor,name.morph)) ++detail.counts[who+restored];
        }
    };
    registrations(oldNames,current.morphs,"empty morph names removed","empty morph names repopulated");
    registrations(newNames,previous.morphs,"empty morph names added","populated morph names cleared");
    for (const auto& [name,count]:detail.counts) std::cout<<name<<" = "<<count<<'\n';
    std::cout<<"Body values: "<<equal<<" identical, "<<different<<" changed, "<<removed
        <<" absent ("<<zeros<<" zero), "<<created<<" new. Player differences: "<<playerChanges<<".\n";
}
}  // namespace

int main(int argc, char** argv)
try {
    const bool female=argc>2 && std::string_view(argv[argc-1])=="--female";
    if (female) --argc;
    const bool logged=argc==4 && std::string_view(argv[2])=="--map-log";
    const bool comparison=argc==4 && std::string_view(argv[2])=="--compare-to";
    World world;
    if (comparison || logged || (argc==4 && std::string_view(argv[2])=="--map-to")) {
        const auto data=read(argv[1]);
        auto source=offline::plugins({data});
        offline::Order target;
        obm::Bytes targetData;
        if (logged) {
            if (std::string_view(argv[3])=="-") target=offline::fromLog(source,std::cin);
            else {
                std::ifstream log(argv[3]);
                if (!log) throw std::runtime_error("Cannot open SKSE log");
                target=offline::fromLog(source,log);
            }
        } else {
            targetData=read(argv[3]);
            target=offline::plugins({targetData});
        }
        offline::Comparison mapping(source,target);
        std::cout<<source.size()<<" saved plugins, "<<target.size()<<" target plugins, "
            <<mapping.full<<" full and "<<mapping.light<<" light slots changed, "
            <<mapping.missing<<" missing. ";
        if (logged) std::cout<<"SKSE log cannot identify new plugins.\n";
        else std::cout<<mapping.added<<" added.\n";
        inspect(data,&mapping,female,world);
        playerSummary(world);
        std::cout<<mapping.moved.size()<<" distinct translated IDs, "<<mapping.unresolved.size()
            <<" unmapped, "<<mapping.dynamic.size()<<" dynamic IDs retained without runtime checks, "
            <<mapping.identifiers<<" identifiers simulated.\n";
        if (comparison) {
            World latest;
            inspect(targetData,nullptr,female,latest);
            playerSummary(latest);
            compare(world,latest);
        }
        if (mapping.missing || !mapping.unresolved.empty()) return 2;
    } else if (argc==2) {
        inspect(read(argv[1]),nullptr,female,world);
        playerSummary(world);
    } else throw std::invalid_argument("Usage: CosaveCheck saved.skse [--map-to target.skse | --compare-to new.skse | --map-log skse64.log] [--female]");
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
