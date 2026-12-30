// SPDX-License-Identifier: GPL-3.0-or-later
#include "orm/Sculpt.h"
#include "orm/Face.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <exception>
#include <limits>
#include <stdexcept>
#include <utility>

namespace orm::sculpt {
namespace {
// A private, versioned little-endian format. No raw C++ structs, object
// addresses, load-order indices, or renderer resources are serialized.
static_assert(std::endian::native==std::endian::little && sizeof(float)==4 && sizeof(double)==8);
constexpr std::string_view signature="ORMSLP01";
constexpr auto invalid="Invalid or damaged Sculpt project.";
constexpr auto mismatch="This project needs the same head parts, geometry and underlying face.";
constexpr auto tooLarge="Sculpt project exceeds the 64 MiB limit.";
using Byte=std::uint8_t;

void require(bool ok,const char* reason=invalid)
{
    if (!ok) throw std::runtime_error(reason);
}

// Detect accidental corruption, including otherwise legal changes to a
// single layer weight or hidden vertex. All fields are validated separately.
Index checksum(std::string_view bytes)
{
    Index hash=2166136261U;
    for (unsigned char value:bytes) hash=(hash^value)*16777619U;
    return hash;
}

struct Writer {
    std::string data;
    void append(std::string_view bytes)
    {
        require(bytes.size()<=Editor::maxProjectBytes-data.size(),tooLarge);
        data.append(bytes);
    }
    template<class T>
    void put(T value) {append({reinterpret_cast<const char*>(&value),sizeof(value)});}
    void flag(bool value) {put(Byte(value));}
    void text(std::string_view value)
    {
        require(value.size()<=4096 && value.find('\0')==value.npos);
        put(static_cast<std::uint16_t>(value.size()));
        append(value);
    }
    void point(Vec3 p) {put(p.x);put(p.y);put(p.z);}
};

struct Reader {
    std::string_view bytes;
    std::string_view take(std::size_t length)
    {
        require(length<=bytes.size());
        const auto section=bytes.substr(0,length);
        bytes.remove_prefix(length);
        return section;
    }
    template<class T>
    T get()
    {
        T result;
        std::memcpy(&result,take(sizeof(T)).data(),sizeof(T));
        return result;
    }
    bool flag()
    {
        const auto b=get<Byte>();
        require(b<=1);
        return b!=0;
    }
    std::string_view text()
    {
        const auto value=take(get<std::uint16_t>());
        require(value.size()<=4096 && value.find('\0')==value.npos);
        return value;
    }
    Vec3 point() {return {get<float>(),get<float>(),get<float>()};}
};

bool bounded(Vec3 p,float limit)
{
    return std::abs(p.x)<=limit && std::abs(p.y)<=limit && std::abs(p.z)<=limit;
}

bool sameRest(const Basis& basis,Vec3 live,Vec3 saved)
{
    // FOD capture and inverse transforms round in head space. A scaled
    // .jslot can also round each local coordinate to a 1/10000 unit.
    const auto close=[](float a,float b) {
        const float rounding=4*std::numeric_limits<float>::epsilon()*std::max(std::abs(a),std::abs(b));
        return std::abs(a-b)<=.000051F+rounding;
    };
    if (close(live.x,saved.x) && close(live.y,saved.y) && close(live.z,saved.z)) return true;
    return bounded(basis.localVector({live.x-saved.x,live.y-saved.y,live.z-saved.z}),.000051F);
}

bool displacement(const Basis& basis,const std::array<double,3>& delta)
{
    // A layer can cancel another legal displacement. Check the actual
    // composite against the stricter normal editor limits separately.
    for (double value:delta) if (!(std::abs(value)<=20000.)) return false;
    return bounded(basis.localVector({float(delta[0]),float(delta[1]),float(delta[2])}),2001.F);
}

std::map<std::string,Index> editable(const std::vector<Mesh>& meshes)
{
    std::map<std::string,Index> hosts;
    for (Index index=0;index<meshes.size();++index) {
        const auto& surface=meshes[index].surface;
        if (!surface.morphable) continue;
        const auto host=face::pathKey(surface.host);
        require(!host.empty() && hosts.emplace(host,index).second,mismatch);
    }
    require(!hosts.empty(),"This head has no editable Sculpt parts.");
    return hosts;
}

void exchangeGeometry(Mesh& live,Mesh& staged)
{
    live.surface.points.swap(staged.surface.points);
    live.rest.swap(staged.rest);
    live.masked.swap(staged.masked);
    live.original.swap(staged.original);
    std::swap(live.originalsWithoutCount,staged.originalsWithoutCount);
    std::swap(live.surface.locked,staged.surface.locked);
    std::swap(live.surface.visible,staged.surface.visible);
    live.rebuild();
}
} // namespace

std::string Editor::saveProject() const
{
    require(gesture_==Gesture::none,"Finish the current Sculpt gesture first.");
    require(lastLayerId_!=UINT32_MAX,"Layer ID limit reached.");
    Writer out;
    out.append(signature);
    out.put(lastLayerId_);
    out.put(activeLayer_);
    out.put(static_cast<Index>(layers_.size()));
    for (const auto& layer:layers_) {
        out.put(layer.id);
        out.flag(layer.visible);
        out.put(static_cast<Byte>(layer.opacity));
    }
    const auto hosts=editable(meshes_);
    out.put(static_cast<Index>(hosts.size()));
    for (const auto& [host,index]:hosts) {
        const auto& mesh=meshes_[index];
        const auto& surface=mesh.surface;
        out.text(host);
        out.text(face::pathKey(surface.model));
        out.text(surface.name);
        out.flag(surface.primary);
        out.flag(surface.visible);
        out.flag(surface.locked);
        const auto& basis=surface.basis;
        for (auto p:{basis.x,basis.y,basis.z,basis.origin}) out.point(p);
        const auto count=static_cast<Index>(surface.points.size());
        out.put(count);
        out.put(static_cast<Index>(surface.triangles.size()));
        for (auto triangle:surface.triangles) for (auto vertex:triangle) out.put(vertex);
        // Retain exact original local offsets even if an active layer now
        // hides them or they are too small to move a rounded display point.
        const auto it=layerParts_.find(index);
        const auto* part=it==layerParts_.end() ? nullptr : &it->second;
        out.flag(mesh.originalsWithoutCount!=0);
        for (Index i=0;i<count;++i) {
            require(bounded(surface.points[i],10000),"Sculpt project exceeds the safe geometry limits.");
            out.point(part ? part->base.points[i] : surface.points[i]);
            out.flag(mesh.masked[i]!=0);
            const bool original=part ? part->base.original[i] : mesh.usesOriginal(i);
            out.flag(original);
            if (original) out.point(mesh.original[i].delta);
        }
        std::optional<Contribution> draft;
        if (part && !part->opening.points.empty()) draft=freeze(*part,mesh);
        for (const auto& layer:layers_) {
            const Contribution* edit=nullptr;
            if (draft && layer.id==layers_[activeLayer_].id) edit=&*draft;
            else if (part && part->edits.contains(layer.id)) edit=&part->edits.at(layer.id);
            if (!edit) {out.put(Index{});continue;}
            const auto changed=[&](Index i) {
                return edit->replaced[i] || edit->offsets[i]!=std::array<double,3>{};
            };
            Index entries{};
            for (Index i=0;i<count;++i) if (changed(i)) ++entries;
            out.put(entries);
            for (Index i=0;i<count;++i) {
                if (!changed(i)) continue;
                require(displacement(basis,edit->offsets[i]),"Sculpt layer exceeds the displacement limit.");
                out.put(static_cast<std::uint16_t>(i));
                out.flag(edit->replaced[i]);
                for (auto component:edit->offsets[i]) out.put(component);
            }
        }
    }
    out.put(checksum(out.data));
    return std::move(out.data);
}

void Editor::loadProject(std::string_view bytes,const std::function<bool()>& publishNow)
{
    require(gesture_==Gesture::none,"Finish the current Sculpt gesture first.");
    require(bytes.size()<=maxProjectBytes,tooLarge);
    require(bytes.size()>=signature.size()+sizeof(Index));
    Reader in{bytes.substr(0,bytes.size()-sizeof(Index))};
    require(checksum(in.bytes)==Reader{bytes.substr(in.bytes.size())}.get<Index>());
    require(in.take(signature.size())==signature,"Unsupported Sculpt project version.");
    const auto last=in.get<Index>(),active=in.get<Index>(),size=in.get<Index>();
    require(size>0 && size<=maxLayers && active<size && last!=UINT32_MAX);
    std::vector<Layer> layers;
    for (Index i=0;i<size;++i) {
        Layer layer{in.get<Index>(),in.flag(),in.get<Byte>()};
        require(layer.id && layer.id<=last && layer.opacity<=100 && (!i || layer.id>layers.back().id));
        layers.push_back(layer);
    }
    auto hosts=editable(meshes_);
    const auto parts=in.get<Index>();
    require(parts==hosts.size(),mismatch);
    std::map<Index,Mesh> staged;
    std::map<Index,LayerPart> next;
    auto touched=touched_;
    std::set<Index> pending;
    for (Index n=0;n<parts;++n) {
        const auto key=hosts.find(std::string(in.text()));
        require(key!=hosts.end(),mismatch);
        const auto index=key->second;
        hosts.erase(key);
        const auto& live=meshes_[index];
        const auto& surface=live.surface;
        require(in.text()==face::pathKey(surface.model) && in.text()==surface.name &&
            in.flag()==surface.primary,mismatch);
        auto& mesh=staged[index];
        mesh.surface.visible=in.flag();
        mesh.surface.locked=in.flag();
        mesh.revision=live.revision;
        const auto& basis=surface.basis;
        mesh.surface.basis=basis;
        for (auto p:{basis.x,basis.y,basis.z,basis.origin}) require(in.point()==p,mismatch);
        const auto count=in.get<Index>();
        require(count==surface.points.size() && in.get<Index>()==surface.triangles.size(),mismatch);
        for (auto triangle:surface.triangles)
            for (auto vertex:triangle) require(in.get<std::uint16_t>()==vertex,mismatch);

        auto& part=next[index];
        part.base.points.resize(count);
        part.base.original.resize(count);
        mesh.rest.resize(count);
        mesh.masked.resize(count);
        const bool missingCount=in.flag();
        for (Index i=0;i<count;++i) {
            auto& base=part.base.points[i];
            base=in.point();
            require(bounded(base,10000));
            mesh.masked[i]=in.flag();
            auto& rest=mesh.rest[i];
            rest=base;
            if (in.flag()) {
                const auto delta=in.point();
                require(bounded(delta,1000));
                if (mesh.original.empty()) mesh.original.resize(count);
                mesh.original[i]={delta,true};
                part.base.original[i]=true;
                if (missingCount) ++mesh.originalsWithoutCount;
                const auto d=basis.vector(delta);
                rest={base.x-d.x,base.y-d.y,base.z-d.z};
            }
            // A project replaces Sculpt, never the underlying face. This
            // comparison covers every vertex, including unedited ones. It
            // accepts a reopened baked result without adding its offsets
            // twice, and an explicitly replaced set of later Sculpt edits.
            require(bounded(rest,10000) && sameRest(basis,live.rest[i],rest),mismatch);
        }
        require(!missingCount || mesh.originalsWithoutCount);
        for (const auto& layer:layers) {
            const auto entries=in.get<Index>();
            if (!entries) continue;
            require(entries<=count && entries<=in.bytes.size()/(sizeof(std::uint16_t)+1+3*sizeof(double)));
            auto& edit=part.edits[layer.id];
            edit.offsets.resize(count);
            edit.replaced.resize(count);
            Index previous{};
            for (Index j=0;j<entries;++j) {
                const auto vertex=in.get<std::uint16_t>();
                require(vertex<count && (!j || vertex>previous));
                previous=vertex;
                edit.replaced[vertex]=in.flag();
                require(!edit.replaced[vertex] || part.base.original[vertex]);
                auto& delta=edit.offsets[vertex];
                for (auto& component:delta) component=in.get<double>();
                require(displacement(basis,delta) && (edit.replaced[vertex] || delta!=std::array<double,3>{}));
            }
        }
        Shape visible;
        require(composite(visible,part,mesh,layers),"Sculpt project exceeds the safe geometry limits.");
        mesh.surface.points=std::move(visible.points);
        for (Index i=0;i<mesh.original.size();++i) mesh.original[i].active=visible.original[i];
        touched.insert(index);
        pending.insert(index);
    }
    require(in.bytes.empty());

    // Keep the old stack and its potentially large stroke history intact
    // until the normal all-host publication accepts the staged geometry.
    // Never replace expected_ with offsets supplied by the project.
    for (auto& [index,mesh]:staged) exchangeGeometry(meshes_[index],mesh);
    pending_.swap(pending);
    ++revision_;
    std::exception_ptr afterCommit;
    if (publishNow) {
        try {
            require(publishNow() && pending_.empty(),"The live head changed. Reopen Sculpt before loading.");
        } catch (...) {
            if (!pending_.empty()) {
                for (auto& [index,mesh]:staged) {
                    exchangeGeometry(meshes_[index],mesh);
                    meshes_[index].revision=mesh.revision;
                }
                pending_.swap(pending);
                --revision_;
                throw;
            }
            // The store already committed. A later redraw error must not
            // leave the editor showing a different stack from that store.
            afterCommit=std::current_exception();
        }
    }
    touched_.swap(touched);
    layerParts_.swap(next);
    layers_.swap(layers);
    lastLayerId_=last;
    activeLayer_=active;
    hover_.reset();
    history_.clear();
    cursor_=-1;
    ++activity_.geometry;
    if (afterCommit) std::rethrow_exception(afterCommit);
}

} // namespace orm::sculpt
