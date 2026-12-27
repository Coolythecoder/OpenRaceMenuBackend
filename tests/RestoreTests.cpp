#include "orm/Restore.h"
#include "PlayerSculpt.h"

#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using namespace orm;
using namespace orm::cosave;
using obm::Bytes;
constexpr ID oldActor=0xFE023812,actor=0xFE231812;
constexpr ID oldGear=0x6A002974,gear=0x38002974;
constexpr ID dynamicActor=0xFF002135,missing=0x64002311;
void check(bool b,const char* what) {if (!b) throw std::runtime_error(what);}
template<class F> void reject(F action)
{
    try {action();} catch (const std::exception&) {return;}
    throw std::runtime_error("Accepted invalid co-save");
}
Bytes wordBytes(ID n)
{
    Bytes bytes;
    for (auto i=0; i<4; ++i) bytes.push_back(static_cast<std::uint8_t>(n>>(8*i)));
    return bytes;
}
Bytes stringBytes(const std::string& s) {return {s.begin(),s.end()};}
Bytes appearance(ID id,bool female)
{
    auto bytes=wordBytes(id);
    bytes.push_back(female);
    AppearanceData data;
    data.custom["Jaw"]=0.4F;
    const Properties scale{{30,0,4,1.5F}};
    data.transforms.push_back({"Head",true,{{"internal",scale},{"XPMSE",scale}}});
    const auto json=serializeAppearance(data);
    bytes.insert(bytes.end(),json.begin(),json.end());
    return bytes;
}
struct Block {
    ID type;
    Bytes bytes;
    ID version{1};
};
using Blocks=std::vector<Block>;
migration::Next reader(const Blocks& blocks)
{
    return [&,i=std::size_t{}]() mutable -> std::optional<migration::Record> {
        if (i>=blocks.size()) return {};
        auto& b=blocks[i++];
        return migration::Record{b.type,b.version,b.bytes};
    };
}
ID mapForm(ID id)
{
    switch (id) {
    case oldActor: return actor;
    case oldGear: return gear;
    case missing: return 0;
    default: return id;
    }
}
const attachments::Request oldJob{91,actor,false,true,false,"","Old",{}};
const attachments::List jobs{{91,oldActor,true,false,true,"Example.nif","New",{"Node"}},
    {92,missing,false,true,false,"","Gone",{}}};
