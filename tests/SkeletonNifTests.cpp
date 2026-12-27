#include "orm/SkeletonFile.h"
#include "orm/Text.h"
#include <ExtraData.hpp>
#include <NifFile.hpp>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>
#include <stdexcept>

namespace {
using namespace orm;
using namespace orm::skeleton;
using namespace nifly;
void check(bool pass,const char* message)
{
    if (!pass) throw std::runtime_error(message);
}
struct Fixture {
    Metadata metadata;
    std::vector<std::string> bound;
    std::set<std::string> nodes;
};

Fixture parse(std::istream& input)
{
    NifFile file;
    check(file.Load(input)==0 && file.GetRootNode(),"NIF load failed");
    Fixture result;
    for (auto* node:file.GetNodes()) result.nodes.insert(node->name.get());
    std::vector<NiObject*> blocks;
    file.GetTree(blocks);
    for (auto* block:blocks) {
        auto* object=dynamic_cast<NiObjectNET*>(block);
        if (!object) continue;
        for (auto& ref:object->extraDataRefs) {
            auto* data=file.GetHeader().GetBlock<NiExtraData>(ref);
            if (!data) continue;
            const auto& name=data->name.get();
            if (name=="EXTN" || name=="BNDT") {
                auto* extra=dynamic_cast<NiStringsExtraData*>(data);
                check(extra,"Wrong string-array type");
                std::vector<std::string> values;
                for (auto& text:extra->stringsData) values.push_back(text.get());
                if (name=="EXTN") check(result.metadata.extend(values),"Invalid EXTN");
                else result.bound=std::move(values);
            } else if (name=="SDTA") {
                auto* extra=dynamic_cast<NiStringExtraData*>(data);
                check(extra && result.metadata.read(extra->stringData.get()),"Invalid SDTA");
            } else if (name=="HH_OFFSET") {
                auto* extra=dynamic_cast<NiFloatExtraData*>(data);
                check(extra && result.metadata.heel(extra->floatData),"Invalid HH_OFFSET");
            }
        }
    }
    return result;
}

Fixture generated()
{
    NifFile file;
    file.Create(NiVersion::getSSE());
    nifly::MatTransform local;
    local.translation={1,2,3};
    local.scale=1.15f;
    auto* npc=file.AddNode("NPC",local,file.GetRootNode());
    auto* root=file.AddNode("NPC Root [Root]",{},npc);
    auto* item=file.AddNode("Boot",{},root);
    auto add=[&](NiNode* node,auto extra) {
        node->extraDataRefs.AddBlockRef(file.GetHeader().AddBlock(std::move(extra)));
    };
    auto ext=std::make_unique<NiStringsExtraData>();
    ext->name.get()="EXTN";
    ext->stringsData.resize(3);
    ext->stringsData[0].get()="NPC Root [Root]";
    ext->stringsData[1].get()="Lace";
    ext->stringsData[2].get()="Meshes\\Clothes\\Ribbons.nif";
    add(item,std::move(ext));
    auto bnd=std::make_unique<NiStringsExtraData>();
    bnd->name.get()="BNDT";
    bnd->stringsData.resize(2);
    bnd->stringsData[0].get()="Lace";
    bnd->stringsData[1].get()="NPC";
    add(root,std::move(bnd));
    auto pos=std::make_unique<NiStringExtraData>();
    pos->name.get()="SDTA";
    pos->stringData.get()=R"([{"name":"NPC","pos":[0,0,2]},{"name":"Lace","rot":[30,60,0],"scale":1.1}])";
    add(item,std::move(pos));
    auto heel=std::make_unique<NiFloatExtraData>();
    heel->name.get()="HH_OFFSET";
    heel->floatData=7.5f;
    add(item,std::move(heel));
    std::stringstream bytes(std::ios::binary|std::ios::in|std::ios::out);
    check(file.Save(bytes)==0,"NIF write failed");
    auto rig=readRig(bytes.str());
    check(rig.at("npc").position==Vec3{1,2,3} && rig.at("npc").scale==1.15f && rig.at("npc").rotation[8]==1,"Rig lookup");
    return parse(bytes);
}

void templateLookup()
{
    NifFile file;
    file.Create(NiVersion::getSSE());
    auto* origin=file.GetRootNode();
    MatTransform local;
    local.translation={0,0,13};
    file.AddNode("Shaft",local,origin);
    // An authoring tool can leave a second node with an identical name
    // outside the model tree. Its pose must never override a reachable bone.
    auto unlinked=std::make_unique<NiNode>();
    unlinked->name.get()="SHAFT";
    unlinked->transform.translation.z=99;
    const auto secondID=file.GetHeader().AddBlock(std::move(unlinked));
    auto other=std::make_unique<NiNode>();
    other->name.get()="Unrelated";
    file.GetHeader().AddBlock(std::move(other));
    std::ostringstream bytes(std::ios::binary);
    check(file.Save(bytes,NifSaveOptions{false,false})==0,"Object template write failed");
    const auto invalid=[](std::string text) {
        try {(void)readRig(text);}
        catch (const std::invalid_argument&) {return true;}
        return false;
    };
    auto excessive=bytes.str();
    const auto blocks=excessive.find('\n')+10;
    excessive.replace(blocks,4,4,static_cast<char>(0xff));
    check(invalid("NPC") && invalid(excessive) && invalid(bytes.str().substr(0,bytes.str().size()/2)),
          "Truncated or excessive template accepted");
    auto main=std::make_shared<Rig>(readRig(bytes.str()));
    check(!main->contains("unrelated") && main->at("shaft").position.z==13,"Disconnected model precedence");
    const auto fromRoots=[&](std::vector<std::uint32_t> roots) {
        file.GetHeader().SetRootBlockIds(roots);
        std::ostringstream stream(std::ios::binary);
        check(file.Save(stream,NifSaveOptions{false,false})==0,"Alternate roots write failed");
        return readRig(stream.str());
    };
    const auto firstID=file.GetBlockID(origin);
    check(fromRoots({firstID,secondID}).at("shaft").position.z==99 &&
        fromRoots({secondID,firstID}).at("shaft").position.z==13 &&
        fromRoots({secondID}).size()==1,"Declared skeleton root precedence");
    auto extra=std::make_shared<Rig>();
    (*extra)["shaft"].scale=4;
    (*extra)["offset"].position={1,3,7};
    auto second=std::make_shared<Rig>();
    (*second)["offset"].position={8,9,0};
    RigList rigs;
    rigs.add({});
    rigs.add(main);
    rigs.add(extra);
    rigs.add(second);
    rigs.add(extra);
    check(extra.use_count()==2,"Duplicate template retained twice");
    main.reset();
    extra.reset();
    check(rigs.find("shaft")->scale==1 && rigs.find("shaft")->position.z==13,"Base model lost precedence");
    const auto recovered=rigs.find("offset");
    check(recovered && recovered->position==Vec3{1,3,7} && !rigs.find("missing"),"EXTN priority");
    rigs={};
    check(recovered->position.z==7 && second.use_count()==1,"Published value outlived its model incorrectly");
}

void exercise(const Fixture& mesh,const Fixture& skeleton,bool first)
{
    Plan plan;
    plan.add(skeleton.metadata);
    plan.add(mesh.metadata);
    for (const auto& name:plan.names()) check(skeleton.nodes.contains(name),"Missing skeleton target");
    AppearanceData actor;
    actor.transforms.push_back({"NPC",first,{{"OtherMod",{{30,0,4,1.20f}}}}});
    const auto original=actor;
    check(update(actor,first,plan.nodes),"No transform written");
    check(!update(actor,first,plan.nodes),"Transform stacked");
    auto saved=parseAppearance(serializeAppearance(actor));
    check(saved==actor,"Co-save mismatch");
    discard(saved);
    check(saved==original,"Retained stale internal binding");
    check(update(actor,first,{}) && actor==original,"Failed restoration");
}
} // namespace

