// SPDX-License-Identifier: GPL-3.0-or-later
#include "orm/SculptPanel.h"
#include "MovieValue.h"
#include "orm/HeadFiles.h"
#include "PlayerSculpt.h"
#include <nlohmann/json.hpp>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
using namespace orm;
using namespace orm::sculpt;
using Json=nlohmann::json;
#define CHECK(x) do {if (!(x)) throw std::runtime_error("Failed: " #x);} while(false)

Surface fixture()
{
    Surface mesh;
    mesh.primary=mesh.morphable=true;
    mesh.name="Face";
    mesh.host="Face.tri";
    for (int z=-4;z<=4;++z) for (int x=-4;x<=4;++x) mesh.points.push_back({float(x),0,float(z)});
    for (unsigned j=0;j<8;++j) for (unsigned i=0;i<8;++i) {
        auto v=[&](unsigned n){return static_cast<std::uint16_t>(j*9+i+n);};
        mesh.triangles.push_back({v(0),v(1),v(9)});
        mesh.triangles.push_back({v(1),v(10),v(9)});
    }
    return mesh;
}

void panelChecks(const Surface& mesh,const Json& input)
{
    using orm::testing::Value;
    Value panel{input};
    CHECK(acceptsHistory(panel));
    for (const char* key:{"session","active","limit","history"}) {
        auto copy=panel;
        copy.data.erase(key);
        CHECK(!acceptsHistory(copy));
        copy.data[key]=false;
        CHECK(!acceptsHistory(copy));
    }
    Value ids{Json::array({0,-1,1})};
    CHECK(selection(ids,Selection::importHead,3)==std::vector<int>({0,-1,1}));
    CHECK(selection(ids,Selection::clear,3)==std::vector<int>({0,1}));
    ids.data.at(1)=nullptr;
    CHECK(!selection(ids,Selection::importHead,3));
    CHECK(selection(ids,Selection::clear,3)==std::vector<int>({0,1}));
    ids.data.at(1)=0.25;
    CHECK(!selection(ids,Selection::importHead,3));
    ids.data=std::vector<int>(Editor::maxMeshes+1,0);
    CHECK(!selection(ids,Selection::importHead,3) && !selection(ids,Selection::clear,3));
    struct Changing:Value {
        mutable bool changed{};
        std::size_t GetArraySize() const {return data.size()+(changed ? 1 : 0);}
        bool GetElement(std::uint32_t i,Changing* out) const
        {
            changed=true;
            return Value::GetElement(i,out);
        }
    };
    CHECK(!selection(Changing{Value{Json::array({0,1})}},Selection::clear,3));
    CHECK(!selection(Changing{Value{Json::array({0,1})}},Selection::importHead,3));
    Editor e;
    CHECK(e.add(mesh));
    e.frame();
    CHECK(e.select(2) && e.begin(Gesture::paint,{512,512}));
    auto action=e.end(Gesture::paint);
    CHECK(action);
    Value row{Json::object()},part{mesh.name};
    CHECK(describeAction(row,*action,part));
    Value other{Json::object()};
    action->kind=Kind::clearSculpt;
    CHECK(describeAction(other,*action,part));
    CHECK(other.data.size()==3 && other.data.at("type")==3 && other.data.at("part")=="Face");
    std::cout<<row.data.dump()<<'\n';
}