Blocks sample()
{
    dyes::Store items({});
    const auto rank=items.find({oldActor,oldGear,9},true);
    items.SetItemData(rank,"Meaning","Saved");
    items.setDye(oldGear,0x12345678);
    items.setDye(missing,22);
    return {
        {plan,wordBytes(plannedRecords(3,true,true))},
        {body,obm::encodeState({{oldActor,"Width","A",1},{oldActor,"Width","B",3},
            {oldActor,"obody_processed","OBody",0},{missing,"Lost","Z",2}})},
        {emptyNames,obm::encodeEmptyNames(std::vector<obm::EmptyName>{{oldActor,"Clear"},{missing,"Old"}})},
        {cosave::face,appearance(oldGear,false)},
        {look,appearance(dynamicActor,true)},
        {look,appearance(missing,true)},
        {item,stringBytes(items.save())},
        {attachment,stringBytes(attachments::encode(jobs))}
    };
}
void savedSculpt()
{
    using test_support::ReplayInput;
    using test_support::playerSculpt;
    auto block=[](ID subject,bool female,const AppearanceData& data) {
        auto payload=wordBytes(subject);
        payload.push_back(static_cast<std::uint8_t>(female));
        const auto json=serializeAppearance(data);
        payload.insert(payload.end(),json.begin(),json.end());
        return Block{look,std::move(payload)};
    };
    auto frame=[](const Blocks& blocks) {
        Bytes data;
        auto put=[&](ID value) {
            const auto word=wordBytes(value);
            data.insert(data.end(),word.begin(),word.end());
        };
        put(0x45534b53);
        put(1);
        put(0);
        put(0);
        put(1);
        put(provider);
        put(static_cast<ID>(blocks.size()));
        std::size_t length{};
        for (const auto& b:blocks) length+=12+b.bytes.size();
        put(static_cast<ID>(length));
        for (const auto& b:blocks) {
            put(b.type);
            put(b.version);
            put(static_cast<ID>(b.bytes.size()));
            data.insert(data.end(),b.bytes.begin(),b.bytes.end());
        }
        return ReplayInput(std::move(data));
    };
    auto rows=sample();
    AppearanceData saved;
    auto& head=saved.sculpt["Actors\\FemaleHead.tri"];
    head.vertices=996;
    for (std::uint32_t i=0;i<612;++i) head.offsets.emplace(i,Vec3{0.125F,0.25F,-0.5F});
    rows[4]=block(0x14,true,saved);
    check(playerSculpt(frame(rows),"female").look==saved,"Sculpt replay selected the wrong owner");
    reject([&]{(void)playerSculpt(frame(rows),"male");});
    reject([&]{(void)playerSculpt(frame(rows),"unknown");});
    reject([&]{(void)playerSculpt(frame(rows),"female","missing.tri");});
    saved.sculpt["eyes.tri"]=head;
    rows[4]=block(0x14,true,saved);
    reject([&]{(void)playerSculpt(frame(rows),"female");});
    const auto chosen=playerSculpt(frame(rows),"female","Meshes/ACTORS/FEMALEHEAD.TRI");
    check(chosen.host=="Actors\\FemaleHead.tri" && chosen.look==saved,"Wrong Sculpt host");
    auto broken=rows;
    broken.back().bytes.pop_back();
    reject([&]{(void)playerSculpt(frame(broken),"female","eyes.tri");});
    broken=rows;
    broken.pop_back();
    reject([&]{(void)playerSculpt(frame(broken),"female","eyes.tri");});
    broken=rows;
    broken[5]=broken[4];
    reject([&]{(void)playerSculpt(frame(broken),"female","eyes.tri");});
    rows[4]=block(oldActor,true,saved);
    reject([&]{(void)playerSculpt(frame(rows),"female","eyes.tri");});
}

struct World {
    obm::Store morphs;
    dyes::Store items{{}};
    attachments::Queue queue;
    std::mutex lock;
    Looks looks;
    Bases bases{1};
    Sources sources{{{1,false},{2,false}}};
    LookSizes sizes{{{1,false},17}};
    attachments::Queue::Ticket ticket{};
    std::uint64_t revision{};
    World()
    {
        morphs.setMerge(obm::Merge::average);
        morphs.set(actor,"Original","Previous",0.75F);
        revision=morphs.snapshot(actor).revision;
        items.setDye(1,55);
        ticket=queue.start(oldJob).value();
        looks[{1,false}].hair=22;
    }
    Position offsets{4,5,6};
    Target target() {return {morphs,items,queue,lock,looks,bases,sources,offsets,&sizes};}
    void unchanged()
    {
        check(morphs.get(actor,"Original","Previous")==0.75F && morphs.snapshot(actor).revision==revision,
            "Partial body publication");
        check(items.dye(1)==55 && !items.dye(gear) && !items.snapshot(1),"Partial inventory publication");
        check(looks.size()==1 && looks.at({1,false}).hair==22 && bases==Bases{1} && sources.size()==1,
            "Partial appearance publication");
        check(sizes==LookSizes{{{1,false},17}},"Partially replaced appearance sizes");
        check(offsets==Position{4,5,6},"Partial editor view publication");
        check(queue.snapshot()==attachments::List{oldJob},"Partial stack publication");
    }
};

