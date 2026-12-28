#include "orm/Face.h"
#include "orm/FaceModels.h"
#include "FaceLayerReplay.h"

#include <iostream>
#include <stdexcept>

static void lateModels(const std::string& bytes,const orm::face::Catalog& catalog)
{
    using namespace std::chrono_literals;
    using namespace orm;
    using namespace orm::face;
    TriCache cache;
    auto now=TriCache::Time{};
    const std::string host="Actors/Head.tri";
    const auto& extra=catalog.extensions(host).front();
    unsigned attempts{},baseReads{};
    const auto reader=[&](const std::string& path)->std::optional<std::string> {
        if (path==extra) {
            if (++attempts==1) return {};
            if (attempts==2) return bytes.substr(0,16);
            return bytes;
        }
        if (path==pathKey(host)) ++baseReads;
        return {};
    };
    const auto load=[&](const std::string& path) {
        try {return cache.get(path,reader,now);}
        catch (const std::invalid_argument&) {return std::shared_ptr<const Tri>{};}
    };
    const MorphValues wanted{{"narrow",0.5F}};
    std::array<Vec3,2> offsets{};
    const auto check=[&](bool ready) {
        TargetPass pass{wanted};
        offsets={};
        pass.apply(host,offsets,catalog,load);
        if (pass.complete()!=ready || pass.matched()!=(ready ? 1U : 0U) ||
            offsets[1].z!=(ready ? -0.75F : 0.F)) throw std::runtime_error("Late face model mismatch");
    };
    check(false);
    for (int i=0;i<50;++i) check(false);
    if (attempts!=1 || baseReads!=1 || cache.bytes()) throw std::runtime_error("TRI negative caching");
    now+=250ms;
    check(false);
    check(false);
    if (attempts!=2 || cache.bytes()) throw std::runtime_error("TRI short read");
    now+=500ms;
    check(true);
    now+=1h;
    check(true);
    if (attempts!=3 || baseReads!=2 || cache.bytes()!=bytes.size()) throw std::runtime_error("TRI cache budget");
    auto active=load("Meshes/"+extra);
    cache.clear();
    if (!active || cache.bytes() || !load(extra) || attempts!=4 || active->vertices!=2)
        throw std::runtime_error("TRI session invalidation");
    LoadReport report;
    report.ready=true;
    report.targets=1;
    if (report.complete()) throw std::runtime_error("Unresolved slider reported complete");
    report.resolved=1;
    if (!report.complete()) throw std::runtime_error("Resolved slider unavailable");
    TargetPass topology{wanted};
    topology.apply(host,std::span{offsets}.first(1),catalog,load);
    if (topology.complete()) throw std::runtime_error("TRI vertex mismatch");
    TargetPass empty{MorphValues{}};
    empty.apply(host,offsets,catalog,load);
    if (!empty.complete() || empty.matched() || attempts!=4) throw std::runtime_error("Sculpt-only check");
    TargetPass both{{{"narrow",1.F},{"unknown",0.5F}}};
    offsets={};
    both.apply(host,offsets,catalog,load);
    if (both.complete() || both.matched()!=1 || offsets[1].z!=-1.5F)
        throw std::runtime_error("Partial TRI coverage");
    both.apply("eyes.tri",offsets,catalog,load);
    if (both.matched()!=1) throw std::runtime_error("TRI coverage lost");
    TriCache bounded{bytes.size(),2};
    unsigned reads{};
    const auto source=[&](const std::string&) {++reads;return std::optional{bytes};};
    auto first=bounded.get("a.tri",source,now);
    auto second=bounded.get("b.tri",source,now);
    if (!first || !second || bounded.bytes()!=bytes.size() || first->vertices!=2 ||
        !bounded.get("A.tri",source,now) || reads!=3) throw std::runtime_error("TRI eviction");
}

