#include "orm/MenuData.h"
#include "orm/PanelTints.h"
#include "orm/PresetRefresh.h"
#include "orm/EditorEntry.h"
#include "orm/QuestAppearance.h"

namespace {
bool panelTints()
{
    orm::menu::PanelTints theme;
    theme.setting("paneltints","snavigation","#4080FF");
    theme.setting("paneltints","snavigation","#xx0000");
    theme.setting("paneltints","sbottom","#804040");
    theme.setting("paneltints","sstatus","#0x0000");
    theme.setting("other","stitle","#FFFFFF");
    theme.setting("paneltints","sunknown","#000000");
    bool valid=true;
    int navigation{},bottom{};
    auto apply=[&](std::string_view clip,const auto& rgb) {
        if (clip=="navigation") {
            ++navigation;
            if (rgb[0]!=64.f/255.f || rgb[1]!=128.f/255.f || rgb[2]!=1.f) valid=false;
        } else if (clip=="bottom") {
            if (++bottom==1) return false;
        } else valid=false;
        return true;
    };
    for (int n=0;n<4;++n) theme.pending(apply);
    return valid && navigation==1 && bottom==2;
}

bool delayedTints()
{
    using namespace orm::menu;
    // All identity fields must match, including a difference that
    // would round away if a counter were sent to the movie as a Number.
    PresetOwner initial{{7,1ULL<<54},7,0x13746,1};
    const std::vector<orm::Tint> colors{{0,0,"Tint.dds"},{2,0xFF112233,"B.dds"}};
    for (int i=0;i<7;++i) {
        auto now=initial;
        if (i==1) ++now.epoch.revision;
        if (i==2) ++now.epoch.world;
        if (i==3) --now.sex;
        if (i==4) ++now.race;
        if (i==5) ++now.base;
        if (i==6) now={};
        if ((now.stamp()==initial.stamp())!=(i==0)) return false;
        std::optional<PresetTints> timer=PresetTints{initial,colors},saved=timer;
        for (auto* pending:{&timer,&saved}) {
            auto result=PresetTints::take(*pending,now);
            if (*pending || result.has_value()!=(i==0) || (result && result->slots!=colors) ||
                PresetTints::take(*pending,initial)) return false;
        }
    }
    std::optional<PresetTints> invalid=PresetTints{{},colors};
    return !PresetTints::take(invalid,{}) && !invalid;
}

bool editorEntry()
{
    using namespace orm::menu;
    EditorEntry gate;
    PlayerFace gameplay;
    gameplay.identity={32,0x14,7,0x13746,1};
    for (int i=0;i<18;++i) gameplay.morphs[i]=(i-8)*0.0625F;
    gameplay.morphs.back()=std::numeric_limits<float>::max();
    gameplay.presets={2,-1,7,10};
    gameplay.parts={100,101,102,103,0,105,106};
    gameplay.weight=0;
    gameplay.texture=9;
    gameplay.palette=10;
    gameplay.masks={{2,0,"Masks/Tone.dds"},{3,0xFF010203,"Masks/Eyes.dds"},
                    {1,9,"Masks/Blush.dds"},{1,8,"../unsupported.dds"}};
    auto reset=gameplay;
    reset.morphs={};
    reset.presets={};
    reset.parts={};
    reset.weight=50;
    reset.texture=reset.palette=0;
    reset.masks={{2,0xFF001122,"Masks/Other.dds"},{3,0xFF010203,"Masks/Eyes.dds"},
                 {2,44,"Masks/Other.dds"},{1,1,"Masks/Other.dds"}};
    const auto diff=faceDifferences(gameplay,reset);
    if (!diff.rebuild() || !diff.morphs || !diff.presets || !diff.weight || diff.parts.size()!=6 ||
        !diff.texture || !diff.palette || diff.tints!=std::vector<orm::Tint>{{0,0,"Masks/Tone.dds"}} ||
        diff.skipped!=2 || faceDifferences(gameplay,gameplay).changed()) return false;
    auto readback=gameplay;
    readback.palette=4;
    const auto color=faceDifferences(gameplay,readback);
    if (color.rebuild() || !color.palette || !color.changed()) return false;

    // The menu can create or reset its visible preview while the base
    // colors remain identical to the gameplay face.
    auto preview=gameplay;
    preview.preview={{{2,0xFF010203,"Masks/Preview.dds"}}};
    const auto only=faceDifferences(gameplay,preview);
    if (!only.changed() || only.rebuild() || !only.tints.empty() ||
        only.preview!=std::vector<orm::Tint>{{0,0,"Masks/Tone.dds"}}) return false;
    auto savedPreview=preview;
    savedPreview.preview.front().mask={2,0xFECDBA98,"Masks/Other.dds"};
    if (faceDifferences(savedPreview,preview).preview!=
        std::vector<orm::Tint>{{0,0xFECDBA98,"Masks/Other.dds"}}) return false;
    preview.preview.front().sharedTexture=true;
    auto shared=faceDifferences(savedPreview,preview);
    if (shared.preview!=std::vector<orm::Tint>{{0,0xFECDBA98,""}} || shared.skipped!=2) return false;
    preview.preview.front().alias=true;
    if (faceDifferences(savedPreview,preview).changed()) return false;
    preview.preview.front().alias=false;
    preview.preview.front().mask.type=1;
    if (faceDifferences(savedPreview,preview).changed()) return false;
    preview.preview.resize(129);
    if (preview.valid()) return false;

    // A new game's initial editor has no gameplay face. Closing it arms
    // the next read. A late task from a previous movie must have no effect.
    if (gate.sampling()) return false;
    gate.open(1,100);
    if (gate.take(1,gameplay.identity)) return false;
    for (int i=0;i<1000;++i) {
        gate.reset(true);
        const auto ticket=gate.sampling();
        if (!ticket) return false;
        gate.observe(*ticket,gameplay,300);
        const auto session=std::uint64_t(i)+2;
        gate.open(session,500);
        if (gate.sampling()) return false;
        gate.observe(*ticket,reset,600);
        if (gate.take(session-1,gameplay.identity)) return false;
        const auto version=gate.revision();
        const auto data=gate.take(session,gameplay.identity);
        if (!gate.current(session,version)) return false;
        gate.cancel();
        if (gate.current(session,version)) return false;
        if (!data || data->morphs!=gameplay.morphs || data->presets!=gameplay.presets ||
            data->parts!=gameplay.parts || gate.take(session,gameplay.identity)) return false;
    }
    // A delayed head can be inspected only on existing input pulses.
    // Never chain retries or replay a previous session's geometry.
    for (int i=0;i<1024;++i) {
        gate.reset(true);
        gate.observe(*gate.sampling(),gameplay,100);
        gate.open(2000+i,150);
        const auto serial=std::uint64_t(2000+i);
        if (gate.waitForGeometry(serial,160) || !gate.take(serial,gameplay.identity) ||
            gate.waitForGeometry(serial-1,160) || !gate.waitForGeometry(serial,160) ||
            gate.waitForGeometry(serial,160)) return false;
        gate.cancel(true); // OpenRaceMenu asks to read the current hair color.
        auto probe=gate.probe(210);
        if (!probe || !gate.accepts(*probe,gameplay.identity) || gate.probe(399)) return false;
        auto changed=gameplay.identity;
        ++changed.race;
        if (gate.accepts(*probe,changed)) return false;
        switch (i%8) {
        case 0: gate.cancel(); break;
        case 1: gate.reset(false); break;
        case 2: gate.open(serial+1,220); break;
        case 3: gate.complete(*probe); break;
        case 4: if (gate.probe(2661)) return false; break;
        case 5: if (gate.probe(0)) return false; break;
        default:
            for (unsigned k=1;k<8;++k) {
                auto next=gate.probe(210+k*250);
                if (!next || next->attempts!=k+1 || gate.accepts(*probe,gameplay.identity)) return false;
                gate.complete(*probe);
                if (!gate.accepts(*next,gameplay.identity)) return false;
            }
            break;
        }
        if (gate.accepts(*probe,gameplay.identity) || gate.probe(2400)) return false;
    }
    // A native or Papyrus load can change the player during gameplay
    // or while the movie is being bound. A late sample cannot undo it.
    gate.reset(true);
    const auto oldTicket=*gate.sampling();
    gate.observe(oldTicket,gameplay,100);
    gate.cancel();
    gate.observe(oldTicket,gameplay,101);
    gate.open(77,105);
    if (gate.take(77,gameplay.identity)) return false;
    gate.reset(true);
    gate.observe(*gate.sampling(),reset,200);
    gate.open(78,205);
    if (auto next=gate.take(78,reset.identity); !next || next->morphs!=reset.morphs) return false;
    for (int i=0;i<10;++i) {
        gate.reset(true);
        auto source=gameplay;
        auto other=gameplay.identity;
        if (i==0) ++other.world;
        if (i==1) other.sex=0;
        if (i==2) ++other.race;
        if (i==3) ++other.base;
        if (i==4) ++other.actor;
        if (i==5) source.weight=std::numeric_limits<float>::quiet_NaN();
        if (i==6) source.morphs[1]=std::numeric_limits<float>::infinity();
        gate.observe(*gate.sampling(),source,100);
        gate.open(100,i==7 ? 5200 : 123);
        if (i==8) gate.cancel(); // New intentional selection in this movie.
        if (i==9) gate.reset();
        if (gate.take(100,other) || gate.take(100,gameplay.identity)) return false;
    }
    return true;
}

bool savedQuest()
{
    using namespace orm::quest;
    Appearance old{58,0xCCFF33,{{2,10,""}, {6,0,"Masks/Blush.dds"},
        {3,5,"../other.dds"}, {9,4,""}, {1,0,""}, {0,12,""}}};
    const std::vector<Mask> now{{2,23,"Present.dds"},{6,0xACFF00CC,""},
        {3,1,""},{8,9,""},{1,4,""}};
    std::size_t skipped{};
    if (recover(old,now,skipped)!=std::vector<orm::Tint>{{0,10,""},{1,0xACFF00CC,"Masks/Blush.dds"}} ||
        skipped!=3) return false;
    for (bool early:{false,true}) for (bool accepted:{false,true}) {
        Recovery gate;
        gate.reset(58);
        if (gate.submit(Appearance{57,2,{}}) || gate.finish(57,false)) return false;
        if (early && gate.submit(old)) return false;
        auto result=gate.finish(58,accepted);
        if (!early) {
            if (result) return false;
            result=gate.submit(old);
        }
        if (result.has_value()!=accepted || (result && result->hair!=old.hair) ||
            gate.submit(old) || gate.finish(58,true)) return false;
        gate.reset(59);
        if (gate.submit(old) || gate.finish(59,true) || gate.submit(old)) return false;
    }
    const auto forward=lightOffset(0,122);
    const auto east=lightOffset(1.57079633F,90);
    return forward && *forward==std::array<float,3>{0,60,122} && east &&
        std::abs((*east)[0]-60)<0.0001F && std::abs((*east)[1])<0.0001F &&
        !lightOffset(0,-1) && !lightOffset(std::numeric_limits<float>::infinity(),3);
}
}  // namespace

