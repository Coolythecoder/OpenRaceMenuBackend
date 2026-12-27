#include "orm/TintAPI.h"
#include "orm/MenuData.h"
#include <algorithm>
#include <limits>

namespace orm::interop {
namespace {
FixedString fixed(const std::string& name)
{
    // StringTable.h stores a case-folded FNV-1a value after the string.
    std::uint64_t hash = 14695981039346656037ULL;
    for (unsigned char c : lower(name)) hash = (hash^c)*1099511628211ULL;
    return {name,static_cast<std::size_t>(hash)};
}
bool valid(std::int32_t index) {return index>=0 && index<128;}
}  // namespace

dyes::Layers overrides(TintAttributes* attributes)
{
    dyes::Layers result;
    if (!attributes) return result;
    std::scoped_lock lock(attributes->mutex);
    for (const auto& [slot,group] : attributes->layers) {
        if (slot<0 || slot>8) continue;
        for (const auto& [i,path] : group.paths)
            if (valid(i) && path && menu::texture(path->text)) result[{slot,i}].texture = path->text;
        for (const auto& [i,color] : group.colors)
            if (valid(i)) result[{slot,i}].color = color;
        for (const auto& [i,blend] : group.blends)
            if (valid(i) && blend && blend->text.size()<=128) result[{slot,i}].blend = blend->text;
        for (const auto& [i,type] : group.types)
            if (valid(i)) result[{slot,i}].type = type;
    }
    return result;
}

TintLayerData describe(const dyes::Masks& masks,std::int32_t texture)
{
    using dyes::ColorSource;
    TintLayerData result;
    for (const auto& [key,m] : masks) {
        if (key.first != texture) continue;
        if (m.declaration || !m.path.empty()) result.textures[m.index] = fixed(m.path);
        if (m.declaration) {
            const auto& source=*m.declaration;
            if (source.color) result.colors[m.index]=static_cast<std::int32_t>(*source.color);
            if (source.alpha) result.alphas[m.index]=*source.alpha;
            // MASKT, MASKC and MASKA have no implicit XML type or blend.
            if (source.embedded) continue;
        } else {
            result.colors[m.index] = m.source == ColorSource::skin ? -2 : m.source == ColorSource::hair ? -1 :
                static_cast<std::int32_t>(m.argb & 0xffffffU);
            result.alphas[m.index] = float(m.argb>>24)/255;
        }
        result.blends[m.index] = fixed(m.blend);
        result.types[m.index] = static_cast<std::uint8_t>(m.type);
        if (m.colorIndex>=0 && (m.binding==dyes::Binding::numeric || m.binding==dyes::Binding::diffuse))
            m.eachColor([&](auto i){result.slots.emplace(i,m.index);});
    }
    return result;
}

std::uint32_t updateSlots(const dyes::Masks& masks,std::uint32_t flags)
{
    std::uint32_t slots{};
    for (auto& [key,m]:masks) {
        if (key.first<0 || key.first>8) continue;
        if (flags==3 || ((flags&1) && m.source==dyes::ColorSource::skin) ||
            ((flags&2) && m.source==dyes::ColorSource::hair)) slots|=1U<<key.first;
    }
    return slots;
}

dyes::Masks TintSources::finalLayers() &&
{
    // Worn and inventory previews only need the last source for each
    // destination. A non-diffuse XML rule must leave MASKT intact.
    if (xml.empty()) return std::move(embedded);
    if (!embedded.empty()) {
        const auto replaced=updateSlots(xml,3);
        std::erase_if(embedded,[&](const auto& row) {
            const auto slot=row.first.first;
            return slot>=0 && slot<=8 && (replaced&(1U<<slot));
        });
        xml.merge(embedded);
    }
    return std::move(xml);
}

dyes::Masks updateLayers(const dyes::Masks& previous,const dyes::Masks& input,std::uint32_t slots)
{
    dyes::Masks result;
    auto selected=[&](auto key){return key.first>=0 && key.first<=8 && (slots&(1U<<key.first));};
    for (const auto& [key,m]:previous) if (!selected(key)) result.emplace(key,m);
    for (const auto& [key,m]:input) if (selected(key) && (m.argb>>24)) result.emplace(key,m);
    return result;
}

std::uint32_t matchingSlots(const dyes::Masks& before,const dyes::Masks& next)
{
    std::uint32_t slots{};
    constexpr auto first=std::numeric_limits<dyes::Index>::lowest();
    for (int slot=0;slot<9;++slot) {
        const auto a=before.lower_bound({slot,first}),end=before.lower_bound({slot+1,first});
        if (a!=end && std::equal(a,end,next.lower_bound({slot,first}),next.lower_bound({slot+1,first})))
            slots|=1U<<slot;
    }
    return slots;
}

bool updates(const dyes::Masks& masks,std::uint32_t flags)
{
    return updateSlots(masks,flags)!=0;
}

}  // namespace orm::interop
