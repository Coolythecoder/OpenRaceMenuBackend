#include "orm/LegacyAttachments.h"

#include <algorithm>
#include <array>
#include <bit>
#include <stdexcept>

namespace orm::attachments::legacy {
namespace {
static_assert(std::endian::native==std::endian::little);
constexpr std::uint32_t maxObjectBytes=64*1024;

void require(bool ok)
{
    if (!ok) throw std::invalid_argument("Invalid saved SKSE mesh operation");
}

template<class T> T number(Input& in)
{
    T value{};
    require(in.read(&value,sizeof(value)));
    return value;
}

bool flag(Input& in)
{
    const auto value=number<std::uint8_t>(in);
    require(value<=1);
    return value!=0;
}

std::string text(Input& in)
{
    const auto n=number<std::uint16_t>(in);
    require(n<=256);
    std::string value(n,'\0');
    if (n) require(in.read(value.data(),n));
    return value;
}

// Older SKSE writes a 16-bit byte count and the string. A later generic
// serializer wrote the storage of BSFixedString itself. Recognize an aligned
// 64-bit address by its otherwise impossible string prefix. Treat it as lost
// data, never as an address to access or a name to try on the actor.
std::optional<std::string> initialText(Input& in)
{
    const auto n=number<std::uint16_t>(in);
    const auto prefix=static_cast<std::uint32_t>(n && n<=256 ? std::min<unsigned>(n,6) : 6);
    std::array<unsigned char,6> data{};
    require(in.read(data.data(),prefix));
    if (!(n%8) && prefix==6 && !data[4] && !data[5]) return {};
    require(n && n<=256);
    std::string result(n,'\0');
    std::copy_n(data.begin(),prefix,result.begin());
    if (n>prefix) require(in.read(result.data()+prefix,n-prefix));
    return result;
}

std::optional<Request> readV1(Input& in,Saved& saved,bool detach)
{
    Request job{};
    job.stack=saved.stack;
    job.ref=number<std::uint32_t>(in);
    job.first=flag(in);
    job.remove=detach;
    auto first=initialText(in);
    if (!first) {
        Evidence evidence{job.ref,0,job.first,false};
        if (!detach) {
            const auto name=number<std::uint64_t>(in);
            require(!(name>>48) && !(name%8));
            evidence.replace=flag(in);
            // This writer returned immediately after emitting the filter
            // count. It did not emit the individual filter strings.
            evidence.filterCount=number<std::uint32_t>(in);
        }
        if (evidence.filterCount<=128) saved.evidence=evidence;
        return {};
    }
    if (detach) job.name=std::move(*first);
    else {
        job.path=std::move(*first);
        job.name=text(in);
        job.replace=flag(in);
        auto count=number<std::uint32_t>(in);
        require(count<=128);
        while (count--) job.filter.push_back(text(in));
    }
    require(job.valid());
    return job;
}

} // namespace

bool Saved::accepts(const Request& candidate,bool detach) const
{
    return evidence && !request && candidate.stack==stack && candidate.ref &&
        candidate.ref==evidence->ref && candidate.remove==detach && candidate.first==evidence->first &&
        candidate.replace==evidence->replace && candidate.filter.size()==evidence->filterCount &&
        candidate.valid();
}

Saved read(Input& in,std::uint32_t version,bool detach)
{
    require(version==1 || version==currentVersion || version==evidenceVersion);
    Saved result{number<std::uint32_t>(in),{}};
    if (version==1) result.request=readV1(in,result,detach);
    else if (version==evidenceVersion) {
        Evidence evidence;
        evidence.ref=number<std::uint32_t>(in);
        const auto flags=number<std::uint32_t>(in);
        evidence.filterCount=number<std::uint32_t>(in);
        require(flags<=7 && bool(flags&2)==detach && evidence.filterCount<=128);
        evidence.first=bool(flags&1);
        evidence.replace=bool(flags&4);
        require(!detach || (!evidence.replace && !evidence.filterCount));
        result.evidence=evidence;
    } else {
        const auto size=number<std::uint32_t>(in);
        require(size>=4 && size<=maxObjectBytes);
        std::string bytes(size,'\0');
        require(in.read(bytes.data(),size));
        auto jobs=decode(bytes);
        require(jobs.size()<=1);
        if (!jobs.empty()) {
            require(jobs.front().stack==result.stack && jobs.front().remove==detach);
            result.request=std::move(jobs.front());
        }
    }
    if (result.request && result.request->ref) result.request->ref=in.resolve(result.request->ref);
    if (result.evidence && result.evidence->ref) result.evidence->ref=in.resolve(result.evidence->ref);
    return result;
}

std::string write(const Saved& saved,bool detach)
{
    if (saved.evidence) {
        // A save can intervene between SKSE's Load and Run. Preserve the
        // evidence privately in the delay object without storing addresses.
        const auto& e=*saved.evidence;
        require(!saved.request && e.filterCount<=128 && (!detach || (!e.filterCount && !e.replace)));
        const auto flags=std::uint32_t(e.first) | (std::uint32_t(detach)<<1) | (std::uint32_t(e.replace)<<2);
        const std::array<std::uint32_t,4> fields{saved.stack,e.ref,flags,e.filterCount};
        return {reinterpret_cast<const char*>(fields.data()),fields.size()*sizeof(std::uint32_t)};
    }
    List jobs;
    if (saved.request) {
        require(saved.request->stack==saved.stack && saved.request->remove==detach);
        jobs.push_back(*saved.request);
    }
    auto bytes=encode(jobs);
    require(bytes.size()<=maxObjectBytes);
    const auto size=static_cast<std::uint32_t>(bytes.size());
    std::string out(reinterpret_cast<const char*>(&saved.stack),sizeof(saved.stack));
    out.append(reinterpret_cast<const char*>(&size),sizeof(size));
    out.append(bytes);
    return out;
}

} // namespace orm::attachments::legacy