int main()
try {
    using namespace orm;
    using namespace orm::face;
    struct Node {Node* parent{};};
    struct Head : Node {};
    Node third,first,neck{&third};
    Head cached{{&first}},visible{{&neck}};
    int searches{};
    const auto find=[&](Node& root) -> Head* {
        ++searches;
        return &root==&third ? &visible : nullptr;
    };
    if (attachedHead(&third,&cached,find)!=&visible || searches!=1 ||
        attachedHead(&third,&visible,find)!=&visible || searches!=1 ||
        attachedHead(static_cast<Node*>(nullptr),&visible,find) || searches!=1 ||
        attachedHead(&third,static_cast<Head*>(nullptr),find)!=&visible) return 30;
    neck.parent=&neck;
    if (attachedHead(&third,&cached,find)) return 31;
    // The reported 0.17 save has one 996-vertex face with 612 offsets.
    // Reusing that edited FOD on each menu open must never stack offsets.
    std::vector<Vec3> neutral(996,Vec3{2,3,4}), edits(996),base,last;
    for (std::size_t i=0;i<612;++i) edits[i]={0.25F,-0.125F,0.03125F};
    if (!face_test::replay(neutral,edits,1024)) return 18;
    if (!face_test::load(neutral,edits,1024)) return 29;
    auto live=neutral;
    if (!applyLayer(std::span{live},base,last,edits,true).changed) return 12;
    const auto expected=live;
    for (int cycle=0;cycle<1000;++cycle) {
        const auto copied=applyLayer(std::span{live},base,last,edits,true);
        if (copied.changed || copied.inherited!=612 || live!=expected || base!=neutral) return 13;
        live=neutral;
        const auto fresh=applyLayer(std::span{live},base,last,edits,cycle%2==0);
        if (!fresh.changed || fresh.inherited || live!=expected || base!=neutral) return 14;
    }
    live[0].x+=1.0F;
    applyLayer(std::span{live},base,last,edits,false);
    if (live[0].x!=3.25F || base[0].x!=3) return 15;
    auto cleared=std::vector<Vec3>(996);
    applyLayer(std::span{live},base,last,cleared,true);
    if (live[0].x!=3 || live[1]!=neutral[1]) return 16;
    try {applyLayer(std::span{live},base,last,{},false);return 17;}
    catch (const std::invalid_argument&) {}
    Catalog catalog;
    unsigned calls = 0;
    catalog.load("Test.esl", [&](std::string_view path) -> std::optional<std::string> {
        if (path == "Test.esl\\races.ini") return "NordRace = sliders.ini, :global.ini, ../bad.ini\nTestRace=sliders.ini";
        if (path == "Test.esl\\morphs.ini") return "extension = Actors/Head.tri, addon/Head.tri, addon/head.tri, ../bad.tri";
        if (path == "global.ini") return "Other = 128, Slider, None, Thin";
        if (path == "Test.esl\\sliders.ini") {
            ++calls;
            return "[Male]\nJaw=16, Preset, Jaw, 12\n[Female]\nLip = 128, Slider, Narrow, Wide\n"
                "Cheek = -1, Slider, None, Big\nPart=8,HeadPart,1\nBad=123, Preset, X, 5\n";
        }
        throw std::runtime_error("Invalid path");
    });
    const auto& female = catalog.sliders("NORDRACE", true);
    if (calls != 1 || female.size() != 3 || catalog.sliders("testrace", false).size() != 1 ||
        catalog.extensions("Meshes\\actors\\head.TRI").size() != 1 ||
        female.at("cheek").minimum() != 0 || female.at("lip").minimum() != -1 ||
        !catalog.sliders("unknown", false).empty()) return 1;
    const auto custom = sliderInfo(female, "ORM.Face.PART");
    const auto range = sliderInfo(female, "ORM.Face.Cheek");
    const auto& male = catalog.sliders("NordRace", false);
    const auto preset = sliderInfo(male, "ORM.Face.Jaw");
    if (!custom || custom->index != 202 || custom->subType != Slider::Kind::headPart || custom->partType != 1 ||
        !range || range->index != 200 || range->subType != Slider::Kind::continuous || range->partType ||
        !preset || preset->index != 200 || preset->subType != Slider::Kind::preset || preset->partType ||
        sliderInfo(female, "AnotherPlugin.Part") || sliderInfo(female, "ORM.Face.") ||
        sliderInfo(male, "ORM.Face.Part") || sliderInfo(female, "ORM.Face.Jaw")) return 20;
    for (bool extended : {false, true}) {
        for (bool extensions : {false, true}) {
            Catalog features;
            unsigned reads{};
            features.load("Test.esl", [&](std::string_view path) -> std::optional<std::string> {
                if (path == "Test.esl\\morphs.ini") {
                    ++reads;
                    return "extension = actors/head.tri, :actors/add.tri";
                }
                if (path == "Test.esl\\races.ini") return "NordRace = sliders.ini";
                if (path == "Test.esl\\sliders.ini") {
                    return "A=8, HeadPart, 0\nB=8, Preset, Brow, 1\nC=8, Slider, Down, Up\n"
                           "Ears=8, HeadPart, 17\nLimit=8, HeadPart, 255\nTooHigh=8, HeadPart, 256\n"
                           "Invalid=8, HeadPart, broken\nNegative=8, HeadPart, -1";
                }
                throw std::runtime_error("Unexpected asset request");
            }, {extended, extensions});
            const auto& active = features.sliders("NordRace", false);
            const auto part = sliderInfo(active, "ORM.Face.A");
            if (active.size() != (extended ? 5U : 3U) || !part || part->partType != 0 ||
                active.at("ears").count!=17 || active.at("limit").count!=255 ||
                reads != (extended && extensions ? 1U : 0U) || features.hostCount() != reads) return 21;
        }
    }
    if (weights(female, {{"Lip", -0.5F}, {"Cheek", -1.0F}, {"Part", 4.0F}}) != MorphValues{{"narrow", 0.5F}} ||
        weights(catalog.sliders("NordRace", false), {{"Jaw", 12.0F}, {"unknown", 5.0F}}) != MorphValues{{"jaw12", 1.0F}}) return 2;
    if (female.at("lip").minimum(3)!=-3 || female.at("lip").maximum(3)!=3 ||
        female.at("lip").step(0.2F)!=0.2F || female.at("part").minimum(3)!=-1 ||
        catalog.sliders("NordRace",false).at("jaw").maximum(3)!=12 ||
        catalog.sliders("NordRace",false).at("jaw").step(0.2F)!=1) return 10;
    if (!catalog.inherit("TemplateRace","NordRace",true) || catalog.inherit("TemplateRace","NordRace",true) ||
        !catalog.sliders("TemplateRace",false).empty() || catalog.sliders("TemplateRace",true).size()!=3 ||
        catalog.bindHost("other.tri","actors/head.tri",0,0) || catalog.bindHost("other.tri","actors/head.tri",9,10) ||
        !catalog.bindHost("other.tri","actors/head.tri",10,10) || catalog.extensions("other.tri").size()!=1 ||
        catalog.bindHost("other.tri","actors/head.tri",10,10)) return 11;
    std::string input = "FRTRI003";
    auto add = [&](auto v) { input.append(reinterpret_cast<const char*>(&v), sizeof(v)); };
    add(std::array<std::uint32_t, 14>{2, 1, 0, 0, 0, 2, 1, 1});
    input.append(2 * 12 + 2 * 12 + 2 * 8, '\0');
    add(7U);
    input.append("Narrow", 7);
    add(0.125F);
    add(Delta{3, -2, 4});
    add(Delta{0, 0, -12});
    const auto tri = parseTri(input);
    lateModels(input,catalog);
    // A new editor can report hair or eyes before the selected custom
    // face has a FOD. There need not be any pre-existing Sculpt records.
    LayerFrame head;
    head.enumerated=true;
    head.expected={{1,"Meshes/Actors/Head.tri"},{2,"eyes.tri"},{3,"hair.tri"},{4,""}};
    std::set<unsigned> ready{2,3};
    std::vector<std::string> opened;
    const auto available=[&](unsigned id) {return ready.contains(id);};
    // Two spellings of one slider must drive a single direction.
    if (weights(female,{{"LIP",0.75F},{"Lip",-0.5F}})!=MorphValues{{"narrow",0.5F}}) {
        std::cerr<<"A face slider applied both capitalization variants\n";
        return 53;
    }
    auto shared=female;
    shared["second"]=shared.at("lip");
    if (weights(shared,{{"LIP",0.75F},{"Lip",-0.5F},{"Second",-0.25F}})!=MorphValues{{"narrow",0.75F}} ||
        !weights(shared,{{"LIP",0.75F},{"Lip",0.F}}).empty()) return 54;
    const auto targets=weights(female,{{"Lip",-0.5F}});
    AppearanceData face;
    for (bool extension : {false,true}) {
        auto model=[&](const std::string& name) -> const Tri* {
            opened.push_back(name);
            const bool match=extension ? name==catalog.extensions(head.expected.at(1)).front() :
                name==R"(actors\head.tri)";
            return match ? &tri : nullptr;
        };
        opened.clear();
        if (!head.pending(face,targets,catalog,available,model)) {
            std::cerr << "Missing custom face skipped when only hair and eyes are ready\n";
            return 22;
        }
        if (opened.size()!=(extension ? 1U : 2U)) return 23;
        ready.insert(1);
        opened.clear();
        if (head.pending(face,targets,catalog,available,model) || !opened.empty()) return 24;
        ready.erase(1);
        if (head.pending(face,{},catalog,available,model) || !opened.empty()) return 25;
        if (head.pending(face,{{"unrelated",1.F}},catalog,available,model)) return 26;
        opened.clear();
        face.sculpt["unused.tri"]={2,{{0,{1,0,0}}}};
        if (head.pending(face,{},catalog,available,model)) return 27;
        face.sculpt["actors/head.TRI"]={2,{{0,{1,0,0}}}};
        if (!head.pending(face,{},catalog,available,model) || !opened.empty()) return 28;
        face.sculpt.clear();
        LayerFrame hidden;
        if (!hidden.pending(face,targets,catalog,available,model) ||
            hidden.pending(face,{},catalog,available,model)) return 29;
    }
    std::array<Vec3, 2> output{};
    if (tri.add(std::span<Vec3>(output).first(1), "narrow", 1) || !tri.add(output, "NARROW", 0.5F) ||
        output[1].z != -0.75F || output[0].y != -0.125F) return 3;
    if (addSculpt(output, {3, {{0, {3,0,0}}}}) || addSculpt(output, {0, {{2, {1,2,3}}}}) ||
        !addSculpt(output, {2, {{1, {1,2,3}}}}) || output[1] != Vec3{1,2,2.25F}) return 4;
    for (std::size_t i = 0; i < input.size(); ++i) {
        try {
            (void)parseTri(std::string_view(input).substr(0, i));
            return 5;
        } catch (const std::invalid_argument&) {}
    }
    std::cout << "Sliders, TRI, topology, sculpt and truncation checks passed\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 10;
}
