#include "orm/Configuration.h"

#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <set>

#define CHECK(value) do {if (!(value)) throw std::runtime_error(#value);} while(false)

void checkExamples(const orm::Configuration& defaults)
{
    using orm::Configuration;
    std::ifstream file(ORM_DEFAULT_INI);
    CHECK(file);
    std::string line,section,enabled;
    std::set<std::string> seen;
    while (std::getline(file,line)) {
        if (line.empty() || line.starts_with("; ")) continue;
        if (line.front()=='[') {
            section=line+"\n";
            enabled+=section;
            continue;
        }
        const auto split=line.find('=');
        CHECK(line.front()==';' && split!=line.npos && !section.empty());
        const auto key=line.substr(1,split-1);
        const auto value=line.substr(split+1);
        CHECK(seen.insert(section+key).second);
        enabled+=line.substr(1)+"\n";
        Configuration baseline,changed;
        std::string before,alternative;
        if (key.starts_with("db")) {
            // Exercise otherwise fixed mask ranges with a valid, nonzero definition.
            before=section+"dbMin=0.01\ndbMax=1\ndbDefault=0.4\ndbInterval=0.01\n";
            alternative=key=="dbMax" ? "0.6" : "0.25";
        } else if (key.starts_with("b")) alternative=value=="0" ? "1" : "0";
        else if (key=="iWidth" || key=="iHeight") alternative="768";
        else if (key=="sDefaultTexture") alternative="textures\\sample.dds";
        else if (key=="sTemplateRace") alternative="TestRace";
        else if (key=="fFOV") alternative="60";
        else if (key.starts_with("f")) alternative="0.3";
        else alternative=value=="1" ? "2" : "1";
        baseline.apply({before});
        auto next=section+key+"="+alternative+"\n";
        changed.apply({before,next});
        if (!changed.warnings.empty() || changed==baseline)
            throw std::runtime_error("Example setting failed "+next);
    }
    CHECK(seen.size()==144);
    Configuration sample;
    sample.apply({enabled});
    CHECK(sample==defaults);
}

