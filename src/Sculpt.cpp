#include "orm/Sculpt.h"
#include "orm/Face.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>

namespace orm::sculpt {
namespace {

Vec3 operator+(Vec3 a,Vec3 b) {return {a.x+b.x,a.y+b.y,a.z+b.z};}
Vec3 operator-(Vec3 a,Vec3 b) {return {a.x-b.x,a.y-b.y,a.z-b.z};}
Vec3 operator*(Vec3 a,float f) {return {a.x*f,a.y*f,a.z*f};}
float dot(Vec3 a,Vec3 b) {return a.x*b.x+a.y*b.y+a.z*b.z;}
Vec3 cross(Vec3 a,Vec3 b) {return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
float squared(Vec3 v) {return dot(v,v);}
Vec3 unit(Vec3 p)
{
    const auto n = squared(p);
    return n > 1e-16F ? p*(1/std::sqrt(n)) : Vec3{0,-1,0};
}
bool finite(Vec3 p,float limit = 10000)
{
    return std::abs(p.x) <= limit && std::abs(p.y) <= limit && std::abs(p.z) <= limit;
}
bool validPoint(Point p) {return std::abs(p.x) < 100000 && std::abs(p.y) < 100000;}
bool inside(const Camera& view,Point p)
{
    return p.x >= 0 && p.x < float(view.width) && p.y >= 0 && p.y < float(view.height);
}

// Use a virtual trackball in viewport space. Coordinates beyond its rim
// follow the equator. A relative drag rotates by twice the angle between the
// two ball points, including roll for gestures that miss the center.
Vec3 ballPoint(const Camera& view, Point p)
{
    const float x = (float(view.width / 2) - p.x) / (0.45F * float(view.width));
    const float y = (p.y - float(view.height / 2)) / (0.45F * float(view.height));
    const float r2 = x*x + y*y;
    if (r2 > 1) return unit({x, y, 0});
    return {x, y, std::sqrt(1-r2)};
}

Orbit turn(const Orbit& initial, Vec3 from, Vec3 to)
{
    if (from == to) return initial;
    const auto axis = cross(from, to);
    const auto cosine = dot(from, to);
    const auto xyz = axis*initial.w + initial.xyz*cosine + cross(axis, initial.xyz);
    const auto w = cosine*initial.w - dot(axis, initial.xyz);
    const auto n = squared(xyz) + w*w;
    if (!(n > 0) || !std::isfinite(n)) return initial;
    const float inverse = 1/std::sqrt(n);
    return {xyz*inverse, w*inverse};
}

// The arcball rotates the model in view space. Transform each camera basis
// vector by the inverse rotation so picking and rendering share one frame.
Vec3 orientation(const Orbit& orbit, Vec3 screen)
{
    const auto v = cross(orbit.xyz, screen);
    const auto rotated = screen + (cross(orbit.xyz, v) - v*orbit.w)*2;
    // Screen right, up, depth correspond to head -X, +Z, -Y.
    return {-rotated.x, -rotated.z, rotated.y};
}

// Adjacent triangles can split a vertex at a UV seam. Keep those vertices
// coincident during smoothing without closing the separate lips or eyelids.
void topology(Mesh& mesh)
{
    const auto count = mesh.rest.size();
    mesh.neighbors.resize(count);
    mesh.seam.resize(count);
    std::map<std::array<int,3>,std::uint16_t> weld;
    for (std::size_t i=0; i<count; ++i) {
        const auto p = mesh.rest[i];
        auto cell = [](float v) {return static_cast<int>(std::round(v*10000));};
        const std::array key{cell(p.x),cell(p.y),cell(p.z)};
        auto [it,created] = weld.try_emplace(key,static_cast<std::uint16_t>(i));
        mesh.seam[i] = it->second;
    }
    mesh.boundary.assign(count,0);
    std::vector<Index> edges;
    edges.reserve(mesh.surface.triangles.size()*3);
    for (auto [a,b,c]:mesh.surface.triangles) {
        const auto i=mesh.seam[a],j=mesh.seam[b],k=mesh.seam[c];
        if (i==j || j==k || k==i) continue;
        const auto corner=[&](std::uint16_t v,std::uint16_t w,std::uint16_t u) {
            edges.push_back((Index{std::min(v,w)}<<16)|std::max(v,w));
            mesh.neighbors[v].push_back(w);
            mesh.neighbors[v].push_back(u);
        };
        corner(i,j,k);
        corner(j,k,i);
        corner(k,i,j);
    }
    std::ranges::sort(edges);
    for (std::size_t start=0;start<edges.size();) {
        const auto edge=edges[start];
        auto end=start+1;
        while (end<edges.size() && edges[end]==edge) ++end;
        if (end==start+1) {
            mesh.boundary[edge>>16]=1;
            mesh.boundary[edge&65535U]=1;
        }
        start=end;
    }
}

// A head may contain thousands of points. Partition the welded vertex IDs
// once as a k-d tree to find reflected neighbors without an all-pairs scan.
using Vertices = std::span<std::uint16_t>;
float coordinate(Vec3 p,unsigned axis) {return axis==0 ? p.x : axis==1 ? p.y : p.z;}

void partition(Vertices ids,std::span<const Vec3> points,unsigned axis=0)
{
    if (ids.size()<2) return;
    const auto mid=ids.size()/2;
    std::nth_element(ids.begin(),ids.begin()+mid,ids.end(),[&](auto i,auto j) {
        const auto x=coordinate(points[i],axis),y=coordinate(points[j],axis);
        return x==y ? i<j : x<y;
    });
    partition(ids.first(mid),points,(axis+1)%3);
    partition(ids.subspan(mid+1),points,(axis+1)%3);
}

void nearest(Vertices ids,std::span<const Vec3> points,Vec3 target,
    float& distance2,std::uint16_t& best,std::uint16_t exclude=Mesh::unpaired,unsigned axis=0)
{
    if (ids.empty()) return;
    const auto mid=ids.size()/2;
    const auto i=ids[mid];
    const auto delta=target-points[i];
    const auto d2=squared(delta);
    if (i!=exclude && (d2<distance2 || (d2==distance2 && i<best))) {
        distance2=d2;
        best=i;
    }
    const auto split=coordinate(delta,axis);
    auto nearSide=ids.first(mid),farSide=ids.subspan(mid+1);
    if (split>0) std::swap(nearSide,farSide);
    nearest(nearSide,points,target,distance2,best,exclude,(axis+1)%3);
    if (split*split<=distance2) nearest(farSide,points,target,distance2,best,exclude,(axis+1)%3);
}

float median(std::vector<float>& values)
{
    auto middle=values.begin()+values.size()/2;
    std::nth_element(values.begin(),middle,values.end());
    return *middle;
}

// A small tilt in the stock head's center plane is enough to shift a
// high-density nose by a vertex. Estimate the plane from widely separated
// reciprocal matches. Closely spaced nostrils are poor orientation anchors.
MirrorPlane fitPlane(Vertices ids,std::span<const Vec3> points)
{
    float width=0;
    for (auto i:ids) width=std::max(width,std::abs(points[i].x));
    if (width<1.e-5F) return {};
    std::vector<Vec3> normals,centers;
    std::vector<float> y,z,offsets;
    const MirrorPlane initial;
    for (auto i:ids) {
        if (points[i].x<0.6F*width) continue;
        auto j=Mesh::unpaired;
        auto d2=0.01F*width*width;
        nearest(ids,points,initial.point(points[i]),d2,j);
        if (j==Mesh::unpaired) continue;
        auto back=Mesh::unpaired;
        d2=0.01F*width*width;
        nearest(ids,points,initial.point(points[j]),d2,back);
        if (back!=i) continue;
        const auto n=unit(points[i]-points[j]);
        normals.push_back(n);
        centers.push_back((points[i]+points[j])*0.5F);
        y.push_back(n.y/n.x);
        z.push_back(n.z/n.x);
    }
    // Small parts and one-sided or irregular meshes retain the X plane.
    if (normals.size()<12) return {};
    const auto normal=unit({1,median(y),median(z)});
    for (auto center:centers) offsets.push_back(dot(center,normal));
    const MirrorPlane plane{normal,median(offsets)};
    std::size_t support=0;
    for (std::size_t i=0;i<centers.size();++i) {
        if (squared(normals[i]-normal)<0.005F*0.005F &&
            std::abs(plane.distance(centers[i]))<width*0.004F) ++support;
    }
    return support*5>=normals.size()*3 ? plane : initial;
}

void pairMirrors(Mesh& mesh,std::span<const Vec3> points)
{
    std::vector<std::uint16_t> ids;
    for (std::size_t i=0;i<points.size();++i)
        if (!mesh.neighbors[i].empty()) ids.push_back(static_cast<std::uint16_t>(i));
    partition(ids,points);
    mesh.plane=fitPlane(ids,points);
    std::vector<std::uint16_t> candidates(points.size(),Mesh::unpaired);
    std::vector<float> spacingAt(points.size());
    for (const auto i:ids) {
        const auto lateral=mesh.plane.distance(points[i]);
        if (lateral==0) {
            candidates[i]=i;
            continue;
        }
        // Head templates aren't exactly symmetric. Limit the search to half
        // the local edge spacing so a missing partner doesn't grab a distant
        // vertex. Only accept self matches very close to the symmetry plane.
        const auto& adjacent=mesh.neighbors[i];
        float spacing=0;
        for (const auto j:adjacent) spacing+=std::sqrt(squared(points[i]-points[j]));
        spacing/=float(adjacent.size());
        if (spacing==0) continue;
        spacingAt[i]=spacing;
        auto d2=spacing*spacing*0.25F;
        nearest(ids,points,mesh.plane.point(points[i]),d2,candidates[i]);
        const auto j=candidates[i];
        if (j==Mesh::unpaired) continue;
        if (i==j ? std::abs(lateral)>0.05F*spacing : lateral*mesh.plane.distance(points[j])>=0)
            candidates[i]=Mesh::unpaired;
    }
    // Require reciprocal matches. The map stays fixed across all strokes,
    // imports and undo operations, including prior asymmetric sculpt edits.
    mesh.mirror.assign(points.size(),Mesh::unpaired);
    for (const auto i:ids) {
        const auto j=candidates[i];
        if (j!=Mesh::unpaired && candidates[j]==i) mesh.mirror[i]=j;
    }

    // Dense nostrils can have two points nearest to a single counterpart.
    // Try the remaining points without stealing an established pair. Require
    // two independently matched neighbors before bridging a wider gap.
    std::vector<std::uint16_t> remaining;
    for (auto i:ids) if (mesh.mirror[i]==Mesh::unpaired && spacingAt[i]>0) remaining.push_back(i);
    partition(remaining,points);
    for (auto i:remaining) {
        auto& candidate=candidates[i];
        candidate=Mesh::unpaired;
        const auto lateral=mesh.plane.distance(points[i]);
        const auto radius=0.8F*spacingAt[i];
        auto d2=radius*radius;
        std::uint16_t j=Mesh::unpaired;
        const bool centered=std::abs(lateral)<=0.12F*spacingAt[i];
        nearest(remaining,points,mesh.plane.point(points[i]),d2,j,centered ? Mesh::unpaired : i);
        if (j==Mesh::unpaired || (i!=j && lateral*mesh.plane.distance(points[j])>=0)) continue;
        const auto& other=mesh.neighbors[j];
        if (other.size()>64) continue;
        auto anchor=Mesh::unpaired;
        for (auto k:mesh.neighbors[i]) {
            const auto opposite=mesh.mirror[k];
            if (k==anchor || opposite==Mesh::unpaired || std::ranges::find(other,opposite)==other.end()) continue;
            if (anchor!=Mesh::unpaired) {candidate=j;break;}
            anchor=k;
        }
    }
    for (auto i:remaining) {
        const auto j=candidates[i];
        if (j!=Mesh::unpaired && candidates[j]==i) mesh.mirror[i]=j;
    }
}

}  // namespace

float MirrorPlane::distance(Vec3 p) const {return dot(p,normal)-offset;}
Vec3 MirrorPlane::point(Vec3 p) const {return p-normal*(2*distance(p));}
Vec3 MirrorPlane::vector(Vec3 d) const {return d-normal*(2*dot(d,normal));}
Vec3 MirrorPlane::tangent(Vec3 d) const {return d-normal*dot(d,normal);}

Vec3 Basis::vector(Vec3 p) const {return x*p.x+y*p.y+z*p.z;}
Vec3 Basis::localVector(Vec3 p) const
{
    // Skyrim transforms have orthogonal axes and uniform scale.
    return {dot(x,p)/squared(x),dot(y,p)/squared(y),dot(z,p)/squared(z)};
}
Vec3 Basis::transform(Vec3 p) const {return origin+vector(p);}
Vec3 Basis::inverse(Vec3 p) const {return localVector(p-origin);}
bool Basis::valid() const
{
    if (!finite(origin) || !finite(x,100) || !finite(y,100) || !finite(z,100)) return false;
    if (std::min({squared(x),squared(y),squared(z)}) < 0.000001F) return false;
    return std::abs(dot(unit(x),unit(y))) < 0.001F && std::abs(dot(unit(x),unit(z))) < 0.001F &&
        std::abs(dot(unit(y),unit(z))) < 0.001F;
}

float Camera::scale() const {return float(height)/(2*radius*std::tan(fov*0.00872664626F));}
Basis Camera::axes() const
{
    return {orientation(orbit, {1,0,0}), orientation(orbit, {0,0,1}),
        orientation(orbit, {0,1,0}), target};
}
Vec3 Camera::project(Vec3 point) const
{
    auto p = axes().inverse(point);
    const auto zoom=scale()*radius/std::max(1.e-5F,radius+p.y);
    return {float(width)*0.5F + (p.x-pan.x)*zoom,float(height)*0.5F - (p.z-pan.y)*zoom,p.y};
}
Vec3 Camera::plane(Point screen,float depth) const
{
    const auto factor=(radius+depth)/(scale()*radius);
    return axes().transform({(screen.x-float(width)*0.5F)*factor+pan.x,depth,
        (float(height)*0.5F-screen.y)*factor+pan.y});
}

void Mesh::rebuild()
{
    normals.assign(surface.points.size(),{});
    for (auto [i,j,k] : surface.triangles) {
        const auto a = surface.points[i];
        const auto n = cross(surface.points[j]-a,surface.points[k]-a);
        if (squared(n)<=1.e-16F) continue;
        const auto face=unit(n);
        for (auto v : {i,j,k}) normals[seam[v]] = normals[seam[v]] + face;
    }
    for (std::size_t i=0; i<normals.size(); ++i) normals[i] = unit(normals[seam[i]]);
    ++revision;
}

SculptHost Mesh::offsets() const
{
    SculptHost result;
    result.vertices = static_cast<Index>(rest.size());
    Index retained{};
    for (Index i=0; i<result.vertices; ++i) {
        if (usesOriginal(i)) {
            ++retained;
            result.offsets.emplace(i,original[i].delta);
            continue;
        }
        const auto offset = surface.basis.localVector(surface.points[i]-rest[i]);
        if (squared(offset) > 1.e-12F) result.offsets.emplace(i,offset);
    }
    if (retained && retained==originalsWithoutCount && result.offsets.size()==retained) result.vertices=0;
    return result;
}

float Brush::influence(float distance) const
{
    if (!(distance>=0 && distance<=radius) || !(radius>0)) return 0;
    const auto t=1.0-std::clamp(double(falloff),0.,1.)*double(distance)/double(radius);
    return static_cast<float>(t*t*(3-2*t));
}

Editor::Editor(Settings settings) : settings_(std::move(settings))
{
    for (std::size_t i=0;i<brushes_.size();++i) {
        const auto& b=settings_.brushes[i];
        brushes_[i]={b.radius.value,b.strength.value,b.falloff.value,true};
    }
    view_.width=settings_.width;
    view_.height=settings_.height;
    view_.fov=settings_.fov;
}

bool Editor::add(Surface surface,const SculptHost* initial)
{
    const auto count = surface.points.size();
    if (!history_.empty() || !layerParts_.empty() || gesture_ != Gesture::none || meshes_.size() >= maxMeshes ||
        count < 3 || count > 65535 || count + totalPoints_ > maxPoints || surface.triangles.empty() ||
        surface.triangles.size() > maxTriangles-totalFaces_ || !surface.basis.valid() ||
        (!surface.uv.empty() && surface.uv.size() != count) ||
        (!surface.mirrorReference.empty() && surface.mirrorReference.size() != count)) return false;
    for (auto point : surface.points) if (!finite(point)) return false;
    for (auto point : surface.mirrorReference) if (!finite(point)) return false;
    for (auto uv : surface.uv) if (!std::isfinite(uv.u) || !std::isfinite(uv.v)) return false;
    for (const auto& t : surface.triangles) for (auto i : t) if (i >= count) return false;
    if (surface.host.empty()) surface.morphable = false;
    if (surface.morphable) {
        const auto host = face::pathKey(surface.host);
        for (const auto& other : meshes_) {
            if (other.surface.morphable && face::pathKey(other.surface.host) == host) surface.morphable = false;
        }
    }
    if (!surface.morphable) surface.locked = true;
    Mesh mesh;
    mesh.rest = surface.points;
    if (initial && surface.morphable) {
        if ((initial->vertices && initial->vertices != count) ||
            (!initial->offsets.empty() && initial->offsets.rbegin()->first >= count)) return false;
        if (!initial->offsets.empty()) mesh.original.resize(count);
        if (!initial->vertices) mesh.originalsWithoutCount=static_cast<Index>(initial->offsets.size());
        for (const auto& [i,d] : initial->offsets) {
            if (!finite(d,1000)) return false;
            mesh.original[i]={d,true};
            mesh.rest[i] = surface.points[i] - surface.basis.vector(d);
            if (!finite(mesh.rest[i])) return false;
        }
    }
    mesh.masked.assign(count,0);
    const auto reference=std::move(surface.mirrorReference);
    mesh.surface = std::move(surface);
    topology(mesh);
    if (mesh.surface.morphable) pairMirrors(mesh,reference.empty() ? mesh.rest : reference);
    mesh.rebuild();
    totalPoints_ += static_cast<Index>(count);
    totalFaces_ += static_cast<Index>(mesh.surface.triangles.size());
    if (initial && mesh.surface.morphable)
        expected_.emplace(static_cast<Index>(meshes_.size()),*initial);
    meshes_.push_back(std::move(mesh));
    return true;
}

void Editor::frame()
{
    if (meshes_.empty()) return;
    auto it = std::ranges::find_if(meshes_,[](const Mesh& m) {return m.surface.primary;});
    if (it == meshes_.end()) it = meshes_.begin();
    const auto& points = it->surface.points;
    Vec3 min = points.front(), max = min;
    for (auto p : points) {
        min.x = std::min(min.x,p.x); min.y = std::min(min.y,p.y); min.z = std::min(min.z,p.z);
        max.x = std::max(max.x,p.x); max.y = std::max(max.y,p.y); max.z = std::max(max.z,p.z);
    }
    view_ = {};
    view_.width=settings_.width;
    view_.height=settings_.height;
    view_.fov=settings_.fov;
    const auto& d=settings_.offset;
    view_.target = (min+max)*0.5F-Vec3{d[0],d[1],d[2]};
    const auto aspect=float(view_.height)/float(view_.width);
    // Fit at the standard 45 degree FOV, retaining an explicit FOV change.
    const auto span=std::max((max.x-min.x)*aspect,max.z-min.z);
    view_.radius=std::clamp(1.54509668F*span+(max.y-min.y)*0.5F,1.F,200.F);
    hover_.reset();
}

std::optional<Hit> Editor::pick(Point screen,bool editableOnly) const
{
    if (!inside(view_,screen)) return {};
    const auto start=view_.plane(screen,-view_.radius);
    const auto forward=(view_.plane(screen)-start)*(1/view_.radius);
    auto first = cast(start, forward, editableOnly);
    if (!first || !editableOnly || !brush().mirror) return first;
    // Reflect the camera ray, not the hit point. The opposite cheek can
    // have a different depth or no geometry. Keep this stroke on one part.
    const auto& plane=meshes_[first->mesh].plane;
    const auto other = cast(plane.point(start), plane.vector(forward), true);
    if (other && other->mesh == first->mesh) first->opposite = other->point;
    return first;
}

std::optional<Hit> Editor::cast(Vec3 start, Vec3 forward, bool editableOnly) const
{
    std::optional<Hit> best;
    for (Index m=0; m<meshes_.size(); ++m) {
        const auto& mesh = meshes_[m];
        const auto& surface = mesh.surface;
        if (!surface.visible || (editableOnly && (surface.locked || !surface.morphable))) continue;
        for (const auto& [i,j,k] : surface.triangles) {
            const auto a = surface.points[i], u = surface.points[j]-a, v = surface.points[k]-a;
            const auto p = cross(forward,v);
            const auto det = dot(u,p);
            if (std::abs(det) < 1.e-9F) continue;
            const auto diff = start-a;
            const auto s = dot(diff,p)/det;
            if (s < -1.e-5F || s > 1.00001F) continue;
            const auto q = cross(diff,u);
            const auto t = dot(forward,q)/det;
            if (t < -1.e-5F || s+t > 1.00001F) continue;
            const auto depth = dot(v,q)/det;
            if (depth<1.F || depth>1000.F || (best && depth-view_.radius>=best->depth)) continue;
            const auto normal = unit(mesh.normals[i]*(1-s-t)+mesh.normals[j]*s+mesh.normals[k]*t);
            best = Hit{m,start+forward*depth,normal,depth-view_.radius,std::nullopt};
        }
    }
    return best;
}

bool Editor::configure(Index i,bool visible,bool locked,bool wire,Index rgb)
{
    if (i >= meshes_.size() || gesture_ != Gesture::none) return false;
    auto& mesh = meshes_[i].surface;
    mesh.visible = visible;
    mesh.locked = locked || !mesh.morphable;
    mesh.wireframe = wire;
    mesh.wireColor = rgb | 0xff000000U;
    hover_.reset();
    return true;
}
bool Editor::select(Index tool)
{
    if (gesture_ != Gesture::none || tool >= brushes_.size()) return false;
    if (brush().mirror != brushes_[tool].mirror) hover_.reset();
    tool_ = static_cast<Tool>(tool);
    return true;
}
bool Editor::setBrush(Index tool,Brush b)
{
    if (gesture_ != Gesture::none || tool >= brushes_.size()) return false;
    const auto& bounds=settings_.brushes[tool];
    if (!bounds.radius.contains(b.radius) || !std::isfinite(b.strength) || !std::isfinite(b.falloff)) return false;
    if (tool<2) {
        if (!bounds.strength.maximum) b.strength=0;
        if (!bounds.falloff.maximum) b.falloff=0;
    }
    if (!bounds.strength.contains(b.strength) || !bounds.falloff.contains(b.falloff)) return false;
    if (tool == static_cast<Index>(tool_) && b.mirror != brush().mirror) hover_.reset();
    brushes_[tool] = b;
    return true;
}
bool Editor::zoom(float radius)
{
    if (!(radius >= 1 && radius <= 200) || gesture_ == Gesture::paint) return false;
    hover_.reset();
    view_.radius = radius;
    return true;
}

bool Editor::point(Point screen)
{
    hover_ = pick(screen);
    return hover_.has_value();
}

std::vector<Editor::Handle> Editor::affected(const Hit& hit) const
{
    const auto& settings = brush();
    const auto& mesh = meshes_[hit.mesh];
    const auto& points = mesh.surface.points;
    std::vector<Handle> handles;
    const bool masking = tool_ == Tool::mask || tool_ == Tool::unmask;
    const auto radius2 = settings.radius*settings.radius;
    for (std::size_t i=0; i<points.size(); ++i) {
        if (!masking && mesh.masked[i]) continue;
        const auto root=mesh.seam[i];
        if (tool_==Tool::smooth && mesh.boundary[root]) continue;
        auto source=static_cast<std::uint16_t>(i);
        auto side=Side::primary;
        auto distance2=squared(points[i]-hit.point);
        if (settings.mirror) {
            if (mesh.neighbors[root].empty()) continue;
            const auto partner=mesh.mirror[root];
            if (partner!=Mesh::unpaired) {
                // Choose one source for both sides, even where the footprints
                // overlap at the nose. Break exact ties consistently toward +X.
                const auto a=squared(points[root]-hit.point);
                const auto b=squared(points[partner]-hit.point);
                const auto x=points[root].x,partnerX=points[partner].x;
                const bool preferPartner=x==partnerX ? partner<root : partnerX>x;
                source=(b<a || (a==b && preferPartner)) ? partner : root;
                distance2=std::min(a,b);
                if (root==partner) side=Side::midline;
                else if (root!=source) side=Side::paired;
            } else if (hit.opposite) {
                // A genuinely asymmetric part may have no corresponding
                // vertex. Keep the previous reflected-ray brush there.
                const auto b=squared(points[i]-*hit.opposite);
                if (b<distance2) {
                    side=Side::fallback;
                    distance2=b;
                }
            }
        }
        if (distance2 > radius2) continue;
        const auto weight=masking ? 1.F : settings.influence(std::sqrt(distance2));
        if (weight > 0) handles.push_back({static_cast<std::uint16_t>(i),source,weight,side});
    }
    return handles;
}

bool Editor::layerEditable() const
{
    const auto& layer=layers_[activeLayer_];
    return layer.visible && layer.opacity==100;
}

LayerResult Editor::modifyLayer(LayerOp op,Index index,Index value)
{
    if (meshes_.empty() || gesture_!=Gesture::none || index>=layers_.size()) return LayerResult::invalid;
    auto next=layers_;
    auto active=activeLayer_;
    switch (op) {
    case LayerOp::add:
        if (next.size()>=maxLayers || lastLayerId_==UINT32_MAX) return LayerResult::invalid;
        active=static_cast<Index>(next.size());
        next.push_back(Layer{lastLayerId_+1});
        break;
    case LayerOp::select:
        active=index;
        break;
    case LayerOp::visible:
        if (value>1) return LayerResult::invalid;
        next[index].visible=value!=0;
        break;
    case LayerOp::opacity:
        if (value>100) return LayerResult::invalid;
        next[index].opacity=value;
        break;
    case LayerOp::remove:
        if (next.size()==1) return LayerResult::invalid;
        next.erase(next.begin()+index);
        if (index<active || active==next.size()) --active;
        break;
    default:
        return LayerResult::invalid;
    }
    if (active==activeLayer_ && next==layers_) return LayerResult::unchanged;
    const auto id=layers_[index].id;
    if (!compose(op==LayerOp::select || op==LayerOp::add ? 0 : id,next)) return LayerResult::invalid;
    if (op==LayerOp::remove)
        for (auto& [part,data]:layerParts_) data.edits.erase(id);
    if (op==LayerOp::add) ++lastLayerId_;
    layers_.swap(next);
    activeLayer_=active;
    // Stroke entries contain absolute before/after points. They cannot be
    // replayed against a different composite or attributed to another layer.
    history_.clear();
    cursor_=-1;
    hover_.reset();
    ++revision_;
    return LayerResult::changed;
}

Editor::Contribution Editor::freeze(const LayerPart& part,const Mesh& mesh) const
{
    // Freeze only final edits relative to the unrounded sum of all the
    // other layers. Subtracting the displayed float would leave a phantom
    // offset after Clear over a fractional blend. Never consume undo here.
    const auto active=layers_[activeLayer_].id;
    auto current=part.edits.at(active);
    std::vector<std::pair<const Contribution*,double>> visible;
    for (const auto& layer:layers_) {
        if (layer.id==active || !layer.visible || !layer.opacity) continue;
        if (auto it=part.edits.find(layer.id);it!=part.edits.end())
            visible.emplace_back(&it->second,double(layer.opacity)/100.);
    }
    for (std::size_t i=0;i<part.opening.points.size();++i) {
        if (part.opening.original[i]!=mesh.usesOriginal(i)) current.replaced[i]=!mesh.usesOriginal(i);
        const auto before=part.opening.points[i],after=mesh.surface.points[i];
        if (before==after) continue;
        const auto base=part.base.points[i];
        double x=base.x,y=base.y,z=base.z;
        for (const auto& [edit,weight]:visible) {
            const auto& d=edit->offsets[i];
            x+=d[0]*weight;
            y+=d[1]*weight;
            z+=d[2]*weight;
        }
        auto& delta=current.offsets[i];
        if (before.x!=after.x) delta[0]=double(after.x)-x;
        if (before.y!=after.y) delta[1]=double(after.y)-y;
        if (before.z!=after.z) delta[2]=double(after.z)-z;
    }
    return current;
}

bool Editor::composite(Shape& out,const LayerPart& part,const Mesh& mesh,
    std::span<const Layer> layers,Index active,const Contribution* draft)
{
    out=part.base;
    std::vector<std::pair<const Contribution*,double>> visible;
    for (const auto& layer:layers) {
        if (!layer.visible || !layer.opacity) continue;
        if (layer.id==active && draft) visible.emplace_back(draft,double(layer.opacity)/100.);
        else if (auto it=part.edits.find(layer.id);it!=part.edits.end())
            visible.emplace_back(&it->second,double(layer.opacity)/100.);
    }
    for (std::size_t i=0;i<out.points.size();++i) {
        auto& p=out.points[i];
        double x=p.x,y=p.y,z=p.z;
        bool original=out.original[i];
        for (const auto& [edit,weight]:visible) {
            const auto& d=edit->offsets[i];
            x+=d[0]*weight;
            y+=d[1]*weight;
            z+=d[2]*weight;
            if (edit->replaced[i]) original=false;
        }
        p={float(x),float(y),float(z)};
        const bool atBase=p==part.base.points[i];
        if (!atBase && (!finite(p) || !finite(mesh.surface.basis.localVector(p-mesh.rest[i]),1000)))
            return false;
        out.original[i]=original && atBase;
    }
    return true;
}

bool Editor::compose(Index changed,std::span<const Layer> layers)
{
    // Validate every affected host before changing even one. Two layers
    // can cancel each other but exceed the offset limit when shown alone.
    std::map<Index,Shape> updates;
    std::map<Index,Contribution> frozen;
    const auto active=layers_[activeLayer_].id;
    for (const auto& [index,part]:layerParts_) {
        const auto& m=meshes_[index];
        const Contribution* draft=nullptr;
        if (!part.opening.points.empty()) draft=&frozen.emplace(index,freeze(part,m)).first->second;
        if (!part.edits.contains(changed)) continue;
        Shape shape;
        if (!composite(shape,part,m,layers,active,draft)) return false;
        bool different=shape.points!=m.surface.points;
        for (std::size_t i=0;!different && i<m.original.size();++i)
            different=shape.original[i]!=m.usesOriginal(i);
        if (different) updates.emplace(index,std::move(shape));
    }
    for (auto& [index,edit]:frozen) {
        auto& part=layerParts_.at(index);
        part.edits.at(active)=std::move(edit);
        part.opening={};
    }
    for (auto& [index,shape]:updates) {
        auto& m=meshes_[index];
        m.surface.points.swap(shape.points);
        for (std::size_t i=0;i<m.original.size();++i) m.original[i].active=shape.original[i];
        m.rebuild();
        touched_.insert(index);
        pending_.insert(index);
    }
    if (!updates.empty()) ++activity_.geometry;
    return true;
}

void Editor::start(Index mesh,bool geometry)
{
    active_ = mesh;
    changes_.clear();
    const auto& m=meshes_[mesh];
    const auto count=m.surface.points.size();
    marked_.assign(count,-1);
    if (!geometry) return;
    // Allocate per part on its first geometry edit, never for the other
    // captured meshes, a mask, or an empty layer.
    auto& part=layerParts_[mesh];
    if (part.opening.points.empty()) {
        Shape initial;
        initial.points=m.surface.points;
        initial.original.resize(count);
        for (std::size_t i=0;i<count;++i) initial.original[i]=m.usesOriginal(i);
        if (part.base.points.empty()) part.base=initial;
        part.opening=std::move(initial);
    }
    auto& edits=part.edits;
    const auto id=layers_[activeLayer_].id;
    if (!edits.contains(id)) {
        Contribution data;
        data.offsets.resize(count);
        data.replaced.resize(count);
        edits.emplace(id,std::move(data));
    }
}

void Editor::remember(std::uint16_t i)
{
    if (marked_[i] != -1) return;
    const auto& mesh = meshes_[active_];
    const auto p = mesh.surface.points[i];
    marked_[i] = static_cast<int>(changes_.size());
    const bool masked=mesh.masked[i]!=0, original=mesh.usesOriginal(i);
    changes_.push_back({i,masked,masked,original,original,p,p});
}

bool Editor::paint(const Hit& hit)
{
    if (hit.mesh != active_) return false;
    auto& mesh = meshes_[active_];
    const auto& settings = brush();
    auto& points = mesh.surface.points;
    auto scope = affected(hit);
    if (scope.empty()) return false;
    std::vector<Vec3> next;
    if (tool_ == Tool::smooth) next = points;
    // Paired vertices share one source normal, even if the two sides have
    // different triangle diagonals. Only unmatched vertices use a second
    // brush direction. Protected targets never receive an edit.
    Vec3 directions[2]{};
    if (tool_==Tool::inflate || tool_==Tool::deflate) {
        for (const auto& h:scope) {
            if (settings.mirror && h.i!=mesh.seam[h.i]) continue;
            if (h.side==Side::paired && !mesh.masked[h.source]) continue;
            auto& direction=directions[h.side==Side::fallback];
            direction=direction+mesh.normals[h.source];
        }
        for (auto& dir:directions) if (squared(dir)>1.e-16F) dir=unit(dir);
    }
    // Average adjacent face centroids in a snapshot so welded seams stay closed.
    for (const auto& [i,source,weight,side] : scope) {
        remember(i);
        if (tool_ == Tool::mask || tool_ == Tool::unmask) {
            mesh.masked[i] = tool_ == Tool::mask ? 1 : 0;
            continue;
        }
        const auto amount = settings.strength*weight;
        Vec3 shift;
        if (tool_ == Tool::smooth) {
            const auto& adjacent = mesh.neighbors[mesh.seam[source]];
            if (adjacent.empty()) continue;
            Vec3 sum{};
            for (auto n : adjacent) sum = sum+points[n];
            const auto center=(points[source]+sum*(2.F/float(adjacent.size())))*(1.F/3.F);
            shift=(center-points[source])*amount;
        } else {
            const auto sign = tool_ == Tool::deflate ? -1.F : 1.F;
            shift=directions[side==Side::fallback]*(sign*amount);
        }
        // Reflect only the new displacement, preserving any existing asymmetry.
        if (side==Side::paired) shift=mesh.plane.vector(shift);
        if (side==Side::midline) shift=mesh.plane.tangent(shift);
        const auto value=points[i]+shift;
        if (!finite(mesh.surface.basis.localVector(value-mesh.rest[i]),1000)) continue;
        if (tool_ == Tool::smooth) next[i] = value;
        else points[i] = value;
    }
    if (tool_ == Tool::smooth) points.swap(next);
    if (tool_ == Tool::mask || tool_ == Tool::unmask) ++mesh.revision;
    else mesh.rebuild();
    return true;
}

void Editor::move(Point screen)
{
    auto& mesh = meshes_[active_];
    // The original Move brush scales the displacement in viewport pixels.
    // Depth affects picking, while the same drag has the same strength at
    // every zoom. Use the initial press so successive events do not stack.
    const auto offset = view_.axes().vector({screen.x-origin_.x, 0, origin_.y-screen.y});
    for (const auto& h : handles_) {
        const auto i=h.i;
        remember(i);
        const auto& before = changes_[marked_[i]].before;
        auto shift = h.side==Side::paired || h.side==Side::fallback ? mesh.plane.vector(offset) : offset;
        if (h.side==Side::midline) shift=mesh.plane.tangent(shift);
        const auto next = before + shift*(h.weight*brush().strength);
        if (finite(mesh.surface.basis.localVector(next-mesh.rest[i]),1000)) mesh.surface.points[i] = next;
    }
    mesh.rebuild();
}

bool Editor::begin(Gesture kind,Point screen)
{
    if (gesture_ != Gesture::none || kind == Gesture::none || !inside(view_,screen)) return false;
    origin_ = last_ = screen;
    orbitStart_ = view_.orbit;
    panStart_ = view_.pan;
    hover_.reset();
    if (kind == Gesture::paint) {
        const bool geometry=tool_!=Tool::mask && tool_!=Tool::unmask;
        if (geometry && !layerEditable()) return false;
        anchor_ = hover_ = pick(screen);
        if (!anchor_) return false;
        start(anchor_->mesh,geometry);
        if (tool_ == Tool::move) handles_ = affected(*anchor_);
        else paint(*anchor_);
    }
    gesture_ = kind;
    return true;
}

bool Editor::drag(Gesture kind,Point screen, Sampling sampling)
{
    if (!validPoint(screen) || kind == Gesture::none || gesture_ != kind) return false;
    const float dx = screen.x-last_.x, dy = screen.y-last_.y;
    if (!dx && !dy && (kind != Gesture::paint || sampling == Sampling::interpolate)) return true;
    if (kind == Gesture::rotate) {
        view_.orbit = turn(orbitStart_, ballPoint(view_, origin_), ballPoint(view_, screen));
    } else if (kind == Gesture::pan) {
        // The configured displacement moves the camera's look-at point.
        // Use the original press to avoid drift and recover after clamping.
        view_.pan.x = std::clamp(panStart_.x+(screen.x-origin_.x)*settings_.panSpeed,-1000.F,1000.F);
        view_.pan.y = std::clamp(panStart_.y-(screen.y-origin_.y)*settings_.panSpeed,-1000.F,1000.F);
    } else {
        if (!inside(view_,screen)) return false;
        if (tool_ == Tool::move) {
            move(screen);
            hover_ = anchor_;
            const auto shift = view_.plane(screen,anchor_->depth)-view_.plane(origin_,anchor_->depth);
            hover_->point = anchor_->point + shift;
            if (anchor_->opposite) hover_->opposite = *anchor_->opposite + meshes_[active_].plane.vector(shift);
        } else if (sampling == Sampling::single) {
            hover_ = pick(screen);
            if (hover_) paint(*hover_);
        } else {
            const auto spacing = std::max(2.F,brush().radius*view_.scale()*0.35F);
            const int samples = std::clamp(int(std::ceil(std::hypot(dx,dy)/spacing)),1,12);
            for (int i=1; i<=samples; ++i) {
                const auto t = float(i)/float(samples);
                hover_ = pick({last_.x+t*dx,last_.y+t*dy});
                if (hover_) paint(*hover_);
            }
        }
    }
    last_ = screen;
    return true;
}

Editor::Result Editor::commit(Kind kind)
{
    auto& m = meshes_[active_];
    for (auto& d : changes_) {
        d.after = m.surface.points[d.i];
        d.newMask = m.masked[d.i]!=0;
        // Clear is an explicit edit even if the original offset was too
        // small to change this point at the mesh's current precision.
        if (d.wasOriginal && (d.before!=d.after || kind==Kind::clearSculpt)) {
            d.isOriginal=false;
            m.original[d.i].active=false;
        }
    }
    std::erase_if(changes_,[](const Delta& d) {
        return d.oldMask==d.newMask && d.before==d.after && d.wasOriginal==d.isOriginal;
    });
    marked_.clear();
    if (changes_.empty()) return {};
    history_.resize(cursor_+1);
    if (history_.size() == limit) history_.erase(history_.begin());
    cursor_ = static_cast<int>(history_.size());
    Action a{cursor_,active_,static_cast<Index>(changes_.size()),kind,tool_,kind == Kind::stroke && brush().mirror};
    if (a.geometry()) {
        touched_.insert(active_);
        pending_.insert(active_);
        ++revision_;
        ++activity_.geometry;
        if (a.mirror) ++activity_.mirrored;
    } else ++activity_.masks;
    history_.push_back({a,std::move(changes_)});
    return a;
}

Editor::Result Editor::end(Gesture kind)
{
    if (gesture_ != kind || kind == Gesture::none) return {};
    gesture_ = Gesture::none;
    anchor_.reset();
    handles_.clear();
    return kind == Gesture::paint ? commit(Kind::stroke) : Result{};
}

Editor::Result Editor::clear(Index index,bool mask)
{
    if (index >= meshes_.size() || gesture_ != Gesture::none || !meshes_[index].surface.morphable) return {};
    if (!mask && !layerEditable()) return {};
    start(index,!mask);
    auto& mesh = meshes_[index];
    for (std::size_t i=0; i<mesh.rest.size(); ++i) {
        if (mask ? mesh.masked[i] == 0 : mesh.surface.points[i] == mesh.rest[i] && !mesh.usesOriginal(i)) continue;
        remember(static_cast<std::uint16_t>(i));
        if (mask) mesh.masked[i] = 0;
        else mesh.surface.points[i] = mesh.rest[i];
    }
    mesh.rebuild();
    return commit(mask ? Kind::clearMask : Kind::clearSculpt);
}

bool Editor::canImport(Index index,std::span<const Vec3> points) const
{
    if (index >= meshes_.size() || gesture_ != Gesture::none || !layerEditable()) return false;
    const auto& mesh = meshes_[index];
    if (!mesh.surface.morphable || points.size() != mesh.rest.size()) return false;
    for (std::size_t i=0; i<points.size(); ++i) {
        if (!finite(points[i]) || !finite(mesh.surface.basis.localVector(points[i]-mesh.rest[i]),1000)) return false;
    }
    return true;
}

Editor::Result Editor::importMesh(Index index,std::span<const Vec3> points)
{
    if (!canImport(index,points)) return {};
    auto& mesh = meshes_[index];
    start(index,true);
    for (std::size_t i=0; i<points.size(); ++i) {
        if (mesh.masked[i] || mesh.surface.points[i] == points[i]) continue;
        remember(static_cast<std::uint16_t>(i));
        mesh.surface.points[i] = points[i];
    }
    mesh.rebuild();
    return commit(Kind::importMesh);
}

void Editor::apply(const Change& c,bool after)
{
    auto& mesh = meshes_[c.action.mesh];
    if (c.action.geometry()) {
        pending_.insert(c.action.mesh);
        ++revision_;
    }
    for (const auto& d : c.deltas) {
        mesh.surface.points[d.i] = after ? d.after : d.before;
        mesh.masked[d.i] = after ? d.newMask : d.oldMask;
        if (d.wasOriginal!=d.isOriginal) mesh.original[d.i].active=after ? d.isOriginal : d.wasOriginal;
    }
    mesh.rebuild();
}
int Editor::goTo(int action)
{
    if (gesture_ != Gesture::none || action < -1 || action >= int(history_.size())) return cursor_;
    if (cursor_>action) activity_.backwards+=cursor_-action;
    if (cursor_<action) activity_.forwards+=action-cursor_;
    while (cursor_ > action) apply(history_[cursor_--],false);
    while (cursor_ < action) apply(history_[++cursor_],true);
    hover_.reset();
    return cursor_;
}

int Editor::undo()
{
    return gesture_==Gesture::none && cursor_>=0 ? goTo(cursor_-1) : -1;
}

int Editor::redo()
{
    return gesture_==Gesture::none && static_cast<std::size_t>(cursor_+1)<history_.size() ?
        goTo(cursor_+1) : -1;
}

int Editor::seek(int action)
{
    // The original movie seeks by repeated undo/redo. An overshoot reaches
    // the end and returns -1 for the unsuccessful step. Bound the work.
    if (gesture_!=Gesture::none) return -1;
    const int last=static_cast<int>(history_.size())-1;
    const int target=std::clamp(action,-1,last);
    goTo(target);
    return target==action ? cursor_ : -1;
}

Editor::Publication Editor::prepare() const
{
    Publication batch;
    batch.owner_=this;
    batch.revision_=revision_;
    for (const auto index:pending_) {
        const auto& mesh=meshes_[index];
        batch.hosts_.emplace(face::pathKey(mesh.surface.host),index);
        auto next=mesh.offsets();
        if (!next.offsets.empty()) {
            batch.next_.emplace(index,next);
            batch.writes_.emplace(mesh.surface.host,std::move(next));
        }
    }
    return batch;
}

bool Editor::publish(Publication& batch,AppearanceData& look)
{
    if (batch.owner_!=this || batch.revision_!=revision_ || batch.hosts_.size()!=pending_.size() ||
        gesture_!=Gesture::none) return false;
    batch.owner_=nullptr;
    if (pending_.empty()) return true;
    std::map<Index,decltype(look.sculpt)::iterator> current;
    for (auto it=look.sculpt.begin();it!=look.sculpt.end();++it) {
        const auto key=batch.hosts_.find(face::pathKey(it->first));
        if (key!=batch.hosts_.end() && !current.emplace(key->second,it).second)
            return false;  // Two spellings of one host are ambiguous.
    }
    for (const auto index:pending_) {
        const auto old=expected_.find(index);
        const auto live=current.find(index);
        if ((old==expected_.end())!=(live==current.end()) ||
            (old!=expected_.end() && old->second!=live->second->second)) return false;
    }
    // Transfer prepared nodes only after checking the last host. Keep the
    // caller's other parts, body values and material changes intact.
    for (const auto& [index,it]:current) look.sculpt.erase(it);
    look.sculpt.merge(batch.writes_);
    for (const auto index:pending_) expected_.erase(index);
    expected_.merge(batch.next_);
    pending_.clear();
    ++revision_;
    return true;
}

void Editor::write(AppearanceData& look) const
{
    for (auto index : touched_) {
        const auto& mesh = meshes_[index];
        const auto host = face::pathKey(mesh.surface.host);
        std::erase_if(look.sculpt,[&](const auto& pair) {return face::pathKey(pair.first) == host;});
        auto result = mesh.offsets();
        if (!result.offsets.empty()) look.sculpt.emplace(mesh.surface.host,std::move(result));
    }
}

}  // namespace orm::sculpt
