#pragma once

#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <vector>
#include "orm/interop/IPluginInterface.h"

namespace orm {

class Commands final : public ICommandInterface {
public:
    std::uint32_t GetVersion() override {return 0;}
    void Revert() override {}  // Plugin registrations live across save loads.
    bool RegisterCommand(const char* name,const char* description,CommandCallback handler) override;
    bool execute(std::string_view name,RE::TESObjectREFR* target,const char* arguments) const;
    std::vector<std::pair<std::string,std::string>> help() const;
private:
    using Entry = std::pair<CommandCallback,std::string>;
    mutable std::mutex mutex_;
    std::map<std::string,std::vector<Entry>> commands_;
};

}  // namespace orm
