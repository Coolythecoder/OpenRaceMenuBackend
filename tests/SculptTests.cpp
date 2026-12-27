#include "orm/Sculpt.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using namespace orm;
using namespace orm::sculpt;

Surface grid()
{
    Surface m;
    m.name = "Face";
    m.host = "Actors/Face.tri";
    m.primary = m.morphable = true;
    for (int z=-2; z<=2; ++z) for (int x=-2; x<=2; ++x) m.points.push_back({float(x),0,float(z)});
    for (unsigned z=0; z<4; ++z) for (unsigned x=0; x<4; ++x) {
        auto v = [&](unsigned i) {return std::uint16_t(z*5+x+i);};
        m.triangles.push_back({v(0),v(1),v(5)});
        m.triangles.push_back({v(1),v(6),v(5)});
    }
    return m;
}

Point point(const Editor& e,Vec3 p)
{
    auto s = e.camera().project(p);
    return {s.x,s.y};
}
Editor::Result stroke(Editor& e,Tool tool,Point start,Point end)
{
    if (!e.select(static_cast<Index>(tool)) || !e.begin(Gesture::paint,start) || !e.drag(Gesture::paint,end)) return {};
    return e.end(Gesture::paint);
}
bool near(float a,float b) {return std::abs(a-b) < 0.0001F;}
bool publication()
{
    auto first=grid(),second=grid();
    second.primary=false;
    second.host="Other.tri";
    for (auto& p:second.points) p.y+=2.F;
    const auto commit=[](Editor& editor,AppearanceData& target) {
        auto patch=editor.prepare();
        return editor.publish(patch,target);
    };
    const SculptHost original{25,{{2,{0,.0000001F,0}}}};
    const SculptHost external{25,{{4,{1,2,3}}}};
    for (unsigned n=0;n<512;++n) {
        Editor editor;
        AppearanceData live;
        live.hair=0xAABBCC;
        live.sculpt.emplace("meshes\\Actors\\FACE.TRI",original);
        if (!editor.add(first,&original) || !editor.add(second)) return false;
        editor.frame();
        const auto spot=point(editor,{0,0,0});
        if (editor.pending() || !commit(editor,live)) return false;
        auto points=first.points;
        points[4].y+=.2F;
        if (!editor.importMesh(0,points) || !editor.pending()) return false;
        auto stale=editor.prepare();
        if (editor.undo()!=-1 || editor.publish(stale,live) || editor.redo()!=0) return false;
        if (!commit(editor,live) || editor.pending() || live.sculpt.size()!=1 ||
            !live.sculpt.contains(first.host)) return false;
        const auto edited=live.sculpt.at(first.host);

        // A preset is applied while the user visits a different panel.
        // No camera, mask or mask-history operation can undo that preset.
        live.sculpt[first.host]=external;
        const auto replaced=live;
        if (!stroke(editor,Tool::mask,spot,spot) || editor.pending() ||
            editor.undo()!=0 || editor.pending() || editor.redo()!=1 || editor.pending() ||
            !commit(editor,live) || live!=replaced) return false;
        // An unrelated part is still editable.
        auto other=second.points;
        other[1].x+=.25F;
        if (!editor.importMesh(1,other) || !commit(editor,live) ||
            live.sculpt.at(first.host)!=external || live.sculpt.size()!=2) return false;
        if (!editor.clear(0) || !editor.clear(1)) return false;
        const auto before=live;
        if (commit(editor,live) || live!=before) return false;
        // No partial write, regardless of which host conflicts.
        live.sculpt[first.host]=edited;
        live.sculpt.erase(second.host);
        const auto absent=live;
        if (commit(editor,live) || live!=absent) return false;
        live.sculpt[second.host]=before.sculpt.at(second.host);
        live.sculpt["other.TRI"]=external;
        const auto ambiguous=live;
        if (commit(editor,live) || live!=ambiguous) return false;
        live.sculpt.erase("other.TRI");
        auto patch=editor.prepare();
        Editor foreign;
        if (foreign.publish(patch,live) || !editor.publish(patch,live) || editor.publish(patch,live) ||
            !live.sculpt.empty() || live.hair!=0xAABBCC) return false;
        if (editor.undo()!=3 || !commit(editor,live) || live.sculpt.size()!=1 ||
            live.sculpt.at(second.host)!=before.sculpt.at(second.host)) return false;
        if (editor.redo()!=4 || !commit(editor,live) || !live.sculpt.empty()) return false;
        live.sculpt[second.host]=external;
        const auto restored=live;
        if (editor.undo()!=3 || commit(editor,live) || live!=restored) return false;
    }
    return true;
}

