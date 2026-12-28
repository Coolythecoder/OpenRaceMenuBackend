#include "orm/RuntimeTarget.h"

extern "C" SKSE::PluginVersionData SKSEPlugin_Version;

// SKSE 2.0.20 and SKSEVR 2.0.12 require Query. Advertise exactly the same
// identity (including the native bridge's "skee" message endpoint).
SKSE_EXPORT bool SKSEPlugin_Query(const SKSE::QueryInterface* skse, SKSE::PluginInfo* info)
{
    if (!info || !orm::runtime::accepts(skse)) return false;
    info->infoVersion = SKSE::PluginInfo::kVersion;
    info->name = SKSEPlugin_Version.pluginName;
    info->version = SKSEPlugin_Version.pluginVersion;
    return true;
}