void play(const Json& row,const Surface& mesh,const AppearanceData& prior)
{
    Editor e;
    auto current=prior;
    const auto it=current.sculpt.find(mesh.host);
    CHECK(e.add(mesh,it==current.sculpt.end() ? nullptr : &it->second));
    e.frame();
    bool opened{},released{};
    const auto finish=[&](Gesture gesture) {
        if (e.end(gesture)) {
            auto batch=e.prepare();
            CHECK(e.publish(batch,current));
        }
    };
    for (const auto& call:row.at("calls")) {
        const auto command=call.at(0).get<std::string>();
        CHECK(!released);
        if (command=="CreateMorphEditor") {
            CHECK(!opened);
            opened=true;
        } else if (command=="ReleaseMorphEditor") {
            CHECK(opened);
            finish(e.gesture());
            released=true;
        } else if (command=="GoToAction") {
            auto index=call.at(1).get<int>();
            CHECK(e.seek(index)==index);
            auto batch=e.prepare();
            CHECK(e.publish(batch,current));
            if (index==-1) CHECK(current==prior);
            else CHECK(index==0 && current.sculpt!=prior.sculpt);
        } else if (command=="SetCurrentBrush") {
            CHECK(e.select(call.at(1).get<Index>()));
        } else if (command=="GetMeshes" || command=="GetActionLimit" || command=="GetBrushes" ||
                   command=="GetCurrentBrush" || command=="ReleaseImportedHead") {
            CHECK(opened && call.size()==1);
        } else if (command.ends_with("Mesh")) {
            const auto gesture=command.ends_with("PaintMesh") ? Gesture::paint :
                command.ends_with("RotateMesh") ? Gesture::rotate :
                command.ends_with("PanMesh") ? Gesture::pan : Gesture::none;
            if (command.starts_with("End")) finish(gesture);
            else {
                const Point p{std::trunc(call.at(1).get<float>()),std::trunc(call.at(2).get<float>())};
                if (command=="DoHoverMesh") {
                    if (e.gesture()!=Gesture::paint) e.point(p);
                } else if (command.starts_with("Begin")) CHECK(e.begin(gesture,p));
                else if (command.starts_with("Do")) CHECK(e.drag(gesture,p,Sampling::single));
                else throw std::runtime_error("Unexpected gesture "+command);
            }
        } else throw std::runtime_error("Unexpected call "+command);
    }
    CHECK(released && e.gesture()==Gesture::none && !e.pending());
    const auto& a=e.activity();
    if (row.at("expected")=="history") {
        CHECK(a.geometry==1 && !a.masks && a.backwards==2 && a.forwards==1);
    } else if (row.at("expected")=="geometry") {
        CHECK(a.geometry==1 && !a.masks && current.sculpt!=prior.sculpt);
        CHECK(e.undo()==-1);
        auto batch=e.prepare();
        CHECK(e.publish(batch,current));
    } else {
        CHECK(a.geometry==0 && a.masks==(row.at("expected")=="mask" ? 1U:0U));
    }
    CHECK(current==prior);
}
} // namespace

int main(int argc,char** argv)
try {
    const auto input=Json::parse(std::cin);
    auto mesh=fixture();
    AppearanceData prior;
    if (argc==2 && std::string_view(argv[1])=="--history") {
        panelChecks(mesh,input);
        return 0;
    }
    if (argc>1) {
        std::string host;
        const char* nif{};
        if (argc==2) {
            prior=parseAppearance(input.at("look").dump());
            CHECK(prior.sculpt.size()==1);
            host=prior.sculpt.begin()->first;
            nif=argv[1];
        } else {
            CHECK((argc==5 || argc==6) && std::string_view(argv[1])=="--cosave");
            auto player=test_support::playerSculpt(test_support::ReplayInput(argv[2]),argv[3],argc==6 ? argv[5] : "");
            prior=std::move(player.look);
            host=std::move(player.host);
            nif=argv[4];
        }
        const auto& shape=prior.sculpt.at(host);
        std::ifstream file(nif,std::ios::binary);
        const std::string bytes{std::istreambuf_iterator<char>{file},{}};
        auto parts=head::read(bytes);
        CHECK(parts.size()==1);
        mesh=std::move(parts.front());
        CHECK(!shape.vertices || mesh.points.size()==shape.vertices);
        mesh.primary=mesh.morphable=true;
        mesh.host=host;
        for (const auto& [index,delta]:shape.offsets) {
            const auto offset=mesh.basis.vector(delta);
            auto& p=mesh.points.at(index);
            p={p.x+offset.x,p.y+offset.y,p.z+offset.z};
        }
        std::cout<<"Loaded "<<shape.offsets.size()<<" offsets for gesture checks.\n";
    }
    unsigned runs{},hidden{},faded{};
    for (const auto& scenario:input.at("scenarios")) {
        try {
            play(scenario,mesh,prior);
            if (scenario.at("label")=="hidden layer") ++hidden;
            if (scenario.at("label")=="faded layer") ++faded;
            ++runs;
        } catch (...) {
            std::cerr<<"Scenario "<<scenario.at("label")<<" failed.\n";
            throw;
        }
    }
    const bool layers=input.value("layers",false);
    CHECK(hidden==unsigned(layers) && faded==unsigned(layers));
    CHECK(runs==14+hidden+faded);
    std::cout<<runs<<" OpenRaceMenu Sculpt scenarios preserved the input after undo or unedited exit.\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