bool exactOffsets(std::uint32_t declared=25)
{
    // The captured vertices have already been rounded to single precision.
    // Reconstructing untouched offsets from the points and rest position is lossy.
    const SculptHost saved{declared,{{1,{.00000123F,.00297F,-.033333F}},
                              {4,{.000000001F,0,0}},
                              {12,{.126799F,.201799F,.3456F}}}};
    auto surface=grid();
    for (auto& point:surface.points) point.y+=30.F;
    surface.basis={{0,2,0},{-2,0,0},{0,0,2},{0,-3,0}};
    for (const auto& [index,delta]:saved.offsets) {
        auto& p=surface.points[index];
        const auto v=surface.basis.vector(delta);
        p={p.x+v.x,p.y+v.y,p.z+v.z};
    }
    AppearanceData live;
    live.sculpt.emplace(surface.host,saved);
    for (int repeat=0;repeat<128;++repeat) {
        Editor edit;
        if (!edit.add(surface,&live.sculpt.at(surface.host))) return false;
        edit.frame();
        const auto spot=point(edit,surface.points[12]);
        if (!edit.begin(Gesture::pan,spot) || !edit.drag(Gesture::pan,{spot.x+1,spot.y+2}) ||
            edit.end(Gesture::pan)) return false;
        edit.frame();
        if (!stroke(edit,Tool::mask,spot,spot)) return false;
        edit.write(live);
        if (edit.activity().geometry || live.sculpt.at(surface.host)!=saved ||
            edit.meshes()[0].offsets()!=saved) return false;
        if (!edit.clear(0,true)) return false;
        auto points=surface.points;
        points[12].x+=.25F;
        if (!edit.importMesh(0,points)) return false;
        edit.write(live);
        if (live.sculpt.at(surface.host).vertices!=surface.points.size()) return false;
        const auto& moved=live.sculpt.at(surface.host).offsets;
        if (moved.at(1)!=saved.offsets.at(1) || moved.at(4)!=saved.offsets.at(4) ||
            moved.at(12)==saved.offsets.at(12)) return false;
        const auto copy=moved;
        edit.undo();
        edit.write(live);
        if (live.sculpt.at(surface.host)!=saved) return false;
        edit.redo();
        if (edit.meshes()[0].offsets().offsets!=copy || !edit.clear(0)) return false;
        edit.write(live);
        if (!live.sculpt.empty()) return false;
        edit.goTo(-1);
        edit.write(live);
        if (live.sculpt.at(surface.host)!=saved) return false;
    }
    return true;
}

