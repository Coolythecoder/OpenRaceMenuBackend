#include "orm/AttachmentJobs.h"
#include "orm/Face.h"
#include "orm/Text.h"

#include <algorithm>
#include <array>
#include <set>
#include <stdexcept>

namespace orm::attachments {
namespace {

bool text(std::string_view s,std::size_t limit)
{
    return s.size()<=limit && std::ranges::none_of(s,[](unsigned char c){return c<32;});
}

void require(bool ok)
{
    if (!ok) throw std::invalid_argument("Invalid pending mesh attachment");
}

struct Reader {
    std::string_view data;
    std::uint32_t word()
    {
        require(data.size()>=4);
        std::uint32_t n{};
        for (unsigned i=0; i<4; ++i) n |= std::uint32_t(static_cast<unsigned char>(data[i])) << (8*i);
        data.remove_prefix(4);
        return n;
    }
    std::string string()
    {
        const auto size=word();
        require(size<=1024 && data.size()>=size);
        std::string value(data.substr(0,size));
        data.remove_prefix(size);
        return value;
    }
};
} // namespace

bool Request::valid() const
{
    if (name.empty() || !text(name,255) || !text(path,1024) || filter.size()>128) return false;
    if (remove) return path.empty() && filter.empty() && !replace;
    const auto file=face::pathKey(path);
    if (!file.ends_with(".nif") || file.find_first_of(":*?\"<>|")!=file.npos) return false;
    for (auto part : split(file,'\\')) {
        if (part.empty() || part.ends_with('.') || part.ends_with(' ')) return false;
    }
    return std::ranges::all_of(filter,[](auto& s){return text(s,255);});
}

std::string encode(const List& jobs)
{
    require(jobs.size()<=maxPending);
    std::string out;
    auto word=[&](std::uint32_t n) {
        for (unsigned i=0; i<4; ++i) out.push_back(static_cast<char>((n>>(8*i))&255));
    };
    auto string=[&](const std::string& s) {word(static_cast<std::uint32_t>(s.size()));out.append(s);};
    std::set<std::uint32_t> stacks;
    word(static_cast<std::uint32_t>(jobs.size()));
    for (const auto& job : jobs) {
        require(job.valid() && stacks.insert(job.stack).second);
        word(job.stack);
        word(job.ref);
        word(std::uint32_t(job.first) | (job.remove<<1) | (job.replace<<2));
        string(job.name);
        string(job.path);
        word(static_cast<std::uint32_t>(job.filter.size()));
        for (const auto& name : job.filter) string(name);
    }
    require(out.size()<=maxBytes);
    return out;
}

List decode(std::string_view bytes)
{
    require(bytes.size()<=maxBytes);
    Reader in{bytes};
    auto count=in.word();
    require(count<=maxPending);
    List jobs;
    std::set<std::uint32_t> stacks;
    while (count--) {
        auto& job=jobs.emplace_back();
        job.stack=in.word();
        job.ref=in.word();
        auto flags=in.word();
        require(flags<=7);
        job.first=(flags&1)!=0;
        job.remove=(flags&2)!=0;
        job.replace=(flags&4)!=0;
        job.name=in.string();
        job.path=in.string();
        auto filter=in.word();
        require(filter<=128);
        while (filter--) job.filter.push_back(in.string());
        require(job.valid() && stacks.insert(job.stack).second);
    }
    require(in.data.empty());
    return jobs;
}

std::optional<Queue::Ticket> Queue::start(Request request)
{
    if (!request.ref || !request.valid()) return {};
    std::scoped_lock guard(mutex_);
    if (slots_.size()>=maxPending ||
        std::ranges::any_of(slots_,[&](const Slot& row){return row.request.stack==request.stack;})) return {};
    const auto ticket=++serial_;
    slots_.push_back({std::move(request),ticket});
    return ticket;
}

Queue::Adoption Queue::adopt(std::uint32_t stack,std::optional<Request> request,Invocation wait)
{
    const bool usable=request && request->stack==stack && request->valid();
    std::scoped_lock guard(mutex_);
    if (std::ranges::any_of(slots_,[&](const Slot& row){return row.request.stack==stack;}))
        return Adoption::duplicate;
    if (!usable || slots_.size()>=maxPending) return Adoption::rejected;
    slots_.push_back({std::move(*request),++serial_,{},0,true,false,{},wait});
    return Adoption::accepted;
}

List Queue::snapshot() const
{
    std::scoped_lock guard(mutex_);
    List copy;
    copy.reserve(slots_.size());
    for (const auto& row:slots_) copy.push_back(row.request);
    return copy;
}

void Queue::restore(List requests)
{
    require(requests.size()<=maxPending);
    std::vector<Slot> prepared;
    std::set<std::uint32_t> stacks;
    prepared.reserve(requests.size());
    for (auto& job:requests) {
        require(job.valid() && stacks.insert(job.stack).second);
        prepared.push_back({std::move(job),0,{},0,true,false});
    }
    std::scoped_lock guard(mutex_);
    for (auto& row:prepared) row.ticket=++serial_;
    slots_.swap(prepared);
}

void Queue::cancel(Ticket ticket)
{
    std::scoped_lock guard(mutex_);
    std::erase_if(slots_,[&](auto& row) {return row.ticket==ticket;});
}

void Queue::poll(Runtime& runtime,Clock::time_point now)
{
    std::array<Ticket,batchLimit> due{};
    std::size_t count=0;
    {
        std::scoped_lock guard(mutex_);
        if (polling_ || slots_.empty()) return;
        polling_=true;
        // Visit the oldest remaining tickets after this round's cursor.
        // A busy or missing actor must not starve the rest of a large save.
        const auto first=std::ranges::upper_bound(slots_,cursor_,{},&Slot::ticket);
        const auto collect=[&](auto begin,auto end) {
            for (;begin!=end && count<batchLimit;++begin)
                if (!begin->busy && begin->next<=now) due[count++]=begin->ticket;
        };
        collect(first,slots_.end());
        collect(slots_.begin(),first);
    }
    struct EndPoll {
        Queue& queue;
        Ticket cursor{};
        ~EndPoll() {
            std::scoped_lock guard(queue.mutex_);
            queue.polling_=false;
            if (cursor) queue.cursor_=cursor;
        }
    } end{*this};
    const auto deadline=Clock::now()+timeLimit;
    for (std::size_t i=0;i<count;++i) {
        end.cursor=due[i];
        step(due[i],runtime,now);
        if (Clock::now()>=deadline) break;
    }
}

void Queue::step(Ticket ticket,Runtime& runtime,Clock::time_point now)
{
    Request job;
    std::optional<bool> completed;
    Invocation invocation;
    {
        std::scoped_lock guard(mutex_);
        auto it=std::ranges::find(slots_,ticket,&Slot::ticket);
        if (it==slots_.end() || it->busy || it->next>now) return;
        job=it->request;
        completed=it->completed;
        invocation=it->wait;
        it->busy=true;
    }

    Status status=Status::ready;
    if (!completed.has_value()) {
        try {status=runtime.probe(job,invocation);}
        catch (...) {status=Status::waitingForVM;}
        {
            std::scoped_lock guard(mutex_);
            auto it=std::ranges::find(slots_,ticket,&Slot::ticket);
            if (it==slots_.end()) return;
            const bool wait=status==Status::notSuspended || status==Status::waitingForVM ||
                (status==Status::noSkeleton && it->restored);
            if (wait && ++it->checks<maxChecks) {
                it->wait=invocation;
                it->next=now+interval;
                it->busy=false;
                return;
            }
        }
        if (status==Status::ready) {
            try {completed=runtime.run(job);} catch (...) {completed=false;}
        } else if (status==Status::noSkeleton || status==Status::failed) {
            completed=false;
        }
    }
    // An engine callback can reset the world or change the waiting function.
    // Preserve a completed result during a transient VM outage without
    // running the mesh mutation twice in that world.
    if (completed.has_value()) {
        {
            std::scoped_lock guard(mutex_);
            if (std::ranges::find(slots_,ticket,&Slot::ticket)==slots_.end()) return;
        }
        try {status=runtime.confirm(job,invocation);}
        catch (...) {status=Status::waitingForVM;}
    }
    {
        std::scoped_lock guard(mutex_);
        auto it=std::ranges::find(slots_,ticket,&Slot::ticket);
        if (it==slots_.end()) return;
        if (completed.has_value() && status==Status::waitingForVM && ++it->checks<maxChecks) {
            it->wait=invocation;
            it->completed=completed;
            it->next=now+interval;
            it->busy=false;
            return;
        }
        slots_.erase(it);
    }
    // Papyrus can immediately reuse this ID during ReturnLatentResult.
    if (completed.has_value() && status==Status::ready) runtime.resume(job,*completed,invocation);
    else runtime.abandoned(job.stack);
}

} // namespace orm::attachments