int main()
{
    using namespace orm::menu;
    if (!savedQuest()) return 11;
    if (!panelTints()) return 23;
    if (!editorEntry()) return 21;
    if (!delayedTints()) return 22;
    using Signal=EditorDelivery::Event;
    for (const bool reverse:{false,true}) {
        const auto* a=reverse ? "RSM_AddSliders" : "RSM_AddTints";
        const auto* b=reverse ? "RSM_AddTints" : "RSM_AddSliders";
        EditorDelivery menu;
        if (menu.record(a,false)!=Signal::none || menu.record(a,false)!=Signal::none ||
            menu.record("RSM_AddWarpaints",false)!=Signal::none || menu.unavailable() ||
            menu.record(b,false)!=Signal::rejected || !menu.unavailable() ||
            menu.record(b,false)!=Signal::none) return 12;
        if (menu.record(a,true)!=Signal::none || menu.unavailable() ||
            menu.record(b,true)!=Signal::accepted || menu.record(b,true)!=Signal::none ||
            menu.record(b,false)!=Signal::none || menu.unavailable()) return 13;
        menu={};
        if (menu.record(a,false)!=Signal::none || menu.record(b,true)!=Signal::none ||
            menu.record(b,false)!=Signal::none || menu.unavailable()) return 14;
    }
    Publication pub;
    if (!pub.accept(true,false) || pub.accept(true,false) || !pub.accept(false,false) ||
        pub.accept(false,false) || !pub.accept(false,true) || pub.accept(true,false)) return 8;
    pub = {};
    if (!pub.accept(false,false) || pub.accept(true,false) || !pub.accept(false,true)) return 9;
    if (eventName("rsm_initialized")!="RSM_Initialized" ||
        eventName("RSM_overlayGlowCOLORChange")!="RSM_OverlayGlowColorChange" ||
        !eventName("test_RSM_Initialized").empty() || !eventName("RSM_Unrelated").empty()) return 7;
    if (color("-1") != 0xffffffffU || color("4294967295") != 0xffffffffU ||
        color("-2147483648") != 0x80000000U || color("4294967296") || color("-2147483649") ||
        color("2e+3") || color("")) return 1;
    if (!texture("Actors/Warpaint.DDS") || texture("../test.dds") || texture("A:/texture.dds") ||
        texture("x.esp") || texture("a;;x.dds") || texture("textures//t.dds")) return 2;
    HairReadback hair;
    hair.published(true,true);
    if (hair.changesPalette(0) || !hair.changesPalette(0)) return 31;
    hair.published(false,true);
    if (!hair.changesPalette(0)) return 32;
    hair.published(true,false);
    if (!hair.changesPalette(0)) return 33;
    hair.published(true,true);
    if (!hair.changesPalette(3) || !hair.changesPalette(0)) return 34;
    Warpaints::Files gameFiles;
    Warpaints complete;
    int reads{};
    auto present=[&](const std::string& name) {
        ++reads;
        return name.find("FemaleHeadBretonWarPaint_0")==std::string::npos ||
            name.ends_with("01.dds") || name.ends_with("02.dds");
    };
    complete.supplement(gameFiles,false,present);
    if (!complete.hasStock() || reads!=120 || complete.rows.size()!=117 ||
        !complete.rows.back().ends_with("MaleHeadBlackBloodTattoo_02.dds")) return 36;
    complete.supplement(gameFiles,true,present);
    if (reads!=124 || complete.rows.size()!=121 || !complete.rows.back().ends_with("DragonTattoo_01.dds"))
        return 37;
    Warpaints later;
    later.add(R"(Textures/Actors/Character/Character Assets/TintMasks/KhajiitStripes01.dds)");
    later.add("mod/extra.dds");
    later.supplement(gameFiles,false,present);
    if (reads!=124 || !later.hasStock() || later.rows.size()!=118) return 38;
    Warpaints::Files isolated;
    Warpaints missing;
    missing.supplement(isolated,true,[](const auto&){return false;});
    if (!missing.rows.empty() || missing.hasStock()) return 39;
    Warpaints stock;
    if (!stock.add("Actors/CustomMaleHeadWarpaint_01.dds") || stock.hasStock() ||
        !stock.add("Textures/actors/character/character assets/tintmasks/MALEHEADWARPAINT_01.DDS") ||
        !stock.hasStock() || stock.add(Warpaints::stock) || stock.rows.size()!=2 ||
        stock.rows.front()!=std::string("$Male Warpaint 01;;")+std::string(Warpaints::stock)) return 35;
    // A heavily modded race list can fill the menu before the first
    // stock texture, which OpenRaceMenu uses to request the hair color.
    Warpaints full;
    for (unsigned i=0;i<4096;++i) if (!full.add("mod/"+std::to_string(i)+".dds")) return 45;
    if (full.hasStock() || full.add("mod/overflow.dds")) return 46;
    auto explicitStock=full;
    if (!explicitStock.add(Warpaints::stock) || !explicitStock.hasStock() ||
        explicitStock.rows.size()!=4096 || !explicitStock.rows[1].ends_with(";;mod/0.dds") ||
        !explicitStock.rows.back().ends_with(";;mod/4094.dds")) return 47;
    Warpaints::Files unavailable;
    unsigned attempts{};
    const auto probe=[&](const auto&){++attempts;return false;};
    full.supplement(unavailable,true,probe);
    full.supplement(unavailable,true,probe);
    if (attempts!=1 || full.hasStock() || full.rows.size()!=4096) return 48;
    full.supplement(gameFiles,true,present);
    if (reads!=124 || full.rows!=explicitStock.rows || full.add(Warpaints::stock)) return 49;
    // An interrupted UI task must retry the rejected batch and all later
    // batches. A different movie still needs the complete initial list.
    WarpaintDelivery delivered;
    const auto all=std::span(full.rows);
    delivered.accepted(all.first(64));
    auto retry=full.rows;
    delivered.filter(retry);
    if (!std::ranges::equal(retry,all.subspan(64))) return 50;
    delivered.accepted(retry);
    auto rebuild=full.rows;
    rebuild.push_back("Extra;;Mod/0.dds");
    delivered.filter(rebuild);
    if (rebuild.size()!=1 || rebuild.front()!="Extra;;Mod/0.dds") return 51;
    delivered.accepted(rebuild);
    delivered.filter(rebuild);
    if (rebuild.size()!=1) return 52; // at capacity, send rather than drop
    auto reopened=full.rows;
    WarpaintDelivery{}.filter(reopened);
    if (reopened!=full.rows) return 53;
    Warpaints paints;
    if (!paints.add("Actors/FemaleHeadWarPaint_01.dds") ||
        paints.add("textures\\ACTORS\\femaleheadwarpaint_01.DDS") || paints.add("..\\test.dds") ||
        paints.add("") || !paints.add("Other/Stripes01.dds") || paints.rows.size()!=2 ||
        paints.rows.front()!="Female Head War Paint 01;;Actors/FemaleHeadWarPaint_01.dds" ||
        paints.rows.back()!="Stripes 01;;Other/Stripes01.dds") return 10;
    if (tintSlot(-1) || tintSlot(15000) || tintSlot(7001.5F) || tintSlot(260000) ||
        tintSlot(std::numeric_limits<float>::quiet_NaN()) || tintSlot(259031)->index != 31 ||
        tintSlot(7002)->type != 7) return 3;
    Clipboard clip;
    clip.begin();
    for (unsigned i = 0; i < 23; ++i) clip.receive(std::to_string(i), i < 19 ? -0.3F : 32.0F);
    if (!clip.finish() || clip.finish()) return 4;
    clip.begin();
    clip.receive("0", 0.25F);
    clip.receive("2", 0.5F);
    if (clip.finish()) return 5;
    clip.begin();
    clip.receive("0", 1.0F);
    if (!clip.finish() || clip.count != 1) return 6;
    clip.begin();
    for (unsigned i = 0; i < 20; ++i) clip.receive(std::to_string(i), 0.5F);
    if (clip.finish()) return 7;
    return 0;
}
