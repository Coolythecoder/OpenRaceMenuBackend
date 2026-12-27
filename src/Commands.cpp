#include "orm/Commands.h"
#include "orm/Text.h"

namespace orm {

bool Commands::RegisterCommand(const char* name,const char* description,CommandCallback handler)
try {
    if (!name || !*name || !handler) return false;
    auto key = lower(name);
    if (key.size() > 128 || std::ranges::any_of(key,[](unsigned char c) {return c <= 32 || c == 127;})) return false;
    std::scoped_lock lock(mutex_);
    auto& list = commands_[key];
    if (std::ranges::any_of(list,[&](const Entry& e) {return e.first == handler;})) return false;
    list.emplace_back(handler,description ? description : "");
    return true;
} catch (...) {return false;}

bool Commands::execute(std::string_view name,RE::TESObjectREFR* target,const char* arguments) const
{
    std::vector<CommandCallback> handlers;
    {
        std::scoped_lock lock(mutex_);
        const auto it = commands_.find(lower(name));
        if (it == commands_.end()) return false;
        for (const auto& [handler,description] : it->second) handlers.push_back(handler);
    }
    // A callback can query help or register another callback. Its snapshot
    // stays stable until the next invocation.
    for (const auto& handler : handlers) {
        try {
            if (handler(target,arguments ? arguments : "")) return true;
        } catch (...) {}
    }
    return false;
}

std::vector<std::pair<std::string,std::string>> Commands::help() const
{
    std::scoped_lock lock(mutex_);
    std::vector<std::pair<std::string,std::string>> result;
    for (const auto& [name,entries] : commands_) {
        for (const auto& [callback,description] : entries) result.emplace_back(name,description);
    }
    return result;
}

}  // namespace orm
