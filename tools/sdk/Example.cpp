// SPDX-License-Identifier: GPL-3.0-or-later
// Read-only SKSE client for Skyrim SE 1.5.97. No Papyrus or backend import library.
#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include <REX/W32/KERNEL32.h>
#include <orm/ClientSKSE.h>

#include <atomic>

namespace {
using Messages = SKSE::MessagingInterface;
std::atomic<IBodyMorphInterface*> body{};  // Borrowed for the lifetime of the provider.

bool countOverlays(void* context, const orm::api::PaintEntry* entry) noexcept
{
    if (entry->kind >= 256 && entry->kind <= 259) ++*static_cast<std::uint32_t*>(context);
    return true;
}

bool supported(const SKSE::QueryInterface* skse)
{
    return skse && !skse->IsEditor() && skse->RuntimeVersion() == REL::Version{1, 5, 97, 0} &&
        skse->SKSEVersion() >= REL::Version{2, 0, 20, 0}.pack();
}

void onMessage(Messages::Message* message)
{
    if (!message) return;
    if (message->type == Messages::kPostPostLoad) {
        // All providers have had their PostLoad callback. The backend is optional.
        auto client = orm::api::connect();
        if (client) body.store(client.get<IBodyMorphInterface>());
        return;
    }
    if (message->type != Messages::kPostLoadGame || !message->data) return;
    auto* api = body.load();
    auto* tasks = SKSE::GetTaskInterface();
    if (!tasks) return;
    tasks->AddTask([api] {
        const auto* main = RE::Main::GetSingleton();
        if (!main || main->threadID != REX::W32::GetCurrentThreadId() || main->GetRuntimeData().quitGame) return;
        // Read registrations already collected in this world. An empty snapshot is valid.
        if (auto* catalog = orm::api::connect().get<orm::api::PaintCatalog>()) {
            std::uint32_t overlays{};
            if (catalog->Visit(&overlays, countOverlays)) {
                REX::W32::OutputDebugStringA(overlays ? "ORMExample: Found overlay registrations.\n" :
                                                        "ORMExample: No overlay registrations yet.\n");
            }
        }
        // Resolve the current player here. Never retain actor pointers across loads.
        if (!api) return;
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player || player->IsDeleted()) return;
        [[maybe_unused]] const bool hasMorphs = api->HasMorphs(player);
        // Inspect hasMorphs in a debugger. Do not log the player's appearance.
        REX::W32::OutputDebugStringA("ORMExample: BodyMorph query completed.\n");
    });
}
}  // namespace

SKSE_EXPORT bool SKSEPlugin_Query(const SKSE::QueryInterface* skse, SKSE::PluginInfo* info)
{
    if (!info || !supported(skse)) return false;
    info->infoVersion = SKSE::PluginInfo::kVersion;
    info->name = "ORMExample";
    info->version = REL::Version{1, 0, 0, 0}.pack();
    return true;
}

SKSE_PLUGIN_LOAD(const SKSE::LoadInterface* skse)
{
    if (!supported(skse)) return false;
    SKSE::Init(skse, false);
    const auto* messages = SKSE::GetMessagingInterface();
    return messages && messages->RegisterListener(onMessage);
}