int main(int argc,char** argv)
try {
    templateLookup();
    auto synthetic=generated();
    Plan plan;
    plan.add(synthetic.metadata);
    check(plan.names()==synthetic.bound,"BNDT mismatch");
    check(plan.extensions.size()==1 && plan.extensions[0].path=="Clothes\\Ribbons.nif","EXTN mismatch");
    check(synthetic.nodes.contains(plan.extensions[0].target),"Missing EXTN parent");
    check(plan.nodes.at("npc").position->z==7.5f,"Offset precedence");
    Fixture rig;
    rig.nodes=synthetic.nodes;
    rig.nodes.insert(plan.extensions[0].source);
    for (bool first:{false,true}) exercise(synthetic,rig,first);
    std::vector<Fixture> actors,items;
    bool gear=false;
    for (int i=1;i<argc;++i) {
        if (std::string_view(argv[i])=="--gear") {gear=true;continue;}
        std::ifstream in(argv[i],std::ios::binary);
        check(in.good(),"Could not read requested file");
        auto fixture=parse(in);
        if (gear) {
            Plan sample;
            sample.add(fixture.metadata);
            check(!sample.nodes.empty(),"No equipment metadata found");
            if (sample.nodes.contains("npc") && sample.nodes.at("npc").position)
                std::cout<<"Height "<<sample.nodes.at("npc").position->z<<'\n';
            items.push_back(std::move(fixture));
        } else {
            check(fixture.nodes.contains("NPC") && fixture.nodes.contains("NPC Root [Root]"),"Missing XPMSSE nodes");
            in.clear();in.seekg(0);
            const auto source=std::string(std::istreambuf_iterator<char>(in),{});
            const auto templateData=readRig(source);
            check(templateData.contains("npc") && templateData.contains("npc root [root]"),"Rig missing NPC");
            for (const auto& name:fixture.nodes) {
                if (!name.empty()) check(templateData.contains(lower(name)),"Node missing from rig");
            }
            actors.push_back(std::move(fixture));
        }
    }
    if (argc>1) check(!actors.empty() && !items.empty(),"Pass skeleton paths then --gear and equipment paths");
    for (const auto& actor:actors) for (const auto& gearItem:items)
        for (bool first:{false,true}) exercise(gearItem,actor,first);
    std::cout<<"Synthetic NIF and "<<actors.size()<<" skeletons x "<<items.size()<<" items x 2 views passed\n";
    return 0;
} catch (const std::exception& ex) {
    std::cerr<<ex.what()<<'\n';
    return 1;
}
