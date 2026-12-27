// SPDX-License-Identifier: GPL-3.0-or-later
#include "obm/WeightPair.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <iterator>
#include <map>
#include <set>

namespace obm {
namespace {
using Index=std::uint16_t;
using Face=std::array<Index,3>;
using Faces=std::vector<Face>;
using UV=std::uint32_t; // packed half coordinates

Face oriented(Index a,Index b,Index c)
{
    return std::min({Face{a,b,c},Face{b,c,a},Face{c,a,b}});
}

Faces sorted(std::span<const Index> indices,std::span<const Index> order={})
{
    Faces result;
    result.reserve(indices.size()/3);
    auto vertex=[&](std::size_t i) {
        const auto v=indices[i];
        if (order.empty()) return v;
        if (v>=order.size() || order[v]>=order.size()) throw Error("Invalid remapped vertex");
        return order[v];
    };
    for (std::size_t i=0;i<indices.size();i+=3)
        result.push_back(oriented(vertex(i),vertex(i+1),vertex(i+2)));
    std::ranges::sort(result);
    return result;
}

std::vector<UV> coordinates(const WeightMesh& mesh)
{
    const auto& l=mesh.format.layout();
    if (!l.hasUV || l.uvOffset>l.stride-4) throw WeightMismatch("No UVs to match weight meshes");
    std::vector<UV> result(l.vertices);
    for (std::size_t i=0;i<l.vertices;++i) {
        Index u,v;
        const auto* p=mesh.vertices.data()+i*l.stride+l.uvOffset;
        std::memcpy(&u,p,2);
        std::memcpy(&v,p+2,2);
        if ((u&0x7C00)==0x7C00 || (v&0x7C00)==0x7C00) throw Error("Nonfinite weight UV");
        if (u==0x8000) u=0;
        if (v==0x8000) v=0;
        result[i]=(UV(u)<<16)|v;
    }
    return result;
}

int winding(const std::vector<UV>& uv,const Face& f)
{
    auto point=[&](Index vertex) {
        const auto packed=uv[vertex];
        return std::array<double,2>{halfToFloat(static_cast<Index>(packed>>16)),
                                   halfToFloat(static_cast<Index>(packed))};
    };
    const auto a=point(f[0]),b=point(f[1]),c=point(f[2]);
    const auto area=(b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0]);
    return (area>0)-(area<0);
}

// For a small changed patch, prove that its outer edges form one simple
// directed loop. All triangles must have the same nonzero winding. Together
// with a matched vertex set and edge cancellation this also permits a
// concave boundary and interior vertices without accepting holes.
struct Patch {
    int sign;
    std::vector<Index> vertices;
    std::vector<Index> loop;
    auto operator<=>(const Patch&) const=default;
};

bool simple(const std::vector<Index>& loop,const std::vector<UV>& uv)
{
    const auto n=loop.size();
    for (std::size_t i=0;i<n;++i) {
        const auto a=loop[i],b=loop[(i+1)%n];
        if (!winding(uv,{a,b,loop[(i+2)%n]})) return false;
        for (std::size_t j=i+2;j<n;++j) {
            const auto c=loop[j],d=loop[(j+1)%n];
            if (a==d) continue;
            if (winding(uv,{a,b,c})*winding(uv,{a,b,d})<=0 &&
                winding(uv,{c,d,a})*winding(uv,{c,d,b})<=0) return false;
        }
    }
    return true;
}

using Polygons=std::vector<Patch>;
Polygons boundaries(const Faces& faces,const std::vector<UV>& uv)
{
    std::map<std::pair<Index,Index>,std::size_t> edge;
    for (std::size_t i=0;i<faces.size();++i)
        for (unsigned j=0;j<3;++j)
            if (!edge.emplace(std::pair{faces[i][j],faces[i][(j+1)%3]},i).second) return {};
    Polygons result;
    std::vector<bool> visited(faces.size());
    for (std::size_t start=0;start<faces.size();++start) {
        if (visited[start]) continue;
        const auto sign=winding(uv,faces[start]);
        if (!sign) return {};
        std::vector<std::size_t> component{start};
        visited[start]=true;
        std::map<Index,Index> outside;
        std::set<Index> vertices;
        for (std::size_t i=0;i<component.size();++i) {
            const auto& face=faces[component[i]];
            if (component.size()>62 || winding(uv,face)!=sign) return {};
            for (unsigned j=0;j<3;++j) {
                const auto a=face[j],b=face[(j+1)%3];
                vertices.insert(a);
                const auto other=edge.find({b,a});
                if (other==edge.end()) {
                    if (!outside.emplace(a,b).second) return {};
                } else if (!visited[other->second]) {
                    visited[other->second]=true;
                    component.push_back(other->second);
                }
            }
        }
        if (outside.size()<3 || component.size()+outside.size()+2!=2*vertices.size()) return {};
        auto& patch=result.emplace_back();
        patch.sign=sign;
        patch.vertices.assign(vertices.begin(),vertices.end());
        auto& polygon=patch.loop;
        auto vertex=outside.begin()->first;
        while (!outside.empty()) {
            const auto it=outside.find(vertex);
            if (it==outside.end()) return {};
            const auto next=it->second;
            polygon.push_back(vertex);
            vertex=next;
            outside.erase(it);
        }
        if (vertex!=polygon.front() || !simple(polygon,uv)) return {};
    }
    std::ranges::sort(result);
    return result;
}

bool diagonals(const Faces& low,const Faces& high,const std::vector<UV>& uv)
{
    Faces removed,added;
    std::ranges::set_difference(low,high,std::back_inserter(removed));
    if (removed.empty() || removed.size()>4096) return false;
    std::ranges::set_difference(high,low,std::back_inserter(added));
    const auto old=boundaries(removed,uv);
    return !old.empty() && old==boundaries(added,uv);
}

// Match overlapping UV islands with their oriented neighboring corners.
// If those repeat, refine the labels with the four weight magnitudes. Bone
// ordinals are local to each rig, so never compare them across files.
using Label=std::uint32_t;
constexpr Index unused=65535;
struct Corner {
    Label center{};
    std::array<std::uint16_t,4> weights{};
    std::vector<std::uint64_t> edges;
    auto operator<=>(const Corner&) const=default;
};

std::vector<Corner> corners(const Faces& faces,const std::vector<Label>& labels,const WeightMesh* skin)
{
    std::vector<Corner> result(labels.size());
    for (const auto& f:faces) for (unsigned j=0;j<3;++j) {
        const auto u=labels[f[(j+1)%3]],v=labels[f[(j+2)%3]];
        result[f[j]].edges.push_back((std::uint64_t(u)<<32)|v);
    }
    for (std::size_t i=0;i<labels.size();++i) {
        auto& corner=result[i];
        corner.center=labels[i];
        if (skin) {
            const auto offset=i*skin->format.layout().stride+skin->format.weightOffset();
            std::memcpy(corner.weights.data(),skin->vertices.data()+offset,8);
            std::ranges::sort(corner.weights);
        }
        std::ranges::sort(corner.edges);
    }
    return result;
}

struct Group {
    std::size_t low{},high{};
    Index source{};
    bool drawn{};
};

// When a different triangulation changed the adjacent corners, only
// accept residual vertices with a unique exact UV on both sides. The
// resulting index order must still pass the complete boundary check.
std::vector<Index> residual(const std::vector<Label>& left,const std::vector<Label>& right,
    const std::vector<Group>& groups,const std::vector<UV>& a,const std::vector<UV>& b)
{
    const auto paired=[&](Label label){return groups[label].low==1 && groups[label].high==1;};
    std::map<UV,Index> single;
    for (std::size_t i=0;i<left.size();++i)
        if (!paired(left[i]) && !single.emplace(a[i],static_cast<Index>(i)).second) return {};
    std::vector<Index> order(right.size());
    for (std::size_t i=0;i<right.size();++i) {
        if (paired(right[i])) order[i]=groups[right[i]].source;
        else {
            const auto found=single.find(b[i]);
            if (found==single.end()) return {};
            order[i]=found->second;
            single.erase(found);
        }
    }
    return order;
}

std::vector<Index> correspondence(const Faces& low,const Faces& high,
    const std::vector<UV>& a,const std::vector<UV>& b,const WeightMesh* first,const WeightMesh* second)
{
    auto left=a,right=b;
    std::size_t previous{};
    for (unsigned pass=0;pass<12 && std::size_t(pass)*(a.size()+low.size())<512*1024;++pass) {
        std::map<Corner,Label> keys;
        std::vector<Group> groups;
        const auto label=[&](std::vector<Label>& ids,const Faces& faces,const WeightMesh* skin,bool source) {
            auto rows=corners(faces,ids,pass==0 ? skin : nullptr);
            for (std::size_t i=0;i<rows.size();++i) {
                auto [it,added]=keys.try_emplace(std::move(rows[i]),static_cast<Label>(groups.size()));
                if (added) groups.emplace_back().drawn=!it->first.edges.empty();
                ids[i]=it->second;
                auto& count=groups[ids[i]];
                if (source) {
                    ++count.low;
                    count.source=static_cast<Index>(i);
                } else ++count.high;
            }
        };
        label(left,low,first,true);
        label(right,high,second,false);
        if (std::ranges::any_of(groups,[](const Group& g){return g.low!=g.high;}))
            return pass==0 && !first ? residual(left,right,groups,a,b) : std::vector<Index>{};
        if (std::ranges::none_of(groups,[](const Group& g){return g.drawn && g.low>1;})) {
            std::vector<Index> order;
            order.reserve(right.size());
            for (const auto id:right) {
                const auto& g=groups[id];
                // Repeated vertices unused by *every* draw partition cannot
                // distinguish a partner. Keep their high-model coordinates.
                order.push_back(g.low==1 ? g.source : unused);
            }
            return order;
        }
        if (groups.size()==previous || (!first && pass==0)) break;
        previous=groups.size();
    }
    return {};
}

// Some exporters split coincident seam vertices on different triangle
// edges in the two models. Compare a temporary welded copy. A weld requires
// bitwise equal positions, UVs, weights and bone indices *within* a model.
// The returned order refers to the original rows, never a new draw stream.
struct Welded {
    std::vector<Index> source;
    std::vector<Index> group;
    std::vector<UV> uv;
    std::vector<Label> labels;
    Faces faces;
};

using Signature=std::pair<UV,std::array<std::uint16_t,4>>;
Welded weld(const WeightMesh& mesh,const std::vector<UV>& uv,std::map<Signature,Label>& ids)
{
    const auto& layout=mesh.format.layout();
    std::map<std::pair<UV,std::array<std::uint8_t,24>>,Index> rows;
    Welded result;
    for (std::size_t i=0;i<uv.size();++i) {
        const auto* vertex=mesh.vertices.data()+i*layout.stride;
        const auto* skin=vertex+mesh.format.weightOffset();
        std::array<std::uint8_t,24> fields{};
        std::memcpy(fields.data(),vertex+layout.positionOffset,layout.fullPrecision ? 12 : 6);
        std::memcpy(fields.data()+12,skin,12);
        auto [row,added]=rows.try_emplace({uv[i],fields},static_cast<Index>(rows.size()));
        result.group.push_back(row->second);
        if (added) {
            Signature key{uv[i],{}};
            std::memcpy(key.second.data(),skin,8);
            std::ranges::sort(key.second);
            const auto label=ids.try_emplace(key,static_cast<Label>(ids.size())).first->second;
            result.labels.push_back(label);
            result.source.push_back(static_cast<Index>(i));
            result.uv.push_back(uv[i]);
        }
    }
    result.faces=sorted(mesh.indices,result.group);
    return result;
}

bool sameSurface(const Faces& low,const Faces& high,const std::vector<UV>& uv)
{
    return low==high || diagonals(low,high,uv);
}

std::vector<Index> seams(const WeightMesh& low,const WeightMesh& high,
    const std::vector<UV>& a,const std::vector<UV>& b)
{
    std::map<Signature,Label> ids;
    const auto lhs=weld(low,a,ids);
    if (lhs.source.size()==a.size()) return {};
    const auto rhs=weld(high,b,ids);
    if (lhs.source.size()!=rhs.source.size()) return {};
    for (const auto* part:{&lhs,&rhs})
        for (auto f:part->faces)
            if (f[0]==f[1] || f[1]==f[2] || f[2]==f[0]) return {};
    const auto order=correspondence(lhs.faces,rhs.faces,lhs.labels,rhs.labels,nullptr,nullptr);
    if (order.empty() || std::ranges::find(order,unused)!=order.end()) return {};
    std::vector<Index> mapped;
    mapped.reserve(b.size());
    for (auto group:rhs.group) mapped.push_back(order[group]);
    if (!sameSurface(lhs.faces,sorted(high.indices,mapped),lhs.uv)) return {};
    for (auto& i:mapped) i=lhs.source[i];
    return mapped;
}
} // namespace

