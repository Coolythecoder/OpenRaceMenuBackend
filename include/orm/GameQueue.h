#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <utility>

namespace orm::tasks {

// Captures an entire old collection without dropping any of its intrusive
// references on the loading worker. The live collection is empty immediately.
template<class Collection>
std::shared_ptr<void> takeResources(Collection& live)
{
    if (live.empty()) return {};
    auto old=std::make_shared<Collection>();
    old->swap(live);
    return old;
}

// SKSE may drain its queue on a loader during character creation. Wakeups
// carry only an ID. The captured forms and scene references stay here until
// a game-thread wake can consume or discard them. Never call a client or
// dispose a captured object while holding the queue mutex.
class GameQueue {
public:
    using Ticket=std::uint64_t;
    enum class Postpone {stale,waiting,retry};
    using Task=std::function<void()>;
    using Clock=std::chrono::steady_clock;
    static constexpr std::size_t batchLimit=128;
    static constexpr auto timeLimit=std::chrono::milliseconds(3);

    [[nodiscard]] Ticket push(Task task)
    {
        if (!task) return 0;
        std::scoped_lock guard(lock_);
        work_.emplace_back(epoch_,std::move(task));
        return arm();
    }

    // Never wake SKSE while a scene owner is resetting. A pending drain or
    // the next pulse releases the references outside the queue lock. Even a
    // second reset discards these captures only on the draining thread.
    void retire(std::shared_ptr<void> resources)
    {
        if (!resources) return;
        std::scoped_lock guard(lock_);
        work_.emplace_back(epoch_,[old=std::move(resources)]() mutable {old.reset();});
    }

    // Give a single, time-sensitive load check the first slot in a pass.
    // Only a number and a code pointer survive until the next game task.
    using Probe=void (*)(Ticket);
    using Time=Clock::time_point;
    static constexpr auto interval=std::chrono::milliseconds(16);
    static constexpr auto overdueAfter=interval*8;
    static constexpr unsigned maxMisses=256;
    [[nodiscard]] Ticket checkAt(Time due,Ticket world,Probe fn)
    {
        if (!fn) return 0;
        std::scoped_lock guard(lock_);
        if (check_.fn && (check_.world>world || (check_.world==world && check_.due<=due))) return 0;
        check_={due,world,fn};
        return arm();
    }

    // An external frame can beat the timer. Whichever wins owns the only
    // ticket. Neither path can run a task while the previous pass is active.
    [[nodiscard]] Ticket frame()
    {
        std::scoped_lock guard(lock_);
        if (misses_>=maxMisses) misses_=0;
        resume_=Time::min();
        return arm();
    }

    struct Pulse {
        Ticket ticket{};
        bool direct{};
        bool overdue{};
    };
    struct Delivery {
        Clock::duration waited{};
        std::size_t queued{};
        unsigned rejections{};
    };

    // A long wait alone says nothing about scene readiness. Opt in only
    // after the game reports a usable scene, and revoke on every load.
    void sceneReady(bool ready)
    {
        std::scoped_lock guard(lock_);
        ready_=ready;
    }

    // In active gameplay SKSE can dispatch *every* task on a worker.
    // Only a verified main-thread input may take over rejected work
    // or an overdue numeric wake. Leave ordinary timely delivery alone.
    // Invalidate an in-flight numeric delegate before unlocking. An old
    // callback can neither run nor postpone the new ticket, even on reset.
    [[nodiscard]] Pulse input(bool gameThread,Time now=Clock::now())
    {
        std::scoped_lock guard(lock_);
        if (running_ || (work_.empty() && !check_.ready(now))) return {};
        const bool overdue=ready_ && current_ && !misses_ && !outstanding_ && now>=requested_ &&
            now-requested_>=overdueAfter;
        if (gameThread && (misses_ || overdue)) {
            // Allow one undelivered delegate at a time. Its eventual
            // callback only acknowledges the old ID. It cannot run a
            // second slice or postpone the replacement.
            if (overdue) outstanding_=current_;
            current_=0;
            resume_=Time::min();
            return {arm(now,true),true,overdue};
        }
        if (current_) return {};
        // A worker input notification must respect backoff. After the
        // timer limit, allow at most one external retry per second.
        if (resume_==Time::max()) {
            if (now<external_) return {};
            misses_=maxMisses-1;
        } else if (now<resume_) return {};
        resume_=Time::min();
        return {arm(now),false};
    }

