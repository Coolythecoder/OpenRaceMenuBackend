# Known issues

## 1.5 preview memory

A player with 16 GB RAM and about 100 presets reported heavy disk use and a crash. The report lacked logs and a precise trigger. Offline tests cover preview work and texture memory. The [in-game comparison](RUNTIME_TESTS.md#15-preview-memory) is outstanding. First visits can show placeholders. Exceptionally large thumbnail inputs (over 24 MiB per mesh, 96 MiB per texture or 128 MiB in total per scene) may show a plain material or no thumbnail. These limits apply to the head-part thumbnails only.

## 1.5 saved projects and looks

- [In-game verification](RUNTIME_TESTS.md#15-saved-projects-and-looks) is pending. Save a project explicitly before returning to Sliders. Ordinary saves, saved looks and presets contain the visible composite. They cannot recover layers that were never saved as a project.
- Project files are limited to 64 MiB. They require matching editable head parts, topology and underlying face shape. A shape change from another mod, head replacement or slider change can prevent a project from opening. Try applying the matching saved look first.
- Looks are limited to 32 MiB. The working slots reset when you leave the editor or switch race or sex. Saved files remain available on disk. Files belong to a race and sex, so characters in a shared profile may see each other's files. Names must be unique within each folder, including across races.
- Loading a project replaces the current Sculpt work after confirmation and clears stroke history. Back up your projects and looks separately from your game saves. An older release can still use the visible result in the save.

## 1.5 editor tools

- The [desktop smoke test](RUNTIME_TESTS.md#15-desktop-smoke-test) passed. [Individual 1.5 editor checks](RUNTIME_TESTS.md#15-editor-tools) remain pending. The new controls use English. The separate preset model remains unavailable on 1.5.97 and VR.
- Partial strength applies to numeric native face sliders, weight, body keys and matching Sculpt offsets. It excludes custom sliders and discrete choices. A missing body owner or unverified Sculpt vertex count can block a blend. Review again if the character or preset changed.
- A/B slots contain appearance captures from the current editor, including body morphs. Recalling a slot can replace changes made by another mod since capture. Each slot may retain one additional snapshot of up to 32 MiB beyond the history budget.
- Layers belong to the open Sculpt view. Layer changes clear stroke undo. Editing requires a visible layer at full opacity. Only the visible composite survives leaving Sculpt. Use a separate preset to keep an alternative result.

## 1.4 editor tools

- The [modern desktop smoke test](RUNTIME_TESTS.md#14-editor-tools) passed. The new editor tools still need individual live checks. New menu labels use English. The separate 3D model remains unavailable on 1.5.97 and VR.
- A selective import operates on your current race and sex. It cannot recover missing files, infer a missing primary face or convert an incompatible Sculpt mesh. The check reads up to 128 distinct cosmetic texture headers. A DDS header alone cannot guarantee that the game will render a texture.
- History contains preset appearance data. Camera position, inventory, arbitrary Papyrus state and unsaved gestures are outside its scope. Restoring an earlier checkpoint can replace appearance changes made by other mods during editing. Native tint opacity uses the preset's 8-bit precision.
- Recovery files use the current race ID and sex. They can be visible to multiple characters in the same profile. Restoration always requires confirmation. New disk checkpoints pause while a previous draft awaits a decision. A read-only or linked recovery folder can leave only the in-memory history available. Large checkpoints can take longer to write.

## Head-part thumbnails

The [thumbnail fix](RUNTIME_TESTS.md#14-thumbnail-retest) stops requesting
separate pictures of NPC-only parts and attached models. Counts can drop
after updating. The original mod still supplies all meshes and textures.
A partial preview can be missing an attachment if its file is unavailable.
The offline replay and Skyrim 1.7.104 live retest passed. All 1,532 thumbnails
were reused with zero failures. A full in-game rebuild and live tests on
1.5.97 and VR remain unverified.

## Preset browser

Standalone OpenRaceMenu 1.0.1 displays “SKEE could not load this preset”
when the native call for its separate preview actor fails. Preview and Apply
are separate operations. The message alone cannot establish which preset,
dependency or installation failed.

Check the winning `SKSE/Plugins/OpenRaceMenu.dll` in MO2 or Vortex. Use the
combined installer for your runtime, disable the standalone interface and
restart Skyrim. Both DLLs can report 1.0.1. The installation checker
can compare the deployed files with the ZIP and flag the standalone DLL.

Version 1.3.2 recognizes the standalone client's generated tint
name on the game thread. It still rejects worker-thread scene edits. The
bundled companion schedules the work on the game thread. Missing cosmetic
assets can still change the result. Install required head and Sculpt files.
If a preset still fails, collect the preset, the exact error, the runtime
and the backend and companion logs. See the [test steps](RUNTIME_TESTS.md#preset-preview).

## Project Legacy in 1.3.1

The [offline checks](RUNTIME_TESTS.md#project-legacy) exercise the supplied Papyrus
scripts against simulated native services. They do not verify the Project Legacy
DLL, race transition timing, hair correction, lighting or the final rendered face.
An unfinished race change returns failure so the caller can retry. The backend
does not force a temporary invisible race onto the NPC base during recovery.

The private face texture path covers square, loose CharGen exports on the game
thread. Other textures and unavailable wrappers use Skyrim's normal loader,
which can reuse cached textures. A face export still needs a readable rendered
tint. If capture fails, an older slot can remain on disk. Check the log and
the pair's timestamps before trusting a rebind. No Project Legacy registry
changes or cleanup are performed by the backend.

## 1.3 public preview

The [combined installer](README.md#choosing-a-download) includes the interface.
Disable any standalone UI in this test profile. If staying on the published
1.2.4 release, [keep the original 1.0.1 interface](README.md#staying-on-the-published-124-release).
Older instructions below apply to the versions in their headings.

The [VR build](VR.md) is experimental. No headset run has confirmed input,
stereo rendering, naming or persistence. The desktop camera and lighting
controls, character rotation, OBody camera switch, standalone preview actor,
filename bridge, Frost and optional masters are excluded. This build accepts the exact VR Address Library 0.328.0 CSV.

The fork's catalog picker needs the matching bundled companion DLL. With
the older interface or a missing service, only ordinary registrations appear.
The base skin path is omitted when no eligible skin mesh is attached.

This file tracks limitations of the independent backend. Each release also includes its [parity matrix](PARITY_MATRIX.md) and [manual checks](RUNTIME_TESTS.md).

## 1.2.4 paints and reskins

- A third-party picker has to use the new catalog. Its own discovery code and filters are outside the backend's control. Add-on quests must be running, registered and able to answer outside the editor. An add-on that requires an open movie can contribute later during editor use. Revisit after the revision changes.
- The catalog contains registrations and playable-race mask paths. It cannot list arbitrary loose folders or unrelated JSON catalogs. A DDS-only replacer can change several existing options without adding any new names. The original pack may also reference missing textures. The backend does not substitute a warpaint for an unavailable face overlay.
- The native snapshot preserves distinct quest and race sources. Papyrus pages group matching texture paths per kind, ignoring ASCII case and slash direction. The per-world catalog accepts up to 32,768 source entries and 16 MiB of labels and paths. Late additions beyond the limits do not prevent editor delivery.
- Frost and compatible visual edits require OpenRaceMenu 1.0.1. Original RaceMenu menu files and binary patches for its BSA need an OpenRaceMenu port. The checker can recognize some visual-only changes with a pinned 1.0.1 reference. Unrecognized edits still need manual review.
- The skin query reads the first eligible loaded surface. Hidden body parts and unnamed runtime textures may be absent. It does not enumerate inactive texture packs. Mixed normal-map rendering, appearance after reload and UI placement need [in-game checks](RUNTIME_TESTS.md#124-paints-and-reskins).

## 1.2.3 DDNG and Poser Hotkeys Plus

- [Filename compatibility](tools/DDNG.md) satisfies the tested DDNG and Poser 2.5.1 dependency checks offline. Gameplay with both mods is pending. Standard packages still omit `skee64.dll` by design.
- Do not enable private binary patches for original RaceMenu. They can write to unrelated memory if they recognize only the filename. Keep the original RaceMenu plugin disabled in both modes.
- The supplied Poser 2.5.1 package also checks for `version-1-5-97-0.bin`. The bridge cannot make that client or its native dependencies compatible with another runtime.

## 1.2.2 save import and editor rebuilds

- A Skyrim 1.5.97 player saw tattoos even though 1.2.1 rejected the original SKEE section at `OVRV` version 2. Other mods can apply tattoos independently. Verify the import in the log. A new save made after a failed import can lack that data. Retry the untouched original pair in a separate profile.
- The game receives a sex change before the frontend sends its callback. The timing log starts at that callback and cannot measure the earlier work. See [retest instructions](RUNTIME_TESTS.md#122-save-import-and-editor-rebuilds).

## 1.2.1 direct API and custom head parts

The direct API returns no service before the backend has initialized, when it defers to original RaceMenu, or on a version mismatch. Check the service pointer, including for the optional Command provider. Earlier builds still support the existing SKSE message exchange.

For extended head-part types the guard clears only the playable bit on loaded records for the session. Other native mods inspecting that bit will see the change. The guard leaves plugin files and save records untouched. The backend can expose originally playable types 7 through 255 through matching slider definitions. Larger types are hidden from the vanilla lists and have no custom slider. Applying a preset that explicitly requests an extended primary part remains unsupported.

The [crash report and checks](RUNTIME_TESTS.md#121-direct-api-and-custom-head-parts) do not establish an overlay migration failure. Keep the original save and co-save together for comparison.

## 1.2 compatibility fixes

If add-on rows are missing, check that the updated backend scripts and all three DLLs win conflicts. Keep the interface files from OpenRaceMenu 1.0.1. The late-start recovery uses the official movie's slider generation when available. Unofficial ports may use different fields and still need testing. A missing translation can fall back to a readable key, which may be in English.

The editor can retain current cosmetics when a referenced mod is absent. A successful import does not supply the missing assets. For an exact appearance, install the dependencies listed by the preset author.

The eye check protects one-sided imports where the current face and eyes have measurable contacts on both sides. It cannot realign mismatched meshes selected together, repair geometry already distorted by a converter, or infer contacts on every custom head. The [test checklist](RUNTIME_TESTS.md#12-compatibility-fixes) covers standalone NIF import and recovery.

## 1.1 installer

Choose the version of `SkyrimSE.exe` in the active game profile. A mod list can run a different executable from the one in the Steam library. The installer includes both sets of DLLs, so extracting the whole ZIP into Data will leave them in the wrong folders. Keep the OpenRaceMenu 1.0.1 interface installed separately. See the [installation guide](README.md#installation-and-rollback).

## 1.0.2 SMP preview

The filter requires a non-morphable extra part with no NIF shader or live shader. It preserves the primary face and real hair geometry. Other hair packs may use different collision materials. The [SMP check](RUNTIME_TESTS.md#102-smp-hair-and-mod-organizer) describes this case and the separate MO2 DLL conflict.

## 1.0.1 test builds

- The Skyrim 1.5.97 build is supported. Its preset browser cannot render the separate 3D actor because the native model cleanup and exit handling have yet to be verified. Selecting and applying presets and editing the player's head use separate paths. Check these in game before using a normal save.
- Mirrored Sculpt estimates the center plane from the head template and reflects new changes on matched vertices. It preserves earlier differences and respects masks. A custom mesh may lack a matching point. Unmatched points use the reflected ray and can still differ. Two points on the tested female High Poly Head used that fallback in the [off-screen results](RUNTIME_TESTS.md#off-screen-results).

## 1.0.0 coverage

The [1.0.0 session](RUNTIME_TESTS.md#100-release-check) passed launch and existing-save restoration. It did not exercise the editor or a new save written by 1.0.0. The [earlier profile results](RUNTIME_TESTS.md#current-profile-checklist) cover the 0.17 series. See the [compatibility matrix](PARITY_MATRIX.md) for other runtime and mod combinations.

## OpenRaceMenu 1.0.1

- **Player tattoos after reload.** The [0.17.10 retest](RUNTIME_TESTS.md#01710-player-tattoos-after-reload) resolved the 0.17.9 failure for the two tested ObiTTS patterns on Skyrim 1.7.104. Layering, NPC paint and animated or client-managed overlays still need live checks. An outfit may lack a skin surface for a slot, and animated overlays or native installers may intentionally change the material.

- Through 0.17.6, leaving Sculpt for Camera or Presets while holding a brush could lose the last Undo entry. The geometry could still be saved. [Undo and Redo after switching to Camera](RUNTIME_TESTS.md#sculpt-history-when-switching-tabs) passed on 0.17.7 with OpenRaceMenu 1.0.1. The Presets tab still needs a live check. A replaced movie or a client that declines the callback can still leave the history out of sync.

- The [delayed color check](RUNTIME_TESTS.md#preset-timing-and-dye-copies) uses the 1.0.1 browser's writable sync data. An altered movie that refuses the update can still send the previous hair color or clear a tint. Native snapshots and queued colors have separate checks.
- A freshly listed armor copy can lack both a rank and a unique ID. Before its first successful edit, replacing it with an indistinguishable copy at the same extra-data address and slot can evade detection. Duplicate ranks and stale rows need an in-game test.

- In 0.17.5, typing a value before camera recall could clear the other two axes. Wait for the values to appear on that build. The [0.17.6 first edit checks](RUNTIME_TESTS.md#development-camera-number-entry) cover zero entries and controller Reset on all three rows. The backend needs the movie to preserve object identity to distinguish these actions when they send identical coordinates.

- In 0.17.4, a camera movement between panel actions can reset Horizontal and Height on the next wheel zoom. The [0.17.5 checks](RUNTIME_TESTS.md#camera-capture-and-immediate-zoom) include this sequence and a zoom before the queued restore. A new camera root or rotation can still invalidate a recall.
- **0.17.7 passed [camera recall after reload and restart](RUNTIME_TESTS.md#0177-test-build).** The tester also reported a camera pass on 0.17.8. The available log covers OBody without an editor opening, so it cannot verify individual wheel, immediate input or Reset events. The default uses the three relative Camera tab values from this save. A stale movie, changed camera root or invalid transform can prevent recall. Camera replacement mods have not been tested. Use the [Editor switch](CONFIGURATION.md#editor) to keep temporary controls. Versions before 0.17.4 can skip the optional record and will drop the offsets on the next save. The 0.17.6 replay could lose two axes when the same camera moved during initial recall. The new build checks the capture and adjusts for that movement.

- **Camera offsets on 0.17.3.** The [editor display check](RUNTIME_TESTS.md#editor-camera-numbers-on-0173) reproduced zero Horizontal, Distance and Height values when returning to the tab. The frontend sets its current view to zero on capture and restores the previous view on close. Earlier saves contain no editor offsets to recover.

- **Missing Sculpt edits on 0.17.1 and 0.17.2.** Save 1 retained 612 offsets. In [0.17.2](RUNTIME_TESTS.md#0172-observation-on-save-1) the first face update ran 32 seconds after loading closed. The tester still saw an unedited third-person head. [0.17.3 passed three visual checks](RUNTIME_TESTS.md#0173-results-on-two-saves) on this character. The original edits and three new mirrored actions survived reload. A restart followed by an unedited Sculpt session also passed. Other heads, races and camera changes remain unverified. Preserve the original save pair.

- Through 0.17.3 the custom face slider reader can retain a failed TRI read until cache invalidation. [0.17.4](RUNTIME_TESTS.md#development-checks-for-late-face-models) retries failed reads and reports unresolved active shapes. Neither of the two 0.17.3 saves used custom sliders.
- **Editor-entry appearance reset on 0.17.0.** The tester confirmed gameplay looked correct after loading Save 1. Opening the editor changed the whole appearance. The preset file and saved native face were present. The co-save also had 612 offsets, although the tester reported no intentional Sculpt edits. The source of those offsets is unknown. The [0.17.1 test](RUNTIME_TESTS.md#0171-preset-reopening-test) uses the current gameplay face, retains existing offsets and reports their handling. Do not save over the source pair.
- The one-time check requires a recent gameplay sample, the same character, race and sex, and an untouched editor. A custom race with multiple primary parts in one category or remapped tint slots may need separate handling. No restoration runs from a preset filename. 0.17.2 checks separate preview colors and revalidates tint slots after rebuilding sliders. It cannot give two different paths to a shared texture. Real first-person and secondary-tint results are unverified.
- Version 1.2.1 targets [OpenRaceMenu 1.0.1](https://github.com/Wuerfelhusten/open-racemenu/releases/tag/v1.0.1). Keep the frontend interface files and use the companion DLL from the backend ZIP. The presence of a translation or a DLL alone does not establish that the updated menu is installed. The [second live run](RUNTIME_TESTS.md#0170-new-game-after-deployment) entered Sculpt after the missing movies and INI were deployed. The existing full 1.0.1 download suffices. A separate interface-only archive is optional. See the [file check](README.md#optional-masters).
- The 1.0.1 companion and independent Sculpt and dye renderers use the device that owns the deferred context. A forwarding device passed the WARP checks. ENB, driver wrappers and the engine display path still need testing together. The [first live 0.17.0 test](RUNTIME_TESTS.md#0170-new-game-with-missing-interface-files) reached New Game and saved, but the SWFs were missing. All seven UI updates failed. A later deployment matched 36 files. The original run cannot verify the editor or Sculpt.
- OBody NG 5.3.0 has a hard dependency on RaceMenu's native and script APIs. Its tested ESP has no RaceMenu file master. The log check correlates existing file dates, startup messages, threads and exchange times. Rotated, copied or differently formatted logs may be inconclusive.

- **First-person OBody preview after outfit removal.** [Five previews passed on 0.17.8 with the outfit equipped](RUNTIME_TESTS.md#0178-obody-preview-from-first-person). Both [later openings without it failed](RUNTIME_TESTS.md#outfit-removal-on-0178). One started fully faded. The other started with a normal fade and has no later sample. [The 0.17.9 retest passed](RUNTIME_TESTS.md#0179-obody-preview-after-removing-an-outfit) on this profile, including two openings before the clothing refit and three after it. OBody 5.3.0 exposes no dedicated preview event. Detection depends on its snapshot and camera behavior. The correction covers a hidden player root and a root fade of zero. Other sources of transparency, hidden child meshes or a misplaced camera could still leave the player invisible.

- In development after 0.17.1, switching presets or changing an already edited host can invalidate a Sculpt display. An edit rejected by this check stays out of the save. Leave Sculpt and reopen it to capture the new face before continuing. [Conflict and history checks](RUNTIME_TESTS.md#development-checks-for-sculpt-after-preset-changes) cover the storage rules. In-game timing is outstanding.

- During a head rebuild 0.17.1 can lose track of applied offsets if a selected shape disappears and returns with the edits already present. This is an offline finding. The original session log cannot confirm that sequence. The development build [retains numeric positions and retries missing shapes](RUNTIME_TESTS.md#development-checks-for-temporarily-missing-head-parts). It cannot infer whether arbitrary new coordinates from another mod already include part of an old edit. A prolonged absence, an edit or missing game-thread pulses can end the check before the mesh returns.

- [Full preset head replacement](RUNTIME_TESTS.md#development-head-part-checks) still needs a game test. With no primary face in the document, the backend treats the list as a patch. On a custom race with repeated default categories it skips automatic removal. The active editor or vampire overlay array is never compacted. An omitted optional part can remain on that list. A shared NPC array, cyclic extras or an excessive part count can cause rejection.

## Add-on version checks

- The 0.17.1 package reports NiOverride script level 6. A client requiring level 7 or later can disable its NiOverride features even after the SKSE exchange succeeds. Development restores the reference script's level 8 and supports the alternate `OnCategoriesInitialized` callback used by UIExtensions. These are independent of the gameplay face snapshot. The tests use compiled scripts and simulated game services. Actual menu and quest behavior still needs a live check.

## New Game and shutdown

- The tester confirmed [one New Game and exit on 0.17.3](RUNTIME_TESTS.md#0173-new-game-and-exit) with two successful reloads. Repeated restarts and switching characters still need testing.

- **Hold 0.14.0.** On Skyrim 1.7.104 the user reported a freeze while loading New Game, before the character editor opened. A separate session hung while quitting or restarting after loading an existing character. Windows recorded both hangs. The sampled presentation thread was waiting. No captured stack identifies the blocking worker or attributes either hang to a particular plugin.
- 0.15.0 removes a reproducible infinite resubmission path, defers the first actor scan, eliminates two load-event callbacks and changes texture release timing. The offline regression finishes once. One Skyrim 1.7.104 New Game reached the editor and a save. That process exited without a matching Windows hang report. The later original-save session also ended without a matching report. A fresh process reloaded the resulting manual save on 0.16.0. The exact exit path and repeat runs still need confirmation. See [startup and save checks](RUNTIME_TESTS.md#0150-startup-and-save-checks).

- 0.15.0 logged SKSE task execution on multiple threads during loading, including scene updates away from Skyrim's main thread. 0.16.0 defers queued scene work and preview updates until a game-thread wakeup. With no input frames, work can remain pending. A single expensive task can exceed the three millisecond drain budget. The 0.16.0 restart test deferred 212 tasks and all logged actor updates ran on the main thread. A later session accumulated 12,053 tasks during loading. 0.17.0 filters irrelevant actor work. Repeat loading, menu previews, cancel, quit and restart [in Skyrim](RUNTIME_TESTS.md#0170-upgrade-checks).

- During active gameplay SKSE can dispatch every pending task to workers. In 0.17.3 only a verified main-thread input frame can take over a rejected batch. The load-close event can service the face independently. If both sources occur on workers and SKSE has no main-thread opportunity, work can still wait. On the three successful Sculpt loads the general queue still waited 22.026, 4.424 and 11.275 seconds. The [development checks](RUNTIME_TESTS.md#development-delayed-queue-checks) recover a delayed callback after a scene is ready. They cannot schedule a main-thread frame or interrupt a running job. Verify idle loads, focus changes, New Game and exit.

## Save and profile safety

- Earlier builds can reorder owners when a legacy co-save contains multiple spellings of a single body morph and a new key is added. The [0.17.6 check](RUNTIME_TESTS.md#legacy-body-spellings) covers existing and edited records. Older builds can reintroduce the issue on their next save. The backend cannot infer a key order lost before import.

- The development face checker supports only Skyrim SE v12 saves with form version 78, a single player NPC change record and a recognized face block. It rejects unsupported or ambiguous layouts. A match covers the selected fields only. It cannot diagnose a rendering error or certify a save.

- **Keep a separate save pair for testing.** A 0.15.0 session imported all 27,028 original SKEE records and wrote readable autosaves and a manual save. No player body value or populated player appearance property changed in the compared records. The game also contains state in the ESS and other plugins' co-saves. The tester confirmed the player and equipment looked right on 0.16.0 after restarting. Two XPMSSE player weapon and shield scale overrides were absent in the first resaves and present again in Save 54. The installed script can remove them when resetting to default. The caller is unknown. See the [comparison](RUNTIME_TESTS.md#existing-character-on-0160). A full NPC and VM comparison remains open.
- 0.15.0 could discard empty transform registrations when a mod removed a component or when equipment refreshed. These names can be enumerated, and empty owners affect nondefault scale modes. 0.16.0 preserves them going forward. It cannot reconstruct names already absent from an input save.
- Offline load-order comparison requires modern PLGN records or a complete matching SKSE log. It preserves dynamic IDs provisionally, simulates some form identifiers and refuses full-to-light conversions. It cannot prove that all forms or textures exist, identify a broken script stack or establish that two saves are from one playthrough.

- New ORMB saves declare their record count. Old files without a count cannot reveal every truncation at an otherwise valid record boundary. The backend can reject a partial import but cannot undo an interrupted disk write made by the game.
- Starting in 0.17.1, the legacy mesh reader can recover missing strings only from the matching suspended NiOverride call. If the VM cannot supply them, an identifiable wait can receive false. A different method or conflicting arguments are left alone. An incomplete or unknown record can still be unrecoverable. None of the 1,200 complete local co-saves contained a pending operation. Cross-DLL tests use a synthetic host. The live stack, delay manager and the return to Papyrus after reload still need testing.
- Quest color recovery depends on the saved variables, current master identity and valid slot indices. Missing scripts and obsolete saved instruction pointers cannot be recreated.
- Keep a pre-migration save with its matching co-save. Original SKEE imports cannot recover absent actor IDs, unsupported in-memory legacy blend pointers, missing files, or physically truncated records. One profile passed with 46 full and 78 light slots reassigned. Recheck other load orders in Skyrim.
- **Resolved on the test profile, 21 December 2026.** A separate repack can keep RaceMenu assets active after uninstalling RaceMenu. Vortex removed the original mod before the first backend deployment. `Faster Archives - Repacked` supplied `Data/RaceMenu.bsa` through a hard link. The optional backend `RaceMenu.esp` was enabled. Skyrim opened the repack and used its face morph definitions. The original `skee64.dll` was absent. After the user removed the repack and redeployed, both archive paths and the Vortex deployment entry were absent. A fresh 0.11.0 session reached Sculpt with no RaceMenu archive in the process or on disk in Data. See [runtime evidence](RUNTIME_TESTS.md#archive-provenance).
- The installation warning originally checked the matching ESP and Data filename. File presence alone cannot identify the owner, prove runtime use or tell which scripts and menus won a conflict. Check repack output mods when preparing a clean test profile. All backend packages exclude that BSA.
- For an independent test, use the main ZIP and loose OpenRaceMenu files in a separate profile without any original or repacked RaceMenu assets. Add optional masters only for saved forms, dependencies or extra scale controls. Additional sliders require compatible installed assets. Missing texture and TRI files cannot be reconstructed from a co-save.
- Third-party tools that hook specific offsets in skee64.dll need their own compatibility updates. The bridge implements the public SKSE exchange. It cannot support private binary patches.

## Native and Papyrus compatibility

- For [paired attachments](RUNTIME_TESTS.md#paired-attachment-models), the high model stays in use when a matching low shape is absent, the vertex layout differs, or a reordered pair cannot be matched uniquely. A missing low shape can be intentional. Refuse ambiguous low names, incomplete streams and clones with shared writable positions. This affects native and Papyrus mesh attachment, separately from ordinary armor equip. In-game binding, physics and dynamic GPU visibility still need verification.

- Some legacy meshes have more equipment-slot labels than skin partitions. An offline conversion of guard armor exposed an invalid read in the conversion library. Through 0.17.6 the older-format **head export** path uses that converter without the new input check. A live crash has not been established. Development rejects inconsistent templates before conversion. Normal equipment loading uses the Skyrim model database.

- Development [console reports](RUNTIME_TESTS.md#development-console-diagnostics) use counts of stored string occurrences rather than a global intern table. Detailed reports in the log stop at 4,096 rows or 1 MiB. Equipment exports read current backend-rendered images. They skip unavailable and replaced images instead of forcing a new dye pass. Each explicit dump accepts up to 128 candidate textures, 512 MiB total and 64 filenames per repeated path. A GPU readback or large write can stall a frame. The original built-ins are available only when the console slot is free.

- Through 0.17.6 a registration between merged flushes can miss newer updates. Concurrent direct attachment and flush callbacks that synchronously remove one another can block. Development serializes their invocation and checks each subscription against the successful update groups. External callbacks must return before another thread can run a callback on that manager. Avoid waiting inside a callback for another thread to finish a nested dispatch.

- An ORMB mesh request could mistake a reused stack number for the original invocation. Since 0.17.4 the backend checks exposed scalar arguments. Development after 0.17.6 also checks the VM, stack, frame and function once the wait is observed. Reuse before first observation, exact address reuse or missing VM slots can still be ambiguous. The shared filter array can change while suspended. The stored copy is retained. See [suspended calls](RUNTIME_TESTS.md#development-checks-for-suspended-mesh-calls).

- In 0.17.2 a deferred native Attachment reset can remove newer groups installed before it runs. The [development client](RUNTIME_TESTS.md#development-checks-for-native-attachments) reproduces this sequence with simulated objects. Reset identifiers now separate the groups. Live model loading, physics and callback side effects remain unverified. Reinstating an earlier child cannot undo unrelated changes in another plugin.

- The extra BodyMorph method `GetCachedMorphNames` returns an owning C++ vector. The public header used by OBody NG 5.3.0 has no such call. Freeing a vector across separate static MSVC Debug runtimes caused a reproducible debug heap assertion in the new test client. Only the test fixture has a provider-side cleanup helper. Client destruction passed with a shared runtime and on the tested x64 Release toolchain. Other runtime combinations, STL versions and iterator debug settings are unverified. Use the public visitors where possible.
- The native review covers the public exchange and selected concrete extensions. A client that casts to a private SKEE class, depends on concrete data members or expects a particular observer offset can still fail. The 0.17.1 ItemData attachment observer has a different offset. In development the public UID and attachment observers match an MSVC x64 client at +8 and +16. Private storage remains independent. The live meaning of the optional object ID on transfer and event delivery during trades still need verification. An original standalone `skee` plugin version check can reject an otherwise compatible client.
- The transform extension can read an ACTM tree with an external string table. Direct writes include their own STTB. The backend saves through ORMB. A native caller coordinating one private SKEE string table across providers needs verification.
- The PEX host tests compiled scripts with simulated objects and deterministic calls. It cannot reproduce VM scheduling, suspended SKSE objects from the old provider, engine resets or race-specific skeletons. Scripts with direct dependencies on original private fields or saved instruction addresses can require a fresh initialization.
- Engine reads and scene mutations generally use the normal VM path or a game task. Call timing can differ from the pinned tasklet flags. Overlay callbacks and dye rendering need checks on actual geometry. Boolean controller start/stop support is an extension. The pinned Boolean packer discards the input.
- The earlier backend's legacy helper key is accepted if the original `RSMLegacy` owner is absent. If both keys exist, explicit owner-based calls remain the way to manage them independently.
- Stock paint choices come from available resources. Proprietary textures absent from the installation are not bundled. Native menu event handling avoids duplicate quest processing. Mods that depend on specific internal registrations or original quest arrays still need testing.

## Runtime coverage

- [Head rig export](RUNTIME_TESTS.md#development-scene-order-checks) requires one declared root node, reachable bones and an unambiguous name for every bone. The backend cannot supply absent weights. Standalone shape roots are useful for overlays and geometry import.

- **Preset body order through 0.17.4.** A preset could reorder owners and change a mode 2 result. The [0.17.5 fix](RUNTIME_TESTS.md#preset-body-values) preserves new captures and uses the pinned reference's intermediate table for unmarked presets. Historical insertion order cannot be recovered from an older sorted file. A different STL or an outside editor dropping the order flag can affect traversal. The plugin filter applies only to preset imports. Co-save migration and explicit native calls retain their own rules. The local Test.jslot has no body morphs.

- The 1.7.104 evidence covers only the operations listed in the runtime test guide. Separate checks are outstanding for other AE and GOG versions, actor replacement, equipment physics, repeated exits and reloads after original-save migration, latent VM resume, saved quest effects, inventory tinting and installed NPC FaceGen.
- Through 0.17.5, a later body update can overwrite independent vertex changes made after the first morph. The [development tests](RUNTIME_TESTS.md#development-mesh-ownership-checks) check selective recovery. Changes to the same field, a replaced partition or a foreign update to the dynamic position stream still require a fresh actor mesh. Mutable index buffers now require fresh GPU reads. Measure the cost on animated equipment in Skyrim.
- Mesh reconstruction requires canonical offsets, full partition streams with matching geometry and validated draw indices. Split dynamic positions must match their float4 count. Missing packed normals are expected for some model-space maps. That case preserves the existing normal texture. 0.17.1 reads strips when their lengths, draw width, winding and counts can be established. Ambiguous layouts, shorter vertex streams and foreign dynamic writes are skipped. Skyrim reported GPU updates on 1.7.104. Shading, dynamic buffers and actor isolation still need visual verification.
- Automatic BodyGen distribution yields to OBody. A new automatic assignment respects all existing keys including zero markers. Manually requesting evaluation can still change the `RSMBodyGen` key. Selection matches the reference hierarchy, while random sequences, malformed data handling and the time an actor first becomes visible can differ.
- An external import publishes both FaceGen files before switching race. It keeps rollback copies until assignment, preserves an intervening replacement with different contents and tries to undo its switch on a validation failure before face edits. It cannot undo subsequent actor edits, callbacks from other mods, a crash or another filesystem failure. A successful import replaces loose destinations, including mod manager links. Use an isolated test installation.
- The development export checks refused four of 487 local head and hair inputs. Three lacked a lighting material and one had 15 vertices without skin weights. An affected part prevents publication of the entire live pair. Exports still need a neck and lighting check in Skyrim. The special stock child-eye marker is accepted only in its original shader slot.
- A live export needs a matching rigged model for every captured shape, a FaceGen lighting shader and a readable face tint. Missing or incompatible inputs cancel the pair. The low-level rigid fixture generator is excluded from the game export path. Arbitrary runtime shader edits and geometry from physics plugins are outside this capture. Check the neck, both lighting modes and exported textures on a test NPC.
- The frontend can announce a completed import or export as soon as it sends the request. Confirm the actual result in the log and look for both files. Equal vertex counts alone are insufficient for import. Vertex reordering that preserves identical connectivity cannot always be detected.
- Binary preset v3 cannot represent the full JSON appearance. Old slots with multiple collapsed light-plugin indices can be ambiguous. The reader rejects ambiguous references.
- Engine timing, resource lifetime, other mods' hooks, FSMP, CBPC and arbitrary custom shaders cannot be established by portable or WARP tests.

## Configuration and previews

- Through 0.17.4, changing one texture between applying and clearing a mapped preset can keep other mapped textures in place. [0.17.5](RUNTIME_TESTS.md#preset-application-and-clearing) tracks each slot and the intervening hair color. Equal values do not identify which mod wrote last. A direct preset supersedes earlier recovery for the same subject. Only live calls can check the rendered result.
- Through 0.17.5, a preset can fit a single actor but overflow the cumulative appearance budget. A body edit can fit the entry count while exceeding a record byte limit. [Development tests](RUNTIME_TESTS.md#development-save-limits) cover both. Other plugins can edit the state between preset validation and game callbacks. The backend takes a fresh snapshot before the first save write. An SKSE write failure can still leave a partial co-save.
- The original [b7 distribution settings](CONFIGURATION.md#reference-and-coverage) override several reference defaults. The supplied INI documents the code defaults. Original RaceMenu resources remain optional and can conflict with loose replacements.
- The backend clears its own face data cache. It leaves the engine's global cache implementation intact. Recovery of a unique NPC's vanilla face fields applies to mapped presets in the same session. Custom part vertex order still needs inspection even if the counts agree.
- Inventory, container and barter previews update from UI tasks. Preview code skips unresolved or ambiguous armor, actor-owned meshes and selections without a dye record. Real menu selection timing, model reuse and shader appearance remain unverified.
- Early exchange requires the client to send its request after both DLLs load. The default waits for PostLoad. Disabling an automatic event path still allows explicit calls from a mod.
- Sculpt retains the tested engine-loaded DDS. The default 0.11.0, 0.12.0 and 0.17.0 views opened in game. Non-square pointer scaling, high resolution, 0.12.0 queued history and GPU lifetime across menu closure require in-game checks. 0.17.0 uses one brush sample per callback and a reflected picking ray. Head framing, welded seams and grouped mirrored history can still differ from the reference.
- The pinned OpenRaceMenu parts browser excludes add-on sliders. A custom face part can be changed through the add-on slider without appearing in that browser.

## Overlay and material limits

- **Through 0.17.4 a preset can discard unrelated skin and gear overrides.** A synthetic selection reproduced this with three skin targets and a separate armor registration. The [0.17.5 fix](RUNTIME_TESTS.md#preset-material-retention) updates only matching skin and equipment properties. It cannot recover overrides already missing from an earlier save. Use a disposable copy for the camera check and keep the previous save pair.

- Development fills missing built-in warpaint entries only for available DDS resources. Three female Breton paths and four optional marks were absent in the checked Data files. Resource checks are cached until restart. Timing and the visible lists remain unverified.
- Development uses [attached armor and item identity](RUNTIME_TESTS.md#development-checks-for-equipment-masks) separately. If several copies of the same base item appear worn, their saved colors are withheld until a single instance can be identified. Detached containers require a matching biped. The native tint API permits a separate preview only on the game thread. The equipment view, replacement and retry tests simulate ownership changes. The unload index also covers temporary visual changes and defers reference disposal when needed. In-game attachment, replacement and unload remain pending.

- Development checks the exact slot coverage on explicit native skin requests. Immediate callers may supply a separate branch. Delayed calls require a live scene or equipment slot. The development Override v2 client verifies registration, dispatch, property types and serialization in memory. It simulates the engine lookups, actor identity, scheduling and scene writes. It does not validate live shader results or address the exact timing of third-party equipment events.
- Development checks now cover all 25 overlay methods through a DLL with a simulated scene. Notifications skip same-node recursion and limit nested installs to 16. Unregistering skips future invocations and cannot interrupt a call already in progress. Keep an installer loaded while a callback runs. Use the texture setter for edits across different C++ runtimes. Direct mutations through the returned mutable reference must be synchronized by the caller.
- TintData XML names must be visible in the filesystem, including subfolders. The game resource manager can supply the file contents for a discovered path. XML stored only in a BSA is not enumerated by the pinned Windows file search or the replacement. The scanner skips dot folders and symlinks to avoid traversal cycles.
- A [mixed dye client](RUNTIME_TESTS.md#mixed-equipment-tint-sources) still needs a live check. Embedded and XML definitions for the same target render separately. Inventory previews show the last source for that texture. A new shader or image between callbacks can stop the rest of the update for that mesh.

- In a Windows client simulation a later overlay listener could receive an installation already canceled by an earlier listener. Development verifies the pending installation between notifications and before attaching. Mesh rollback depends on the game accepting the old mesh again. The tests use a simulated parent and actor. [In-game overlay steps](RUNTIME_TESTS.md#development-checks-for-the-overlay-client) cover equipment swaps, both views and notification order.
- 0.13.0 is the first candidate with physical blank layers and the extended native overlay calls. Shader publication, the private controller and the order of attachment and menu callbacks need a Skyrim check. The backend leaves foreign namesakes in place. Dynamic faces with separate buffers are copied on a game task, so the overlay can follow a frame late.
- The optional template reader supports lighting materials with ordered float and RGB controllers, including constant, linear and cubic curves. Development also reads tension, bias and continuity keys within the usual −1 to 1 range. Compare uneven intervals and endpoint tangents with live playback. It stops at an unknown controller, cycle, foreign target or invalid curve so later indices cannot shift. Limits are 128 channels, 1,024 keys per channel and 4,096 keys overall. [Empty manager-controlled blend slots](RUNTIME_TESTS.md#development-overlay-animation-checks) support 1–32 inputs. The client must supply animation. Templates with prefilled blends, unsupported interpolation or unknown fields can still lose later controllers. A material override that changes an environment shader to a skin shader can prevent linking a managed environment scale channel. Effect-shader color changes on existing objects depend on an independent engine copy.
- Lighting templates for eyes need a skinned donor with eye data. Parallax variants need a UV channel, normals and tangents. Unsupported features and extreme material values can prevent installation. A supplied tint can select a skin shader. [Offline material checks](RUNTIME_TESTS.md#development-overlay-animation-checks) verify property fields and curve samples. They cannot verify that a specific combination of donor, shader and textures renders correctly in Skyrim.
- The development build adds [effect overlay templates](RUNTIME_TESTS.md#development-checks-for-overlay-materials). It emits a private property with source and greyscale paths. Scene objects, extra data and template controller links are omitted. The original texture set's secondary lighting slots do not apply to an effect material. Actual in-game property loading, texture availability, blending and animation remain unverified. The 0.17.1 ZIP predates these changes.
- The dye renderer accepts 2D sources through 8192 pixels per side and single cubes through 2048 pixels per face. It samples compressed inputs and publishes RGBA8 mip chains. It does not recompress textures or render cube arrays, volumes or separate masks per cube face. The largest outputs can require hundreds of MiB of temporary memory.
- A custom effect needs a compatible pixel shader with the standard two textures, sampler and layer structure. Source includes and additional resource bindings are unsupported. Missing effects fall back to the matching built-in mode or normal blending. The 15 comparisons cover pixel functions on WARP.
- Unequipped armor requires a positive inventory entry, a usable mask template and a stable ID or verified rank. An ambiguous selection is skipped. The observed 0.12.0 session had zero XML equipment definitions. Real equipment dyes, cross-owner changes, paint registration timing and NPC isolation remain unverified in game.

- After 0.17.1 a failed dye recomposition can keep the previous image only on a compatible private material and cache generation. Nested native notifications skip the active branch and stop at 16 branches. [Rendering and reentry tests](RUNTIME_TESTS.md#development-checks-for-selective-dye-updates) still need an engine client and a multi-slot item.

## Equipment and transforms

- Through 0.17.6 clearing a node destination after equipment replacement could send it to a detached bone. [Development checks](RUNTIME_TESTS.md#equipment-destination-ownership) cover this in a simulated scene. If the original parent has left the model and its path is ambiguous, unnamed, missing or longer than 4 KiB, the item stays on its current parent. A later rebuild of the model may be needed. The backend cannot force a scene to accept a move if both the destination and the original parent reject it.

- In 0.17.4 a burst of equipment events can retry the same missing EXTN file before its scheduled retry. The [0.17.5 change](RUNTIME_TESTS.md#skeleton-extension-retries) uses independent timers. Resources first available after all four retries still need a fresh equip or a replacement target.

- Through 0.17.1 a native client sending a non-null reference with form ID zero to a reference clear could affect other actors. The development build rejects that case and uses a separate all-owner selection. This was reproduced in an isolated transform client. No evidence links it to the player preset report. Native callers must still request a visible node update after clearing a reference. The Papyrus wrapper already requests it.

- In development, a worker asking for a missing base pose receives a miss and can use a later game-thread result on a subsequent call. Up to eight model requests can be pending. The caller must tolerate a miss when the model is absent, evicted, unavailable during loading or replaced. Template reads never traverse the game scene on a worker. Through 0.17.3 a failed read can stay cached until the next world. [Development](RUNTIME_TESTS.md#development-checks-for-skeleton-template-recovery) retries missing files after 1, 2, 4, 8 and 16 seconds, then at 30-second intervals while polled. A visible NPC may wait longer between polls.

- 0.15.0 reported four conflicting attachment skips on two NPCs during an existing-save session. Neither conflicting path was logged. 0.16.0 uses local and parent BODYTRI tags. When duplicate tags name an exact first-person and third-person pair, selection requires a known view. An unresolved owner is skipped. The 16 dual-path assets checked offline cannot identify the original in-game object.
- A BodySlide output can replace the files in a staged package. The deployed TNG sample passed. Some staged meshes needed separate TRI files or had missing or ambiguous shape names. The independent checker reports every declared target separately from rigid children.

- Equipment changes are observed from SKSE game tasks. Armor that needs new bones before its initial skin binding may require an earlier notification. A live EXTN sample and a real shared BNDT block are still needed.
- A private binding retains its identity. When several objects share a binding, the backend isolates the current actor first. The development tree preserves other providers' binding names, monitors missing targets and allows four timed retries for an unresolved template. The initial skin binding and actual shared blocks need in-game checks. Active equipment owns the reserved key `internal`.
- Legacy multiple-key transforms use hash iteration and a shared-pointer ordering when choosing a mode. The backend follows the folded name hash and MSVC traversal for composition. It chooses a deterministic owner by name when several modes compete. Conflicting overrides, historical rehash order and noncommuting rotations can still differ. Supported scale values range from zero through 100 and guard against nonfinite output.
- The reference commit's native scale-presence query deletes the scale, its scale-mode query checks the wrong key, and its Papyrus three-angle conversion is incomplete. The backend keeps queries read-only, returns stored modes and evaluates Euler angles. These deliberate differences protect existing clients and actor data.
- In the development tree the game thread can query an actor model before its first equipment scan, select the requested sex and read non-actor base models. Workers use published tables only. The template reader follows the primary NIF scene tree. Without a readable template, an empty-key request can fail. The live transform baseline is captured separately to preserve other runtime changes.
