# OpenRaceMenuBackend native C++ SDK

Use the SDK to call the backend from another x64 SKSE plugin. Direct discovery requires **OpenRaceMenuBackend 1.2.1 or later**. It works on Skyrim SE 1.5.97 with SKSE 2.0.20 and on the modern backend. The example plugin targets 1.5.97 only. The SDK contains developer files and belongs outside Skyrim Data.

## Quick start

Add the SDK's `include` directory to your compiler search path. With CommonLibSSE-NG, include `<RE/Skyrim.h>` and `<orm/ClientSKSE.h>`. In your SKSE message listener, request the service at `kPostPostLoad` or later. The lookup uses the already loaded backend. It requires neither a Papyrus call nor an import library for OpenRaceMenuBackend.

```cpp
#include <RE/Skyrim.h>
#include <orm/ClientSKSE.h>

void readPlayerMorph(RE::TESObjectREFR* player)
{
    // Run on the game thread after a successful load, using a live actor.
    if (!player) return;
    const auto client = orm::api::connect();
    auto* morphs = client.get<IBodyMorphInterface>();
    if (!morphs) return;
    const float value = morphs->GetMorph(player, "Waist", "MyPlugin");
    // Use the value in your plugin. Zero is a valid morph value.
    (void)value;
}
```

The example in `Example.cpp` demonstrates the SKSE query and load exports, a listener and a queued read-only task. It has no hard dependency on the backend. With a debugger attached and a matching backend loaded, loading a save emits `ORMExample: BodyMorph query completed.` No actor data is logged.

## Available types

| Service | C++ type | Required version |
| --- | --- | ---: |
| BodyMorph | `IBodyMorphInterface` | 5 |
| NiTransform | `INiTransformInterface` | 3 |
| Override | `IOverrideInterface` | 2 |
| Overlay | `IOverlayInterface` | 2 |
| ItemData | `IItemDataInterface` | 3 |
| ActorUpdateManager | `IActorUpdateManager` | 2 |
| Attachment | `IAttachmentInterface` | 1 |
| FormTag | `IFormTagInterface` | 1 |
| Preset | `IPresetInterface` | 1 |
| Command | `ICommandInterface` | 0 |
| FaceMorph | `orm::interop::FaceMorphs` | 2 |
| TintMask | `orm::interop::TintMaskInterface` | 0 |
| ORM_PaintCatalog | `orm::api::PaintCatalog` | 1 |

Include `<orm/TintMaskInterface.h>` for TintMask. Only Command depends on the console slot being available. Always check every returned pointer. The names and signatures in `orm/interop/IPluginInterface.h` follow the pinned SKEE ABI. Include this copy once. Avoid combining duplicate declarations from another SDK in the same translation unit.

## Discover tattoos, overlays and makeup

**OpenRaceMenuBackend 1.2.4 or later** exposes `ORM_PaintCatalog` through the direct C++ API. Older backends return a null pointer for this service. The catalog collects registrations during normal character editor use. A snapshot immediately after loading a save may be empty. The example plugin reads the current snapshot without asking quests for new data.

```cpp
// Call on the game thread after loading a save.
bool countBodyPaints(std::uint32_t& count)
{
    auto* catalog = orm::api::connect().get<orm::api::PaintCatalog>();
    if (!catalog) return false;
    std::uint32_t rows{};
    const auto visitor = [](void* context, const orm::api::PaintEntry* entry) noexcept {
        if (entry->kind == 256) ++*static_cast<std::uint32_t*>(context);
        return true;
    };
    if (!catalog->Visit(&rows, visitor)) return false;
    count = rows;
    return true;
}
```

`Visit` enumerates a snapshot of registrations collected so far. It returns true on completion, including an empty snapshot or an early stop when the visitor returns false. Invalid arguments or a failed visit return false. The entry and both strings are borrowed only during the callback. Copy any values you need later and keep exceptions inside the visitor.

| `PaintEntry` field | Meaning |
| --- | --- |
| `kind` | 256 body, 257 hands, 258 feet, 259 face overlay. Native face tints use 0 through 14 excluding 6 (skin tone). Warpaint is 7. |
| `sourceFormID` | Form ID of the registering quest or race. Distinct sources may register the same texture. |
| `sex`, `tintIndex` | Race mask sex and tint index. Both are -1 for quest registrations. |
| `name` | Display name of the registration. |
| `textures` | Original diffuse path or pipe-separated texture channels. Preserve channel positions, including `ignore` entries. A registration can point to a missing or unavailable texture. |

For discovery before the editor opens, record `Revision()` and optionally call `Request()` on the game thread after a save has loaded, with the editor closed. Requests can be throttled. The backend sends an asynchronous SKSE mod event to bound quests. Responses can arrive at different times. Compare the positive 31-bit revision for inequality on later updates and visit again when it changes. Never block the game thread waiting for a final response. Registrations accumulate in the current world and clear on revert. Discard your cached results when changing worlds.

## Contract

- The export in `OpenRaceMenuBackend.dll` is `extern "C" IPluginInterface* ORM_GetInterface_v1(const char* name, std::uint32_t version) noexcept`. The suffix versions the lookup. The second parameter is the exact interface version, including zero. The result is a borrowed C++ object with an MSVC x64 vtable.
- Without CommonLib's REX helpers, include `<orm/Client.h>`, look up the loaded module with `GetModuleHandleW(orm::api::moduleName)`, check the handle, and pass `reinterpret_cast<orm::api::Query>(GetProcAddress(module, orm::api::entryPoint))` to the `orm::api::Client` constructor. Never load or unload a game plugin yourself.
- A true client means the export was found. A missing or disabled backend, early call, unavailable service, foreign registration or version mismatch yields no service. Do not cache discovery failure before SKSE post-load. The legacy `skee` messaging exchange is unchanged. That exchange is available on backend 1.2, which predates this direct export.
- Borrow interfaces for the process lifetime. Never free them or call `Revert()`. Use game-thread tasks for actor access. Reacquire actors after loading or reverting a game. Use your own morph key, and avoid clearing other mods' data. Do not throw through callbacks.
- Use an ABI-compatible x64 MSVC release build. FaceMorph and TintMask expose STL objects. Match the release STL layout, iterator debugging level 0 and runtime settings. Keep allocations and ownership with the originating module. Do not use unlisted private virtual methods.

## Build the SE example

Use a Visual Studio x64 developer shell with an SE-enabled CommonLibSSE-NG package, DirectXTK and spdlog available to CMake. The backend uses CommonLibSSE-NG commit `7a60f4de794095d7b0f8928d1b930a52e9a7da83` and the static release CRT. Supply the appropriate CMake package prefixes for your environment.

```powershell
cmake -S example -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --target ORMExample
```

From the backend repository the same example is built by `cmake --build --preset plugin-se --target ORMExample` after configuring the preset with testing enabled. The optional example is excluded from gameplay packages. To try it, put only your compiled `ORMExample.dll` in a test profile's `SKSE/Plugins` folder.

See LICENSE and THIRD_PARTY_NOTICES.md for redistribution and attribution. The upstream public header is included unchanged.
