// SKSE routes addressed messages by the metadata name, not the DLL filename.
// Keep this compatibility endpoint separate from the backend's own identity.
#include <RE/Skyrim.h>
#include "../plugin/Configuration.h"
#include <SKSE/SKSE.h>
#include <REX/W32/KERNEL32.h>

namespace {
using Message = SKSE::MessagingInterface::Message;
using Exchange = void (*)(std::uint32_t, void*, std::uint32_t, const char*) noexcept;
std::atomic<Exchange> exchange{};
bool listening{};

Exchange endpoint()
{
    if (const auto cached=exchange.load()) return cached;
    const auto backend=REX::W32::GetModuleHandleW(L"OpenRaceMenuBackend.dll");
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
        REX::W32::GetModuleHandleW(L"skee64.dll")) return;

    const auto backend = REX::W32::GetModuleHandleW(L"OpenRaceMenuBackend.dll");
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
    version.UsesAddressLibrary();
    version.UsesUpdatedStructs();
    return version;
}();

SKSE_PLUGIN_LOAD(const SKSE::LoadInterface* skse)
{
    if (!skse || skse->IsEditor() || skse->RuntimeVersion() < REL::Version{1, 6, 640, 0} ||
        skse->RuntimeVersion() >= REL::Version{1, 8, 0, 0}) return false;
    // Avoid competing for the same message address, including when this
    // DLL would be loaded before the original RaceMenu plugin.
    std::error_code ec;
    const auto dir = std::filesystem::path(REL::Module::get().filePath().data()).parent_path();
    if (REX::W32::GetModuleHandleW(L"skee64.dll") ||
        std::filesystem::exists(dir / "Data/SKSE/Plugins/skee64.dll", ec) || ec) return false;
    SKSE::Init(skse, false);
    const auto* messages = SKSE::GetMessagingInterface();
    if (!messages || !messages->RegisterListener(initialize)) return false;
    if (orm::plugin::config().earlyRegistration) listening=messages->RegisterListener(nullptr,receive);
    return true;
}
