#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <utility>

namespace orm::tasks {

// The SKSE task queue drains newly submitted tasks in the same pass. The
// thread probe is valid for choosing an inline call, never for resubmitting
// the queued work. Resolve an owned handle only once on the task thread.
template<class Ref,class Submit,class Valid,class Apply>
void onReference(Ref ref,bool inlineAllowed,Submit submit,Valid valid,Apply apply)
{
    if (!ref || ref->IsDeleted()) return;
    if (inlineAllowed) {
        apply(ref);
        return;
    }
    const auto handle=ref->GetHandle();
    submit([handle,valid=std::move(valid),apply=std::move(apply)] {
        if (!valid()) return;
        if (auto current=handle.get(); current && !current->IsDeleted()) apply(current.get());
    });
}

// A pulse is an external game input frame. A job queued by the work itself
// is not a new frame. Hold the ticket through execution so callbacks cannot
// continuously refill a queue that SKSE drains until empty.
class PumpGate {
public:
    void cancel()
    {
        std::scoped_lock lock(mutex_);
        ++ticket_;
        pending_=running_=pulse_=false;
    }

    template<class Submit,class Run>
    void schedule(bool pulse,Submit submit,Run run)
    {
        std::uint64_t ticket;
        {
            std::scoped_lock lock(mutex_);
            pulse_|=pulse;
            if (pending_) return;
            ticket=++ticket_;
            pending_=true;
        }
        try {
            submit([this,ticket,run=std::move(run)] {
                bool external;
                {
                    std::scoped_lock lock(mutex_);
                    if (ticket!=ticket_ || !pending_ || running_) return;
                    running_=true;
                    external=std::exchange(pulse_,false);
                }
                struct Finish {
                    PumpGate& owner;
                    std::uint64_t ticket;
                    ~Finish() {owner.release(ticket);}
                } finish{*this,ticket};
                run(external);
            });
        } catch (...) {
            release(ticket);
            throw;
        }
    }
private:
    void release(std::uint64_t ticket)
    {
        std::scoped_lock lock(mutex_);
        if (ticket==ticket_) pending_=running_=false;
    }
    std::mutex mutex_;
    std::uint64_t ticket_{};
    bool pending_{},running_{},pulse_{};
};

// New-game cell events can run on loading workers, before the player's
// cell and 3D are ready. Claim the handoff from the existing game pulse.
// Revert cancels it. Ordinary save loads have their own post-load path.
class FirstCell {
public:
    void begin() noexcept {pending_.store(true);}
    void cancel() noexcept {pending_.store(false);}
    [[nodiscard]] bool waiting() const noexcept {return pending_.load();}
    bool claim(bool loading,bool attached,bool has3D) noexcept
    {
        return !loading && attached && has3D && pending_.exchange(false);
    }
private:
    std::atomic<bool> pending_{};
};

}  // namespace orm::tasks
