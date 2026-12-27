#include "orm/GameQueue.h"

#ifdef _WIN32
#include "../src/plugin/GameSignal.h"
#include <condition_variable>
#endif
#include <atomic>
#include <iostream>
#include <map>
#include <memory>
#include <stdexcept>
#include <thread>
#include <vector>

namespace {
using Queue=orm::tasks::GameQueue;
using namespace std::chrono_literals;
void check(bool ok,const char* why) {if (!ok) throw std::runtime_error(why);}

void startup()
{
    Queue queue;
    int jobs{},failures{},released{};
    const auto main=std::this_thread::get_id();
    struct Held {
        Queue& queue;
        const std::thread::id owner;
        int& releases;
        ~Held() {
            // The last reference can call back into the queue on teardown.
            if (owner==std::this_thread::get_id()) ++releases;
            (void)queue.size();
        }
    };
    auto wake=queue.push([&,hold=std::shared_ptr<Held>(new Held{queue,main,released})] {++jobs;});
    check(wake!=0,"initial wake");
    std::thread([&] {
        for (int i=0;i<5000;++i) {
            queue.postpone(wake);
            check(queue.drain(wake,[&]{++failures;})==0,"duplicate worker wake");
            check(!queue.push([&] {++jobs;}),"spun on a loading worker");
            wake=queue.frame();
            check(wake!=0 && queue.frame()==0,"lost frame or duplicate wake");
        }
    }).join();
    check(!jobs && !released && !failures,"wrong-thread execution or release");
    auto count=queue.drain(wake,[&]{++failures;},2s);
    check(count==Queue::batchLimit && released==1,"bounded main task or resource release");
    queue.reset();
    auto current=queue.push([&]{++jobs;});
    check(current && !queue.drain(wake,[]{}),"old wake stole a new ticket");
    while (queue.size()) {
        check(current!=0,"stalled after a reset");
        queue.drain(current,[&]{++failures;},2s);
        current=queue.frame();
    }
    check(jobs==int(Queue::batchLimit)+1 && !failures && !current,"stale work after a reset");
}

void deferredScene()
{
    using Outcome=Queue::Postpone;
    Queue queue;
    unsigned executed{},wakes{};
    std::atomic<unsigned> wrong{};
    const auto main=std::this_thread::get_id();
    const auto task=[&]{if (std::this_thread::get_id()!=main) ++wrong; else ++executed;};
    const auto reject=[] {throw std::runtime_error("deferred scene task failed");};
    const auto never=Queue::Time::max();

    auto first=queue.push(task);
    Queue::Ticket retry{};
    std::thread([&]{
        const auto now=Queue::Clock::now();
        check(queue.postpone(first,now)==Outcome::retry,"no fallback signal");
        check(queue.postpone(first)==Outcome::stale,"duplicate fallback signal");
        check(!queue.signal(now) && !queue.signal(now+15ms),"immediate loader retry");
        retry=queue.signal(now+16ms);
        check(retry && !queue.signal(now+16ms),"duplicate timer callback");
    }).join();
    check(!executed && !wrong && queue.drain(retry,reject)==1 && executed==1,"missing input recovery");

    // In the worst case every SKSE task runs on the loading worker.
    // Bound both the number and the frequency of requests without input.
    for (unsigned i=0;i<64;++i) {
        auto ticket=queue.push(task);
        auto now=Queue::Clock::now();
        while (ticket) {
            ++wakes;
            const auto outcome=queue.postpone(ticket,now);
            check(outcome!=Outcome::stale && wakes<=Queue::maxMisses*(i+1),"unbounded wake on loader");
            const auto due=queue.nextSignal();
            if (outcome==Outcome::waiting) {
                check(due==never && !queue.signal(never),"retry limit ignored");
                break;
            }
            check(due>=now+16ms && due<=now+512ms && !queue.signal(due-1ms),"bad retry interval");
            now=due;
            ticket=queue.signal(now);
        }
        check(queue.size()==1 && queue.drain(queue.frame(),reject)==1,"input recovery after retry");
    }
    check(wakes==Queue::maxMisses*64 && executed==65 && !wrong,"unexpected dispatch count");

    first=queue.push(task);
    check(queue.postpone(first)==Outcome::retry,"arm reset test");
    const auto previous=queue.nextSignal();
    queue.reset();
    check(queue.nextSignal()==never && !queue.signal(previous),"stale timer after load");
    auto fresh=queue.push(task);
    check(!queue.signal(previous) && queue.postpone(first)==Outcome::stale,"stale callback after load");
    check(queue.drain(fresh,reject,2s)==1 && executed==66,"late wake consumed newer work");
    auto race=queue.push(task);
    check(queue.postpone(race)==Outcome::retry,"arm race test");
    const auto due=queue.nextSignal();
    std::atomic<Queue::Ticket> winner{};
    std::atomic<unsigned> winners{};
    {
        std::vector<std::jthread> threads;
        for (int i=0;i<16;++i) threads.emplace_back([&,i] {
            if (auto id=i%2 ? queue.signal(due) : queue.frame()) {winner=id;++winners;}
        });
    }
    check(winners==1 && queue.drain(winner,reject)==1 && !wrong && executed==67,
        "input and timer callbacks duplicated work");
}

thread_local std::vector<Queue::Ticket> checks;
void onCheck(Queue::Ticket world) {checks.push_back(world);}
void unpaused()
{
    Queue queue;
    const auto main=std::this_thread::get_id();
    unsigned executed{},nested{},failures{};
    const auto failed=[&]{++failures;};
    const auto task=[&]{
        check(main==std::this_thread::get_id(),"input work off game thread");
        ++executed;
        check(!queue.input(true).ticket,"nested input drain");
    };
    using Outcome=Queue::Postpone;
    const auto begin=checks.size();
    for (unsigned cycle=0;cycle<512;++cycle) {
        const auto world=cycle+1000;
        auto id=queue.push([&] {
            task();
            check(!queue.push([&]{++nested;}),"nested wake");
        });
        for (int i=1;i<153;++i) check(!queue.push(task),"extra scene ticket");
        check(!queue.checkAt(Queue::Clock::now(),world,onCheck),"extra probe ticket");
        // Before the first rejection use ordinary dispatch. Never grab
        // an active ticket on the strength of an input event alone.
        check(!queue.input(true).ticket && !queue.input(false).ticket,"stole a normal wake");
        const auto time=Queue::Clock::now();
        check(queue.postpone(id,time)==Outcome::retry,"no rejection");
        check(!queue.input(false,time).ticket,"worker bypassed timer");
        const auto old=queue.signal(queue.nextSignal());
        check(old!=0,"expected a timer race");
        auto pulse=queue.input(true);
        check(pulse.ticket && pulse.direct && pulse.ticket!=old,"lost game frame");
        check(queue.postpone(old)==Outcome::stale && !queue.drain(old,failed),"timer retained ownership");
        check(queue.drain(pulse.ticket,failed,0ms)==1 && checks.size()==begin+cycle+1 &&
            checks.back()==world && executed==153*cycle,"wrong first job");
        for (int pass=0;pass<2;++pass) {
            const auto worker=queue.signal(queue.nextSignal());
            check(worker && queue.postpone(worker)==Outcome::retry,"no deferred scene work");
            pulse=queue.input(true);
            check(pulse.direct && queue.drain(pulse.ticket,failed,1h)==(pass ? 26U : 128U),
                "unpaused delivery budget");
        }
        check(!queue.size() && !failures && nested==cycle+1 && executed==153*(cycle+1),
            "lost a queued or nested job");
    }
    auto id=queue.push(task);
    auto now=Queue::Clock::now();
    for (unsigned i=0;i<Queue::maxMisses;++i) {
        const auto status=queue.postpone(id,now);
        if (i+1==Queue::maxMisses) {
            check(status==Outcome::waiting,"ignored external cap");
            break;
        }
        now=queue.nextSignal();
        const auto pulse=queue.input(false,now);
        check(status==Outcome::retry && pulse.ticket && !pulse.direct,"worker stole a batch");
        id=pulse.ticket;
    }
    for (int i=0;i<1000;++i)
        check(!queue.input(false,now+1ms*i).ticket,"busy loop at limit");
    auto late=queue.input(false,now+1s);
    check(late.ticket && !late.direct,"no bounded external wake");
    const auto takeover=queue.input(true);
    check(takeover.direct && takeover.ticket!=late.ticket,"late ticket not superseded");
    queue.reset();
    check(!queue.drain(takeover.ticket,failed) && queue.postpone(late.ticket)==Outcome::stale,
        "old pulse escaped reset");
    const auto prior=checks.size();
    auto fresh=queue.checkAt(Queue::Clock::now(),4000,onCheck);
    queue.cancelCheck(3999);
    check(fresh && queue.drain(fresh,failed)==1 && checks.size()==prior+1 && checks.back()==4000,
        "other world cancelled a newer check");
    id=queue.push(task);
    (void)queue.checkAt(Queue::Clock::now(),4001,onCheck);
    queue.cancelCheck(4001);
    check(queue.drain(id,failed)==1 && checks.size()==prior+1 && !failures && !queue.size(),
        "loading close repeated a probe or lost scene work");
}

void overdueDelivery()
{
    Queue queue;
    unsigned executed{},failures{};
    const auto failed=[&]{++failures;};
    const auto main=std::this_thread::get_id();
    const auto job=[&] {
        check(main==std::this_thread::get_id(),"worker stole overdue job");
        check(!queue.input(true,Queue::Clock::now()+1h).ticket,"nested overdue drain");
        ++executed;
    };
    const auto late=[] {return Queue::Clock::now()+Queue::overdueAfter+10ms;};
    for (unsigned cycle=0;cycle<512;++cycle) {
        auto before=Queue::Clock::now();
        auto old=queue.push(job);
        check(old && !queue.input(true,before+Queue::overdueAfter-1ms).ticket,
            "claimed normal delivery");
        check(!queue.input(true,late()).ticket,"overdue wake ran during loading");
        queue.sceneReady(true);
        check(!queue.input(false,late()).ticket,"worker claimed overdue signal");
        const auto pulse=queue.input(true,late());
        check(pulse.direct && pulse.overdue && pulse.ticket!=old,"main thread missed an overdue wake");
        Queue::Delivery report{};
        if (cycle&1) {
            std::jthread acknowledge([&]{
                check(queue.postpone(old)==Queue::Postpone::stale,"late worker changed ownership");
            });
        }
        check(queue.drain(pulse.ticket,failed,1h,&report)==1 && report.queued==1 &&
            !report.rejections && executed==cycle+1,"overdue work was lost");
        if (!(cycle&1)) check(!queue.drain(old,failed),"original delegate ran twice");
        check(!queue.drain(pulse.ticket,failed),"duplicate frame ran twice");
        queue.sceneReady(false);
    }
    queue.sceneReady(true);
    auto old=queue.push(job);
    const auto claim=queue.input(true,late());
    check(queue.drain(claim.ticket,failed)==1,"blocked overdue wake");
    auto next=queue.push(job);
    check(next && !queue.input(true,late()).ticket,"outstanding callbacks accumulated");
    check(!queue.drain(old,failed),"late callback ran fresh work");
    auto again=queue.input(true,late());
    check(again.ticket && again.overdue,"late acknowledgement failed to free the slot");
    queue.reset();
    check(!queue.drain(again.ticket,failed) && !queue.drain(next,failed),"obsolete execution after reset");
    const auto worker=queue.push(job);
    check(!queue.input(true,late()).ticket,"new world reused scene readiness");
    check(queue.postpone(worker)==Queue::Postpone::retry,"worker rejection missing");
    const auto pass=queue.input(true);
    Queue::Delivery report{};
    check(pass.direct && !pass.overdue && queue.drain(pass.ticket,failed,1h,&report)==1 &&
        report.rejections==1 && report.queued==2 && report.waited>=0ms,"wrong delivery accounting");
    check(executed==514 && !failures && !queue.size(),"bad recovery count");
}

void loadBacklog()
{
    Queue queue;
    const auto reject=[] {throw std::runtime_error("load task failed");};
    const auto never=Queue::Time::max();
    // Same observed load size as Save 1. A body job can exhaust a slice,
    // and Flush queues its face update *during* a pass. No input arrives.
    for (unsigned i=0;i<512;++i) {
        unsigned ordinary{},face{},passes{};
        auto ticket=queue.push([&] {
            ++ordinary;
            check(!queue.push([&]{++face;}),"recursive job submitted synchronously");
        });
        for (int j=0;j<152;++j) check(!queue.push([&]{++ordinary;}),"extra ticket on load");
        check(!queue.checkAt(Queue::Clock::now(),i+1,onCheck),"duplicate load ticket");
        for (int j=0;j<3;++j) {
            check(queue.postpone(ticket)==Queue::Postpone::retry,"worker wake lost");
            ticket=queue.signal(queue.nextSignal());
            check(ticket && !ordinary && !face,"worker ran scene work");
        }
        check(queue.drain(ticket,reject,0ms)==1 && !ordinary && checks.size()==i+1 &&
              checks.back()==i+1,"player did not get first load slot");
        while (queue.size()) {
            const auto due=queue.nextSignal();
            check(++passes<=154 && due!=never && !queue.signal(due-1ms),"stalled or early continuation");
            const auto next=queue.signal(due);
            check(next && !queue.signal(due),"timer duplicated a pass");
            check(queue.drain(next,reject,i%2==0 ? 1h : 0h)>0,"no progress");
        }
        check(queue.nextSignal()==never && !queue.frame() && ordinary==153 && face==1 &&
              passes==(i%2==0 ? 2U:154U),"incomplete silent load");
    }
    auto due=Queue::Clock::now()+1h;
    check(!queue.checkAt(due,900,onCheck) && queue.nextSignal()==due && !queue.frame(),
          "early face check");
    auto id=queue.push([]{});
    check(id && queue.drain(id,reject)==1 && queue.nextSignal()==due,"delayed check held a regular task");
    check(!queue.checkAt(due+1s,900,onCheck) && !queue.checkAt(due-1s,899,onCheck) &&
          queue.nextSignal()==due,"late or older world superseded a check");
    queue.reset();
    check(!queue.signal(due) && !queue.size() && checks.size()==512,"probe survived revert");
}
#ifdef _WIN32
void realTimer()
{
    struct Host {
        Queue queue;
        std::mutex mutex;
        std::condition_variable ready;
        Queue::Ticket next{};
        orm::tasks::GameSignal* timer{};
        std::thread::id callback;
        unsigned delivered{};
    } host;
    const auto main=std::this_thread::get_id();
    orm::tasks::GameSignal timer([](void* ptr) noexcept {
        auto& h=*static_cast<Host*>(ptr);
        const auto ticket=h.queue.signal();
        if (!ticket) {
            h.timer->request(h.queue.nextSignal());
            return;
        }
        std::scoped_lock lock(h.mutex);
        h.next=ticket;
        h.callback=std::this_thread::get_id();
        ++h.delivered;
        h.ready.notify_one();
    },&host);
    host.timer=&timer;
    int calls{};
    auto ticket=host.queue.push([&]{++calls;});
    check(timer.request(Queue::Clock::now()+1h),"could not start one-shot timer");
    for (unsigned i=0;i<4;++i) {
        check(host.queue.postpone(ticket)==Queue::Postpone::retry,"timer setup");
        const auto due=host.queue.nextSignal();
        check(timer.request(due) && timer.request(due+1h),"timer rearm failed");
        std::unique_lock lock(host.mutex);
        check(host.ready.wait_for(lock,5s,[&]{return host.delivered==i+1;}),"timer timed out");
        check(host.callback!=main && host.next && !calls && Queue::Clock::now()>=due,
              "bad timer ownership, delivery or time");
        ticket=std::exchange(host.next,0);
    }
    check(host.queue.drain(ticket,[]{throw;})==1 && calls==1,"delayed callback lost job");
}
#endif

void nesting()
{
    Queue queue;
    int calls{},errors{};
    std::function<void()> repeat=[&] {
        ++calls;
        check(!queue.push(repeat),"same-pass recursive wake");
        check(!queue.frame(),"nested drain");
    };
    auto wake=queue.push(repeat);
    for (int i=0;i<2000;++i) {
        check(queue.drain(wake,[&]{++errors;})==1 && calls==i+1 && !errors,"unbounded dispatch");
        wake=queue.frame();
    }
    queue.reset();
    wake=queue.push([&] {
        queue.reset();
        check(!queue.push([&]{++calls;}),"nested load wake");
        throw std::runtime_error("simulated failure");
    });
    check(!queue.push([&]{calls=0;}),"unexpected extra ticket");
    queue.drain(wake,[&]{++errors;},2s);
    check(calls==2000 && errors==1,"failed job or cross-session execution");
    queue.drain(queue.frame(),[&]{++errors;},2s);
    check(calls==2001 && !queue.size(),"new session job lost");
    wake=queue.push([&]{++calls;});
    check(!queue.push([&]{++calls;}),"duplicate ticket");
    check(queue.drain(wake,[]{},0ms)==1 && queue.size()==1,"time slice limit");
    check(queue.drain(queue.frame(),[]{})==1,"budget carryover");
}

void retirement()
{
    Queue queue;
    const auto main=std::this_thread::get_id();
    std::atomic<unsigned> disposed{},wrongThread{};
    struct Reference {
        std::thread::id game;
        std::atomic<unsigned>& count;
        std::atomic<unsigned>& bad;
        Queue& owner;
        ~Reference() {
            if (std::this_thread::get_id()!=game) ++bad;
            // Destructors can call back into the queue.
            (void)owner.size();
            ++count;
        }
    };
    using Scene=std::map<unsigned,std::shared_ptr<Reference>>;
    std::atomic<std::shared_ptr<Scene>> world{std::make_shared<Scene>()};
    const auto actor=[&] {
        return std::shared_ptr<Reference>(new Reference{main,disposed,wrongThread,queue});
    };
    // Keep a game operation alive across a worker's atomic world exchange.
    auto inFlight=world.load();
    inFlight->emplace(0x14U,actor());
    Scene material,overlay;
    for (unsigned i=0;i<512;++i) {
        material.emplace(i,actor());
        overlay.emplace(i,actor());
    }
    auto stale=queue.push([] {throw std::runtime_error("stale scene mutation");});
    std::thread([&] {
        queue.reset();
        queue.retire(world.exchange(std::make_shared<Scene>()));
        queue.retire(orm::tasks::takeResources(material));
        queue.retire(orm::tasks::takeResources(overlay));
        queue.retire(orm::tasks::takeResources(overlay));
        queue.reset();
        check(!queue.drain(stale,[]{}),"stale loader drained resources");
    }).join();
    check(overlay.empty() && material.empty() && world.load()->empty(),"old world still visible");
    check(!disposed && !wrongThread && queue.size()==4,"premature release or empty retirement");
    auto next=world.load();
    next->emplace(0x14U,actor());
    check(next->at(0x14U)!=inFlight->at(0x14U),"new actor aliases old actor");
    queue.drain(queue.frame(),[]{throw std::runtime_error("old scene work executed");},2s);
    check(disposed==1024 && !wrongThread && !queue.size(),"old material or overlay lifetime");
    inFlight.reset();
    check(disposed==1025 && next->contains(0x14U),"in-flight scene protection");

    // Repeated world changes with no intervening frame must not destroy
    // resources on the worker or lose the subsequent game's first task.
    next.reset();
    std::thread([&] {
        for (unsigned i=0;i<1000;++i) {
            queue.reset();
            queue.retire(world.exchange(std::make_shared<Scene>()));
            world.load()->emplace(0x14U,actor());
        }
    }).join();
    check(disposed==1025 && !wrongThread,"loader released a live resource");
    unsigned ran{};
    auto ticket=queue.push([&]{++ran;});
    while (ticket) {
        queue.drain(ticket,[]{throw std::runtime_error("unexpected disposal failure");},2s);
        ticket=queue.frame();
    }
    check(disposed==2025 && ran==1 && !wrongThread && !queue.size(),"bounded release after repeated loads");
    world.load()->clear();
    check(disposed==2026 && !wrongThread,"new world retirement");
}

void concurrent()
{
    Queue queue;
    std::atomic<unsigned> wakes{},calls{};
    std::atomic<Queue::Ticket> ticket{};
    {
        std::vector<std::jthread> workers;
        for (int i=0;i<8;++i) workers.emplace_back([&] {
            for (unsigned n=0;n<2048;++n) {
                if (auto id=queue.push([&]{++calls;})) {ticket=id;++wakes;}
            }
        });
    }
    check(wakes==1 && queue.size()==16384,"duplicate worker tickets");
    while (auto wake=ticket.load()) {
        queue.drain(wake,[]{},2s);
        ticket=queue.frame();
    }
    check(calls==16384 && !queue.size(),"worker request loss");
}
}

int main()
try {
    startup();
    deferredScene();
    loadBacklog();
    overdueDelivery();
    unpaused();
#ifdef _WIN32
    realTimer();
#endif
    nesting();
    retirement();
    concurrent();
    std::cout<<"Game-thread queue, retries, reset, 2,026 releases, budgets and concurrent delivery passed\n";
    return 0;
} catch (const std::exception& ex) {
    std::cerr<<ex.what()<<'\n';
    return 1;
}
