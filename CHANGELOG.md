# Changelog

## 1.5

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

## 1.4

- Generate standalone thumbnails for player choices. NPC-only parts can still provide context, and attached meshes stay with their parent. Custom sliders above Skyrim's seven standard categories keep their thumbnails. Missing geometry on a player choice still reports a failure.
- Check every installer layout with Vortex’s native parser and verify the planned file destinations before packaging.
- Choose from eleven groups when loading a preset without changing race or sex. The original full Apply flow remains available.
- Inspect dependencies and repair missing cosmetics in memory. Unavailable makeup, tattoos and skin textures can be skipped. The editor checks the selected head and Sculpt hosts before applying.
- Undo and redo appearance checkpoints. Recover an interrupted session after reopening the editor and confirming the draft. A draft belongs to a race and sex and may be visible from another character.
- The combined installer includes the 1.4 movie and backend 1.4.0. The companion stays at 1.0.1. The existing co-save format, SDK and optional masters are unchanged. [Live test checklist](RUNTIME_TESTS.md#14-editor-tools).

## 1.3.2 public preview

- Recognize the standalone OpenRaceMenu 1.0.1 browser's temporary tint name for isolated JSON previews. Keep ordinary character imports and exports under their existing path rules.
- Apply the editor's missing-cosmetic checks in the 3D browser and show preset tattoos on the private preview model under the default player-only setting.
- Identify the standalone preview DLL when checking installed files against a combined package.

## 1.3.1 public preview

- Check both the active and base race before applying a staged NPC's face. Return failure while a switch is incomplete so Project Legacy can retry.
- Validate the rendered tint before exporting a character. Prefer staged DDS files and refresh the private face texture when the same name is reused.
- Add an offline Project Legacy script probe and a separate local generator for the December 24 ReLight Mood Pack's wizard lamp correction.

## 1.3 public preview

- Fix Vortex Lite's XML parsing error at line 1, position 39 in the combined installer. All 17 installation plans passed offline verification with the native installer engine.
- Bundle the OpenRaceMenu frontend fork and backend in one FOMOD. The backend and bridge now report 1.3.0. The bundled companion retains version 1.0.1.
- Read the native paint catalog in the texture picker, filter makeup by race and sex, and show the detected base skin texture path when available.
- Add an experimental Skyrim VR 1.4.15 option with SKSEVR 2.0.12 and the unmodified VR Address Library 0.328.0. Headset testing is pending. The installer offers the filename bridge, optional masters and Frost theme only on desktop.

## 1.2.4

- Expose a versioned native paint catalog and paged Papyrus lookup. Collect from multiple RaceMenuBase add-ons outside the editor on request. Include playable race makeup by tint type, sex and index.
- Read optional `Interface/openrm/skin.ini` settings for the editor and previews. Include the optional Frost skin. Recognize supported color and bitmap edits in the installation checker.
- Use the NPC's selected skin and private texture sets in normal-map correction. Read live skin paths with `NiOverride.ORMGetSkinTextures`.

## 1.2.3

- Added a choice of Standard or Filename compatibility for each runtime in the combined installer. The latter supplies the native `skee` bridge as `skee64.dll` for the DDNG and Poser Hotkeys Plus checks. No separate script patch is needed.
- Added checks for a mixed installation, unloaded or foreign DLLs, mismatched builds and conflicting bridges. The install checker verifies the optional DLL against its matching FOMOD.
- Retained the legacy DDNG generator in source only. Disable an existing generated override when switching to the new mode.

## 1.2.2

- Read version 2 SKEE texture references as string IDs on legacy SE saves. Malformed or missing references still reject the import.
- Skip already delivered warpaints when the current editor rebuilds its sliders. Record backend, UI queue and delivery times for troubleshooting.
- Added an optional local DDNG desktop override generator and a read-only script probe report. The player installer contains no DDNG or Poser scripts.

## 1.2.1

- Added a version-checked C++ API for SKSE plugins on Skyrim 1.5.97 and modern runtimes. The optional developer ZIP includes headers and a read-only 1.5.97 example. Existing SKSE messaging clients can continue using the same exchange.
- Keep playable custom head-part types out of Skyrim's seven native slider lists. Matching add-on sliders can select custom types 7 through 255, with empty models as reset choices. This addresses a potential crash during editor initialization. The original report still needs an in-game retest.

## 1.2.0

- Allocate emissive colors on Skyrim's heap and detach a borrowed color before allocation can fail. Check the SKSE Menu Framework version before registering OBody's optional after-render callback. Thanks to [kezc7](https://github.com/kezc7) for [report and patch #1](https://github.com/Coolythecoder/OpenRaceMenuBackend/pull/1) and [#2](https://github.com/Coolythecoder/OpenRaceMenuBackend/pull/2).
- Recover missing sliders, categories and paints when an add-on starts late. Load available translations for pluginless menus and keep unknown labels readable without changing their callbacks or texture paths.
- Let the editor preserve existing cosmetics when an absent plugin would otherwise prevent a preset from loading. Keep strict checks for the primary face, incompatible parts and Sculpt dependencies.
- Cancel one-sided NIF imports that would separate both eyelids from the eyes. No matching preset file is required to import compatible geometry.

## 1.1.0

- Combined both Skyrim builds into one FOMOD for Mod Organizer 2 and Vortex. Choose the version of `SkyrimSE.exe` to install the matching three DLLs. The optional masters checkbox adds both compatibility ESPs and their SEQ files. It starts unchecked.
- The installation checker accepts the combined ZIP, reports the installed runtime and detects mixed DLLs. It also checks any active compatibility masters against the same ZIP.
- Updated the backend and native bridge version to 1.1.0. Gameplay code and save data formats carry over from 1.0.2. The OpenRaceMenu 1.0.1 interface is still a separate requirement.

## 1.0.2

- Fixed a gray sheet and blank face in Sculpt with SMP hairstyles on both runtime builds. Shaderless physics helpers are excluded from rendering, picking and head export. The original parts remain on the character and still participate in live head identity checks.
- Preserved real hairlines and morphable parts. Added tests for mixed NIF materials and an off-screen comparison using a head, a visible hairline and three collision meshes.
- Clarified MO2 priority for the companion DLL. No changes to scripts, saves, optional masters or OpenRaceMenu interface files.

## 1.0.1

- Fixed uneven mirrored Sculpt strokes around the nose. Paired vertices now share brush strength and receive reflected displacements, even when triangle layouts differ. A mirrored stroke cannot drag a center vertex sideways. Existing edits, masks and undo history remain independent.
- Added a separate experimental Skyrim 1.5.97 package with SE layouts, game function IDs, log files and SKSE 2.0.20 queries for all three DLLs. The separate 3D preset-browser model is disabled on 1.5.97 pending verification of its native calls. The normal character editor and Sculpt renderer stay enabled.
- Added tests for mirrored strokes, the SKSE loader, versioned Address Libraries and package metadata. Both packages share the same scripts, optional masters and save format.

## 1.0.0

- Versioned the independent backend and native bridge as 1.0.0. The bundled OpenRaceMenu companion stays at 1.0.1. Gameplay code, save format, scripts and optional master records carry over from 0.17.10.
- Added [release notes](RELEASE_NOTES.md) and installation guidance for optional masters. The [profile results](RUNTIME_TESTS.md#current-profile-checklist) include the tester's OBody NG and High Poly Head reports.
- Improved package checks for version consistency and debug paths. The companion now records the PDB filename without the local build directory.
- Corrected two native implementation references in the [parity matrix](PARITY_MATRIX.md) and added regression coverage for locating their definitions.

## 0.17.10

- Restore saved player paint when loading closes, including on characters without Sculpt edits or custom face sliders. Recheck the available skin on both models and repair a lost texture or opacity on ordinary static overlays.
- Defer native installer callbacks until outside the loading menu event. Keep the existing co-save format, frontend and optional masters.
- Report eligible player paint in `CosaveCheck` and per-view matches in the backend log and installation checker. The [visual retest](RUNTIME_TESTS.md#01710-player-tattoos-after-reload) passed on the affected save and on a new slot after restarting Skyrim.

## 0.17.9

- In the first-person OBody player preview, temporarily raise a zero model fade to full visibility, including when it drops after the camera moves. Track the fade and the hidden flag separately. Preserve partial fades, actor opacity and individual equipment visibility.
- Recheck the preview after SKSE Menu Framework draws its windows when the event is available on the game thread. Keep the input checks as a fallback. Log the initial state, a later sample and any zero-fade correction. The [outfit removal test](RUNTIME_TESTS.md#0179-obody-preview-after-removing-an-outfit) passed on Skyrim 1.7.104. The backend corrected four zero fades during five player previews.

## 0.17.8

- Detect the player preview in OBody NG 5.3.0 when it takes a BodyMorph snapshot during a switch from first person to free camera. Temporarily show a hidden third-person player model in that preview. Restore the hidden flag on the same model when returning to first person. Leave the camera, individual equipment, actor opacity and preset values under their existing owners.
- Log the camera state, time freeze, visibility, fade and delay at the player snapshot. The [first-person preview and camera test](RUNTIME_TESTS.md#0178-obody-preview-from-first-person) passed in Skyrim. The backend revealed the player model on five openings, including one after reload.

## 0.17.7

- Keep the saved Horizontal, Distance and Height values when the same camera moves during recall. Preserve the other two rows on the first numeric edit and restore the saved Distance before applying a wheel step. Keep the original transform for Reset and editor exit.
- Separate embedded equipment tint masks from XML targets. Report each source in order and verify the current material before continuing after a callback.

- Keep unbound animation slots in order so later channels continue to play. Clamp finite starting opacity to the same range as animated opacity.
- Preserve glow, parallax, parallax occlusion, multilayer parallax, eye and snow overlay materials. Check that the donor has suitable vertex data. Clear incompatible feature flags when changing materials.

- Invalidate a skeleton table for all readers when Skyrim reports a different model or scene. Discard a pending load if the reference, view or world changes before publication.

- Keep the final Sculpt stroke in Undo history when the player switches to Camera or Presets with the brush held. Preserve an undeclared vertex count when Undo restores all original offsets. Check the active editor again after reading brush, mesh and import inputs.
- Accept full and light plugin IDs sent as signed 32-bit values by ActionScript. Skip individual unreadable directory entries and files without a name before the extension in the preset and head pickers.

- Tie the delayed preset tint restore to the character and the preset that supplied it. Retire the OpenRaceMenu 1.0.1 hair and transparent tint callback when another appearance takes over.
- Keep dye previews on the selected inventory copy after the first edit gives it a rank or unique ID. Reject conflicting ranks and list dye supplies in changed-stack order.

- Stop an old mesh operation from delivering its result to a new Papyrus wait with the same stack number, method and arguments. Keep the check in memory and re-establish it on reload.
- Stop BodyMorph callbacks across a game reload. Hold each reference while delivering its values or sending a Papyrus event. Check the selected skeleton when reading typed extra data.
- Read a single property, transform, tint or overlay membership without copying a character's Sculpt offsets. Copy only the material group needed when applying a registered override.
- Match Papyrus property index saturation and support stored queries across the 16-bit key range. Return zero removal bits for a non-null NPC whose FaceGen owner cannot be verified.
- Use one value for a custom face slider across the editor, native queries and mesh. Read aliases in preset order, keep untouched co-saves intact and enforce the channel limit before accepting a new slider. Follow the active head part list and prefer the selected form over a name match.
- Hold the external FaceGen rollback files through actor assignment. Recheck the switched actor and both files. Try to restore a rejected race before face edits start.
- Match native skin overrides against the complete armor and addon mask. Keep live, registered and explicit branch lookups distinct. Apply named edits to repeated geometry and an empty armor key to a one-shape branch.
- Stop notifying overlay installers when another listener removes the mesh. Recheck the source and view before attaching, leave adopted nodes in place and try to restore the old overlay after a refused replacement. Use the current outfit or face for a texture reset.
- Check both the biped and the equipment mesh before changing the body, armor, overlays or dyes. Keep valid detached skinned parts eligible. Reject delayed tint updates for a different actor or view and let a failed material request retry.
- Find a migrated inventory item by its verified ExtraRank when it has no live unique ID. Do not allocate a second dye record. Reject conflicting owners, IDs and ambiguous worn copies.
- Match low and high equipment shapes by name, indexed triangles and, when needed, texture coordinates and skin weights. Blend only the clone's positions. Handle split seams and different triangulations. Keep the high-weight shape if a counterpart cannot be established.
- Check NIF block sizes, roots, skin counts and dynamic position arrays before reading the scene. Refuse to convert older head templates when the body-part table disagrees with the skin partitions.
- Report global counts for `skee diagnostics` and detailed transform, overlay, override and inventory records for `skee dump`. The explicit `skee dump tints` command exports active equipment dye textures and preserves existing files.
- Deliver the eligible actors to each mod that registered between combined update requests. Cancel an equipment notification when the world changes during validation. Prevent two concurrent listeners from deadlocking when each removes the other.
- Keep a moved weapon or other node on the same actor when a mod replaces its original parent. Restore by the original bone or a unique path in that model. Roll back a refused attachment and leave other mods' moves alone during cleanup.

## 0.17.6

- Keep the other two saved camera values if the first number is entered before recall finishes, including zero. Recognize the same case on returning to the tab without moving the view twice. Distinguish Reset from arrow movement and numeric changes that reach the original position.
- Keep legacy body morph spellings and the registration order of different mods across edits, preset merges and saves. Expose owners to native and Papyrus visitors in calculation order. List each morph once per actor even if two owners used different capitalization.

- Follow declared NIF roots when choosing transforms, head shapes, masks and overlays. Preserve the movie's indices across null children and helpers. Accept reordered faces only when the indexed winding and triangle counts match.
- Choose the same named part in Sculpt and head export. Accept a unique match with different capitalization. Reject an incompatible named mesh before it can inherit a different part's material or bone weights.
- Read environment-map scale and texture clamping. Retain empty native blend controllers alongside direct curves in their original order so subsequent overrides keep the right index.
- After loading, allow a main-thread input frame to recover one late scene batch if its SKSE callback is still pending after 128 ms. New games wait for an attached cell and player model. Log time waiting separately from time spent running jobs.
- When a full face preset omits a category, use the target race's default or retire the obsolete part and its exclusive extras on a private NPC list. Honor the custom part filters when reloading playable parts. Leave editor repairs and hair-only patches selective.
- Reject a body edit before it exceeds the BODY or BNAM record size. Preserve the previous values, zero markers and registrations on failure.
- Check the combined size of saved appearances before applying a preset. Include mirrored NPC membership and remove retired base rows. Check that loaded appearances can be written back before publishing the restore.
- Preserve independent vertex edits when updating or clearing a body morph. Refuse a conflicting write to the same field. Charge changes to the history budget before touching the actor.
- Invalidate cached lighting triangles when a draw, strip length or vertex count changes. Read mutable index buffers again on the next mesh edit.

## 0.17.5

- Keep Horizontal and Height during a wheel zoom immediately after a new tab capture or a game-side camera move. Check the camera identity along with the menu and session.
- Restore each mapped NPC face texture independently on ClearPreset. Preserve outside changes across repeated loads. Direct LoadCharacterPresetEx calls no longer create a mapping.
- Check the final appearance record before applying a preset or publishing an external face. Drain earlier menu changes before a load and queued tint capture before a slider rebuild.
- Preserve body key order when exporting and loading a JSON preset. Skip body values owned by inactive ESP, ESM or ESL files during preset reads and keep zero markers. Use the same resolved data for preview and application.
- Keep unrelated skin, armor and weapon properties when applying a preset. Merge by slot, perspective and property index. Reject an oversized result before changing the actor.
- Give each skeleton extension its own four timed retries. Unrelated equipment changes no longer consume a missing model's retries.

## 0.17.4

- Remember the editor's Horizontal, Distance and Height offsets per save. Reopen the Camera tab without adding the offsets again. Keep fractional edits when zooming. Reset camera clears all three. Leave the original gameplay view intact. The new `[Editor]` setting can disable recall.
- Test numeric display, camera recapture, movement, zoom, Reset and disposal using the pinned 1.0.1 frontend. The read-only checker reports edits, save, load and restore separately.
- Preserve declared tint colors, alpha and template channels for native callbacks. Resolve texture selectors for individual shapes and choose the available armor model by sex and perspective.
- Show retained body values and zero-only additions by known owner in the read-only co-save comparison. Keep other owner names private.

- Retry unavailable custom face models and report unresolved active shapes separately from Sculpt positions.
- Retry missing skeleton files when the actor stays loaded. Preserve the order of base and extension poses, expire old worker results and recover the request slot after a failed task.
- Read player Sculpt layers directly from ORMB co-saves in the offline WARP and OpenRaceMenu input tests. Validate the complete transaction, player, sex and selected host before rendering.
- Distinguish a delayed first face check from a later match in the read-only installation checker. Report the number of worker wake limits and time to an exact dynamic measurement when the log provides timestamps.
- Recheck suspended AttachMesh and DetachMesh scalar arguments before a scene change and before returning the result. Skip a different actor, mesh, view or replacement request on a reused Papyrus stack when the VM exposes its parameters.

## 0.17.3

- The tester confirmed [three successful Sculpt checks](RUNTIME_TESTS.md#0173-results-on-two-saves) on 1.7.104. Existing and newly edited Sculpt positions stayed visible. A separate restart and no-edit session passed.
- Check the player's saved face on the main thread when the loading menu closes, including when the first scheduled check is still pending. Leave unrelated jobs and UI queries out of the close callback.
- Give a verified main-thread input frame one bounded pass when SKSE delivered work to a worker. Ignore stale callbacks and throttle worker retries. Apply the same scheduling change to the preview companion.
- Locate the current third-person head, compare displaced vertices in the dynamic mesh with FaceGen and refresh a detected reset without stacking offsets. Check again on player 3D, camera and load transitions. Report unavailable parts, divergent positions and repair attempts in the read-only installation check.
- Add worker-only queue, dynamic mesh and OpenRaceMenu Sculpt input tests. See the [live check](RUNTIME_TESTS.md#0173-third-person-sculpt-check). The 0.17.2 tester still saw the wrong face after 612 offsets matched on the CPU.
- Give native attachment groups a reset identifier. Protect newer groups against delayed cleanup. Recheck view and holder ownership before and after callbacks. Undo a rejected replacement only while the same slot is still available.

## 0.17.2

- Prioritize the saved player's face after a successful load. Match each Sculpt host against current FaceGen geometry. Recheck a delayed or replaced head and log offset and model refresh counts. Stop on editor entry or a different preset.
- Continue pending game-thread work without waiting for user input. Bound retries on loading workers and preserve the per-pass task and time limits. The backend and preview DLL use separate one-shot timers.
- Protect attach notifications against recursive re-registration and reject form ID zero in the tag provider. Add a combined Windows client for five native services alongside BodyMorph.

- Reject zero-ID references when clearing node transforms or material overrides. Include changed overlay and temporary owners in refresh requests. Exercise the native transform methods, callback removal and v1 through v3 serialization across DLLs.
- Check the owner, base item and unique ID again when reading a saved dye. Keep default armor masks active when NPC overlays, tangent correction and hair tint are all disabled.
- Include actors with only temporary materials, pending texture work or overlay nodes in unload cleanup. Discard rejected material rows and check each mesh owner before applying a collected change.
- Read the current armor models in each view. Allow embedded and XML defaults without an inventory instance, withhold ambiguous saved dyes and skip conflicting or foreign branches.
- Protect the first hair readback entry at the 4,096-paint limit. Supplement playable race warpaints with available built-in masks. Check the four extra paths when the optional scale quest is present.

- Keep waiting for selected custom slider geometry when hair or eyes arrive first. Check the matching TRI extension and base only during editor entry or a delayed check.

- Restore NiOverride’s Papyrus level 8 and accept the UIExtensions category callback. Check literal getter results, string registrations and named-state cleanup. Exercise selected paths from all 19 observed deployed clients offline.

- Exercise all 39 Override v2 entries with an independent Windows client. Verify that transient node, armor and skin values remain outside saved appearances. Skip registrations against deleted or unnumbered actors.
- Call overlay installers outside the callback lock. Suppress recursive delivery of the same node and defer same-key replacements until the next notification. Exercise all 25 Overlay v2 entries using a separate Windows client.
- Preserve standard, FaceGen, hair and skin lighting templates and their shadow flags. Respect key 7 tint conversion. Read effect overlays into a private, one-property SSE stream with independent color, falloff, alpha and UV animation. Restore the previous shader and blending pair on rejected setup when still owned. Live engine verification is pending.
- Validate the target palette and reserve NPC face memory before a race switch. For an external character, publish both FaceGen files before asking the game to switch. Restore the previous files if the game rejects the target. Preserve the original staging link on rollback.
- Export fresh neutral FaceGen bones with their original flags and skin bindings. Omit unrelated template nodes. Preserve the stock child-eye shader marker. Report missing lighting and incomplete bone weights with the affected shape. Test both static and dynamic skinned faces.
- Exercise the OBody NG 5.3.0 interface across DLLs. Add read-only replay of backend body records with separate and shared C++ runtimes. Document the allocator constraint on the extra cached-name method.
- Preserve the original and last applied face positions when a selected part temporarily disappears during editor startup. Release the old engine objects. Recheck missing geometry on existing game frames and stop on an edit, timeout or replacement session.
- Match the MSVC x64 ItemData v3 observer positions. Reject ambiguous equipment transfers and deliver the original UID once after a confirmed removal. Test ItemData and TintMask with separate native clients.
- Retain a working dye texture when an updated slot fails to render on the same material. Suppress callbacks for the failed replacement. Recheck every returned texture after client calls.
- Protect Sculpt edits against an intervening preset, reset or changed host. A mask or camera action leaves saved geometry alone. Report existing offsets on entry.
- Check the editor’s separate tint array when it exists. Keep shared texture paths under primary control. Sample loaded players even when first-person view hides the head.
- Queue missing skeleton table reads without blocking calling workers. Recheck reference and world identity on the game thread. Discard cached models on race and scene changes. Validate skeleton NIF headers before parsing.
- Read tension, bias and continuity keys on lighting overlay animations. Check the full shader controller chain before retargeting a private copy.
- Keep explicit native and Papyrus player preset changes made during editor startup. Prevent an old mapped NPC face from being restored on a different race.
- Keep exact saved Sculpt offsets on untouched vertices and on undo. Clearing a mesh now also clears sub-pixel offsets that round to zero in display coordinates.
- Report the logged backend version, editor-entry differences and carried-over vertices in the installation checker. Separate a stale log from a newer package.
- Add a read-only comparison of the native player face against a preset or a second save. Resolve full and light plugin identities independently of load order.

## 0.17.1

- Compare a recent gameplay face with the first matching editor session. Restore changed native values once, preserve newer edits, and skip a different race, sex, player base or world. New Game starts without a previous face. This addresses a 0.17.0 reset reported after reopening an existing character. Live confirmation is pending.
- Avoid applying Sculpt offsets twice when FaceGen copies an edited head. Refresh the displayed layer after editor initialization. Report completed Sculpt sessions, masks, mirrored changes and history movement. Compare saved vertex changes independently of body values.
- Keep distinct bone palettes and auxiliary channels on full vertex streams that share a common shape.

- Defer scene resource destruction to the game thread when a loading worker clears a world. Drop old attachment IDs before another world can reuse them.
- Restore static and dynamic face lighting per vertex while preserving other edits. Read triangle strips and converted index lists with checked lengths and winding. Validate half-precision mesh streams in the independent asset checker.
- Distinguish queued menu rows from accepted slider and tint updates. Warn when both calls fail and the Sculpt movie is unavailable. The installation checker now recognizes missing UI files without a reference ZIP and distinguishes the last logged editor from a later deployment.
- Preserve other providers' binding names on equipment changes and isolate a skeleton block even if it becomes shared later. Monitor missing extension targets and cap retries for failed loads. Extend base-pose queries to models outside the active equipment cache on the game thread.
- Check suspended mesh calls against the current Papyrus frame before changing the scene and before returning a result. Recover a legacy request with missing strings when its typed arguments and surviving saved fields agree. Bound each poll and retain the result across a temporary VM outage.

## 0.17.0

- Rebuild the companion against [OpenRaceMenu 1.0.1](https://github.com/Wuerfelhusten/open-racemenu/releases/tag/v1.0.1). Keep the queued preview fixes. Restore saved custom hair before opening the palette and support choosing palette index zero. Verify nested head import, limited categories, controller actions and ultrawide layout against the new frontend.
- Create shaders and buffers on the device that owns the rendering context. Keep the engine-loaded Sculpt DDS and the game's render state. Update trackball rotation, pan, brush sampling, mirrored picking and camera axes.
- Match keyed morph and skeleton traversal more closely, including through copies and serialization. Keep explicit data available when automatic mesh updates are disabled. Filter irrelevant load and deletion events and reject obsolete actor cleanup jobs.
- Give overlays separate timed controllers for scalar and color changes. Restore all nine shader texture slots. Check live material reads, deferred callbacks and actor attachments against the current scene. Separate client, menu and loading holds on source textures.
- Fall back to legacy slots after unreadable JSON and support tint export without requiring a compatible head rig. Make interface lookup case-insensitive and check the full public method table against the reference.
- Extend the read-only installation check with menu file comparison, OBody log correlation and dependent plugin record checks. Keep the optional full ESPs separate. Record later 0.16.0 save tests and remaining live checks in [Runtime tests](RUNTIME_TESTS.md).

## 0.16.0

- Hold queued scene and preview work until Skyrim's game thread can run it. Retire stale tasks and removed actors, bound each drain and spread pending actor updates across frames.
- Release renderer and skin locks during CPU deformation and native callbacks. Recheck the actor, buffers and scene before publishing. Prevent a cache clear from being undone by a concurrent TRI read.
- Select morph files by shape and ancestor when armor has multiple BODYTRI declarations. Handle an unavailable alternative and distinguish matching first-person and third-person filenames when the view is known.
- Scan nested TintData XML directories in case-insensitive path order. Preserve the active catalog if discovery itself fails.
- Preserve enumerable empty node and owner names across component removal, equipment refresh, save and reload. Prevent a discarded Sculpt head from appearing in a replacement session.
- Add read-only co-save comparison, SKSE load-order translation, client PEX replay, Address Library checks, multi-file asset tests and upstream preview parser tests. Record the observed 0.15.0 New Game and original-save sessions separately from the new build.

## 0.15.0

- Fixed a repeatable override task loop under a persistent thread mismatch. Deferred the New Game actor scan and flush until the player has a loaded cell and 3D. Removed duplicate load-event work and moved menu texture release to a game task. Both reported 0.14.0 hangs need in-game retesting.
- Validate the whole ORMB or SKEE import before replacing live data. New writes declare the expected record count. Added diagnostics for rejected, skipped, unresolved and unsupported data, including legacy blend names.
- Corrected version 1 item handles, validation of unresolved dye rows and record identity checks. Preserved older ORMB saves, the current merge mode, callbacks and unique task tickets.
- Added SKSE readers for suspended attach and detach operations. Recoverable operations rejoin the existing queue. Lost string addresses cannot be reconstructed.
- Matched the optional full masters' hair color and light settings, tightened quest, alias and SEQ checks, and recovered saved quest colors and tint slots when possible. Added a temporary character creation lamp with session cleanup.

## 0.14.0

- Separated equipment, transform, morph, overlay and override update queues. Restored typed flushes and ordered callbacks. Protected pending attachment work against duplicate or stale execution.
- Extended native transform serialization, attachment observers, head-part labels and console diagnostics. Preserved registered morph names after their last owner is cleared, including through optional `BNAM` records.
- Matched the 190 compiled native contracts, restored missing script defaults and parameter names, corrected the legacy morph owner and implemented scale ranges, bone checks and both player views in the optional quest.
- Corrected dye visitors, missing type sentinels, template colors and texture mappings. Separated live and stored overrides, made group application selective and preserved diffuse paint on Papyrus resets.
- Added compiled quest tests with simulated services, plus actor-update, attachment, destination and transform-record cases. Documented private ABI differences and the remaining live checks.

## 0.13.0

- Added the concrete Overlay v2 entry points, normal and spell slots, independent blank textures, custom template reads and live-only resets. Kept stored overrides across resets.
- Isolated lighting and effect properties. Moved controller operations to the shader and added a private opacity controller for spell layers. Restricted targeted updates to their armor, skin or node scope.
- Added validated DXBC and HLSL effects, six-face cube output, compressed texture sampling, shader-role lookup and bounded caches. Corrected translucent blending and the degenerate normal case.
- Added identifiable unequipped inventory armor, verified ranks, atomic color batches, remapped layers, targeted skin and hair updates and restoration of inactive texture channels.
- Added offline tests for effects, animated templates, ownership changes and paint rollback. Both local paint add-ons and all 366 referenced textures passed the offline checks. Live validation is pending.

## 0.12.0

- Added a typed contract and a source-linked review of each of the 47 registered menu callbacks. Corrected failure results, optional dye clears, filter labels, body preview sums and per-movie behavior.
- Added binary v3 preset writing with distinct light-plugin aliases and support for a direct load without preview. JSON remains the full-fidelity format.
- Refined brush normals and smoothing. Queued history rows use copied labels and expire with their editor. The display still uses the engine-loaded DDS.
- Added topology checks for multi-part imports, fresh game-task capture for head export, skin palette and weight checks, bone bounds, live material values and a linked face tint. Unsafe or incomplete templates cancel export.
- Added an independent FaceGen and DDS byte reader and a repeated display lifecycle check. Documented the clean 0.11.0 Sculpt startup after the Faster Archives repack was removed.

## 0.11.0

- Added a startup configuration manager, a commented INI, [settings guide](CONFIGURATION.md) and a reproducible comparison with the pinned reference. The sample leaves all legacy overrides intact.
- Added optional early exchange, bounded parallel body morphs and configurable deferral. Idle checks reuse mesh decisions after releasing decoded TRI files.
- Added template-race slider inheritance, configurable race and gender filters, preset availability and mapped NPC face recovery.
- Applied overlay, tint, hair and inventory preferences to private materials. The inventory preview matches the selected armor by unique ID or verified legacy rank.
- Added configurable perspective projection, selection, brush properties, cursor, colors and an offscreen GPU resize for custom Sculpt resolutions. The engine-owned display DDS stays at 1024 square.
- Added optional skin-to-bone reset on export with a geometry round-trip check.
- Separated intermediate build output from verified ZIPs and included Debug test reports in the milestone validation.

## 0.10.0

- Added indexed BodyGen rules for both sexes, face template inheritance, leveled actors, faction intersections and explicit exclusions. Automatic generation yields to existing keys and OBody.
- Added normal and tangent reconstruction for packed skin streams, mirrored UVs, locked normals and seams. Face work is queued on the game thread. Armor normal-map corrections use private shader copies.
- Added private Direct3D vertex uploads, configurable rebinding and GPU copying. Dynamic updates compare the live array before publication. Invalid layouts are skipped.
- Added cached morph names to the extended native interface and corrected string visitation, cache budgeting, inverse transform output arrays and Euler angle conversion.
- Added read-only asset and installation checks. Clarified how a separate Vortex repack kept RaceMenu face morph assets deployed after uninstalling the original mod.

## 0.9.0

- Added equipment extensions, skeleton template reads, binding names, high heel offsets and scoped restoration on equipment and scene changes.
- Matched original merge mode 2 and four scale calculations. Fixed a co-save round-trip issue with distinct case spellings under different owners.
- Added direct Sculpt history controls and a 512-action history limit.

- Improved body update scheduling, material processing, playable-race paint enumeration and installation checks.
- Preserved other actors when a legacy body group lost its actor ID.
- Added offline replay of actual saved sculpts and more Direct3D checks.

## 0.8.0

Added optional full compatibility masters, latent mesh attachment support and skinned NPC head export.

## 0.7.0

Published Sculpt through a packaged DDS and added original SKEE co-save import.

## 0.6.0

Changed head capture to validated template geometry, added native face and tint services, and aligned appearance save and load limits.

## 0.5.0

Introduced Sculpt, head transfer, native presets, CharGen and console support.

## 0.4.0

Added custom morphs, paints, overrides, overlays, item data, dyes and native attachment services.

## 0.3.0

Added the native interface bridge for body morphs and node transforms, and isolated preset previews.

## 0.2.0

Added player preset save, load and slider refresh.

## 0.1.0

Introduced the independent menu backend for character creation.
