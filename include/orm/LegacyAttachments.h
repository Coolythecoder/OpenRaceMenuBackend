#pragma once

#include "orm/AttachmentJobs.h"

namespace orm::attachments::legacy {

// SKSE's delay manager may append a delay and following group counts in
// the *same* OBJE chunk. Only consume the fields belonging to our object.
struct Input {
    virtual ~Input()=default;
    virtual bool read(void* destination,std::uint32_t size)=0;
    virtual std::uint32_t resolve(std::uint32_t saved)=0;
};

// The v1 pointer writer did retain these non-string fields. They are
// constraints on a possible VM recovery, never a runnable request.
struct Evidence {
    std::uint32_t ref{},filterCount{};
    bool first{},replace{};
    bool operator==(const Evidence&) const=default;
};

struct Saved {
    std::uint32_t stack{};
    std::optional<Request> request;
    std::optional<Evidence> evidence{};
    bool accepts(const Request& candidate,bool detach) const;
};

constexpr std::uint32_t currentVersion=2;
constexpr std::uint32_t evidenceVersion=3;
Saved read(Input& input,std::uint32_t version,bool detach);
std::string write(const Saved& saved,bool detach);

} // namespace orm::attachments::legacy
