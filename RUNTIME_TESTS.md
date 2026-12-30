# Runtime tests

## 1.5 desktop smoke test

**Passed on 30 December 2026.** The tester confirmed the optimized 1.5 build worked in game on Skyrim 1.7.104 with SKSE 2.3.1. Both local 1.5 builds share a version number. All three deployed DLLs and 21 interface files matched the optimized modern desktop ZIP byte for byte. The ZIP's SHA-256 is `77b5d729ca1916802df8c789e3281c995161426f4dcb0c134fd8cc1c98af59fe`.

- SKSE loaded the backend and standard bridge 1.5.0 and the companion 1.0.1. The companion reported 1,532 catalog images with source reads deferred until the first visible page.
- The editor opened at 16:28:33, registered 28 Sculpt functions and closed at 16:35:42. The backend logged two saves, each with 304 keyed body values and one appearance record.
- This session covers editor startup, exit and writing appearance data. Reload, individual tool behavior, the [16 GB memory comparison](#15-preview-memory), Skyrim 1.5.97 and VR still need separate verification.

## 1.5 preview memory

Use an isolated profile and the same save, mod list, hardware and camera for both versions. Keep the previous package for rollback. Never run both sets of files together.

1. On a 16 GB PC with at least 100 presets, record Skyrim's private bytes, working set, read and write bytes, available memory and hard faults. Sample from launch through a minute of idle gameplay. Record the Windows disk activity by process, including any paging. Separate the first visit from repeat visits.
2. In 1.5 check the companion log for "Head-part thumbnails on demand". Before browsing parts, expect no head-part image pass. Visit hair and brows, scroll quickly, switch category, then revisit an earlier page. Visible choices should load, and the image worker should stop reading files when idle. Verify both cached and new parts. Keep the old cache intact.
3. Scroll through 100 names without hovering or selecting. No neighboring actor previews should be prepared. Request a preset, cancel during preparation, select another and close. Repeat ten times. Check for increasing private bytes after idle, stale images and accumulating temporary DDS files. Confirm one explicit preview and Apply on modern desktop. On 1.5.97 and VR verify Apply with the separate model disabled.
4. Browse high-resolution paint and hair textures, including ones without mipmaps. Compare thumbnails and tint colors. Recheck saved looks, Sculpt projects and reload on a disposable save.
5. If a crash occurs, record the exact last action, game and package versions, timestamps, logs, crash report and memory trace. A busy SSD alone cannot identify the component responsible.

## 1.5 saved projects and looks

**Live checks pending.** Use a separate test profile with the entire 1.5
package. Keep your earlier installer and original save pair for rollback. Confirm
the backend and bridge report 1.5.0 and the companion reports 1.0.1. Repeat
on modern desktop, SE 1.5.97 and experimental VR where available.

1. **Create a project.** In Sculpt paint two distinct layers, hide the first,
   fade the second to 50% and add a mask. In Head parts choose History and
   layers → Sculpt layers → Save project as... and name it Test 16. Cancel
   an overwrite. Verify that saving leaves the current stack and undo intact.
2. **Save a look.** Return to Sliders, open History → Compare A / B, store
   A and choose Save A as... Change the face, store B and save B under a
   different name. Recall A. Save to a fresh game slot and restart Skyrim.
3. **Reuse the slots.** Reopen the editor and load the second look into
   B from Saved looks. Confirm nothing changes until Show B. Apply it,
   check sliders, body and tints, and undo. Reload the first look into A,
   apply it and wait for the sliders to refresh.
4. **Resume editing.** In Sculpt layers choose Open project. Cancel once,
   then load Test 16. Check there is no doubled displacement. Verify masks,
   visibility and opacity. Show the hidden layer and bring it to 100%,
   then edit it. Save the project under a new name and reopen both files.
5. **Compatibility.** Try a different head mesh. Confirm an incompatible
   project fails without changing the current head. Change race or sex
   and verify the previous files disappear from the lists. Switch back
   and confirm the files are still present. Check controller navigation,
   naming, overwrite prompts and Back.

## 1.5 editor tools

**Live checks pending.** Use a separate profile, keep the previous 1.4 package
and save pair, and install the whole 1.5 ZIP. Check the backend and bridge
report 1.5.0 and the companion reports 1.0.1. Repeat on modern Skyrim, SE
1.5.97 and experimental VR where available. The last two runtimes can apply
a preset without the separate browser model.

1. **Compare.** In Sliders open History → Compare A / B and store A. Change face and body
   values and a tint. Store B, recall A and B in turn and check the face,
   slider numbers, body and tints after each refresh. Undo and redo. Confirm
   that changing race or sex and reopening the editor each clear the slots.
2. **Blend.** Store A and select a preset with a different nose. Choose only
   Nose and 50% strength. Cancel once, then review and apply. Check the native
   sliders moved halfway and the other features stayed put. Recall A and try
   100%. Check normal part loading and repair are available again. Repeat
   with body morphs and a compatible Sculpt preset. Verify unrelated OBody
   keys and tattoos remain. Try an incompatible mesh and check the warning.
3. **Layers.** In Sculpt make a mirrored stroke. Open Head parts → History and layers → Sculpt layers,
   add a second layer and make a distinct stroke. Hide the second layer,
   show it at 50%, then return to 100%. Check the first stroke is unchanged,
   including at overlapping vertices. Try undo and redo within one layer.
   Check hidden or faded layers cannot be painted. Cancel removal once,
   then remove a scratch layer. Leave Sculpt with one layer hidden.
4. **Persistence.** Save a new preset and a new game save. Reload and compare
   the head in third person before and after opening the editor. Only visible
   edits at their final strengths should remain. A fresh Sculpt session starts
   with the saved shape as its base. Check clean exit and restart.

## 1.4 editor tools

**Modern desktop smoke test passed on 30 December 2026.** The tester confirmed
the build worked on Skyrim 1.7.104. SKSE 2.3.1 loaded the 1.4.0 backend and
standard bridge with the 1.0.1 companion. All 36 shared runtime files, three
modern DLLs and four optional master files matched the combined 1.4 ZIP.

The backend prepared an isolated preview of `Test.jslot`. Sculpt opened with
seven morphable parts and closed without any strokes. Full Apply loaded six
head parts and 33 tints, then refreshed the player model and sliders. After
the editor closed, two save callbacks each wrote 323 keyed body values and
one appearance record. The original 1.4 companion reported 19 failed head-part thumbnails.
See the [thumbnail retest](#14-thumbnail-retest).

**Remaining live checks.** This run does not establish selective loading,
cosmetic repair, history, recovery or appearance after reload. Test those
features separately. The 1.5.97 and VR results are still pending for 1.4.

Keep 1.3.2 for rollback. Install the combined 1.4 ZIP in a test profile with the
bundled UI winning. Use a disposable save and a new preset filename. Keep all
original presets and save pairs outside the test output.

1. In Sliders, press **I** for History. Change a slider, wait a second, then
   change a second slider. Undo and redo the changes, then undo and make
   a different change. The old redo branch should disappear.
2. In Presets, highlight a preset, choose **Tools → Choose parts to load**,
   load Nose and Lips only, review and confirm. Inspect the eyes, hair, body,
   tattoo opacity and Sculpt shape. Undo and redo the import. Repeat with
   just a tattoo. Check the original hairstyle, hair colour and OBody shape.
3. Check a copied preset with a missing cosmetic texture. Inspect the issue,
   enable **Repair missing cosmetics** and verify that the current slot is
   retained. Check a missing or incompatible Sculpt mesh. The affected
   selection should fail before changing the player. Check a normal full
   Apply with the original preset on the same profile.
4. Edit a colour and finish a Sculpt stroke. Close all pickers and wait a
   second. Copy the new recovery file from the profile output to an isolated
   location. Exit the editor normally. Verify that the original draft was
   retired. With Skyrim closed, place only the copy back in the disposable
   profile. Reopen the same character and check the recovery prompt,
   explicit confirmation, visual result, undo and discard behavior. No
   forced crash is needed.
5. Switch race or sex and verify a fresh history. Close the editor, save to a
   new slot, restart and check appearance. Repeat with a controller, on
   1.5.97 without a separate 3D preview, and in VR if available.

The path relative to the game's virtual Data directory is
`SKSE/Plugins/CharGen/OpenRaceMenu/Editor-<decimal race ID>-<sex>.recovery`.
MO2 may route this into Overwrite. An old draft must never apply automatically.

## 1.4 thumbnail retest

The desktop startup log listed 19 failed images across 18 records. Fourteen
NPC-only parts from Ashe and Sanguis Noxius accounted for 15 images because
one brow requested both sexes. Four attachments on Serana's Desirae hair
accounted for the rest. Three were shaderless physics meshes. The fourth
requested `desirae_hl.nif` while the installed file was named `DesiraeHL.nif`.
A separate NPC beard rendered with a missing texture. The fix leaves mod
files and model paths unchanged.

The offline replay used 2,230 head parts from the active profile. It reproduced
all 19 failures in the old catalog. The corrected catalog retained 1,532
images for 1,509 player choices. Each retained job kept its original model
list and variant. The Desirae composite rendered identically in both runs.
Only that composite was rendered for image comparison. The update does
not install missing assets or change the appearance of NPCs.

**Modern desktop retest passed on 30 December 2026.** The tester confirmed the
hotfix worked on Skyrim 1.7.104 with SKSE 2.3.1. All 43 deployed runtime and
optional master files matched the hotfix ZIP. At 11:38:43 both
`Data/textures/interface/openrm/cache/startup.log` and `OpenRaceMenu.log`
reported 1,532 images for 1,509 parts, all reused and zero failures. All
19 previous failures were absent. The cache pass took 14.5 seconds. Sculpt
opened, the editor applied `Test.jslot` twice and the backend recorded a save
after the menu closed.

This run verified an existing cache. It did not exercise a full rebuild.
For further coverage, check Desirae hair, brows, both sexes and custom sliders
with a fresh cache in a disposable profile. Repeat on 1.5.97 and VR where
available. Counts can vary with load order.

## Preset preview

Use a disposable modern desktop profile and the combined 1.3.2
ZIP. Keep the 1.3.1 package for rollback. The separate 3D model remains
disabled on 1.5.97 and VR, where selection and Apply can still be tested.

1. Let the combined ZIP supply the interface and all three DLLs. Restart
   Skyrim. Note the player's face, body and tattoos before browsing.
2. Preview a known working `.jslot` with an overlay, then switch to another
   preset and back. Check the model and tattoos with player-only overlays on.
   Cancel, save to a new slot and reload. Check that the player stayed
   unchanged and no temporary preview actor entered the co-save.
3. With test copies, try a missing optional cosmetic, a missing required
   Sculpt host and malformed JSON. The first can fall back when a unique
   compatible face remains. The other two must fail without changing the
   player. Reopen a working preset after each failure.
4. Apply the working preset deliberately and confirm the result after reload.
   Record preview and Apply results separately. If a standalone client is
   being diagnosed, check the backend log for `OpenRaceMenu preview failed`
   and whether the combined package alone reproduces it.

## Project Legacy

Use the combined **1.4 installer** in a separate profile with
Project Legacy and its own requirements installed. Keep the 1.3.1
installer for rollback. The two supplied ESPs have no RaceMenu master and
their scripts do not require the filename bridge. Select any optional bridge
or masters according to the other mods in the profile. Keep the supplied
OBody exclusion file. The Mood Pack and ReLight are optional.

1. Use a disposable save and an unused station slot. Start with a distinctive
   hairstyle, visible face paint, a partially transparent tattoo, a sculpt
   edit and a body slider. Bind the character. Confirm the vessel is visible
   in the expected race and the player is unchanged.
2. Check the backend log for a successful CharGen save and apply with flags
   15. Check ProjectLegacy.log for export or staging errors. The normal
   export writes matching `PL_SlotN.jslot` and `PL_SlotN.dds` files below
   `Data/SKSE/Plugins/CharGen/Exported` and `Data/Textures/CharGen/Exported`.
   Project Legacy stages the character under its own disk name. With a staged
   head NIF the client uses LoadExternalCharacterEx instead.
3. Change the face paint color and update the same character without restarting.
   Check the new tint, tattoo opacity, hair, head shape and body. Switch
   between two characters, leave the cell, return and reload the test save.
   Repeat with another race and sex. A repeated "CharGen race not ready"
   warning without a later successful apply needs both logs.
4. For the optional December 24 ReLight pack, install the lamp override after
   the Mood Pack so it wins the file conflict. With the shelter bedroom
   upgrade active, check the wizard lamp for warm amber light. Disable just
   the override to return to the original configuration.

### Reproducing the offline checks

Supply locally extracted files from the December 24 archives. Run from the
source root after building a plugin. Use a fresh output ZIP path.

```powershell
python -B tools/check_project_legacy.py build/plugin/scripts "path/to/Project Legacy/Scripts"
python -B tools/project_legacy_lamp.py "path/to/Project Legacy/Project Legacy.esp" "path/to/wizardlamp.json" "build/Project-Legacy-ReLight-Lamp-Fix.zip"
```

The probe checks resolved calls in all 48 scripts. The bounded Papyrus host
exercises four export choices, sixteen load and overlay cases and three
staging sequences including retry exhaustion. It uses simulated game,
JContainers and native services. The Characters test checks the file handoff,
load flags, alpha preservation and race transitions. The Graphics test
uploads two DDS images and verifies independent readback with Direct3D WARP.

The lamp generator accepts only the original ESP and JSON. In that ESP the
pack's `baseID` points to the placed reference `0x1DD167`. Its `NAME` points
to the static `aaBennyStaticWizardLamp` at `0x1D8064`. The override changes
only this ID in `SKSE/Plugins/Relight/Configs/ProjectLegacy/wizardlamp.json`.
Neither third-party archive is included in the installer or source tree.

## 1.4 combined installer

On a clean test profile disable earlier interface and backend packages. Install
`Open-Source-RaceMenu-1.4.zip` and select the matching
runtime. Confirm the backend and bridge report 1.4.0 and OpenRaceMenu reports
1.0.1. For Skyrim VR follow the [isolated headset checklist](VR.md). For the
bundled frontend on each runtime, open a body slot's texture list and
check entries from multiple packs. Preview a multichannel tattoo, cancel it
and inspect the original material. Apply it again and reload a new save.
Check **View base skin texture** with an attached skin, then switch race or
sex and reopen a makeup picker. Confirm slider order, the original labels
and absence of stale entries. Compare with the original UI's ordinary
registrations. Do not infer a pass from the offline controller tests.

Use a separate mod-manager profile and a disposable copy of a save. Do not overwrite a personal save or preset. Use a separate output mod for exported FaceGen. Keep a complete pre-test save and co-save together.

## 1.2.4 paints and reskins

**Offline evidence.** The bounded Papyrus host replayed eight separate add-on scripts from two local configurations, including loose and archived scripts. The ordinary menu and closed-menu requests returned the same 1,302 registrations (326 body, 110 hand, 92 feet, 176 face, 598 warpaint). The native catalog ingested all 1,302. These are combined sample counts. They do not establish that every path has a DDS. For example, 25 Community Overlays 1 face paths were missing from that pack even though the corresponding warpaint paths were present.

The skin settings fixture uses the adapted companion reader. It checks precedence, malformed input, removal and separate preset writes. Presentation-only edits were tested against the pinned OpenRaceMenu movie set. The panel color transform IDs resolved in the six checked Address Libraries. The Materials tests cover texture slot selection and fallback. These tests do not render the in-game result.

**In-game checks pending on both builds**

1. Use the [installer checklist](#repeating-the-installer-checks-on-124) on a disposable profile. With Frost selected, check the navigation, title, bottom bar, dialog, swatches and thumbnail colors. Change a preset preference, close and reopen the editor. Disable Frost, restart and check that the original theme and saved preference remain.
2. Enable two or more tattoo packs including their quest dependencies. With the editor closed, call `ORMRequestPaints` from a client, sample revisions and page through the results. Verify multiple quest IDs, masks for the correct race and sex, and no actor change. Open the editor during a request, switch sex and reopen. Confirm sliders and the same paint selections still respond.
3. With a matching character texture pack, check head, hands, body and feet, first and third person where applicable. Compare `ORMGetSkinTextures` with the winning textures. Test NPC-specific skins and an alternate texture set that uses different normal maps. Check lighting, overlays and seams after changing clothes and reloading. Confirm the API returns empty on an unavailable surface.
4. Repeat the [DDNG and Poser checks](#123-ddng-and-poser-hotkeys-plus) with the filename bridge, then verify the Standard option separately.

## 1.2.3 DDNG and Poser Hotkeys Plus

**Offline evidence.** The bounded Papyrus host ran the original [DDNG nightly](https://github.com/IHateMyKite/DeviousDevicesNG/releases/tag/nightly-20261012) `CheckNativePlugins`. With the compatibility bridge resident, Windows `LoadLibraryA("skee64.dll")` returned the same module and `FreeLibrary` released the probe reference. Both runtime builds passed with Mfg Fix simulated present and absent. The Standard layout reproduced the missing-provider warning. These tests do not initialize SKSE inside Skyrim.

The English and Japanese quests from Poser Hotkeys Plus SSE 2.5.1 (SKSE 2.0.17) checked the exact DLL path and accepted the packaged NiOverride script version 8. Version 5 failed and 6 passed. The test host exercised 12 apply/reset cases per language and bridge with simulated game, JContainers and node services. The quest's separate 1.5.97 Address Library probe failed when that file was absent. No third-party scripts are bundled. The repeatable DDNGProbe test compiles independent checks, and the loader and client tests exercise the built DLLs.

**In-game checks pending**

1. Run the [installer checks](#repeating-the-installer-checks-on-124). Choose Filename compatibility for your runtime. Keep original RaceMenu, private DLL patches, the Standard bridge and any old DDNG override disabled.
2. Confirm `OpenRaceMenuBackend filename compatibility active via skee64.dll` and `Registered the CharGen Scaleform provider` in the backend log. Check the SKSE log for one `skee` plugin.
3. Start with unmodified DDNG and its requirements. Check for a missing-DLL warning, equip a pair of heels with an offset, remove them and verify the feet return to their original height. Repeat after save and reload.
4. With the matching Poser build and dependencies, check the MCM for NiOverride, apply a pose, change position, rotation and scale, then clear the pose and reset all three. Verify the actor returns to the original transform. Use 1.5.97 for the tested 2.5.1 script.
5. On a separate Standard profile confirm OBody, tattoos, Sculpt and existing-save import still work. Capture the runtime, mod versions, exact warnings and SKSE and backend logs on failure.

## 1.2.2 save import and editor rebuilds

**Offline checks.** The 1.2.1 log from Skyrim 1.5.97 recorded zero of 52,612 SKEE records imported. The last record was `4F565256 v2` (OVRV). The old reader reported a truncated record on a synthetic stream with the same count and a version 2 texture ID. The corrected reader imported all 52,612 synthetic records. The original co-save was unavailable. MenuInterop exercised the pinned OpenRaceMenu 1.0.1 scripts with 128 retained paints and one addition. Filtering reduced existing path reads from 16,512 to 128 while preserving all 129 choices and one initial hair request. These counts do not measure gameplay latency.

The [DDNG nightly](https://github.com/IHateMyKite/DeviousDevicesNG/releases/tag/nightly-20261012) quest and its generated desktop override each passed 16 combinations of simulated DLL presence in the bounded Papyrus test host. This covers startup messages only. The automated DDNGProbe test builds an independent fixture with Caprica.

**In-game checks pending on both builds**

1. Follow the [installer checks](#repeating-the-installer-checks-on-124) and confirm the installed backend version. Keep the original mod list and a backup of the matching pre-migration save pair. Use a disposable profile.
2. Load a copy of the original RaceMenu save. Check `SKEE co-save` for imported, unresolved, skipped and rejected counts. If the import fails, preserve the exact log and stop before saving. Otherwise verify textures, opacity, body shape and equipment before opening the editor. Save in a new slot, restart and compare again.
3. Time a sex change from input until the editor responds. Repeat in both directions and after reopening. Check hair color, paints, tint slots and sliders each time. Compare `Editor ChangeSex`, `Editor RSM_Reinitialized` and `Editor RSM_AddWarpaints` lines. A rebuild can legitimately send zero paint rows. The first publication in a new movie must send the available catalog again.
4. With DDNG, verify heel offsets and their removal before and after enabling the legacy 1.2.2 generated override. Check that only the missing-provider warning changes. With Poser Hotkeys Plus, record the version and exact warning. Apply a pose, adjust actor position, clear the pose and verify position restoration. Keep the SKSE log and the read-only probe output if available.

## 1.2.1 direct API and custom head parts

**Offline evidence.** The example plugin passed the 1.5.97 loader checks. On both runtime builds, a separate client executable found the production export in a test DLL, received nothing before service publication and used six providers afterwards. It wrote, read and cleared a test body morph and round-tripped a custom face value using simulated actors. The real game DLL was checked before initialization only. The example and test DLL are excluded from the player installer.

**Crash investigation.** The [player's report](https://pastebin.com/4j8UypME) used Skyrim 1.7.104. All three plugin hashes match the archived modern 1.1 build. The player had loaded, the editor was open, and the fault was in function 52409, identified as LoadSliders in the [reference hooks](https://github.com/expired6978/SKSE64Plugins/blob/cf9f41119c9c9759072d1521f80b063c96c496d9/skee64/SKEEHooks.h). The report names `00_GoamNoEars` from `GoamElvenEarsRedone.esp`. It does not show the winning head-part type or playable flag. The [reference implementation](https://github.com/expired6978/SKSE64Plugins/blob/cf9f41119c9c9759072d1521f80b063c96c496d9/skee64/SKEEHooks.cpp#L545-L585) excludes extended types from vanilla lists. The new protection covers that failure mode. The actual ear mod, patches and save were unavailable for reproduction.

**In-game checks pending**

1. Use a disposable profile and a copy of the original paired save and co-save. Keep the ear mod, its patches and the overlays enabled. Start with the [installer checks](#repeating-the-installer-checks-on-122).
2. On 1.5.97 with SKSE 2.0.20, build the [read-only example](tools/sdk/Example.cpp). Verify the debugger completion message after loading. Confirm OBody continues to receive its normal SKSE exchange independently.
3. On the affected 1.7.104 profile, check the winning HDPT record's PNAM type and DATA playable flag. Look for `Head part guard` and the part name in the backend log. Confirm overlays before opening the editor. Then open, close and reopen the editor. Check the custom ear choice, its empty-model reset and the original seven categories. Save only to a fresh slot and reload.
4. If the crash recurs, compare a fresh character with the same plugins. Keep the new crash log and backend log. Do not remove required masters from the old save to test.

## 1.2 compatibility fixes

**Offline results.** A simulated late menu registration with real compiled add-on scripts reproduced missing rows on 1.1. With the new scripts, normal and late startup delivered identical rows for two paint packs (144 and 343), HIMBO (126 sliders) and two CBBE variants (138 and 160). These tests simulate the game services. They cannot establish what caused the individual player reports.

All 86 local Eldergleam presets parsed. Of those, 28 named eye plugins absent from the active profile. Tests cover preserving current cosmetics, rejecting a missing primary face and rejecting unresolved Sculpt dependencies. Six local NPC heads imported without a matching preset in an off-screen geometry test. Selecting the paired face and eyes reproduced every imported vertex. Five face-only imports would have split the eyelid contacts and were rejected. One aligned face-only import remained available.

Both 1.2 Release builds also repeated the [off-screen Sculpt checks](#off-screen-results) on 28 December 2026. All 120 strokes changed the rendered image and Undo restored all vertices and pixels. The female High Poly Head still used the fallback for 16 vertex changes per build. This brush test is separate from the NIF import checks.

**In-game checks pending for 1.2.** Use a disposable character on both runtime families and install the updated scripts with the DLLs.

1. Open the editor immediately after loading a save. Check a translated and an untranslated slider, the expected body slider and paint counts, then change sex or race and reopen. Check for missing or duplicate rows.
2. Select a preset with a missing cosmetic dependency and a valid face. Check the dependency list, the retained part and the remaining preset changes. A missing primary face or required Sculpt host must stop the load before the character changes.
3. Import a compatible NIF without a matching preset. Check the face and eyes together, then Undo. Try a face-only import with visibly displaced sockets. Expect a warning and no edits. Repeat with the affected contacts masked.
4. Apply and remove an emissive overlay, change outfits and reload a fresh save. Check OBody preview with and without a supported SKSE Menu Framework. Unsupported versions should use input updates only.

## 1.1 installer

**Offline installation checks passed.** The FOMOD XML passed the version 5 schema bundled with Vortex. In temporary Data folders, each runtime matched all 43 standalone files. With the compatibility option selected, each matched all 49 files. The installation checker rejected mixed DLLs in all four cases. These checks simulate the file choices without running either manager's installation wizard.

Both 1.1.0 Release builds passed the off-screen Sculpt retest on 27 December 2026. Across the five [head meshes](#off-screen-results), all 120 strokes changed the preview and Undo restored every vertex and pixel. The female High Poly Head still used the fallback for 16 vertex changes per build. The KS Hairdos SMP comparison went from 517,387 differing pixels to zero on each build. Both renderers also passed 512 create, draw and release cycles each.

**In-game checks on 27 December 2026.** On 1.5.97 in Eldergleam NG, all three bundled DLLs loaded, Sculpt accepted three mirrored actions and a restart restored all 275 saved offsets. All 275 live vertices matched when loading closed. Ten seconds later 206 matched exactly, 69 differed and none had reverted to neutral. The tester confirmed the appearance. On 1.7.104 in Vortex the tester confirmed the editor worked and the log recorded four mirrored actions. Vortex supplied the upstream interface companion alongside the 1.1 backend and bridge. That session did not test the bundled modern companion.

### Repeating the installer checks on 1.2.4

Use fresh test profiles to avoid carrying over files from another choice.

1. Install the OpenRaceMenu 1.0.1 interface, then open `OpenRaceMenuBackend-1.2.4-fomod.zip`. Select the version of `SkyrimSE.exe` the profile launches. Verify that only one of the four choices can be selected.
2. Leave both optional selections unchecked. Confirm all three DLLs in `SKSE/Plugins` come from the selected backend build. Check that the installer supplied no ESP or SEQ files.
3. Repeat with the compatibility masters enabled. Confirm that both `RaceMenu.esp` and `RaceMenuPlugin.esp` appear with their matching files in `SEQ`. Use `tools/check_install.py` with `--package` pointing to the FOMOD. Verify each runtime with both Standard and Filename compatibility. Only the selected bridge should be present. For each combination, test Frost both off and on. Frost adds only `Interface/openrm/skin.ini`.
4. Start via SKSE, confirm `OpenRaceMenuBackend v1-2-4-0` in the backend log and run the [live checklist](#live-test-checklist). Record which installer, runtime and master selection were used.

## 1.0.2 SMP hair and Mod Organizer

**Eldergleam NG passed the 1.0.2 Sculpt retest on 27 December 2026.** The tester confirmed it worked on Skyrim 1.5.97 with SKSE 2.0.20. SKSE loaded all three DLLs. Sculpt opened with seven morphable parts including `MaleHeadNord` and `HairMaleNord01`. The backend recorded 12 mirrored geometry actions and no rejected updates. This character used different hair from the original report.

With 1.0.1 the original KS Hairdos SMP setup logged 10 parts including a 4-vertex VirtualGround, 341-vertex VirtualHead and 10,136-vertex VirtualHairCollision_2. They had no NIF shader. The off-screen reproduction differed from a clean head and hairline by 517,387 pixels. With the filter, the difference was zero. The test uses a software renderer and local NIF geometry. The exact SMP setup still needs an in-game retest.

To repeat the geometry check, pipe the female high-poly head NIF to `SculptViewTests.exe --smp-stream` and pass the ground, virtual head, body collision and AnnaHL NIF paths as four arguments. The unfiltered comparison must change pixels. The filtered scene must match the head with the normal hairline retained.

To retest the original KS hairstyle, verify all three plugins load in `skse64.log`. In MO2 the winning provider of all three DLLs should be the matching backend package. Open Sculpt. Check that the face and eyes are visible without the pale plane, rotate the model and try a mirrored stroke and Undo. Look for three `omitted shaderless physics helper` entries and seven retained parts with that exact setup. Verify hair physics after leaving the editor.

## 1.0.1 mirrored Sculpt and Skyrim 1.5.97

**Full in-game symmetry checks pending on both builds.** Offline nose tests exercise Inflate, Deflate, Move and Smooth from both sides and at the center on asymmetric triangulation. They compare reflected changes in position, including existing edits, masks, seams, undo and save offsets. The installed Address Libraries resolved 31 of 31 selected IDs on 1.5.97 and 39 of 39 on each of 1.6.640, 1.6.659, 1.6.1170, 1.6.1179 and 1.7.104. Lookup checks cannot establish game behavior or native calling conventions.

### Off-screen results

On 27 December 2026, both Release builds passed 60 strokes each in a 1024 × 1024 Direct3D 11 WARP viewport. Each input received Inflate, Deflate, Smooth and Move at three positions across the tip of the nose. Each stroke changed the rendered image with the brush outline hidden. Undo restored every original vertex and pixel. The largest component difference between reflected paired movements was below 0.000001 head units.

| Head input | Strokes per build | Paired vertex changes | Center changes | Fallback changes |
| --- | ---: | ---: | ---: | ---: |
| Installed loose female head | 12 | 456 | 84 | 0 |
| Stock female | 12 | 456 | 84 | 0 |
| Stock male | 12 | 440 | 80 | 0 |
| High Poly Head female | 12 | 2,076 | 164 | 16 |
| High Poly Head male | 12 | 2,160 | 152 | 0 |

Counts are per build and include repeated changes to the same welded points. Two vertices beside the female high-poly nostrils accounted for all 16 fallback changes. Their nearest candidates already belonged to other pairs. These points still use the reflected brush ray. The paired error bound excludes them.

To repeat, pipe one uncompressed human head NIF as binary stdin to `SculptViewTests.exe --mirror-stream` in either build folder. The test reads only the mesh and uses the same CPU brush logic and renderer as the viewport. It cannot validate SKSE startup, native game calls, the in-game camera or save restoration.

### Live test checklist

1. Install one [runtime package](RELEASE_NOTES.md#which-file-to-install) on a separate profile. Check the version of SkyrimSE.exe. On 1.5.97 use SKSE 2.0.20 and the Special Edition Address Library. Check that SKSE loads all three DLLs, that the backend registers CharGen and that a new game reaches the editor.
2. Select a preset without overwriting it. Check that the preset applies to the player. On 1.5.97 expect the separate preset image to be unavailable and the log to say `3D preset preview disabled for Skyrim 1.5.97`. On newer builds check that the model renders. Confirm that Sculpt opens with the head visible on both packages.
3. Face the camera straight ahead and enable Mirror. Use a small Inflate stroke beside the right nostril. Inspect both sides from the front and below. Undo, repeat from the left, then try Deflate, Smooth and Move across the bridge. The new changes should match across the face. A horizontal stroke should leave center points in place horizontally. Repeat on a high-poly head if installed.
4. Turn Mirror off and edit one cheek. Re-enable Mirror and verify a new mirrored stroke preserves the previous difference. Mask one side with Mirror off and verify a mirrored edit respects the mask. Check Undo and Redo. Save in a new slot, exit, restart, reload and compare the head before reopening Sculpt.
5. Check the camera, OBody and any hard-master dependents installed for that runtime. Record the runtime, SKSE version, mesh, brush, result and any load or exit errors. Do not reuse a newer game's save as the initial 1.5.97 test.

## 1.0.0 release check

**Launch and existing-save load passed on 27 December 2026.** The tester confirmed the game worked. All 18 runtime files and four optional master files matched the release archives. SKSE 2.3.1 on Skyrim 1.7.104 loaded OpenRaceMenuBackend 1.0.0, the native bridge 1.0.0 and the OpenRaceMenu companion 1.0.1. CharGen registered, the preview interface connected and OBody reported BodyMorph v5. Both compatibility quests ran.

At 12:58:05 the backend imported all four records from Save 3 with 293 body values and one appearance record. Nothing was skipped, rejected or unresolved. All four checks matched both saved paint slots in both views, from 20 ms to about 65 seconds after the loading menu closed. Four player GPU updates succeeded. The companion logged 19 failed head-part thumbnails out of 2,118. A game-thread queue pass took 370 ms after a 68.4-second wait. The tester reported successful gameplay.

**Editor and fresh-save coverage.** This session had no logged editor opening or new save. Save 3 predates the launch. Vortex deployed the ten translations from OpenRaceMenu 1.0.1. The ten editor movies and `openrm.ini` were missing from staging and Data. The 138 Data archives contained only the stock `racesex_menu.swf` for those paths. See the [earlier interface diagnosis](#0170-new-game-with-missing-interface-files).

**Version and deployment evidence.** Vortex recorded a successful 1.0.1 installation on 24 December 2026 at 13:16:11 UTC, reusing a folder named for 1.0.0. The staged DLL and all ten translations matched the 1.0.1 download byte for byte. All eleven differed from 1.0.0. At 13:17:17 UTC Vortex flagged eleven external deletions. The paths exactly match the missing interface files. The log does not identify what removed them. These deletions predate the local UI copy used on 26 December.

### 1.0.0 after reinstalling the official interface

**Save 64 to Save 65 passed the data comparison.** Vortex installed the official 1.0.1 archive on 27 December at 13:08:01 UTC. All ten SWFs and `openrm.ini` then matched the official archive in staging and Data. All 18 backend files and four master files matched the release. The backend supplied the companion DLL.

At 13:08:05 Vortex reported ten external deletions matching the ten translation files now missing in staging and Data. The log leaves the cause open. The 11 editor files are present. This profile uses English. OpenRaceMenu 1.0.1's `Widgets.tr` keeps the English label when a lookup fails. All 257 English translation values match those labels. A complete localization check still requires the missing files.

The 13:29 session imported all 1,203 backend records from Save 64. OBody received BodyMorph v5 and reported three clothed preset applications. At 13:36:45 Skyrim wrote Save 65 and its co-save. Read-only comparison found all 125,192 keyed body values and 1,199 appearance subjects identical, including the player. Save 65 passed an in-memory save, reload and second save of all 1,203 records.

The tester reported completing the test. The latest logs show no editor opening or subsequent in-game load of Save 65. The earlier editor and Sculpt results remain recorded below.

### Reproducing the release check

For the release check, install the [main package](RELEASE_NOTES.md#first-installation) with the existing OpenRaceMenu 1.0.1 interface on a separate profile. Preserve the load order of any required masters.

1. Start through SKSE. Check the fresh logs for `OpenRaceMenuBackend v1-0-0-0`, `Registered the CharGen Scaleform provider` and the companion's `OpenRaceMenuBackend preview interface v1`. Check for duplicate providers or failed DLL loads.
2. Load a disposable copy of a known character. Compare the head, tattoos and equipment before opening the editor. Open and close the editor without editing the character.
3. Save to a new slot, exit, restart and reload. Confirm the same appearance. Record the versions and outcome. Repeat individual 0.17 checks only if a regression appears.

## Current profile checklist

The tester confirmed that presets, the editor and Sculpt were already covered. The earlier sessions include [preset application](#0170-new-game-after-deployment), [editor reopening and Sculpt persistence](#0173-results-on-two-saves) and [Sculpt history](#sculpt-history-when-switching-tabs). The [camera](#0177-test-build), [OBody outfit and preview](#0179-obody-preview-after-removing-an-outfit) and [tattoo reload](#01710-player-tattoos-after-reload) checks also passed. Keep those results. The longer [acceptance sequence](#manual-acceptance-sequence) covers additional clients, assets and runtimes.

**Current profile complete.** No routine gameplay checks remain for this tester. The results span multiple builds.

### OBody and High Poly Head

On 27 December 2026 the tester reported that both mods work in regular gameplay on this profile. The active plugin list and the SKSE save mapping included `OBody.esp`, `High Poly Head.esm` and `High Poly Head Vampire Fix.esp`. In the 0.17.10 session the backend provided native interfaces to OBody at 11:34:48.099. OBody NG 5.3.0 reported BodyMorph v5 one millisecond later. The earlier [OBody preview and outfit checks](#0179-obody-preview-after-removing-an-outfit) also passed.

The High Poly Head result comes from the tester's visual confirmation. The plugin mapping alone cannot identify the active head mesh or establish custom head import and NPC FaceGen behavior. None of these three installed plugins declares a RaceMenu ESP master. OBody's runtime API requirement is covered separately from tests of plugins that list those masters.

### Normal save on 0.17.9

On 27 December 2026 the tester confirmed that physics, skeletons and equipment worked during regular play on their normal save with 0.17.9. This covers the combined setup. Individual physics plugins, special skeleton extensions and specific weapon placements have separate compatibility checks. The [0.17.10 tattoo result](#01710-player-tattoos-after-reload) came from a different test character.

## 0.17.10 player tattoos after reload

**0.17.9 failed after reload on 27 December 2026.** On a new test character, both ObiTTS patterns were visible after leaving the editor and stayed visible until the tester reloaded Save 2. All 36 deployment checks matched. The active Data folder contained both DDS files in `textures\actors\character\overlays\ObiBody`.

Save 1 and Save 2 had identical player appearance records with overlay membership enabled, black tint and the following assignments. Neither record had Sculpt offsets or custom face sliders.

| Slot | Texture | Opacity |
| --- | --- | ---: |
| Body [Ovl0] | Tattoo1.dds | 105/255 |
| Hands [Ovl0] | TattooHand4.dds | 108/255 |

At 11:07:47.227 the backend imported all four Save 2 records and omitted zero override properties. Loading closed at 11:07:48.157. The game thread resumed queued work at 11:08:00.578 after 27 worker deferrals. That pass ran three of 152 tasks. The visible actor scan and restored actor batch followed. The log had no measurement of the paint actually attached to the player. The delay is a plausible cause. It cannot establish whether an overlay was also reset later.

**0.17.10 passed on 27 December 2026.** The tester confirmed all steps below. Both tattoos returned on Save 2, survived the outfit and view changes, and remained visible after restarting Skyrim and loading Save 3. The available log covers the fresh launch and Save 3. SKSE identified that slot, and Skyrim 1.7.104 loaded OpenRaceMenu 1.0.1 with backend 0.17.10. All 36 installation checks matched.

The backend imported all four records with no omitted override properties. At 11:35:51.342, 280 ms after the loading menu close event, both slots matched in both views. The three later checks at 11:35:56.287, 11:35:57.754 and 11:35:59.279 required no further writes. The final two checks followed the player attachment refresh. No editor opening was logged during this reload.

Save 3 kept overlay membership, both texture paths, both opacities and all color and glow values from Save 2. The only new appearance entries were two empty transform keys. All 46 OBody values stayed the same. Five OClothe values changed and XPMSE added 30 zero values.

### Reproducing the tattoo reload

Keep the same 1.0.1 interface, tattoo pack and optional masters. Use the 0.17.10 main backend package and launch through SKSE.

1. Load the affected test character's **Save 2** with its matching co-save. Before opening any menus, inspect both marks in third person on exposed skin. Check the hand pattern in first person with hands visible. Do not reapply the preset.
2. Change views, then equip and remove the outfit or gloves. Check that the original marks return on exposed skin with the same opacity and no extra copies.
3. If both are correct, save to a **new test slot**, restart and reload it. Keep the original pair intact. If anything fails, note the affected view and whether the marks ever appeared.

The backend log should start with `OpenRaceMenuBackend v0-17-10-0`. Look for `Player paint load queued: 2 textured slots` and `Player paint check`. For exposed third-person skin expect two matches. A first-person model with only hands can match one of two requests. `deferred true` means a later game task is needed. `updated true` means the backend wrote a material during this pass. For animated, effect or client-managed slots a match checks attachment and requested values only. All results still require visual confirmation.

## Painted preset round trip

**Optional regression procedure.** The usual preset and editor checks are complete on this profile. Use this particular combination only if investigating a preset or tattoo regression. Save 3 already has both marks.

1. Load Save 3 and open the editor. Confirm both marks are still present. Save a new **JSON preset** under an unused name such as `PaintCheck.jslot`. Leave `Test.jslot` untouched. The legacy binary `.slot` format omits overlays.
2. Change just the hand pattern and hair color. Preview the new preset and cancel. The player should keep both changes.
3. Apply the new preset. Check that the original hair color, hand pattern and opacity return and the body mark stays the same. Close and reopen the editor without reloading the game. Check that both marks and the original hair color remain.

Release and Debug each replayed the two test saves through an in-memory JSON preset with a changed hand pattern and hair color. The frontend reader accepted the hair color and the backend recovered both original paint assignments. The replay used detached data and did not exercise the actual browser or the live character.

## 0.17.9 OBody preview after removing an outfit

**Passed on 27 December 2026.** The tester confirmed that the outfit removal fix worked and the OBody test passed on 0.17.9. Skyrim 1.7.104 loaded all 1,120 records from Save 57. All 36 installation files matched. OBody NG 5.3.0 received BodyMorph v5, and the after-render listener ran on the game thread.

All five first-person previews started with the player model hidden. Each cleared the hidden flag once. At every follow-up the model was visible with root fade and process alpha both at 1.

| Local opening time | Initial fade | Fade corrections | Follow-up delay | Observation |
| --- | ---: | ---: | ---: | --- |
| 05:21:24 | 1 | 0 | 322 ms | Opened before re-equipping the outfit |
| 05:21:47 | 1 | 0 | 213 ms | Reopened without changing the preset |
| 05:23:11 | 1 | 1 | 213 ms | After the clothing refit, fade dropped to zero 103 ms after opening. The backend corrected it. |
| 05:23:22 | 0 | 2 | 204 ms | Corrected on entry and once more during preview |
| 05:23:55 | 0 | 1 | 380 ms | Switched from the player to Serana in the same window |

The log confirms a player-to-NPC switch. It ends on Serana, so a reverse switch in that window is unverified. The delayed fade was reproduced in this session. The 0.17.8 first opening has no later sample to compare.

**Save comparison.** Re-equipping restored the player's 23 OClothe entries, including five zero values. All 419 previous player values stayed unchanged, including 195 OBody values. Save 58 matched all 442 player values and the player appearance record from the earlier equipped Save 56. Serana's 63 OBody and 23 OClothe values also matched. She gained 73 empty morph names.

Three dynamic actors present in Save 57 were absent from Save 58, accounting for 261 fewer keyed entries and three fewer appearance records. The logs do not establish why those actors left the save. All 113,808 keyed values shared between the saves matched. Release and Debug each replayed both body records byte for byte and read all 1,117 backend records from Save 58 offline. This session ended after writing Save 58.

### Reproducing the outfit check

Keep OBody NG 5.3.0 and the existing interface. Use a disposable copy of the affected save. No preset application or new save is needed.

1. In first person, remove the outfit in the inventory and close the inventory. Open OBody with the crosshair away from NPCs. Check that the whole player is visible immediately and stays visible for several seconds as you orbit.
2. Close OBody without choosing a preset. Reopen it from first person and repeat the check. Close again and confirm normal gameplay visibility in both views.
3. Re-equip the outfit and compare the preview. Switch to an NPC and back within OBody. Check that only the intended actor is shown and that the original outfit and body remain intact after canceling.

Look for `OpenRaceMenuBackend v0-17-9-0`, `OBody preview after-render listener`, `OBody player snapshot` and `OBody player follow-up` in the backend log. The follow-up samples the model after at least 200 ms. Fade values are sampled before correction. A reported fade of −1 means the measurement was unavailable. A zero correction count can be normal if the model was already visible.

### Outfit removal on 0.17.8

After a fresh launch on 27 December 2026, Save 56 loaded all 1,120 records. OBody removed the player's clothing adjustment, reapplied it and removed it again at 04:28:07.633. The backend reported ten supported meshes, seven GPU updates and zero failures at 04:28:07.722. The tester saw the whole player disappear in both first-person previews, including the head and hands.

| Opening | Hidden flag | Initial root fade | Hidden flag cleared | Visual result |
| --- | --- | ---: | --- | --- |
| 04:28:14.792 | Set | 1 | Yes | Invisible |
| 04:28:20.756 | Set | 0 | Yes | Invisible |

The first opening had no later fade sample. The second establishes that clearing the hidden flag alone can leave a fully faded model. The exact cause of the first failure remains open.

Comparing Saves 56 and 57 found 114,069 matching keyed values. Only the 23 player OClothe entries were removed. All 195 player OBody values and all 63 Serana OBody values matched. The player appearance record changed only in the third-person XPMSE weapon and shield scales. Both Release and Debug replayed both body records byte for byte.

## 0.17.8 OBody preview from first person

**Passed in Skyrim on 27 December 2026.** The tester confirmed the first-person OBody preview and the camera test. The installation check matched 36 files with no warnings or errors. The session ran 0.17.8 on Skyrim 1.7.104. OBody NG 5.3.0 connected to BodyMorph v5.

The backend found the player's third-person model hidden in all five player previews. Each snapshot showed a fade of 1 and a wait of 0 ms. The backend revealed the model once per opening. Four openings preceded the save and one followed the reload. Each exit reported no extra write to the hidden flag. The session logged no character editor opening, so it gives no separate measurements of editor wheel zoom, numeric entry timing or Reset.

| Local time | Observation |
| --- | --- |
| 04:02:41 to 04:03:55 | Four player previews, two selections of `3BA Gorda` and two exits without choosing a preset |
| 04:03:58 to 04:04:22 | Serana previewed with and without a copy. OBody applied `00Heryx` and deleted the copy before saving. |
| 04:04:23 and 04:04:58 | Save 56 wrote and reloaded 114,092 keyed values and 1,116 appearance records. All 1,120 co-save records loaded. |
| 04:11:49 and 04:12:07 | The player and Serana each reopened in separate previews. Neither NPC preview triggered a player reveal. |

The [save comparison](#obody-player-and-npc-presets) confirms separate player and NPC changes. The later [0.17.9 check](#0179-obody-preview-after-removing-an-outfit) covered an outfit swap and changing targets in the same OBody window.

### Reproducing the first-person check

Check for `OpenRaceMenuBackend v0-17-8-0` in the log. Keep OBody NG 5.3.0, its existing hotkey, SKSE Menu Framework and OpenRaceMenu 1.0.1. No change to the character or save is required for this check.

1. Stand in an open area in **first person**, aim away from NPCs and open OBody with Live preview enabled. Before hovering over a preset, check that the character appears in front of the camera with head, body and outfit visible.
2. Hover over a visibly different preset. Check that the shape responds. Close without applying it. Expect the original shape and first-person view. Check for an extra body or missing hands, then open OBody again from first person.
3. Switch to a nearby NPC and back to the player in OBody. Only the selected actor should be visible in the preview. Close and repeat once from third person. The camera should return to its starting mode in both cases.

If the character is missing, record whether the background moves when orbiting. Compare the `Preview: began on` line in OBody.log with `OBody player snapshot` in OpenRaceMenuBackend.log. The latter reports whether the model was hidden when sampled. The backend logs a reveal only when it actually changes the flag. Neither a camera transition nor a mesh update proves that the model was visible.

### Observation on 0.17.7

On 27 December 2026 the tester saw the world but no player when opening from first person. OBody switched to free camera at 03:40:30.791 and selected player 00000014 at 03:40:30.818. The first preset lookup followed at 03:40:41.406. The backend reported eight GPU updates and zero failures on the player at 03:40:46.057 and again after the preview ended at 03:41:28.471. There was no character editor camera restore during the preview.

Comparing the autosave before the preview with Save 55 found all 78 player OBody and 23 player OClothe values unchanged. The player gained 80 empty morph names, with no changes to keyed player values or the player appearance record. The earlier build did not report the hidden flag, so its exact effect on this session is unknown.

## 0.17.7 test build

**Passed in Skyrim on 27 December 2026.** The tester confirmed that the camera values returned after saving, reloading and reopening the editor. The session used OpenRaceMenuBackend 0.17.7, OpenRaceMenu 1.0.1 and Skyrim 1.7.104. The installation check matched all 36 files, including all 21 loose interface files.

| Camera event | Local time | Horizontal | Distance | Height |
| --- | --- | ---: | ---: | ---: |
| Last edit | 03:13:57 | 45 | 21 | −8 |
| Saved in slot 3 | 03:14:20 | 45 | 21 | −8 |
| Loaded in the same session | 03:14:43 | 45 | 21 | −8 |
| Restored in the reopened editor | 03:15:21 | 45 | 21 | −8 |
| Loaded slot 3 after restarting Skyrim | 03:19:40 | 45 | 21 | −8 |
| Restored in the editor after restart | 03:20:04 | 45 | 21 | −8 |
| Saved in slot 4 after Sculpt | 03:22:25 | 45 | 21 | −8 |
| Loaded slot 4 | 03:22:45 | 45 | 21 | −8 |

Save 2 had no camera record. Save 3 added a 24-byte `VIEW` v1 record with those three numbers. The `BODY`, `LOOK` and `ITEM` payloads matched byte for byte. Both Debug and Release compared all 316 keyed body values as identical, including 69 OBody values. Neither slot had Sculpt offsets. The native interface exchange with OBody succeeded. No new OBody preset application was logged.

The tester confirmed camera recall after a fresh launch at 03:18:39 and [Sculpt history after switching to Camera](#sculpt-history-when-switching-tabs). Wheel zoom, immediate input and Reset still need live checks. The next integration check is [changing player and NPC presets in OBody](#obody-player-and-npc-presets).

### Camera test procedure

Keep the working OpenRaceMenu 1.0.1 interface and any existing optional masters. Verify `OpenRaceMenuBackend v0-17-7-0` at startup. Use the default `bRememberCameraOffsets=1`.

1. Check the third-person head before opening the editor. On the Camera tab enter **Horizontal offset 12.1**, **Distance offset −4** and **Height offset 8.1**. Builds through 0.17.3 never saved these numbers, so enter them once. Close the editor and confirm the gameplay camera returns to normal.
2. Save in a new slot, restart Skyrim and reload it. Open Camera and compare all three numbers and the view. The wheel should change only Distance. Leave the tab and return. The offsets should be applied once.
3. Reload the same test slot. While the Camera tab is opening, enter Horizontal 17.5. Expect **17.5, −4, 8.1**. Try Height 9.5 immediately on the next tab entry. Expect **17.5, −4, 9.5**. Use Reset and check all three zeros. Save in another slot. Check that the earlier slot still has the original three values.

If an offset changes, record the row, value, view and timing. Check the backend log for `Changed editor camera offsets`, `Restored editor camera offsets` or `Editor camera offsets cleared`. Camera offsets affect only the editor view. They do not change the actor's height, face or body.

The offline replay moves the camera up by five units after capture and before the first restore. On 0.17.6 a first Horizontal input lost the saved Distance and Height. The 1.0.1 replay exercises immediate input on both named rows, wheel zoom, zero entry, delayed recall, a second capture, Reset and menu teardown. Visual confirmation requires the live movie.

### Mixed equipment tint sources

Use a native TintMask client on a disposable outfit with embedded diffuse masks and an XML rule for the same texture. Expect one callback for each successfully rendered source, with all embedded notifications before XML. The final diffuse should match the XML pass. Try an XML rule for a different texture and check that the embedded diffuse remains. Unequip or change a target in the first callback and verify that a later pass leaves its replacement alone.

## Sculpt history when switching tabs

**The Camera tab test passed on 0.17.7 on 27 December 2026.** The tester confirmed Undo and Redo after returning to Sculpt. The second Sculpt session logged three mirrored actions, three backward steps, three forward steps and no rejected changes. OpenRaceMenu 1.0.1 uses `GoToAction` for both buttons. The standalone `UndoAction` and `RedoAction` callbacks still need a client test.

Save 3 had no Sculpt offsets. After loading Save 4, the game matched all 514 edited vertices 1 ms after the loading menu closed and again 22 seconds later without repairs. The `PLAN`, `BODY`, `ITEM` and `VIEW` payloads were identical in both saves. Only the `morphs` field differed in the decoded `LOOK` record. All 316 keyed body values matched, including 69 OBody values. Debug and Release both replayed the saved head on the installed 996-vertex mesh. Undo after Clear restored every offset and every rendered pixel.

1. With a disposable character, open Sculpt. Make one small, visible stroke. While holding the brush, switch to Camera with the keyboard or controller. Return to Sculpt, then check that History lists the stroke once.
2. Undo once and compare with the opening shape. Redo once, then undo again. The shape and the history cursor should agree after each step. Repeat with the Presets tab without loading a preset.
3. Test a normal stroke, a mirrored stroke and Clear on two edited parts. Expect one history row for each stroke and one for each changed part in Clear. Check the log for a rejected publish or history entry. A session ended by Sliders or a preset load discards the old Undo stack.
4. In a private test folder, try importing a known-compatible head with a non-ASCII folder and filename. Confirm that a parent-folder round trip still selects the intended file. Cancel and reopen the picker to check for stale entries.

## OBody player and NPC presets

**0.17.8 saved independent assignments.** Between Save 55 and Save 56, only player 00000014 and Serana 02002B74 changed OBody or OClothe values. The player went from 78 to 195 OBody values and Serana from 77 to 63. Both retained 23 clothing keys and used the default refit. The temporary copy FF001271 had no saved body keys or empty morph names. Both Release and Debug replayed the body records byte for byte across 1,374 actors per save.

The [0.17.9 outfit and target check](#0179-obody-preview-after-removing-an-outfit) and [0.17.10 tattoo reload](#01710-player-tattoos-after-reload) passed on the tested profile.

### Reproducing the preset assignments

1. Load a disposable character in a playable area with an NPC you can revisit. Use OBody to choose a distinctive preset for the player, then a visibly different one for the NPC. Check that the player's shape stays the same when you change the NPC.
2. Unequip and re-equip a compatible outfit. Check both actors for changes to their shapes and the fit of the clothing.
3. Save to a new slot, quit Skyrim and reload that slot. Compare both actors with their appearance before saving and check the selected presets in OBody.

## Body and hand paint

The tested profile has ObiTattoos.esp enabled. The installed script lists 18 body and five hand textures, and the files are present. The backend reports three slots in each region. The [0.17.10 reload test](#01710-player-tattoos-after-reload) passed for one pattern per region. The rest of the catalog remains unverified in game.

1. On a disposable character, open OpenRaceMenu. In **Body paint** and **Hand paint**, choose an unused slot in each. Select **Texture** and pick an ObiTTS pattern. Set a visible color and opacity on each. If a list is empty, note which category was affected.
2. Close the editor. Check the hands in first person and both patterns in third person. Equip and remove gloves or armor. Check that the original marks return without purple textures or extra layers.
3. Save in a new test slot, reload and check that the same patterns, colors and opacity remain. Leave the original slot intact.

## Preset timing and dye copies

1. Load a disposable preset containing a custom hair color and a fully transparent tint. Wait for the sliders to refresh, then reopen Colors and check both. Repeat with a confirmed change of race or sex.
2. With an instrumented test client, apply a different player preset within the half-second browser delay, keeping race and sex unchanged. After the timer, check that the second hair color and corresponding opaque tint remain visible. Check the log for a skipped refresh or retired callback. Close the editor and reopen to check the result.
3. Give a test character two copies of the same dyeable armor. Preview twice on the first, clear one channel, then reset all its channels. Check the second copy after each step. Swap the equipped copy while the first row is open. A stale row must leave the replacement unchanged.
4. Check a direct dye and a potion effect in the panel, including repeated positive changed stacks. Check a uniquely identifiable unequipped item. Confirm the live preview, equipment and inventory thumbnail agree after re-equipping.

## Script queries and actor callbacks

On an isolated test character, read one node override and one transform key on both views. Check that an unindexed value can be retrieved with −1, 255 and 256. A request for texture 256 must never overwrite texture zero. Compare the names and keys with what the other mod registered. Read a metadata field on a named bone in each view and check the missing case on a view that lacks that bone.

With a script test client, request one event per morphed actor. Check the receiver and each actor in the event list, including an actor that unloads. Return to the main menu and load a different test world. Check that no more events from the first enumeration are sent by the backend. VM events already queued by the game can arrive separately.

## Paired attachment models

Use a client of `Attachment.AttachMesh` or `NiOverride.AttachMesh` with a skinned `_1.nif` and its `_0.nif` counterpart. Equipping an armor record normally does not exercise this call.

1. Attach the same model to two test actors with weights 0 and 100. Repeat at 50 and compare with the midpoint. Check sleeves, cuffs and seams in both views, including a first-person part with a different vertex order.
2. Apply a body morph to one actor. Change the attachment and remove it. The second actor and the next fresh copy must keep their original geometry. Repeat with a dynamic position array and a missing low-weight counterpart.
3. On the stock Dragonbone helmet verify that the backend keeps the supplied high model and reports a different vertex count. For a declared pair with an ambiguous low-weight name, the call must fail without removing the previous group.
4. Continue the [native replacement checks](#development-checks-for-native-attachments) and [suspended call checks](#development-checks-for-suspended-mesh-calls). These require Skyrim.

Offline, `tools/check_weight_pairs.py` compares compiled skin computations at weight 50. It covers triangle winding, draw indices, non-position bytes, dynamic arrays, configured test normal reconstruction and a split/rejoin round trip. The tool scans each folder or archive independently. It does not determine mod priority, test the game loader or establish physics compatibility. With `--legacy-checker`, a private conversion of a version 83 model omits and counts surplus body-slot tags only for the geometry check. The backend never exports a head after removing such tags.

## Migrated dye ranks

Use a test save with an older dyed item that still has an ExtraRank but no live ExtraUniqueID. Compare the worn copy with a second copy of the same base form. Use an existing dye client to look up the worn slot with creation disabled, then enabled. The same original rank and layers must return without allocating an ID or changing the second copy. Re-equip, trade the identified copy and reload. Check owner, UID, rank and color with the inventory commands below. A conflicting explicit UID must never select the other item's saved rank.

## Development console diagnostics

Use a build after 0.17.6 on a disposable profile. Choose a separate output directory for exported textures.

1. Run `skee help` and `skee diagnostics`. Check the version and selected actor. Run diagnostics for `updates`, `bodymorph`, `strings`, `transforms` and `overlays`. Check the counts after changing an outfit and applying a body preset. A system with no templates, no persistent overlay membership or no queued work can legitimately report zero.
2. Use `skee dump transforms` with a weapon style, then `skee dump itembinding` on an actor with two copies of the same armor. Compare the keys, view, item UID and rank in the log. Use `skee dump itemdata` to check stored layers, including unworn items. Check `skee dump overrides` and `skee dump overlays` after adding and removing paint.
3. With a visible equipment dye run `skee dump tints`. Close the console to allow game tasks to run. Check each reported DDS in `Data/SKSE/Plugins/NiOverride/Exported/TintMasks`. Repeat and confirm a numeric suffix and unchanged first file. Check that removing the armor during export cannot capture a different actor's texture. A missing, replaced or unsupported result should be skipped.
4. No command in this group should change the selected actor, consume dye or create a new item identity. Test other console extensions after installing in a different load order.

### Actor update listeners

For a build after 0.17.6 use an instrumented native client to submit actor updates from a worker, then two more nonempty flushes from its callback. Register a second listener between them. Confirm it receives only actors from successful requests in the second group, once per actor, including an actor also present in the first group. Unregister it and confirm no future delivery. Reload during an equipment change and check for stale callbacks. Use a separate test process for competing listener removal. Do not intentionally block the game thread.

### Equipment destination ownership

For a build after 0.17.6, use a disposable character with a weapon-style mod. Check a sheathed weapon before and after changing its destination, equipping a replacement and clearing the style. Verify the item appears once on the expected bone. Repeat after switching views, loading a different cell and rebuilding the actor's model. Keep a second actor in view to check isolation.

With a test skeleton, replace the original parent while the weapon is moved. Clear the destination and request an update. A single same-path replacement should receive it. Duplicate that branch and repeat. The weapon should stay attached to the current parent and the first few failed moves should log `could not safely move or restore node`. Also move the weapon with a different provider before clearing the first request. Its new parent should be preserved.

## 0.17.6 test build

**Pending in Skyrim.** Replace the backend with the 0.17.6 main ZIP on a disposable profile. Keep the working OpenRaceMenu 1.0.1 interface and masters. Earlier test builds are unnecessary. Check for `OpenRaceMenuBackend v0-17-6-0` after restarting.

1. Confirm the third-person head, body and equipment before opening the editor. Use a save with known Sculpt edits if available.
2. In Camera, set **Horizontal 12.1, Distance −4, Height 8.1**. Leave the tab and return. Close the editor, check the gameplay view, save to a new slot, restart Skyrim and reload. Reopen Camera. Confirm the three numbers and the view.
3. Zoom once with the wheel. Only Distance should change. Use **Reset camera**. Check three zeros, save to another slot and reload. The original test slot should still have its numbers.

If a value is wrong, record which row, expected and actual values, whether the view also changed and the backend log from that session. Look for `Changed editor camera offsets`, `Restored editor camera offsets` and `Editor camera offsets cleared`. These controls do not change actor height. The additional checks below cover unusual timing, other mods and separate subsystems.

### Development camera number entry

Run the [restart check](#0174-camera-test) with Horizontal 12.1, Distance −4 and Height 8.1 on a disposable slot. Reopen Camera and immediately set Horizontal to 17.5. Expect 17.5, −4 and 8.1. Check the view as well as the three numbers. Return to Sliders, go back to Camera and set Height to 9.5. Check all three numbers on another save and restart. Finish with **Reset camera** and check the gameplay view on exit.

In the 0.17.5 replay a first edit before recall displayed 17.5, 0 and 0. CameraInterop now exercises first edits on each axis, recapture, subsequent changes and Reset using the 1.0.1 camera script. Camera checks rotated coordinates, stale requests and partial input. A warning about restoring the other camera axes means the movie rejected an update.

Repeat with a first entry of zero. Only that axis should clear. With a numeric row selected, use the controller's Jump shortcut for Reset. All three should clear. At the default rate, press Up once and enter Height −5. The view should be centered while Height shows −5. Try the reverse order too. Reset should still work while centered. These cases send identical coordinates for different actions. The offline replay checks the actual script's object references and models the native interface. Check identity handling in the Skyrim movie separately.

## Development overlay animation checks

Use a disposable profile and a native overlay client that can bind an animation manager. Install a template with two empty managed slots around a directly keyed UV channel. The center channel should play independently. Set a distinct phase on each of the three indices. Read each one back, bind an animation to the managed channels and check color, alpha and UV movement before and after reattaching the armor. Repeat with a lighting shader, an effect shader and two actors sharing a model. A managed slot needs the client's animator. The original template's manager and sequences stay outside the scene.

OverlayControllers uses an independent SE byte reader. In a read-only run, the two local game mesh archives supplied 1,844 controller chains in 405 effect models. The checker put their controller data on isolated synthetic geometry. Both Windows builds retained 1,540 scalar and 125 RGB manager-controlled slots. It checked 8,234 key and segment samples across 1,163 direct scalar curves and 36 direct color curves. The remaining checks cover mixed channels, 128 links, malformed clocks and unsupported blends. This verifies the data the backend supplies to Skyrim.

The expanded sample covers loose meshes and both stock mesh archives. Use Python 3.10 or newer for these scans. Install the `lz4` package for compressed archives. Run each checker with the Release executable, then repeat with `build/plugin-debug/HeadFilesTests.exe`. In PowerShell set `$data` to the Skyrim Data folder.

```powershell
$inputs = @("$data\meshes", "$data\Skyrim - Meshes0.bsa", "$data\Skyrim - Meshes1.bsa")
$reader = "build/plugin/HeadFilesTests.exe"
python -B tools/inspect_controllers.py --all-models $reader @inputs
python -B tools/inspect_overlay.py --all-models $reader @inputs
python -B tools/inspect_lighting.py --skip-invalid $reader @inputs
```

- The controller run compared 99,150 samples in 7,265 chains from 1,770 meshes. It covered 6,469 direct float and 623 direct RGB channels, 6,408 managed float and 849 managed RGB slots and four unbound clocks. In a live test, a null brightness interpolator must leave the property's brightness alone and allow an animated V offset at index 1.
- The effect runs matched 8,672 nonblank properties from 3,053 meshes and excluded 1,844 blank ones. Seven used the opacity clamp.
- The lighting check compares reference bytes on synthetic geometry with a synthetic texture set. It includes 110 generated checks across 11 features. The sample matched 85,240 properties with 36 opacity clamps. The reader declined 50 extreme emitter colors and one missing texture link. Two documents had extra trailing bytes. The optional `--skip-invalid` flag reports and skips unreadable document headers while still failing field mismatches.
- The Address Library checks resolved 39 of 39 direct and selected supporting IDs on each of 1.6.640, 1.6.659, 1.6.1170, 1.6.1179 and 1.7.104. This checks address availability. Actual controller linking, manager rebinding and rendering need a game test.

For the lighting test install glow, parallax, multilayer, snow and eye templates on compatible geometry. Check each layer in motion and at different light levels. Use a skinned mesh with an eye data channel for the eye template. All parallax variants require UVs, normals and tangents. Confirm a missing vertex channel leaves the previous overlay intact. Try parallax occlusion separately with a custom asset. Apply a tint override, remove it, change gear and compare with a second actor using the unmodified donor.

## Development scene order checks

The two-part fixture has a face and a brow with identical triangles and different texture paths. Capturing `face` for `Face` succeeded while the previous exporter refused it. A second fixture changed the named face's winding. The exporter used the brow's compatible triangles instead. Both capture and export now prefer an exact name followed by a unique case-insensitive name. An incompatible named shape blocks fallback to another part. Tests check each exported texture, ambiguous capitalization and a changed vertex count. An unnamed match still needs unique compatible geometry.

The previous reader accepted a detached head as a template when the only declared root was a separate bone. The test also removed all roots. Both cases are now rejected. An explicitly rooted shape remains valid for a standalone overlay. The rig export requires a declared skeleton. HeadFiles checks reversed children, nulls, a helper, multiple roots, disconnected masks, cycles, reordered block IDs, triangle winding and duplicates. SkeletonNif checks duplicate bone names across two declared roots in each order.

Both Debug and Release replays of the head samples accepted 483 inputs with 484 shapes and reproduced the same four refusals. In the Orc hair sample, every one of the 15 unweighted vertices appears in a rendered triangle. The packed and partition weights are all zero for those vertices, and the per-bone table contains no assignments. The other three files lack a lighting material.

In Skyrim use a disposable FaceGen export with a helper between the face and brows. Confirm that each selection changes only its corresponding part. Check a hairline and an equipment model with a secondary root. Inspect the output in a separate file viewer before trying it on a disposable NPC.

## Development delayed queue checks

On 0.17.3 the final loading menu closed at 09:49:09.463 UTC. A worker input frame arrived at 09:49:10.009 and the first reported main-thread batch finished at 09:49:15.443. That interval includes both waiting and execution. It does not identify the cause of the delay.

With a pending SKSE callback and no rejection, a simulated main-thread input at 150 ms used to leave the job pending. The new fallback runs it once after the scene is ready. Its original callback becomes a no-op. GameQueue repeats the sequence 512 times, checks loading, worker input, nested callbacks, reset and duplicate delivery, and limits unacknowledged late callbacks to one. The preview companion retains ordinary and worker-rejection handling. It never opts into the new fallback.

Load a disposable slot and stay in gameplay without opening a menu. Confirm the correct head and equipment both immediately and after 30 seconds. Record any `Game thread resumed` lines with the route, wake wait, execution time and worker rejections. A `First slow game queue pass` line means the batch took at least 25 ms. No line is expected when delivery is timely and there is no worker rejection. Repeat after a focus change, a cell change, New Game and a return to the main menu. Check exit and restart.

## Development head part checks

For a custom face slider, record its label, number and visible effect. Reload in a fresh slot, reopen and compare. For a head with an active alternate list, check that the selector shows the visible part and that switching the part updates the same list. An exact part should win if two editor IDs match. Check the face overlay against the same head after changing back. Run the separate Camera offset test for Horizontal and Height.

On a separate disposable installation only, try an external character import with a unique NPC and a different race. Check both FaceGen files and the actor. With a blocked tint destination expect no race change. With an invalid rebuilt head list expect rejection before face edits and an attempt to restore the previous race. Check earlier file contents, hard links, the NPC and any scripts that respond to race changes. Do not use a normal save or a managed FaceGen destination for this test.

On a disposable character, make two separate full face presets. Include custom hair with a hairline and a scar in the first. Omit the scar and use default eyes in the second. Load the first, the second and the first again. Verify the scar disappears, the hairline follows its parent and eyes use the correct default for the chosen race and sex. Reopen the editor without selecting a file. Confirm the saved face remains visible. Repeat on a unique NPC and check a preview separately. With an overlay-owned head list, watch for a warning and check any retained part. Keep other characters in view to detect shared changes.

The offline selection replay read 1,969 distinct head-part definitions from four local plugins. A subset of 116 definitions and 63 race and sex lists produced 130 selection cases and 498 expected primary results. The test preset referenced six primaries including a hair part with an extra. This agrees with seven saved parts. The test exercises selection and list changes before the engine call. It cannot verify a rendered head, dependent physics or restart behavior.

## Legacy body spellings

An older backend co-save can use `Hips` for one mod and `hips` for another. Adding a third key and sorting by spelling changed the result after a reload in 18 of 54 synthetic mode 2 cases. With XPMSSE at −1.25, OBody at 0.75 and CBBE at −0.25, the first failure changed −0.25 to −0.75. All 54 now retain the original results. BodyCore also checks the untouched bytes, removal of the new owner and a preset merge. NativeAPI checks the owner sequence across 96 insertions and the number of string callbacks.

A read-only check of 123 local backend co-saves covered 12,050,824 body entries. No actor had conflicting morph spellings. Both recent camera test slots were among those checked. This compatibility correction is separate from camera recall.

For a live check, use an existing test profile with multiple mods writing a common body value. Apply an unrelated preset, restart from a new save slot and compare the owner keys and appearance. Repeat in mode 2 if that mode is already in use. Preserve a copy of the original pair before using an older backend.

## Development save limits

On 26 December 2026 a read-only scan of 1,208 local co-saves found 917 with original SKEE and 123 with backend data. CosaveCheck passed all 1,040 in memory. Their SHA-256 hashes were unchanged after replay. Another 162 had neither service's records. Six files had incomplete section framing and no paired game save. The scan excluded these files. These are offline checks using the female option and original IDs, without live form resolution.

BodyLimits exercises two exact 128 MiB records. BODY contains 258,111 long-name values. BNAM contains 516,223 registered names with no keys. An extra 12-byte value, a preset merge, a BodyGen batch or a clear that would exceed the other record's budget must leave the old state intact. BodyCore compares the sizes with both encoders after 2,400 edits. The large test runs serially and uses synthetic data only.

Restore checks the projected LOOK and FACE records for both sexes, with and without retained overlay membership. It tests a retired base, a transient preview, a changed size and one byte above the exact cumulative limit. The preview's appearance stays outside the save. Its temporary native morphs still need space in the live store.

In a disposable game, load a preset while another NPC has overlays and body values. Save in a new slot and restart. Verify both actors and compare the two co-saves with CosaveCheck. A refused edit must retain the previous values. Do not generate the boundary fixtures inside Skyrim.

## Development mesh ownership checks

Use a disposable profile with two actors sharing an armor model. Change one actor's body shape, change a separate vertex property through the other mod, then alter and clear only the body morph. The color, weights or second UV change should stay. The second actor must remain unchanged. With a conflicting write to an already edited field, look for `Another writer changed a tracked body vertex field`. Rebuild that actor's 3D before retrying. A replaced partition or dynamic position array is also a reason to skip the update.

Check a body, an armor item and a face after replacing equipment and changing cells. Inspect seams, highlights and the bounds when turning the camera. Repeat with physics enabled. Watch for frame stalls on continuously changing geometry. These tests require Skyrim. The offline checks below use isolated data.

- SkinStream tests independent channel updates, partial reversions, every byte of five representative layouts, 2,000 mixed edits, 512 rejected cache captures, draw replacement, changing strip lengths and the 128 MiB budget calculation.
- A read-only pass through 138 local NIFs exercised 24 static body shapes and 118 dynamic heads, including 82 High Poly Head models. The test changes a skin weight after a deformation and verifies an exact recovery with that change intact.
- Graphics uses Direct3D WARP to distinguish immutable index buffers from writable buffers and to read back a changed triangle list.

## 0.17.5 test build

**Pending in Skyrim.** Install only the 0.17.5 main ZIP over the previous test backend. Keep the existing OpenRaceMenu 1.0.1 UI and optional masters. The log should show `OpenRaceMenuBackend v0-17-5-0` after restart. Start with the [three camera numbers](#0174-camera-test) and the immediate zoom below. No earlier test build is needed. Use a separate save for the preset checks.

### Camera capture and immediate zoom

Use the [camera restart procedure](#0174-camera-test). Try zooming as soon as the panel appears. With Horizontal at 12.1, Distance at −2 and Height at 8.1, one positive wheel step should produce 12.1, −4 and 8.1. Switch tabs, use the arrow keys and zoom again. The two side values should be unchanged. Check Reset and the normal gameplay view on closing.

In the pinned 1.0.1 model a game-side pan followed by an immediate wheel step produced 0, −2, 0 through 0.17.4. The current backend rebases the panel on the observed position first. CameraInterop passed that case, a second capture before a queued update and the first zoom on opening a new movie. Camera tests reject the wrong root, changed edit, world and expired request. This covers simulated UI scheduling. Check actual game timing and replacement cameras separately.

### Preset application and clearing

`CharactersTests --large` creates two independent records of 17,468,112 and 17,825,808 bytes in memory. Both serialize. Their combined projection must be rejected before changing the NPC. Body values use their own record. The temporary preview stays outside the co-save. The full 128 MiB cumulative appearance budget is still checked on the actual save, across all actors.

The pinned menu sent a final add-on change immediately before LoadPreset. It requested tint capture after applying and waited 500 ms before ReloadSliders, followed by tint restore and color application. MenuInterop checks this order. In game, load a preset immediately after making an unrelated slider edit. Wait for the editor to finish. Verify that the new appearance and tints are still visible on reopening.

On a disposable unique NPC, apply a mapped character with a face tint. Replace a different texture on that NPC, then clear the preset. The outside texture must survive and the previous tint should return. Apply twice with an intervening hair change. The second clear should restore the intervening color. The offline test covers 2,000 repeated applications, missing slots and two different bases. A direct LoadCharacterPresetEx call on a previously unmapped base should leave ClearPreset returning false.

### Preset body values

0.17.4 sorted owner names in a preset. In an isolated MSVC test, Hips with OBody at 0.75 and CBBE at −0.25 changed from 0.5 to 0.75 after export and reapplication in mode 2. The 0.17.5 result stayed at 0.5. New JSON captures add `version.ormBodyRegistrationOrder` to preserve the sequence. For unmarked files the tests use two independent hash tables to model the reference's preset and live stores. The details list still shows the simple sum. The preview mesh and the live mesh use the selected calculation mode.

`Characters` compares 40 different owner counts per mode and covers inactive, full and light plugin keys, mixed case, legacy values and unrelated OBody and clothing markers. `PresetInteropTests --body <copy.skse>` reads the player BODY record and exports a synthetic preset in memory. The OpenRaceMenu 1.0.1 reader and backend read that data. All owners are treated as active in this replay. Both Windows configurations retained 284 values across 193 names in the first 0.17.3 New Game save, then 316 across 225 names in the second. This includes 183 and 215 zeros respectively and 69 OBody entries in each. All three calculations matched. The two file hashes and the separate Test.jslot hash were unchanged.

In a disposable profile, export and reload a new preset with two opposing contributions on one slider. Check the body shape and query each key after application and a restart. Repeat with a test preset naming an absent plugin. Its values should be skipped while ordinary keys, active plugin contributions and markers remain. No retest of a personal character is needed.

### Preset material retention

In 0.17.4 the native and script selection test started with three skin targets and an equipped armor override. Loading a slot with one skin value left one target and no armor override. The updated selection retained all four registrations and the unrelated texture on the modified slot. Both Windows configurations and both portable configurations exercised 16 flag combinations, first-person and third-person separation, target limits, a repeated load and a save round trip. The menu shares that selection before applying a preset. Its isolated preview remains separate.

In a disposable game, set a skin texture on the hands, change the body alpha and register a weapon material on one view. Load a preset that changes just the body alpha. Check both views and the same equipment after reload. Repeat with the skin flag off. The independent armor and weapon properties should survive. A preset with an explicit overlay membership flag can still change that membership.

### Skeleton extension retries

The previous implementation reread a missing EXTN file on every forced equipment scan. The updated simulated tree ran 128 scans over 127 ms with one initial lookup. The four retries occurred at 0.5, 1.5, 3.5 and 7.5 seconds. Reordering or equipping unrelated gear did not restart that timer. Another extension attached after a temporary refusal, while the first file stayed unavailable. Removing and then equipping an item or replacing its target permitted a new attempt. No duplicate child remained after teardown.

Check an EXTN item with a delayed resource, another item with an unrelated dependency and one known-good extension. Change equipment rapidly. Confirm that the good bone appears once, late resources attach within the retry period, and no base bone disappears after removal. The local footwear files exercise offsets, with no verified live EXTN sample.

## 0.17.4 camera test

**Pending in Skyrim.** Use a disposable character. Keep the OpenRaceMenu 1.0.1 interface and the existing optional masters. Install only the new main backend ZIP in the test profile. For the original 0.17.4 test, check for `OpenRaceMenuBackend v0-17-4-0` after restarting. On 0.17.5 use the newer identifier above. A pre-0.17.4 save should start with zeros.

1. In the editor's **Camera** tab set **Horizontal offset** to **12.1**, **Distance offset** to **−4** and **Height offset** to **8.1**. Leave the tab and return twice. The values should stay and the camera should not move farther each time.
2. Close the editor. Verify that the normal gameplay view and character are unchanged. Save in a new slot. Restart Skyrim, load the new slot and reopen the Camera tab. Check all three numbers and the framing. A different location or pose can change the absolute view.
3. If they match, use the wheel once. Distance should change while Horizontal and Height stay. Select **Reset camera** and check all three zeros. Close the editor, save in another new slot and reload. Check that the reset survives. Reopen the first test slot to check it retained its own values.

Stop at the first unexpected result and keep the SKSE logs before restarting. `OpenRaceMenuBackend.log` records changed, saved, loaded and restored editor offsets. The read-only installation checker reports these events separately. A successful restore log still needs visual confirmation. `CosaveCheck` can compare the two slots without modifying either.

The automated tests replayed the pinned panel and menu disposal, including the original recapture reset. They tested 4,096 repeated captures, rotated local axes, fractional values, arrow movement, wheel zoom, reset, invalid inputs, failed field writes, superseded callbacks and a switch to an older save. They do not execute the game's live UI task queue. The 0.17.3 reader skipped the optional VIEW extension in a synthetic co-save and retained the tested body and appearance data. The new reader preserved all six records across two in-memory saves. Both BodyMorph clients and the transform client reproduced the original BODY, BNAM and v1–3 transform bytes. The same clients replayed the two 0.17.3 New Game saves in Debug and Release. Both file hashes were unchanged.

## Recorded evidence

| Environment | Completed operation | Boundaries |
| --- | --- | --- |
| Skyrim 1.7.104 with SKSE 2.3.1, 0.1.0–0.3.0 | User reported character creation, reload, preset round trip and Build 3 working | No general compatibility claim |
| Same runtime, 0.5.0 and 0.6.0 | Selecting Sculpt crashed 0.5.0, then 0.6.0 reported that the renderer could not be created | Replaced the unsafe capture path and the display publication path |
| Same runtime, 0.7.0 | The display registered, Sculpt opened with seven parts, the save contained 515 offsets and 292 keyed values | Offline geometry replay checked on a matching head |
| Same runtime, 0.8.0 | Both optional masters were enabled. OBody reported BodyMorph v5. The backend applied a six-part preset with 33 tints and recorded successful mesh updates. OpenRaceMenu accepted 20 node scale sliders. Sculpt opened with seven parts, five editable. The save had 655 offsets and 263 keyed values. | A separate repack was present. Offline clear changed 192,445 pixels and undo restored the full frame. |
| Same runtime, 0.9.0 | All 14 runtime and optional master files matched. OBody reported BodyMorph v5. A load restored 263 keyed values and one appearance. Both compatibility quests reported running. The log recorded GPU updates, two seven-part Sculpt opens via the DDS display, then a save of 273 keyed values and one appearance. | The observations establish startup and logging of these operations. They do not establish identical visual results, every quest effect, or operation with no RaceMenu assets. |
| Same runtime, 0.11.0 after repack removal | SKSE loaded the backend and companion. OBody reported BodyMorph v5. Both optional quests ran. The menu published 83 face sliders and 33 tint slots. Sculpt registered its 1024×1024 DDS and opened seven parts, five morphable. The log recorded a player GPU update without failure and a save with 262 keyed body values and one appearance. | Clean of the original RaceMenu archive and DLL. Logs do not verify rendered appearance, preset accuracy or NPC distribution. |
| Same runtime, 0.12.0 | The 21:57:07 UTC session on 21 December matched all 14 deployment files. OBody reported BodyMorph v5. Both quests ran. The movie received 83 face sliders and 33 tint slots. Sculpt opened seven parts at 21:59:19, five morphable. A 22:00:17 save recorded 273 body values and one appearance. | Offline replay of 573 offsets on 996 vertices changed 158,982 pixels on clear. Undo restored the frame. Live preset accuracy, history navigation and NPC export still require testing. |
| Same runtime, 0.15.0 New Game | On 21 December 2026 all 15 checked deployment files matched. Loading closed at 23:51:03 UTC. Both optional quests ran. The editor opened, read a six-part preset and registered 83 sliders and 33 tints. Sculpt opened with seven parts, five editable. A save contained 292 body values and one appearance. | The four ORMB records including the plan reloaded offline. No matching application hang event appeared through 23:55:47 UTC after exit. One completion does not prove the cause of the previous hang or cover exit after loading an existing save. |
| Same runtime, 0.15.0 original-save migration | On 22 December the game imported all 27,028 SKEE records with zero reported unknown, skipped, rejected, unresolved or unsupported records. The loading menu closed and both quests ran. The first autosave stored 83,058 values and 777 appearances. | PLGN and SKSE mapping checks agreed on 223 plugins, 46 full and 78 light slot changes. Logs and co-saves establish data flow. The following 0.16.0 session checks appearance and reload. VM continuity needs a separate check. |
| Same runtime, 0.16.0 after restart | On 22 December a new process restored the manual save created by 0.15.0. The tester reached gameplay and confirmed the character and equipment looked right. Both optional quests ran. OBody reported BodyMorph v5. A new manual save retained every previously stored body value. | One character and one profile. Two XPMSSE scale overrides were absent after loading. No numerical or visual check of every NPC, VM stack or equipment state. |

### Existing character on 0.16.0

The 01:06 UTC process used matching backend binaries and six matching scripts. The original RaceMenu archive and DLL were absent. It restored 728 ORMB records with 89,388 body values and 724 appearance records. A worker reached the SKSE task queue at 01:09:25. The main thread resumed with 212 pending scene tasks at 01:09:46. All 51 logged actor updates ran on the main thread. They covered 49 distinct actors and 154 successful GPU updates with no reported failures. The loading menu closed at 01:09:53. Windows had no matching Skyrim application error or hang report by 01:14 UTC after exit.

Both the first autosave and the 01:12:45 manual save retained all 89,388 existing values. The autosave added 21. The manual save added 616 OBody, 299 OClothe and 94 XPMSE.esp values on NPCs. Its 90,397 values on 1,086 actors, 1,892 empty morph names, 760 appearances and item record passed an in-memory save, reload and second save of all 764 records. All 223 plugin slots matched. The checker retained 37 dynamic IDs without proving they still resolve in the game.

Two third-person player overrides from XPMSSE, on `WEAPON` and `SHIELD`, were present at approximately 1.1741 before restart and absent in both later saves. Three NPC scales were also removed by the manual save. The installed weapon-style effect calls `XPMSELib.SetNodeScaleSkeleton`, which removes a scale when the requested value is 1. The tester saw no visible issue. The records cannot identify the caller. Check weapon styles and scales explicitly on another load.

A later read-only ESS comparison also checked Save 47 against 48, then 48 against 54. Each pair matched on all 19 player morphs, four preset slots, eight head parts, face texture and hair color form after resolving the plugins. It did not inspect makeup, player weight, rendered RGB or other actors.

### Later 0.16.0 session on 24 December

On Skyrim 1.7.104 with SKSE 2.3.1 the logs identified backend 0.16.0 and companion 1.0.0. At 20:53:27.465 on thread 49116 the backend provided native interfaces to OBody. OBody NG 5.3.0 recorded BodyMorph v5 on the same thread at the same time. OBody logged 75 preset applications. The backend logged 306 actor operations, 826 GPU updates, zero reported failures and 13 saves. These counts do not establish which pixels changed.

The game restored 1,052 records from Save 53. A worker wakeup at 20:55:00.788 postponed scene work until the main thread resumed at 20:56:45.916 with 12,053 pending tasks. A separate preview job also waited. Those numbers describe a queue across a loading interval. They do not identify the cause of either 0.14.0 hang. All logged actor operations were on the main thread. Retest large loads, returning to the menu and quitting on 0.17.0.

Read-only replay covered the eight manual co-saves from Save 47 through 54. The last save contained 113,682 keyed values on 1,370 actors and 1,113 appearances. All 1,117 backend records survived a second serialization. Comparing Save 48 with Save 54 required 46 full and 81 light slot changes, with no missing plugin identities and 37 provisional dynamic IDs. The player's body values and populated appearance properties matched. Both weapon and shield scale entries absent in Save 49 were present again. Across all actors, 88,945 values matched, 207 changed, 236 were absent and 24,530 were added. These saves span hours of play and load-order changes. They are unsuitable for measuring loss during a single save operation.

A subsequent read-only deployment check matched 15 files across the 0.16.0 main and optional ZIPs. The ten translations matched a 1.0.1 download. All ten loose SWFs and the menu INI were absent. The archive search located only the vanilla race menu in the base interface archive. The download alone cannot establish that the updated menu ran.

### 0.17.0 New Game with missing interface files

On 26 December 2026 at 05:05 UTC, SKSE loaded the three 0.17.0 package DLLs on Skyrim 1.7.104. The companion reported version 1.0.1. The OBody v5 exchange matched the backend at 05:05:44.200 on thread 37300. Both compatibility quests ran. New Game reached the editor, resumed 39 queued tasks on the game thread and recorded three player GPU updates with no failures. The menu closed and the backend saved 58 keyed body values and one appearance.

The player saw no OpenRaceMenu controls or Sculpt. The log registered 28 Sculpt functions and 15 CharGen functions. The movie then rejected all seven slider, tint and paint updates. No Sculpt opening was recorded. The old Vortex staging folder supplied only ten translations to the active interface. All ten SWFs and `openrm.ini` were missing. A read-only search of 138 Data archives found only the 43,670-byte stock editor in `Skyrim - Interface.bsa`. The 1.0.1 editor is 70,864 bytes. A movie URL or a binding count alone cannot identify the interface.

The 1.0.1 download already contained the full UI. The separate local interface copy uses the same 21 files and omits the upstream DLL. After the user deployed it at 05:18 UTC, all 21 files matched the download. The deployment record and file identities confirmed those 21 interface files and all three backend DLLs. The full check matched 36 of 36 runtime, interface and optional master files. The original 1.0.1 package provides the same files if the backend companion wins the DLL conflict. Only one UI source is needed.

### 0.17.0 New Game after deployment

The second 26 December session on Skyrim 1.7.104 reached the editor at 05:26:11 UTC. Both startup quests were running. OBody and the backend agreed on BodyMorph v5 at 05:24:33.277. The editor received two submissions of 83 face sliders and 33 tint slots without any of the earlier seven rejections. Preset preview ran at 05:27:15.635. Apply reported six head parts and 33 tints, followed by a model and slider refresh.

At 05:27:45.883 the backend registered the 1024 × 1024 DDS and opened Sculpt with seven parts, five editable. At 05:29:07.931 the character menu closed. The backend saved 308 keyed body values and one appearance. The read-only co-save checker imported all four records without skips or unresolved references and round-tripped all 308 values byte for byte. A first-person clothing update followed at 05:29:15.451 with zero reported failures. The live log SHA256 was `e4186e63b7bf41b6d6b204573891c3c6e1f76d6f63efec7069b548e91a49c8af`. The new Save 1 co-save SHA256 was `3caabe7d380a312eb361e754232b655c21f0dc6ac66157b420174edb3c048aa6`.

The logs establish actual entry, application and menu closure. They cannot establish visual fidelity, brush behavior, repeated open and close, or in-game restoration. This run used the unchanged 0.17.0 test package.

### 0.17.0 reload and editor reset

A new process on 26 December loaded Save 1 at 05:34:44.830 UTC. It restored all 308 body values and one appearance. The game thread resumed with 152 queued tasks and both compatibility quests running. The player reported the correct appearance in gameplay. On entering the character editor at 05:35:32.976, before changing sliders, the entire applied look changed. The editor closed at 05:36:24.371. This session recorded no further preset application or Sculpt opening. Log SHA256 was `c6b0b066a74711cfe7fc4950d7d8d8ba8add5a1e23b46418c1834d3ef776cfef`.

Read-only comparison found the preset file intact. The decompressed player NPC change form, ID 7, contained the preset's 19 float values and four preset indices byte for byte. The head parts included all six selected forms plus the hairline. The face texture and co-save hair color matched. The co-save had 612 offsets on a 996-vertex host. The applied preset had no Sculpt section and the tester reported no intentional Sculpt edits. The original log cannot establish how the offsets were produced. This comparison verifies specific fields and does not validate an entire ESS.

## 0.17.1 preset reopening test

1. Use a disposable profile with the working 1.0.1 UI. Switch only the main backend to 0.17.1. Keep both masters if this save uses them. Start a fresh process and verify the backend version.
2. Load the unchanged test pair. Wait until gameplay has settled. Record how the face, hair, eye color, makeup and body look. Enter `showracemenu` without applying any preset or moving a slider. Compare the initial appearance and the appearance after two seconds. If either is wrong, exit without saving and preserve the log for comparison.
3. If it matches, open Sculpt, return to Sliders, and repeat twice without painting. Camera and Presets retain the editor session. Return to Sliders to release it. Expect three openings with no unintended geometry actions. Use a new slot, restart and check the face again. Compare the original and new co-saves with [CosaveCheck](README.md#read-only-save-comparison).
4. In a separate test, change one slider, use a mirrored stroke, undo and redo, then switch back to Sliders. Apply a second compatible preset. Confirm the first appearance never returns unexpectedly. Exercise race and sex changes separately. Return to the main menu and start a new game without carrying the old face across.
5. Look for `Editor entry compared gameplay face`, a restoration or ineligible-snapshot message, `Face layer` for affected meshes and `Sculpt editor released`. The counts indicate callback activity. Visual confirmation remains necessary.

After 0.17.1 the source tree also has a [native face checker](README.md#read-only-save-comparison). On the original Save 1, `--preset` confirmed all 19 morphs, four indices, six selected head parts and the face texture. Two selected forms used different full plugin slots from the preset. One extra part was present. Compare a new slot with `--compare-to` only after a successful in-game check.

### 0.17.1 loading observation

At 05:58 UTC on 26 December all 36 deployed files matched. Skyrim 1.7.104 logged the new backend and OBody recorded the BodyMorph v5 exchange. Save 1 restored 308 keyed values and one appearance across four records at 05:59:28.984. The loading menu closed at 05:59:31.608. Both companion and backend then deferred scene work on thread 17552. The renderer logged 120 scene frames by 05:59:41.265.

The tester reported the wrong third-person head in gameplay and confirmed closing Skyrim manually. Neither backend recorded a game-thread resumption until the system menu appeared at 08:30:15.265. The backend then reported 153 pending scene jobs, updates to hands, clothing and shoes and a submitted actor batch. That last message cannot establish a FaceGen update. No editor opened in this session. The existing co-save still contains 612 offsets. A queue reproduction left the nested face job pending even after a single additional wake under the 128-job cap. This reproduces a credible failure path. It cannot account for every change to the live head.

## 0.17.3 results on two saves

**Three visual checks passed on 26 December 2026.** The tester used Skyrim 1.7.104, SKSE 2.3.1 and OpenRaceMenu 1.0.1 with the 0.17.3 backend and its companion. All 36 installation checks matched, including 21 interface assets. Both compatibility quests ran. Each save imported all four ORMB records with no unresolved or rejected data.

| Test | First measurement on the attached third-person head | Later measurement | Tester observation |
| --- | --- | --- | --- |
| Load the original Save 1 before opening a menu | 612 of 612 positions matched 1 ms after loading closed | At 24.079 s, 570 matched, 42 differed and none had returned to neutral | Sculpt edits appeared and stayed visible |
| Make new edits, save in slot 2 and reload | 651 of 651 matched in the same logged millisecond as loading closed | At 11.596 s all 651 matched | New edits stayed visible |
| Restart Skyrim and return to the editor and Sculpt without making any changes | 651 of 651 matched at loading close | At 20.613 s all 651 matched. Sculpt opened with 651 and logged zero actions | The no-edit check passed |

The first check on each load ran on the main thread. The general scene queue resumed via an input frame after 22.026 s, 4.424 s and 11.275 s respectively. All three initial face checks ran before those queues resumed. The 42 differences on the first load are consistent with animation. The log does not establish their cause.

In the first world the editor opened twice. Both openings compared the gameplay face, restored the hair palette and five tints and reported unchanged native morphs, presets, weight, head parts and face texture. The existing layer required no additional displacement. Sculpt opened with seven parts, five editable and 612 existing offsets. It logged three geometry actions, all mirrored, with no rejected publications. Compared with slot 1, slot 2 retained 323 offsets exactly, changed 289, added 39 and dropped none. The original save pair and preset hashes were unchanged. In each native save the inspected face morphs, preset indices, six head parts and face texture agreed with the original preset. That preset contains no Sculpt data.

The restart loaded 340 body values and the same 651 edits. The editor restored the palette and five tint slots before Sculpt opened at 09:42:23.930. It released the display at 09:42:26.502 with no geometry, mask, mirror, undo or redo actions and no rejected writes. The editor closed at 09:42:34.738. The tester confirmed the result.

These Sculpt checks covered one character. Other heads, other races and repeated exit cycles remain open. The OBody 5.3.0 and backend logs agreed on the BodyMorph v5 exchanges at 09:34:01.831 and 09:39:47.602. OBody logged no preset application during these sessions.

### 0.17.3 New Game and exit

The tester confirmed New Game and exit on a different character on 26 December. The editor opened at 09:46:16 and accepted slider and tint updates. Saves at 09:46:34 and 09:48:39 both reloaded and the editor opened again after each load. The last menu close was at 09:49:54. No corresponding Windows hang or crash was found. This covers one startup and exit. The two slots from the earlier Sculpt checks were removed by the game during this session. The new slots use the same numbers for another character.

OBody NG 5.3.0 obtained BodyMorph v5, logged a preset assignment and reported a clothed refit. Read-only comparison found all 284 existing player values unchanged, including 69 OBody, 23 OClothe, 159 CBBE and 33 XPMSSE values. The 32 new entries were all XPMSSE zeros. Both records replayed through both BodyMorph clients in Debug and Release. The native saves matched on all 19 inspected face morphs, four preset indices, seven head parts, face texture and hair color. Neither new co-save contained a Sculpt layer. These observations do not verify how clothing or NPCs looked.

### Editor camera numbers on 0.17.3

The tester saw the character retain its appearance while numbers appeared to reset after saving, reloading and reopening the editor. The likely controls were Horizontal offset or Height offset. The exact row and input value were not logged. In OpenRaceMenu 1.0.1, `Camera.as` captures the current view as zero whenever the Camera tab opens. `Menu.dispose` restores the original view. The same behavior occurs without a save. The `CameraInterop` test executes those pinned methods, including numeric display, arrow movement, zoom, Reset and disposal. Those rows are independent of actor height, first-person skeleton settings and Sculpt.

### Remaining checks

- Use a disposable character with visible Sculpt edits. Check first- and third-person transitions without pausing. Verify equipment and body updates during idle gameplay.
- Exercise OBody distribution and manual refits, return to the main menu, normal exit and restart. Retain the last working save pair.

## 0.17.3 third-person Sculpt check

1. Close Skyrim before changing the test profile. Upgrade only the main backend ZIP. Keep the working OpenRaceMenu 1.0.1 interface files, optional masters and load order. Confirm `OpenRaceMenuBackend v0-17-3-0` in the new log.
2. Load the unchanged Save 1 pair in a fresh process. Look at the third-person head as soon as control returns. Check again after several seconds. Leave the editor and system menu closed. Do not apply Test.jslot. That file lacks the saved Sculpt layer.
3. Switch to first person and back. Compare the edited regions again. **If the sculpt is missing, stop without saving.** Keep the backend and companion logs for that session. Record whether there was a delayed change and whether returning to third person restored the shape.
4. If the shape is correct, open the editor and compare before touching any controls. Enter and leave Sculpt without editing. Look for 612 existing offsets and zero geometry actions. Close the editor and compare the head again. Use a new disposable slot for any intentional edit or later save. Keep the original pair untouched.
5. Separately verify a New Game, a normal idle load, OBody equipment changes, a return to the main menu, quit and restart. Watch for a new hang or an update that only runs while paused.

The expected log for this pair includes `Player face load queued: 612 sculpt offsets` and a face check at loading menu close when the event runs on the main thread. Expect a match of 612 offsets on one active part. The separate `Player face mesh check` samples the attached head's dynamic positions immediately after refresh and on later checks. A successful initial refresh should match all displaced vertices. A later expression can move individual vertices. A proven reset requests a fresh model update. Unavailable parts, repeated failures or an incomplete match need investigation. Even an exact measurement cannot prove the final on-screen appearance.

The offline test replays 512 worker-only dispatch sequences with 153 scene jobs and a priority face check. It covers a delayed timer racing a verified main frame, stale jobs after a world change and nested submissions. The face tests distinguish a detached head, an unrelated first-person root, an expression and a full or partial dynamic reset. With the installed 996-vertex female head and Save 1's 612 offsets, the WARP replay reproduced a 152,237-pixel change on Clear and an exact recovery on Undo. Thirteen scenarios run extracted OpenRaceMenu input handlers against the backend editor. They cover untouched exits and undo in a simulated host. They do not run Skyrim or the complete SWF.

## 0.17.2 observation on Save 1

On 26 December 2026 the read-only installation check matched all 36 files. Skyrim 1.7.104 and SKSE 2.3.1 loaded the 0.17.2 backend. OBody connected through BodyMorph v5. The log showed 308 body keys and one appearance. The player face request at 08:55:35.176 carried 612 offsets and no custom sliders. The loading menu closed on thread 36248 at 08:55:35.455. The first deferred task appeared at 08:55:36.807. Six worker wake limits followed. The main thread first reported a match at 08:56:07.701, 32.246 seconds after loading closed. It requested one model refresh. The fourth check at 08:56:10.097 reported no additional change.

The tester reported the sculpt was missing in third person before opening any menu and after the later update. The old log measured FaceGen data and refresh requests. It did not measure the attached dynamic positions. The delay is reproducible. The precise cause of the visual failure after the update is still unconfirmed.

## 0.17.2 third-person face test

1. Start a fresh process on the test profile. Upgrade the main backend ZIP only. Keep the working 1.0.1 interface, existing masters and load order. Confirm `OpenRaceMenuBackend v0-17-2-0` in the log.
2. Load a disposable copy of the original Save 1 pair. Do not reload Test.jslot or enter any menu. Leave input alone initially. Inspect the head in third person as soon as possible and again after several seconds. Compare with the intended shape. Record any delayed change before or after input.
3. Check for `Player face load queued` and `Player face load check`. For this pair expect `ready, matched 612 of 612 sculpt offsets` and a model refresh. A later stable check can show zero changes and zero refreshes. A different head or missing mesh may produce a waiting message. A worker deferral may appear. Confirm a later game-thread pass without opening the system menu. The model refresh count records requests, not pixels.
4. Switch to first person and back. Change cells, return to the main menu, then load the pair again. Check for a lost or doubled Sculpt layer. Repeat with the window briefly out of focus. Verify quit, restart and New Game on a disposable profile.
5. If the shape is correct, continue the [editor reopening check](#0171-preset-reopening-test). Compare before touching a slider. Enter and leave Sculpt without editing. Confirm the existing offsets and zero geometry actions. Only after the appearance passes, test an intentional edit in a new slot and reload both files in a fresh process.

**Stop on a visual failure.** Keep the original pair untouched. Record the camera view and retain the backend and companion logs from that session before starting Skyrim again.

The offline queue test repeats the 153-job case 512 times with three worker deferrals, no input and both full and one-job batches. It also exercises a real one-shot Windows timer and cancellation on reload. The independent replay used the deployed 996-vertex neutral head and all 612 offsets. It passed 1,024 load cycles and another 1,024 temporary gaps. Clear changed 152,237 pixels under WARP. Undo recovered the original frame and offsets. The simulation cannot establish what Skyrim presented.

### Development checks for editor tints

Repeat the entry test in both camera views. Use a character with a visible skin tint, a colored eye mask and a transparent slot. After a head rebuild, compare the displayed face, the picker and the character after leaving the menu. Review the base and preview counts separately. Check for an existing secondary tint array on a supported race and avoid changing race in the initial comparison. Confirm that changing a color deliberately survives closing and reopening. If a separate texture cannot be restored because both masks share the same texture object, the base path takes precedence.

An offline replay used the 33 ARGB values and texture names from Test, 19 native morphs, four part indices and 612 saved vertex offsets. All 2,048 simulated openings restored the expected colors. The masks used synthetic types, with alternating resets of the preview alone or both arrays. No running engine or renderer took part.

### Development regression for saved Sculpt offsets

A partial edit used to recalculate every offset on the affected mesh from rounded coordinates. Undo could recover the same display yet produce different saved numbers. A synthetic 128-session test reproduced this and now checks tiny offsets, masks, partial changes, clear and undo. The `SculptViewTests --replay` check used the deployed 996-vertex female head and the 612 saved offsets from Save 1. Clearing changed 152,237 pixels on WARP. Undo restored the image. Sixty-four more redo/undo cycles also reproduced all original appearance data. The reconstruction starts with the installed neutral mesh and covers only the saved Sculpt layer.

### Development checks for Sculpt after preset changes

1. Start on a disposable character. Open Sculpt without touching the mesh. Record `Sculpt editor began with` and the number of offsets. Rotate, pan and change only the mask. Return to Sliders and check for zero geometry actions. A repeated opening should have the original count.
2. Move one point, leave Sculpt and re-enter. Verify the changed part. Apply a second preset with the same head parts and different Sculpt data. Check that future undo and mask actions never restore the first preset. Also exercise an external preset change from a test client while a display remains open. A rejected edit must be discarded. Reopen before trying a new stroke.
3. With more than one editable mesh, clear the offsets, undo, redo and undo. Use a separate save pair. Compare the final offsets and other unchanged hosts. The synthetic conflict test also covers duplicate host names, a removed host, a newly inserted host, a superseded publication and two different editors.

The Windows Debug and Release replays used the same head and 612 offsets as above. Both checked every stored value through 64 undo pairs and rejected a stale clear after a simulated external removal. This is independent of the user's report of no intentional brush edits. The original 0.17.0 log lacks these counters.

### Returning to the menu and mesh lighting

- Start a fresh process, edit the player, change equipment on two actors and return to the main menu. Start New Game, return and reload a separate test pair. Look for a stalled transition, misplaced equipment, an overlay following an ID between worlds or scene jobs running on a loading worker. Repeat with an attached mesh present.
- Inspect the same face in fixed lighting before and after edits, undo, exit, reopen and reset. Try a static and a dynamic mesh with packed normals. Check seams, mirrored UVs, positions, weights and channels supplied by a second provider. A model-space head without packed normals takes a separate path.
- The first 12 local shapes had no packed normals. A further 47 shapes included 44 with a total of 127,259 regenerated normals. Across both groups the checker processed 45 dynamic and 14 static shapes. Each case compared the restored mesh with the deformed mesh from before lighting. The Direct3D tests used WARP for two strips, alignment, conversion and invalid buffers.

### Equipment replacement

For development builds, request the same unscanned base transform from a worker before and after a game-thread update. The first query can miss. Confirm that a later query matches a main-thread read. Switch race or rebuild the model and verify that neither the old template nor a late result is used. Repeat with an object that has a model but no actor skeleton.

- Test the same first and third person setups as [the equipment milestone](#equipment-milestone-090). Add a binding name from another provider during use. Replace the block and then unequip. Verify the other provider's name survives. Repeat after the block is shared with a second actor.
- Equip a dependent item before its parent. Supply and remove the target without changing the root. Re-equip the original and check the model, pose and node count. Move a provider-owned child and confirm an unrelated parent is untouched.
- The synthetic scene tests covered 2,000 binding and 1,500 extension cycles. Five deployed skeletons and eight readable NIF samples passed offline in both views. Six are footwear variants and two are ground models. Their SDTA or HH_OFFSET values were 3.75, 8 or 9.6. These checks exercise metadata and transforms only.


### Suspended mesh operations

1. Use a disposable profile and an instrumented NiOverride caller. Record the Papyrus stack, reference, perspective, mesh path, group, replace flag, filter names and the Boolean result. Verify the backend registers both SKSE readers.
2. Save with AttachMesh suspended. Load before 3D exists, save again before dispatch, then load and bring the actor into view. Check one group and exactly one return. Repeat for DetachMesh and confirm the group is gone. Repeat with the target removed. Expect a failed result without modifying a different actor.
3. If an original delayed object is available, preserve the input pair. Compare its surviving scalar fields with the current suspended frame. For missing strings only a matching frame can supply the arguments. A conflicting frame must receive no result from that record. Exercise a duplicate and a main-menu transition during dispatch.
4. Inspect the Papyrus, SKSE and backend logs together. A successful registry message does not establish whether the script resumed. The synthetic Windows host passed 5,000 pairs through a separate DLL. A read-only scan found no pending mesh sample in 1,200 complete co-saves and excluded six incomplete or unreadable files.

### Development checks for shader animation

Use two disposable actors wearing the same effect or lighting material. Start and stop a controller on one actor while the other remains animated. Repeat after an equipment swap. Check that the same track index still selects the original channel. On a lighting overlay template with non-uniform tension, bias and continuity keys, compare the first frame, each key, the midpoint between keys and the final frame. Check color and alpha separately. Manager-controlled tracks need a separate comparison.

## 0.17.0 upgrade checks

**Use a separate test profile and a fresh slot.** Preserve the last working save and its matching co-save. Keep the current ESP identities, order and installed assets when comparing an existing character. Keep original RaceMenu and repacked assets disabled.

1. Install the OpenRaceMenu 1.0.1 interface and let the backend ZIP supply all three DLLs. Use the matching optional masters if already enabled or required by the profile. Run the [file check](README.md#optional-masters). Expect 21 interface files and 11 main files, plus four master files with both ESPs active. Check the log versions after starting Skyrim.
2. Start New Game, reach character creation, open and close Sculpt three times, then save, quit completely and restart. Repeat after loading an existing character and returning to the main menu. Record the last completed step for any stall. Keep the backend, menu, OBody and SKSE logs from that session together.
3. Check categories in both full and limited menus. Check Done and zoom on a controller, wide layouts where available and mouse alignment at the edges. Pick a custom hair color, reopen, then deliberately choose the first stock color. Check both after a save and reload. Verify add-on sliders, reset, race changes and cancellation.
4. In Sculpt, check rotation, pan, mirrored Move, masks, undo and redo. Import a disposable matching head from a subfolder in CharGen, verify part selection and cancel once. Confirm a real export creates both the NIF and tint DDS. Try an incompatible mesh separately. Test graphics injectors only on setups that already use them.
5. On a copy of the previous character, compare body, equipped weapons, shield and heel height before saving. Change OBody on one NPC, refit an outfit, unload the cell and return. Check a different NPC is unchanged. Inspect the two logs with `--logs` and compare consecutive co-saves with [CosaveCheck](README.md#read-only-save-comparison).
6. With compatible assets, toggle the second controller of a multi-channel overlay. Check time, alpha, gloss, color and UV movement on only the target actor. Clear that overlay and change equipment during a dye request. Check the source textures return and that a separate actor sharing the mesh stays unchanged.

Offline tests run real selected frontend methods in a Node.js host with simulated UI objects. GPU tests use Direct3D WARP. A forwarding device exercises context ownership. Neither environment can verify ENB, Scaleform timing, input hardware or the Skyrim renderer.

### 0.17.0 offline evidence

Both core configurations passed 35 tests each. Both Windows plugin configurations passed 55 tests each, including the two frontend method suites. The final release report records each case and timing. The source comparison checked 430 contracts and 144 reference options. The backend supplies 143 configuration examples. It has no pattern-scanning option.

- The installed-script replay with UIExtensions inspected 2,287 PEX files. Nineteen dependent clients made 126 direct calls across 24 methods. All eight simulated flows passed. The v5 client checked 286 writes including the zero-value OBody marker.
- The revised D3D11 path passed 512 create, draw and release cycles with the 1,024-square display. The overlay reader passed eight archived reference templates and the synthetic multi-controller fixtures.
- The current backend and companion resolved all 20 direct and selected supporting IDs on each local Address Library for 1.6.640, 1.6.659, 1.6.1170, 1.6.1179 and 1.7.104. These checks cannot establish correct object layouts or actual execution on those runtimes.

## 0.16.0 gameplay checks

**Use a disposable profile and a new save slot.** Keep both files from the last working game. Check the banner for 0.16.0 and use the companion and optional masters from the same release. The original DLL, scripts, BSA and any archive repack must remain absent during this test.

1. Start New Game from a fresh process. Wait for character creation without opening a console or issuing commands. Record the transition from Loading Menu to RaceSex Menu. A loading-worker notice is allowed. If queued work remains, expect the game-thread resume message once input frames resume. An indefinitely stalled queue, repeated wakeups with no progress, a hang or a crash fails the run.
2. Change race, sex, preset and body sliders. Switch between preview and player, cancel once, then apply. Check the head, colors and body. Open Sculpt ten times, including once after a head change. Test mask, mirror, wireframe, undo, redo and history jump. A previous actor's image must never flash on a replacement head.
3. Enable the optional masters on a separate disposable copy of a compatible original save. Check the load-order map, SKEE import counts, both running quests, OBody v5 and power or key activation. Check a previously assigned NPC, a newly seen NPC and an actor with no preset. A marker with value zero must still be present. Inspect appearance after a cell change and after equipping and unequipping clothing.
4. Test ordinary studded gloves, a pair of first-person gloves and an amulet with competing BODYTRI tags if available. Alternate cameras and replace the item repeatedly. Look for gaps at the hands and cuffs. Check that unrelated actors do not change. Capture the object name for any unresolved owner. Dynamic mesh writes by another plugin must cause a safe skip or refresh. Check with FSMP and CBPC enabled.
5. Give a node two owners, remove the last component of one and query both names and keys. The now-empty owner must still be listed. Removing the entire owner must remove its key. With the slot empty, equip and remove armor, change cells and repeat the queries. Check a real XPMSSE weapon style change on player and NPC.
6. Save to a new slot and wait for the matching co-save. Exit fully, restart, load that same pair and check appearance, quest state, OBody, overlays, destinations and clothing. Confirm a backend load, with no second SKEE import for this pair. Then return to the main menu, start New Game in the same process and quit. Check the Windows application log for hangs. Preserve the original pair on failure.
7. Repeat on each runtime and on a clean profile without either optional master. A mod with a hard master must be tested separately with the matching full ESP. Record the exact game, SKSE, Address Library and client versions, and distinguish an unrun step from a pass.

## 0.16.0 offline checks

### Existing save and logs

The 0.15.0 import began with 82,243 keyed body values on 989 actors, including 34,276 zero values, 1,856 empty morph names and 825 appearance records. Before comparing, the checker remapped the earlier IDs into the actual session order. All 82,243 body values matched the first autosave. It added 815 values. The imported player had no changes to populated appearance properties or body values. Empty registrations or their order differed. The 11 removed and six added populated NPC properties were all XPMSSE weapon or shield scales. A later autosave contained 87,345 body values. It retained 82,220 unchanged and added 5,125. The other 23 were cleared `OClothe` entries for one NPC. The morph names remained registered.

The installed XPMSSE effect explicitly cleans five weapon or shield nodes in third person for both sexes. OBody has a separate clothing-key removal method. Those behaviors are consistent with the observed changes. The co-saves cannot show exactly which code made each change. The manual save at 00:49:20 UTC had 89,388 keyed values on 1,073 actors, 1,892 empty names and 724 appearances. All 728 ORMB records were stable through an in-memory save, reload and re-save. Compared with the original, 82,197 body values were identical and 7,191 were new. Two NPCs each had 23 OClothe adjustments cleared, including nine zeros. Their OBody and XPMSE.esp keys remained. No player body, populated appearance, item or pending attachment change was found. Empty transform registrations differed. The original manual pair and new manual pair were both present after exit.

The session recorded 935 GPU updates and four skips for competing BODYTRI paths on two NPCs. Both also logged studded boots, but the conflicting object path was absent from the log. Windows had no matching Skyrim application error or hang report by 00:50 UTC. The actual exit path was not observed. The [next session](#existing-character-on-0160) reloaded this manual save in 0.16.0.

Run the [read-only comparison](README.md#read-only-save-comparison) with a matching source and later slot. Check identity of the underlying character and load order before interpreting counts. The new tests generate independent containers and check ambiguous or missing mappings, truncation, body names, player changes and unchanged input bytes and write times. The 0.16.0 checker retains empty nodes that earlier versions discarded. Apparent counts of changed registrations can therefore vary with checker version.

### Repeatable offline integration tests

```powershell
python -B tools/check_runtime.py "path/to/Data/SKSE/Plugins"
python -B tools/check_addons.py --engine "path/to/Data/Scripts" --engine-archive "path/to/Data/Skyrim - Misc.bsa" --folder "path/to/Data/Scripts" --replay
python -B tools/check_body_assets.py --data "path/to/Data" --checker build/core/MorphAssetCheck.exe --declared-targets --view third --output build/mesh-report.json "path/to/test.nif"
```

Use trusted client scripts and a current plugin build. Supply client archives with `--archive` and check staged variants in a separate run with `--staging`. These commands read the inputs and write any requested report in the workspace. They do not deploy assets.

- The active sample covered 2,276 PEX files including a UIExtensions archive. Nineteen clients used 126 direct calls across 24 methods. Eight simulated flows included the indirect XPMSSE weapon effect. The v5 harness checked 286 writes from the 3BA and HIMBO sliders and OBody marker. The separate staged scan covered 21,953 PEX files, 20 clients, 131 call sites, nine flows and 423 writes including the alternate CBBE script.
- The deployed assets passed for 20 body meshes, 22 prisoner clothing meshes, 22 Nightingale meshes, 32 TNG meshes and 16 files with dual BODYTRI paths. All 160 declared shape targets passed. Six additional Nightingale children had no matching TRI shape and still fail the stricter all-children test. TNG in isolation had 20 complete passes, eight incomplete mappings and four missing external resources. The deployed files differed from staging in 22 cases.
- D3D11 WARP tests exercised 512 Sculpt lifecycles and a changed head. The offline graphics checks covered 366 paint textures, eight overlay templates and 30 shader source or compiled inputs. Separate FaceGen tests round-tripped 98 skinned shapes and checked eight NPC tint conversions. No game visual result is implied.
- Address Library checks resolved all 20 direct and supporting IDs examined for 1.6.640, 1.6.659, 1.6.1170, 1.6.1179 and 1.7.104. They check the data files. A successful lookup cannot validate a calling convention, object layout or game behavior.

## 0.15.0 startup and save checks

### What happened in 0.14.0

On 21 December 2026 the 23:15 UTC launch used Skyrim 1.7.104. All 15 inspected installation files matched. The process had no open RaceMenu archive or original SKEE module. OBody connected to version 5, the compatibility quests ran and 259 keyed body values and one appearance loaded. Windows recorded application hang 1002 at 23:18:10 UTC. The user was quitting or restarting.

The next launch began at 23:18:12. OBody reported New Game at 23:19:16.652. The last backend entry at 23:19:19.682 showed the two quests running. The editor had not appeared. Repeated Magelight samples of the main thread showed a Windows wait with SkyrimSE+60EBB1 in the stack. The last sample reported a 51,767 ms stall. Windows recorded another application hang at 23:21:06. There was no worker stack or dump proving who held the wait. This evidence cannot identify the responsible plugin.

With the main thread check held false, the original override dispatcher submitted 4,097 tasks over 4,096 executions, applied nothing and still had one task pending. The 0.15.0 dispatcher submitted one, ran one, applied once and left none pending. [SKSE's task loop](https://github.com/ianpatt/skse64/blob/master/skse64/Hooks_Threads.cpp) can drain newly enqueued work in the same pass. The regression demonstrates a possible freeze mechanism. The two 0.15.0 sessions above did not reproduce the reported hang. Neither establishes causation.

### Offline save checks

The 0.15.0 scan ran the transactional importer on 783 distinct original payloads representing 917 complete original sections. It identified six truncated containers and 162 without an appearance provider. An earlier run also passed a backend save with 259 keyed values. No original files were changed. The dry run uses saved IDs. The remapping tests use controlled form resolvers. No available SKSE section contained an original suspended attach or detach sample.

### Manual checks in order

1. Use the 0.15.0 main package and matching optional masters if needed. Keep the original archive and DLL disabled. Check the version in the fresh backend log. Start **New Game** from a fresh process and wait for the character editor. If it hangs, preserve the latest backend, SKSE, OBody and stall logs before restarting. Record the last visible screen and the time.
2. Check the loading menu and RaceSex Menu log entries and the movie binding. Once play starts, look for one first-cell handoff and a completed visible actor scan. Some starting sequences attach the player only after character creation. Confirm OBody, the custom hair entry, light toggle, tint slots, Sculpt and node scales. Save to a fresh slot and quit normally.
3. In a fresh process reload the new slot. Confirm the serialized counts and visible edits. Return to the main menu, start another game and exit. Separately load a copy of a prior backend save, confirm its appearance and quit or restart. Check for hangs on each transition.
4. On a copied original save with old quest fields, inspect the SKEE import and omission counts. Test the color, eye, hair, paint and node controls. Check a full and a light master remap. Save to a different slot, then reload and confirm ORMB precedence and no duplicate restoration. Test each optional master with a real dependent.
5. With an instrumented client, save during both latent mesh operations. Verify a single result on a waiting stack, a delayed skeleton, a removed target and a second save before dispatch. Check the two registered object readers in the log. A legacy record containing only old addresses cannot restore the names.

## Archive provenance

The 21 December 2026 investigation used the running game and read-only filesystem checks. Times are UTC. The installation check first flagged a matching archive next to an enabled ESP. It did not identify the package.

- Vortex recorded removal of RaceMenu Anniversary Edition 0.5.0.0 beta 7 at 16:50:59, deployment of `Faster Archives - Repacked` at 16:51:12 and deployment of backend 0.1.0 at 16:51:18. The repacker's `vortex-sources.txt` records the former source. Its `repack.log` recorded 20 re-encoded entries on 12 December.
- The Vortex deployment manifest attributed `Data/RaceMenu.bsa` to `Faster Archives - Repacked`. The deployed and staged names were NTFS hard links to one 16,720,048-byte file with SHA-256 `004d2fb1b745172a7828ac8292d66253098dd44bcf5552e8e3b7f5929d321a89`. All 629 decompressed entries matched the beta 7 download by path and SHA-256. Downloads, backups and reference source were outside the active deployment.
- During the 0.9.0 run, `FasterArchives.log` marked the archive repacked. After save load and menu entry at 20:42, `SkyrimSE.exe` held the deployed file open. `OpenRaceMenuBackend.log` reported 182 TRI hosts and 221 face sliders. An in-memory inventory of 137 Data archives and the loose files reproduced those counts for a female Nord. Omitting the repack in that calculation yielded 164 hosts and 83 sliders. This was a comparison of inputs, without changing the game or performing a second launch.
- The active ESPs came from the optional masters ZIP. Six loose scripts came from the main ZIP and the loose menu from OpenRaceMenu. The archive also contains scripts and menus. The morph evidence does not establish that any archived script or menu overrode a loose file. The running process had no `skee64.dll`. The `skee` registration in `skse64.log` came from `OpenRaceMenuNative.dll`.

### After the user removed the repack

Vortex recorded removal of the repack at 20:44:20 UTC. The fresh deployment manifest at 20:47:48 had no `RaceMenu.bsa`, `RaceMenuPlugin.bsa` or `skee64.dll` entry. The Data and staging archive paths were absent. All 14 runtime and compatibility files matched the 0.9.0 packages with both ESPs enabled. The checker reported zero warnings and errors across 143 plugin headers. The 136 remaining BSAs and loose inputs yielded 164 TRI hosts and 83 female Nord sliders offline. Skyrim was closed during this check.

A subsequent start stopped at Faster Archives' repacking handoff at 21:30:26. The previous backend warning then remained in the old log. The user's next launch started at 21:40:27. At 21:44:13 Skyrim had 133 of the 136 Data archives open. The three inactive archives agreed with the Faster Archives count. No RaceMenu archive appeared in Data, the deployment manifest, staging, open files or the new log. The original DLL was absent. The 0.11.0 file check matched all 14 files. SKSE identified the companion as `skee` and the backend found both masters. Both quests reported running at 21:44:47.

The fresh 0.11.0 catalog reported 50 races and 165 hosts after template inheritance and host aliases. A separate read of the archive and loose source definitions found 20 explicit races and 164 explicit hosts. These are different stages of the catalog. The menu published 83 face sliders at 21:45:47 and 21:46:09 and the Sculpt editor opened at 21:46:16. The independent count of 83 matched this session. A 21:47:25 save contained 754 offsets on the 996-vertex player face. An offline replay changed 113,927 pixels on clear and restored the full frame on undo.

## Manual acceptance sequence

1. Verify the deployed files against the two matching archives using the read-only checker. Start via SKSE with Address Library for the exact runtime. Record the runtime, SKSE, backend and tested mod versions. Check the plugin log, OpenRaceMenu.log, skse64.log and OBody.log where applicable.
2. Create a character, switch race and sex, move native and custom sliders and restore a new preset. Inspect the preview actor independently. Cancel a preview and confirm the player remains unchanged.
3. Open and close Sculpt ten times. Verify that the display updates, gestures and the brush align, masks stay separate from geometry, clear and undo work, and an edit survives a save, return to the main menu and reload. Start a new game after loading.
4. Equip two items with different heel offsets in turn. Combine one with a scale mod, replace the shoes, unequip and change cells. Compare root position, node count and independent transform keys in first and third person. Repeat on an NPC and both sexes. Check a custom XPMSSE skeleton and an EXTN attachment.
5. Use OBody with a BodySlide preset. Swap equipment, test hands, feet and clothing, change view, save, reload and verify values including zero markers. Check clipping, color, lighting and physics on both the selected and a nearby unmodified actor.
6. Try a tattoo, a spell overlay and a dye. Change equipment, test the opposite perspective and reset the item. Confirm that another actor wearing the same mesh is unaffected.
7. Export a head and face tint under a new name. Check the neck seam and materials on a disposable unique NPC. Preserve the previous files and inspect the result with a separate NIF viewer.
8. Use copies of original SKEE saves with a changed load order, a missing optional dependency and a light plugin. Inspect the migration counts, save to a new slot, reload and verify that ORMB takes priority. Test a suspended AttachMesh and DetachMesh call with a client tracking stack completion.
9. Test optional masters with a real hard dependency and inspect quest initialization, aliases and control behavior. Confirm an unmodified profile without these masters still works with the native OBody client.
10. Repeat the minimum create, Sculpt, OBody, load and exit checks separately on AE 1.6.640, AE 1.6.1170, 1.7.104 and the supported GOG runtime with matching dependencies. Record unavailable environments explicitly.

After a failure, retain the logs, reproduction steps, and any crash report from the test profile. Roll back by disabling the candidate and restoring the previous mod set and the untouched pair of save files.

## Equipment milestone 0.9.0

These additional checks are pending on a disposable profile.

1. With default settings and no footwear, measure the position of NPC relative to its parent. Take note of any XPMSSE or NiOverride keys already present. An empty-key query should return the original local pose from the template.
2. Equip an item with HH_OFFSET. The 3.75-unit and 9.6-unit samples are useful if installed. Look for a transition from zero to one binding on the relevant skeleton. Confirm the key named `internal` gives the right local Z. Replace the shoes and check the new value replaces the old one.
3. Add a second item affecting the same node, remove it and verify the first item's effect returns. Rotate or animate the actor, change cells, rebuild 3D, unequip and check that neither the offset nor another mod's scale has accumulated. Confirm existing keys remain intact and a newly saved preset omits `internal`.
4. Use a compatible EXTN mesh with an observable auxiliary bone. Re-equip several times and count one owned extension on the target. Remove the item. Confirm the extension disappears and pre-existing children remain. Repeat with a missing template. Confirm a diagnostic and no crash.
5. Check first-person camera transitions, a male and female NPC, an NPC in another cell, character creation and load from the main menu. Verify the correct gender and view in equipment diagnostics. Set `bEnableEquippableTransforms=0` on the test profile, restart and verify the same shoes no longer contribute an automatic transform.
6. With a test movie, call UndoAction and RedoAction with no arguments at the beginning, after editing and at the history boundaries. Confirm the history selection, visible geometry and live head agree. A failed operation should return -1. Use GoToAction to test seeking past both bounds.

See the matching `-tests.md` report alongside the ZIPs for automated results. These offline results do not cover the above engine checks.

## Body and geometry milestone 0.10.0

1. Check for a Data archive and any separately deployed repack before starting. Use the matching 0.10.0 ZIPs. Confirm the new backend version and check the actual morph library in the log. A different race, sex or set of assets changes the expected sliders.
2. With OBody enabled, change outfits twice and restore the original preset. Verify both the wearer and a nearby actor using the same outfit. Inspect shoulders, wrists, neck and UV seams in both views. Check for skipped mesh diagnostics and confirm there are no growing offsets or changes to the second actor.
3. In a separate test profile with BodyGen files and no OBody, check a direct assignment, a female-only race selector, two required factions, a leveled list, an inherited face and an excluded child. Confirm reloading preserves assigned keys. In a profile with OBody installed the log should report automatic distribution disabled.
4. Test a face using a tangent-space normal map. Edit, undo and reset a slider, open and close Sculpt and replace the head part. Inspect the lighting after a frame and after a save and reload. A model-space mesh without normal channels exercises a different path.
5. Compare the defaults and disabled values for `bBodyMorphGPUCopy` and `bBodyMorphRebind` under `[General]`, and `bEnableBodyNormalRecalculate`, `bEnableFaceNormalRecalculate` and `bEnableTangentSpaceCorrection` under `[Features]`. These switches default to enabled. Rebinding shares a newly allocated buffer inside one private partition copy. GPU copying applies between distinct buffers.
6. Repeat a body edit while FSMP or CBPC is active. Confirm a competing dynamic write is skipped, the engine stays responsive, and removing the equipment releases the tracked shape.

The offline tools accept user-supplied files. `tools/check_body_assets.py` uses `MorphAssetCheck`. For a loose SSE head run `python -B tools/check_head_streams.py --checker build/core/SkinStreamTests.exe --legacy-checker build/plugin/HeadFilesTests.exe "<mesh.nif>"`. The optional legacy checker uses a separate import/export path.

## Configuration milestone 0.11.0

1. Use the commented defaults on a clean test profile. Check the log for the three configuration file flags. Confirm the independent backend registers with OBody, both optional quests remain available if installed and the repacked BSA warning stays absent.
2. Set three distinct valid scale modes in the three profile INIs, restart and check that the final file wins. Clear the last value and verify fallback. Change one unrelated setting in the first file to confirm inheritance.
3. Check normal and spell slots per region, face overlays disabled and enabled, a custom default texture and alpha threshold. Exercise explicit NPC enrollment with player-only enabled.
4. Apply different dye colors to two copies of the same armor. Alternate selections in inventory, a container and barter. Check the undyed copy and the equipped actor after closing each menu. Repeat with inventory tinting off. Dye editing should stay available.
5. Use a hair item with slot mask 2050 and a hair tint shader. Change hair color and an XML skin mask, then verify both the selected actor and a second actor with the same equipment.
6. Open and close Sculpt at least ten times at default size. Repeat with width 768, height 768 and FOV 60, then a rectangular resolution. Verify selection along the outline, mirror position, cursor and ring switches, a negative pan speed, undo, redo and save/reload.
7. Test slider interval and multiplier on a continuous slider and a preset slider. Compare a compatible template race with one using a different TRI count. Check female and male parts and repeated race changes.
8. Export a skinned head with each bind setting. Confirm reopening preserves geometry. Compare a unique NPC face after disable/enable and a cell transition. Check the neck seam and material in game.
9. Compare immediate and deferred updates, both values of parallel morphing, and two retention budgets with the same OBody actor population. Check for a repeated TRI load on idle actors and any change in marker keys.
10. Use early registration only for a client that requests interfaces before PostLoad. Check that the later default path still registers each provider once.

## 0.12.0 menu and FaceGen checks

1. Use the 0.12.0 ZIPs on the disposable profile. Check the current startup timestamp. Open the menu, change a hair or eye part using filters, rotate and reset the preview and confirm that the character heading is unchanged after closing.
2. Open Sculpt repeatedly on a stock face and an available high-poly face. Check cursor placement, visibility, wire colors, masks and locks. Use a mirrored Inflate stroke across a seam and Smooth near a boundary. Check a single action per stroke and correct part labels. Try undo, redo, selecting the opening state and branching. Close and immediately reopen. No old row should appear.
3. Save to a new JSON preset. Change the character and apply it. Verify the body, custom morph and tint details. With a compatible test movie, also call SavePreset with false and read the resulting binary slot with false. Check its representable fields and expect the legacy omissions.
4. Export a new name and wait for the actual file result in the log. Inspect both NIF and DDS, the face texture link, bone palette and neck deformation. Try a deliberate mismatch on a separate fixture. Check that no partial files are produced.
5. Import a known matching NIF, skip one part and mask a few vertices. Verify both the result and undo. Check that a reversed or unrelated triangle list leaves all selected parts unchanged. A matching count alone should never be relied on.
6. Use a disposable unique NPC and an isolated output mod for FaceGen testing. Compare face color, neck movement, alpha, brows and hair before and after a cell transition. Confirm the original export stays unchanged. Record the runtime, GPU and optional assets used.

## Development checks for native attachments

Run `ctest --preset plugin -R "AttachmentHost|AttachmentJobs|DelayHost|ServicesHost"`. Repeat with `plugin-debug`. AttachmentHost is available from 0.17.3. The independent MSVC client queries Attachment v1 by name and calls the four public methods. The production provider runs against a simulated hierarchy. The separate rig and delay tests cover bone identity and suspended operations.

The original cleanup reproduced the loss of a newer attachment after a deferred reset. The revised client passed 1,024 worker resets per configuration across two actors and two views. A newer same-name group survived with either replace flag, a different older group disappeared and unrelated children remained. It also checked rejected holder and group insertion, interrupted activation, filter bounds, short errors, wrong-thread calls, nested replacement and removal, unloading and a second world.

For a live test, attach a weighted pair and a rigid part in each supported view. Verify the filtered shapes and bones outside NPC Root. Replace one group while a previous cleanup waits. Observe it after a frame and after a cell change. Remove the named mesh and confirm an unrelated sibling survives. Repeat with an invalid NIF and check the old mesh. Verify the latent return separately on a disposable save.

ServicesHost exercises all 39 entries in the combined update, command, preset, face morph and tag client with an additional BodyMorph provider. Both profiles passed 1,024 rounds. The fixture substitutes game forms, scene operations and preset file actions. Its results establish selected callback and dispatch behavior only.

## Development checks for the native transform client

Run `ctest --test-dir build/plugin -R "^(TransformHost|TransformReplay|TransformMath|TransformRecords)$" --output-on-failure` and repeat in `build/plugin-debug`. The x64 client declares its own interface and passes a record cursor to the production NiTransform implementation in a test DLL. It covers all 26 methods, 1,024 two-actor round trips, truncated data in all three versions, reentrant removal during enumeration, missing IDs and selective component writes. Actor resolution, base poses, storage and queued update delivery use test services.

Run `build/plugin/TransformHost.exe --cosave path/to/file.skse` for a read-only replay. It takes the actor transform lists from ORMB LOOK records, omits transient equipment registrations and generates private STTB and ACTM trees for versions 1 through 3 in memory. Each native load must consume just one actor. Saving again must reproduce the generated bytes exactly. This tests the native codec and cursor. It does not compare the generated trees to original SKEE bytes or test a live SKSE callback.

| Co-save | LOOK | Actors with transforms | Nodes | Owner registrations | Scale values | Node destinations |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Save 1 | 1 | 0 | 0 | 0 | 0 | 0 |
| Save 48 | 724 | 723 | 6,921 | 6,924 | 14 | 2 |
| Save 54 | 1,113 | 1,104 | 11,377 | 11,382 | 13 | 2 |

All three input hashes matched before and after the replay. Check XPMSSE in Skyrim on a disposable save. Change a weapon scale and its placement in each view. Call the native reference clear, then request a node update. Check the Papyrus wrapper separately, since it issues that update itself. Verify another actor remains unchanged and check the result after unequipping and reloading.

## Development checks for equipment masks

The game task now scans the actor's current biped in each available view. Armor can supply embedded or XML masks when its worn extra data is absent. Only a unique worn instance can contribute stored changes. The fallback creates no inventory record and no dye menu entry. Portable Dyes checks 2,048 equipment changes, a first-person-only biped, repeated slots, conflicting IDs and models, a foreign actor, a detached part, stale parents and a cycle.

The native tint fixture covers immediate previews, live parts with no scene parent, an opposite view and a slot removed during notification. A client that calls ApplyMasks from a worker must supply a current equipped part or live scene. In a disposable in-game test, swap the item or switch perspectives between the request and its delivery. A replacement must not receive an old color or a callback reporting the old texture. Repeat the same update on the new item and verify that it still works.

The rank lookup and color lookup are separate calls. Dyes transfers the item between those calls and checks the stale identity cannot read the new owner's data. Configuration exercises 32 combinations of attachment handling, hair tint, tangent correction, overlay enablement and player-only visibility. Materials tracks 4,096 synthetic unload cycles including overlapping scene maps, rejected inserts, queued tickets, deferred destruction and a concurrent reader. The simulations do not perform engine unloads.

On a test profile, equip an armor with an embedded mask before it has a custom dye. Check default colors on the player and an NPC, including skin and hair channels. Give the player two copies with different saved dyes. Switch them, check both perspectives, trade one to a second actor and reset. A missing or ambiguous instance should show the default mask. A plain garment should not acquire another instance's dye. Check for unintended new inventory IDs and visible color changes on the other actor.

Repeat with hair tint and tangent correction off and overlays restricted to the player. With attachment handling enabled, verify that an NPC still gets its armor masks. Give an otherwise unmodified NPC only a temporary material or native overlay. Leave its cell, wait for unload and return. Check that the old material is gone, that no other actor inherits it and that the new gear has the right defaults.

## Development checks for compatibility masters and paints

- The 26 December header scan identified 231 plugin files in Data. Of these, 148 names were enabled explicitly in the profile. A separate staging scan read 176 files. Downloads contained 340 headers in ZIP files and 746 nonempty plugin files in 7z and RAR archives. Directory names ending in an ESP or ESM extension are excluded. These are separate observations that can include copies of the same file. No third-party plugin in those samples listed either compatibility ESP in its TES4 masters. OBody's runtime dependency is a separate contract. Testing actual hard-dependent quests is still open.
- Ran the beta 7 and independent scale quest bytecode with test services in eight combinations of sex, node presence and stored scale. The 5, 14 or 20 control lists matched in order, callback, category, limits, increment, current value, add, clear and update requests. Display labels are independently authored.
- The two reference quests request 120 base textures and four optional marks. The development catalog checks only paths missing from the existing paint list and caches the DDS checks for the session. At the 4,096-row limit a supplied stock hair readback entry replaces the last optional row. An absent file leaves all rows in place. The local Data sample and 138 BSA directories supplied 117 of those base paths and none of the four optional ones. The remaining three female Breton variants and four optional marks were absent. Both Windows builds passed ten path comparisons each using an empty catalog, complete base paths, optional paths, local paths and both sets together, with and without the second quest.
- On the first editor open, check for stalls, a single hair readback and deduplicated entries across race changes. Check the stock paints and the second quest with and without separately supplied optional assets. The four optional textures from the old package are not distributed.

## Development checks for Papyrus clients

- Run `python -B tools/check_scripts.py build/plugin/scripts` with an optional `--reference` directory of the six 0.5.0.0 scripts. Check the levels 8 for NiOverride, 4 for CharGen and 7 for RaceMenuBase. For beta 7 the comparison includes 59 literal return values and all 190 native declarations. Test an older NiOverride getter and an absent menu handler as negative controls.
- Use the [offline commands](#repeatable-offline-integration-tests) with `--build build/plugin --archive "path/to/Data/UIExtensions.bsa"`. For staging, replace the folder and client archive with `--staging "path/to/staged/mods"`. Keep both engine options. Repeat with the Debug build. Use only trusted PEX. The named-state test calls the selected entry with unrelated game services stubbed.
- Both configurations passed 20 scenarios for 19 clients among 2,287 deployed scripts, with 126 direct call sites across 24 methods and 286 native morph writes. Staging passed 21 scenarios among 21,972 scripts, 20 clients, 131 sites, 24 methods and 423 writes. The extra scenario in each run pairs a weapon effect with its own library. These numbers measure selected paths. Each variant runs separately.
- With a disposable profile, verify a client that checks NiOverride level 7 or later. Confirm the camera settings, both weapon perspectives and unchanged node offsets after a reset. Open the external cosmetic menu on a second actor, request categories, return to the player and check that no duplicate entries appear. Open and close the dye menu repeatedly, checking memory and both items' colors.

## Development checks for the override client

Run `ctest --test-dir build/plugin -R "^(OverrideHost|OverlayHost)$" --output-on-failure` and repeat in `build/plugin-debug`. The client calls all 39 entries through the public Override v2 declaration and an independent attachment base at +8 bytes. The DLL uses the production dispatcher, property lists and appearance codec with fake actor pointers. The 1,024 memory reloads check that a stored opacity of 0.25 survives while temporary values of 0.625 disappear. The host also tests all five variant types, a runtime texture with no form, a refused path, first-person and third-person settings, sex and actor isolation, and removal by owner, item, add-on, node and slot. A simulated attachment with masks `0x188` and `0x408` forwards a skin mask of `0x008` after the armor request. Four partial matches are rejected. Materials checks 3,840 nonzero four-bit mask combinations plus zero and high-bit cases. It distinguishes the single armor key, repeated mesh names and a group with an unrelated child.

For the corresponding in-game test use a disposable profile. Set persistent and temporary values on a named armor node and skin. Compare before and after reload, including first-person arms. Check a second NPC with the same armor. In the game test, also verify the private lighting and effect materials and a standalone branch with no actor parent for immediate application. For a deferred request, remove the item before delivery and check the replacement stays unchanged. Test a one-shape model using the empty key and a multi-shape model with two identically named sleeves. These operations need actual renderer and equipment events.

## Development checks for the overlay client

Run `ctest --test-dir build/plugin -R "^OverlayHost$" --output-on-failure` and repeat in `build/plugin-debug`. This separate x64 executable uses the original public header and an independent declaration of the extra slots. It checks all 25 overlay calls, the attachment observer at +8 bytes, normal and magic counts and format strings, player and NPC membership, clearing, immediate flags, masks, both roots and default texture identity. A test DLL links the production provider to an instrumented scene adapter. The host checks 2,048 replacements of a pending callback, same-node recursion, cross-thread unregister, nested installs up to 16, and a callback that throws. A listener that removes an installation stops later listeners for that mesh. A new installation then reaches them. Materials also tests 1,024 refused and successful mesh replacements, including reparenting. These tests do not render or attach real nodes.

For a live check, change outfits while wearing a body paint and a hand overlay. Reset the overlays before reopening the menu. Check the new outfit's textures in both cameras and verify the face, hand, body and foot slots. With an instrumented native client, have the first listener uninstall a prepared overlay. Check that a second listener receives only a later, valid installation. Move a disposable overlay to a different parent and verify that cleanup leaves the adopted mesh in place.

With a test plugin in game, register two named callbacks. In the first, remove the second and register it again. Confirm the second starts on the next notification. Verify each notification sees an unattached prepared node, first-person and third-person roots stay distinct and a removed target is never attached afterward. Verify the player-only setting on a unique NPC before and after opting in.

## Development checks for overlay materials

Run `ctest --test-dir build/plugin -R "^(HeadFiles|Materials|OverlayBytes|OverlayLighting|OverlayControllers|RuntimeLibraries)$" --output-on-failure` and repeat in `build/plugin-debug`. Check a local template with `HeadFilesTests --overlay-flags` on binary standard input. The output adds material type, receive and cast shadow bits before the alpha values. The eight inactive b7 download templates all used skin tint and both shadow bits. Normal templates had flags 4845 and threshold 0. Magic templates had flags 4844, threshold 128, frequency 8 and a value of 0.5 at time 5. Both builds matched independent byte inspection. Synthetic cases cover 16 combinations of lighting type and shadow bits, key 7 conversion and 1,024 shader binding cycles with rejection, exceptions and intervening writes.

For the optional archive test use `python -B tools/inspect_overlay.py build/plugin/HeadFilesTests.exe "PATH/Skyrim - Meshes0.bsa" "PATH/Skyrim - Meshes1.bsa"` with Python 3.10 or newer and the `lz4` package. It places each isolated effect record in a synthetic scene, checks the emitted NIF independently and discards the result in memory. Both builds passed all 1,795 records in the effects directory of 580 local meshes. The 387 empty source paths used the blank overlay. Controller links for this test belong to the synthetic mesh. The [effect variable definitions](https://github.com/niftools/nifxml/blob/develop/nif.xml#L1358-L1375) supply the numeric selectors. These counts establish byte and conversion coverage. They do not count in-game overlays.

In a disposable profile, use separate normal and spell slots with standard, FaceGen, hair, skin and effect materials. Verify face and body coloring, both shadow flags, a key 7 tint change, and the effect's color, falloff and animated UVs. Switch equipment and reset the diffuse slot. Confirm the source character and a second actor retain their original materials. Check that failed setup keeps the preceding material and that reload and removal free only owned nodes. Confirm the test with both high and low alpha settings.

## Development checks for remapped FaceGen bones

Run `ctest --test-dir build/plugin -R "^(HeadFiles|FaceGenBytes)$" --output-on-failure` and repeat in `build/plugin-debug`. The synthetic source uses posed, nested head and spine nodes, two extraneous branches and a nonzero neck bind. Both the dynamic and static skinned variants must retain geometry, weights, bone flags, skin bindings, shader values and alpha. The raw block reader checks that the new bones have identity transforms and no controllers or children. Use `python -B tools/inspect_facegen.py --round-trip build/plugin/HeadFilesTests.exe path/to/head.nif` for an additional local template.

| Input group | Passed | Refused | Simulated NPC conversions |
| --- | ---: | ---: | ---: |
| High Poly Head archive and three loose parts | 98 | 0 | 8 |
| Additional loose head parts | 24 | 0 | 11 |
| Stock archived head, eye, mouth and brow files | 36 | 0 | 7 |
| Loose hair files | 325 | 4 | 0 |

The accepted cases contain 484 shapes, 1,104,903 vertices, 281,480 multi-bone vertices and 726 partitions. Counts include archive and loose variants. Three rejected hair inputs lacked lighting materials. The fourth used 15 vertices with no bone weights out of 6,097. These are offline conversions with no writes to the game. For a live test repeat steps 4–6 above using a multi-bone neck, compare bone movement during animation and confirm eye gloss in both interior and exterior lighting.

## Development checks for external character loads

Run the `Characters` and `PresetFiles` suites in each build. The temporary fixture blocks a tint destination, rejects the target after both files are visible, throws from a simulated engine call and replaces a file from outside the transaction. It checks first installation, prior contents, a hard-linked staging copy, a nested install or deletion and an unrelated slot write. A rejected target should remove new files or restore preceding files and links when the published bytes are unchanged.

In a disposable profile with an isolated FaceGen output folder and a unique test NPC, record the NPC's original race and appearance. Run `CharGen.LoadExternalCharacterEx` with a validated export and a **different** target race. First use a fixture whose tint destination is blocked. Expect failure without a race change or a new mesh. Then test a writable pair and verify the race and face in game, including after a cell change. Do not use a personal save or real staged output for a failure test.

## Development checks for temporarily missing head parts

An early editor refresh can see the selected head parts before their shapes or vertex data are available. The development build keeps the previous numerical positions for the same NPC, race, sex, part and morph file while releasing the old engine references. It forgets deselected parts. For a matched editor entry it can recheck missing shapes on at most eight existing game pulses over 2.5 seconds. It uses the current appearance and never reimports a preset in these checks.

The first refresh can also show other parts before any layer has been applied. A new regression exposed a missed retry for a custom slider with no Sculpt data when only hair and eyes had geometry. The Face test checks a matching extension, a direct host, a match with different case and separators, unrelated sliders and unrelated Sculpt hosts. No extra TRI reads are requested for already available shapes or regular gameplay updates.

The Face test alternates original and previously edited copies across 1,024 gaps. It checks that a replaced part, NPC, host, race or sex cannot inherit a different face. The Menu test exercises 1,024 sessions with cancellation, delayed replies and a hair-color readback. In the separate local replay both Debug and Release used a deployed 996-vertex head and all 612 saved offsets. Each passed 1,024 gaps and the previous image and undo comparisons. The missing frames are simulated.

On a disposable save, enter from first person and from third person. If the log reports `Editor entry waiting for selected face geometry`, look for the later availability message. Compare the face after it settles. Repeat while changing a slider immediately, then with a new preset. Confirm that no old edits are restored over the new choice. Check leaving the menu during a delayed refresh and starting a different character. The installation checker reports an interrupted check separately from a recorded failure.

## Development checks for the OBody client

Run `ctest --test-dir build/plugin -R "^(BodyHost|BodySharedHost|BodyReplay)$" --output-on-failure` and repeat in `build/plugin-debug`. Each x64 host uses the OBody NG 5.3.0 declaration to query the production interface map in a separate test DLL. It copies morphs with nested visitors, removes specific owners, preserves an empty name and a zero marker, checks weight and attachment calls, and reloads a memory snapshot through the production codec. Each run performs 1,024 cycles. Engine objects are opaque test tokens. The body shape callback checks dispatch and reentrant lookup only.

An additional extension returns a vector of cached names. A first test freeing that vector across separate static debug heaps triggered a runtime assertion. The static Debug fixture now destroys the returned object in its allocating DLL using a test-only helper. The shared-runtime client calls the same extra method and destroys the vector in the caller. The static Release client also passed with ordinary caller destruction. No test helper is exported by the game DLLs.

For optional local evidence run `BodyHost.exe --cosave path/to/file.skse` and repeat with `BodySharedHost.exe`. Only the backend BODY and BNAM records are checked for byte equality. Original SKEE imports and load-order changes use the separate CosaveCheck utility. The four local replays across both clients and both build types returned these counts. Each input hash stayed the same.

| Save | Actors | Keyed values | Player values | OBody owner | Zero values |
| --- | ---: | ---: | ---: | ---: | ---: |
| 1 | 1 | 308 | 308 | 93 | 170 |
| 48 | 1,073 | 89,388 | 325 | 40,274 | 37,181 |
| 54 | 1,370 | 113,682 | 325 | 50,389 | 47,720 |

In Skyrim check actual assignment and refitting on the disposable character and two NPCs. Preview and cancel a preset, wear and remove fitted clothes, reload, and check both views. Confirm that unrelated owners and blacklist markers survive. Compare the matching co-saves separately from the visual result.

## Development checks for native item and tint clients

Run `ctest --test-dir build/plugin -R "^(ItemHost|TintHost)$" --output-on-failure` and repeat in `build/plugin-debug`. Both tests use standalone client executables and provider DLLs. Only the tests load those DLLs. Neither fixture creates game objects.

ItemHost checks the primary ItemData v3 calls and both secondary observers over 2,048 transfers and removals. It uses a mismatched object, a valid transfer, duplicate events, reads after transfer and clears. MSVC x64 placed the UID event sink at byte 8 and the armor observer at byte 16 in both profiles. TintHost checks the v0 table, both observers, mask mapping, visitors, string hashes, reentrant callbacks and borrowed attributes for 2,048 calls. The texture and shape pointers are null in the ABI fixture. The separate graphics tests exercise images.

In a disposable session use two copies of the same armor with different marks and a third, unrelated item. Record each UID event's old and new owner, both UIDs and object ID. Verify whether the object ID is the base form during a trade, drop and pick-up. Confirm the marks follow the right copies on both actors, in both views and after reload. Listen for `NiOverride_Internal_EraseUID` when a marked instance is destroyed. Check a single notification with the old UID and the correct base form. A transfer must not emit an erase event. Check a real attachment, an actual tint callback and an immediate return to the main menu separately.

## Development checks for selective dye updates

Use an item with masks in at least two texture slots. Change a skin-linked channel while keeping a previously colored hair-linked channel. Request a missing mask on the changed slot and a working color on a third slot. Check the old image, the new color and the callback list. A retained image must not count as a successful recolor. Return a slot to zero opacity. Check the live model, a second actor wearing the same armor, the inventory and both viewpoints.

In a native callback, replace a later texture or remove the item. Expect no stale notification for that image. Reenter the same branch and then a separate branch. The same-branch call can paint but must not recursively notify. After changing the material or invalidating the catalog, the previous private texture cannot be reused.

The portable Dyes test covers 262,144 pairs of requested and previously rendered slots and 4,096 callback lifetime trials. Graphics uses the same slot selection code with real WARP resources through 128 cycles. It compares captured images after releasing the old owner, including an intentionally failed composition. Neither test constructs a Skyrim scene.

## 0.13.0 overlay, material and dye checks

Use the matching 0.13.0 main ZIP on the disposable profile. Keep the included transparent overlay DDS. Leave the original RaceMenu DLL and archive disabled. Use the optional masters if a test plugin needs them.

1. Check that an unpainted character has no purple, bright or opaque duplicate surfaces. Select one body and one hand tattoo. Pick a visible alpha and glow. Apply a warpaint without losing either tattoo. Rotate the character, change weight, open Sculpt, make and undo an edit, equip armor and change cells. Check the neck, wrists and face in motion.
2. Register a native install callback. Check the incoming name, material, alpha and unattached parent before publication. Unregister it from inside the callback. Request another build and check that it stays unregistered. Install and remove a custom name with a caller-owned node of another name present. Inspect first and third person separately.
3. Add overlays to one NPC. Apply a spell diffuse and a controller frequency. Observe a reversible fade and pause. Repeat with a custom template. Confirm that another NPC wearing the same gear retains the original material. Check both values of `bPlayerOnly` and both immediate switches. Remove membership, unload the NPC and load it again.
4. Change diffuse, normal, tint and glow values. Revert the non-diffuse channels, then the whole live layer. Check that the stored NiOverride properties are still readable and can be applied again. Check head-part and shader filters with one matching and one mismatched selection.
5. Use two identical armor items with separate IDs. Edit an unequipped copy, check the inventory preview and equip it. Change a remapped color used by two texture slots. Move the item to a container and back, sell it, save, reload and clear it. A stale menu selection must leave the other copy untouched.
6. With suitable assets, inspect a glow map, an environment cube, a hair-colored item and an effect-shader weapon. Check one compatible custom pixel shader and one deliberately missing technique. Inspect game logs, memory use and material restoration after several equipment and menu cycles.

### Reproducible offline evidence

`python -B tools/check_materials.py <overlay-folder> --base <RaceMenuBase.pex> --client <paint-addon.pex>` checks one or more compiled paint clients and draws local DDS data through Direct3D WARP. Repeat `--client` for additional add-ons. The file list must include every referenced texture. The test loads each full chain, samples it as a mask on a 128×128 surface and verifies that the underlying alpha survives. A nonzero signal alone does not establish the in-game color or placement.

On 21 December 2026 the two local clients matched the 0.13.0 compiled base. ObiBody registered 18 body and five hand calls. Vanilla Warpaints Absolution had 343 warpaint calls. All 366 DDS literals resolved. Eighteen 4096-square and five 4096×2048 BC7 files plus 343 4096-square BC1 files produced nonzero output. Each file had 13 levels.

The separate `--compare-effects` option accepts a directory of locally supplied blend effects. For the offline reference check, the 15 source and 15 compiled b7 effects were fed from an inactive download directly to `EffectsTests --source <name>` and `EffectsTests --compare <name>` on standard input. Every effect ran three layer types and five swatches on a deterministic 32×32 image. All 1,843,200 channel comparisons were exact on WARP. This compares the pixel functions in a shared test pipeline. Sampler behavior in a live game and a different GPU driver still need validation.

All eight normal and spell NIF templates from the same download passed `HeadFilesTests --overlay`. Independent block inspection confirmed the alpha settings and the two-key alternating fade. The main ZIP contains an independently generated transparent DDS. No reference template or effect file is shipped.

## 0.14.0 native and script checks

On 21 December 2026 the user's 0.13.0 session used Skyrim 1.7.104. All 15 inspected installation files matched. The backend and OBody logs recorded the version 5 handshake. Both quests ran, 50 races and 165 TRI hosts were registered, and the menu published 83 sliders and 33 tint slots. At 22:42:46 Sculpt opened with seven parts and five morphable shapes. At 22:43:28 the backend logged a save with 259 keyed body values and one appearance. Offline replay read 643 offsets on 996 vertices. Clearing changed 161,304 pixels and Undo restored all of them. The archive remained absent. No equipment dye definitions were logged. This session predates the 0.14.0 changes.

### Reproduction outside the game

Run `ctest --preset plugin -R "PapyrusContracts|ActorUpdates|TransformRecords|AttachmentJobs|Materials|Skeleton|Dyes"` after building. The test host executes the compiled scripts with simulated game services. It exercises 20 scale controls, 14 for a male actor in the same full node fixture, five with optional nodes absent, a second actor and menu prefix, 139 paint registrations, alias events and the two morph owners. It also rejects truncated PEX and BSA inputs.

For a local add-on, supply its PEX to `tools/check_scripts.py --clients` with the built scripts directory as the positional argument. To check inherited engine methods, add `--engine "path/to/Data/Scripts" --engine-archive "path/to/Data/Skyrim - Misc.bsa"`. Compressed archive entries require the Python `lz4` module. The check reads selected records in memory. The six local backend scripts and two paint clients passed against the available inherited game APIs. The six reference scripts also resolved their calls against the replacement. Calls whose destination cannot be resolved statically still need a VM check.

### Native and script checks carried forward from 0.14.0

Use the current candidate for these checks. Keep 0.14.0 disabled.

1. Install the matching main ZIP on a disposable profile. Use the separate, full-plugin masters for the node-scale quest or dependent records. Keep the original DLL, quests and BSA disabled. Check the version banner and the native provider lines in both logs.
2. On an existing disposable save, open the menu twice. Expect a single set of categories, the active skeleton's scale rows, default paint choices and any installed add-on entries. Check race changes, both camera views, changing height and returning it to one. Confirm that another mod's keyed scale remains.
3. Give a test node two transform owners. Set and remove its destination with mixed-case names. Check that the unrelated owner and same-owner position and scale still apply. Confirm that empty morph names survive reload but contribute nothing. Verify a zero marker separately.
4. Paint a player and an NPC, reset textures from Papyrus, then apply only the relevant override group. Check diffuse retention, independent temporary camera changes, unequip and replacement, removal and re-registration. Exercise a multi-layer dye and transfer two identical items between actors.
5. With a purpose-built latent caller, save while waiting for one attachment operation. Reload while the actor has no 3D, then bring it into view. Check one Boolean resume, a single owned group, duplicate attach and detach, missing-bone failure and a return to the main menu. Preserve VM, SKSE and backend logs.
6. Check the native event sequence with a consumer that unregisters a callback during notification. Record actor IDs, perspective, caller thread and callback order. Exercise first-cell loading, an NPC with delayed 3D, and a new game after loading. Recheck Sculpt, presets and save/reload on each runtime.

## Development checks for suspended mesh calls

Include two consecutive calls with identical arguments. Confirm that a result from the first never completes the second. The simulator replaces the waiting stack during handle lookup, execution, a skeleton wait, a VM outage and the SKSE delay handoff. It also checks that a newly loaded world can bind a fresh wait.

Use a test actor with a known mesh, a separate test profile and two disposable slots. Suspend NiOverride.AttachMesh across a save, reload with the actor temporarily out of view, save again and restore the second slot. Record the stack ID, target, group, first-person flag and return value. Confirm a single result and one attached group. Repeat for DetachMesh, expired references and two callers targeting different actors. Confirm no result is returned to a new owner of an old stack. Use a test caller to change the shared filter array after submission and confirm the stored request keeps its original filters.

The portable LatentStack test runs 3,072 submissions across two serialization cycles per case with a simulated VM. It also checks different paths, node names, replacement policies, actor IDs and views. DelayHost exercises a separate native client. None of these tests establishes whether a particular live VM retains the native argument slots.

## Development replay from a player co-save

Build the two Windows test targets `SculptViewTests` and `SculptInteropTests` with Node.js available at configure time. The examples use a female player and a matching single-shape head NIF. Supply paths to a disposable local co-save and a compatible model. The new `--cosave` form is available in development after 0.17.3.

```powershell
$frontend = 'build/plugin/_deps/openrm_frontend-src/source/actionscript/OpenRaceMenu/openracemenu'
build/plugin/SculptViewTests.exe --cosave 'test.skse' female 'head.nif'
node tests/SculptInterop.js $frontend 'build/plugin/SculptInteropTests.exe' --cosave 'test.skse' female 'head.nif'
```

Use `male` for a male record. Append a TRI host name from the co-save after the NIF if more than one part was edited. This route runs the full ORMB load transaction against the saved form IDs before selecting the player's reference and sex. A bad PLAN, a malformed trailing record, duplicate player data or an ambiguous part fails the replay. Other actors cannot supply the player's offsets. The tests read the supplied files in memory, check Clear and Undo with D3D11 WARP and exercise the OpenRaceMenu gesture handlers. No intermediate appearance file is required.

Use the matching model with the same vertex order. The simulation cannot verify the deployed asset order, Skyrim's animation system or the rendered third-person head. This option reads backend saves only. Use `CosaveCheck` for original SKEE migration.

## Development checks for skeleton template recovery

With a test client, query an empty transform owner on the main thread and from a worker before and after a scene rebuild. After the main thread has observed a different model, subsequent worker reads should either miss or return the new template. The old base and extension must never reappear. Check the two perspectives independently. Also try an unload while a model read is pending and a new actor with the same model path.

Run `ctest --preset plugin -R "SkeletonScene|SkeletonNif|TransformHost|TransformMath"` and repeat with `plugin-debug`. The scene test substitutes a reader and clock. It starts with a missing base file, one available extension and a second missing extension. The second extension becomes available after one second and the base after three. Earlier snapshots keep their original results. The final base takes precedence for a shared name. The test also covers path case, repeated failures, cache eviction, obsolete worker responses and a failed task submission.

For a live check, query the empty transform key on an actor with a custom skeleton and on another actor with an extension. Check each view. After a race switch, compare the same bone against the new base file and try an extension-only node. A worker's first query can miss. Repeat after a game-thread pass. If a model becomes readable late, watch for the new base pose without re-equipping the item. Check the visible pose, an unrelated mod's transform and the number of attached nodes throughout. Do this on a disposable profile without changing assets during gameplay.

## Development checks for late face models

Run the Face and Menu tests in both configurations. The face reader first returns no file, then a truncated TRI, then a valid model. Fifty immediate repeats share the initial failure. A later compatible model resolves the selected name. A wrong vertex count or a second unresolved shape cannot complete the check. Clearing the cache drops its references, leaving outstanding snapshots valid. The byte limit measures successful source files. It does not bound total process memory.

On a test profile with an active extension slider, compare the saved face and the editor after loading and changing camera. Check the resolved shape names in the player load log. A missing definition cannot be inferred from a weight alone. An incompatible model, a missing file or a shape absent from the selected head can exhaust the existing bounded checks. The Sculpt-only results above had no active custom slider weights.
