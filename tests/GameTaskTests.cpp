#include "orm/GameTask.h"

#include <atomic>
#include <deque>
#include <functional>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <thread>
#include <vector>

namespace {
void expect(bool condition,const char* what)
{
    if (!condition) throw std::runtime_error(what);
}

struct Actor : std::enable_shared_from_this<Actor> {
    bool deleted{};
    bool IsDeleted() const {return deleted;}
    struct Handle {
        std::weak_ptr<Actor> owner;
        std::shared_ptr<Actor> get() const {return owner.lock();}
    };
    Handle GetHandle() {return {weak_from_this()};}
};

void dispatch()
{
    auto owner=std::make_shared<Actor>();
    std::deque<std::function<void()>> queue;
    unsigned calls{},submitted{},world{};
    const auto post=[&](auto work){++submitted; queue.emplace_back(std::move(work));};
    const auto submit=[&](bool immediate,bool threadMatches) {
        orm::tasks::onReference(owner.get(),immediate && threadMatches,post,
            [&,generation=world]{return generation==world;},
            [&](Actor* ref){expect(ref==owner.get(),"Resolved wrong actor"); ++calls;});
    };
    // SKSE drains tasks posted by other tasks in this same pass. Simulate
    // a permanently false Main::threadID test, including during the drain.
    const auto drain=[&] {
        unsigned processed{};
        while (!queue.empty()) {
            expect(++processed<=4096,"Dispatcher submitted itself again");
            auto next=std::move(queue.front());
            queue.pop_front();
            next();
        }
        return processed;
    };
    submit(false,false);
    expect(drain()==1 && submitted==1 && calls==1,"Initial node overrides did not complete once");
    submit(true,false);
    expect(drain()==1 && calls==2,"Immediate worker submission lost or repeated");
    submit(true,true);
    expect(calls==3 && !drain(),"Synchronous request unexpectedly deferred");
    submit(false,true);
    ++world;
    expect(drain()==1 && calls==3,"Old save applied to new world");
    submit(false,true);
    owner->deleted=true;
    expect(drain()==1 && calls==3,"Deleted actor received work");
    owner->deleted=false;
    submit(false,true);
    owner.reset();
    expect(drain()==1 && calls==3,"Task held a stale actor");
}

void pulse()
{
    orm::tasks::PumpGate gate;
    std::deque<std::function<void()>> queue;
    auto submit=[&](std::function<void()> f){queue.push_back(std::move(f));};
    unsigned frames{},tasks{};
    std::function<void(bool)> run=[&](bool external){
        ++tasks;
        frames+=external;
        gate.schedule(false,submit,run);
    };
    for (unsigned i=0;i<10000;++i) gate.schedule(i%10==1,submit,run);
    expect(queue.size()==1,"Repeated requests did not coalesce");
    queue.front()();
    queue.front()();
    expect(queue.size()==1 && frames==1 && tasks==1,"Game task loop or repeated ticket");
    queue.clear();
    gate.schedule(true,submit,run);
    gate.cancel();
    gate.schedule(false,submit,run);
    queue.front()();
    gate.schedule(false,submit,run);
    expect(queue.size()==2 && tasks==1,"An old ticket unlocked a new job");
    queue.back()();
    expect(frames==1 && tasks==2,"Non-frame dispatch counted as a pulse");
    queue.clear();
    try {
        gate.schedule(false,[](auto){throw std::runtime_error("shutdown");},run);
    } catch (const std::runtime_error&) {}
    gate.schedule(false,submit,[](bool){throw std::runtime_error("failed job");});
    expect(queue.size()==1,"Failed submission stranded a pump");
    try {queue.back()();} catch (const std::runtime_error&) {}
    queue.clear();
    {
        std::vector<std::jthread> writers;
        for (unsigned i=0;i<8;++i) writers.emplace_back([&]{
            for (unsigned k=0;k<2000;++k) gate.schedule(true,submit,run);
        });
    }
    expect(queue.size()==1,"Concurrent requests created duplicate pumps");
    queue.back()();
    expect(frames==2 && tasks==3,"Lost pulse after failure");
}

void startup()
{
    orm::tasks::FirstCell gate;
    expect(!gate.claim(false,true,true),"Unrequested startup scan");
    for (unsigned i=0;i<2000;++i) {
        gate.begin();
        expect(!gate.claim(true,true,true) && !gate.claim(false,false,true) &&
            !gate.claim(false,true,false) && gate.waiting(),"Scan before player ready");
        if (i%2) gate.cancel();
        expect(gate.claim(false,true,true)==!(i%2) && !gate.claim(false,true,true),"Duplicate scan after load or reset");
    }
    std::atomic<unsigned> scans{};
    gate.begin();
    {
        std::vector<std::jthread> pulses;
        for (unsigned i=0;i<8;++i) pulses.emplace_back([&] {
            for (unsigned j=0;j<1000;++j) if (gate.claim(false,true,true)) ++scans;
        });
    }
    expect(scans==1 && !gate.waiting(),"Concurrent first cell claims");
}
}  // namespace

int main()
try {
    dispatch();
    pulse();
    startup();
    return 0;
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
