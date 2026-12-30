#include "orm/Sculpt.h"

#include <algorithm>
#include <cmath>
#include <cstring>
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
bool refused(auto&& operation)
{
    try {operation();}
    catch (const std::runtime_error& error) {return *error.what()!=0;}
    return false;
}

bool projects()
{
    using enum LayerResult;
    auto face=grid(),extra=grid();
    face.name="Face";
    face.model="Actors/Face.nif";
    face.points[12].y=.125F;
    face.part=0x01001234;
    const SculptHost saved{0,{{1,{1.e-10F,0,0}},{12,{0,.125F,0}}}};
    extra.host="Eyes.tri";
    extra.name="Eyes";
    extra.primary=false;
    for (auto& p:extra.points) p.x+=10;
    Editor source;
    if (!source.add(face,&saved) || !source.add(extra) || !source.clear(0) ||
        source.modifyLayer(LayerOp::opacity,0,50)!=changed || source.modifyLayer(LayerOp::add)!=changed)
        return false;
    auto hidden=extra.points;
    hidden[8].x+=.5F;
    if (!source.importMesh(1,hidden) || source.modifyLayer(LayerOp::visible,1,0)!=changed ||
        source.modifyLayer(LayerOp::add)!=changed || !source.configure(1,false,true,false,0)) return false;
    source.frame();
    const auto middle=point(source,source.meshes()[0].surface.points[12]);
    auto edited=source.meshes()[0].surface.points;
    edited[6].z+=.175433F;
    if (!stroke(source,Tool::mask,middle,middle) || !source.meshes()[0].masked[12] ||
        !source.importMesh(0,edited)) return false;
    // The last stroke hasn't been frozen by a layer switch. Saving must
    // include it without consuming history or invalidating a publication.
    auto prepared=source.prepare();
    const auto data=source.saveProject();
    AppearanceData live;
    live.sculpt.emplace(face.host,saved);
    if (data.empty() || data.size()>Editor::maxProjectBytes || data!=source.saveProject() ||
        !source.publish(prepared,live) || source.actions()!=2 || source.position()!=1 ||
        source.undo()!=0 || source.saveProject()==data || source.redo()!=1 ||
        source.saveProject()!=data || live.sculpt.size()!=1) return false;
    // A load-order change and different part enumeration must not attach
    // an edit to the wrong part. Restore the original tiny offsets too.
    auto remapped=face;
    remapped.part=0x11001234;
    remapped.host="meshes\\ACTORS\\face.TRI";
    remapped.model="Meshes\\Actors\\FACE.NIF";
    Editor resumed;
    if (!resumed.add(extra) || !resumed.add(remapped,&saved)) return false;
    AppearanceData look;
    look.sculpt.emplace(face.host,saved);
    resumed.loadProject(data,[&] {
        auto batch=resumed.prepare();
        return resumed.publish(batch,look);
    });
    if (resumed.pending() || resumed.actions() || resumed.position()!=-1 || resumed.activeLayer()!=2 ||
        !resumed.layerEditable() || resumed.layers().size()!=3 || resumed.layers()[1].visible ||
        resumed.layers()[0].opacity!=50 || resumed.meshes()[0].surface.visible ||
        !resumed.meshes()[0].surface.locked || !resumed.meshes()[1].masked[12] ||
        resumed.meshes()[1].surface.points!=edited || resumed.saveProject()!=data ||
        look.sculpt.at(remapped.host)!=live.sculpt.at(face.host)) return false;
    if (resumed.modifyLayer(LayerOp::visible,1,1)!=changed || resumed.meshes()[0].surface.points!=hidden ||
        resumed.modifyLayer(LayerOp::visible,2,0)!=changed || resumed.layerEditable() ||
        resumed.modifyLayer(LayerOp::visible,0,0)!=changed || resumed.meshes()[1].offsets()!=saved ||
        resumed.modifyLayer(LayerOp::add)!=changed || resumed.layers().back().id!=4) return false;
    auto later=face.points;
    later[2].x+=1;
    if (!resumed.importMesh(1,later) || resumed.undo()!=-1 || resumed.meshes()[1].offsets()!=saved) return false;

    // Reopen with the co-save's baked shape, including a legacy .jslot
    // rounding difference. Repeated loads never double the displacement.
    auto baked=face;
    baked.points=edited;
    auto rounded=live.sculpt.at(face.host);
    rounded.offsets.at(6).z=std::round(rounded.offsets.at(6).z*10000.F)/10000.F;
    Editor reopened;
    if (!reopened.add(baked,&rounded) || !reopened.add(extra)) return false;
    for (int pass=0;pass<3;++pass) {
        reopened.loadProject(data);
        if (!reopened.pending() || reopened.meshes()[0].surface.points!=edited ||
            reopened.saveProject()!=data || reopened.actions()) return false;
        if (!reopened.importMesh(0,later)) return false;
    }
    // A different Sculpt shape can be intentionally replaced as long as
    // the underlying face and its topology still match.
    auto different=face;
    different.points[12].y=.7F;
    const SculptHost differentOffsets{25,{{12,{0,.7F,0}}}};
    Editor replace;
    if (!replace.add(different,&differentOffsets) || !replace.add(extra)) return false;
    replace.loadProject(data);
    return replace.saveProject()==data;
}

