#include "orm/OBodyPreview.h"

#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using namespace orm::obody;
using namespace std::chrono_literals;
constexpr Preview::Time start{};
constexpr Changes unchanged{}, revealRoot{Action::reveal}, restoreRoot{Action::restore};
constexpr Changes revealFade{Action::none, Action::reveal}, restoreFade{Action::none, Action::restore};
constexpr Changes revealBoth{Action::reveal, Action::reveal}, restoreBoth{Action::restore, Action::restore};
int player, replacement;

void check(bool ok, const char* message)
{
    if (!ok) throw std::runtime_error(message);
}

void preview(bool snapshotFirst)
{
    Preview p;
    Frame f{View::first, true, true, false, &player, true};
    if (snapshotFirst) {
        p.snapshot(true, start);
        check(p.update(f,start) == unchanged, "no write before free camera");
    }
    p.camera(View::first, View::free);
    f.view = View::free;
    if (!snapshotFirst) {
        check(p.update(f,start) == unchanged, "free camera alone");
        p.snapshot(true, start);
    }
    check(p.update(f,start + 20ms) == revealRoot, "missing first-person player");
    f.hidden = false;
    check(p.update(f,start + 40ms) == unchanged, "avoid duplicate change");
    f.hidden = true;
    check(p.update(f,start + 3s) == revealRoot, "camera hid player again");
    p.snapshot(false, start + 4s);
    check(p.update(f,start + 4s) == unchanged, "NPC must hide player");
    p.snapshot(true, start + 5s);
    check(p.update(f,start + 5s) == revealRoot, "return to player");
    p.camera(View::free, View::first);
    check(p.update(f,start + 6s) == unchanged, "exit notification before camera changes");
    f.view = View::first;
    f.hidden = false;
    check(p.update(f,start + 6s) == restoreRoot && !p.pending(), "restore own change");
    check(p.update(f,start + 7s) == unchanged, "restore exactly once");
}

void rebuilt()
{
    Frame f{View::free,true,true,false,&player,true};
    Preview p;
    p.camera(View::first, View::free);
    p.snapshot(true, start);
    check(p.update(f,start) == revealRoot, "first model");
    // OBody can begin the next preview before the input pulse observes
    // the intervening model change.
    p.snapshot(true, start + 1s);
    f.root = &replacement;
    check(p.update(f,start + 1s) == revealRoot, "fresh snapshot after 3D rebuild");
    p.camera(View::free, View::first);
    f.view = View::first;
    f.hidden = false;
    p.snapshot(true, start + 2s);
    check(p.update(f,start + 2s) == restoreRoot, "restore the new model");
    p.camera(View::first, View::free);
    f.view = View::free;
    f.hidden = true;
    check(p.update(f,start + 2010ms) == revealRoot, "rapid reopen before free camera");
}

void guards()
{
    const Frame preview{View::free,true,true,true,&player,true};
    for (unsigned i = 0; i < 7; ++i) {
        auto f = preview;
        Preview p;
        p.snapshot(true,start);
        if (i == 0) f.firstOnStack = false;
        if (i == 1) f.frozen = false;
        if (i == 2) f.idleDisabled = false;
        if (i == 3) f.root = nullptr;
        if (i == 4) p.camera(View::other,View::free);
        if (i == 5) p.snapshot(false,start);
        if (i == 6) f.view = View::other;
        check(p.update(f,start) == unchanged, "unrelated or incomplete preview");
        check(p.update(preview,start + 2s) == unchanged && !p.pending(), "stale request");
    }
    for (unsigned i = 0; i < 6; ++i) {
        auto f = preview;
        Preview p;
        p.snapshot(true,start);
        if (i == 0) f.hidden = false;
        check(p.update(f,start) == (i == 0 ? unchanged : revealRoot), "stack fallback");
        f.hidden = false;
        f.view = View::first;
        if (i == 1) f.root = &replacement;
        if (i == 2) f.view = View::other;
        if (i == 3) p = {};
        if (i == 4) f.hidden = true;
        if (i == 5) {
            f.view = View::free;
            f.root = &replacement;
            f.hidden = true;
        }
        check(p.update(f,start + 50ms) == unchanged && !p.pending(), "avoid stale restore");
    }
}
void fadedPlayer()
{
    for (bool hidden : {false,true}) {
        Preview p;
        Frame f{View::free,true,true,true,&player,hidden,0.f};
        p.snapshot(true,start);
        check(p.update(f,start)==(hidden ? revealBoth : revealFade), "zero fade on entry");
        f.hidden=false;
        f.fade=1.f;
        check(p.update(f,start+10ms)==unchanged, "visible model changed twice");
        f.fade=0.f;
        check(p.update(f,start+20ms)==revealFade, "camera faded the model again");
        f.fade=1.f;
        p.camera(View::free,View::first);
        f.view=View::first;
        check(p.update(f,start+30ms)==(hidden ? restoreBoth : restoreFade), "restore owned fields");
        check(p.update(f,start+40ms)==unchanged && !p.pending(), "duplicate fade restore");
    }

    Preview p;
    Frame f{View::free,true,true,true,&player,true,1.f};
    p.snapshot(true,start);
    check(p.update(f,start)==revealRoot, "normal fade on entry");
    f.hidden=false;
    f.fade=0.f;
    check(p.update(f,start+2s)==revealFade, "late zero fade");
    f.hidden=true;
    f.fade=1.f;
    f.view=View::first;
    check(p.update(f,start+3s)==restoreFade && !p.pending(), "engine already hid the player");
}

