#pragma once

#include <cstddef>
#include <chrono>
#include <mutex>
#include <optional>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace orm::cosave {class Transaction;}

namespace orm::attachments {

// Mesh loading runs on the SKSE game task queue. A save can occur after
// Papyrus yields its stack but before that task has been dispatched.
struct Request {
    std::uint32_t stack{},ref{};
    bool first{},remove{},replace{};
    std::string path,name;
    std::vector<std::string> filter;
    bool operator==(const Request&) const = default;
    [[nodiscard]] bool valid() const;
};

using List = std::vector<Request>;
constexpr std::size_t maxPending = 256;
constexpr std::size_t maxBytes = 16*1024*1024;
std::string encode(const List& jobs);
List decode(std::string_view bytes);
enum class Status { waitingForVM, notSuspended, wrongFunction, wrongRequest, noSkeleton, ready, failed };

// Local identity of a confirmed wait. These comparison tokens are never
// dereferenced, encoded in Request or carried across a save/load boundary.
struct Invocation {
    std::uintptr_t vm{},stack{},frame{},function{};
    explicit operator bool() const noexcept {return stack!=0;}
    bool operator==(const Invocation&) const = default;
};

struct Runtime {
    virtual ~Runtime() = default;
    virtual Status probe(const Request&,Invocation&) = 0;
    virtual bool run(const Request&) = 0;
    // Recheck the VM after any engine callbacks made by run().
    virtual Status confirm(const Request&,Invocation&) = 0;
    virtual void resume(const Request&,bool result,Invocation&) = 0;
    virtual void abandoned(std::uint32_t stack) = 0;
};

// A saved stack number may be reused after loading a different game. Tickets
// are process-local and never serialized. A restore generates fresh tickets.
class Queue {
public:
    using Ticket=std::uint64_t;
    using Clock=std::chrono::steady_clock;
    static constexpr auto interval=std::chrono::milliseconds(200);
    static constexpr unsigned maxChecks=80;
    static constexpr unsigned batchLimit=16;
    static constexpr auto timeLimit=std::chrono::milliseconds(2);
    std::optional<Ticket> start(Request request);
    // An SKSE delay functor can arrive after the ORMB queue is restored.
    // A stack already owned by that queue must never receive a second result.
    enum class Adoption { accepted, duplicate, rejected };
    Adoption adopt(std::uint32_t stack,std::optional<Request> request,Invocation wait={});
    List snapshot() const;
    void restore(List requests);
    void cancel(Ticket ticket);
    void poll(Runtime& runtime, Clock::time_point now=Clock::now());
    void step(Ticket ticket,Runtime& runtime,Clock::time_point now=Clock::now());
private:
    friend class orm::cosave::Transaction;
    struct Slot {
        Request request;
        Ticket ticket{};
        Clock::time_point next{};
        unsigned checks{};
        bool restored{},busy{};
        std::optional<bool> completed{};
        Invocation wait{};
    };
    Ticket serial_{},cursor_{};
    bool polling_{};
    mutable std::mutex mutex_;
    std::vector<Slot> slots_;
};

} // namespace orm::attachments
