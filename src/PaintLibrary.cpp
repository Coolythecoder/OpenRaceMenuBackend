// SPDX-License-Identifier: GPL-3.0-or-later
#include "orm/PaintLibrary.h"
#include "orm/MenuData.h"
#include "orm/Text.h"
#include <algorithm>

namespace orm::paints {
namespace {
bool channels(std::string_view value)
{
    if (value.empty() || value.size()>8200 || value.front()=='|') return false;
    unsigned count=0;
    for (;;) {
        const auto end=value.find('|');
        const auto path=value.substr(0,end);
        if (++count>8 || (!menu::texture(path) && (count==1 || lower(path)!="ignore"))) return false;
        if (end==value.npos) return true;
        value.remove_prefix(end+1);
    }
}
}

void Library::changed() noexcept
{
    revision_=revision_==0x7fffffff ? 1 : revision_+1;
}

void Library::Revert() noexcept
{
    std::scoped_lock guard(mutex_);
    rows_.clear();
    pages_.clear();
    bytes_=0;
    requested_=false;
    // SKSE sends the ticket as a single-precision float.
    ticket_=ticket_==0xffffff ? 1 : ticket_+1;
    changed();
}

bool Library::Request() noexcept
try {
    if (!request_) return false;
    std::uint32_t ticket;
    {
        std::scoped_lock guard(mutex_);
        ticket=ticket_;
        requested_=true;
    }
    return request_(ticket);
} catch (...) {return false;}

std::uint32_t Library::Revision() noexcept
{
    std::scoped_lock guard(mutex_);
    return revision_;
}

bool Library::Visit(void* context,Visitor visitor) noexcept
try {
    if (!visitor) return false;
    std::vector<Entry> copy;
    {
        std::scoped_lock guard(mutex_);
        copy.reserve(rows_.size());
        for (const auto& it:rows_) copy.push_back(it.second);
    }
    for (const auto& row:copy) {
        const api::PaintEntry view{row->kind,row->source,row->sex,row->index,
            row->name.c_str(),row->textures.c_str()};
        if (!visitor(context,&view)) break;
    }
    return true;
} catch (...) {return false;}

bool Library::insert(Row row)
{
    // Bound both the number of registrations and the script payload.
    const auto cost=row.name.size()+row.textures.size();
    if (rows_.size()>=32768 || cost>16*1024*1024-bytes_) return false;
    auto path=lower(row.textures);
    std::ranges::replace(path,'/','\\');
    Key key{row.kind,row.source,row.sex,row.index,path};
    if (rows_.contains(key)) return false;
    auto value=std::make_shared<const Row>(std::move(row));
    rows_.emplace(std::move(key),value);
    auto& pages=pages_[value->kind];
    if (pages.seen.insert(std::move(path)).second) pages.unique.push_back(value);
    bytes_+=cost;
    changed();
    return true;
}

std::size_t Library::record(std::uint32_t source,unsigned region,
    std::span<const std::string_view> rows,std::uint32_t ticket)
{
    if (!source || region>4 || rows.size()>128) return 0;
    const auto kind=region==4 ? 7u : 256u+region;
    std::scoped_lock guard(mutex_);
    if (ticket && (!requested_ || ticket!=ticket_)) return 0;
    std::size_t added=0;
    for (const auto row:rows) {
        if (row.empty() || row.size()>9226) continue;
        const auto end=row.find(";;");
        if (!end || end>1024 || !channels(row.substr(end+2))) continue;
        if (insert({kind,source,-1,-1,std::string(row.substr(0,end)),std::string(row.substr(end+2))})) ++added;
    }
    return added;
}

bool Library::tint(std::uint32_t race,unsigned sex,unsigned kind,unsigned index,std::string_view path)
{
    if (!race || sex>1 || kind>=15 || kind==6 || index>65535 || path.empty() || !menu::texture(path)) return false;
    const auto file=path.substr(path.find_last_of("/\\")+1);
    if (file.size()<=4) return false;
    std::string name(file.substr(0,file.size()-4));
    std::ranges::replace(name,'_',' ');
    std::scoped_lock guard(mutex_);
    return insert({kind,race,static_cast<std::int32_t>(sex),static_cast<std::int32_t>(index),
                   std::move(name),std::string(path)});
}

std::vector<std::string> Library::page(unsigned kind,std::size_t offset) const
{
    std::scoped_lock guard(mutex_);
    std::vector<std::string> result;
    const auto found=pages_.find(kind);
    if (found==pages_.end()) return result;
    const auto& rows=found->second.unique;
    for (;offset<rows.size() && result.size()<64;++offset) {
        const auto& row=*rows[offset];
        result.push_back(row.name+";;"+row.textures);
    }
    return result;
}

} // namespace orm::paints