bool projectSafety()
{
    static_assert(Editor::maxProjectBytes==64U*1024U*1024U);
    Editor empty;
    if (!refused([&]{(void)empty.saveProject();})) return false;
    auto face=grid(),extra=grid();
    extra.host="Other.tri";
    auto points=face.points;
    points[3].x+=.15F;
    Editor source;
    if (!source.add(face) || !source.add(extra) || !source.importMesh(0,points) ||
        !source.importMesh(1,points)) return false;
    const auto data=source.saveProject();
    for (int scenario=0;scenario<7;++scenario) {
        auto other=extra;
        if (scenario==0) other.points[14].x+=.002F; // unrelated vertex on same host
        if (scenario==1) std::swap(other.triangles[0][0],other.triangles[0][1]);
        if (scenario==2) other.model="Other.nif";
        if (scenario==3) other.name="Other";
        if (scenario==4) other.basis.x.x=2;
        if (scenario==5) other.host="Unrelated.tri";
        if (scenario==6) other.primary=false;
        Editor target;
        if (!target.add(face) || !target.add(other)) return false;
        const auto before=target.saveProject();
        if (!refused([&]{target.loadProject(data);}) || target.saveProject()!=before || target.pending())
            return false;
    }
    Editor target;
    points[5].z-=.25F;
    if (!target.add(face) || !target.add(extra) || !target.importMesh(0,points)) return false;
    const auto before=target.saveProject();
    const auto revision=target.meshes()[0].revision;
    auto priorBatch=target.prepare();
    AppearanceData external;
    external.sculpt.emplace(extra.host,SculptHost{25,{{1,{0,1,0}}}});
    const auto untouched=external;
    if (!refused([&]{target.loadProject(data,[&] {
            auto staged=target.prepare();
            return target.publish(staged,external);
        });}) || external!=untouched || target.meshes()[0].revision!=revision ||
        !refused([&]{target.loadProject(data,[]()->bool {throw std::runtime_error("stale");});}) ||
        target.saveProject()!=before || target.actions()!=1 || target.position()!=0 ||
        !target.publish(priorBatch,external) || external.sculpt.at(extra.host)!=untouched.sculpt.at(extra.host))
        return false;
    // Exercise validation behind the corruption check as well as bad input.
    const auto reject=[&](std::string bytes) {
        return refused([&]{target.loadProject(bytes);}) && !target.pending() &&
            target.saveProject()==before && target.actions()==1;
    };
    if (!reject({}) || !reject(data+"x") || !reject(data.substr(0,data.size()-1))) return false;
    auto checked=[&](std::string bytes) {
        std::uint32_t hash=2166136261U;
        for (std::size_t i=0;i<bytes.size()-sizeof(hash);++i)
            hash=(hash^static_cast<unsigned char>(bytes[i]))*16777619U;
        std::memcpy(bytes.data()+bytes.size()-sizeof(hash),&hash,sizeof(hash));
        return reject(std::move(bytes));
    };
    auto malformed=data;
    malformed[12]=1; // active index past the only layer
    if (!checked(malformed)) return false;
    malformed=data;
    malformed[25]=101; // opacity
    if (!checked(malformed)) return false;
    malformed=data;
    const double nan=std::numeric_limits<double>::quiet_NaN();
    std::memcpy(malformed.data()+malformed.size()-sizeof(Index)-sizeof(nan),&nan,sizeof(nan));
    if (!checked(malformed) || !checked(data+"x") || !checked(data.substr(0,data.size()/2))) return false;
    target.frame();
    if (!target.begin(Gesture::pan,point(target,{})) || !refused([&]{(void)target.saveProject();}) ||
        !refused([&]{target.loadProject(data);})) return false;
    target.end(Gesture::pan);
    return target.undo()==-1 && target.meshes()[0].surface.points==face.points;
}