int main(int argc,char** argv) try
{
    using namespace orm;
    Configuration defaults;
    defaults.apply({});
    checkExamples(defaults);
    Configuration temporary;
    temporary.apply({"[Editor]\nbRememberCameraOffsets=1","", "[Editor]\nbRememberCameraOffsets=0"});
    CHECK(defaults.rememberCameraOffsets && !temporary.rememberCameraOffsets);
    for (unsigned mask=0;mask<32;++mask) {
        auto c=defaults;
        c.hooks.bipedAttach=(mask&1)!=0;
        c.body.tangentCorrection=(mask&2)!=0;
        c.tintHair=(mask&4)!=0;
        c.overlays.enabled=(mask&8)!=0;
        c.overlays.playerOnly=(mask&16)!=0;
        CHECK(c.equipmentVisuals()==((mask&7)!=0 || (mask&24)==8));
    }
    if (argc==2 && std::string_view(argv[1])=="--b7") {
        const std::string text{std::istreambuf_iterator<char>(std::cin),{}};
        Configuration b7;
        b7.apply({text});
        CHECK(b7.warnings.empty() && b7.hairSlot==2050 && b7.body.cacheBytes==256000000);
        CHECK(b7.overlays.slots[0]==6 && b7.overlays.spells[3]==0 && b7.face.sliderMultiplier==3);
        CHECK(b7.sculpt.fov==60 && b7.sculpt.width==768 && b7.sculpt.height==768 && b7.sculpt.offset[0]==0.11F);
        std::cout<<"Reference distribution settings matched\n";
    }
    CHECK(defaults.warnings.empty() && defaults.body.parallel && !defaults.body.deferred);
    CHECK(defaults.body.cacheBytes==0 && defaults.face.sliderMultiplier==1 && defaults.hairSlot==1);
    CHECK(defaults.overlays.count(0,false)==3 && defaults.overlays.count(3,true)==1);
    CHECK(defaults.overlays.playerOnly && defaults.overlays.immediateArmor && !defaults.overlays.immediateFace);
    CHECK(defaults.overlays.alphaFlags==4845 && defaults.overlays.alphaThreshold==0);
    CHECK(defaults.face.templateRace=="NordRace" && defaults.face.exportSkinToBone);
    CHECK(defaults.sculpt.brushes[4].strength.value==0.01F && defaults.sculpt.brushes[5].strength.value==0.05F);

    Configuration first;
    first.apply({"\xEF\xBB\xBF[General] ; settings\r\niScaleMode=1\niBodyMorphMode=2\nuTintHairSlot=2050\n"
        "bBodyMorphRebind=0\nbBodyMorphRebind=1\nbParallelMorphing=0\n[Features]\nbEnableHeadExport=0\n"
        "[Overlays/Face]\niSpellOverlays=8\n[Overlays/Hands]\niSpellOverlays=99\n",
        "[General]\niScaleMode=2\niBodyMorphMode=\nuTintHairSlot=bad\nbDeferredBodyMorph=-1\n"
        "[Features]\nbEnableHeadExport=1\nbEnableBodyGen=0\nbEnableSculpting=0\n"
        "[overlays/Face]\niSpellOverlays=5\n[Overlays/Feet]\niNumOverlays=45\n",
        "[GENERAL]\niScaleMode = +3 ; third\nuBodyMorphMemoryLimit=5000000000\n"
        "[Features]\nbEnableFaceOverlays=0\nbEnableBodyGen= \nbEnableSculpting=2\n"
        "[Overlays/Data]\niAlphaThreshold=4294967\niAlphaFlags=65432\nsDefaultTexture='textures\\Example.dds'\n"
        "[OVERLAYS/Body]\niNumOverlays=333\n[Overlays/Face]\niSpellOverlays=2\n"});
    CHECK(first.body.merge==obm::Merge::legacy && first.body.scaleMode==3);
    CHECK(!first.body.rebind && first.body.deferred && !first.body.parallel && first.body.cacheBytes==(1ULL<<30));
    CHECK(first.hairSlot==1 && first.warnings.size()==1 && first.warnings.front().contains("skee64_custom.ini"));
    CHECK(first.headExport && !first.body.bodyGen && first.sculpting && !first.overlays.face);
    CHECK(first.overlays.slots[0]==127 && first.overlays.spells[1]==99 && first.overlays.slots[2]==45);
    CHECK(first.overlays.spells[3]==2 && first.overlays.count(3,true)==0);
    CHECK(first.overlays.defaultTexture=="textures\\Example.dds" && first.overlays.alphaFlags==65432);
    CHECK(first.overlays.alphaThreshold==255);

    Configuration ranges;
    ranges.apply({R"([FaceGen]
fSliderInterval=4
fSliderMultiplier=-1
bExternalHeads=1
bAllowAnyGenderPart=1
bAllowAnyRacePart=1
sTemplateRace="OrcRace"
[Hooks]
bTintInventory=0
bTinting=0
bMorphExtensions=0
[Features]
bEnableEarlyRegistration=1
[Overlays/Data]
sDefaultTexture=..\bad.dds
[Sculpting]
iWidth=300000
iHeight=768
fBackgroundR=3
fBackgroundG=0.5
fBackgroundB=nan
fBackgroundA=-1
fPanSpeed=-0.25
fFOV=60
fOffsetX=0.11
bDrawBrushRadius=0
[Brush/Move/Radius]
dbMin=0.5
dbDefault=3.5
dbMax=6.5
dbInterval=0.25
[Brush/Smooth/Strength]
dbDefault=2
[Brush/MaskSubtract/Radius]
dbMin=4
dbMax=1
)"});
    CHECK(ranges.face.sliderMultiplier==0.01F && ranges.face.sliderInterval==1);
    CHECK(ranges.face.templateRace=="OrcRace" && ranges.face.allowAnyGenderPart && ranges.face.allowAnyRacePart);
    CHECK(!ranges.preprocessHeads() && ranges.earlyRegistration && !ranges.extensionsEnabled());
    CHECK(!ranges.inventoryEnabled() && !ranges.syncEnabled() && ranges.warnings.size()==4);
    CHECK(ranges.overlays.defaultTexture==defaults.overlays.defaultTexture);
    auto& s=ranges.sculpt;
    CHECK(s.width==1024 && s.height==768 && s.fov==60 && s.panSpeed==-0.25F && s.offset[0]==0.11F);
    CHECK(s.background[0]==1 && s.background[1]==0.5F && s.background[2]==0 && s.background[3]==0);
    CHECK(!s.drawRadius && s.drawPoint && s.brushes[1].radius.minimum==0.01F);
    CHECK(s.brushes[4].radius.value==3.5F && s.brushes[4].radius.step==0.25F && s.brushes[5].strength.value==1);

    namespace fs=std::filesystem;
    auto directory=fs::current_path()/("configuration-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    CHECK(fs::create_directory(directory));
    auto files=Configuration::names;
    std::ofstream(directory/files[0])<<"[General]\niScaleMode=1\n";
    {
        std::ofstream stream(directory/files[1],std::ios::binary);
        stream<<"\xFF\xFE";
        for (char c : std::string_view("[General]\niScaleMode=2\n[FaceGen]\nsTemplateRace=Test")) stream<<c<<'\0';
        stream<<"\xE9";
        stream.put('\0');
    }
    std::ofstream(directory/files[2])<<"[general]\niScaleMode=3\n";
    auto fromDisk=Configuration::load(directory);
    CHECK(fromDisk.body.scaleMode==3 && fromDisk.warnings.empty() && fromDisk.face.templateRace=="Test\xC3\xA9");
    for (bool present : fromDisk.loaded) CHECK(present);
    std::ofstream(directory/files[2],std::ios::binary)<<std::string(Configuration::fileLimit+1,'X');
    fromDisk=Configuration::load(directory);
    CHECK(fromDisk.body.scaleMode==2 && !fromDisk.loaded[2] && fromDisk.warnings.size()==1);
    std::ofstream(directory/files[1],std::ios::binary)<<"\xff\xfe\xff";
    fromDisk=Configuration::load(directory);
    CHECK(fromDisk.body.scaleMode==1 && !fromDisk.loaded[1] && fromDisk.warnings.size()==2);
    for (const auto* name : files) fs::remove(directory/name);
    fs::remove(directory);
    std::cout<<"Configuration precedence, bounded input, numeric and brush validation passed\n";
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
