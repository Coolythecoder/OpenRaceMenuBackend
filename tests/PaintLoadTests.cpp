// SPDX-License-Identifier: GPL-3.0-or-later
#include "orm/PaintLoad.h"
#include "orm/FaceLoad.h"

#include <iostream>
#include <stdexcept>

namespace {
using namespace orm;
using namespace orm::materials;
using namespace std::chrono_literals;

void check(bool ok,const char* message)
{
    if (!ok) throw std::runtime_error(message);
}

constexpr Overlay body{0,0,false},hands{1,0,false};
const Paint ink{"Actors\\Character\\Overlays\\Test\\Body.dds",105U<<24,0};
const Paint lines{"Actors\\Character\\Overlays\\Test\\Hands.dds",108U<<24,0};

AppearanceData roundTrip()
{
    AppearanceData saved;
    check(setPaint(saved,body,ink) && setPaint(saved,hands,lines),"menu paints");
    const auto loaded=parseAppearance(serializeAppearance(saved));
    check(loaded==saved && paint(loaded,body)==ink && paint(loaded,hands)==lines,"saved black paints");
    const Settings cfg;
    const auto only=playerLayers(cfg,loaded);
    check(only && !only.face && only.paints==2,"paint alone needs a player load pass");
    saved.overlays.reset();
    check(playerLayers(cfg,saved).paints==2,"player with legacy node properties");
    saved.custom["Brow"]=.25F;
    const auto mixed=playerLayers(cfg,saved);
    check(mixed && mixed.face && mixed.paints==2,"custom face and both paints");
    saved.custom.clear();
    saved.sculpt["test.tri"]={1,{{0,{.1F,0,0}}}};
    Settings disabled;
    disabled.enabled=false;
    const auto sculpt=playerLayers(disabled,saved);
    check(sculpt && sculpt.face && !sculpt.paints,"disabled overlays must preserve sculpt");
    check(!playerLayers(disabled,loaded),"disabled overlays cannot start a paint-only watch");
    return loaded;
}

void slots()
{
    Settings cfg;
    const Properties diffuse{string(9,ink.texture,0)};
    check(loadPaintSlot(cfg,"BoDy [oVl0]",diffuse)==body,"case-insensitive diffuse override");
    check(!loadPaintSlot(cfg,"Other",diffuse) && !loadPaintSlot(cfg,"Body [Ovl3]",diffuse),
        "foreign or unconfigured slot");
    cfg.slots[0]=0;
    const Overlay spell{0,0,true};
    check(!loadPaintSlot(cfg,name(body),diffuse) && loadPaintSlot(cfg,name(spell),diffuse)==spell,
        "independent spell count");
    cfg.spells[0]=0;
    cfg.face=false;
    check(!loadPaintSlot(cfg,name(spell),diffuse) && !loadPaintSlot(cfg,"Face [Ovl0]",diffuse),
        "disabled spell and face slots");
    cfg.defaultTexture="textures\\test\\blank.dds";
    for (const auto* file:{"",originalBlank,emptyOverlay,"Test/Blank.dds"})
        check(!loadPaintSlot(cfg,name(hands),{string(9,file,0)}),"blank texture");
    check(!loadPaintSlot(cfg,name(hands),{string(9,lines.texture,1)}) &&
        !loadPaintSlot(cfg,name(hands),{diffuse.front(),number(8,0.F)}),"normal-only or invisible layer");
    check(matchesPaint(diffuse,diffuse.front(),{}),"texture-only override");
}

void readback(const AppearanceData& loaded)
{
    Temporary edits;
    auto first=target(hands);
    first.first=true;
    check(setTemporary(edits,first,number(8,.75F)),"temporary first-person opacity");
    const auto views=nodeViews(loaded,&edits,true);
    const auto& third=views[0].at("hands [ovl0]");
    const auto& fp=views[1].at("hands [ovl0]");
    const auto path=string(9,"textures/actors/character/overlays/test/hands.dds",0);
    const auto alpha=number(8,108.F/255.F);
    check(matchesPaint(third,path,number(8,108.F/255.F+.00005F)) &&
        !matchesPaint(third,path,number(8,108.F/255.F+.0002F)),"normalized path and opacity tolerance");
    check(!matchesPaint(third,{},alpha) && !matchesPaint(third,path,{}) &&
        !matchesPaint(third,string(9,ink.texture,0),alpha),"missing or stale shader properties");
    check(matchesPaint(fp,path,number(8,.75F)) && !matchesPaint(fp,path,alpha) &&
        matchesPaint(third,path,alpha) && paint(loaded,hands)==lines,"temporary change stays in its view");

    PaintReport checkViews;
    checkViews.views[0]={2,1,1};
    checkViews.views[1]={2,1,1};
    check(!checkViews.complete(),"wait for the third-person body");
    checkViews.views[0]={2,2,2};
    check(checkViews.complete(),"first-person view has hands only");
    checkViews.views[1].matched=0;
    check(!checkViews.complete(),"visible first-person surface needs its paint");
    checkViews.views[1].matched=1;
    checkViews.deferred=true;
    check(!checkViews.complete(),"deferred render pass");

    face::LoadWatch watch;
    watch.begin(5,2,2);
    check(watch.loadingClosed(5,2) && !watch.current(4,2) && !watch.current(5,3),"load identity");
    face::LoadReport report;
    report.ready=true;
    const auto tick=[&](bool paintReady,bool updated=false) {
        const auto pass=watch.current(5,2);
        check(pass && watch.select(*pass,{7,123,1}),"current player pass");
        return watch.finish(*pass,report,paintReady,updated);
    };
    check(tick(false)==250ms && !watch.current(5,2).value().first,"late skin must not replay initial face pass");
    check(tick(true)==125ms && tick(true)==500ms,"wait for skin attachment");
    // The equipment changed after two successful reads and reset the live diffuse.
    check(tick(matchesPaint(third,string(9,originalBlank,0),alpha))==250ms,"restart stability after reset");
    check(tick(true)==125ms && tick(true)==500ms && tick(true)==1500ms &&
        tick(true,true)==125ms && tick(true)==500ms && tick(true)==1500ms && tick(true)==0ms &&
        !watch.current(5,2),"confirm stable paint after repair");
    check(watch.transition(5,2),"new camera view");
    report.requested=1;
    check(tick(true)==250ms,"paint cannot complete a pending face");
    report.matched=1;
    check(tick(false)==250ms,"face cannot complete a pending paint");
    const auto stale=watch.current(5,2).value();
    watch.cancel();
    check(watch.finish(stale,report,true)==0ms && !watch.loadingClosed(5,2),"cancel on editor entry");
}
}  // namespace

int main()
try {
    slots();
    readback(roundTrip());
    std::cout << "Player paint persistence, view overrides and reload checks passed.\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