bool testPointerSamples()
{
    for (float zoom : {5.F, 32.F, 150.F}) {
        Editor e;
        if (!e.add(grid())) return false;
        e.frame();
        if (!e.zoom(zoom) || !e.select(static_cast<Index>(Tool::move))) return false;
        const auto p=point(e,{1,0,0});
        if (!e.begin(Gesture::paint,p) || !e.drag(Gesture::paint,{p.x+12,p.y-7}, Sampling::single) ||
            !e.drag(Gesture::paint,{p.x+20,p.y-10}, Sampling::single) || !e.end(Gesture::paint)) return false;
        const auto& points=e.meshes()[0].surface.points;
        if (!near(points[13].x,0.8F) || !near(points[11].x,-0.8F) ||
            !near(points[13].z,0.1F) || !near(points[11].z,0.1F)) return false;
        e.undo();
        if (points != grid().points) return false;
    }

    Editor e;
    if (!e.add(grid())) return false;
    e.frame();
    const auto tool=static_cast<Index>(Tool::inflate);
    if (!e.select(tool) || !e.setBrush(tool,{0.4F,0.01F,1,false})) return false;
    const auto a=point(e,{-1,0,0});
    const auto b=point(e,{1,0,0});
    // One stamp per callback. With a sparse pointer stream the intervening
    // vertex stays still. Repeated samples do apply strength each time.
    if (!e.begin(Gesture::paint,a) || !e.drag(Gesture::paint,b,Sampling::single) ||
        !e.drag(Gesture::paint,b,Sampling::single) || !e.end(Gesture::paint)) return false;
    const auto& points=e.meshes()[0].surface.points;
    return near(points[11].y,-0.01F) && near(points[12].y,0) && near(points[13].y,-0.02F);
}

bool testAsymmetricMirror()
{
    auto asym = grid();
    for (auto& p : asym.points) if (p.x < 0) p.y = -1;
    Editor editor;
    if (!editor.add(asym)) return false;
    editor.frame();
    const auto spot = point(editor, {1,0,0});
    const auto mask = static_cast<Index>(Tool::mask);
    if (!editor.select(mask) || !editor.setBrush(mask, {0.35F,0,0,true}) || !editor.point(spot)) return false;
    const auto hit = editor.hover();
    if (!hit || !hit->opposite || !near(hit->point.y,0) || !near(hit->opposite->y,-1)) return false;
    const auto a = stroke(editor, Tool::mask, spot, spot);
    const auto& masked = editor.meshes().front().masked;
    if (!a || a->vertices != 2 || !masked[11] || !masked[13]) return false;
    editor.undo();
    if (masked[11] || masked[13]) return false;
    editor.redo();
    if (!masked[11] || !masked[13]) return false;
    editor.undo();
    if (!editor.point(spot) || !editor.setBrush(mask, {0.35F,0,0,false}) ||
        editor.hover() || !editor.point(spot) || editor.hover()->opposite) return false;
    if (!stroke(editor, Tool::mask, spot, spot) || masked[11] || !masked[13]) return false;

    // A vertex on a disconnected island must not receive a phantom mirror hit.
    auto partial = grid();
    std::erase_if(partial.triangles, [&](Triangle tri) {
        return std::ranges::any_of(tri, [&](auto i) { return partial.points[i].x < 0; });
    });
    Editor single;
    if (!single.add(partial)) return false;
    single.frame();
    const auto one = point(single, {1,0,0});
    if (!single.select(mask) || !single.point(one) || single.hover()->opposite) return false;
    return stroke(single, Tool::mask, one, one) &&
        !single.meshes()[0].masked[11] && single.meshes()[0].masked[13];
}

