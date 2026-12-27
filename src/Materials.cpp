#include "orm/OverlayStyle.h"
#include <algorithm>
#include <iterator>
#include <cmath>
#include "orm/MenuData.h"

#include <bit>
#include <format>
#include <map>
#include <stdexcept>

namespace orm::materials {
namespace {

bool match(const Target& t, const NodeOverride& node, Scope scope)
{
    return t.kind == Kind::node && (scope == Scope::kind || obm::NameEqual{}(t.node,node.node));
}

bool match(const Target& t, const SkinOverride& row, Scope scope)
{
    return t.kind == Kind::skin && (scope == Scope::kind || (row.firstPerson == t.first && row.slotMask == t.mask));
}

bool match(const Target& t, const GearOverride& row, Scope scope)
{
    if (t.kind != (row.weapon ? Kind::weapon : Kind::armor)) return false;
    if (scope == Scope::kind) return true;
    if ((row.weapon && row.firstPerson != t.first) || !obm::NameEqual{}(row.item,t.item)) return false;
    if (scope == Scope::item) return true;
    if (!obm::NameEqual{}(row.addon,t.addon)) return false;
    return scope == Scope::addon || obm::NameEqual{}(row.node,t.node);
}

bool valid(const Property& p)
{
    if (p.key > 9 && (p.key < 20 || p.key > 24)) return false;
    if (p.type == 4) {
        const auto* n = std::get_if<float>(&p.data);
        return n && std::abs(*n) <= 10000 && ((p.key>=1 && p.key<=5) || p.key==8 || p.key>=20);
    }
    if (p.type == 3) return (p.key==0 || p.key==7) && std::holds_alternative<std::int32_t>(p.data);
    if (p.type == 5) return p.key==20 && std::holds_alternative<bool>(p.data);
    const auto* path = std::get_if<std::string>(&p.data);
    return p.type == 2 && path && path->size() <= 1024 &&
        (p.key == 9 ? p.index >= 0 && p.index < 9 && menu::texture(*path) : p.key == 6 && !path->empty());
}

}  // namespace

bool OverlayTrack::valid() const
{
    const auto finite=[](float n){return std::isfinite(n) && std::abs(n)<=1.e6F;};
    if (!finite(start) || !finite(stop) || !finite(frequency) || !finite(phase) ||
        start>stop || (flags&6)==6 || (flags&0xff00U)) return false;
    if (unbound) return !(flags&0x20U) && !blend && keys.empty();
    if (blend) return (flags&0x20U) && keys.empty() && blend->slots && blend->slots<=32 &&
        blend->threshold>=0 && blend->threshold<=1;
    if ((flags&0x20U) || keys.empty() || keys.size()>1024) return false;
    for (std::size_t i=0;i<keys.size();++i) {
        const auto& k=keys[i];
        if (!finite(k.time) || !std::ranges::all_of(k.value,finite) || !std::ranges::all_of(k.in,finite) ||
            !std::ranges::all_of(k.out,finite) || (i && k.time<=keys[i-1].time)) return false;
    }
    return true;
}

// Convert T/B/C keys once when the NIF is read. The runtime evaluates the
// same Hermite segments as for authored tangents. The segment duration is
// already folded into each tangent. At each end extend the nearest chord.
bool OverlayTrack::setTBC(std::span<const TBC> parameters)
{
    if (unbound || blend || parameters.size()!=keys.size() || !valid()) return false;
    auto prepared=keys;
    for (std::size_t i=0;i<prepared.size();++i) {
        const auto [tension,bias,continuity]=parameters[i];
        if (!(std::abs(tension)<=1 && std::abs(bias)<=1 && std::abs(continuity)<=1)) return false;
        auto& key=prepared[i];
        if (prepared.size()==1) {
            key.out=key.in={};
            break;
        }
        const auto& a=keys[i ? i-1 : 0];
        const auto& b=keys[std::min(i+1,keys.size()-1)];
        const double left=i ? double(key.time)-a.time : double(b.time)-key.time;
        const double right=i+1<keys.size() ? double(b.time)-key.time : left;
        const auto scale=(1.-tension)/(left+right);
        for (unsigned j=0;j<key.value.size();++j) {
            const auto before=i ? double(key.value[j])-a.value[j] : double(b.value[j])-key.value[j];
            const auto after=i+1<keys.size() ? double(b.value[j])-key.value[j] : before;
            const double in=scale*left*((1.-continuity)*(1.+bias)*before+(1.+continuity)*(1.-bias)*after);
            const double out=scale*right*((1.+continuity)*(1.+bias)*before+(1.-continuity)*(1.-bias)*after);
            if (!(std::abs(in)<=1.e6 && std::abs(out)<=1.e6)) return false;
            key.in[j]=static_cast<float>(in);
            key.out[j]=static_cast<float>(out);
        }
    }
    keys.swap(prepared);
    interpolation=Interpolation::cubic;
    return true;
}

OverlayTrack::Values OverlayTrack::sample(float time) const
{
    if (keys.empty() || !std::isfinite(time)) return {};
    const auto clamp=[this](Values values) {
        for (auto& n:values) {
            if (field==Field::alpha || field==Field::startOpacity || field==Field::stopOpacity)
                n=std::clamp(n,0.F,1.F);
            else if (field==Field::startAngle || field==Field::stopAngle) n=std::clamp(n,-1.F,1.F);
            else n=std::clamp(n,-10000.F,10000.F);
        }
        return values;
    };
    if (time<=keys.front().time) return clamp(keys.front().value);
    if (time>=keys.back().time) return clamp(keys.back().value);
    const auto upper=std::ranges::upper_bound(keys,time,{},&Key::time);
    const auto& a=*std::prev(upper);
    const auto& b=*upper;
    if (interpolation==Interpolation::constant) return clamp(a.value);
    const auto t=(time-a.time)/(b.time-a.time);
    Values result{};
    for (unsigned i=0;i<result.size();++i) {
        if (interpolation==Interpolation::cubic) {
            const auto weight=t*t*(3-2*t);
            result[i]=std::lerp(a.value[i],b.value[i],weight)+t*(1-t)*((1-t)*a.out[i]-t*b.in[i]);
        } else result[i]=std::lerp(a.value[i],b.value[i],t);
    }
    return clamp(result);
}

OverlayStyle defaultStyle(bool spell)
{
    OverlayStyle result;
    if (spell) {
        result.alphaFlags=4844;
        result.threshold=128;
        // A repeating forward/reverse fade, measured in animation time.
        result.tracks.push_back(OverlayTrack{{{0,{0}},{10,{1}}},74,8,0,0,10});
    }
    return result;
}

std::string overlayMesh(Overlay slot)
{
    if (slot.region>=parts.size()) return {};
    return std::format("meshes\\actors\\character\\character assets\\{}_{}overlay.nif",
        lower(parts[slot.region]),slot.spell?"magic":"");
}

bool overlayPath(std::string_view path)
{
    if (path.empty() || path.size()>1024 || path.front()=='/' || path.front()=='\\' ||
        !lower(path).ends_with(".nif") || path.find_first_of(":*?\"<>|")!=path.npos ||
        std::ranges::any_of(path,[](unsigned char c){return c<32;})) return false;
    auto local=std::string(path);
    std::ranges::replace(local,'/','\\');
    for (auto part:split(local,'\\')) if (part.empty() || part.ends_with('.') || part.ends_with(' ')) return false;
    return true;
}

std::string overlayName(std::string_view format,unsigned index)
{
    if (format.empty() || format.size()>250 || index>=127 ||
        std::ranges::any_of(format,[](unsigned char c){return c<32;})) return {};
    auto marker=format.find("{}");
    if (marker==format.npos) marker=format.find("%d");
    const auto length=marker==format.npos ? 0U : 2U;
    if (marker==format.npos) {
        if (index || format.find_first_of("{}%")!=format.npos) return {};
        return std::string(format);
    }
    const auto prefix=format.substr(0,marker),suffix=format.substr(marker+length);
    if (prefix.find_first_of("{}%")!=format.npos || suffix.find_first_of("{}%")!=format.npos) return {};
    return std::string(prefix)+std::to_string(index)+std::string(suffix);
}

Properties resetTextures(const Properties& live,const TexturePaths& from,std::string_view blank,bool diffuse)
{
    Properties result;
    for (const auto& p:live) {
        if (p.key==6 || (p.key==9 && (p.index!=0 || diffuse))) continue;
        result.push_back(p);
    }
    if (diffuse && menu::texture(blank)) put(result,string(9,std::string(blank),0));
    for (std::int16_t i=1;i<std::ssize(from);++i) {
        if (menu::texture(from[i])) put(result,string(9,from[i],i));
    }
    return result;
}

unsigned Settings::count(unsigned region, bool spell) const
{
    return enabled ? configured(region,spell) : 0;
}

unsigned Settings::configured(unsigned region,bool spell) const
{
    return region < parts.size() && (region != 3 || face) ? (spell ? spells : slots)[region] : 0;
}

std::string name(Overlay slot)
{
    if (slot.region >= parts.size() || slot.index >= 127) return {};
    return std::format("{} [{}Ovl{}]", parts[slot.region], slot.spell ? "S" : "", slot.index);
}

std::optional<Overlay> overlay(std::string_view node)
{
    const auto left = node.find(" [");
    if (left == std::string_view::npos || !node.ends_with(']') || node.size() > 20) return {};
    const auto key = lower(node.substr(0, left));
    auto value = lower(node.substr(left + 2, node.size() - left - 3));
    bool spell = value.starts_with("sovl");
    if (!spell && !value.starts_with("ovl")) return {};
    const auto n = natural(std::string_view(value).substr(spell ? 4 : 3));
    if (!n || *n >= 127) return {};
    for (unsigned region = 0; region < parts.size(); ++region) {
        if (lower(parts[region]) == key) return Overlay{region, *n, spell};
    }
    return {};
}

Target target(Overlay slot) { return {Kind::node, {}, {}, name(slot)}; }
Property number(std::uint16_t key, float value, std::int16_t index) { return {key,index,4,value}; }
Property integer(std::uint16_t key, std::int32_t value, std::int16_t index) { return {key,index,3,value}; }
Property string(std::uint16_t key, std::string value, std::int16_t index) { return {key,index,2,std::move(value)}; }

const Property* get(const Properties& props, std::uint16_t key, std::int16_t index)
{
    for (const auto& p : props) if (p.key == key && propertyIndex(key, p.index) == propertyIndex(key, index)) return &p;
    return nullptr;
}

const Properties* get(const AppearanceData& data, const Target& t)
{
    for (const auto& node : data.overrides) if (match(t, node, Scope::node)) return &node.values;
    for (const auto& skin : data.skin) if (match(t, skin, Scope::node)) return &skin.values;
    for (const auto& row : data.gear) if (match(t, row, Scope::node)) return &row.values;
    return nullptr;
}

namespace {
bool storeChecked(Properties& props, Property p)
{
    p.index = propertyIndex(p.key, p.index);
    std::erase_if(props, [&](const auto& old) { return old.key == p.key && propertyIndex(old.key, old.index) == p.index; });
    if (props.size() >= 1024) return false;
    props.push_back(std::move(p));
    return true;
}

bool storeChecked(AppearanceData& data, const Target& t, Property p)
{
    if (t.node.size() > 1024 || t.item.size() > 1024 || t.addon.size() > 1024) return false;
    if (t.kind == Kind::node) {
        for (auto& node : data.overrides) if (match(t, node, Scope::node)) return storeChecked(node.values, std::move(p));
        if (data.overrides.size() >= 4096) return false;
        return storeChecked(data.overrides.emplace_back(t.node, Properties{}).values, std::move(p));
    }
    if (t.kind == Kind::skin) {
        for (auto& skin : data.skin) if (match(t, skin, Scope::node)) return storeChecked(skin.values, std::move(p));
        if (data.skin.size() >= 4096 || !t.mask) return false;
        return storeChecked(data.skin.emplace_back(t.mask, t.first, Properties{}).values, std::move(p));
    }
    for (auto& row : data.gear) if (match(t, row, Scope::node)) return storeChecked(row.values, std::move(p));
    if (data.gear.size() >= 4096 || t.item.empty() || (t.kind == Kind::armor && t.addon.empty())) return false;
    return storeChecked(data.gear.emplace_back(t.item, t.addon, t.node, t.kind == Kind::weapon, t.first, Properties{}).values,
        std::move(p));
}

} // namespace

void mergeProperties(Properties& values,const Properties& incoming)
{
    // Imported metadata can include properties that have no live setter.
    // Keep them inert, using the same key/index identity as a live read.
    if (incoming.empty()) return;
    Properties combined;
    std::map<std::pair<std::uint16_t,std::int16_t>,std::size_t> indices;
    auto add=[&](const Property& p) {
        const auto key=std::pair{p.key,propertyIndex(p.key,p.index)};
        const auto [it,inserted]=indices.try_emplace(key,combined.size());
        if (inserted) {
            if (combined.size()>=1024) throw std::length_error("Too many properties for preset override");
            combined.push_back(p);
        } else combined[it->second]=p;
    };
    for (const auto& p:values) add(p);
    for (const auto& p:incoming) add(p);
    values.swap(combined);
}

bool put(Properties& props,Property p)
{
    return valid(p) && storeChecked(props,std::move(p));
}

bool put(AppearanceData& data,const Target& t,Property p)
{
    return valid(p) && storeChecked(data,t,std::move(p));
}

bool record(AppearanceData& data,const Target& t,Property p)
{
    // OverrideVariant also accepts transform values through the generic
    // registrations. These are readable metadata. They do not create a
    // named transform owner or directly drive a shader.
    if (p.key<=24) return put(data,t,std::move(p));
    if (p.index < -1 || p.index>255) return false;
    if (p.key>=30 && p.key<=32) {
        const auto* n=std::get_if<float>(&p.data);
        if (p.type!=4 || !n || !(std::abs(*n)<=10000)) return false;
    } else if (p.key==33) {
        if (p.type!=3 || !std::holds_alternative<std::int32_t>(p.data)) return false;
    } else if (p.key==40) {
        const auto* name=std::get_if<std::string>(&p.data);
        if (p.type!=2 || !name || name->size()>1024 ||
            std::ranges::any_of(*name,[](unsigned char c){return c<32;})) return false;
    } else return false;
    return storeChecked(data,t,std::move(p));
}

void visitStored(const AppearanceData& data,Kind kind,bool player,const StoredVisitor& visitor)
{
    if (!visitor) return;
    if (kind==Kind::skin) {
        for (const auto& row:data.skin) if (!row.firstPerson || player)
            visitor({kind,{},{},{},row.slotMask,row.firstPerson},row.values);
        return;
    }
    const auto both=[&](Target t,const Properties& props) {
        visitor(t,props);
        if (player) {t.first=true;visitor(t,props);}
    };
    if (kind==Kind::node) {
        for (const auto& row:data.overrides) both({kind,{},{},row.node},row.values);
        return;
    }
    for (const auto& row:data.gear) {
        if ((kind==Kind::weapon)!=row.weapon) continue;
        Target target{kind,row.item,row.addon,row.node};
        if (!row.weapon) both(target,row.values);
        else if (!row.firstPerson || player) {
            target.first=row.firstPerson;
            visitor(target,row.values);
        }
    }
}

bool setTemporary(Temporary& edits,const Target& target,Property property)
{
    if (!valid(property) || target.node.size()>1024 || target.item.size()>1024 || target.addon.size()>1024)
        return false;
    if (((target.kind==Kind::armor || target.kind==Kind::weapon) && target.item.empty()) ||
        (target.kind==Kind::armor && target.addon.empty()) || (target.kind==Kind::skin && !target.mask)) return false;
    auto key=target;
    key.node=lower(key.node);
    if (edits.size()>=4096 && !edits.contains(key)) return false;
    return put(edits[key],std::move(property));
}

void supersede(Temporary& edits,const Target& target,const Property& p)
{
    auto key=target;
    key.node=lower(key.node);
    auto drop=[&] {
        auto row=edits.find(key);
        if (row==edits.end()) return;
        std::erase_if(row->second,[&](const Property& item) {
            return item.key==p.key && propertyIndex(item.key,item.index)==propertyIndex(p.key,p.index);
        });
        if (row->second.empty()) edits.erase(row);
    };
    drop();
    if (key.kind==Kind::armor || key.kind==Kind::node) {
        key.first=!key.first;
        drop();
    }
}

NodeViews nodeViews(const AppearanceData& look,const Temporary* edits,bool player)
{
    NodeViews out;
    for (const auto& row:look.overrides) out[0][lower(row.node)]=row.values;
    if (player) out[1]=out[0];
    if (edits) for (const auto& [target,props]:*edits) {
        if (target.kind!=Kind::node || (target.first && !player)) continue;
        auto& values=out[target.first][lower(target.node)];
        for (const auto& p:props) put(values,p);
    }
    return out;
}

bool erase(AppearanceData& data, const Target& t, Scope scope, std::optional<std::uint16_t> key, std::int16_t index)
{
    bool changed{};
    const auto remove = [&](auto& rows) {
        for (auto& row : rows) {
            if (!match(t, row, scope)) continue;
            changed |= std::erase_if(row.values, [&](const Property& v) {
                return !key || (v.key == *key && propertyIndex(*key,v.index) == propertyIndex(*key,index));
            }) != 0;
        }
        std::erase_if(rows, [](const auto& r) { return r.values.empty(); });
    };
    if (t.kind == Kind::node) remove(data.overrides);
    else if (t.kind == Kind::skin) remove(data.skin);
    else remove(data.gear);
    return changed;
}

Paint paint(const AppearanceData& data, Overlay slot)
{
    const auto* props = get(data, target(slot));
    if (!props) return {};
    Paint p;
    if (const auto* prop = get(*props, 9, 0)) {
        if (const auto* path = std::get_if<std::string>(&prop->data)) p.texture = *path;
    }
    const auto rgb = [&](std::uint16_t key, std::uint32_t fallback) {
        if (const auto* prop = get(*props, key)) {
            if (const auto* n = std::get_if<std::int32_t>(&prop->data)) return std::uint32_t(*n) & 0xffffffU;
        }
        return fallback;
    };
    const auto alpha = [&](std::uint16_t key, float fallback) {
        if (const auto* prop = get(*props, key)) {
            if (const auto* n = std::get_if<float>(&prop->data)) fallback = std::clamp(*n, 0.0F, 1.0F);
        }
        return static_cast<std::uint32_t>(std::lround(fallback * 255)) << 24;
    };
    p.color = rgb(7,0xffffff) | alpha(8, p.texture.empty() ? 0.0F : 1.0F);
    p.glow = rgb(0,0) | alpha(1,0);
    return p;
}

bool setPaint(AppearanceData& data, Overlay slot, const Paint& change)
{
    const auto t = target(slot);
    if (t.node.empty() || !menu::texture(change.texture)) return false;
    auto entry=std::ranges::find_if(data.overrides,[&](const auto& row){return match(t,row,Scope::node);});
    const bool fresh=entry==data.overrides.end();
    if (fresh && data.overrides.size()>=4096) return false;
    Properties staged=fresh ? Properties{} : entry->values;
    if (!put(staged,string(9,change.texture,0)) ||
        !put(staged,integer(7,change.color&0xffffff)) ||
        !put(staged,number(8,static_cast<float>(change.color>>24)/255.F)) ||
        !put(staged,integer(0,change.glow&0xffffff)) ||
        !put(staged,number(1,static_cast<float>(change.glow>>24)/255.F))) return false;
    if (fresh) data.overrides.emplace_back(t.node,std::move(staged));
    else entry->values.swap(staged);
    data.overlays=true;
    return true;
}

PaintCatalog::Key PaintCatalog::key(unsigned region,std::string_view path)
{
    auto normalized = lower(path);
    std::ranges::replace(normalized,'\\','/');
    return {region,std::move(normalized)};
}

std::optional<PaintCatalog::Channels> PaintCatalog::parse(std::string_view text)
{
    if (text.size() > 8200) return {};
    Channels out;
    auto partsList = split(text,'|');
    if (partsList.empty() || partsList.size() > 8) return {};
    out.fill("ignore");
    for (unsigned i=0; i<partsList.size(); ++i) {
        if (i && lower(partsList[i]) == "ignore") continue;
        if (!menu::texture(partsList[i])) return {};
        out[i] = partsList[i];
    }
    return out;
}

std::optional<std::string> PaintCatalog::registerRow(unsigned region,std::string_view row)
{
    const auto separator = row.find(";;");
    if (separator == row.npos || separator == 0 || separator > 1024 || region >= 4) return {};
    const auto files = row.substr(separator+2);
    auto parsed = parse(files);
    if (!parsed) return {};
    if (files.contains('|') && !parsed->front().empty()) {
        auto id = key(region,parsed->front());
        if (entries_.size() >= 16384 && !entries_.contains(id)) return {};
        entries_.try_emplace(std::move(id),*parsed);
    }
    return std::string(row.substr(0,separator+2))+parsed->front();
}

bool PaintCatalog::select(AppearanceData& data,Overlay slot,std::string_view selection) const
{
    auto channels = parse(selection);
    if (!channels || slot.region >= 4) return false;
    auto previous = paint(data,slot);
    auto t = target(slot);
    if (t.node.empty()) return false;
    if (!selection.contains('|')) {
        auto it = entries_.find(key(slot.region,channels->front()));
        if (it != entries_.end()) channels = it->second;
    }
    // Commit all selected channels and color properties together.
    AppearanceData staged;
    auto entry=std::ranges::find_if(data.overrides,[&](const auto& row){return match(t,row,Scope::node);});
    if (entry!=data.overrides.end()) staged.overrides.push_back(*entry);
    else if (data.overrides.size()>=4096) return false;
    // Retain independent NiOverride values. Remove only the old channels
    // still matching this menu's previous extended paint registration.
    auto old = entries_.find(key(slot.region,previous.texture));
    for (std::int16_t i=1; i<8; ++i) {
        const auto& path = (*channels)[i];
        if (path != "ignore") {
            if (path.empty()) erase(staged,t,Scope::node,9,i);
            else if (!put(staged,t,string(9,path,i))) return false;
        } else if (old != entries_.end()) {
            if (auto* props = get(staged,t)) {
                auto* prop = get(*props,9,i);
                auto* value = prop ? std::get_if<std::string>(&prop->data) : nullptr;
                if (value && *value == old->second[i]) erase(staged,t,Scope::node,9,i);
            }
        }
    }
    previous.texture = channels->front();
    if (previous.texture.empty()) previous.color &= 0xffffff;
    if (!setPaint(staged,slot,previous)) return false;
    if (entry==data.overrides.end()) data.overrides.push_back(std::move(staged.overrides.front()));
    else entry->values.swap(staged.overrides.front().values);
    data.overlays=true;
    return true;
}

bool visible(const AppearanceData& data,bool player,bool playerOnly,bool attachment)
{
    // Native membership belongs to an actor. Merely adding a named
    // NiOverride property does not enroll an NPC in the player-only mode.
    if (player || data.overlays.value_or(false)) return true;
    return !playerOnly && (attachment || !data.overlays.has_value());
}

bool active(const AppearanceData& data, bool player)
{
    if (data.overlays) return *data.overlays;
    return player || std::ranges::any_of(data.overrides, [](const auto& row) { return overlay(row.node).has_value(); });
}

}  // namespace orm::materials