void failed(const Blocks& blocks,bool version=false)
{
    World world;
    Transaction tx;
    reject([&]{tx.backend(reader(blocks),mapForm);});
    check(!tx.report().imported() && tx.report().unsupported==std::size_t(version) &&
        tx.report().rejected==std::size_t(!version),"Invalid failure report");
    reject([&]{tx.publish(world.target());});
    reject([&]{tx.backend(reader(blocks),mapForm);});
    world.unchanged();
}
void complete()
{
    auto records=sample();
    World world;
    std::map<ID,int> calls;
    Transaction tx;
    check(tx.backend(reader(records),[&](ID id){
        world.unchanged(); // Resolver may read the live stores.
        ++calls[id];
        return mapForm(id);
    }),"No backend section");
    world.unchanged();
    const auto& r=tx.report();
    check(r.records==8 && r.imported()==7 && r.skipped==1 && r.skippedBodyValues==1 &&
        r.missingItems==1 && r.missingNames==1 && r.unresolved==1 && r.retiredTransforms==2,
        "Incomplete restore report");
    check(calls.size()==4 && calls[oldActor]==1 && calls[missing]==1,"Inconsistent remapping");
    tx.publish(world.target());
    reject([&]{tx.publish(world.target());});
    check(world.morphs.snapshot(actor).revision>world.revision && world.morphs.total(actor,"Width")==2 &&
        world.morphs.has(actor,"obody_processed","OBody") && world.morphs.hasName(actor,"Clear",true) &&
        !world.morphs.hasKey(actor,"Previous"),"Morph data or merge mode lost");
    std::vector<obm::EmptyName> savedNames;
    const auto bodyRows=world.morphs.entries(&savedNames);
    const auto usage=world.morphs.usage();
    check(usage.values==bodyRows.size()+savedNames.size() &&
        usage.bodyBytes==obm::encodeState(bodyRows).size() &&
        usage.nameBytes==obm::encodeEmptyNames(savedNames).size(),"Restore retained old byte accounting");
    check(world.items.find({actor,gear,9},false)==1 && world.items.dye(gear)==0x12345678 &&
        world.items.HasItemData(1,"meaning") && !world.items.dye(1) && world.items.find({actor,gear,10},true)==2,
        "Item map, rank or next ID lost");
    check(world.sources.empty() && world.bases==Bases{gear} && world.looks.size()==2 &&
        world.looks.contains({dynamicActor,true}),"Appearance target or reference lost");
    check(world.sizes.size()==world.looks.size() && !world.sizes.contains({1,false}),
        "Retained an old appearance size");
    for (const auto& [key,row]:world.looks)
        check(world.sizes.at(key)==serializeAppearance(row).size(),"Stored an obsolete JSON length");
    const auto& keys=world.looks.at({gear,false}).transforms.at(0).keys;
    check(keys.size()==1 && keys.contains("XPMSE"),"Wrong equipment owner discarded");
    world.queue.cancel(world.ticket);
    const auto pending=world.queue.snapshot();
    check(pending.size()==2 && pending[0].ref==actor && pending[1].ref==0,"Pending stack or ticket lost");

    // Pre-PLAN saves can omit ITEM. The previous world's queues and dyes
    // must still be retired. Skip forward extension records independently.
    Blocks old{{0x46555452,{0,0,1},9},records[1]};
    Transaction older;
    check(older.backend(reader(old),mapForm) && older.report().skipped==1,"Old ORMB rejected");
    older.publish(world.target());
    check(world.queue.snapshot().empty() && world.looks.empty() && !world.items.dye(gear) &&
        !world.items.snapshot(1) && world.bases.empty(),"Absent stores leaked into next game");
}
void editorOffsets()
{
    const Position expected{-1000,1.1,1000};
    const auto encoded=encodeView(expected);
    check(decodeView(encoded)==expected,"Editor offsets changed in wire round trip");
    reject([]{(void)encodeView({0,-1000.01,0});});
    reject([]{(void)encodeView({0,std::numeric_limits<double>::quiet_NaN(),0});});
    reject([]{(void)encodeView({0,0,std::numeric_limits<double>::infinity()});});
    reject([]{(void)decodeView(Bytes(25));});
    auto records=sample();
    records.front().bytes=wordBytes(plannedRecords(3,true,true,true));
    failed(records); // PLAN catches an interrupted last record.
    records.push_back({view,Bytes(encoded.begin(),encoded.end())});
    Transaction tx;
    World world;
    check(tx.backend(reader(records),mapForm) && tx.report().unknown==0,"Missing VIEW");
    world.unchanged();
    tx.publish(world.target());
    check(world.offsets==expected && world.morphs.has(actor,"obody_processed","OBody"),
          "View lost or replaced a body marker");
    const auto old=sample();
    Transaction noView;
    check(noView.backend(reader(old),mapForm),"Old save rejected");
    noView.publish(world.target());
    check(world.offsets==Position{},"Editor offsets leaked into an older save");
    auto damaged=records;
    damaged.back().bytes.pop_back();
    failed(damaged);
    damaged=records;
    damaged.back().bytes.assign(24,0xff);
    failed(damaged);
    damaged=records;
    damaged.back().version=2;
    failed(damaged,true);
    damaged=records;
    damaged.push_back(records.back());
    damaged.front().bytes=wordBytes(9);
    failed(damaged);
    damaged=records;
    std::swap(damaged[1],damaged.back());
    damaged.back().bytes.clear();
    failed(damaged); // Later corruption cannot publish a valid VIEW on its own.
    check(plannedRecords(maxRecords-6,true,true,true)==maxRecords-1,"Incorrect plan limit");
    reject([]{plannedRecords(maxRecords-5,true,true,true);});
}

