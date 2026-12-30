// SPDX-License-Identifier: GPL-3.0-or-later
#include "orm/PresetSelection.h"
#include "orm/Face.h"
#include "orm/HeadParts.h"
#include "orm/Materials.h"
#include "orm/Text.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <set>
#include <stdexcept>
#include <utility>

namespace orm::selection {
namespace {

// TESNPC::FaceData::Parts and ::Morphs. Leave the undocumented preset
// slot and the engine's final reserved morph untouched on a partial load.
constexpr std::array<std::uint32_t,4> presetGroups{nose,0,eyes,lips};
constexpr std::array<std::uint32_t,19> morphGroups{
    nose,nose,face,face,face,face,face,eyes,eyes,eyes,eyes,eyes,lips,lips,face,face,face,eyes,0
};
// BGSHeadPart::HeadPartType, not the 'type' field in serialized headParts.
constexpr std::array<std::uint32_t,orm::face::primaryTypes> partGroups{face,face,eyes,hair,hair,face,eyes};

bool copyShape(auto& dest,const auto& source,const auto& groups,std::uint32_t mask)
{
    if (source.size()>groups.size()) throw std::invalid_argument("Too many native face values");
    bool copied=false;
    for (std::size_t i=0;i<source.size();++i) {
        if (!(groups[i]&mask)) continue;
        if (i>=dest.size()) throw std::invalid_argument("Incomplete player face capture");
        dest[i]=source[i];
        copied=true;
    }
    return copied;
}

// An incoming full or ESL index belongs to another load order. Register
// the installed identity without replacing the player's existing mappings.
Part rebase(Preset& out,const ResolvedPart& part,std::uint32_t ordinal)
{
    const auto id=part.formId;
    const auto index=id>>((id>>24)==0xFE ? 12 : 24);
    if (!id || (id>>24)==0xFF) throw std::invalid_argument("Unstable selected head part");
    const auto [entry,added]=out.mods.try_emplace(index,part.plugin);
    const auto name=lower(part.plugin);
    if (!added && lower(entry->second)!=name) throw std::invalid_argument("Conflicting live plugin indices");
    if (added && std::ranges::none_of(out.modNames,[&](const auto& s){return lower(s)==name;}))
        out.modNames.push_back(entry->second);
    return {ordinal,id,formIdentifier(entry->second,id)};
}

void checkHosts(const AppearanceData& data,const std::vector<ResolvedPart>& parts)
{
    std::set<std::string> seen;
    for (const auto& [path,mesh]:data.sculpt) {
        if (mesh.offsets.empty()) continue;
        const auto key=orm::face::pathKey(path);
        if (key.empty() || !seen.insert(key).second)
            throw std::invalid_argument("Ambiguous Sculpt host "+path);
        bool found=false;
        for (const auto& part:parts) {
            if (orm::face::pathKey(part.host)!=key) continue;
            if (!part.vertices || part.vertices>65535)
                throw std::invalid_argument("Missing or unreadable Sculpt mesh "+path);
            if ((mesh.vertices && mesh.vertices!=part.vertices) ||
                mesh.offsets.rbegin()->first>=part.vertices)
                throw std::invalid_argument("Incompatible Sculpt vertices for "+path);
            found=true;
        }
        if (!found) throw std::invalid_argument("Selected head lacks Sculpt host "+path);
    }
}

bool selectParts(Result& result,const Preset& incoming,std::uint32_t mask,const Resolver& resolve)
{
    auto& out=result.preset;
    const bool replace=(mask&(face|eyes|hair)) && !incoming.parts.empty();
    const bool importSculpt=(mask&sculpt) && std::ranges::any_of(incoming.extra.sculpt,
        [](const auto& item){return !item.second.offsets.empty();});
    if (!replace && !importSculpt) return false;
    if (!resolve || out.parts.size()>orm::face::maxHeadParts)
        throw std::invalid_argument("Cannot inspect current head parts");

    std::vector<ResolvedPart> live;
    std::set<std::uint32_t> ordinals;
    for (const auto& part:out.parts) {
        auto item=resolve(formKey(part,out));
        if (!item || !ordinals.insert(part.ordinal).second)
            throw std::invalid_argument("Missing or ambiguous current head part");
        live.push_back(std::move(*item));
    }

    std::set<std::uint32_t> supplied;
    if (replace) for (const auto& part:incoming.parts) {
        const auto key=formKey(part,incoming);
        const auto item=resolve(key);
        if (!item) {
            // A missing plugin's part type is unknowable. Keep the live
            // part rather than substituting by ordinal or by filename.
            result.skipped.push_back(key.plugin.empty()?key.editorId:formIdentifier(key.plugin,key.localId));
            continue;
        }
        if (item->type>=partGroups.size()) {
            if (mask&face) throw std::invalid_argument("Unsupported selected head part type");
            continue;
        }
        if (!(partGroups[item->type]&mask)) continue;
        if (!supplied.insert(item->type).second ||
            std::ranges::count(live,item->type,&ResolvedPart::type)>1)
            throw std::invalid_argument("Ambiguous selected head part type");
        const auto at=std::ranges::find(live,item->type,&ResolvedPart::type);
        if (at==live.end()) {
            if (live.size()>=orm::face::maxHeadParts) throw std::invalid_argument("Too many head parts");
            std::uint32_t slot{};
            while (ordinals.contains(slot)) ++slot;
            ordinals.insert(slot);
            out.parts.push_back(rebase(out,*item,slot));
            live.push_back(*item);
        } else {
            auto& dst=out.parts[static_cast<std::size_t>(at-live.begin())];
            dst=rebase(out,*item,dst.ordinal);
            *at=*item;
        }
    }

    constexpr auto primary=orm::face::faceType;
    if ((mask&face) && !result.skipped.empty() && !supplied.contains(primary))
        throw std::invalid_argument("Missing preset dependency without a unique primary face");
    if (importSculpt) out.extra.sculpt=incoming.extra.sculpt;
    if (importSculpt || !supplied.empty()) {
        if (std::ranges::count(live,primary,&ResolvedPart::type)!=1)
            throw std::invalid_argument("Selected appearance needs a unique primary face");
        // Check retained edits as well. Replacing the face alone must not
        // strand the player's Sculpt offsets on a different topology.
        checkHosts(out.extra,live);
    }
    return importSculpt || !supplied.empty();
}

// Keep the order and values of unaddressed slots, including non-overlay
// nodes that happen to be stored alongside tattoos in the same JSON array.
template<class Row,class Key>
bool copySlots(std::vector<Row>& dest,const std::vector<Row>& source,Key key)
{
    using Slot=typename decltype(key(source.front()))::value_type;
    std::map<Slot,std::size_t> rows;
    for (std::size_t i=0;i<dest.size();++i)
        if (const auto slot=key(dest[i])) rows.try_emplace(*slot,i);
    bool copied=false;
    for (const auto& row:source) {
        const auto slot=key(row);
        if (!slot || row.values.empty()) continue;
        const auto [entry,added]=rows.try_emplace(*slot,dest.size());
        if (added) {
            if (dest.size()>=4096) throw std::invalid_argument("Too many selected material slots");
            dest.push_back(row);
        } else materials::mergeProperties(dest[entry->second].values,row.values);
        copied=true;
    }
    return copied;
}

float interpolate(float from,float to,float amount,float minimum,float maximum)
{
    if (!(from>=minimum && from<=maximum && to>=minimum && to<=maximum))
        throw std::invalid_argument("Value outside the supported blend range");
    return std::lerp(from,to,amount);
}

void blendBody(Preset& values,const Preset& current,const Preset& incoming,float amount)
{
    if (incoming.weight) {
        if (!current.weight) throw std::invalid_argument("Missing current body weight");
        values.weight=interpolate(*current.weight,*incoming.weight,amount,0,100);
    }
    if (incoming.extra.body.empty()) return;
    // The body store replaces each imported owner's entire group. Preserve
    // other rows for that owner, including zero-valued OBody markers, and
    // update existing keys in place so their registration order is stable.
    auto& rows=values.extra.body;
    rows=current.extra.body;
    values.bodyRegistrationOrder=true;
    for (const auto& [name,keys]:incoming.extra.body) {
        if (keys.empty()) throw std::invalid_argument("Body morph lacks an owner");
        auto& dest=rows[name];
        if (rows.size()>8192) throw std::invalid_argument("Too many blended body morphs");
        const auto update=[&](const std::string& owner,float value) {
            auto& weight=dest[owner];
            if (dest.size()>4096) throw std::invalid_argument("Too many blended body owners");
            weight=interpolate(weight,value,amount,-10000,10000);
        };
        // Match characters::prepareBody for legacy files. A repaired file
        // already carries the resolved registration order.
        if (incoming.bodyRegistrationOrder) keys.inOrder(update);
        else for (const auto& [owner,value]:keys) update(owner,value);
    }
}

void blendSculpt(AppearanceData& values,const AppearanceData& current,
    const AppearanceData& incoming,float amount)
{
    if (std::ranges::none_of(incoming.sculpt,[](const auto& row){return !row.second.offsets.empty();}))
        return;
    values.sculpt=current.sculpt;
    std::map<std::string,SculptHost*> hosts;
    for (auto& [path,host]:values.sculpt) {
        if (!hosts.emplace(orm::face::pathKey(path),&host).second)
            throw std::invalid_argument("Ambiguous current Sculpt host "+path);
    }
    std::set<std::string> seen;
    for (const auto& [path,source]:incoming.sculpt) {
        const auto key=orm::face::pathKey(path);
        if (key.empty() || !seen.insert(key).second)
            throw std::invalid_argument("Ambiguous Sculpt host "+path);
        if (source.offsets.empty()) continue;
        const auto found=hosts.find(key);
        auto& dest=found==hosts.end() ? values.sculpt[path] : *found->second;
        if (values.sculpt.size()>256) throw std::invalid_argument("Too many blended Sculpt hosts");
        if (!source.vertices || (dest.vertices && dest.vertices!=source.vertices))
            throw std::invalid_argument("Missing or incompatible Sculpt vertex count for "+path);
        dest.vertices=source.vertices;
        // Sparse edits leave unmentioned vertices alone. merge checks the
        // resulting indices and vertex counts against the actual live TRI.
        for (const auto& [index,to]:source.offsets) {
            auto& from=dest.offsets[index];
            from.x=interpolate(from.x,to.x,amount,-10000,10000);
            from.y=interpolate(from.y,to.y,amount,-10000,10000);
            from.z=interpolate(from.z,to.z,amount,-10000,10000);
        }
    }
}

} // namespace

Result merge(const Preset& current,const Preset& incoming,std::uint32_t mask,const Resolver& resolve)
{
    if (!mask || (mask&~std::uint32_t{all})) throw std::invalid_argument("Invalid preset selection");
    Result result{current,{}};
    auto& out=result.preset;
    auto& look=out.extra;
    const auto& src=incoming.extra;
    bool copied=selectParts(result,incoming,mask,resolve);
    copied|=copyShape(out.presets,incoming.presets,presetGroups,mask);
    copied|=copyShape(out.morphs,incoming.morphs,morphGroups,mask);
    if ((mask&face) && !src.custom.empty()) {
        look.custom=src.custom;
        copied=true;
    }
    if ((mask&hair) && incoming.hairColor) {
        out.hairColor=incoming.hairColor;
        look.hair.reset();
        copied=true;
    }
    if (mask&tints) {
        // The repair pass may have dropped individual missing masks. Keep
        // those live slots in the result and overwrite only supplied indices.
        for (const auto& row:incoming.tints) {
            const auto slot=std::ranges::find(out.tints,row.index,&Tint::index);
            if (slot==out.tints.end()) out.tints.push_back(row);
            else *slot=row;
            copied=true;
        }
    }
    if (mask&body) {
        if (incoming.weight) {out.weight=incoming.weight;copied=true;}
        if (!src.body.empty()) {
            look.body=src.body;
            out.bodyRegistrationOrder=incoming.bodyRegistrationOrder;
            copied=true;
        }
    }
    if (mask&overlays) {
        copied|=copySlots(look.overrides,src.overrides,
            [](const NodeOverride& row){return materials::overlay(row.node);});
        if (src.overlays) {look.overlays=src.overlays;copied=true;}
    }
    if (mask&skin) {
        if (!incoming.headTexture.empty()) {out.headTexture=incoming.headTexture;copied=true;}
        for (const auto& [index,path]:src.faceTextures) {
            look.faceTextures.insert_or_assign(index,path);
            copied=true;
        }
        copied|=copySlots(look.skin,src.skin,[](const SkinOverride& row) {
            return std::optional{std::pair{row.firstPerson,row.slotMask}};
        });
    }
    if ((mask&transforms) && !src.transforms.empty()) {
        look.transforms=src.transforms;
        copied=true;
    }
    if (!copied) throw std::invalid_argument("Preset contains no available data for this selection");
    return result;
}

void numericSource(Preset& incoming)
{
    Preset values;
    values.morphs=std::move(incoming.morphs);
    if (values.morphs.size()==morphGroups.size()) values.morphs.pop_back();
    values.weight=incoming.weight;
    values.extra.body=std::move(incoming.extra.body);
    values.bodyRegistrationOrder=incoming.bodyRegistrationOrder;
    values.extra.sculpt=std::move(incoming.extra.sculpt);
    incoming=std::move(values);
}

Result blend(const Preset& current,const Preset& incoming,std::uint32_t mask,
    const Resolver& resolve,std::uint32_t percent)
{
    if (!mask || (mask&~blendMask)) throw std::invalid_argument("Choose only numeric preset groups to blend");
    if (!percent || percent>=100) throw std::invalid_argument("Partial strength must be 1 to 99 percent");
    const float amount=static_cast<float>(percent)/100.F;
    // Build a numeric projection even if the caller supplied a full preset.
    // A custom slider can be a preset index or a head part selection.
    Preset values;
    if (mask&(face|eyes|nose|lips)) {
        if (incoming.morphs.size()>morphGroups.size()) throw std::invalid_argument("Too many native face values");
        values.morphs=incoming.morphs;
        for (std::size_t i=0;i<values.morphs.size();++i) {
            if (!(morphGroups[i]&mask)) continue;
            if (i>=current.morphs.size()) throw std::invalid_argument("Incomplete player face capture");
            values.morphs[i]=interpolate(current.morphs[i],values.morphs[i],amount,-10,10);
        }
    }
    if (mask&body) blendBody(values,current,incoming,amount);
    if (mask&sculpt) blendSculpt(values.extra,current.extra,incoming.extra,amount);
    return merge(current,values,mask,resolve);
}

} // namespace orm::selection