bool testOrbit()
{
    Settings cfg;
    cfg.width = 960;
    cfg.height = 640;
    cfg.panSpeed = 0.25F;
    Editor scene{cfg};
    if (!scene.add(grid())) return false;
    scene.frame();
    const Point middle{480,320};
    const auto before = scene.camera().axes();
    // Half the ball radius gives a 60 degree rotation. A press is
    // independent of the number of move events it receives.
    if (!scene.begin(Gesture::rotate, middle) ||
        !scene.drag(Gesture::rotate, {-400,640}) ||
        !scene.drag(Gesture::rotate, {696,320})) return false;
    const auto yaw = scene.camera().axes();
    if (!yaw.valid() || !near(yaw.x.x, -0.5F) || !near(yaw.x.y, std::sqrt(0.75F)) ||
        !near(yaw.z.z,1) || !scene.drag(Gesture::rotate, {480,464})) return false;
    const auto pitch = scene.camera().axes();
    if (!near(pitch.z.z,0.5F) || !near(pitch.z.y,-std::sqrt(0.75F)) ||
        !scene.drag(Gesture::rotate, {480,639}) || !near(scene.camera().axes().z.z,-1) ||
        !scene.drag(Gesture::rotate, middle)) return false;
    scene.end(Gesture::rotate);
    const auto reset = scene.camera().axes();
    if (before.x != reset.x || before.y != reset.y || before.z != reset.z) return false;

    if (!scene.begin(Gesture::pan,middle) || !scene.drag(Gesture::pan,{20000,20000}) ||
        !scene.drag(Gesture::pan,{484,328})) return false;
    const auto shifted = scene.camera().project({});
    if (!near(scene.camera().pan.x,1) || !near(scene.camera().pan.y,-2) ||
        !near(shifted.x,480-scene.camera().scale()) || !near(shifted.y,320-2*scene.camera().scale()) ||
        !scene.drag(Gesture::pan,middle)) return false;
    scene.end(Gesture::pan);
    for (int step=0; step<10000; ++step) {
        if (!scene.begin(Gesture::rotate, {210,230}) ||
            !scene.drag(Gesture::rotate,{218,240})) return false;
        scene.end(Gesture::rotate);
        const auto frame=scene.camera().axes();
        if (!frame.valid()) return false;
        const auto p=scene.camera().project({1,0,1});
        const auto result=scene.camera().plane({p.x,p.y},p.z);
        if (!near(result.x,1) || !near(result.y,0) || !near(result.z,1)) return false;
    }
    return true;
}

}

