// SPDX-License-Identifier: GPL-3.0-or-later
#include "orm/EditorLibrary.h"
#include "orm/Sculpt.h"

#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
namespace fs=std::filesystem;
using namespace orm::editor::library;
constexpr auto look=Kind::look,sculpt=Kind::sculpt;
constexpr std::string_view race="Mélodie du Nord.esp|000ABC/1";
constexpr std::string_view other="Mélodie du Nord.esp|000ABC/0";
const fs::path base="Data/SKSE/Plugins/CharGen/OpenRaceMenu";

void check(bool ok,const char* message)
{
    if (!ok) throw std::runtime_error(message);
}

void reject(auto attempt)
{
    try {attempt();}
    catch (const std::exception&) {return;}
    throw std::runtime_error("Unsafe library operation succeeded");
}

struct Scratch {
    fs::path root=fs::temp_directory_path()/
        ("orm-library-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Scratch() {check(fs::create_directory(root),"Cannot create scratch directory");}
    ~Scratch() {std::error_code ec;fs::remove_all(root,ec);}
};

std::string disk(const fs::path& path)
{
    std::ifstream input(path,std::ios::binary);
    check(bool(input),"Cannot read test file");
    return {std::istreambuf_iterator<char>(input),{}};
}

void write(const fs::path& path,const std::string& bytes)
{
    std::ofstream output(path,std::ios::binary);
    output.write(bytes.data(),static_cast<std::streamsize>(bytes.size()));
    output.close();
    check(bool(output),"Cannot prepare test file");
}

void names()
{
    Scratch scratch;
    const auto& root=scratch.root;
    check(list(root,look,race).empty(),"Missing library should be empty");
    reject([&]{(void)load(root,look,race,"Absent");});
    for (const auto name:{""," ","..",".","one.","one "," one","a:b","../save","folder\\name",
        "a|b","*","quote\"","AUX","con.InI","Lpt1","COM8 .txt","Com²","LPT³.ext","conout$","CLOCK$",
        "line\nbreak","\x7f","\xc0\x80","\xed\xa0\x80","\xf4\x90\x80\x80","\xf0\x9f"}) {
        reject([&]{(void)save(root,look,race,name,"test",true);});
        reject([&]{(void)load(root,look,race,name);});
    }
    reject([&]{(void)save(root,look,race,std::string("a\0b",3),"test",false);});
    reject([&]{(void)save(root,look,"","Test","test",false);});
    reject([&]{(void)save(root,look,"name\nid","Test","test",false);});
    reject([&]{(void)save(root,look,std::string(1025,'x'),"Test","test",false);});
    reject([&]{(void)save(root,look,race,"Test","",false);});
    reject([&]{(void)list(root,static_cast<Kind>(5),race);});
    reject([&]{(void)list("relative",look,race);});
    {
        const std::string large((64u<<20)+1,'x');
        reject([&]{(void)save(root,look,race,"Test",std::string_view(large).substr(0,(32u<<20)+1),false);});
        reject([&]{(void)save(root,sculpt,race,"Test",large,false);});
    }
    check(fs::is_empty(root),"Read or invalid request created files");
    std::string longest;
    for (unsigned i=0;i<48;++i) longest+="\xf0\x9f\x8c\x99";
    reject([&]{(void)save(root,look,race,longest+"1","test",false);});
    check(save(root,look,race,longest,"test",false)==Save::written &&
        list(root,look,race)==std::vector<std::string>{longest},"UTF-8 character limit");
}

void roundTrip()
{
    Scratch scratch;
    const auto& root=scratch.root;
    constexpr auto name="Étoile du soir";
    const std::string bytes{"\0\xff\r\n\0",5};
    check(save(root,sculpt,race,name,bytes,false)==Save::written &&
        save(root,look,race,name,"look",false)==Save::written &&
        save(root,look,other,"Other","other",false)==Save::written &&
        save(root,look,race,"A","first",false)==Save::written,"Initial save");
    check(fs::exists(root/base/"Looks"/u8"Étoile du soir.ormlook") &&
        fs::exists(root/base/"Projects"/u8"Étoile du soir.ormsculpt"),"Wrong document location");
    check(list(root,sculpt,race)==std::vector<std::string>{name} &&
        list(root,look,race)==std::vector<std::string>{"A",name} &&
        list(root,look,other)==std::vector<std::string>{"Other"},"Library isolation or sorting");
    check(load(root,sculpt,race,name)==bytes && load(root,look,race,name)=="look","Payload changed");
    reject([&]{(void)load(root,look,other,name);});
    for (bool overwrite:{false,true})
        reject([&]{(void)save(root,look,other,name,"wrong",overwrite);});
    Confirmation prompt,stale;
    check(save(root,look,race,name,"other",false,&stale)==Save::exists,"Stale dialog setup");
    check(save(root,look,race,name,"replacement",false,&prompt)==Save::exists &&
        load(root,look,race,name)=="look","Initial prompt");
    reject([&]{(void)save(root,look,race,name,"changed",true,&prompt);});
    check(save(root,look,race,name,"replacement",false,&prompt)==Save::exists &&
        load(root,look,race,name)=="look","Unconfirmed overwrite");
    check(save(root,look,race,name,"replacement",true,&prompt)==Save::written &&
        load(root,look,race,name)=="replacement" && load(root,sculpt,race,name)==bytes,
        "Confirmed overwrite affected another document");
    reject([&]{(void)save(root,look,race,name,"replacement",true,&prompt);});
    reject([&]{(void)save(root,look,race,name,"other",true,&stale);});
    check(load(root,look,race,name)=="replacement","A stale confirmation replaced the newer document");
    for (const auto& entry:fs::directory_iterator(root/base/"Looks"))
        check(entry.path().extension()==".ormlook","Temporary file left behind");
}

void damaged()
{
    Scratch scratch;
    const auto& root=scratch.root;
    const auto target=root/base/"Looks/Test.ormlook";
    check(save(root,look,race,"Test","data",false)==Save::written &&
        save(root,sculpt,race,"Test","other",false)==Save::written,"Test fixture");
    const auto original=disk(target);
    const auto protect=[&](const std::string& bad) {
        write(target,bad);
        reject([&]{(void)load(root,look,race,"Test");});
        reject([&]{(void)save(root,look,race,"Test","replacement",true);});
        check(disk(target)==bad,"An unrecognized document was overwritten");
    };
    protect("foreign file");
    protect(disk(root/base/"Projects/Test.ormsculpt"));
    protect(original+"extra");
    protect(original.substr(0,original.size()-1));
    check(list(root,look,race).empty(),"Truncated file appeared in listing");
    for (const auto index:{6u,8u,12u,16u,20u}) {
        auto bad=original;
        bad.at(index)^=1;
        protect(bad);
        check(list(root,look,race).empty(),"Damaged header appeared in listing");
    }
    auto bad=original;
    bad.back()^=1;
    protect(bad);
}

void links()
{
    Scratch scratch;
    const auto& root=scratch.root;
    const auto folder=root/base/"Looks";
    check(save(root,look,race,"First","data",false)==Save::written,"Link test setup");
    const auto file=folder/"First.ormlook";
    fs::create_hard_link(file,root/"second");
    check(list(root,look,race).empty(),"Listed hard link");
    reject([&]{(void)load(root,look,race,"First");});
    reject([&]{(void)save(root,look,race,"First","replacement",true);});
    check(disk(file)==disk(root/"second"),"Linked document changed");
    fs::remove(root/"second");
    fs::create_directories(root/"real/nested");
    std::error_code ec;
    fs::create_directory_symlink(root/"real",root/"alias",ec);
    if (!ec) {
        reject([&]{(void)save(root/"alias/nested",look,race,"Test","data",false);});
        fs::create_directory_symlink(root/"real",root/base/"Projects");
        reject([&]{(void)save(root,sculpt,race,"Test","data",false);});
        check(fs::is_empty(root/"real/nested"),"Followed a linked ancestor");
    }
    fs::create_symlink(file,folder/"Alias.ormlook",ec);
    if (!ec) {
        reject([&]{(void)load(root,look,race,"Alias");});
        reject([&]{(void)save(root,look,race,"Alias","replacement",true);});
        check(list(root,look,race)==std::vector<std::string>{"First"},"Listed symbolic link");
    }
}

void capacity()
{
    Confirmation prompt;
    Scratch scratch;
    const auto& root=scratch.root;
    const auto folder=root/base/"Looks";
    check(save(root,look,race,"First","data",false)==Save::written,"Capacity setup");
    const auto valid=disk(folder/"First.ormlook");
    for (unsigned i=1;i<256;++i) write(folder/(std::to_string(i)+".ormlook"),valid);
    reject([&]{(void)save(root,look,other,"Extra","data",false);});
    check(list(root,look,race).size()==256 &&
        save(root,look,race,"First","updated",false,&prompt)==Save::exists &&
        save(root,look,race,"First","updated",true,&prompt)==Save::written,"Full library should allow replacement");
}

void sculptProjectRoundTrip()
{
    namespace s=orm::sculpt;
    using Op=s::LayerOp;
    constexpr auto changed=s::LayerResult::changed;
    Scratch scratch;
    const auto& root=scratch.root;
    constexpr auto name="Head study";
    s::Surface face;
    face.name="Face";
    face.host="Actors/Face.tri";
    face.model="Actors/Face.nif";
    face.primary=face.morphable=true;
    face.points={{-1,0,-1},{1,0,-1},{1,0,1},{-1,0,1},{0,0,0}};
    face.triangles={{0,1,4},{1,2,4},{2,3,4},{3,0,4}};
    const auto baked=[&](const orm::SculptHost& host) {
        auto surface=face;
        for (const auto& [i,d]:host.offsets) {
            auto& p=surface.points.at(i);
            p={p.x+d.x,p.y+d.y,p.z+d.z};
        }
        return surface;
    };
    const auto publish=[](s::Editor& editor,orm::AppearanceData& live) {
        auto batch=editor.prepare();
        return editor.publish(batch,live);
    };
    std::string cosave;
    {
        orm::AppearanceData live;
        live.hair=0x123456;
        live.sculpt[face.host]={5,{{0,{0,0.125F,0}}}};
        const auto& initial=live.sculpt.at(face.host);
        s::Editor editor;
        check(editor.add(baked(initial),&initial),"Cannot capture the original sculpted face");
        auto points=editor.meshes().front().surface.points;
        points[3].y=0.5F;
        check(editor.importMesh(0,points) && editor.modifyLayer(Op::visible,0,0)==changed &&
            editor.modifyLayer(Op::add)==changed,"Cannot create the hidden layer");
        points=editor.meshes().front().surface.points;
        points[4].y=0.5F;
        check(editor.importMesh(0,points) && editor.modifyLayer(Op::opacity,1,25)==changed,
            "Cannot create the translucent layer");
        editor.frame();
        const auto center=editor.camera().project(editor.meshes().front().surface.points[4]);
        constexpr auto mask=static_cast<s::Index>(s::Tool::mask);
        check(editor.select(mask) && editor.setBrush(mask,{0.25F,0,0,false}) &&
            editor.begin(s::Gesture::paint,{center.x,center.y}) && editor.end(s::Gesture::paint) &&
            editor.meshes().front().masked[4],"Cannot paint a project mask");
        check(publish(editor,live) &&
            live.sculpt.at(face.host)==orm::SculptHost{5,{{0,{0,0.125F,0}},{4,{0,0.125F,0}}}},
            "Hidden or unweighted geometry leaked into the co-save");
        cosave=orm::serializeAppearance(live);
        check(save(root,sculpt,race,name,editor.saveProject(),false)==Save::written,
            "Cannot write the layer project");
    }

    // A new game session supplies an already sculpted mesh and its saved
    // offsets. Restoring the project must recover editable layers exactly once.
    auto live=orm::parseAppearance(cosave);
    const auto before=live;
    const auto visible=baked(live.sculpt.at(face.host));
    s::Editor reopened;
    check(reopened.add(visible,&live.sculpt.at(face.host)) && reopened.layers().size()==1 &&
        !reopened.meshes().front().masked[4],"Unexpected project data in the co-save");
    unsigned callbacks{};
    const auto commit=[&] {++callbacks;return publish(reopened,live);};
    const auto original=load(root,sculpt,race,name);
    reopened.loadProject(original,commit);
    const auto& mesh=reopened.meshes().front();
    check(callbacks==1 && !reopened.pending() && live==before && mesh.surface.points==visible.points &&
        reopened.layers().size()==2 && reopened.activeLayer()==1 && !reopened.layers()[0].visible &&
        reopened.layers()[1].opacity==25 && mesh.masked[4],"Reopening doubled offsets or lost the layer stack");
    check(reopened.modifyLayer(Op::visible,0,1)==changed && reopened.modifyLayer(Op::opacity,1,100)==changed &&
        mesh.surface.points[3].y==0.5F && mesh.surface.points[4].y==0.5F,"Cannot recover hidden detail");
    auto edit=mesh.surface.points;
    edit[1].y=0.25F;
    edit[4].y=0.75F;
    check(reopened.importMesh(0,edit) && mesh.surface.points[1].y==0.25F && mesh.surface.points[4].y==0.5F &&
        reopened.clear(0,true) && reopened.importMesh(0,edit) && mesh.surface.points==edit &&
        publish(reopened,live) && live.hair==before.hair && baked(live.sculpt.at(face.host)).points==edit,
        "Restored mask or subsequent edit failed");
    Confirmation prompt;
    const auto updated=reopened.saveProject();
    check(updated!=original && save(root,sculpt,race,name,updated,false,&prompt)==Save::exists &&
        load(root,sculpt,race,name)==original && save(root,sculpt,race,name,updated,true,&prompt)==Save::written,
        "Project overwrite confirmation failed");
    reopened.loadProject(load(root,sculpt,race,name),commit);
    check(callbacks==2 && !mesh.masked[4] && mesh.surface.points==edit,"Reloading the updated project changed it");
    const auto path=root/base/"Projects/Head study.ormsculpt";
    auto damagedFile=disk(path);
    damagedFile.back()^=1;
    write(path,damagedFile);
    reject([&]{reopened.loadProject(load(root,sculpt,race,name),commit);});
    check(callbacks==2 && mesh.surface.points==edit && reopened.saveProject()==updated,
        "A damaged project changed the live editor");
}
} // namespace

int main()
try {
    names();
    roundTrip();
    damaged();
    links();
    capacity();
    sculptProjectRoundTrip();
    std::cout<<"Named look and Sculpt library checks passed\n";
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
