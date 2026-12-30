# OpenRaceMenuBackend 1.5.0

**Install the combined 1.5 FOMOD in Mod Organizer 2 or Vortex.** The installer includes the [OpenRaceMenu frontend fork](https://github.com/Coolythecoder/open-racemenu), backend, scripts and three matching DLLs. Disable standalone OpenRaceMenu UI packages and original RaceMenu in this profile.

## What's new in 1.5

- **Blend a preset.** Choose 1–99% strength for native face sliders, body weight, keyed body morphs and compatible Sculpt offsets. A 50% nose blend moves the selected values halfway from the current character toward the preset. At 100%, the usual eleven groups and cosmetic repair are available.
- **Compare before and after.** Store two appearances as A and B and recall either one. Undo restores the previous look. The working slots clear on closing the editor or changing race or sex. Named looks stay on disk.
- **Edit Sculpt layers.** Work on up to eight layers over the starting head. Hide a layer, change its opacity or remove it. The visible result is baked into normal Sculpt offsets when you leave Sculpt. Save a project before leaving Sculpt to keep the editable layers.
- **Save Sculpt projects.** Keep hidden layers, opacity, the active layer, masks and editable part visibility and locks. Reopen a named project on a compatible head to keep editing. Loading replaces the current Sculpt edits and resets stroke undo.
- **Reuse A/B looks.** Save the appearance stored in either slot. Choose a saved look and load it into A or B, then use Show to apply it. This keeps loading separate from applying.
- Both libraries filter by race and sex. Overwriting an existing file requires confirmation. Projects and looks use separate files, preserving the existing preset and co-save formats.
- The browser prepares only the preset you request. Moving through filenames no longer requests neighboring 3D previews. Closing the browser releases preview caches once pending work finishes.
- Head-part thumbnails load for the current page. First visits may take longer. Keep your existing cache.
- Large preview textures without a suitable mip level decode in strips. Original presets, textures, saved projects, co-saves, the public SDK and optional masters are unchanged.
- The 1.5 installer includes the matching interface, backend and bridge 1.5.0, and companion 1.0.1. [Editor checks](RUNTIME_TESTS.md#15-editor-tools), [saved projects and looks](RUNTIME_TESTS.md#15-saved-projects-and-looks) and [preview memory](RUNTIME_TESTS.md#15-preview-memory).

## Included changes from 1.4

- The packagers now require the native Vortex parser to accept every layout and return the expected file destinations before releasing an installer.
- Generate standalone thumbnails for player choices. NPC-only parts can still provide context, and attached meshes stay with their parent. Custom sliders above Skyrim's seven standard categories keep their thumbnails. Missing geometry on a player choice still reports a failure.
- Choose from eleven groups when loading a preset without changing race or sex. The original full Apply flow remains available.
- Inspect dependencies and repair missing cosmetics in memory. Unavailable makeup, tattoos and skin textures can be skipped. The editor checks the selected head and Sculpt hosts before applying.
- Undo and redo appearance checkpoints. Recover an interrupted session after reopening the editor and confirming the draft. A draft belongs to a race and sex and may be visible from another character.
- The combined installer includes the 1.4 movie and backend 1.4.0. The companion stays at 1.0.1. The existing co-save format, SDK and optional masters are unchanged. [Live test checklist](RUNTIME_TESTS.md#14-editor-tools).

## Included changes from 1.3.2

- **Preset previews.** The backend recognizes the temporary tint name sent by standalone OpenRaceMenu 1.0.1. The request applies only to a private preview actor. Previewing a preset leaves the player's appearance untouched.
- **Cosmetics.** The 3D browser uses the same missing-part checks as Apply. It can keep existing cosmetics when a unique compatible face and the required Sculpt hosts are available. Preset tattoos can appear on the preview model with player-only overlays enabled.
- **Installation checks.** If Presets displays “SKEE could not load this preset”, let the combined package supply `SKSE/Plugins/OpenRaceMenu.dll` and restart Skyrim. The [installation checker](README.md#installation-and-rollback) can identify the standalone DLL even when the version numbers match.
- **Limits.** The bundled companion schedules previews on the game thread. Standalone requests on a worker thread remain unsupported. The separate 3D model remains disabled on Skyrim 1.5.97 and VR. [In-game verification](RUNTIME_TESTS.md#preset-preview) is pending.
- **Versions.** The backend and bridge report 1.3.2. The companion remains at 1.0.1. There are no changes to the public API, co-save format or optional masters.

## Included changes from 1.3.1

- **Project Legacy.** CharGen now checks the vessel's active and base race before applying a face. While a switch is incomplete, the caller can retry. The backend validates exported face tints and refreshes eligible loose textures when a character is rebound under the same name.
- **Compatibility checks.** The [offline probe and live checklist](RUNTIME_TESTS.md#project-legacy) cover the December 24 Project Legacy scripts. In-game confirmation is pending. Install Project Legacy separately. Its two ESPs do not require the optional RaceMenu masters.
- **Optional lighting.** The separate lamp generator corrects the ReLight Mood Pack's wizard lamp base ID using the original ESP and JSON. The installer contains no Project Legacy or Mood Pack files.
- **Versions.** The backend and bridge report 1.3.1. The frontend companion remains at 1.0.1. The co-save format and optional masters are unchanged.

## 1.3 Vortex installer fix

The corrected `v1.3` source omits the XML declarations that caused Vortex Lite to stop at line 1, position 39. The original 1.3 installer and the corrected 1.3 installer differ only in the two installer XML files. Version 1.3.1 carries that fix forward alongside the Project Legacy changes.

For the earlier 1.3 release, the corrected installer is `Open-Source-RaceMenu-1.3-FOMOD-Fix.zip`. The SHA-256 of the corrected 1.3 archive is `b303fccf54f540f90afee81f8f75680d1212706ace95ea92c6f53cf1d0067632`.

## Features added in 1.3

- **One installer.** Choose Skyrim 1.5.97, 1.6.640 through 1.7.x, or experimental Skyrim VR 1.4.15. The backend and bridge report 1.3.0. The bundled companion retains version 1.0.1. The co-save format and optional desktop masters are unchanged.
- **Paint picker.** Open a slot and choose **Texture**. The menu reads the backend's native catalog, keeps existing registration labels, filters makeup by race and sex and preserves slider order. **View base skin texture** shows a detected skin path when available. Some packs can register missing images.
- **Experimental VR.** Use the [headset checklist](VR.md). Headset input, stereo rendering, character naming and persistence await live testing. The desktop camera, rotation controls, preview lamp, OBody camera switch and separate 3D preset actor are disabled. VR excludes the filename bridge, optional masters and Frost. Keep `skee64.dll` and `skeevr.dll` out of the VR profile.

### Staying on 1.2.4

> [!WARNING]
> **Do not update the OpenRaceMenu interface beyond [version 1.0.1](https://github.com/Wuerfelhusten/open-racemenu/releases/tag/v1.0.1) while using OpenRaceMenuBackend 1.2.4.**
> The OpenRaceMenu team [announced that the next interface update will block this backend](https://www.nexusmods.com/skyrimspecialedition/mods/205760?tab=posts&comment_id=182730624).
> Keep the complete 1.0.1 interface installed and save a copy of its archive in case you need to reinstall it.

The published 1.2.4 desktop installer requires that separate interface. Disable both packages before testing 1.5.

## Included changes from 1.2.4

- **Interface skins.** Choose Frost on desktop for a cool blue palette, square swatches and matching previews. The optional `Interface/openrm/skin.ini` supports custom themes. Keep the bundled interface files together. Legacy RaceMenu menu replacements need a port.
- **Character skins.** Preserve the actor's own skin when selecting normal-map settings. Support private texture-set overrides and query the live skin with `NiOverride.ORMGetSkinTextures`. Ordinary texture replacers use the game's existing file priority.
- **Add-on discovery.** Native SKSE and Papyrus clients can request tattoo, warpaint and makeup entries without opening the editor. The requesting mod must use the API. Registration does not guarantee the corresponding DDS is installed. See the [SDK](tools/sdk/README.md) and [Papyrus examples](README.md#discovering-paints-and-character-skins).

### Included changes from 1.2.3

- **DDNG and Poser Hotkeys Plus.** On desktop, choose **Filename compatibility** for your runtime. The backend installs its own `skee64.dll` bridge. Leave both mods' scripts unchanged. Disable any old DDNG override, original RaceMenu and the previous `OpenRaceMenuNative.dll`. Keep the existing requirements for each mod. Poser 2.5.1 checks for a Skyrim 1.5.97 Address Library file.
- **Other desktop setups.** Choose **Standard**. Both modes register `skee` with SKSE. Never rename DLLs or install both bridges. Disable mods that patch private offsets in original RaceMenu before using filename compatibility. Such patches can crash Skyrim. [Setup and offline evidence](tools/DDNG.md).

### Included changes from 1.2.2

- **Original SE saves.** Fixed a texture reference decoding error that could reject the entire SKEE import. Retry with a copy of the original save and its matching co-save. Check the log before saving to a new slot.
- **Race and sex changes.** The editor skips warpaint rows it already accepted in the current session. Timing logs help separate backend work and UI delivery from the game's character rebuild. The reported five-second pause still needs a live retest.

### Included changes from 1.2.1

- **For SKSE plugin authors**, the `ORM_GetInterface_v1` export supports native C++ calls on both desktop builds, including 1.5.97. The [SDK](tools/sdk/README.md) contains headers and a read-only example. Players only need the installer and normal requirements.
- **For players using custom ears or other head parts**, the backend separates extended types from Skyrim's built-in slider lists when game data loads. The reported crash still needs a test with the affected mod list.

### Included fixes from 1.2

- Add-ons that register late can recover missing categories, sliders and paints. Untranslated menu labels fall back to readable text.
- The preset browser can now apply a preset when an optional cosmetic plugin is missing, provided the primary face and all required Sculpt hosts resolve. Install missing dependencies for the intended appearance.
- Sculpt checks for separation between the eyelids and eyes before importing just one of those meshes. If it cancels the import, select the matching face and eyes together or mask the sockets.
- Emissive colors use Skyrim's allocator. The OBody preview checks the SKSE Menu Framework API before registering its optional rendering callback.

## Sculpt and preset preview

Both desktop builds include the 1.0.2 fix for invisible SMP physics meshes that could cover the face in Sculpt. Keep the hairstyle and physics mods enabled.

With Mirror enabled, Sculpt pairs points on the original head and reflects each new displacement. This improves symmetry around the nose. The two 1.2 builds passed [120 off-screen brush and Undo checks](RUNTIME_TESTS.md#12-compatibility-fixes) in total. Two vertices on the tested female High Poly Head used the fallback, so exact symmetry at those points remains unverified.

**Only the separate 3D model in the preset browser is disabled on 1.5.97.** The preset list, applying a preset to your character and the Sculpt view are still enabled. The newer runtime keeps the independent 3D model.

## What's included

- Character presets, head parts, custom sliders, hair colors, camera settings and Sculpt with mirrored edits and undo history.
- Body morphs, skeleton transforms, tattoos, overlays and equipment materials. The compatibility bridge supplies the BodyMorph v5 interface used by OBody NG.
- An independent SKSE co-save format and an importer for supported original SKEE records. Optional compatibility plugins provide selected RaceMenu quest and form IDs.

## Which file to install

Use the [combined 1.5 installer](README.md#choosing-a-download) in your mod manager. Install these prerequisites separately.

| Runtime choice | Requirements |
| --- | --- |
| Skyrim 1.6.640 through 1.7.x | Matching SKSE and Address Library. |
| Skyrim 1.5.97 only (supported) | [SKSE 2.0.20](https://skse.silverlock.org/) and the [Special Edition Address Library](https://www.nexusmods.com/skyrimspecialedition/mods/32444). |
| [Skyrim VR 1.4.15](VR.md) (experimental) | [SKSEVR 2.0.12](https://skse.silverlock.org/) and the unmodified [VR Address Library 0.328.0](https://github.com/alandtse/skyrim_vr_address_library/releases/tag/v0.328.0). |

**Optional desktop masters.** The checkbox adds `RaceMenu.esp`, `RaceMenuPlugin.esp` and both SEQ files. Use it only for a mod or save requiring these forms or for the node-scale quest. OBody NG 5.3.0 alone needs only the backend APIs.

**Upgrading.** Replace the old backend package and disable the separate UI. Keep any active desktop masters in their current load order. Leave the checkbox clear if retaining a separate masters package. Preserve your presets, matching save pairs and custom INI settings.

## First installation

1. Use a separate profile and keep a backup of each `.ess` with its matching `.skse`. Install SKSE and Address Library matching your Skyrim runtime, plus the Microsoft x64 Visual C++ runtime.
2. Disable the separate OpenRaceMenu interface and older backends. Disable original RaceMenu, its DLL, scripts, repacked archives and standalone OpenBodyMorph providers.
3. Open the 1.5 FOMOD through your mod manager. Check that the bundled interface and all three DLLs come from the same package. In MO2, check the Data tab. Load required desktop masters before their dependents.
4. Keep your usual meshes, morph files and texture packs. Launch through the matching SKSE loader. Check `OpenRaceMenuBackend.log` for `OpenRaceMenuBackend v1-4-0-0` and `Registered the CharGen Scaleform provider`. Look for `Verified and installed VR RaceSexMenu` in the VR companion log.
5. Load a disposable character before using a normal save. Check the editor, existing appearance and equipment. Save in a new slot, restart and check the character again.

## Compatibility and limits

The optimized 1.5 build passed a [desktop smoke test](RUNTIME_TESTS.md#15-desktop-smoke-test) on Skyrim 1.7.104 with SKSE 2.3.1. The [saved projects and looks checks](RUNTIME_TESTS.md#15-saved-projects-and-looks) and [memory comparison](RUNTIME_TESTS.md#15-preview-memory) are pending. The 1.4 runtime passed the [desktop smoke test and thumbnail retest](RUNTIME_TESTS.md#14-thumbnail-retest) on Skyrim 1.7.104 with SKSE 2.3.1. The retest reused 1,532 thumbnails with zero failures. A full cache rebuild, individual editor tools, 1.5.97 and VR still need live verification.

The previous 1.1 build passed editor and mirrored Sculpt checks on both Skyrim 1.5.97 and 1.7.104. In the [1.0.2 Eldergleam NG session](RUNTIME_TESTS.md#102-smp-hair-and-mod-organizer) on Skyrim 1.5.97, the tester confirmed Sculpt worked. The backend recorded 12 mirrored edits on a male Nord. The exact SMP hairstyle from the original report has only been retested off-screen.

The 1.0.0 release passed an in-game launch and existing-save load on Skyrim 1.7.104 with SKSE 2.3.1. All four backend records loaded, both saved tattoo slots matched in first and third person, and OBody connected through BodyMorph v5.

In a second session, Skyrim loaded a larger save and wrote a new save pair. Offline comparison confirmed that all 125,192 body values and 1,199 appearance records were unchanged. The new co-save passed an in-memory reload. These sessions did not record an editor opening or an in-game reload of the new save.

The earlier 0.17 series tests covered presets, editor and Sculpt use, camera recall, OBody NG 5.3.0, High Poly Head, equipment, skeletons, physics and two ObiTTS tattoos. Those results apply to the tested profile. These earlier tests did not cover VR.

If the stock character editor opens, check that the bundled 1.5 interface is enabled and deployed. You should have `Interface/racesex_menu.swf`, nine SWFs under `Interface/openrm/`, `Interface/openrm/openrm.ini` and ten translation files. The companion can load successfully with only the translations installed.

Mods that patch `skee64.dll` directly or require original RaceMenu assets can be incompatible. The optional masters provide a limited set of records. Custom NPC FaceGen, spell overlays, equipment dyes, suspended script calls and migration across different mod lists still have gaps in live coverage. Review the known issues before migrating a long-running save.

## Rollback and support

Disable this package, restore your previous backend, interface, masters and load order, and load the untouched pre-upgrade save pair. To return to original RaceMenu, restore the original mod set and pre-migration pair. Keep new saves separate.

For a problem report, include the game, SKSE and mod versions, the steps that reproduce the issue, and relevant excerpts from `OpenRaceMenuBackend.log`, `OpenRaceMenu.log` and `skse64.log`. Remove personal paths before sharing logs. Documentation, compatibility details and licensing notices are included under `docs/OpenRaceMenuBackend` in the main archive.