void fadeOwnership()
{
    for (float fade : {-1.f,0.001f,0.5f,1.f,2.f,std::numeric_limits<float>::quiet_NaN()}) {
        Preview p;
        Frame f{View::free,true,true,true,&player,false,fade};
        p.snapshot(true,start);
        check(p.update(f,start)==unchanged, "nonzero or unavailable fade changed");
        f.fade=0.f;
        check(p.update(f,start+20ms)==revealFade, "zero fade after visible model");
        f.fade=fade;
        check(p.update(f,start+30ms)==unchanged, "external fade overwritten");
        f.fade=1.f;
        f.view=View::first;
        check(p.update(f,start+40ms)==(fade==1.f ? restoreFade : unchanged), "lost fade ownership");
    }
    for (unsigned i=0; i<4; ++i) {
        Preview p;
        Frame f{View::free,true,true,true,&player,true,0.f};
        p.snapshot(true,start);
        check(p.update(f,start)==revealBoth, "missing initial changes");
        f.fade=1.f;
        f.hidden=false;
        f.view=View::first;
        if (i==0) p={};
        if (i==1) f.root=&replacement;
        if (i==2) f.view=View::other;
        if (i==3) f.fade=0.3f;
        check(p.update(f,start+50ms)==(i==3 ? restoreRoot : unchanged) && !p.pending(),
            "stale fade restore or lost hidden change");
    }
}

void npcSwitch()
{
    Preview p;
    Frame f{View::free,true,true,true,&player,false,0.f};
    p.snapshot(true,start);
    check(p.update(f,start)==revealFade, "player fade");
    f.fade=1.f;
    f.hidden=true;
    p.snapshot(false,start+1s);
    check(p.update(f,start+1s)==restoreFade, "release only fade during NPC preview");
    f.fade=0.f;
    check(p.update(f,start+2s)==unchanged, "showed player during NPC preview");
    p.snapshot(true,start+3s);
    check(p.update(f,start+3s)==revealBoth, "player missing after NPC preview");
    f.fade=1.f;
    f.hidden=false;
    f.view=View::first;
    check(p.update(f,start+4s)==restoreBoth && !p.pending(), "restore after NPC switch");
}
}  // namespace

int main()
try {
    using namespace orm::obody;
    const auto unused = []() -> float { throw std::logic_error("queried fallback despite explicit API"); };
    check(compatibleMenuEvents([] { return 1U; }, unused), "known menu event API");
    check(!compatibleMenuEvents([] { return 2U; }, unused), "reject incompatible API");
    check(!compatibleMenuEvents([] { return 0U; }, [] { return 3.5F; }), "no fallback for API zero");
    check(!compatibleMenuEvents(nullptr, nullptr), "missing version exports");
    check(compatibleMenuEvents(nullptr, [] { return 3.F; }), "oldest supported legacy build");
    check(compatibleMenuEvents(nullptr, [] { return 3.24F; }), "supported legacy build");
    check(!compatibleMenuEvents(nullptr, [] { return 2.99F; }), "unsupported old build");
    check(!compatibleMenuEvents(nullptr, [] { return 4.F; }), "unsupported new build");
    check(!compatibleMenuEvents(nullptr, [] { return std::numeric_limits<float>::quiet_NaN(); }), "NaN build");
    check(!compatibleMenuEvents(nullptr, [] { return std::numeric_limits<float>::infinity(); }), "infinite build");
    preview(true);
    preview(false);
    rebuilt();
    guards();
    fadedPlayer();
    fadeOwnership();
    npcSwitch();
    std::cout << "OBody player visibility, fade, both event orders, NPC switch, return and stale guards passed.\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
