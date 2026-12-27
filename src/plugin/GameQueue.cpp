#include "GameQueue.h"
#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include <REX/W32/KERNEL32.h>
#include <atomic>
#include "GameSignal.h"

namespace orm::plugin {
namespace {
// The game can shut down with tasks pending. Avoid releasing engine-owned
// references after the last renderer and form manager have been destroyed.
auto& queue=*new tasks::GameQueue;
std::atomic_flag workerReported{};
std::atomic_flag resumedReported{},slowReported{};
std::atomic_flag timerReported{},limitReported{},inputReported{};
void wake(tasks::GameQueue::Ticket ticket);

// SKSE drains all newly submitted delegates in the same call. Continue
// only after a real delay or an external frame, even when a job posts
// another job. The timer never touches RE objects, UI or captured jobs.
void arrange()
{
    const auto due=queue.nextSignal();
    if (due==tasks::GameQueue::Time::max()) return;
    // SKSE plugins live until process shutdown. Do not wait on thread
    // pool callbacks from a DLL destructor under the loader lock.
    static auto& timer=*new tasks::GameSignal([](void*) noexcept {
        try {
            if (const auto next=queue.signal()) wake(next);
            else arrange();
        } catch (...) {
            // An ordinary input frame can still issue a ticket.
        }
    },nullptr);
    if (!timer.request(due) && !timerReported.test_and_set())
        SKSE::log::warn("Could not start a delayed game wake. Waiting for an external frame");
}

void drain(tasks::GameQueue::Ticket ticket,const char* via)
{
    if (!ticket || !isGameThread() || RE::Main::GetSingleton()->GetRuntimeData().quitGame) return;
    using Queue=tasks::GameQueue;
    using Millis=std::chrono::milliseconds;
    Queue::Delivery delivery;
    const auto start=Queue::Clock::now();
    const auto executed=queue.drain(ticket,[] {
        try {throw;}
        catch (const std::exception& ex) {SKSE::log::error("Game task failed: {}",ex.what());}
        catch (...) {SKSE::log::error("Unknown game task failure");}
    },Queue::timeLimit,&delivery);
    const auto elapsed=std::chrono::duration_cast<Millis>(Queue::Clock::now()-start);
    if (executed && (delivery.rejections || delivery.waited>=Queue::overdueAfter) &&
        !resumedReported.test_and_set()) {
        SKSE::log::info("Game thread resumed with {} queued scene tasks. Executed {} this pass via {}. "
            "Wake wait {} ms, execution {} ms, worker rejections {}",
            delivery.queued,executed,via,std::chrono::duration_cast<Millis>(delivery.waited).count(),
            elapsed.count(),delivery.rejections);
    }
    if (executed && elapsed>=Millis(25) && !slowReported.test_and_set())
        SKSE::log::info("First slow game queue pass: {} ms for {} of {} jobs via {}",
            elapsed.count(),executed,delivery.queued,via);
    arrange();
}

void wake(tasks::GameQueue::Ticket ticket)
{
    if (!ticket) return;
    try {
        SKSE::GetTaskInterface()->AddTask([ticket] {
            if (!isGameThread()) {
                using Result=tasks::GameQueue::Postpone;
                const auto status=queue.postpone(ticket);
                if (status==Result::stale) return;
                if (!workerReported.test_and_set())
                    SKSE::log::info("SKSE task on a worker. Holding scene changes for the game thread");
                if (status==Result::waiting) {
                    if (!limitReported.test_and_set())
                        SKSE::log::warn("Game thread wake limit reached. Waiting for an external frame");
                } else arrange();
                return;
            }
            drain(ticket,"SKSE");
        });
    } catch (...) {
        queue.postpone(ticket);
        arrange();
        SKSE::log::error("Could not wake the game queue");
    }
}
} // namespace

bool isGameThread() noexcept
{
    const auto* main=RE::Main::GetSingleton();
    return main && main->threadID==REX::W32::GetCurrentThreadId();
}

void postGame(std::function<void()> job) {wake(queue.push(std::move(job)));}
void checkGameLoad(tasks::GameQueue::Time due,std::uint64_t world,tasks::GameQueue::Probe fn)
{
    if (const auto ticket=queue.checkAt(due,world,fn)) wake(ticket);
    else arrange();
}
void wakeGameTasks() {wake(queue.frame());}
void gameSceneReady(bool ready) {queue.sceneReady(ready && isGameThread());}
void cancelGameLoad(std::uint64_t world) {queue.cancelCheck(world);}
void inputGameTasks()
{
    const bool main=isGameThread();
    if (main && RE::Main::GetSingleton()->GetRuntimeData().quitGame) return;
    const auto pulse=queue.input(main);
    if (!pulse.ticket) return;
    if (!inputReported.test_and_set())
        SKSE::log::info("Input frame servicing game queue on {} thread",main ? "main" : "worker");
    // A confirmed game frame may claim one rejected or overdue pass.
    // Never consume nested submissions in this input dispatch.
    if (pulse.direct) drain(pulse.ticket,pulse.overdue ? "overdue input frame" : "input frame");
    else wake(pulse.ticket);
}
void retireGameObjects(std::shared_ptr<void> old) {queue.retire(std::move(old));}
void resetGameTasks()
{
    queue.reset();
    workerReported.clear();
    resumedReported.clear();
    slowReported.clear();
    timerReported.clear();
    limitReported.clear();
    inputReported.clear();
}

// The backend already owns an input observer. Its preview companion uses
// this independent observer for the lifetime of the companion DLL.
void installGamePulse()
{
    struct Pulse final : RE::BSTEventSink<RE::InputEvent*> {
        RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const*,
            RE::BSTEventSource<RE::InputEvent*>*) override
        {
            inputGameTasks();
            return RE::BSEventNotifyControl::kContinue;
        }
    };
    static auto* pulse=new Pulse;
    if (auto* input=RE::BSInputDeviceManager::GetSingleton()) input->AddEventSink(pulse);
}

} // namespace orm::plugin
