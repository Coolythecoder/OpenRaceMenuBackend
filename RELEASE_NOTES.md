# OpenRaceMenuBackend 1.0.0

OpenRaceMenuBackend is an independent SKSE plugin for character creation, appearance saves and mods that use RaceMenu APIs. Use it with [OpenRaceMenu 1.0.1](https://github.com/Wuerfelhusten/open-racemenu/releases/tag/v1.0.1). Original RaceMenu is not required.

## What's included

- Character presets, head parts, custom sliders, hair colors, camera settings and Sculpt with mirrored edits and undo history.
- Body morphs, skeleton transforms, tattoos, overlays and equipment materials. The compatibility bridge supplies the BodyMorph v5 interface used by OBody NG.
- An independent SKSE co-save format and an importer for supported original SKEE records. Optional compatibility plugins provide selected RaceMenu quest and form IDs.

This release uses the gameplay code from 0.17.10. It carries forward the fixes for Sculpt persistence, editor camera recall, first-person OBody previews and tattoo restoration on reload. The backend and native bridge report 1.0.0. The OpenRaceMenu companion remains 1.0.1. The co-save format and Papyrus contracts are unchanged.

## Which file to install

| File | Use |
| --- | --- |
| `OpenRaceMenuBackend-1.0.0.zip` | Main installation. Install with a mod manager at Skyrim's Data level. |
| `OpenRaceMenuBackend-1.0.0-masters.zip` | Optional ESP and SEQ files. Use only if your save or mods require these forms or you use the node-scale quest. |
| `OpenRaceMenuBackend-1.0.0-source.zip` | Source, tests and pinned build instructions for developers. Keep it outside Data. |

**Upgrading from 0.17.10** — Replace the main backend package. Keep the existing OpenRaceMenu 1.0.1 interface and any active optional masters in their current load order. You can keep your preset files and matching save pairs. Preserve any custom INI settings before replacing the package.

## First installation

1. Use a separate profile and keep a backup of each `.ess` with its matching `.skse`. Install SKSE and Address Library matching your Skyrim runtime, plus the Microsoft x64 Visual C++ runtime.
2. Install OpenRaceMenu 1.0.1 for its interface files. Disable original RaceMenu, its DLL, scripts and any repacked RaceMenu archive. Disable older backends and standalone OpenBodyMorph providers.
3. Install the main ZIP. Let this package win the `SKSE/Plugins/OpenRaceMenu.dll` conflict. Keep the OpenRaceMenu menu files, translations and `openrm.ini` enabled. Install any required optional masters before their dependents.
4. Keep your usual meshes, morph files and texture packs. Launch through SKSE. Check `OpenRaceMenuBackend.log` for `OpenRaceMenuBackend v1-0-0-0` and `Registered the CharGen Scaleform provider`. The companion log should include `OpenRaceMenuBackend preview interface v1`.
5. Load a disposable character before using a normal save. Check the editor, existing appearance and equipment. Save in a new slot, restart and check the character again.

## Compatibility and limits

The 1.0.0 release passed an in-game launch and existing-save load on Skyrim 1.7.104 with SKSE 2.3.1. All four backend records loaded, both saved tattoo slots matched in first and third person, and OBody connected through BodyMorph v5.

In a second session, Skyrim loaded a larger save and wrote a new save pair. Offline comparison confirmed that all 125,192 body values and 1,199 appearance records were unchanged. The new co-save passed an in-memory reload. These sessions did not record an editor opening or an in-game reload of the new save.

The earlier 0.17 series tests covered presets, editor and Sculpt use, camera recall, OBody NG 5.3.0, High Poly Head, equipment, skeletons, physics and two ObiTTS tattoos. Other AE and GOG runtimes have separate verification requirements. VR and Skyrim 1.5.97 are outside this build's runtime range.

If the stock character editor opens, check that the full OpenRaceMenu 1.0.1 interface is enabled and deployed. You should have `Interface/racesex_menu.swf`, nine SWFs under `Interface/openrm/`, `Interface/openrm/openrm.ini` and ten translation files. The companion can load successfully with only the translations installed.

Mods that patch `skee64.dll` directly or require original RaceMenu assets can be incompatible. The optional masters provide a limited set of records. Custom NPC FaceGen, spell overlays, equipment dyes, suspended script calls and migration across different mod lists still have gaps in live coverage. Review the known issues before migrating a long-running save.

## Rollback and support

Disable this package, restore your previous backend, interface, masters and load order, and load the untouched pre-upgrade save pair. To return to original RaceMenu, restore the original mod set and pre-migration pair. Keep new saves separate.

For a problem report, include the game, SKSE and mod versions, the steps that reproduce the issue, and relevant excerpts from `OpenRaceMenuBackend.log`, `OpenRaceMenu.log` and `skse64.log`. Remove personal paths before sharing logs. Documentation, compatibility details and licensing notices are included under `docs/OpenRaceMenuBackend` in the main archive.
