#include "orm/Skeleton.h"
#include "orm/ExtraData.h"
#include "orm/Camera.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <memory>
#include <unordered_map>
#include <stdexcept>

namespace {
using namespace orm;
using namespace orm::skeleton;
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Failed at " + std::to_string(__LINE__) + " " #expr); } while (false)

void extraData()
{
    struct Data {bool data{};int value{};};
    struct Node {
        Node* child{};
        Data* extra{};
        Node** retire{};
        Node* GetObjectByName(std::string_view name) const {return name=="Foot" ? child : nullptr;}
        Data* GetExtraData(std::string_view key) const {
            if (retire) *retire=nullptr;
            return key=="Custom" ? extra : nullptr;
        }
    };
    struct Actor {
        Node* views[2];
        bool deleted{};
        Node* Get3D(bool first) const {return views[first];}
        bool IsDeleted() const {return deleted;}
    };
    Data a{true,3},b{false,-6};
    Node foot{nullptr,&a},third{&foot,&b},first{nullptr,&a};
    Actor actor{{&third,&first}};
    auto lookup=[&](bool view,std::string_view node,std::string_view key="Custom") {
        return nodeExtra(&actor,view,node,key,[](Data* d){return d;});
    };
    CHECK(extraValue<int>(lookup(false,""))==-6 && extraValue<int>(lookup(true,""))==3);
    CHECK(extraValue<bool>(lookup(false,"Foot")) && !extraValue<bool>(lookup(true,"Foot")));
    CHECK(!lookup(false,"Missing") && !lookup(false,"Foot","") && !lookup(false,"Foot","Wrong"));
    CHECK(!nodeExtra(&actor,false,std::string_view{"Foot"},std::string_view{"Custom"},[](Data*)->Data*{return nullptr;}));
    actor.deleted=true;
    CHECK(!lookup(false,"Foot"));
    actor.deleted=false;
    foot.retire=&actor.views[0];
    CHECK(!lookup(false,"Foot") && !lookup(false,"") && lookup(true,"")==&a);
    struct Scalar {float value;};
    struct Text {const char* value;};
    const Scalar scalar{3.25f};
    const Text text{"HH_OFFSET"},empty{nullptr};
    CHECK((extraValue<float>(&scalar)==3.25f && extraValue<float,Scalar>(nullptr)==0));
    CHECK(extraValue<std::string>(&text)=="HH_OFFSET" && extraValue<std::string>(&empty).empty());
    struct Strings {unsigned size;const char** value;};
    const char* entries[]{"A",nullptr,"B"};
    Strings words{3,entries};
    const auto copy=extraValues<std::string>(&words);
    entries[0]="replaced";
    CHECK((copy==std::vector<std::string>{"A","","B"}));
    words.size=65536;
    CHECK(extraValues<std::string>(&words).empty());
    words={2,nullptr};
    CHECK(extraValues<std::string>(&words).empty());
    int numbers[]={3,-1,4};
    struct Integers {unsigned size;int* value;} ints{3,numbers};
    CHECK((extraValues<int>(&ints)==std::vector<int>{3,-1,4}));
    float values[]={-1.5f,3.25f};
    struct Floats {unsigned size;float* value;} floats{2,values};
    CHECK((extraValues<float>(&floats)==std::vector<float>{-1.5f,3.25f}));
}

void templates()
{
    Metadata m;
    std::vector<std::string> ext{"NPC Root [Root]","Tail","Data/meshes/Actors/tail.nif",
        "Tail","Ribbon",R"(meshes\Actors\Ribbon.NIF)"};
    CHECK(m.extend(ext));
    CHECK(m.extensions.size()==2);
    CHECK(m.extensions[0].path==R"(Actors\tail.nif)");
    CHECK(m.extensions[1].path==R"(Actors\Ribbon.NIF)");
    CHECK(!m.extend({ext.data(),5}));
    for (auto bad : {"..\\tail.nif","data/meshes/../file.nif","x/./a.nif","\\\\share\\a.nif",
            "c:\\a.nif","/a.nif","a.exe","a.nif:alt","x//file.nif","x./a.nif"," a.nif","meshes/.. /file.nif"}) {
        ext[5]=bad;
        CHECK(!m.extend(ext));
        CHECK(m.extensions.size()==2);
    }
    ext[5]="Good.nif";
    ext[4]="tail";
    CHECK(!m.extend(ext));
    Plan p;
    p.add(m);p.add(m);
    CHECK(p.extensions==m.extensions);
}

void transformData()
{
    Metadata m;
    CHECK(m.read(R"([{"name":"NPC","pos":[1,2,3],"rot":[0,0,90],"scale":1.25}])"));
    CHECK(m.read(R"({"a":{"name":"Belt","scale":1.5}})"));
    CHECK(m.read(R"({"name":"Boot","pos":[0.25,0,-11]})"));
    CHECK(!m.heel(std::numeric_limits<float>::infinity()));
    for (auto bad : {"","foo","[]x","[null]","[{}]",R"([{"name":"NPC","scale":2},{"name":"NPC","pos":[1,2]}])",
        R"({"name":"NPC","rot":[0,1,"0"]})", R"({"name":"a\u0000b","scale":1})",
        R"({"name":"NPC","pos":[0,0,1e100]})",R"({"name":"NPC","scale":-1})",R"({"name":"NPC","scale":1e400})"}) {
        CHECK(!m.read(bad));
        CHECK(m.changes.size()==3);
    }
    auto deep=std::string(50,'[')+std::string(50,']');
    CHECK(!m.read(deep));
    CHECK(m.heel(4.5f));
    Plan p;
    p.add(m);
    CHECK(p.names()==std::vector<std::string>({"Belt","Boot","NPC"}));
    const auto& npc=p.nodes.at("npc");
    CHECK((npc.position==Vec3{0,0,4.5f}));
    CHECK(npc.scale==1.25f);
    const auto z=matrix(*npc.rotation);
    CHECK(std::abs(z[0])<1e-6f && std::abs(z[1]-1)<1e-6f && std::abs(z[3]+1)<1e-6f && z[8]==1);
    for (int i=-179;i<=180;i++) {
        Rotation r{};
        std::ranges::copy(matrix({i*.5f,i*1.0f,i*1.5f}),r.begin());
        CHECK(validRotation(r));
    }
    AppearanceData a;
    CHECK(update(a,false,p.nodes));
    CHECK(a.transforms.size()==3);
    CHECK(a.transforms[2].keys.at("internal").size()==13);
    CHECK(parseAppearance(serializeAppearance(a))==a);
}

void presence()
{
    std::vector<int> order;
    reconcile<int>(order,std::array{3,4,4});
    reconcile<int>(order,std::array{1,3,4,4});
    CHECK(order==std::vector<int>({3,4,1}));
    reconcile<int>(order,std::array{3,2,3,1});
    CHECK(order==std::vector<int>({3,1,2}));
    reconcile<int>(order,{});
    CHECK(order.empty());
    struct Local {float scale,rotate; std::array<float,3> translate;};
    Local original{1,0,{0,0,2}},last{1.4f,0,{0,0,8}},live=last;
    for (int i=1;i<=1000;++i) {
        live.rotate+=0.1f;
        live.translate[1]+=1;
        observe(original,last,live);
        last=live;
        CHECK(original.scale==1 && original.translate[2]==2 && original.translate[1]==i);
    }
    live.scale=1.15f;
    observe(original,last,live);
    CHECK(original.scale==live.scale);
}

void changes()
{
    Metadata old,replacement,other;
    CHECK(old.heel(6));
    CHECK(replacement.read(R"([{"name":"npc","pos":[0,0,12]},{"name":"Tail","rot":[10,60,0]}])"));
    CHECK(other.read(R"([{"name":"NPC","scale":1.1}])"));
    Plan one,two,view;
    one.add(old);one.add(other);
    two=one;two.add(replacement);
    view.add(replacement);
    CHECK(one.nodes.at("npc").position->z==6);
    CHECK(two.nodes.at("npc").position->z==12 && two.nodes.at("npc").scale==1.1f);
    AppearanceData a;
    a.transforms.push_back({"NPC",false,{{"XPMSE",{{30,0,4,1.15f}}},{"other",{{31,2,4,2.0f}}}}});
    const auto original=a;
    CHECK(update(a,true,view.nodes));
    const auto firstOnly=a;
    for (int i=0;i<1000;++i) {
        CHECK(update(a,false,one.nodes));
        const auto saved=a;
        CHECK(!update(a,false,one.nodes));
        CHECK(update(a,false,two.nodes));
        CHECK(a.transforms.size()==4);
        CHECK(a.transforms.front().keys.size()==3);
        CHECK(std::get<float>(a.transforms.front().keys.at("internal").back().data)==12.f);
        CHECK(update(a,false,one.nodes));
        CHECK(saved==a);
        CHECK(update(a,false,{}));
        CHECK(firstOnly==a);
    }
    discard(a);
    CHECK(original==a);
    CHECK(!update(a,true,{}));
    a.transforms.front().keys["InTeRnAl"]={{30,0,4,1.0f}};
    discard(a);
    CHECK(a==original);
    for (unsigned i=2;i<512;++i) a.transforms.front().keys[std::to_string(i)]={{30,0,4,1.f}};
    auto full=a;
    bool caught{};
    try {update(a,false,two.nodes);} catch (const std::length_error&) {caught=true;}
    CHECK(caught && a==full);
}
// Independent client-side iteration uses the reference shared-string
// container and a separately computed lower-case hash.
struct ClientHash {
    std::size_t operator()(const std::shared_ptr<std::string>& name) const noexcept {
        std::uint64_t hash=14695981039346656037ULL;
        for (unsigned char c:*name) {
            if (c>='A' && c<='Z') c+=32;
            hash=(hash^c)*1099511628211ULL;
        }
        return static_cast<std::size_t>(hash);
    }
};

struct Affine {
    float c{1},s{},x{},y{},scale{1};
    Affine operator*(const Affine& b) const {
        return {c*b.c-s*b.s, s*b.c+c*b.s, x+scale*(c*b.x-s*b.y),
                y+scale*(s*b.x+c*b.y), scale*b.scale};
    }
    bool operator==(const Affine&) const = default;
};

void ownerOrder()
{
    using Client=std::unordered_map<std::shared_ptr<std::string>,Affine,ClientHash>;
    auto read=[](const Properties& p) {
        if (p.empty()) return Affine{};
        if (p.front().key==32) return Affine{0,1,0,0,1};
        if (p.front().key==31) return Affine{1,0,4,0,1};
        return Affine{1,0,0,0,std::get<float>(p.front().data)};
    };
    for (unsigned n:{2U,4U,9U,65U,129U,512U}) {
        AppearanceData data;
        auto& keys=data.transforms.emplace_back(NodeTransform{"Neck",false,{}}).keys;
        Client client;
        for (unsigned i=0;i<n;++i) {
            const auto name="Owner"+std::to_string((i*79)%521);
            Properties props;
            if (i==0) props.push_back({32,0,4,0.f});
            if (i==1) props.push_back({31,0,4,4.f});
            if (i==2) props.push_back({30,0,4,2.f});
            client.emplace(std::make_shared<std::string>(name),read(props));
            CHECK(keys.emplace(name,props).second);
        }
        CHECK(!keys.emplace("Owner0",{}).second && keys.size()==n);
        CHECK(keys.scaleOwner()==&keys.at(*std::max_element(keys.registrationOrder().begin(),
                                                           keys.registrationOrder().end())));
        Affine full{},single{};
        std::vector<std::string> expected;
        for (const auto& [k,value]:client) {
            expected.push_back(*k);
            full=full*value;
            single=value*single;
        }
        CHECK(full!=single);
        const auto wire=serializeAppearance(data);
        const auto loaded=parseAppearance(wire);
        const auto copy=loaded;
        CHECK(loaded==data && copy==data && serializeAppearance(copy)==wire);
        for (const auto* row:std::array<const TransformKeys*,3>{&keys,&loaded.transforms[0].keys,&copy.transforms[0].keys}) {
            std::vector<std::string> actual;
            for (const auto& pair:*row) actual.push_back(pair.first);
            CHECK(actual.size()==expected.size());
            if (actual!=expected) {
                const auto slot=std::ranges::mismatch(actual,expected);
                std::cerr<<"Owner traversal at count "<<n<<" in "
                         <<(row==&keys ? "new" : row==&loaded.transforms[0].keys ? "decoded" : "copy")
                         <<" differed at "<<(slot.in1-actual.begin())<<" expected "<<*slot.in2<<" got "<<*slot.in1<<'\n';
            }
            CHECK(actual==expected);
            CHECK(compose<Affine>(*row,false,0,read)==full);
            for (unsigned mode=0;mode<4;++mode) CHECK(compose<Affine>(*row,true,mode,read)==single);
            const float sum=static_cast<float>(n)+(n>=3 ? 2.f : 1.f);
            CHECK(compose<Affine>(*row,false,1,read).scale==sum/float(n+1));
            CHECK(compose<Affine>(*row,false,2,read).scale==sum);
            CHECK(compose<Affine>(*row,false,3,read).scale==full.scale);
        }
        keys.erase("Owner0");
        CHECK(!keys.contains("Owner0"));
        keys["Owner0"]={{30,0,4,1.f}};
        CHECK(keys.registrationOrder().back()=="Owner0");
        const auto after=parseAppearance(serializeAppearance(data));
        CHECK(after==data);
        TransformKeys assigned;
        assigned=keys;
        CHECK(std::ranges::equal(keys,assigned));
        CHECK(std::ranges::equal(keys,after.transforms.front().keys));
    }
}

void emptyRegistrations()
{
    AppearanceData data;
    data.transforms.push_back({"WEAPON",false,{}});
    data.transforms.push_back({"SHIELD",true,{{"XPMSE.esp",{}}}});
    const auto expected=data;
    discard(data);
    CHECK(data==expected);
    CHECK(!update(data,false,{}) && data==expected);
    Plan gear;
    Metadata meta;
    CHECK(meta.read(R"([{"name":"WEAPON","scale":1.4},{"name":"New","scale":1.2}])"));
    gear.add(meta);
    CHECK(update(data,false,gear.nodes));
    CHECK(!update(data,false,gear.nodes));
    auto detached=parseAppearance(serializeAppearance(data));
    CHECK(detached==data);
    discard(detached);
    CHECK(detached==expected);
    CHECK(update(data,false,{}) && data==expected);
    CHECK(parseAppearance(serializeAppearance(data))==expected);
}

void removals()
{
    AppearanceData data;
    const Property scale{30,0,4,1.17412F};
    const Property mode{33,0,3,2};
    data.transforms.push_back({"WEAPON",false,{{"XPMSE.esp",{scale}},{"another",{mode,scale}}}});
    data.transforms.push_back({"WEAPON",true,{{"XPMSE.esp",{scale}}}});
    data.transforms.push_back({"SHIELD",false,{}});
    const auto before=data;
    CHECK(!removeTransform(data,false,"Weapon","XPMSE.esp",32) && before==data);
    CHECK(removeTransform(data,false,"Weapon","xpmse.esp",30));
    CHECK(data.transforms.front().keys.at("XPMSE.esp").empty());
    CHECK(!removeTransform(data,false,"Weapon","XPMSE.esp",30));
    CHECK(data.transforms[1]==before.transforms[1] && data.transforms[2]==before.transforms[2]);
    CHECK(removeTransform(data,false,"Weapon","another",30));
    CHECK(data.transforms.front().keys.at("another")==Properties{mode});
    CHECK(removeTransform(data,false,"Weapon","XPMSE.esp",0));
    CHECK(!removeTransform(data,false,"Weapon","XPMSE.esp",0));
    CHECK(removeTransform(data,false,"Weapon","another",0));
    CHECK(data.transforms.front().keys.empty() && data.transforms.size()==3);
    CHECK(parseAppearance(serializeAppearance(data))==data);
}

void visitChannels()
{
    NodeUpdate native{false,false,"NPC"},script{true,true,"NPC",true};
    CHECK(native.accepts(true) && native.accepts(false));
    CHECK(script.accepts(true) && !script.accepts(false));
    script.female=false;
    CHECK(!script.accepts(true) && script.accepts(false));
    script.name.clear();
    CHECK(!script.accepts(false));
    Properties props{{30,0,4,1.5f},{31,1,4,2.f},{32,8,4,1.f},{33,-1,3,std::int32_t{2}}};
    CHECK(visits(props,30) && visits(props,33));
    CHECK(!visits(props,31) && !visits(props,32) && !visits(props,40));
    props.push_back({31,0,4,0.f});
    CHECK(visits(props,31) && !visits(props,32));
    props.push_back({32,0,4,1.f});
    CHECK(visits(props,32) && !visits({},30));
}

void destinations()
{
    AppearanceData data;
    const Property scale{30,0,4,1.25F};
    const Property other{40,-1,2,std::string("Spine")};
    data.transforms.push_back({"Holster",false,{{"AnotherMod",{other}},{"NODEdestination",{scale}}}});
    const auto before=data;
    CHECK(destination(data,false,"holster").empty());
    CHECK(!setDestination(data,false,"Holster","") && data==before);
    CHECK(!setDestination(data,false,"holster","HOLSTER") && data==before);
    CHECK(setDestination(data,false,"HOLSTER","Waist"));
    CHECK(setDestination(data,true,"Holster","Root"));
    CHECK(destination(data,false,"Holster")=="Waist" && destination(data,true,"holster")=="Root");
    CHECK(data.transforms[0].keys.size()==2 && data.transforms[0].keys.at("NODEdestination").front()==scale);
    CHECK(setDestination(data,false,"Holster","Hip"));
    CHECK(destination(data,false,"holster")=="Hip" && data.transforms[0].keys.at("NODEdestination").size()==2);
    CHECK(setDestination(data,true,"holster","") && data.transforms.size()==2);
    CHECK(data.transforms.back().keys.at("NodeDestination").empty());
    CHECK(!setDestination(data,true,"holster",""));
    data.transforms.pop_back();
    CHECK(setDestination(data,false,"holster","") && data==before);
    CHECK(!setDestination(data,false,"holster",std::string(1025,'x')) && data==before);
}
} // namespace

int main()
try {
    extraData();
    templates();
    transformData();
    changes();
    presence();
    emptyRegistrations();
    ownerOrder();
    removals();
    visitChannels();
    destinations();
    std::cout<<"Skeleton metadata, precedence, rebinding, removal, view and key isolation passed\n";
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
