#pragma once

#include <SKSE/SKSE.h>
#ifdef ORM_SKYRIM_1597
#include <spdlog/sinks/basic_file_sink.h>
#endif

namespace orm::runtime {
inline constexpr REL::Version legacy{1, 5, 97, 0};

[[nodiscard]] inline bool accepts(const SKSE::QueryInterface* skse)
{
    if (!skse || skse->IsEditor()) return false;
    const auto game = skse->RuntimeVersion();
#ifdef ORM_SKYRIM_1597
    return game == legacy && skse->SKSEVersion() >= REL::Version{2, 0, 20, 0}.pack();
#else
    return game >= REL::Version{1, 6, 640, 0} && game < REL::Version{1, 8, 0, 0};
#endif
}

constexpr void metadata(SKSE::PluginVersionData& version)
{
#ifdef ORM_SKYRIM_1597
    // The old loader calls Query. New loaders must never select these layouts.
    version.versionIndependenceEx = 0;
    version.CompatibleVersions({legacy});
#else
    version.UsesAddressLibrary();
    version.UsesUpdatedStructs();
#endif
}

inline void initialize(const SKSE::LoadInterface* skse, [[maybe_unused]] const SKSE::PluginVersionData& version)
{
    SKSE::Init(skse);
#ifdef ORM_SKYRIM_1597
    // In SE-only CommonLib builds SKSE::Init omits the log sink.
    try {
        if (auto path = SKSE::log::log_directory()) {
            *path /= std::format("{}.log", version.pluginName);
            auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path->string(), true);
            auto logger = std::make_shared<spdlog::logger>("global", sink);
            logger->flush_on(spdlog::level::info);
            logger->set_pattern("[%T.%e] [%=5t] [%L] %v");
            spdlog::set_default_logger(std::move(logger));
            SKSE::log::info("{} v{} (Skyrim 1.5.97)", version.pluginName, version.GetPluginVersion().string());
        }
    } catch (const std::exception&) {
        // Logging is optional if Documents is unavailable.
    }
#endif
}
}
