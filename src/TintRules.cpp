#include "orm/Dyes.h"
#include "orm/TintFiles.h"
#include "orm/Face.h"
#include "orm/MenuData.h"

#include <tinyxml2.h>

#include <iterator>
#include <stdexcept>

namespace orm::dyes {
namespace {

using Element = tinyxml2::XMLElement;

std::string attr(const Element& item, const char* name, std::string_view fallback = {})
{
    const auto* input = item.Attribute(name);
    return std::string(input ? trim(input) : fallback);
}

void setColor(Mask& mask,std::optional<ID> color,std::optional<float> alpha,bool embedded)
{
    if (alpha && !std::isfinite(*alpha)) alpha.reset();
    if (alpha) *alpha=std::clamp(*alpha,0.F,1.F);
    mask.declaration=DeclaredTint{color,alpha,embedded};
    mask.argb=0x00ffffffU;
    if (color==0xfffffffeU) mask.source=ColorSource::skin;
    else if (color==0xffffffffU) mask.source=ColorSource::hair;
    else if (color) mask.argb=*color;
    // SKEE ORs MASKA or the XML alpha into the packed input. The template
    // callback below reports only the separate opacity channel.
    if (alpha) mask.argb|=static_cast<ID>(*alpha*255)<<24;
}

std::optional<Mask> parse(const Element& m, int slot, int ordinal, bool remap)
{
    Mask layer;
    layer.slot = slot;
    layer.index = m.IntAttribute("index",ordinal);
    layer.colorIndex = remap ? m.IntAttribute("slot",-1) : layer.index;
    if (layer.index < 0 || layer.index > 127 || layer.colorIndex > 127 || layer.colorIndex < -1) return {};
    layer.path = attr(m,"path");
    if (!menu::texture(layer.path)) return {};
    layer.blend = attr(m,"blend","overlay");
    if (layer.blend.size() > 128) return {};
    const auto type = lower(attr(m,"type","mask"));
    if (type.starts_with("normal")) layer.type = 0;
    else if (type.starts_with("mask")) layer.type = 1;
    else if (type.starts_with("color") || type.starts_with("solid")) layer.type = 2;
    else layer.type = natural(type).value_or(256);
    if (layer.type > 255) return {};
    auto color = lower(attr(m,"color","ffffff"));
    std::optional<ID> rgb;
    if (color.starts_with("skin") || color=="-2") rgb=0xfffffffeU;
    else if (color.starts_with("hair") || color=="-1") rgb=0xffffffffU;
    else {
        if (color.starts_with('#')) color.erase(0,1);
        rgb=natural(color,16);
        if (!rgb) return {};
    }
    const auto alpha=m.FloatAttribute("alpha",0);
    if (!std::isfinite(alpha)) return {};
    setColor(layer,rgb,alpha,false);
    return layer;
}

}  // namespace

std::vector<std::string> tintFiles(const std::filesystem::path& data)
{
    namespace fs=std::filesystem;
    const auto base=data/tintRoot;
    std::error_code ec;
    if (!fs::is_directory(base,ec)) {
        if (ec && ec!=std::errc::no_such_file_or_directory) throw fs::filesystem_error("TintData",base,ec);
        return {};
    }
    const auto root=fs::canonical(base);
    std::set<fs::path> visited;
    std::vector<fs::path> folders{base};
    std::vector<std::string> result;
    while (!folders.empty()) {
        auto folder=std::move(folders.back());
        folders.pop_back();
        const auto real=fs::canonical(folder);
        const auto relative=real.lexically_relative(root);
        if (relative.empty() || *relative.begin()==".." || !visited.emplace(real).second) continue;
        for (const auto& entry:fs::directory_iterator(folder)) {
            const auto status=entry.symlink_status();
            if (fs::is_directory(status)) {
                if (entry.path().filename().native().starts_with('.')) continue;
                if (visited.size()+folders.size()>=65536) throw std::length_error("Too many TintData folders");
                folders.push_back(entry.path());
            } else if (fs::is_regular_file(status) && lower(entry.path().extension().string())==".xml") {
                auto name=entry.path().lexically_relative(data).generic_string();
                std::ranges::replace(name,'/','\\');
                if (name.size()>1024) throw std::length_error("Oversized TintData path");
                if (result.size()>=65536) throw std::length_error("Too many TintData files");
                result.push_back(std::move(name));
            }
        }
    }
    // SKEEFixedString's order ignores case. Retain a deterministic tie break
    // on case-sensitive filesystems so overrides remain reproducible.
    std::ranges::sort(result,[](const auto& a,const auto& b) {
        const auto x=lower(a),y=lower(b);
        return x==y ? a<b : x<y;
    });
    return result;
}

std::string textureKey(std::string_view value)
{
    auto path=lower(trim(value));
    std::string normalized;
    normalized.reserve(path.size());
    for (char ch:path) {
        if (ch=='/' || ch=='\\') {
            if (!normalized.empty() && normalized.back()!='\\') normalized.push_back('\\');
        } else normalized.push_back(ch);
    }
    // A selector is compared only with material names. Never use this
    // normalization to authorize reading a file or to rewrite a mask path.
    if (normalized.starts_with("textures\\")) normalized.erase(0,9);
    else if (const auto at=normalized.find("\\textures\\");at!=std::string::npos) normalized.erase(0,at+10);
    return normalized;
}

void Catalog::read(std::string_view xml)
{
    tinyxml2::XMLDocument doc;
    if (xml.empty() || xml.size() > 8*1024*1024 || xml.contains('\0') ||
        doc.Parse(xml.data(),xml.size()) != tinyxml2::XML_SUCCESS) throw std::invalid_argument("Malformed tint XML");
    const auto* root = doc.FirstChildElement("tintmasks");
    if (!root) throw std::invalid_argument("Missing tintmasks");
    for (auto* model = root->FirstChildElement("object"); model; model = model->NextSiblingElement("object")) {
        const auto path = face::pathKey(attr(*model,"path"));
        if (!path.ends_with(".nif") || path.size() > 1024 || path.contains("..") ||
            (definitions_.size() >= 65536 && !definitions_.contains(path))) continue;
        auto& data=definitions_[path];
        auto& entries=data.entries;
        if (model->BoolAttribute("override")) entries.clear();
        const bool remap = data.remappable = model->BoolAttribute("remappable");
        int ordinal = 0;
        for (auto* g = model->FirstChildElement("geometry"); g; g = g->NextSiblingElement("geometry")) {
            if (remap) ordinal = 0;
            const auto shape = lower(attr(*g,"name"));
            const auto texture = attr(*g,"texture",attr(*g,"diffuse","0"));
            const auto slot = natural(texture);
            if (shape.size() > 1024 || (slot && *slot > 8) || (!slot && !menu::texture(texture))) continue;
            const auto target = static_cast<Index>(slot.value_or(0));
            const auto selector = slot ? std::string{} : textureKey(texture);
            auto it = std::ranges::find_if(entries,[&](const Entry& e) {
                return e.shape == shape && e.slot == target && e.selector == selector;
            });
            if (it == entries.end()) {
                if (entries.size() >= 1024) continue;
                entries.push_back({shape,selector,target,{},{}});
                it = std::prev(entries.end());
            }
            // A geometry override clears layer data, retaining the slot
            // relations. An object override replaced the entire entry above.
            if (g->BoolAttribute("override")) it->masks.clear();
            for (auto* m=g->FirstChildElement("mask"); m; m=m->NextSiblingElement("mask"),++ordinal) {
                if (auto mask=parse(*m,target,ordinal,remap)) {
                    if (remap && mask->colorIndex>=0)
                        it->links[mask->index].insert(mask->colorIndex);
                    it->masks[{target,mask->index}]=std::move(*mask);
                }
            }
            for (auto& [key,mask]:it->masks) {
                mask.extraSlots.clear();
                const auto links=it->links.find(key.second);
                if (links==it->links.end()) {
                    mask.binding=remap || !it->links.empty() ? Binding::unmapped : Binding::direct;
                    mask.colorIndex=it->links.empty() ? key.second : -1;
                } else {
                    // SKEE visits item colors in ascending std::map order.
                    // A single slot can color many masks and vice versa.
                    mask.binding=slot ? Binding::numeric : Binding::diffuse;
                    mask.colorIndex=*links->second.begin();
                    mask.extraSlots.assign(std::next(links->second.begin()),links->second.end());
                }
            }
        }
    }
}

std::optional<Mask> embedded(Index index,std::string_view texture,std::optional<ID> color,std::optional<float> alpha)
{
    if (index < 0 || index >= 128 || texture.empty() || !menu::texture(texture)) return {};
    Mask mask;
    mask.index = mask.colorIndex = index;
    mask.path = texture;
    mask.blend = "normal";
    setColor(mask,color,alpha,true);
    return mask;
}

void TemplatePalette::append(const Masks& masks)
{
    for (const auto& [key,m]:masks) {
        if (m.colorIndex<0 || m.binding==Binding::unmapped) continue;
        // The v0 API reports the unresolved preset, not this actor's current hair or skin.
        const auto rgb=m.source==ColorSource::hair ? 0x00ffffffU :
            m.source==ColorSource::skin ? 0x00fffffeU : (m.argb & 0x00ffffffU);
        const auto opacity=m.declaration && !m.declaration->embedded ?
            static_cast<ID>(m.declaration->alpha.value_or(0.F)*255)<<24 : (m.argb & 0xff000000U);
        m.eachColor([&](Index i) {
            colors[i]=opacity | rgb;
            if (m.binding==Binding::numeric) slots[i]=m.slot;
        });
    }
}

void Palette::append(const Masks& masks)
{
    for (auto& [key,m] : masks) {
        if (m.colorIndex < 0) continue;
        // The menu displays one representative color. Keep every
        // participating slot for edits on multi-texture equipment.
        m.eachColor([&](Index i) {
            colors[i]=m.argb;
            slots[i]=m.slot;
            channels.emplace(m.slot,i);
        });
    }
}

void Palette::append(const Palette& palette)
{
    for (auto [i,argb]:palette.colors) colors[i]=argb;
    for (auto [i,slot]:palette.slots) slots[i]=slot;
    channels.insert(palette.channels.begin(),palette.channels.end());
}

std::map<Index,ID> Palette::current(const Layers& changes) const
{
    auto result=colors;
    for (auto [i,slot]:slots) {
        const auto it=changes.find({static_cast<Index>(slot),i});
        if (it!=changes.end() && it->second.color) result[i]=*it->second.color;
    }
    return result;
}

std::vector<std::pair<ID,ID>> Palette::menuLayers(bool dynamic,const Layers* edits) const
{
    if (colors.empty() || colors.begin()->first<0 || colors.rbegin()->first>=128) return {};
    // OpenRaceMenu displays one row per element. The classic picker
    // expects fifteen slots with separate texture-zero overrides.
    const int count=dynamic ? colors.rbegin()->first+1 : 15;
    const auto active=dynamic && edits ? current(*edits) : colors;
    std::vector<std::pair<ID,ID>> result;
    result.reserve(count);
    for (int i=0;i<count;++i) {
        const ID base=colors.contains(i) ? colors.at(i) : 0;
        const ID color=dynamic ? (active.contains(i) ? active.at(i) : 0) :
            (edits && edits->contains({0,i}) ? edits->at({0,i}).color.value_or(0) : 0);
        result.emplace_back(base,color);
    }
    return result;
}

ColorChanges Palette::changes(const std::map<Index,std::optional<ID>>& incoming) const
{
    ColorChanges result;
    for (const auto& key:channels) {
        const auto it=incoming.find(key.second);
        if (it!=incoming.end()) result.emplace(key,it->second);
    }
    return result;
}

bool Catalog::contains(std::string_view model) const
{
    return definitions_.contains(face::pathKey(model));
}

Masks Catalog::all(std::string_view model) const
{
    Masks result;
    auto it = definitions_.find(face::pathKey(model));
    if (it != definitions_.end()) {
        for (const auto& entry : it->second.entries) result.insert(entry.masks.begin(),entry.masks.end());
    }
    return result;
}

Masks Catalog::channels(std::string_view model) const
{
    Masks result;
    auto it=definitions_.find(face::pathKey(model));
    if (it==definitions_.end()) return result;
    for (const auto& entry:it->second.entries) {
        for (const auto& [key,mask]:entry.masks) {
            // Different geometries may both use layer zero and expose
            // distinct editable channels on the same texture.
            auto add=[&](Index i) {
                auto& m=result[{mask.slot,i}];
                m=mask;
                m.extraSlots.clear();
                m.colorIndex=i;
                if (!it->second.remappable) m.binding=Binding::direct;
                else if (m.binding==Binding::direct) m.binding=Binding::unmapped;
            };
            // Model remapping describes template queries. At render time
            // ApplyMasks always uses the physical layer's own slot map.
            if (it->second.remappable) mask.eachColor(add);
            else add(mask.index);
        }
    }
    return result;
}

Masks Catalog::match(std::string_view model,std::string_view shape,std::string_view diffuse) const
{
    TexturePaths paths;
    paths[0]=diffuse;
    return matchTextures(model,shape,paths);
}

Masks Catalog::matchTextures(std::string_view model,std::string_view shape,const TexturePaths& paths) const
{
    const auto it=definitions_.find(face::pathKey(model));
    if (it==definitions_.end()) return {};
    const auto name=lower(shape);
    // Within each shape, prefer the exact path over the numeric fallback
    // regardless of file order. Named shapes inherit other default layers
    // and replace only defaults for the same texture and mask index.
    TexturePaths normalized;
    using Selected=std::array<const Entry*,std::tuple_size_v<TexturePaths>>;
    std::array<Selected,2> groups{};
    for (std::size_t i=0;i<paths.size();++i) normalized[i]=textureKey(paths[i]);
    for (const auto& entry:it->second.entries) {
        if (!entry.shape.empty() && entry.shape!=name) continue;
        auto& selected=groups[entry.shape.empty() ? 0 : 1];
        const auto choose=[&](std::size_t i) {
            if (!selected[i] || !entry.selector.empty()) selected[i]=&entry;
        };
        if (entry.selector.empty()) {
            if (entry.slot>=0 && static_cast<std::size_t>(entry.slot)<selected.size()) choose(entry.slot);
        } else {
            for (std::size_t i=0;i<normalized.size();++i)
                if (entry.selector==normalized[i]) choose(i);
        }
    }
    Masks result;
    for (const auto& selected:groups) for (std::size_t i=0;i<selected.size();++i) {
        if (!selected[i]) continue;
        const auto slot=static_cast<Index>(i);
        for (const auto& [key,mask]:selected[i]->masks) {
            auto& resolved=result[{slot,key.second}];
            resolved=mask;
            resolved.slot=slot;
        }
    }
    return result;
}

void merge(Masks& masks, const Layers& changes)
{
    for (auto& [key,mask] : masks) {
        if (auto it = changes.find(key); it != changes.end()) {
            const auto& change = it->second;
            if (change.type) mask.type = *change.type;
            if (change.blend) mask.blend = *change.blend;
            if (change.texture) mask.path = *change.texture;
        }
        mask.eachColor([&](Index i) {
            if (auto it=changes.find({mask.slot,i}); it!=changes.end() && it->second.color) {
                mask.argb=*it->second.color;
                mask.source=ColorSource::fixed;
            }
        });
    }
}

unsigned blendMode(std::string_view name)
{
    static constexpr std::string_view modes[] = {"overlay","normal","multiply","lineardodge","screen",
        "colorburn","colordodge","darken","lighten","linearburn","linearlight","softlight",
        "grayscale","tint","color","rnm"};
    const auto key = lower(trim(name));
    if (key == "replace") return 1;
    if (key == "add") return 3;
    for (unsigned i = 0; i < std::size(modes); ++i) if (modes[i] == key) return i;
    return 1; // A missing effect falls back to normal alpha compositing.
}

}  // namespace orm::dyes