    // A verified loading-close event can perform just the pending face
    // check. Leave all scene captures and the ordinary drain untouched.
    void cancelCheck(Ticket world)
    {
        std::scoped_lock guard(lock_);
        if (check_.world==world) check_={};
    }

    void reset()
    {
        std::scoped_lock guard(lock_);
        ++epoch_;
        ready_=false;
        outstanding_=0;
        current_=0;
        check_={};
        misses_=0;
        resume_=Time::min();
    }

    Postpone postpone(Ticket ticket,Time now=Clock::now())
    {
        std::scoped_lock guard(lock_);
        if (outstanding_==ticket) outstanding_=0;
        if (!ticket || current_!=ticket || running_) return Postpone::stale;
        current_=0;
        // An SKSE drain runs until empty. Never submit a new task from
        // here. A delayed signal can only ask SKSE to deliver a fresh ID.
        if (++misses_>=maxMisses) {
            resume_=Time::max();
            external_=now+std::chrono::seconds(1);
            return Postpone::waiting;
        }
        resume_=now+interval*(1U<<std::min(misses_-1,5U));
        return Postpone::retry;
    }

    [[nodiscard]] Time nextSignal() const
    {
        std::scoped_lock guard(lock_);
        if (current_ || running_) return Time::max();
        if (!work_.empty() && resume_!=Time::min()) return resume_;
        return check_.fn ? std::max(check_.due,resume_) : Time::max();
    }

    [[nodiscard]] Ticket signal(Time now=Clock::now())
    {
        std::scoped_lock guard(lock_);
        if (resume_==Time::max() || now<resume_ || current_ || running_) return 0;
        // A stale timer must not wake a retirement-only queue after reset.
        if (resume_==Time::min() && !check_.ready(now)) return 0;
        resume_=Time::min();
        return arm(now);
    }

    [[nodiscard]] std::size_t size() const
    {
        std::scoped_lock guard(lock_);
        return work_.size()+(check_.fn ? 1:0);
    }

    template<class Failure>
    std::size_t drain(Ticket ticket,Failure failed,Clock::duration limit=timeLimit,Delivery* delivery=nullptr)
    {
        std::size_t available;
        Check check;
        {
            std::scoped_lock guard(lock_);
            if (outstanding_==ticket) outstanding_=0;
            if (!ticket || ticket!=current_ || running_) return 0;
            running_=true;
            const auto now=Clock::now();
            if (delivery) {
                *delivery={now>requested_ ? now-requested_ : Clock::duration::zero(),
                    work_.size()+(check_.ready(now) ? 1U : 0U),misses_};
            }
            if (check_.ready(now)) check=std::exchange(check_,Check{});
            available=std::min(work_.size(),batchLimit-(check.fn ? 1:0));
        }
        struct End {
            GameQueue& owner;
            ~End() {owner.finish();}
        } end{*this};
        const auto start=Clock::now();
        std::size_t executed{};
        if (check.fn) {
            try {check.fn(check.world);}
            catch (...) {failed();}
            ++executed;
        }
        for (std::size_t i=0;i<available;++i) {
            if ((i || check.fn) && Clock::now()-start>=limit) break;
            Task job;
            bool valid;
            {
                std::scoped_lock guard(lock_);
                if (ticket!=current_) break;
                job.swap(work_.front().second);
                valid=work_.front().first==epoch_;
                work_.pop_front();
            }
            if (!valid) continue;
            try {job();}
            catch (...) {failed();}
            ++executed;
        }
        return executed;
    }

private:
    struct Check {
        Time due{};
        Ticket world{};
        Probe fn{};
        bool ready(Time now) const {return fn && now>=due;}
    };
    Ticket arm(Time now=Clock::now(),bool takeover=false)
    {
        if (current_ || running_ || resume_!=Time::min() || (work_.empty() && !check_.ready(now))) return 0;
        if (!misses_ && !takeover) requested_=now;
        current_=++serial_;
        return current_;
    }

    void finish()
    {
        std::scoped_lock guard(lock_);
        running_=false;
        current_=0;
        misses_=0;
        const auto now=Clock::now();
        resume_=(work_.empty() && !check_.ready(now)) ? Time::min() : now+interval;
    }

    mutable std::mutex lock_;
    std::deque<std::pair<std::uint64_t,Task>> work_;
    Check check_;
    Time resume_{Time::min()},external_{Time::min()};
    Time requested_{};
    Ticket serial_{},current_{},outstanding_{};
    std::uint64_t epoch_{};
    unsigned misses_{};
    bool running_{},ready_{};
};

} // namespace orm::tasks