bool layers()
{
    using enum LayerResult;
    Editor e;
    const auto face=grid();
    if (!e.add(face) || e.layers().size()!=1 || e.activeLayer()!=0 || !e.layerEditable() ||
        e.modifyLayer(LayerOp::remove)!=invalid || e.modifyLayer(LayerOp::select,1)!=invalid ||
        e.modifyLayer(LayerOp::visible,0,2)!=invalid || e.modifyLayer(LayerOp::opacity,0,101)!=invalid) return false;
    e.frame();
    const auto center=point(e,{});
    if (!e.begin(Gesture::paint,center) || e.modifyLayer(LayerOp::add)!=invalid ||
        !e.end(Gesture::paint)) return false;
    const auto brushed=e.meshes()[0].surface.points;
    if (brushed==face.points || e.modifyLayer(LayerOp::select,0)!=unchanged || e.actions()!=1 ||
        e.modifyLayer(LayerOp::visible,0,0)!=changed || e.meshes()[0].surface.points!=face.points ||
        e.layerEditable() || e.begin(Gesture::paint,center) || e.importMesh(0,brushed) || e.clear(0) ||
        e.actions() || e.redo()!=-1 || e.undo()!=-1) return false;
    if (!stroke(e,Tool::mask,center,center) || !e.meshes()[0].masked[12] ||
        e.modifyLayer(LayerOp::visible,0,1)!=changed || e.meshes()[0].surface.points!=brushed ||
        !e.meshes()[0].masked[12] || !e.clear(0,true)) return false;
    if (e.modifyLayer(LayerOp::add)!=changed || e.activeLayer()!=1 || e.actions() ||
        e.position()!=-1 || e.meshes()[0].surface.points!=brushed) return false;
    auto both=brushed;
    both[12].x+=4;
    if (!e.importMesh(0,both) || e.undo()!=-1 || e.meshes()[0].surface.points!=brushed ||
        e.redo()!=0 || e.meshes()[0].surface.points!=both || e.modifyLayer(LayerOp::visible,0,0)!=changed)
        return false;
    auto top=face.points;
    top[12].x+=4;
    if (e.meshes()[0].surface.points!=top || e.modifyLayer(LayerOp::opacity,1,25)!=changed ||
        e.layerEditable() || e.clear(0) || e.canImport(0,both)) return false;
    auto quarter=face.points;
    quarter[12].x+=1;
    if (e.meshes()[0].surface.points!=quarter) return false;
    AppearanceData exported,live;
    e.write(exported);
    auto batch=e.prepare();
    if (!e.publish(batch,live) || exported!=live || live.sculpt.at(face.host)!=SculptHost{25,{{12,{1,0,0}}}} ||
        parseAppearance(serializeAppearance(live))!=live) return false;
    // Only the visible result survives closing and recapturing the head.
    Editor reopened;
    auto visible=face;
    visible.points=quarter;
    if (!reopened.add(visible,&live.sculpt.at(face.host)) || reopened.layers().size()!=1 ||
        reopened.modifyLayer(LayerOp::visible,0,0)!=changed || reopened.meshes()[0].surface.points!=quarter)
        return false;
    for (int i=0;i<100;++i) {
        if (e.modifyLayer(LayerOp::opacity,1,0)!=changed || e.meshes()[0].surface.points!=face.points ||
            e.modifyLayer(LayerOp::opacity,1,100)!=changed || e.meshes()[0].surface.points!=top) return false;
    }
    if (e.modifyLayer(LayerOp::visible,0,1)!=changed || e.meshes()[0].surface.points!=both ||
        e.modifyLayer(LayerOp::select,0)!=changed || !e.layerEditable()) return false;
    // An undone stroke must not reappear when switching away and back.
    if (!e.importMesh(0,face.points) || e.undo()!=-1 || e.modifyLayer(LayerOp::select,1)!=changed ||
        e.redo()!=-1 || e.modifyLayer(LayerOp::remove,0)!=changed || e.activeLayer()!=0 ||
        e.layers().front().id!=2 || e.meshes()[0].surface.points!=top) return false;
    while (e.layers().size()<Editor::maxLayers)
        if (e.modifyLayer(LayerOp::add)!=changed) return false;
    return e.modifyLayer(LayerOp::add)==invalid && e.activeLayer()==Editor::maxLayers-1 &&
        e.modifyLayer(LayerOp::remove,e.activeLayer())==changed && e.activeLayer()==Editor::maxLayers-2;
}

