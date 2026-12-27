// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <charconv>
#include <istream>
#include <string_view>
#include <vector>
#include <map>
#include <set>
#include <span>
#include <stdexcept>
#include <string>

// SKSE's PLGN v0 table is recorded in its own section of a co-save.
// No installed plugin lookup or save write is performed by this tool.
namespace offline {
using ID=std::uint32_t;
struct Input {
    std::span<const std::uint8_t> bytes;
    auto take(std::size_t count)
    {
        if (count>bytes.size()) throw std::runtime_error("Short co-save");
        auto view=bytes.first(count);
        bytes=bytes.subspan(count);
        return view;
    }
    ID word()
    {
        auto view=take(4);
        return view[0] | ID(view[1])<<8 | ID(view[2])<<16 | ID(view[3])<<24;
    }
    ID half()
    {
        auto view=take(2);
        return view[0] | ID(view[1])<<8;
    }
};
using Order=std::map<std::string,ID>;
inline Order parse(Input row)
{
    Order names;
    std::set<ID> slots;
    const auto count=row.half();
    if (!count || count>254+4096) throw std::runtime_error("Invalid plugin count");
    for (unsigned i=0;i<count;++i) {
        const auto mod=row.take(1).front();
        const auto light=mod==0xFE ? row.half() : 0;
        if (mod==0xFF || light>0xFFF) throw std::runtime_error("Invalid plugin index");
        const ID slot=ID(mod)<<24 | light<<12;
        const auto raw=row.take(row.half());
        if (raw.empty() || raw.size()>259) throw std::runtime_error("Invalid plugin name length");
        std::string name(raw.begin(),raw.end());
        for (auto& ch:name) {
            if (static_cast<unsigned char>(ch)<32 || ch=='/' || ch=='\\' || ch==':')
                throw std::runtime_error("Invalid plugin name");
            if (ch>='A' && ch<='Z') ch=static_cast<char>(ch-'A'+'a');
        }
        if (!names.emplace(name,slot).second || !slots.insert(slot).second)
            throw std::runtime_error("Duplicate plugin or slot");
    }
    if (!row.bytes.empty()) throw std::runtime_error("Trailing plugin list data");
    return names;
}
inline Order plugins(Input input)
{
    if (input.word()!=0x45534b53 || input.word()!=1) throw std::runtime_error("Expected SKSE v1 co-save");
    input.take(8);
    auto sections=input.word();
    Order result;
    while (sections--) {
        const auto provider=input.word();
        auto count=input.word();
        Input records{input.take(input.word())};
        if (provider) continue;
        while (count--) {
            const auto type=records.word(),version=records.word();
            Input entry{records.take(records.word())};
            if (type!=0x504C474E) continue;
            if (version || !result.empty()) throw std::runtime_error("Unsupported or duplicate PLGN");
            result=parse(entry);
        }
        if (!records.bytes.empty()) throw std::runtime_error("Invalid SKSE record length");
    }
    if (result.empty()) throw std::runtime_error("Missing PLGN plugin list");
    if (!input.bytes.empty()) throw std::runtime_error("Unexpected trailing SKSE bytes");
    return result;
}

// The last complete mapping printed by SKSE represents the actual slots
// used to resolve the source save. It cannot list newly added plugins.
inline Order fromLog(const Order& source,std::istream& stream)
{
    auto slot=[](std::string_view field) -> ID {
        ID index{};
        const auto end=field.data()+field.size();
        const auto parsed=std::from_chars(field.data(),end,index);
        if (parsed.ec==std::errc{} && parsed.ptr==end) {
            if (index<254 || index==255) return index<<24;
            if (index>=0xFE000 && index<=0xFEFFF) return index<<12;
        }
        throw std::runtime_error("Invalid SKSE plugin index");
    };
    Order target;
    std::set<ID> seen,used;
    std::size_t scanned{};
    bool started{};
    std::vector<std::string> rows;
    for (std::string line;std::getline(stream,line);) {
        scanned+=line.size()+1;
        if (scanned>64*1024*1024 || line.size()>1024*1024)
            throw std::runtime_error("Oversized SKSE log");
        if (line.ends_with('\r')) line.pop_back();
        if (line=="Loading plugin list:") {
            started=true;
            rows.clear();
            continue;
        }
        if (!started) continue;
        if (!line.starts_with("\t(")) {started=false;continue;}
        if (rows.size()>=254+4096 || line.size()>512) throw std::runtime_error("Excessive SKSE mappings");
        rows.push_back(std::move(line));
    }
    for (const auto& line:rows) {
        auto row=std::string_view(line).substr(2);
        auto arrow=row.find(" -> ");
        auto close=row.find(")\t");
        if (arrow==row.npos || close==row.npos || arrow+4>=close) continue;
        auto old=slot(row.substr(0,arrow));
        auto current=slot(row.substr(arrow+4,close-arrow-4));
        std::string name(row.substr(close+2));
        for (auto& ch:name) if (ch>='A' && ch<='Z') ch=static_cast<char>(ch-'A'+'a');
        auto entry=source.find(name);
        if (entry==source.end() || entry->second!=old || !seen.insert(old).second)
            throw std::runtime_error("SKSE log does not match the input save");
        if (current==0xFF000000) continue;
        if (!used.insert(current).second) throw std::runtime_error("Aliased SKSE log index");
        target.emplace(std::move(name),current);
    }
    if (rows.size()!=source.size() || seen.size()!=source.size() || stream.bad())
        throw std::runtime_error("Incomplete SKSE plugin mapping");
    return target;
}

struct Comparison {
    std::map<ID,ID> indices;
    std::size_t full{},light{},missing{},added{};
    std::set<ID> moved,unresolved,dynamic;
    std::size_t identifiers{};
    Comparison(const Order& source,const Order& target)
    {
        for (const auto& [name,old]:source) {
            auto it=target.find(name);
            if (it==target.end()) {++missing; continue;}
            const auto next=it->second;
            const bool esl=(old>>24)==0xFE;
            if (esl!=((next>>24)==0xFE))
                throw std::runtime_error("Plugin changed full/light class. Local IDs cannot be inferred");
            if (old!=next) ++(esl ? light : full);
            indices.emplace(old,next);
        }
        added=target.size()-indices.size();
    }
    ID form(ID value)
    {
        if (!value) return 0;
        if ((value>>24)==0xFF) {
            dynamic.insert(value);
            return value;
        }
        const auto local=(value>>24)==0xFE ? 0xFFFu : 0xFFFFFFu;
        const auto it=indices.find(value&~local);
        if (it==indices.end()) {
            unresolved.insert(value);
            return 0;
        }
        const auto next=it->second|(value&local);
        if (next!=value) moved.insert(value);
        return next;
    }
};
} // namespace offline
