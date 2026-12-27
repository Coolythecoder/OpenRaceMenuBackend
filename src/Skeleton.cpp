#include "orm/Skeleton.h"
#include "orm/Text.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <nlohmann/json.hpp>

namespace orm::skeleton {
namespace {
using JSON=nlohmann::json;
constexpr std::size_t maxChanges=4096;
constexpr std::size_t maxExtensions=128;
bool valid(std::string_view name)
{
    return !trim(name).empty() && name.size()<=1024 &&
        !std::ranges::any_of(name,[](unsigned char c) {return c<32;});
}
bool triple(const JSON& values,Vec3& value)
{
    if (!values.is_array() || values.size()!=3) return false;
    for (auto& v:values) if (!v.is_number() || !(std::abs(v.get<float>())<=10000.f)) return false;
    value={values[0].get<float>(),values[1].get<float>(),values[2].get<float>()};
    return true;
}
bool readOne(const JSON& object,Transform& row)
{
    if (!object.is_object() || !object.contains("name") || !object["name"].is_string()) return false;
    row.node=object["name"].get<std::string>();
    if (!valid(row.node)) return false;
    if (object.contains("pos") && !triple(object["pos"],row.position.emplace())) return false;
    if (object.contains("rot") && !triple(object["rot"],row.rotation.emplace())) return false;
    if (object.contains("scale")) {
        const auto& n=object["scale"];
        if (!n.is_number()) return false;
        const float x=n.get<float>();
        if (!(x>0 && x<=100)) return false;
        row.scale=x;
    }
    return row.position || row.rotation || row.scale;
}

Properties properties(const Transform& row)
{
    Properties out;
    if (row.scale) out.push_back({30,0,4,*row.scale});
    if (row.position) {
        const auto& p=*row.position;
        out.push_back({31,0,4,p.x});
        out.push_back({31,1,4,p.y});
        out.push_back({31,2,4,p.z});
    }
    if (row.rotation) {
        std::int16_t index{};
        for (auto component:matrix(*row.rotation)) out.push_back({32,index++,4,component});
    }
    return out;
}
} // namespace

std::optional<std::string> modelPath(std::string_view path)
{
    if (!valid(path) || trim(path)!=path || path.size()>512 || path.find_first_of(":*?\"<>|")!=path.npos ||
        !lower(path).ends_with(".nif")) return {};
    auto file=std::string(path);
    std::ranges::replace(file,'/','\\');
    if (lower(file).starts_with("data\\")) file.erase(0,5);
    if (lower(file).starts_with("meshes\\")) file.erase(0,7);
    for (auto part:split(file,'\\')) {
        if (part.empty() || part.ends_with('.') || part.starts_with('.')) return {};
    }
    if (file.empty() || file.front()=='\\' || file.contains(" \\") || file.contains("\\ ")) return {};
    return file;
}

bool Metadata::extend(std::span<const std::string> triples)
{
    if (triples.empty() || triples.size()%3 || extensions.size()>=maxExtensions || triples.size()/3>maxExtensions-extensions.size()) return false;
    std::vector<Extension> batch;
    for (std::size_t i=0;i<triples.size();i+=3) {
        auto path=modelPath(triples[i+2]);
        if (!path || !valid(triples[i]) || !valid(triples[i+1]) ||
            lower(triples[i])==lower(triples[i+1])) return false;
        batch.push_back({triples[i],triples[i+1],std::move(*path)});
    }
    extensions.insert(extensions.end(),batch.begin(),batch.end());
    return true;
}

bool Metadata::read(std::string_view bytes)
try {
    if (bytes.empty() || bytes.size()>1024*1024 || bytes.contains('\0')) return false;
    auto input=JSON::parse(bytes,[](int depth,auto,auto&) {
        if (depth>16) throw std::length_error("Nested skeleton metadata");
        return true;
    },true,true);
    if (input.is_object() && input.contains("name")) input=JSON::array({std::move(input)});
    if ((!input.is_array() && !input.is_object()) || changes.size()>=maxChanges || input.size()>maxChanges-changes.size()) return false;
    std::vector<Transform> batch;
    for (const auto& obj:input) if (!readOne(obj,batch.emplace_back())) return false;
    changes.insert(changes.end(),batch.begin(),batch.end());
    return true;
} catch (const JSON::exception&) {return false;}
catch (const std::length_error&) {return false;}

bool Metadata::heel(float height)
{
    if (!(std::abs(height)<=10000.f) || changes.size()>=maxChanges) return false;
    changes.push_back({"NPC",Vec3{0,0,height},{},{}});
    return true;
}

void Plan::add(const Metadata& block)
{
    for (const auto& extension:block.extensions) {
        if (extensions.size()>=maxExtensions) break;
        if (std::ranges::find(extensions,extension)==extensions.end()) extensions.push_back(extension);
    }
    for (const auto& change:block.changes) {
        auto key=lower(change.node);
        if (nodes.size()>=maxChanges && !nodes.contains(key)) continue;
        auto& dest=nodes[key];
        if (dest.node.empty()) dest.node=change.node;
        if (change.position) dest.position=change.position;
        if (change.rotation) dest.rotation=change.rotation;
        if (change.scale) dest.scale=change.scale;
    }
}

std::vector<std::string> Plan::names() const
{
    std::vector<std::string> names;
    for (const auto& [key,value]:nodes) names.push_back(value.node);
    return names;
}

std::array<float,9> matrix(Vec3 degrees)
{
    constexpr float radians=std::numbers::pi_v<float>/180.f;
    const float x=degrees.x*radians,y=degrees.y*radians,z=degrees.z*radians;
    const float sx=std::sin(x),sy=std::sin(y),sz=std::sin(z);
    const float cx=std::cos(x),cy=std::cos(y),cz=std::cos(z);
    // NetImmerse XYZ uses row vectors for the Euler conversion.
    return {cy*cz,cy*sz,-sy,
        sx*sy*cz-cx*sz,sx*sy*sz+cx*cz,sx*cy,
        cx*sy*cz+sx*sz,cx*sy*sz-sx*cz,cx*cy};
}

bool reserved(std::string_view key) {return lower(key)=="internal";}

namespace {
void stripEquipment(NodeTransform& row)
{
    row.keepEmpty |= row.keys.empty();
    for (;;) {
        const auto it=std::ranges::find_if(row.keys,[](const auto& item) {return reserved(item.first);});
        if (it==row.keys.end()) break;
        row.keys.erase(it);
    }
}

void finishEquipment(std::vector<NodeTransform>& rows,std::optional<bool> first)
{
    auto selected=[&](const auto& row){return !first || *first==row.firstPerson;};
    std::erase_if(rows,[&](const auto& row){return selected(row) && row.keys.empty() && !row.keepEmpty;});
    for (auto& row:rows)
        if (selected(row) && !row.keys.contains("internal")) row.keepEmpty=false;
}
} // namespace

bool update(AppearanceData& data,bool first,const Nodes& wanted)
{
    auto result=data.transforms;
    std::map<std::string,std::size_t> targets;
    for (std::size_t i=0;i<result.size();++i) {
        auto& row=result[i];
        if (row.firstPerson!=first) continue;
        stripEquipment(row);
        targets.try_emplace(lower(row.node),i);
    }
    for (const auto& [id,change]:wanted) {
        auto it=targets.find(id);
        if (it==targets.end()) result.push_back({change.node,first,{{"internal",properties(change)}}});
        else {
            auto& row=result[it->second];
            if (row.keys.size()>=512) throw std::length_error("Too many skeleton keys");
            row.keys.emplace("internal",properties(change));
        }
    }
    finishEquipment(result,first);
    if (result.size()>maxChanges) throw std::length_error("Too many skeleton nodes");
    if (result==data.transforms) return false;
    data.transforms.swap(result);
    return true;
}

namespace {
constexpr char destinationOwner[]="NodeDestination";

template<class Data>
auto destinationNode(Data& data,bool first,std::string_view node)
{
    const auto key=lower(node);
    return std::ranges::find_if(data.transforms,[&](const auto& row) {
        return row.firstPerson==first && lower(row.node)==key;
    });
}

template<class Keys>
auto owner(Keys& keys)
{
    return std::ranges::find_if(keys,[](const auto& row) {return lower(row.first)=="nodedestination";});
}
} // namespace

bool removeTransform(AppearanceData& data,bool first,std::string_view node,std::string_view name,std::uint16_t key)
{
    // Papyrus enumerates registrations independently of their values. Empty
    // owners also count toward the identity contributions in scale modes 1/2.
    const auto nameFolded=lower(name);
    const auto nodeFolded=lower(node);
    bool changed{};
    for (auto& row:data.transforms) {
        if (row.firstPerson!=first || lower(row.node)!=nodeFolded) continue;
        const auto it=std::ranges::find_if(row.keys,[&](const auto& pair){return lower(pair.first)==nameFolded;});
        if (it==row.keys.end()) continue;
        if (!key) {
            row.keys.erase(it);
            changed=true;
        } else {
            changed|=std::erase_if(it->second,[&](const auto& p){return p.key==key;})!=0;
        }
    }
    return changed;
}

std::string destination(const AppearanceData& data,bool first,std::string_view node)
{
    if (!valid(node)) return {};
    const auto row=destinationNode(data,first,node);
    if (row==data.transforms.end()) return {};
    const auto it=owner(row->keys);
    if (it!=row->keys.end()) for (const auto& p:it->second)
        if (p.key==40) if (auto* s=std::get_if<std::string>(&p.data)) return *s;
    return {};
}

bool setDestination(AppearanceData& data,bool first,std::string_view node,std::string_view parent)
{
    if (!valid(node) || (!parent.empty() && (!valid(parent) || lower(parent)==lower(node)))) return false;
    if (parent.empty()) return removeTransform(data,first,node,destinationOwner,40);
    auto row=destinationNode(data,first,node);
    Property next{40,-1,2,std::string(parent)};
    if (row==data.transforms.end()) {
        if (data.transforms.size()>=maxChanges) return false;
        data.transforms.push_back({std::string(node),first,{{destinationOwner,{std::move(next)}}}});
        return true;
    }
    auto it=owner(row->keys);
    if (it==row->keys.end()) {
        if (row->keys.size()>=512) return false;
        row->keys.emplace(destinationOwner,Properties{std::move(next)});
        return true;
    }
    auto copy=it->second;
    std::erase_if(copy,[](const auto& p){return p.key==40;});
    if (copy.size()>=1024) return false;
    copy.push_back(std::move(next));
    it->second.swap(copy);
    return true;
}

void discard(AppearanceData& data)
{
    for (auto& row:data.transforms) stripEquipment(row);
    finishEquipment(data.transforms,std::nullopt);
}

} // namespace orm::skeleton
