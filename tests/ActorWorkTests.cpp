// SPDX-License-Identifier: GPL-3.0-or-later
#include "obm/ActorWork.h"
#include "orm/GameQueue.h"
#include "orm/GameTask.h"
#include "orm/MenuData.h"
#include "orm/QuestAppearance.h"
#include "orm/Skeleton.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <barrier>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <vector>

namespace {
using namespace obm;
void check(bool ok,const char* message) {if (!ok) throw std::logic_error(message);}
constexpr FormID player=0x14;
void retirements()
{
    ActorResidency scene;
    orm::tasks::GameQueue queue;
    std::atomic<unsigned> scheduled{},released{};
    std::atomic<orm::tasks::GameQueue::Ticket> wake{};
    check(!scene.begin(0) && !scene.retiring(0),"null actor retired");
    for (FormID id=1;id<=64;++id) {
        check(!scene.begin(id) && !scene.begin(id),"live actor requested retirement");
    }
    // A loading burst contains mostly IDs that never owned a mesh. Repeated
    // events must not create a game task for every form in a save.
    {
        std::vector<std::jthread> workers;
        for (unsigned i=0;i<4;++i) workers.emplace_back([&] {
            for (FormID id=1;id<=12053;++id) {
                const auto ticket=scene.retiring(id);
                if (!ticket) continue;
                ++scheduled;
                const auto next=queue.push([&,id,ticket] {
                    if (scene.claim(id,ticket)) ++released;
                });
                if (next) wake=next;
            }
        });
    }
    check(scheduled==64 && queue.size()==64,"queued stale, duplicate or unrelated forms");
    check(scene.begin(4) && !scene.begin(4),"reused form did not discard the old mesh");
    const auto newTicket=scene.retiring(4);
    scene.drop(5);
    check(!scene.begin(5),"unload retained deleted form");
    check(queue.size()==64 && newTicket,"missing cleanup before reuse");
    // drain needs the original ticket. Disarm it as a loader would and wake
    // the game thread on the next input frame.
    queue.postpone(wake.load());
    const auto ticket=queue.frame();
    check(queue.drain(ticket,[]{throw;},std::chrono::seconds(10))==64 && released==62,
          "delayed deletion reached replacement form");
    check(scene.claim(4,newTicket) && !scene.claim(4,newTicket),"cleanup not single use");
    const auto stale=scene.retiring(5);
    scene.clear();
    check(!scene.begin(5) && !scene.claim(5,stale) && scene.retiring(5)!=stale,"world reused cleanup ticket");
}

void population()
{
    ActorWork jobs;
    Store store;
    constexpr unsigned count=16384,workers=8;
    constexpr FormID base=0x200001;
    jobs.queue(0,true,true);
    check(jobs.empty(),"queued the null form");
    std::barrier start(workers);
    {
        std::vector<std::jthread> threads;
        for (unsigned t=0;t<workers;++t) threads.emplace_back([&,t] {
            start.arrive_and_wait();
            for (unsigned i=0;i<count;++i) {
                auto id=base+i;
                // Different event sources can report the same actor.
                jobs.queue(id,t==1,t==2);
                if (i%workers==t) {
                    store.set(id,"obody_processed","OBody",0);
                    store.set(id,"Width","OBody",float(i%4)/4);
                }
            }
        });
    }
    check(jobs.take(0,player).empty(),"exceeded zero budget");
    std::vector<bool> visited(count);
    unsigned done{},frames{};
    while (done<count && frames<3000) {
        ++frames;
        jobs.queue(player,true,false);
        // Low IDs are resubmitted on every frame. Starting each batch at
        // begin() would starve all actors from the initial population.
        for (unsigned i=1;i<12;++i) jobs.queue(i,false,false);
        auto batch=jobs.take(8,player);
        check(batch.size()==8 && batch.contains(player),"lost player priority or budget");
        for(auto& [id,request]:batch) {
            if (id<base) continue;
            const auto index=id-base;
            check(index<count && !visited[index] && request.notify && request.generate,
                "duplicate work or lost coalesced flags");
            check(store.has(id,"obody_processed","OBody") && store.total(id,"Width")==float(index%4)/4,
                "lost value after simultaneous submissions");
            visited[index]=true;
            ++done;
        }
    }
    check(done==count,"high FormID starved");
    jobs.clear();
    check(jobs.empty() && jobs.take(8,player).empty(),"requests leaked across reset");
    const auto bytes=encodeState(store.entries());
    store.clear();
    store.replace(decodeState(bytes));
    check(encodeState(store.entries())==bytes,"large-load marker or value changed");
    std::cout<<count<<" actors processed in "<<frames<<" batches under constant low-ID traffic.\n";
}

void transitions()
{
    using namespace orm;
    tasks::GameQueue tasks;
    tasks::FirstCell first;
    quest::Recovery recovery;
    ActorWork jobs;
    unsigned stale{},calls{},failures{};
    for (unsigned step=1;step<=1000;++step) {
        const auto generation=step*2u;
        recovery.reset(generation);
        check(!recovery.submit({generation,44,{}}),"quest restored before co-save");
        auto restored=tasks.push([&] {++stale;});
        jobs.queue(player,true,true);
        // Return to the main menu before the old world's notification.
        recovery.reset(generation+1);
        tasks.reset();
        first.cancel();
        jobs.clear();
        check(!recovery.finish(generation,true) && !tasks.drain(restored,[]{}) &&
            jobs.empty(),"retired load changed the next game");
        first.begin();
        auto loading=tasks.push([&] {
            check(!first.claim(true,true,true) && !first.claim(false,true,false),"early 3D work");
            check(first.claim(false,true,true) && !first.claim(false,true,true),"lost first cell");
            menu::Publication editor;
            check(editor.accept(true,false) && editor.accept(false,false) &&
                !editor.accept(false,false) && editor.accept(false,true),"new character menu publication");
            ++calls;
        });
        tasks.postpone(loading);
        check(!tasks.drain(loading,[]{}),"loader owned a scene callback");
        tasks.drain(tasks.frame(),[&]{++failures;},tasks::GameQueue::Clock::duration::max());
        check(!tasks.size() && !first.waiting(),"pending work after creation");
        jobs.queue(player,true,false);
        jobs.forget(player);
        jobs.queue(player,false,true);
        const auto request=jobs.take(1,player).at(player);
        check(!request.notify && request.generate,"reused actor inherited a request");
    }
    check(!stale && !failures && calls==1000,"lost or repeated creation callback");
}
} // namespace

int main()
try {
    retirements();
    population();
    transitions();
    return 0;
} catch (const std::exception& ex) {
    std::cerr<<ex.what()<<'\n';
    return 1;
}
