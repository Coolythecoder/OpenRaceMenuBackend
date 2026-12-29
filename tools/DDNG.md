# DDNG and Poser Hotkeys Plus

Use **Filename compatibility for DDNG / Poser Hotkeys Plus** in `OpenRaceMenuBackend-UI-1.3.1-public-preview-fomod.zip` on desktop. This option is unavailable for VR. Pick the entry matching your Skyrim executable. This one choice covers both filename checks. Each mod keeps its own original scripts and requirements.

## Install or upgrade

1. Use a separate test profile. Disable original RaceMenu, any earlier backend and any generated DDNG desktop override. Restore the normal winning DDNG quest script.
2. Disable mods that patch private addresses in the original RaceMenu DLL. They may recognize the filename and crash the game. If your setup needs those patches, keep Standard mode while checking with their authors.
3. Install the matching FOMOD option. Disable any standalone OpenRaceMenu UI. The 1.3.1 installer supplies the interface and all three DLLs in `Data/SKSE/Plugins`. Expect `OpenRaceMenuBackend.dll`, `OpenRaceMenu.dll` and the backend's own `skee64.dll`. There should be no `OpenRaceMenuNative.dll`. Never rename a DLL or install both bridges.
4. Launch via SKSE. Check `OpenRaceMenuBackend.log` for `OpenRaceMenuBackend filename compatibility active via skee64.dll` and `Registered the CharGen Scaleform provider`. Follow the [in-game tests](../RUNTIME_TESTS.md#123-ddng-and-poser-hotkeys-plus).

To return to Standard mode, replace the entire backend with the matching Standard choice. Verify that only `OpenRaceMenuNative.dll` remains as the bridge. Keep your existing optional masters and their load order.

## What the checks mean

Both modes register the SKSE name `skee`. Mods using only `SKSE.GetPluginVersion("skee")` can use Standard. Standalone runtime ZIPs contain Standard only.

The [DDNG quest](https://github.com/IHateMyKite/DeviousDevicesNG/blob/f521932f2c479dd0389c0ad3ee830cc5e86fa5bb/dist/scripts/source/zadBQ00.psc#L257-L264) uses a [native DLL lookup](https://github.com/IHateMyKite/DeviousDevicesNG/blob/f521932f2c479dd0389c0ad3ee830cc5e86fa5bb/src/LibFunctions.cpp#L438-L450). The optional bridge is a real SKSE plugin with the expected filename, native messages and legacy save import. DDNG still checks for Mfg Fix separately.

The English and Japanese scripts in [Poser Hotkeys Plus SSE](https://www.nexusmods.com/skyrimspecialedition/mods/17743) 2.5.1 check `MiscUtil.FileExists("Data/SKSE/Plugins/skee64.dll")` and require `NiOverride.GetScriptVersion()` of at least 6. The backend supplies version 8. Check your PapyrusUtil installation and the winning `NiOverride.pex` if the warning persists. That Poser release also looks for `version-1-5-97-0.bin`. Use a client and dependencies built for your runtime. Never copy or rename Address Library files across versions.

The old `tools/ddng_patch.py` utility remains in the source tree for previous versions. Installers from 1.2.3 onward need no script override. The filename checks passed offline. Full in-game behavior is still pending.