bool layerSafety()
{
    using enum LayerResult;
    {
        Editor blend;
        auto surface=grid();
        if (!blend.add(surface)) return false;
        surface.points[7].y=799;
        if (!blend.importMesh(0,surface.points) || blend.modifyLayer(LayerOp::opacity,0,33)!=changed ||
            blend.modifyLayer(LayerOp::add)!=changed || !blend.clear(0) ||
            blend.modifyLayer(LayerOp::visible,1,0)!=changed ||
            blend.modifyLayer(LayerOp::visible,1,1)!=changed ||
            !blend.meshes()[0].offsets().offsets.empty()) return false;
    }
    Editor e;
    const SculptHost saved{0,{{1,{1.e-10F,0,0}},{12,{0,.25F,0}}}};
    auto face=grid(),other=grid();
    other.host="Other.tri";
    face.points[12].y=.25F;
    if (!e.add(face,&saved) || !e.add(other) || !e.clear(0) ||
        e.modifyLayer(LayerOp::visible,0,0)!=changed || e.meshes()[0].offsets()!=saved ||
        e.modifyLayer(LayerOp::visible,0,1)!=changed || !e.meshes()[0].offsets().offsets.empty() ||
        e.modifyLayer(LayerOp::add)!=changed || e.modifyLayer(LayerOp::remove,0)!=changed ||
        e.meshes()[0].offsets()!=saved) return false;
    auto first=face.points,second=other.points;
    first[3].y=1;
    second[3].y=800;
    if (!e.importMesh(0,first) || !e.importMesh(1,second) || e.modifyLayer(LayerOp::add)!=changed) return false;
    first[3].y=2;
    second[3].y=-800;
    if (!e.importMesh(0,first) || !e.importMesh(1,second)) return false;
    // The second host alone would reach -1600. Neither host may change.
    if (e.modifyLayer(LayerOp::visible,0,0)!=invalid || e.modifyLayer(LayerOp::remove,0)!=invalid ||
        e.layers().size()!=2 || !e.layers()[0].visible || e.actions()!=2 ||
        e.meshes()[0].surface.points!=first || e.meshes()[1].surface.points!=second) return false;
    AppearanceData live;
    live.sculpt.emplace(face.host,saved);
    auto stale=e.prepare();
    if (e.modifyLayer(LayerOp::visible,1,0)!=changed || e.publish(stale,live)) return false;
    auto batch=e.prepare();
    if (!e.publish(batch,live) || e.pending()) return false;
    if (e.modifyLayer(LayerOp::visible,1,1)!=changed || !e.pending()) return false;
    live.sculpt.at(other.host).offsets[3].y=12;
    const auto external=live;
    auto conflicting=e.prepare();
    return !e.publish(conflicting,live) && live==external;
}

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

Surface nose()
{
    // A raised ridge and two nostrils. The grid has the same diagonal in
    // every quad, so opposite vertices see different incident triangles.
    auto m=grid();
    m.points[7].y=0.15F;
    m.points[12].y=1.05F;
    m.points[17].y=0.8F;
    m.points[11].y=m.points[13].y=0.5F;
    return m;
}

enum class NoseShape { neutral, uneven, crowded, savedEdit, morph };