bool privatePositions(const void* clone,const void* original,std::size_t size)
{
    const auto p=reinterpret_cast<std::uintptr_t>(clone),q=reinterpret_cast<std::uintptr_t>(original);
    return clone && original && size && (p<q ? q-p : p-q)>=size;
}

bool privatePositions(const void* clone,const void* original,const void* low,std::size_t size)
{
    return privatePositions(clone,original,size) && privatePositions(clone,low,size);
}

WeightResult blendPair(const WeightMesh& low,const WeightMesh& high,float weight)
{
    const auto& src=low.format.layout();
    const auto& dst=high.format.layout();
    const auto valid=[](const WeightMesh& m) {
        const auto& layout=m.format.layout();
        return m.vertices.size()==std::size_t(layout.stride)*layout.vertices &&
            !m.indices.empty() && m.indices.size()%3==0 && m.indices.size()<=3U*1024*1024 &&
            std::ranges::all_of(m.indices,[&](auto v) {return v<layout.vertices;});
    };
    if (!(weight>=0 && weight<=1) || !valid(low) || !valid(high))
        throw Error("Invalid attachment weight streams");
    if (!low.format.weightCompatible(high.format) || low.indices.size()!=high.indices.size())
        throw WeightMismatch("Different weight stream layout or mesh size");
    if (std::ranges::equal(low.indices,high.indices))
        return {blendWeight(low.vertices,high.vertices,dst,weight),WeightMatch::indexed};
    const auto a=sorted(low.indices),b=sorted(high.indices);
    if (a==b) return {blendWeight(low.vertices,high.vertices,dst,weight),WeightMatch::indexed};
    const auto lo=coordinates(low),hi=coordinates(high);
    if (lo==hi && diagonals(a,b,lo))
        return {blendWeight(low.vertices,high.vertices,dst,weight),WeightMatch::diagonal};
    auto order=correspondence(a,b,lo,hi,nullptr,nullptr);
    if (order.empty()) order=correspondence(a,b,lo,hi,&low,&high);
    auto match=WeightMatch::remapped;
    if (order.empty() || !sameSurface(a,sorted(high.indices,order),lo)) {
        order=seams(low,high,lo,hi);
        if (order.empty()) throw WeightMismatch("No unique compatible weight correspondence");
        match=WeightMatch::seams;
    }
    Bytes staged(high.vertices.begin(),high.vertices.end());
    for (std::size_t i=0;i<order.size();++i)
        if (order[i]!=unused)
            std::memcpy(staged.data()+i*src.stride,low.vertices.data()+std::size_t(order[i])*src.stride,src.stride);
    return {blendWeight(staged,high.vertices,dst,weight),match};
}
} // namespace obm
