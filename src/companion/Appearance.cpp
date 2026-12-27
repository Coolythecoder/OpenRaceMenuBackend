// OpenRaceMenu 1.0.1 compatibility adapter, built in place of its SKEE client.
#include "skee/Appearance.h"
#include "orm/Preview.h"

#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include <Windows.h>
#include <array>
#include <bit>

namespace openrm::skee {

struct Appearance::Impl {
    const orm::PreviewAPI* api{};

    bool connect()
    {
        if (!api) {
            const auto module = GetModuleHandleW(L"OpenRaceMenuBackend.dll");
            const auto symbol = module ? GetProcAddress(module, "ORM_GetPreviewAPI") : nullptr;
            const auto query = std::bit_cast<orm::PreviewAPI::Query>(symbol);
            const auto* provider = query ? query(orm::PreviewAPI::version) : nullptr;
            if (orm::PreviewAPI::valid(provider)) {
                api = provider;
                SKSE::log::info("OpenRaceMenuBackend preview interface v{}", orm::PreviewAPI::version);
            }
        }
        return api != nullptr;
    }
};

Appearance::Appearance() : impl(std::make_unique<Impl>()) {}
Appearance::~Appearance() = default;

void Appearance::Initialize()
{
    if (!impl->connect()) {
        SKSE::log::warn("OpenRaceMenuBackend preview interface unavailable");
    }
}

bool Appearance::Ready(std::string& error)
{
    if (impl->connect()) {
        return true;
    }
    error = "Install the matching OpenRaceMenuBackend DLL for preset previews";
    return false;
}

bool Appearance::Load(RE::Actor* actor, const std::string& path, const std::string&, std::string& error)
{
    if (!Ready(error)) {
        return false;
    }
    if (!orm::isolatedPreview(actor, RE::PlayerCharacter::GetSingleton())) {
        error = "Preview actor is not isolated";
        return false;
    }
    // PresetPipeline composites the generated tint DDS onto the snapshot.
    std::array<char, 512> reason{};
    if (!impl->api->load(actor, path.c_str(), reason.data(), static_cast<std::uint32_t>(reason.size()))) {
        error = reason[0] ? reason.data() : "Could not load preview appearance";
        return false;
    }
    return true;
}

void Appearance::Clear(RE::Actor* actor)
{
    if (impl->api && orm::isolatedPreview(actor, RE::PlayerCharacter::GetSingleton())) {
        impl->api->clear(actor);
    }
}

void Appearance::Apply(RE::Actor* actor)
{
    if (impl->api && orm::isolatedPreview(actor, RE::PlayerCharacter::GetSingleton())) {
        impl->api->apply(actor);
    }
}

}  // namespace openrm::skee