bool noseStroke(Tool tool,Index anchor,NoseShape shape)
{
    auto surface=nose();
    SculptHost saved{25,{}};
    if (shape==NoseShape::uneven) {
        // A reflected ray alone misses this slightly displaced nostril.
        surface.points[13]={1.18F,0.6F,0.08F};
    } else if (shape==NoseShape::crowded) {
        // The closest opposite vertex already has a better partner.
        // Recover the remaining pair using the matched surrounding edges.
        surface.points[13]={1.72F,0.5F,0.F};
    } else if (shape==NoseShape::savedEdit || shape==NoseShape::morph) {
        // The same large displacement can come from a saved local Sculpt
        // offset or a face morph on top of a neutral NIF.
        if (shape==NoseShape::savedEdit) {
            surface.basis={{0,2,0},{-2,0,0},{0,0,2},{}};
            saved.offsets.emplace(13,Vec3{0.25F,-0.225F,0.075F});
        } else surface.mirrorReference=surface.points;
        surface.points[13]={1.45F,1.0F,0.15F};
    }
    Editor e;
    if (!e.add(surface,&saved)) return false;
    e.frame();
    if (!e.begin(Gesture::rotate,{512,512}) || !e.drag(Gesture::rotate,{546,499})) return false;
    e.end(Gesture::rotate);
    const auto p=point(e,surface.points[anchor]);
    const auto id=static_cast<Index>(tool);
    const float radius=shape==NoseShape::neutral ? 1.55F : 0.12F;
    if (!e.setBrush(id,{radius,0.05F,0.8F,true})) return false;
    auto end=p;
    if (tool==Tool::move) end={p.x+4,p.y-3};
    const auto action=stroke(e,tool,p,end);
    if (!action || !action->mirror || action->vertices<2) return false;
    const auto& mesh=e.meshes().front();
    const auto changed=mesh.surface.points;
    if (changed[11]==surface.points[11] || changed[13]==surface.points[13]) return false;
    if (shape==NoseShape::neutral && changed[12]==surface.points[12]) return false;
    // A stroke adds equal depth and height on both sides, with opposite
    // lateral motion. A vertex shared by both footprints cannot drift in X.
    for (Index row=0;row<25;row+=5) for (Index column=0;column<=2;++column) {
        const auto a=row+column,b=row+4-column;
        if (!near(changed[a].x-surface.points[a].x,-(changed[b].x-surface.points[b].x)) ||
            !near(changed[a].y-surface.points[a].y,changed[b].y-surface.points[b].y) ||
            !near(changed[a].z-surface.points[a].z,changed[b].z-surface.points[b].z)) return false;
    }
    const auto sculpted=mesh.offsets();
    if (e.undo()!=-1 || mesh.surface.points!=surface.points || mesh.offsets()!=saved ||
        e.redo()!=0 || mesh.surface.points!=changed || mesh.offsets()!=sculpted) return false;
    AppearanceData look;
    e.write(look);
    if (look.sculpt.at(surface.host)!=sculpted || parseAppearance(serializeAppearance(look))!=look) return false;
    // Loading the published NIF offsets against the displayed mesh must
    // recover each original rest point, even for a rotated and scaled basis.
    surface.points=changed;
    Editor reopened;
    if (!reopened.add(surface,&sculpted)) return false;
    const auto& rest=reopened.meshes().front().rest;
    for (Index i=0;i<rest.size();++i)
        if (!near(rest[i].x,mesh.rest[i].x) || !near(rest[i].y,mesh.rest[i].y) ||
            !near(rest[i].z,mesh.rest[i].z)) return false;
    return true;
}

bool testMirrorMask()
{
    auto surface=nose();
    surface.points[13].x+=0.06F;
    Editor e;
    if (!e.add(surface)) return false;
    e.frame();
    const auto left=point(e,surface.points[11]),right=point(e,surface.points[13]);
    const auto& mesh=e.meshes().front();
    const auto mask=static_cast<Index>(Tool::mask);
    const auto unmask=static_cast<Index>(Tool::unmask);
    if (!e.setBrush(mask,{0.04F,0,0,true}) || !e.setBrush(unmask,{0.04F,0,0,true}) ||
        !stroke(e,Tool::mask,left,left) || !mesh.masked[11] || !mesh.masked[13] ||
        !stroke(e,Tool::unmask,right,right) || mesh.masked[11] || mesh.masked[13]) return false;
    // A manually protected vertex stays protected even if the stroke on
    // the other side would normally change it.
    if (!e.setBrush(mask,{0.4F,0,0,false}) || !stroke(e,Tool::mask,left,left) ||
        !mesh.masked[11] || mesh.masked[13] ||
        !e.setBrush(static_cast<Index>(Tool::inflate),{0.4F,0.1F,1,true}) ||
        !stroke(e,Tool::inflate,right,right)) return false;
    return mesh.surface.points[11]==surface.points[11] && mesh.surface.points[13]!=surface.points[13];
}

