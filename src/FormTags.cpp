#include "orm/FormTags.h"
#include "orm/Text.h"

#include <algorithm>
#include <cstring>

namespace orm {

FormTags::ID FormTags::GetVersion() {return kCurrentPluginVersion;}

void FormTags::Revert()
{
    // Tags are data-file metadata. They remain registered across save changes.
}

bool FormTags::insert(Table& table,ID id,const char* name,const char* label)
{
    if (!name || !*name || std::strlen(name)>1024 || (label && std::strlen(label)>1024)) return false;
    Tag next{lower(name),name,label ? label : ""};
    std::scoped_lock guard(mutex_);
    auto& rows=table[id];
    auto it=std::ranges::find(rows,next.key,&Tag::key);
    if (it==rows.end()) rows.push_back(std::move(next));
    else if (label) *it=std::move(next);
    else return false;
    return true;
}

bool FormTags::remove(Table& table,ID id,const char* name)
{
    if (!name) return false;
    const auto key=lower(name);
    std::scoped_lock guard(mutex_);
    auto it=table.find(id);
    if (it==table.end()) return false;
    auto& rows=it->second;
    if (!std::erase_if(rows,[&](auto& row) {return row.key==key;})) return false;
    if (rows.empty()) table.erase(it);
    return true;
}

bool FormTags::has(const Table& table,ID id,const char* name) const
{
    std::scoped_lock guard(mutex_);
    const auto it=table.find(id);
    if (it==table.end() || it->second.empty()) return false;
    return !name || std::ranges::find(it->second,lower(name),&Tag::key)!=it->second.end();
}

bool FormTags::AddTag(Form f,const char* tag)
{
    // An unresolved form ID would alias every other unbound form.
    // Head part type zero, in the separate part table, remains valid.
    const auto id=f ? id_(f) : 0;
    return id && insert(forms_,id,tag,nullptr);
}

bool FormTags::RemoveTag(Form f,const char* tag)
{
    const auto id=f ? id_(f) : 0;
    return id && remove(forms_,id,tag);
}

bool FormTags::HasTags(Form f)
{
    const auto id=f ? id_(f) : 0;
    return id && has(forms_,id);
}

bool FormTags::HasTag(Form f,const char* tag)
{
    const auto id=f ? id_(f) : 0;
    return id && tag && has(forms_,id,tag);
}

void FormTags::GetTags(Form f,TagVisitor& visitor)
{
    if (const auto id=f ? id_(f) : 0) for (const auto& tag:tags(id)) visitor.Visit(tag.c_str());
}

void FormTags::GetForms(FormVisitor& visitor)
{
    std::vector<ID> ids;
    {
        std::scoped_lock guard(mutex_);
        for (const auto& [id,rows]:forms_) if (!rows.empty()) ids.push_back(id);
    }
    for (auto id:ids) if (auto* form=resolve_(id)) visitor.Visit(form);
}
bool FormTags::AddPartTag(ID type,const char* tag,const char* label)
{
    return label && insert(parts_,type,tag,label);
}
bool FormTags::RemovePartTag(ID type,const char* tag) {return remove(parts_,type,tag);}
bool FormTags::HasPartTags(ID type) {return has(parts_,type);}
bool FormTags::HasPartTag(ID type,const char* tag) {return tag && has(parts_,type,tag);}
void FormTags::GetPartTags(ID type,PartTagVisitor& visitor)
{
    for (const auto& [name,label]:labels(type)) visitor.Visit(name.c_str(),label.c_str());
}

std::vector<std::string> FormTags::tags(ID id) const
{
    std::scoped_lock guard(mutex_);
    std::vector<std::string> result;
    if (auto it=forms_.find(id);it!=forms_.end())
        for (const auto& row:it->second) result.push_back(row.name);
    return result;
}

FormTags::Labels FormTags::labels(ID type) const
{
    std::scoped_lock guard(mutex_);
    Labels result;
    if (auto it=parts_.find(type);it!=parts_.end())
        for (const auto& row:it->second) result.emplace_back(row.name,row.label);
    return result;
}

}  // namespace orm
