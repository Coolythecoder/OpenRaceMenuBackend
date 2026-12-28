#pragma once

#include <SKSE/SKSE.h>
#if defined(ORM_SKYRIM_1597) || defined(ORM_SKYRIM_VR)
#include <spdlog/sinks/basic_file_sink.h>
#endif
#ifdef ORM_SKYRIM_VR
#include "orm/VRPreflight.h"
#if defined(ORM_SKYRIM_1597) || !defined(EXCLUSIVE_SKYRIM_VR)
#error The VR loader requires a VR-only CommonLib build.
#endif
#endif

namespace orm::runtime {
inline constexpr REL::Version legacy{1, 5, 97, 0};
#ifdef ORM_SKYRIM_VR
// SKSEVR 2.0.12 skse_version.h uses MAKE_EXE_VR_VERSION with subversion 1.
// The EXE file version and Address Library filename still end in 0.
inline constexpr REL::Version vrLoader{1, 4, 15, 1}, skseVR{2, 0, 12, 0};
static_assert(vrLoader.pack()==0x010400F1 && skseVR.pack()==0x020000C0);
#endif

[[nodiscard]] inline bool accepts(const SKSE::QueryInterface* skse)
{
    if (!skse || skse->IsEditor()) return false;
    const auto game = skse->RuntimeVersion();
#if defined(ORM_SKYRIM_VR)
    return game == vrLoader && skse->SKSEVersion() == skseVR.pack();
#elif defined(ORM_SKYRIM_1597)
    return game == legacy && skse->SKSEVersion() >= REL::Version{2, 0, 20, 0}.pack();
#else
    return game >= REL::Version{1, 6, 640, 0} && game < REL::Version{1, 8, 0, 0};
#endif
}

#ifdef ORM_SKYRIM_VR
// Query only advertises compatibility. Every VR DLL must additionally pass
// this check on Load before SKSE::Init opens CommonLib's required CSV.
[[nodiscard]] inline bool accepts(const SKSE::LoadInterface* skse) noexcept
try {
    if (!accepts(static_cast<const SKSE::QueryInterface*>(skse))) return false;
    return vr::preflight(L"Data/SKSE/Plugins");
} catch (...) {
    return false;
}
#endif

constexpr void metadata(SKSE::PluginVersionData& version)
{
#if defined(ORM_SKYRIM_VR)
    version.versionIndependenceEx = 0;
    version.CompatibleVersions({vrLoader});
    version.MinimumRequiredXSEVersion(skseVR);
#elif defined(ORM_SKYRIM_1597)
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
#if defined(ORM_SKYRIM_1597) || defined(ORM_SKYRIM_VR)
    // Without AE CommonLib's SKSE::Init omits the log sink.
    try {
        if (auto path = SKSE::log::log_directory()) {
            *path /= std::format("{}.log", version.pluginName);
            auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path->string(), true);
            auto logger = std::make_shared<spdlog::logger>("global", sink);
            logger->flush_on(spdlog::level::info);
            logger->set_pattern("[%T.%e] [%=5t] [%L] %v");
            spdlog::set_default_logger(std::move(logger));
#ifdef ORM_SKYRIM_VR
            SKSE::log::info("{} v{} (Skyrim VR 1.4.15, SKSEVR 2.0.12, VR Address Library 0.328.0)",
                version.pluginName, version.GetPluginVersion().string());
#else
            SKSE::log::info("{} v{} (Skyrim 1.5.97)", version.pluginName, version.GetPluginVersion().string());
#endif
        }
    } catch (const std::exception&) {
        // Logging is optional if Documents is unavailable.
    }
#endif
}
}
