#include "Bindings.h"
#include "DirectAPI.h"
#include "orm/RuntimeTarget.h"
#include "Configuration.h"
#include "State.h"
#include "Visuals.h"
#include "Services.h"
#include "Items.h"
#include "NativeTints.h"
#include "CharacterService.h"
#include "MenuEvents.h"
#include "body/Body.h"

#include <REX/W32/KERNEL32.h>

std::uint32_t orm::plugin::skseVersion{};
bool orm::plugin::backendEnabled{};

namespace {
orm::Interfaces services;
std::atomic<bool> available{};

void registerInterfaces()
{
    if (available) return;
    services.provide("BodyMorph", orm::plugin::body::api());
    services.provide("NiTransform", orm::plugin::transforms());
    services.provide("Overlay", orm::plugin::visuals::overlays());
    services.provide("Override", orm::plugin::visuals::overrides());
    services.provide("FormTag", orm::plugin::services::formTags());
    services.provide("Attachment", orm::plugin::services::attachments());
    services.provide("ItemData", orm::plugin::items::nativeItems());
    services.provide("Preset", orm::plugin::character::provider());
    services.provide("FaceMorph", orm::plugin::nativeFaces());
    services.provide("TintMask", orm::plugin::items::nativeTints());
    if (auto* commands = orm::plugin::services::installCommands()) {
        services.provide("Command", *commands);
        SKSE::log::info("Registered the skee console command");
    } else {
        SKSE::log::warn("Console slot unavailable. Skipping the Command interface");
    }
    services.provide("ActorUpdateManager", orm::plugin::services::actorUpdates());
    available=true;
}

bool registerPapyrus(RE::BSScript::IVirtualMachine* vm)
{
    return vm && orm::plugin::body::registerPapyrus(vm) && orm::plugin::registerTransforms(vm) &&
        orm::plugin::visuals::registerScripts(vm) && orm::plugin::visuals::registerOverrides(vm) &&
        orm::plugin::items::registerScripts(vm) && orm::plugin::registerExtraScripts(vm) &&
        orm::plugin::services::registerAttachments(vm) && orm::plugin::registerMenuScripts(vm) &&
        orm::plugin::character::registerScripts(vm);
}

void onMessage(SKSE::MessagingInterface::Message* message)
{
    if (!message) return;
    if (message->type != SKSE::MessagingInterface::kPostLoad) {
        if (orm::plugin::backendEnabled) {
            orm::plugin::body::onMessage(*message);
            orm::plugin::stateMessage(*message);
        }
        return;
    }
    // Wait for all plugins so the decision is independent of DLL load order.
    if (REX::W32::GetModuleHandleW(L"skee64.dll")) {
        SKSE::log::warn("RaceMenu detected. Leaving CharGen to skee64.dll.");
        return;
    }
    registerInterfaces();
    orm::plugin::installState();
    orm::plugin::body::onMessage(*message);
    orm::plugin::backendEnabled = true;
    // Legacy messaging may register early. Direct access always waits for
    // the post-load provider decision and the initialized game services.
    orm::plugin::publishDirect(services);
    if (!SKSE::GetScaleformInterface()->Register(orm::plugin::visuals::registerScaleform, "NiOverride")) {
        SKSE::log::error("Failed to register NiOverride Scaleform provider");
    }
    if (!SKSE::GetPapyrusInterface()->Register(registerPapyrus)) {
        SKSE::log::error("Failed to register Papyrus interfaces");
    }
    if (SKSE::GetScaleformInterface()->Register(orm::plugin::registerCharGen, "CharGen")) {
        SKSE::log::info("Registered the CharGen Scaleform provider");
    } else {
        SKSE::log::error("Could not register CharGen. Check for a conflicting provider.");
    }
}

}  // namespace

extern "C" __declspec(dllexport) void ORM_Exchange_v1(std::uint32_t type, void* data,
    std::uint32_t size, const char* sender) noexcept
{
    if (!available || REX::W32::GetModuleHandleW(L"skee64.dll")) return;
    static orm::OBodyInterfaces clients(services, orm::plugin::body::obodyAPI());
    if (clients.exchange(type, data, size, sender)) {
        SKSE::log::info("Provided native interfaces to {}", sender ? sender : "unknown client");
    }
}

SKSE_PLUGIN_VERSION = [] {
    SKSE::PluginVersionData version;
    version.PluginName("OpenRaceMenuBackend");
    version.AuthorName("OpenRaceMenuBackend contributors");
    version.PluginVersion(REL::Version{ORM_VERSION_MAJOR, ORM_VERSION_MINOR, ORM_VERSION_PATCH, 0});
    orm::runtime::metadata(version);
    return version;
}();

SKSE_PLUGIN_LOAD(const SKSE::LoadInterface* skse)
{
    if (!orm::runtime::accepts(skse)) return false;
    const auto runtime = skse->RuntimeVersion();
    orm::runtime::initialize(skse, SKSEPlugin_Version);
    orm::plugin::skseVersion = skse->SKSEVersion();
    SKSE::log::info("Skyrim {}", runtime.string());
    const auto messaging = SKSE::GetMessagingInterface();
    if (!messaging || !SKSE::GetScaleformInterface() || !SKSE::GetTaskInterface() ||
        !SKSE::GetSerializationInterface() || !SKSE::GetPapyrusInterface()) return false;
    const auto& cfg=orm::plugin::config();
    orm::plugin::body::configure();
    SKSE::log::info("Configuration files base {}, custom {}, backend {}. Early registration {}",
        cfg.loaded[0],cfg.loaded[1],cfg.loaded[2],cfg.earlyRegistration);
    for (const auto& warning : cfg.warnings) SKSE::log::warn("INI: {}",warning);
    if (cfg.earlyRegistration) {
        std::error_code ec;
        auto dir=std::filesystem::path(REL::Module::get().filePath().data()).parent_path();
        if (!REX::W32::GetModuleHandleW(L"skee64.dll") &&
            !std::filesystem::exists(dir/"Data/SKSE/Plugins/skee64.dll",ec) && !ec) registerInterfaces();
    }
    return messaging->RegisterListener(onMessage);
}
