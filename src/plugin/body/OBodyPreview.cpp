#include "Body.h"
#include "../GameQueue.h"
#include "orm/OBodyPreview.h"

#include <REX/W32/KERNEL32.h>
#include <atomic>
#include <cmath>
#include <mutex>
#include <utility>

namespace orm::plugin::body {
namespace {
using namespace orm::obody;

View view(const RE::TESCameraState* state) noexcept
{
    if (state && state->id == RE::CameraState::kFirstPerson) return View::first;
    if (state && state->id == RE::CameraState::kFree) return View::free;
    return View::other;
}

// Only the game thread touches the pin or live scene. Worker notifications
// carry no actor or scene pointers. A newer signal invalidates a sample.
struct Observer {
    std::mutex lock;
    Preview preview;
    std::uint64_t serial{};
    std::atomic<bool> active{};
    RE::NiPointer<RE::NiAVObject> pin;
    bool report{}, followup{};
    unsigned reveals{}, fades{};
};
auto& observer = *new Observer;

void wakePreview() noexcept
{
    if (isGameThread()) previewFrame();
    else try { postGame(previewFrame); } catch (...) { /* Retry on input. */ }
}

// SKSE Menu Framework 3 API, Model::EventType::kAfterRender. A blocking
// window can consume normal input frames while OBody keeps moving the camera.
enum class MenuEvent : int { afterRender = 4 };
void __stdcall afterMenu(MenuEvent event) noexcept
{
    if (event != MenuEvent::afterRender || !observer.active) return;
    static std::atomic_flag mainReported{}, workerReported{};
    const bool main = isGameThread();
    if (!(main ? mainReported : workerReported).test_and_set())
        SKSE::log::info("OBody active after-render callback on {} thread", main ? "game" : "worker");
    if (main) previewFrame();
}
}  // namespace

void installPreviewFrames() noexcept
{
    if (!REX::W32::GetModuleHandleW(L"OBody.dll")) return;
    const auto mod = REX::W32::GetModuleHandleW(L"SKSEMenuFramework.dll");
    if (!mod) return;
    using GetAPIVersion = std::uint32_t (*)();
    using GetVersion = float (*)();
    const auto apiVersion = reinterpret_cast<GetAPIVersion>(REX::W32::GetProcAddress(mod, "GetMenuFrameworkAPIVersion"));
    const auto versionFn = reinterpret_cast<GetVersion>(REX::W32::GetProcAddress(mod, "GetMenuFrameworkVersion"));
    if (apiVersion) {
        const auto api = apiVersion();
        if (api != 1) {
            SKSE::log::warn("Skipping SKSEMenuFramework after-render listener for unsupported API version {}", api);
            return;
        }
    } else if (!versionFn) {
        SKSE::log::warn("Skipping SKSEMenuFramework after-render listener: missing version export");
        return;
    } else {
        const auto version = versionFn();
        if (!std::isfinite(version) || version < 3.f || version >= 4.f) {
            SKSE::log::warn("Skipping SKSEMenuFramework after-render listener for unsupported version {}", version);
            return;
        }
    }
    using Register = std::int64_t (*)(void (__stdcall *)(MenuEvent), float);
    const auto add = reinterpret_cast<Register>(REX::W32::GetProcAddress(mod, "RegisterEventPriority"));
    // Both plugins are process-lifetime services. Never register or remove
    // a listener from inside a dispatch. Input remains the fallback.
    static const auto id = add ? add(afterMenu, 0.f) : 0;
    SKSE::log::info("OBody preview after-render listener {}", id > 0);
}

void previewCamera(const SKSE::CameraEvent& event) noexcept
{
    const auto from = view(event.oldState), to = view(event.newState);
    if (from != View::free && to != View::free && !observer.active) return;
    {
        std::scoped_lock lock(observer.lock);
        ++observer.serial;
        observer.preview.camera(from, to);
    }
    if (observer.active) wakePreview();
}

void previewSnapshot(RE::TESObjectREFR* actor) noexcept
{
    // OBody takes VisitMorphs snapshots before any hover, including on
    // target changes. Copies and other NPCs must keep their own visibility.
    const bool player = actor && actor->GetFormID() == 0x14;
    {
        std::scoped_lock lock(observer.lock);
        ++observer.serial;
        observer.preview.snapshot(player, std::chrono::steady_clock::now());
        observer.report = observer.followup = player;
        observer.active = true;
    }
    wakePreview();
}

void resetPreview() noexcept
{
    std::scoped_lock lock(observer.lock);
    ++observer.serial;
    observer.preview = {};
    observer.report = observer.followup = false;
    // A main-thread frame releases any old pin without writing to a new world.
}

void previewFrame() noexcept
{
    if (!observer.active || !isGameThread()) return;
    std::uint64_t serial;
    {
        std::scoped_lock lock(observer.lock);
        serial = observer.serial;
        if (!observer.preview.pending()) observer.active = false;
    }
    if (!observer.active) {
        observer.pin.reset();
        observer.reveals = observer.fades = 0;
        return;
    }

    const auto* main = RE::Main::GetSingleton();
    auto* camera = RE::PlayerCamera::GetSingleton();
    auto* player = RE::PlayerCharacter::GetSingleton();
    if (!main || main->GetRuntimeData().quitGame || !camera || !player) return;
    const auto& data = camera->GetRuntimeData();
    const auto* first = data.cameraStates[RE::CameraState::kFirstPerson].get();
    const bool returning = first && !data.tempReturnStates.empty() && data.tempReturnStates.back() == first;
    auto* root = player->Is3DLoaded() ? player->Get3D(false) : nullptr;
    if (root && root == player->Get3D(true)) root = nullptr;
    auto* fade = root ? root->AsFadeNode() : nullptr;
    const Frame frame{view(camera->currentState.get()), main->GetRuntimeData().freezeTime,
        !camera->GetRuntimeData2().allowAutoVanityMode, returning, root, root && root->GetAppCulled(),
        fade ? fade->GetRuntimeData().currentFade : -1.f};
    bool report, fromFirst, keep, followup;
    std::chrono::milliseconds wait{};
    Changes changes;
    {
        std::scoped_lock lock(observer.lock);
        if (serial != observer.serial) return;
        report = std::exchange(observer.report, false);
        fromFirst = observer.preview.fromFirst(frame);
        const auto now = std::chrono::steady_clock::now();
        wait = observer.preview.delay(now);
        changes = observer.preview.update(frame, now);
        keep = observer.preview.root() != nullptr;
        observer.active = observer.preview.pending();
        followup = observer.followup && keep && !report && wait >= std::chrono::milliseconds(200);
        if (followup) observer.followup = false;
        if (changes.hidden != Action::none) root->SetAppCulled(changes.hidden == Action::restore);
        if (fade && changes.fade != Action::none)
            fade->GetRuntimeData().currentFade = changes.fade == Action::reveal ? 1.f : 0.f;
    }
    if (keep) observer.pin.reset(root);
    else observer.pin.reset();
    if (report || followup) {
        const auto* process = player->GetActorRuntimeData().currentProcess;
        const auto alpha = process && process->high ? process->high->fadeAlpha : -1.f;
        SKSE::log::info("OBody player {}: free {}, from first {}, frozen {}, idle off {}, "
            "third-person root {}, hidden {}, fade {}, wait {} ms, process alpha {}",
            report ? "snapshot" : "follow-up", frame.view == View::free, fromFirst,
            frame.frozen, frame.idleDisabled, !!root, frame.hidden, frame.fade, wait.count(), alpha);
    }
    if (changes.hidden == Action::reveal && ++observer.reveals == 1)
        SKSE::log::info("OBody first-person preview: revealed the hidden player root");
    if (changes.fade == Action::reveal && ++observer.fades == 1)
        SKSE::log::info("OBody first-person preview: raised zero root fade at {} ms", wait.count());
    if (!keep && (observer.reveals || observer.fades)) {
        SKSE::log::info("OBody first-person preview ended: {} reveals, restored hidden flag {}, "
            "{} fade corrections, restored fade on exit {}", observer.reveals, changes.hidden == Action::restore,
            observer.fades, changes.fade == Action::restore);
        observer.reveals = observer.fades = 0;
    }
}
}  // namespace orm::plugin::body
