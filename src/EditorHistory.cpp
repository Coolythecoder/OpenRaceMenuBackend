// SPDX-License-Identifier: GPL-3.0-or-later
#include "orm/EditorHistory.h"
#include "orm/Cosave.h"
#include "orm/Preset.h"
#include "orm/Text.h"

#include <atomic>
#include <charconv>
#include <chrono>
#include <fstream>
#include <mutex>
#include <stdexcept>
#include <string_view>
#include <utility>

#ifdef _WIN32
#include <Windows.h>
#endif

namespace orm::editor {
namespace {
namespace fs=std::filesystem;

// A retiring movie and its replacement can briefly share a recovery path.
std::mutex fileLock;
std::uint64_t revision() noexcept
{
    static std::atomic<std::uint64_t> next{
        static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count())};
    return ++next;
}

bool valid(std::string_view bytes)
try {
    if (bytes.empty() || bytes.size()>cosave::maxJson) return false;
    const auto preset=parsePreset(bytes);
    // Reject partial presets. Only complete live captures belong here.
    return preset.weight && !preset.parts.empty() && preset.presets.size()==4 && preset.morphs.size()==19;
} catch (const std::exception&) {
    return false;
}

bool directDirectory(const fs::path& path)
{
    if (!fs::is_directory(fs::symlink_status(path))) return false;
#ifdef _WIN32
    // Directory junctions and other reparse points need an explicit check.
    if (GetFileAttributesW(path.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT) return false;
#endif
    return true;
}

fs::path destination(const fs::path& root,Identity id,bool create)
{
    if (!root.is_absolute() || !directDirectory(root)) throw std::runtime_error("Invalid editor root");
    auto path=root;
    for (const auto folder:{"Data","SKSE","Plugins","CharGen","OpenRaceMenu"}) {
        path/=folder;
        if (fs::symlink_status(path).type()==fs::file_type::not_found) {
            if (!create) return {};
            fs::create_directory(path);
        }
        if (!directDirectory(path)) throw std::runtime_error("Invalid editor folder");
    }
    path/="Editor-"+std::to_string(id.race)+"-"+std::to_string(id.sex)+".recovery";
    const auto status=fs::symlink_status(path);
    if (status.type()!=fs::file_type::not_found) {
        if (!fs::is_regular_file(status) || fs::hard_link_count(path)!=1)
            throw std::runtime_error("Invalid recovery file");
#ifdef _WIN32
        if (GetFileAttributesW(path.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT)
            throw std::runtime_error("Linked recovery file");
#endif
    }
    return path;
}

std::string header(Identity id,std::uint64_t token,std::size_t size)
{
    return "ORM-Editor-1 "+std::to_string(token)+" "+std::to_string(id.race)+" "+
        std::to_string(id.sex)+" "+std::to_string(size)+"\n";
}

struct Draft {
    std::uint64_t token{};
    std::string json;
};

Draft read(const fs::path& path,Identity id)
{
    if (path.empty() || !fs::exists(path)) return {};
    const auto length=fs::file_size(path);
    if (length>cosave::maxJson+128) throw std::runtime_error("Oversized recovery");
    std::ifstream input(path,std::ios::binary);
    char line[128]{};
    input.getline(line,sizeof(line));
    if (!input || input.eof()) throw std::runtime_error("Truncated recovery header");
    const auto offset=static_cast<std::size_t>(input.gcount());
    if (offset>=length || length-offset>cosave::maxJson) throw std::runtime_error("Invalid recovery length");
    const auto size=static_cast<std::size_t>(length-offset);
    constexpr std::string_view prefix="ORM-Editor-1 ";
    const std::string_view first{line,offset-1};
    Draft result;
    if (!first.starts_with(prefix) ||
        std::from_chars(line+prefix.size(),line+first.size(),result.token).ec!=std::errc{} ||
        !result.token || header(id,result.token,size)!=std::string(first)+"\n")
        throw std::runtime_error("Invalid recovery header");
    result.json.resize(size);
    input.read(result.json.data(),static_cast<std::streamsize>(size));
    if (!input || input.peek()!=std::char_traits<char>::eof()) throw std::runtime_error("Invalid recovery data");
    return result;
}

// Never truncate an existing file. A failed write leaves the previous draft
// readable, even if the preset directory is read-only or the disk is full.
bool replace(const fs::path& path,Identity id,std::uint64_t token,const std::string& json)
{
    const auto temp=path.parent_path()/(".editor-"+std::to_string(token)+".tmp");
    const auto first=header(id,token,json.size());
    std::ofstream output(temp,std::ios::binary|std::ios::noreplace);
    if (!output) return false;
    output.write(first.data(),static_cast<std::streamsize>(first.size()));
    output.write(json.data(),static_cast<std::streamsize>(json.size()));
    output.close();
    std::error_code error;
    if (output) {
        fs::rename(temp,path,error);
        if (!error) return true;
    }
    fs::remove(temp,error);
    return false;
}
} // namespace

std::string lookIdentity(std::string_view plugin,std::uint32_t race,std::uint32_t sex)
{
    if (!race || (race>>24)==0xFF || sex>1) throw std::invalid_argument("Invalid race or sex.");
    const bool light=(race>>24)==0xFE;
    const auto local=race & (light ? 0xFFFu : 0xFFFFFFu);
    if (!local) throw std::invalid_argument("Missing race ID.");
    return formIdentifier(lower(plugin),local)+"/"+std::to_string(sex);
}

void History::begin(const fs::path& root,Identity id)
{
    if (!id.race || id.sex>1) throw std::invalid_argument("Invalid editor identity");
    finish();
    entries_.reserve(maxEntries);
    root_=root;
    identity_=id;
    revision_=revision();
    try {
        std::scoped_lock lock(fileLock);
        auto draft=read(destination(root_,id,false),id);
        if (draft.token) {
            if (!valid(draft.json)) {blocked_=true;return;}
            disk_=std::make_shared<const std::string>(std::move(draft.json));
            diskRevision_=draft.token;
            pending_=true;
        }
    } catch (...) {blocked_=true;}
}

Status History::status() const noexcept
{
    return {cursor_,entries_.empty() ? 0 : entries_.size()-cursor_-1,pending_,
        !entries_.empty() && !pending_ && !blocked_ && disk_==entries_[cursor_],blocked_,bool(a_),bool(b_)};
}

void History::append(Snapshot snapshot) noexcept
{
    while (entries_.size()>cursor_+1) {
        bytes_-=entries_.back()->size();
        entries_.pop_back();
    }
    while (entries_.size()>=maxEntries || bytes_+snapshot->size()>maxBytes) {
        bytes_-=entries_.front()->size();
        entries_.erase(entries_.begin());
    }
    bytes_+=snapshot->size();
    entries_.push_back(std::move(snapshot)); // capacity reserved by begin()
    cursor_=entries_.size()-1;
}

bool History::checkpoint(std::string json)
{
    if (!identity_.race) throw std::invalid_argument("Editor session is closed");
    const bool first=entries_.empty();
    if (!first && *entries_[cursor_]==json) {
        if (blocked_ && !pending_ && entries_.size()>1) blocked_=!publish(entries_[cursor_]);
        return false;
    }
    if (!valid(json)) throw std::invalid_argument("Invalid editor snapshot");
    append(std::make_shared<const std::string>(std::move(json)));
    revision_=revision();
    if (!first && !pending_) blocked_=!publish(entries_[cursor_]);
    return true;
}

void History::remember(Slot slot)
{
    if (entries_.empty()) throw std::invalid_argument("No current appearance");
    auto& destinationSlot=slot==Slot::a ? a_ : b_;
    destinationSlot=entries_[cursor_];
    (slot==Slot::a ? importedA_ : importedB_)=false;
    revision_=revision();
}

void History::loadLook(Slot slot,std::string json)
{
    if (entries_.empty()) throw std::invalid_argument("No current appearance");
    if (!valid(json)) throw std::invalid_argument("Invalid saved look");
    auto& destinationSlot=slot==Slot::a ? a_ : b_;
    destinationSlot=std::make_shared<const std::string>(std::move(json));
    (slot==Slot::a ? importedA_ : importedB_)=true;
    revision_=revision();
}

const std::string& History::look(Slot slot) const
{
    const auto& source=slot==Slot::a ? a_ : b_;
    if (!source) throw std::invalid_argument("Store an appearance in this slot first");
    return *source;
}

const History::Snapshot* History::target(Action action) const noexcept
{
    if (entries_.empty()) return nullptr;
    switch (action) {
    case Action::undo: return cursor_ ? &entries_[cursor_-1] : nullptr;
    case Action::redo: return cursor_+1<entries_.size() ? &entries_[cursor_+1] : nullptr;
    case Action::recover: return pending_ ? &disk_ : nullptr;
    case Action::recallA: return a_ ? &a_ : nullptr;
    case Action::recallB: return b_ ? &b_ : nullptr;
    }
    return nullptr;
}

std::optional<Move> History::prepare(Action action)
{
    const auto* snapshot=target(action);
    if (!snapshot) return {};
    if (action==Action::recover) {
        // A previous session may have closed or saved again while the
        // confirmation was open. Never offer its discarded copy.
        try {
            std::scoped_lock lock(fileLock);
            const auto current=read(destination(root_,identity_,false),identity_);
            blocked_=current.token!=diskRevision_ || current.json!=*disk_;
        } catch (...) {blocked_=true;}
        if (blocked_) return {};
    }
    Move move;
    move.revision_=revision_;
    move.action_=action;
    move.imported_=(action==Action::recallA && importedA_) || (action==Action::recallB && importedB_);
    move.json=**snapshot;
    return move;
}

bool History::commit(const Move& move) noexcept
{
    const auto* next=target(move.action_);
    if (!next || move.revision_!=revision_ || move.json!=**next) return false;
    switch (move.action_) {
    case Action::undo: --cursor_; break;
    case Action::redo: ++cursor_; break;
    case Action::recallA:
    case Action::recallB:
        // Recalling is an edit. Do not consume a pending recovery or
        // destroy the redo branch on an identical comparison.
        if (*entries_[cursor_]!=**next) append(*next);
        break;
    case Action::recover:
        if (*entries_[cursor_]!=*disk_) append(disk_);
        pending_=false;
        break;
    }
    revision_=revision();
    if (!pending_) blocked_=!publish(entries_[cursor_]);
    return true;
}

bool History::publish(const Snapshot& snapshot) noexcept
try {
    std::scoped_lock lock(fileLock);
    const auto path=destination(root_,identity_,bool(snapshot));
    const auto previous=read(path,identity_);
    if (previous.token!=diskRevision_ || (disk_ && previous.json!=*disk_)) return false;
    const auto token=snapshot ? revision() : 0;
    if (snapshot) {
        if (!replace(path,identity_,token,*snapshot)) return false;
    } else if (!previous.token || !fs::remove(path)) return false;
    disk_=snapshot;
    diskRevision_=token;
    return true;
} catch (...) {return false;}

bool History::dismiss() noexcept
{
    if (!pending_) return false;
    blocked_=!publish(entries_.size()>1 ? entries_[cursor_] : Snapshot{});
    if (blocked_) return false;
    pending_=false;
    revision_=revision();
    return true;
}

bool History::finish() noexcept
{
    const bool clean=pending_ || !disk_ || publish({});
    entries_.clear();
    disk_.reset();
    a_.reset();
    b_.reset();
    importedA_=importedB_=false;
    root_.clear();
    cursor_=bytes_=revision_=diskRevision_=0;
    identity_={};
    pending_=blocked_=false;
    return clean;
}

} // namespace orm::editor
