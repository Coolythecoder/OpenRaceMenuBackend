// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <mutex>
#ifndef WIN32_LEAN_AND_MEAN
#  define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#  define NOMINMAX
#endif
#include <Windows.h>

namespace orm::tasks {

// A one-shot signal, not a game executor. An earlier request can bring
// forward the wake. All decisions about the world still belong to the
// queue which rechecks the deadline and epoch before issuing a ticket.
class GameSignal {
public:
    using Clock=std::chrono::steady_clock;
    using Time=Clock::time_point;
    using Notify=void (*)(void*) noexcept;

    GameSignal(Notify notify,void* context) :
        notify_(notify),context_(context),timer_(CreateThreadpoolTimer(fire,this,nullptr)) {}
    GameSignal(const GameSignal&)=delete;
    GameSignal& operator=(const GameSignal&)=delete;
    ~GameSignal()
    {
        if (!timer_) return;
        {
            std::scoped_lock guard(lock_);
            closed_=true;
            SetThreadpoolTimer(timer_,nullptr,0,0);
        }
        WaitForThreadpoolTimerCallbacks(timer_,TRUE);
        CloseThreadpoolTimer(timer_);
    }

    bool request(Time when)
    {
        std::scoped_lock guard(lock_);
        if (!timer_ || closed_) return false;
        if (due_<=when) return true;
        due_=when;
        // A negative FILETIME is a relative timeout in 100 ns units.
        const auto now=Clock::now();
        const auto delay=when>now ? std::chrono::ceil<std::chrono::milliseconds>(when-now).count() : 1;
        LARGE_INTEGER ticks;
        ticks.QuadPart=-10000LL*std::max<std::int64_t>(1,delay);
        FILETIME time{ticks.LowPart,static_cast<DWORD>(ticks.HighPart)};
        SetThreadpoolTimer(timer_,&time,0,0);
        return true;
    }
private:
    static void CALLBACK fire(PTP_CALLBACK_INSTANCE,void* context,PTP_TIMER) noexcept
    {
        auto& timer=*static_cast<GameSignal*>(context);
        {
            std::scoped_lock guard(timer.lock_);
            if (timer.closed_) return;
            timer.due_=Time::max();
        }
        timer.notify_(timer.context_);
    }

    std::mutex lock_;
    Time due_=Time::max();
    Notify notify_;
    void* context_;
    PTP_TIMER timer_;
    bool closed_{};
};
} // namespace orm::tasks