void malformed()
{
    const auto records=sample();
    for (std::size_t i=1; i<records.size(); ++i) {
        failed(Blocks(records.begin(),records.begin()+i));
        auto shortBlock=records;
        shortBlock[i].bytes.pop_back();
        failed(shortBlock);
        auto duplicate=records;
        duplicate.erase(duplicate.begin());
        duplicate.push_back(records[i]);
        failed(duplicate);
        auto wrong=records;
        wrong[i].version=2;
        failed(wrong,true);
    }
    auto late=records;
    late[6].bytes=stringBytes(R"({"next":2,"items":[{"rank":1,"owner":1677730577,"base":32,"uid":3,"data":false}]})");
    failed(late);
    auto conflict=records;
    conflict[4].bytes=appearance(oldGear,true);
    failed(conflict);
    auto duplicate=records;
    duplicate[2].bytes=obm::encodeEmptyNames(std::vector<obm::EmptyName>{{oldActor,"width"}});
    failed(duplicate);
    failed({records[6]});
    failed({records[0],records[0]});
    reject([&]{plannedRecords(SIZE_MAX,true,true);});
    reject([&]{validateSize(item,maxJson+1);});
    reject([&]{validateSize(body,obm::Limits::fileBytes+1);});
    reject([&]{validateSize(attachment,attachments::maxBytes+1);});
    reject([&]{validateSize(look,AppearanceBudget::header);});
    World world;
    Transaction tx;
    reject([&]{tx.backend(reader(records),[](ID id)->ID {
        if (id==oldGear) throw std::runtime_error("Form lookup failed");
        return id;
    });});
    reject([&]{tx.publish(world.target());});
    world.unchanged();
    Transaction empty;
    check(!empty.backend(reader({}),mapForm),"Absent section reported");
    reject([&]{empty.publish(world.target());});
}
void appearanceProjection()
{
    using migration::Subject;
    constexpr Subject target{actor,true},other{actor,false},retired{gear,true};
    Looks current;
    current[target].overlays=true;
    current[target].hair=0x0A1932;
    current[other].hair=0x044444;
    current[retired].custom["Eye"]=0.7F;
    current[{gear,false}].custom["Jaw"]=0.33F;
    current[{dynamicActor,false}].faceTextures[6]="../not-persisted";
    const Bases temporary{dynamicActor};
    LookSizes sizes;
    for (const auto& [key,row]:current)
        if (!temporary.contains(key.id)) sizes.emplace(key,serializeAppearance(row).size());
    const auto saved=current;
    const auto sum=[&](const Looks& rows) {
        AppearanceBudget total;
        for (const auto& [key,row]:rows)
            if (!temporary.contains(key.id) && !row.empty()) total.json(serializeAppearance(row).size());
        return total.used();
    };
    for (const bool npc:{false,true}) for (const bool retire:{false,true}) {
        for (const auto flag:{-1,0,1}) for (const bool colored:{false,true}) {
            AppearanceData incoming;
            if (flag>=0) incoming.overlays=flag==1;
            if (colored) incoming.hair=0xAABBCC;
            const auto bytes=incoming.empty() ? 0 : serializeAppearance(incoming).size();
            const auto replaced=retire ? std::optional{retired} : std::nullopt;
            Looks projected=current;
            if (retire) projected.erase(retired);
            projected[target]=incoming;
            if (npc && incoming.overlays) projected[other].overlays=incoming.overlays;
            else if (npc) projected[target].overlays=current.at(target).overlays;
            const auto expected=sum(projected);
            const AppearanceProjection cached(current,sizes,temporary,target,incoming,bytes,npc,replaced);
            const AppearanceProjection fresh(current,{},temporary,target,incoming,bytes,npc,replaced);
            check(cached.validate()==expected && fresh.validate()==expected && current==saved,
                "Preset projection disagrees with save output");
        }
    }
    invalidateLooks(sizes,gear);
    check(!sizes.contains(retired) && !sizes.contains({gear,false}) && sizes.contains(other),
        "Size invalidation touched another actor");
    current[retired].custom["New"]=.2F;
    AppearanceData next;
    next.overlays=false;
    const auto bytes=serializeAppearance(next).size();
    const AppearanceProjection staged(current,sizes,temporary,target,next,bytes,true,{});
    const auto value=staged.validate();
    current[retired].faceTextures[0]="../refuse";
    check(staged.validate()==value,"Retained a borrowed snapshot");
    reject([&]{(void)AppearanceProjection(current,sizes,temporary,target,next,bytes,true,{}).validate();});

    // Represent large already-validated actors by measured lengths. Five
    // subject headers count toward this cap, including the replacement.
    Looks many;
    LookSizes measured;
    for (ID i=1;i<=4;++i) {
        many[{i,false}].hair=1;
        measured[{i,false}]=maxJson;
    }
    measured.at({4,false})-=5*AppearanceBudget::header+bytes;
    check(AppearanceProjection(many,measured,{},target,next,bytes,false,{}).validate()==AppearanceBudget::limit,
        "Rejected exact cumulative appearance fit");
    ++measured.at({4,false});
    reject([&]{(void)AppearanceProjection(many,measured,{},target,next,bytes,false,{}).validate();});
    check(AppearanceProjection(many,measured,{},target,next,bytes,false,Subject{4,false}).validate()
        <AppearanceBudget::limit,"Counted a retired appearance twice");
    check(AppearanceProjection(many,measured,{4},target,next,bytes,false,{}).validate()
        <AppearanceBudget::limit,"Counted a transient preview");
}

