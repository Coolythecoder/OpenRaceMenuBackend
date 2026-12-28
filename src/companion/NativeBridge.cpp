// SKSE routes addressed messages by the metadata name, not the DLL filename.
// Keep this compatibility endpoint separate from the backend's own identity.
#include <RE/Skyrim.h>
#include "../plugin/Configuration.h"
#include "orm/RuntimeTarget.h"
#include <SKSE/SKSE.h>
#include <REX/W32/KERNEL32.h>
#include "BridgeIdentity.h"

#ifdef ORM_FILENAME_BRIDGE
extern "C" {
__declspec(dllexport) constinit orm::bridge::Identity ORM_FilenameBridge_v1;
}
#endif

namespace {
using Message = SKSE::MessagingInterface::Message;
using Exchange = void (*)(std::uint32_t, void*, std::uint32_t, const char*) noexcept;
std::atomic<Exchange> exchange{};
bool listening{};

auto matchingBackend()
{
    auto module=REX::W32::GetModuleHandleW(L"OpenRaceMenuBackend.dll");
#ifdef ORM_FILENAME_BRIDGE
    if (module) {
        const auto* metadata=static_cast<const SKSE::PluginVersionData*>(
            REX::W32::GetProcAddress(module,"SKSEPlugin_Version"));
        if (!metadata || metadata->GetPluginVersion().pack()!=orm::bridge::Identity::build ||
            !REX::W32::GetProcAddress(module,"ORM_BridgeReady_v1")) module=nullptr;
    }
#endif
    return module;
}

Exchange endpoint()
{
    if (const auto cached=exchange.load()) return cached;
    const auto backend=matchingBackend();
    if (!backend) return nullptr;
    const auto handle=reinterpret_cast<Exchange>(REX::W32::GetProcAddress(backend,"ORM_Exchange_v1"));
    if (handle) exchange.store(handle);
    return handle;
}

void receive(Message* message)
{
    if (!message) return;
    if (const auto send=endpoint()) {
        send(message->type, message->data, message->dataLen, message->sender);
    }
}

void initialize(Message* message)
{
    if (!message || message->type != SKSE::MessagingInterface::kPostLoad ||
        orm::bridge::provider()==orm::bridge::Provider::conflict) return;

    const auto backend = matchingBackend();
    if (!backend) return;
    const auto send=endpoint();
    if (send && !listening) listening=SKSE::GetMessagingInterface()->RegisterListener(nullptr,receive);
    // Read the legacy section with this bridge's SKSE handle. Only the
    // backend writes records, using its own distinct ORMB ID.
    using Load = SKSE::SerializationInterface::EventCallback*;
    auto import = reinterpret_cast<Load>(REX::W32::GetProcAddress(backend,"ORM_ImportSKEE_v1"));
    if (const auto* io = SKSE::GetSerializationInterface(); send && import && io) {
        io->SetUniqueID(0x534B4545);
        io->SetLoadCallback(import);
    }
}
}

SKSE_PLUGIN_VERSION = [] {
    SKSE::PluginVersionData version;
    version.PluginName("skee");
    version.AuthorName("OpenRaceMenuBackend compatibility bridge");
    version.PluginVersion(REL::Version{ORM_VERSION_MAJOR, ORM_VERSION_MINOR, ORM_VERSION_PATCH, 0});
    orm::runtime::metadata(version);
    return version;
}();

SKSE_PLUGIN_LOAD(const SKSE::LoadInterface* skse)
{
    if (!orm::runtime::accepts(skse)) return false;
    // Avoid competing for the same message address, including when this
    // DLL would be loaded before the original RaceMenu plugin.
    std::error_code ec;
    const auto dir = std::filesystem::path(REL::Module::get().filePath().data()).parent_path();
#ifdef ORM_FILENAME_BRIDGE
    if (REX::W32::GetModuleHandleW(L"skee64.dll")!=REX::W32::GetCurrentModule() ||
        REX::W32::GetModuleHandleW(L"OpenRaceMenuNative.dll") ||
        std::filesystem::exists(dir / "Data/SKSE/Plugins/OpenRaceMenuNative.dll", ec) || ec) return false;
#else
    if (REX::W32::GetModuleHandleW(L"skee64.dll") ||
        std::filesystem::exists(dir / "Data/SKSE/Plugins/skee64.dll", ec) || ec) return false;
#endif
    SKSE::Init(skse, false);
    const auto* messages = SKSE::GetMessagingInterface();
    if (!messages || !messages->RegisterListener(initialize)) return false;
    const bool early=orm::plugin::config().earlyRegistration;
#ifdef ORM_FILENAME_BRIDGE
    ORM_FilenameBridge_v1.ready.store(true,std::memory_order_release);
    // The backend can load before this bridge. Let it finish the optional
    // early registration now that there is a known owner of the filename.
    if (early) {
        if (const auto backend=matchingBackend()) {
            using Ready=void (*)() noexcept;
            const auto notify=reinterpret_cast<Ready>(REX::W32::GetProcAddress(backend,"ORM_BridgeReady_v1"));
            if (notify) notify();
        }
    }
#endif
    if (early) listening=messages->RegisterListener(nullptr,receive);
    return true;
}