int main()
try {
    if (!testAsymmetricMirror()) return 52;
    if (!exactOffsets()) return 54;
    if (!exactOffsets(0)) return 56;
    if (!publication()) return 55;
    if (!testPointerSamples()) return 53;
    if (!testOrbit()) return 51;
    Brush influence{2.F,1.F,1.F,false};
    if (!near(influence.influence(0),1) || !near(influence.influence(1),0.5F) ||
        !near(influence.influence(2),0) || !near(influence.influence(0.5F),0.84375F)) return 36;
    influence.falloff=0;
    if (!near(influence.influence(2),1) || influence.influence(2.001F)!=0) return 37;
    Settings config;
    config.width=960;
    config.height=768;
    config.fov=60;
    config.panSpeed=-0.02F;
    config.offset={0.11F,0.1F,-0.2F};
    config.brushes[2].radius={3.F,1.F,4.F,0.5F};
    Editor custom{config};
    if (!custom.add(grid())) return 38;
    custom.frame();
    if (custom.camera().width!=960 || custom.camera().height!=768 || custom.camera().fov!=60 ||
        !near(custom.camera().target.x,-0.11F) || !near(custom.brush().radius,3) ||
        custom.setBrush(2,{0.9F,0.01F,1,true}) || !custom.setBrush(2,{3.5F,0.01F,1,true})) return 39;
    const auto origin=point(custom,{});
    if (!custom.begin(Gesture::pan,origin) || !custom.drag(Gesture::pan,{origin.x+20,origin.y+10}) ||
        !near(custom.camera().pan.x,-0.4F) || !near(custom.camera().pan.y,0.2F)) return 40;
    custom.end(Gesture::pan);
    const auto hitCustom=custom.pick(point(custom,{1,0,0}));
    if (!hitCustom || !near(hitCustom->point.x,1) || !near(hitCustom->point.y,0)) return 41;
    Editor e;
    auto invalid = grid();
    invalid.triangles.back()[0] = 100;
    if (e.add(invalid)) return 1;
    invalid = grid();
    invalid.points[0].z = std::numeric_limits<float>::quiet_NaN();
    if (e.add(invalid)) return 2;
    auto original = grid();
    if (!e.add(original)) return 3;
    e.frame();
    const auto center = point(e,{});
    if (e.camera().axes().y.y > -0.99F || point(e,{-1,0,0}).x <= center.x) return 34;
    if (!e.pick(center) || !near(e.pick(center)->point.z,0) || e.pick({-1,0}) ||
        e.begin(Gesture::paint,{1,1}) || e.end(Gesture::paint)) return 4;
    auto right = point(e,{1,0,0});
    Brush brush{0.6F,1,1,true};
    for (Index i = 0; i < 6; ++i) if (!e.setBrush(i,brush)) return 5;
    if (e.select(6) || e.setBrush(0,{0,1,1,true}) || e.setBrush(6,brush) || e.zoom(201)) return 6;
    auto a = stroke(e,Tool::inflate,right,right);
    if (!a || a->vertices != 2 || !a->mirror || a->id || a->kind != Kind::stroke) return 7;
    auto& m = e.meshes().at(0);
    if (m.surface.points[11].y >= 0 || !near(m.surface.points[11].y,m.surface.points[13].y)) return 8;
    auto changed = m.surface.points;
    AppearanceData look;
    look.sculpt["hidden.tri"] = {24,{}};
    e.write(look);
    if (look.sculpt.size() != 2 || look.sculpt.at(original.host).offsets.size() != 2 ||
        parseAppearance(serializeAppearance(look)) != look) return 9;
    if (e.goTo(-1) != -1 || m.surface.points != original.points || e.goTo(0) != 0 || changed != m.surface.points) return 10;
    if (e.activity().geometry!=1 || e.activity().mirrored!=1 || e.activity().masks ||
        e.activity().backwards!=1 || e.activity().forwards!=1) return 40;
    // With perspective projection the displaced point is no longer under
    // its old screen pixel. Reverse the full unit stroke at its new pixel.
    if (!near(m.surface.points[13].y,-1)) return 35;
    const auto raised=point(e,m.surface.points[13]);
    if (near(raised.x,right.x) || !stroke(e,Tool::deflate,raised,raised) || !near(m.surface.points[13].y,0)) return 11;
    if (!stroke(e,Tool::mask,right,right) || !m.masked[11] || !m.masked[13] || stroke(e,Tool::inflate,right,right)) return 12;
    auto input = original.points;
    for (auto& v : input) v.y -= 2;
    auto action = e.importMesh(0,input);
    if (!action || action->kind != Kind::importMesh || action->vertices != 23 ||
        !near(m.surface.points[13].y,0) || !near(m.surface.points[12].y,-2)) return 13;
    if (e.importMesh(0,{}) || e.importMesh(999,input)) return 14;
    input[0].x = 1.e8F;
    if (e.importMesh(0,input) || !near(m.surface.points[0].x,-2)) return 15;
    if (!stroke(e,Tool::unmask,right,right) || m.masked[13] || e.clear(0,true)) return 16;
    if (!stroke(e,Tool::smooth,right,right) || !(m.surface.points[13].y < 0)) return 17;
    if (!e.configure(0,false,true,true,0xff778899) || e.pick(center,false) ||
        !e.clear(0) || m.surface.points != original.points) return 18;
    if (!e.configure(0,true,true,true,0xff000000) || e.pick(center) || !e.pick(center,false)) return 19;
    e.configure(0,true,false,false,0xff000000);
    if (!stroke(e,Tool::move,right,{right.x+20,right.y-10}) ||
        !(point(e,m.surface.points[13]).x > right.x) || !near(m.surface.points[11].x,-m.surface.points[13].x) ||
        !(m.surface.points[11].z > 0)) return 20;
    e.goTo(-1);
    if (!stroke(e,Tool::mask,center,center) || e.actions() != 1 || e.goTo(2) != 0) return 21;
    e.write(look);
    if (look.sculpt.size() != 1 || !look.sculpt.contains("hidden.tri")) return 22;
    if (e.activity().geometry!=6 || e.activity().masks!=3 || e.activity().backwards!=9 ||
        e.activity().forwards!=1) return 41;
    if (e.redo()!=-1 || e.position()!=0 || e.undo()!=-1 || e.undo()!=-1 || e.redo()!=0 ||
        e.seek(10000)!=-1 || e.position()!=0 || e.seek(-4)!=-1 || e.position()!=-1 || e.redo()!=0) return 31;
    static_assert(Editor::limit==512);
    for (int i=0; i<Editor::limit+23; ++i) {
        if (!stroke(e,i%2 ? Tool::mask : Tool::unmask,center,center)) return 23;
    }
    if (e.actions() != Editor::limit || e.position() != Editor::limit-1 || e.goTo(-1) != -1) return 24;
    if (e.redo()!=0 || e.redo()!=1 || e.undo()!=0 || e.seek(INT32_MAX)!=-1 ||
        e.position()!=Editor::limit-1 || e.seek(1)!=1 || e.seek(1)!=1 || e.seek(INT32_MIN)!=-1) return 32;
    if (!e.begin(Gesture::rotate,center) || !e.drag(Gesture::rotate,{center.x+30,center.y+60})) return 25;
    e.end(Gesture::rotate);
    if (!e.begin(Gesture::pan,center) || !e.drag(Gesture::pan,{center.x-35,center.y-50})) return 26;
    e.end(Gesture::pan);
    e.zoom(5);
    auto hit = e.pick(point(e,{1,0,1}));
    if (!hit || !near(hit->point.x,1) || !near(hit->point.z,1) || !near(hit->point.y,0)) return 27;

    Editor other;
    original.basis = {{0,2,0},{-2,0,0},{0,0,2},{0,-3,0}};
    SculptHost initial{25,{{12,{1,0,0}}}};
    original.points[12].y += 2;
    if (!other.add(original,&initial) || other.meshes()[0].offsets() != initial) return 28;
    if (!other.clear(0) || !other.meshes()[0].offsets().offsets.empty() ||
        other.goTo(-1) != -1 || other.meshes()[0].offsets() != initial) return 29;
    Editor split;
    auto seam = grid();
    seam.points[12].y = -0.3F;
    seam.points.push_back(seam.points.at(12));
    for (auto& i : seam.triangles.at(20)) if (i == 12) i = 25;
    if (!split.add(seam)) return 30;
    split.frame();
    split.setBrush(static_cast<Index>(Tool::smooth),brush);
    if (!stroke(split,Tool::smooth,center,center)) return 31;
    auto& result = split.meshes().at(0).surface.points;
    // Each incident centroid retains one third of the center displacement.
    if (result[12] != result[25] || !near(result[12].y,-0.1F)) return 42;
    if (!split.meshes().front().boundary[0] || split.meshes().front().boundary[12]) return 43;
    const auto edge=point(split,seam.points[0]);
    if (stroke(split,Tool::smooth,edge,edge) || result[0]!=seam.points[0]) return 44;
    Editor curve;
    auto arc=grid();
    arc.points[12].y=-0.5F;
    if (!curve.add(arc)) return 45;
    curve.frame();
    if (!curve.setBrush(2,{1.25F,0.25F,0.F,false})) return 46;
    const auto spot=point(curve,arc.points[12]);
    if (!stroke(curve,Tool::inflate,spot,spot)) return 47;
    const auto& raisedMesh=curve.meshes().front().surface;
    for (unsigned i:{7U,11U,12U,13U,17U}) {
        if (!near(raisedMesh.points[i].y-arc.points[i].y,-0.25F) ||
            !near(raisedMesh.points[i].x,arc.points[i].x) || !near(raisedMesh.points[i].z,arc.points[i].z))
            return 48;
    }
    if (!curve.configure(0,true,false,true,0x00abcdef) || raisedMesh.wireColor!=0xffabcdef) return 49;
    return 0;
} catch (const std::exception& ex) {
    std::cerr << ex.what() << '\n';
    return 33;
}