void legacy()
{
    World world;
    migration::Snapshot data;
    data.records=2;
    data.body={{actor,"Legacy","OBody",1}};
    data.looks[{actor,true}].overlays=true;
    {
        auto broken=data;
        broken.looks[{actor,true}].faceTextures[6]="../refuse";
        Transaction malformedLook;
        reject([&]{malformedLook.legacy(std::move(broken));});
        reject([&]{malformedLook.publish(world.target());});
        world.unchanged();
    }
    data.items=R"({"next":-1})";
    Transaction bad;
    reject([&]{bad.legacy(data);});
    reject([&]{bad.publish(world.target());});
    world.unchanged();
    dyes::Store items({});
    items.setDye(oldGear,42);
    data.items=items.save();
    Transaction valid;
    valid.legacy(std::move(data));
    world.unchanged();
    valid.publish(world.target());
    check(world.offsets==Position{},"SKEE migration retained the last editor view");
    check(world.morphs.has(actor,"Legacy","OBody") && world.items.dye(oldGear)==42 &&
        world.looks.at({actor,true}).overlays==true && world.sources.empty() &&
        world.bases.empty() && world.queue.snapshot().empty(),"SKEE state remapped twice or not committed");
}
}  // namespace

int main()
try {
    savedSculpt();
    complete();
    editorOffsets();
    malformed();
    appearanceProjection();
    legacy();
    return 0;
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
