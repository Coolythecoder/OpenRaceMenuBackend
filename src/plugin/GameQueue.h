#pragma once

#include "orm/GameQueue.h"

namespace orm::plugin {

[[nodiscard]] bool isGameThread() noexcept;
void postGame(std::function<void()> job);
void wakeGameTasks();
void gameSceneReady(bool ready);
void inputGameTasks();
void cancelGameLoad(std::uint64_t world);
void checkGameLoad(tasks::GameQueue::Time due,std::uint64_t world,tasks::GameQueue::Probe fn);
void installGamePulse();
void resetGameTasks();
void retireGameObjects(std::shared_ptr<void> old);

template<class Collection>
void retireCollection(Collection& live)
{
    retireGameObjects(tasks::takeResources(live));
}

} // namespace orm::plugin