bool testTiltedNose()
{
    // A small yaw displaces the tip by more than half a dense nose edge.
    // Use separate screen and anatomical coordinates to check the actual
    // mirrored displacement independently of the editor's plane math.
    Surface s;
    s.name="Tilted"; s.host="Tilted.tri"; s.primary=s.morphable=true;
    constexpr float angle=0.011F;
    const auto c=std::cos(angle),sn=std::sin(angle);
    constexpr float side[]={0,0.16F,0.32F,0.7F,1.3F,2.F,2.7F,3.4F,4.2F};
    for (int row=-4;row<=4;++row) for (int col=-8;col<=8;++col) {
        const auto x=col<0 ? -side[-col] : side[col];
        const auto z=row*0.3F;
        const auto y=10.F-0.4F*x*x-0.07F*z*z;
        s.points.push_back({c*x-sn*y+0.02F,sn*x+c*y,z});
        if (row==4 || col==8) continue;
        auto v=[&](int step){return static_cast<std::uint16_t>(s.points.size()-1+step);};
        s.triangles.push_back({v(0),v(1),v(17)});
        s.triangles.push_back({v(1),v(18),v(17)});
    }
    Editor e;
    if (!e.add(s)) return false;
    e.frame();
    const auto& mesh=e.meshes().front();
    constexpr Index tip=76;
    if (mesh.mirror[tip]!=tip || mesh.mirror[tip-1]!=tip+1) return false;
    const auto from=point(e,s.points[tip-1]);
    for (auto tool : {Tool::move,Tool::smooth,Tool::inflate,Tool::deflate}) {
        Point to=from;
        if (tool==Tool::move) to={from.x+10,from.y+3};
        if (!e.setBrush(static_cast<Index>(tool),{0.6F,0.1F,0.4F,true}) || !stroke(e,tool,from,to)) return false;
        const auto local=[&](Index i) {
            const auto a=s.points[i],b=mesh.surface.points[i];
            return Vec3{c*(b.x-a.x)+sn*(b.y-a.y),c*(b.y-a.y)-sn*(b.x-a.x),b.z-a.z};
        };
        const auto l=local(tip-1),r=local(tip+1);
        if (s.points[tip-1]==mesh.surface.points[tip-1] || !near(l.x,-r.x) ||
            !near(l.y,r.y) || !near(l.z,r.z) || !near(local(tip).x,0)) return false;
        if (e.undo()!=-1 || mesh.surface.points!=s.points) return false;
    }
    return true;
}

bool testMidlineMove()
{
    auto surface=nose();
    // One nostril is split at a UV seam. Each side must move just once,
    // even when the mouse starts exactly on the mirror plane.
    surface.points.push_back(surface.points[11]);
    for (auto& i:surface.triangles[18]) if (i==11) i=25;
    Editor e;
    if (!e.add(surface)) return false;
    e.frame();
    const auto p=point(e,surface.points[12]);
    const auto& points=e.meshes().front().surface.points;
    for (bool mirror : {true,false}) {
        if (!e.setBrush(static_cast<Index>(Tool::move),{1.5F,0.01F,0,mirror}) ||
            !stroke(e,Tool::move,p,{p.x+10,p.y-20}) || points[11]!=points[25]) return false;
        for (Index i : {11U,12U,13U}) {
            if (!near(points[i].z,0.2F) || (!mirror && !near(points[i].x,surface.points[i].x-0.1F)))
                return false;
        }
        if (mirror && (!near(points[11].x,-points[13].x) || !near(points[12].x,0))) return false;
        if (e.undo()!=-1 || points!=surface.points) return false;
    }
    return true;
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
    if (!projects()) return 66;
    if (!projectSafety()) return 67;
    if (!layers()) return 64;
    if (!layerSafety()) return 65;
    if (!testAsymmetricMirror()) return 52;
    for (const auto tool : {Tool::inflate,Tool::deflate,Tool::move,Tool::smooth}) {
        for (const auto shape : {NoseShape::neutral,NoseShape::uneven,NoseShape::crowded,NoseShape::savedEdit,NoseShape::morph}) {
            for (Index anchor : {11U,12U,13U}) {
                if (anchor==12 && shape!=NoseShape::neutral) continue;
                if (!noseStroke(tool,anchor,shape)) {
                    std::cerr << "Mirror failed for tool " << static_cast<Index>(tool) << ", shape "
                              << static_cast<int>(shape) << ", vertex " << anchor << '\n';
                    return 57;
                }
            }
        }
    }
    if (!testMirrorMask()) return 59;
    if (!testMidlineMove()) return 60;
    if (!testTiltedNose()) return 63;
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
    invalid = grid();
    invalid.mirrorReference=invalid.points;
    invalid.mirrorReference.pop_back();
    if (e.add(invalid)) return 61;
    invalid.mirrorReference=invalid.points;
    invalid.mirrorReference[0].x=std::numeric_limits<float>::quiet_NaN();
    if (e.add(invalid)) return 62;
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
