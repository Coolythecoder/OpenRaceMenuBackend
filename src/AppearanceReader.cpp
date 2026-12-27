#include "orm/AppearanceReader.h"
#include "orm/Skeleton.h"

namespace orm {

const AppearanceData* AppearanceReader::find(Subject id) const
{
    const auto it=rows_.find(id);
    return it==rows_.end() ? nullptr : &it->second;
}

std::optional<Property> AppearanceReader::property(Subject id,const materials::Target& t,
    std::uint16_t key,std::int16_t index) const
{
    std::scoped_lock lock(mutex_);
    if (const auto* data=find(id))
        if (const auto* list=materials::get(*data,t))
            if (const auto* p=materials::get(*list,key,index)) return *p;
    return {};
}

bool AppearanceReader::overlays(Subject id) const
{
    std::scoped_lock lock(mutex_);
    const auto* data=find(id);
    return data && data->overlays.value_or(false);
}

std::optional<std::uint32_t> AppearanceReader::hair(Subject id) const
{
    std::scoped_lock lock(mutex_);
    if (const auto* data=find(id)) return data->hair;
    return {};
}

AppearanceData AppearanceReader::materialsFor(Subject id,std::optional<materials::Kind> kind) const
{
    using materials::Kind;
    AppearanceData result;
    std::scoped_lock lock(mutex_);
    const auto* data=find(id);
    if (!data) return result;
    if (!kind || *kind==Kind::node) result.overrides=data->overrides;
    if (!kind || *kind==Kind::skin) result.skin=data->skin;
    if (!kind) {
        result.gear=data->gear;
        result.hair=data->hair;
        result.overlays=data->overlays;
        result.faceTextures=data->faceTextures;
    } else if (*kind==Kind::weapon || *kind==Kind::armor) {
        for (const auto& row:data->gear) if (row.weapon==(*kind==Kind::weapon)) result.gear.push_back(row);
    }
    return result;
}

AppearanceData AppearanceReader::transformsFor(Subject id,std::optional<bool> first) const
{
    AppearanceData result;
    std::scoped_lock lock(mutex_);
    if (const auto* data=find(id)) {
        if (!first) result.transforms=data->transforms;
        else for (const auto& row:data->transforms)
            if (row.firstPerson==*first) result.transforms.push_back(row);
    }
    return result;
}

Properties AppearanceReader::transform(Subject id,bool first,const char* node,const char* key) const
{
    if (!node || !key) return {};
    std::scoped_lock lock(mutex_);
    if (const auto* data=find(id)) for (const auto& row:data->transforms) {
        if (row.firstPerson!=first || !obm::NameEqual{}(row.node,node)) continue;
        // Older records can contain both spellings. Prefer an exact match.
        if (auto it=row.keys.find(key);it!=row.keys.end()) return it->second;
        for (const auto& [name,props]:row.keys) if (obm::NameEqual{}(name,key)) return props;
    }
    return {};
}

std::vector<std::string> AppearanceReader::transformNames(Subject id,bool first) const
{
    std::vector<std::string> result;
    std::scoped_lock lock(mutex_);
    if (const auto* data=find(id)) for (const auto& row:data->transforms)
        if (row.firstPerson==first) result.push_back(row.node);
    return result;
}

std::vector<std::string> AppearanceReader::transformKeys(Subject id,bool first,std::string_view node) const
{
    std::vector<std::string> result;
    std::scoped_lock lock(mutex_);
    if (const auto* data=find(id)) for (const auto& row:data->transforms)
        if (row.firstPerson==first && obm::NameEqual{}(row.node,node))
            for (const auto& [name,props]:row.keys) result.push_back(name);
    return result;
}

std::string AppearanceReader::destination(Subject id,bool first,std::string_view node) const
{
    std::scoped_lock lock(mutex_);
    if (const auto* data=find(id)) return skeleton::destination(*data,first,node);
    return {};
}

}  // namespace orm
