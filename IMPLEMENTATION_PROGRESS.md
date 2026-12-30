# Implementation progress

## 1.5 preview memory

The optimized 1.5 build passed the [desktop smoke test](RUNTIME_TESTS.md#15-desktop-smoke-test). The game loaded the matching interface, backend and bridge. The tester confirmed in-game operation.

The companion uses a single on-demand head-part worker. The latest visible window replaces pending work. Partial passes keep unseen thumbnails. The browser stops speculative 3D requests and limits retained scenes, materials and masks. See [runtime checks](RUNTIME_TESTS.md#15-preview-memory).

## 1.5 saved Sculpt projects and reusable looks

The editor now saves explicitly named .ormlook and .ormsculpt files under
CharGen/OpenRaceMenu. The key uses the race's source plugin, local object
number and sex. A saved look fills a comparison slot. Applying it retains
unrelated body owners. A project rebuilds the layer stack from its saved
base after checking the live head. The existing conditional mesh update
publishes all hosts together. Neither feature requires a new co-save record.

The [1.5 saved project and look checks](RUNTIME_TESTS.md#15-saved-projects-and-looks) are pending.

## 1.5 combined editor update

Version 1.5 combines the editor tools, saved projects and preview optimizations. The existing EditorAction
binding exposes numeric preset blending, A/B appearance comparisons and
temporary Sculpt layers. Partial imports compare the captured appearance,
source file and requested settings again at confirmation. A/B uses the
same validated snapshots as undo and redo. The visible layer composite
uses the existing Sculpt offsets in presets and co-saves.

Keep Skyrim SE 1.5.97, modern desktop and experimental VR as separate
native choices in one installer. Verify the 16 desktop and 17 combined
installation plans with Vortex's native parser. [Individual tool checks](RUNTIME_TESTS.md#15-editor-tools)
are pending for 1.5.

## 1.4 editor tools

The bundled movie calls the additional CharGen EditorAction binding for dependency
checks, selective loading, history and recovery. The existing full preset load
and the 47 original Scaleform signatures remain separate. Selection validates
the current player, file contents and settings again at confirmation. History
records ordinary preset JSON inside a private recovery envelope. The SDK and
co-save schema have not changed. See the [manual tests](RUNTIME_TESTS.md#14-editor-tools).

## 1.3.2 preset previews

The standalone client sends a generated tint path outside the normal CharGen
tree. The native host reproduced rejection of this request with all four
apply flags. The adapter now recognizes the generated name only as a preview
request. It passes the validated JSON preset path to the same isolated actor
loader as the bundled companion. It never reads or writes that tint path.

The first detached clear skips empty registrations. The preview uses
transient appearance and body data, refreshes after the model is ready and
skips queued transform updates. The original report supplied no preset or
logs. Live rendering and cleanup still need the [runtime check](RUNTIME_TESTS.md#preset-preview).

## 1.3.1 Project Legacy compatibility

Explicit CharGen NPC loads check the base and active race before editing a
vessel. A temporary runtime race can differ from the NPC base. A switch now
reserves missing face data and rechecks assignment in either case. The code
retains the existing shared-base guard and only rolls back a coherent prior
race that it still owns.

Character exports validate the face DDS before replacing the slot pair.
Imports prefer newly staged loose files. Rebinding invalidates the actor's
previous tint material and uses an independent GPU image for eligible exported
face textures. The preset schema, co-save, Papyrus signatures and frontend
remain unchanged. See the [client probe and test plan](RUNTIME_TESTS.md#project-legacy).

## 1.3 public preview

The combined installer selects one runtime and one bridge. The interface and scripts
are shared. The desktop FOMOD options are hidden for VR. SKSE sees backend and
bridge version 1.3.0 and the forked companion version 1.0.1.

The [frontend fork](https://github.com/Coolythecoder/open-racemenu/commit/d6396d52a623b135139c59d3888bc44a52718eeb)
provides the companion and a UI-only target. Its picker reads the native paint catalog
and displays the attached skin path. An offline picker replay retained 1,302 registrations
from eight local scripts. Asset availability and rendering require separate checks.

The [VR target](VR.md) uses its own loader gate, address checks, player tint
layout, renderer locking and menu hooks. The headset session is outstanding.

This is the engineering log for the comparison against [SKEE at cf9f411](https://github.com/expired6978/SKSE64Plugins/tree/cf9f41119c9c9759072d1521f80b063c96c496d9/skee64) and [OpenRaceMenu at 04649d6](https://github.com/Wuerfelhusten/open-racemenu/tree/04649d66252c3ba0668a1fd8fb9c232b0f6a1247).
[Parity matrix](PARITY_MATRIX.md) tracks contracts. [Known issues](KNOWN_ISSUES.md) records limits. [Runtime tests](RUNTIME_TESTS.md) describes manual verification.

## Baseline and evidence

The audit began with 0.8.0. Comparison with its archived source found no missing files. Work continued in the existing tree. All 35 modified and seven new files at the start of the parity audit have been retained or advanced. The 0.8.0 and 0.9.0 archives remain in the release folder.

On 21 December 2026 a Skyrim 1.7.104 and SKSE 2.3.1 session with matching Build 8 files recorded a native BodyMorph v5 connection for OBody, player mesh updates, preset load, node-scale slider registration, a seven-part Sculpt session and a subsequent co-save. The optional masters were active and a separately repacked copy of the RaceMenu assets was present. The original mod had been uninstalled. That run cannot establish independence from the original assets. See [runtime evidence](RUNTIME_TESTS.md#archive-provenance).

## 1.2.4 paints and reskins

The new ORM_PaintCatalog v1 service shares a bounded registry with CharGen. Ordinary menu submissions and optional ORM_RequestPaints callbacks feed the same catalog. It keeps extended texture channels and quest IDs. Race entries identify sex, tint type and layer index. Snapshot visitors run outside the registry lock. The editor retains its separate selection state. Reverting the world clears the catalog. No co-save records changed.

The companion reads optional skin settings after the normal OpenRaceMenu preferences. The backend reads panel tints on the UI task and tracks each successful panel per movie. Frost adds one optional INI. Character materials respect NPC skin priority and a private texture set's normal space. NiOverride can return the active shape's named texture paths. See [validation and remaining tests](RUNTIME_TESTS.md#124-paints-and-reskins).

## 1.2.3 DDNG and Poser Hotkeys Plus

The FOMOD selects one build of `NativeBridge.cpp`. Both retain the SKSE name `skee` and the SKEE import handler. The optional build exports a versioned record with a runtime identifier and readiness flag. The backend checks that record before activating alongside `skee64.dll`. Optional early registration can resume when the bridge loads second. A conflicting file left after a failed load blocks activation at post-load. The installer checker verifies the chosen DLLs against the same package. [Offline probes and live checklist](RUNTIME_TESTS.md#123-ddng-and-poser-hotkeys-plus).

## 1.2.2 save import and editor rebuilds

The [SE override writer](https://github.com/expired6978/SKSE64Plugins/blob/7ffff9afb35ce9cae5e26f8bdbf86367b75e29b8/skee/OverrideInterface.h#L233-L236) labels its third override revision 2. Its [string table](https://github.com/expired6978/SKSE64Plugins/blob/7ffff9afb35ce9cae5e26f8bdbf86367b75e29b8/skee/StringTable.h#L143-L147) supplies 32-bit IDs. The importer now handles those references and earlier explicit IDs while retaining the local ACTM literal encoding. Checks for invalid IDs, record boundaries and input limits remain in force. No save writer changed.

OpenRaceMenu 1.0.1 retains the texture catalog across slider changes. The backend records only accepted warpaint batches per movie, filters exact rows on rebuild, and clears the cache on close, reset or a new binding. Initial publications and the hair request remain intact. The cache holds at most 4,096 rows. Extra paths continue to be sent. [Offline results and pending tests](RUNTIME_TESTS.md#122-save-import-and-editor-rebuilds) cover migration, the pinned frontend and DDNG.

## 1.2.1 direct API and custom head parts

Both builds publish the built-in services after the post-load provider decision. The SDK validates each requested interface version independently. The legacy exchange and its OBody-specific adapter are unchanged. The new client fixture calls the production export from a separate executable. The example is excluded from player files.

The data-load guard separates extended head-part types before Skyrim constructs its seven native arrays. The [runtime notes](RUNTIME_TESTS.md#121-direct-api-and-custom-head-parts) distinguish the reported slider crash from the offline coverage.

## 1.2 compatibility fixes

The backend now allocates owned emissive colors on the game heap and checks the SKSE Menu Framework version before registering the optional OBody render callback. Menu scripts can recover add-ons that missed startup and use readable labels for missing translations. Install the updated scripts with their matching DLLs.

The preset browser can retain current cosmetics when a plugin is missing. Sculpt checks eyelid contacts before applying a face or eye mesh alone. See the [offline results and outstanding in-game checks](RUNTIME_TESTS.md#12-compatibility-fixes). Save formats and optional masters are unchanged.

## 1.1 installer

`tools/release.py --se` produces one FOMOD alongside the standalone build outputs. The installer shares scripts, configuration, textures and documentation across runtime choices. Only the three DLLs vary. One optional selection adds both compatibility masters and their SEQ files. The [1.1 test plan](RUNTIME_TESTS.md#11-installer) covers each runtime with and without the masters.

## 1.0.2 Sculpt preview

Sculpt skips non-morphable extra parts with no NIF or live shader. The [Eldergleam retest](RUNTIME_TESTS.md#102-smp-hair-and-mod-organizer) confirmed that all three plugins loaded and mirrored strokes worked on a male Nord. The original SMP hair combination has off-screen coverage only.

## 1.0.1 test builds

Sculpt pairs reciprocal vertices on the head template before a stroke. Regression tests cover uneven nose triangulation, center vertices, existing edits, seams and masks. The SE-only build uses the [SKSE 2.0.20 loader](https://github.com/ianpatt/skse64/tree/v2.0.20/skse64), SE object layouts and a separate preset browser path. The isolated 3D preset model remains disabled on SE pending verified resource lifetime and process exit handling. See the [in-game checklist](RUNTIME_TESTS.md#101-mirrored-sculpt-and-skyrim-1597).

## 1.0.0 release review

The release preserves the 0.17.10 gameplay code and co-save format. A second contract review covered 193 native entries, 47 Scaleform callbacks and 190 reference Papyrus functions. The backend adds four Papyrus helpers. The inventory tool now resolves the concrete definitions of `ItemData.Revert` and `Overlay.GetDefaultTexture` correctly. The configuration review covers 143 reference options and one editor option.

These counts measure API coverage. The [matrix](PARITY_MATRIX.md) records remaining behavior differences, including `ItemData.OnAttach`, `Overlay.InstallOverlay` and `TintMask.ApplyMasks`. Keep the [0.17 observations](RUNTIME_TESTS.md#current-profile-checklist) separate from the [1.0.0 launch check](RUNTIME_TESTS.md#100-release-check).

## 0.17.10 player paint restoration

The [0.17.9 reproduction](RUNTIME_TESTS.md#01710-player-tattoos-after-reload) isolated an appearance with two textured nodes and no face layers. Both marks were visible after closing the editor. The previous priority check required Sculpt or a custom slider. The general actor scan ran late, and submitting the restored actor batch alone did not establish paint attachment.

The successful save-load event now arms one player check for eligible paint, face layers or both. It reads current values on the game thread, respects temporary view-specific changes and skips FaceGen work for paint alone. It uses the existing overlay installer only for selected slots. It leaves unrelated slots and NPC scheduling alone. When a client has registered an installation callback, the paint pass waits for a game task outside the menu event.

The check reacquires the skin and anchor after publication. For ordinary static materials it compares diffuse path and opacity against the live shader. A repair restarts the stability checks. A new world, preset revision or editor session invalidates old work. The PaintLoad test covers the two reported opacity values, missing skin, a last-pass material reset, mixed face and paint, and cancellation. No save migration is required.

**Live retest passed on 27 December 2026.** The tester confirmed the marks on Save 2, in both views, through an outfit change and on reloading Save 3. The fresh session on 0.17.10 matched both slots in both views at loading close and on three more passes, including after the body attachment refresh. Save 3 retained all ten saved paint properties. See the [runtime evidence](RUNTIME_TESTS.md#01710-player-tattoos-after-reload).

## 0.17.9 OBody visibility after an equipment change

The tester also confirmed [physics, skeletons and equipment on the normal save](RUNTIME_TESTS.md#normal-save-on-0179) during regular play with 0.17.9. This completes the routine checks for that profile. The separate 0.17.10 session covered tattoo restoration on a test character.

The [two failed previews](RUNTIME_TESTS.md#outfit-removal-on-0178) both cleared the player model's hidden bit. The second model also had a zero fade. The first initially had a fade of 1. OBody queues a camera update after the snapshot, so the opening value alone cannot establish subsequent visibility.

The game thread now tracks `BSFadeNode::currentFade` independently of the hidden bit during a confirmed first-person OBody player preview. It can raise an exact zero and return it on the same model when switching to an NPC or returning to first person, provided the value is still the one the backend wrote. It discards ownership after an outside change, root replacement or world reset. It does not change the actor's process alpha, individual child meshes or any save record.

The optional [menu event](https://github.com/QTR-Modding/SKSE-Menu-Framework-3-API/blob/1dcb70179076aae4ab626f43c5baab2735ca5877/SKSEMenuFramework.h#L43-L66) runs [after window rendering](https://github.com/QTR-Modding/SKSE-Menu-Framework-3/blob/a63fb6c8e40cd12e9f835c731db8703f84a5c564/src/Hooks.cpp#L353-L441). This provides a second opportunity to check the active model while a menu consumes input. Worker callbacks cannot update the scene. The [0.17.9 live test](RUNTIME_TESTS.md#0179-obody-preview-after-removing-an-outfit) passed. The game-thread callback ran. The backend corrected four fades across three of the five player previews, including a drop to zero 103 ms after opening. The tester also confirmed the OBody test. The re-equipped player in Save 58 matched all 442 keyed body values and the appearance record from Save 56.

## 0.17.8 first-person OBody preview

OBody NG 5.3.0 (local source revision `59fd041`) starts its free camera before collecting a preview snapshot through `VisitMorphs`. The player uses their own third-person model. The client excludes the player from preview copies. The snapshot can arrive before the game reports the camera change.

Only the OBody sender receives a separate BodyMorph entry point. It shares the normal store, native version, callbacks and service registry. The game thread checks for a player snapshot, first-person origin, free camera, frozen time, disabled idle camera and a distinct third-person root. It can clear that root's hidden flag while the player is selected and undo its change on returning to first person. NPC snapshots stop the reveal. Rebuilt roots require a fresh snapshot. A world reset discards the request. No save format, hotkey, interface file or OBody binary changes are required.

NativeAPI tests check the sender and the shared registry with the 5.3 client declarations. OBodyPreview tests exercise both event orders, repeated hiding, NPC selection, cancellation, model rebuild, rapid reopen, timeout and world reset. The [live first-person preview and camera test](RUNTIME_TESTS.md#0178-obody-preview-from-first-person) passed. Five player openings each triggered a single reveal. Neither Serana opening triggered one. Save 56 loaded all 1,120 records, with separate OBody changes for the two targets.

## 0.17.7 camera recall and mod compatibility

### Camera movement during capture

The OpenRaceMenu 1.0.1 replay reproduced a second timing window. The camera moved five units between capture and the first edit. Entering Horizontal 17.5 after loading values of 12.1, −4 and 8.1 then saved 17.5, 0 and 0. The callback now uses the current translation when the captured position, request serial, original pan origin, active movie, root and axes agree. The original transform stays available for Reset and disposal. Camera and CameraInterop cover the queued update, wheel, immediate edits, zero, stale capture and later recapture. The [27 December live test](RUNTIME_TESTS.md#0177-test-build) passed on Skyrim 1.7.104. Save 3 stored and restored 45, 21 and −8 in the same game session. The tester confirmed the fix. The Save 2 and 3 body, appearance and item payloads were identical. The tester confirmed the same values after a fresh launch. Immediate input, wheel zoom and Reset still need live checks.

### Mixed equipment masks

TintMaskInterface.cpp lines 170–221 collect embedded declarations first, then XML. The earlier backend combined both in a map keyed by texture and mask number. A collision could remove an entire notification or mix unrelated layers into a color request. Each source now has its own pass and update filter. Pending work checks the property, material and watched images after callbacks. The equipment and inventory paths choose the last source for each texture. Dyes covers equal indices, separate texture slots, selective updates, cancellation and callback declarations. [Rendered results](RUNTIME_TESTS.md#mixed-equipment-tint-sources) pending.

### Overlay lighting and controller order

The broader scan included deployed loose meshes and both Skyrim mesh archives. Four models had an empty non-managed brightness controller before a keyed V offset. Aborting at the first slot lost the second. An unbound controller now retains its clock and index without writing values. A foreign target, invalid reference or unknown channel still stops the chain. A separate case affected seven effect and 36 lighting properties with finite starting alpha outside the display range. They follow the same opacity clamp as animated values.

The lighting reader previously skipped six synthetic features. Five occurred in the local scan. The new conversions use CommonLib's typed material constructors and preserve both eye centers, layer thickness and scale, sparkle parameters or occlusion settings. A tint override dispatches against the actual destination before writing any feature fields. The overlay keeps the template diffuse and takes the secondary textures from the actor or an explicit texture set. The [independent check](RUNTIME_TESTS.md#development-overlay-animation-checks) uses only property data on a synthetic shape. Live shader activation and animation managers still need a game test.

### Skeleton reads during replacement

A main-thread lookup could find a new scene or model while a worker still had access to the old published table through a different registry. The scene table and fallback base lookup now share one lock and serial sequence. Resource loading and node queries run outside that lock. Publishing a replacement cancels obsolete base requests and a new scene observation retires the previous view, even when no equipment event arrives. A missed publication is detected by the normal actor scan.

SkeletonScene covers a changed path at the same address, a changed address with the same path, two perspectives, a sex switch and an unload during inspection. A concurrent reader checks both base and extension nodes over 1,024 replacement cycles. It passed 40 repetitions per Windows configuration. A first worker lookup without any published view can still miss while waiting for the game thread.

### Sculpt history and menu calls

Replaying the 1.0.1 hide handler with a stroke in progress left zero history entries when the task ran after switching tabs. Undo then sent no native command. The active panel now receives the row during EndPaintMesh, after publication and drawing release their locks. Other clients retain the queued callback. SculptInterop exercises 14 scenarios including hide, reenter, undo, redo and undo again. Brush and mesh updates check the original editor after movie property reads. Import and clear collect the input before applying any change. The [Camera tab switch test](RUNTIME_TESTS.md#sculpt-history-when-switching-tabs) passed on 0.17.7 with three backward and three forward steps. All 514 edited vertices matched on loading Save 4 and again 22 seconds later.

The original 612 and 651 offset saves were no longer present for this replay. Both current new-game slots lacked player Sculpt offsets. Generated sets of the same sizes on the installed 996-vertex single-shape head reproduced a change to missing vertex-count metadata after undo. Sculpt now preserves an unspecified count on full restoration while recording the mesh size for new edits. With or without a declared count, both Windows configurations passed all 14 scenarios per set. On D3D11 WARP, Clear changed 57,808 and 58,926 pixels respectively. Undo restored the full image and all stored values in both cases. The model's hash was unchanged.

Checked GetSliderPartData against Menu.as and compat/Skee.as. The 1.0.1 frontend still excludes add-ons from the parts browser. GetModName and the race picker accept the signed number resulting from an ActionScript bitwise operation, while slider and part indices still require nonnegative integers. The nested head picker test uses accented and CJK characters and exercises a parent-folder round trip.

### Delayed preset colors

OpenRaceMenu 1.0.1 waits 500 ms between LoadPreset and ReloadSliders. A second assignment can keep both race and sex. Both the native refresh and the saved mask array now require the same world, player base, race, sex and preset revision. The browser may still choose a different race and sex before the initial load. The frontend sends hair and exact-zero masks again after the native reload. ReloadSliders replaces only a stale, backend-marked sync payload with an empty tint list. No movie object enters a queued task.

Menu checks single-use snapshots, including revision numbers above the exact integer range of a double. MenuInterop runs the pinned Presets.as and Colors.as methods against the native check. Unchanged and foreign data keep both edits. Replacing the preset, world, race or sex suppresses the old colors. A rejected movie write is reported separately. This remains a simulated movie and needs [live checks](RUNTIME_TESTS.md#preset-timing-and-dye-copies).

### Equipment dye selection

The panel now copies rows before calling the movie, remembers the identity added by an initial preview and checks for a duplicate rank elsewhere in the inventory. It reads supplies from positive inventory changes in list order. Dyes checks identity reuse, transfers, duplicate ranks and repeated supplies. MenuInterop feeds six actions from the pinned Dyes.as into the native store, including packed zero, two live previews, a single reset and Reset All. The second copy keeps its own channels.

### Suspended script identity

The two remaining Papyrus entries are AttachMesh and DetachMesh. Comparing their stack number, method and scalar arguments was insufficient if handle lookup replaced the stack with a matching call. LatentStack reproduced this. The queue now records comparison tokens for the VM, stack, top frame and function when it observes the wait. It compares them across engine callbacks, retries after a VM outage, a skeleton wait and legacy delay handoff. No pointer is dereferenced from a token. The save still contains only the request. The first observation after load relies on the current stack registries, function and exposed arguments. A live interrupted operation remains a release test.

### Papyrus, BodyMorph callbacks and appearance queries

Compared the 13 CharGen bindings with PapyrusCharGen.cpp and the ordinary NiOverride calls with PapyrusNiOverride.cpp. A missing FaceGen owner previously returned −1, exposing both removal bits. Only a null base now returns −1. The two file results are independent. Materials checks 917,504 VM key and index pairs, including negative values, 255, 256, 65,536 and signed extremes. Only an indexed property uses a valid slot. Unknown stored keys remain readable and removable without granting a shader setter.

One script property read copied every saved vertex, transform and body value. The new AppearanceReader returns an owned projection under the state lock. Engine calls, string interning and plugin visitors run afterward. The same reader is linked into TransformHost. It preserves the active perspective, stored key order and exact spelling priority. Three runs of `AppearanceReaderTests --benchmark` measured 300 reads against 32,768 offsets and 128 KiB of metadata. The complete snapshot took 542–678 ms, the selected field 7–12 µs on this build machine. This is a synthetic lookup measurement. The regular test checks results, concurrent replacement and deletion without requiring a particular speed.

NativeAPI reproduced a second actor delivered after a simulated world switch. All five BodyMorph visitors now check the body session. Callbacks carrying a reference hold it for the visit and check retirement. The Papyrus event path sends during the visit. The runtime adapter changed internally, leaving the public v5 layout intact. Skeleton checks the seven typed extra data paths against two views, null or oversized arrays, Boolean data and a skeleton replaced during lookup. The pinned Boolean template leaves its default false. This implementation keeps reading real Boolean metadata.

### Custom face sliders and character loading

The pinned string table compares names without case and the setter replaces a prior value. With two spellings in an old backend record, our query returned the first and our geometry could add both. The editor used the later one. Face and FaceAPI reproduced the disagreement before the fix. All three consumers now agree, including when the later value is zero. Distinct sliders can still contribute to one TRI target. Untouched legacy backend records round trip unchanged. The JSON and binary preset readers resolve case variants in input order. Runtime edits consolidate just the selected channel and reject an extra name beyond 8,192. This is separate from Camera offset persistence.

The head selector, its edit path and the face overlay source now use the active list. An exact form takes priority over a different part with the same editor ID. HeadParts covers sparse, retired and overlay entries. Test an actual transformed character before relying on the selected number.

CharGen used to release its external face backups immediately after race selection. A rejected rebuilt head list could leave the new files installed. The loader now holds the actor, verifies both published files before applying the face and keeps backups until assignment returns. It repeats the save budget check after a race change. The selection guard can request the previous race while the same actor still owns the switch and no face writes have begun. Characters covers a refused switch, replaced character, interrupted selection, rejected assignment, exception, concurrent tint replacement and an original hard link. Tests exercise the transaction and simulated callbacks on temporary files. Live engine failure recovery remains unverified.

### Material override targets

Rechecked the 39 native Override v2 methods, including the secondary attachment observer, their Papyrus callers and the pinned geometry visitors. A Windows client reproduced ApplySkinOverrides accepting a slot mask that only partly matched the addon. The explicit applicator now checks the entire requested mask against both forms. Stored sets filter addons by overlap after selecting the current garment. A live skin read or write can address RGB skin on all addons of that garment. The backend keeps the requested camera for stored skin updates despite the inverted test in the pinned implementation.

Named direct edits target the resolved geometry. A supplied branch is visited by geometry name, including duplicates. A single armor shape uses the empty key. A full equipment refresh groups records by item, addon and view and also accepts a named value on a single shape if there is no empty registration. Deferred application checks that the branch is still live. Materials checks 3,840 small mask combinations, bit 31, repeated names and the single shape rule. OverrideHost checks all 39 virtuals with a simulated engine.

### Overlay installation and reset

Rechecked all 25 native Overlay v2 calls against the pinned implementation and the Windows client. OverlayHost reproduced a listener receiving an already removed mesh. The provider now tests the pending install between callbacks, outside the registration lock. The scene keeps the actor, source, view, biped and mesh alive across calls, checks the original parents, skin and renderer geometry, then verifies attachment. Cleanup avoids adopting or detaching an object moved elsewhere. The Materials simulation covers 1,024 iterations of refusal, restoration, movement during detach, owner changes and successful relinking.

The reference reset task selects the current skin and first race-compatible addon that covers the complete requested mask. The prior reset-all path could reuse a previous donor. Reset now resolves each configured body, hands, feet and face source once per view and request. The tests include race and deleted-addon filtering, compound masks, indexed spell slots and both cameras. Renderer behavior still needs a live check.

### Equipment views and queued materials

A five-case comparison reproduced three invalid branch selections. Previously, an attached mesh could pass even though its biped belonged to the other view. Both attached and detached parts could pass with a foreign skeleton. A shared check now validates the actor, scene, biped, skeleton, part and bounded parent chain. Attachment observers need an attached part. A detached skinned container is eligible for a body update only with current slot and skin evidence. The same branch rules cover armor and skin overrides, automatic transforms, overlay templates, hair correction, dyes and texture readback.

The native tint service distinguishes a caller's immediate preview from a delayed request for a current scene or equipped part. The Dyes fixture removes the part from the model during the first callback and verifies the second is suppressed. A separate simulation reproduced an actor replacement, an old world and a failed post that left a permanent pending entry. Material requests with a reference retain its handle and check the world at dispatch. Pure ID consumers still request the current matching form. Materials exercises 1,024 replacement cycles, canceled jobs, reentrant posting, rejection and retry. These simulations do not establish live rendering behavior.

### NIF input and item lookup

The new reader checks table lengths, block extents, footer references, skin partition headers and the dynamic position count before loading a model. It reads directly from a bounded span. Two local NPC faces carried 9 and 42,061 bytes after the declared footer. The reader accepts the complete declared model and ignores the tail. An export must pass an exact length check. Both Windows builds read all 26,631 local models (4,584 loose and 22,047 from the two original mesh archives). This checks document loading only. It does not establish successful rendering or suitability for export. ModelInput exercises 3 fixtures, 4 tails, 16 structural changes and 1,615 truncated prefixes. Seven focused suites also passed under AddressSanitizer.

An older worn item with ExtraRank alone could be visible in the dye picker and disappear from a native or script query. Reproduced with a synthetic migrated item, a second copy with an explicit ID and an item with a stored zero ID. The native resolver verifies owner, base form, active ID and rank before assigning any new ID. It rejects an ambiguous second instance and keeps both equipped hand slots distinct. Normal resolution leaves the test item document byte-identical. Dyes, Migration and Restore passed in portable Debug and Release. Both Windows builds also passed ItemHost and TintHost.

### Attachment weight pairs and legacy conversion

A standalone comparison reproduced two falsely accepted triangle changes and a rejected dynamic pair. Native and Papyrus attachment now blend private, matching positions. Reordered files require a one-to-one match for drawn corners or a proof that seam copies coincide. The comparison uses the UV neighborhoods and, for repeated islands, sorted skin weight magnitudes. It retains all high-model draw indices and shading inputs. If enabled, the normal pass runs on the result. Changed triangulations need the same oriented polygon boundaries, member vertices and nonzero triangle winding. Duplicate undrawn corners without a unique counterpart retain their high-model positions.

Both Windows builds compared 1,974 matched loose shapes from 1,075 pairs. These contained 5,088,600 vertices and 8,688,905 triangles. Thirteen high files and three shapes lacked partners. The separate stock Meshes0 scan blended 1,649 shapes, including 106 reordered shapes and one with different seam splits. One helmet had 791 and 787 vertices and retained the high model. Four other shapes had no named partner. No files were installed or extracted. The initial archive run rejected 48 shapes, which led to the extra tests.

The 27 older loose pairs were converted in memory for comparison. Tests found 332 surplus slot tags in 42 paired input files. Before the guard, five armor pairs caused converter exits. AddressSanitizer confirmed a partition count mismatch. Both Windows builds and the instrumented build now process all 99 paired guard shapes. Real head export rejects the mismatched inputs before entering the converter, including discrepancies on secondary shapes. A generated two-bone LE template round-trips. Both too few and too many slot entries are rejected.

### Console diagnostics

Reviewed the command registry, eight built-ins and all 13 FormTag operations. The old diagnostics for pending requests and strings printed the same actor summary. Global reports now read each store under its own lock. String counts describe logical body and appearance values because there is no shared SKEE string pool. Item inspection checks the original UID and matching rank before reading layers. Reports retain empty transform keys and female and first-person distinctions, count duplicate overlay registrations once and stop at 4,096 lines or 1 MiB. No state lock is held while writing to the log.

The explicit tint dump checks the selected actor, scene, shader, template revision and image on a game task. It exports one existing equipment texture per task. The renderer lock is released before opening a file. Commands, PresetFiles, Dyes, Graphics and Effects cover records, collisions, path validation and WARP-generated rectangular and cube textures read back through DirectXTex. In-game command dispatch and ownership during a scene change need a manual check.

### Actor callbacks

The second review followed all 15 ActorUpdateManager methods through the typed queue, provider and equipment adapter. A single registration cutoff on merged flushes lost updates requested by new subscribers. Each group and actor now has a cutoff. Each eligible callback sees the actor once, at its first successful group. Failed updates, removed actors and work before registration stay out. An additional world check follows equipment validation.

An isolated two-thread client stalled for two seconds with each listener waiting to remove the other. The same client now retires both registrations. Callback execution is serialized as in the reference. The registration table is unlocked during client code. ActorUpdates also checks recursive registration, unrelated worker removal and delivery once per game pulse. This reproduction is independent of the earlier Skyrim hang.

### Equipment destinations

An isolated replay of the 0.17.6 reparenting code passed ordinary removal and an outside edit but failed four cases. The item moved to an obsolete parent after replacement, removal or transfer to another model. A failed attachment also left it detached. Both the per-key and actor-wide cleanup paths now use the same ownership check. The original parent takes precedence when still in the same model. A replacement must have an unambiguous direct-child path at capture and restore. The replay now passes all six cases. SkeletonScene additionally tests 1,000 sequences with multiple destinations, redirects, duplicate names, excessive depth, cycles and overlapping models. The model tests do not exercise Skyrim's scene callbacks.

## 0.17.6 camera, saves and scene updates

- Reproduced a case mismatch between capture and export with two matching sets of triangles. A second fixture exposed fallback to another part when the named triangles changed winding. The [head selection checks](RUNTIME_TESTS.md#development-scene-order-checks) now compare exported texture paths and require the named geometry to match.

- Checked BodyMorphInterface.cpp lines 218–249, 1281–1307 and 1865–1877, BodyMorphInterface.h line 360 and PapyrusNiOverride.cpp line 1441. VisitKeys and VisitMorphValues use the same inner table as the total. Keep the order of registration on disk, and visit the keys in calculation order. VisitStrings now reads a distinct name and its owners from one snapshot, including empty names. [Legacy spelling tests](RUNTIME_TESTS.md#legacy-body-spellings) reproduced changes after loading and an unrelated preset merge. Preserve the original spelling of each retained owner.

- Reproduced two lost Camera values on 0.17.5 by entering the first number before the scheduled restore. [CameraInterop](RUNTIME_TESTS.md#development-camera-number-entry) now keeps unedited axes and checks the position on a repeated capture. Camera.as replaces the position object for a numeric edit, sends a read object for arrows and keeps the existing position on Reset. Use two movie-local references to distinguish these cases, including a first edit of zero and Height −5 after one upward pan. No movie object crosses into the delayed task.

- Checked OverlayInterface.cpp lines 86–265 and ShaderUtilities.cpp lines 48–91 and 217–265. Mixed direct and manager-controlled lists stopped at the first blend. [OverlayControllers](RUNTIME_TESTS.md#development-overlay-animation-checks) now checks the regenerated isolated records, their order and 8,234 samples from local effects in both Windows builds.
- Compared NiTransformInterface.cpp lines 875–889 and ScaleformCharGenFunctions.cpp lines 676–718. [Scene order checks](RUNTIME_TESTS.md#development-scene-order-checks) reproduced and fixed selection of a detached shape. Rig copying validates the declared root and the reachable bone identities. Triangle order can change while indices, winding and repeated faces stay fixed.
- Added [delayed queue checks](RUNTIME_TESTS.md#development-delayed-queue-checks). Only the backend opts into the 128 ms fallback, after a main-thread loading close for an active game or a new game's first attached cell with player 3D. Ordinary and worker-rejected deliveries remain available in both DLLs. The diagnostic separates wake latency from a slow job.
- Replayed [1,040 co-saves](RUNTIME_TESTS.md#development-save-limits) from the current profile. Each relevant file passed the read-only check and retained its SHA-256 digest.
- Compared PresetInterface.cpp lines 145–193 and 1590–1605. A full list with a face now uses omitted race defaults. The backend compacts obsolete private entries without replacing the engine array and leaves alternate lists alone. It asks Skyrim to change typed parts. [HeadParts](RUNTIME_TESTS.md#development-head-part-checks) passed all four configurations. The replay included a live preset's six primary definitions and one linked hairline.

- Reproduced a body store accepting one 12-byte value above the 128 MiB limit and then failing at save. The [record size tests](RUNTIME_TESTS.md#development-save-limits) passed in all four builds. BODY and BNAM now have separate byte counts alongside the shared entry count. A restore exchanges all three counters with the actor map.
- Preset loading projects the complete keyed body merge and persistent appearances before any face changes. Dirty subject sizes are remeasured from a private snapshot. Unchanged lengths come from the canonical restore check. The preflight holds no lock across Skyrim calls. Publication still checks current body capacity, and every actual save still validates its own snapshot.

- Reproduced loss of three late vertex changes when a previous whole-buffer baseline replaced the primary partition. A per-field history kept all three. It tracks callback output too, uses the latest untouched data, and refuses a third value for a field it changed. The 128 MiB budget counts actual buffer capacities. Optional triangle caches yield to edit data.
- Body and FaceGen lighting now retain only immutable draw buffers and check triangle counts, strip lengths and vertex count on reuse. The cache holds a reference to prevent reuse of a released address. SkinStream passed in all four builds. Graphics and both BodyMorph hosts passed on Windows in Release and Debug.
- The [mesh ownership checks](RUNTIME_TESTS.md#development-mesh-ownership-checks) covered 222,679 vertices and 409,068 triangles in each of four offline passes. A separate engine test remains necessary for real-time physics and visible lighting.

## Changes in development

- Body lookups now reuse combined weights by actor revision and poll bounded windows. Only visible references are scheduled for immediate appearance work on load.
- Added a read-only installation checker, runtime checks for optional forms and archive conflicts, and a wider warpaint list from playable races.
- Added a synchronous DDS fallback for engine texture allocation and rendering tests for capture, reload and mip preservation.
- Replayed both saved Sculpt sessions on the installed 996-vertex head in a Direct3D WARP test. Undo restored all pixels.
- Hardened migration of a missing v3 actor ID. A dry run covered 917 complete original co-saves, 783 distinct SKEE payloads, and two backend co-saves. Six incomplete containers were excluded. A complete file had one group of 81 values with no actor ID. It retained 62,771 other values.
- Added initial normal and tangent processing for full static skinned streams. Twenty body files and 22 clothing files passed the offline checks. Sixteen clothing shapes exercised shading.
- The first integration run after these changes passed 29 tests including graphics. This evidence predates the remaining parity changes.

## Verification policy

An API name, a compiled DLL, or an active quest does not prove behavior. Each test result is scoped to the operation and environment exercised. Release candidates must have matching main, masters and source archives, test evidence and SHA256 checksums. A 1.0.0 label requires in-game validation. The automatic checks read installed assets and co-saves without changing them. Manual testing uses a separate profile and new saves.

## 0.9.0 equipment milestone

- Implemented a game-task scanner for equipped clones, model extensions and per-view metadata. It checks parent ownership, clones extension roots, reconciles item order, and rebinds during actor and scene changes.
- Added template-based pose queries, bounded skeleton polling, independent component restoration and helpers for removing transient bindings from presets or newly loaded records.
- Added the two direct Sculpt actions, corrected boundary handling and extended the limit to 512. Preserved the packaged DDS route.
- Reproduced the comparison-plus-addition behavior of body mode 2. The Build 8 co-save exposed two different cases of Hips under different owners. The keyed lookup now preserves both spellings, and all 263 values round-tripped byte for byte.
- Release tests passed 22 portable suites and 31 tests in the plugin build. The generated equipment NIF exercises all four data kinds. The installed XPMSSE male, female, beast and first-person rigs yielded original transform tables. Five skeletons crossed with seven item NIFs and two view flags passed 70 offline binding and restoration cases. The six float records used offsets 3.75 and 9.6. The string record came from a ground model with offset 8. This test does not attach a live skinned mesh.

The separate portable Debug configuration also passed all 22 suites. Every candidate's release test list and timings are in its adjacent `-tests.md` file.

## 0.10.0 body and geometry milestone

- The 0.9.0 runtime and optional master files matched before and after the user removed the separate repack. The earlier session loaded 263 body keys, logged both quests running, opened Sculpt twice, and saved 273 keys. See [the deployment investigation](RUNTIME_TESTS.md#archive-provenance).
- BodyGen now resolves loaded NPC forms once, filters broad targets at the root, honors every resolved faction and finds the closest explicit sex-specific assignment in a bounded face chain. Empty assignments can exclude targets. The return value counts nonzero selections, including repeated names. Publication is atomic per actor.
- Added native cached-name enumeration and in-place transform array results. A matrix reconstruction check found an Euler quadrant error. The corrected conversion passed 721 inverse and angle cases against CommonLib.
- Implemented reconstruction of private half, full and split vertex streams including mirrored tangents and seam smoothing. A Direct3D WARP test checked immutable source bytes and private GPU readback in all four combinations of copy and rebind. The older authored-frame rotation routine remains covered separately.
- 23 portable Debug tests and 33 plugin Debug tests passed. The release script records the matching Release results alongside the archives. Asset tests used 20 body and 22 clothing files. The 16 clothing shapes with packed normals regenerated 75,422 vertices. Body samples used model-space maps.
- A separate read-only input check found 97 skinned dynamic shapes across the loose head files and the High Poly Head archive. It reconstructed, deformed, split and restored 83,491 vertices and checked 145,386 triangles. The 89 shapes with packed normals regenerated 53,977 frames. The version 83 Argonian eye mesh used the NIF round-trip test instead. Its 50 vertices passed. No game assets are included in the release.

## 0.11.0 configuration milestone

- Compared all 144 source options, including six tools with three properties and four values each. The replacement recognizes 143. The unused pattern scanner warning is documented separately. A [guide](CONFIGURATION.md) distinguishes compiled defaults and original b7 overrides. The file and parser contract can be rechecked with `tools/check_configuration.py`.
- Centralized loose-file startup configuration, including optional early interface exchange. The configuration suite exercises every example, malformed input, layered precedence, quotes, UTF-16 and the file limit. A read-only stream of the original b7 INI matched its expected overrides.
- Added CPU-only morph workers, deferred updates and bounded matching decisions for transient TRI data. Added face-template mapping, color and armor synchronization, profile-controlled masks and private inventory lighting. Confirmed duplicate armor selection offline.
- Added perspective rendering and matching ray selection, the reference smoothstep curve and brush limits. The 768×768, 1536×640 and 512×640 WARP paths rendered into the standard 1024-square display. Replaying 550 stored offsets on a 996-vertex model changed 113,174 pixels on clear and restored every pixel on undo. This measures renderer state and saved input, without opening Skyrim.
- The NIF test preserved the three test vertices with both a translated skin-to-bone transform and an identity reset. Real multi-bone NPC FaceGen verification is still required.
- Added separate build staging, checks for existing release files and the option to include the two Debug suites in the release report. The previous packages remain in the release folder.

## 0.12.0 menu and head export

- The user launched 0.11.0 after removing the Faster Archives repack. The 1.7.104 session reached both optional quests, OBody v5 exchange, the menu, Sculpt and a save with 262 keyed values, one appearance and 754 player face offsets. See [the runtime record](RUNTIME_TESTS.md#archive-provenance).
- Compared all 47 menu registrations, consumed argument types and result categories against the pinned source. The [method table](PARITY_MATRIX.md#scaleform-callbacks) links each implementation and its registration. The pinned frontend calls 45, including absolute history seeking. Direct undo and redo are checked separately. Live GFx behavior remains a separate test.
- Updated preset reading, direct loading, legacy binary v3 writing, light plugin remapping, morph previews, part filters, dye definitions, optional clears and editor action delivery. The binary fixture checks the complete encoded byte string. The frontend still limits custom add-on browsing.
- Matched FaceGen child indices, guarded head identity across actor and game changes and checked every selected topology before import. Reconciled skin partitions, packed and sparse weights and bone bounds. The game export checks the live tint and template before the file transaction. Kept startup on the engine-loaded DDS.
- Tested 98 local head models read-only, including High Poly Head. A separate byte parser compared 97 SSE sources with edited exports. One LE eye input was accepted by the NIF library and its SSE output was checked by the parser. Totals were 83,541 vertices, 145,466 triangles, 8,367 vertices with multiple weights and 132 partitions. Eight NPC tint conversions were checked. A real Argonian template exposed stale sparse weights relative to the packed stream, corrected on the exported copy.
- WARP completed 64 repeated display lifetimes with alternating frames and checked reference counts. The previous save replay changed 113,407 pixels after clearing 550 offsets. The 0.11.0 save replay changed 113,927 pixels after clearing 754 offsets. Both undos restored every pixel. Actual head export to a live NPC, controller timing, materials under real lighting and the 0.12.0 menu changes still need gameplay checks.

## 0.13.0 overlays, materials and equipment dyes

- The 0.12.0 session matched 14 deployed files, both optional quests, the OBody v5 connection, a seven-part Sculpt open and a save. Clearing the recorded 573 player offsets changed 158,982 pixels offline. Undo restored every pixel.
- Added the concrete Overlay slots, bounded template reader, spell opacity, independent blank DDS, pre-attachment callbacks and non-destructive live resets. Scoped shader controllers to the private property. Dynamic faces synchronize separate buffers. Tested the material reader with generated and eight local reference templates.
- Checked dye identity, owner changes, canceled selection, channel remapping, alpha defaults, hair and skin updates, multiple slots and rollback. Native calls and script calls still need in-game checks on two identical items.
- Built and compared the pixel effects against both local source and compiled versions. A zero-Z normal and a BC7 endpoint exposed separate issues. Resolved the normal limit explicitly and computed expected coverage from decoded BC7 data. The repeated 30-case comparison was exact on WARP. Two installed add-ons, all 366 texture paths and the corresponding render checks passed. See [test details](RUNTIME_TESTS.md#reproducible-offline-evidence).
- Remaining work includes method-level native and Papyrus comparisons, master and migration checks, stability testing and an independent re-audit. The live game, mod manager and user saves were untouched by development.

## 0.14.0 native interfaces and Papyrus

- Reviewed 193 entries across the twelve providers, including extra slots and secondary attachment observers. Compared each of the 190 Papyrus natives and all 47 Scaleform callbacks. Run `tools/api_inventory.py` against the pinned local skee64 tree to check completeness and locations. Method coverage is distinct from compatibility on an actual runtime.
- Compared the six independently built PEX files with the six scripts from an inactive, locally supplied 0.5.0.0 package. Matched the 190 native callable signatures including argument names. Checked inherited methods, script parents, properties, initial states and event targets. Four implicit state lifecycle entries on the two global native scripts are VM facilities. The backend declares three additional native helpers. No original script or archive was copied into the mod.
- Added compiled quest execution tests covering add-on buffering, aliases, target and prefix changes, legacy morph keys, optional hair form, and scale changes. Corrected 127 NiOverride parameter lists and 43 quest or base parameter lists. Retained compatible extra optional arguments on override setters and mesh attachment.
- Implemented ordered actor-update batches, stable head-part labels, additional native observers and transform record adapters. Added bounded attachment resumption and expiry, isolated destination component changes and restored dye sentinel and callback behavior.
- Added the optional BNAM record for names without any remaining morph keys. On 21 December an offline scan accepted 917 complete original sections. Of 783 distinct sections, 703 contained empty name registrations. Another 162 containers had neither provider and six were truncated. One earlier backend sample round-tripped all 273 keyed values. The scan opened files for reading only.
- At the time of packaging, the latest user session was on 0.13.0. See [runtime evidence](RUNTIME_TESTS.md#0140-native-and-script-checks). Migration transactionality, optional master checks, integration and performance stress, a second independent review and manual validation remain.

## 0.15.0 startup, save migration and optional masters

- Two 0.14.0 application hangs were recorded on 21 December. One followed an existing save and one preceded the initial editor. The dispatch regression reproduced an endless queue in the shipped implementation with a persistent thread mismatch. The same fixture ran the new path exactly once. The live cause remains unconfirmed.
- Removed direct first-cell and duplicate load event callbacks. Startup now observes the first usable cell from an existing game task. Menu cache release runs outside the event callback. The diagnostic sequence covers loading, binding, initial actor work and completion.
- Added private staging and synchronized publication of body data, appearances, base IDs, inventory and pending attachments. New ORMB sections declare their size in records. Corrected old IDAT handles and report omitted data. Restore tests exercise interruption, rejection, changed IDs, missing masters, ESL and dynamic identities.
- Added explicit v1 SKSE object readers and bounded resaving before dispatch. Tested both mesh operations, trailing delay fields, lost pointers, duplicate results, wrong types, truncations and a missing target. The available co-saves had no real suspended mesh sample.
- Compared both master record sets against two inactive local packages in memory. Quest bindings, player aliases, IDs, startup flags, priorities and property lists matched. Updated the hair palette and light. Added tests for saved quest fields and both VM and SKSE notification orders.
- The repeat read-only scan checked 1,085 containers. All 917 complete original SKEE sections passed using their saved IDs, representing 783 distinct payloads. Another 162 had neither provider and six were truncated. An earlier run also round-tripped the prior backend save containing 259 keyed values.
- Checked the six compiled scripts, two client scripts and all 190 native contracts using both loose and archival engine parents. A missing loose ObjectReference previously caused a false unresolved SendModEvent report for both script sets. The checker now follows all supported base scripts into the game archive when necessary.
- The next work covers integration, performance stress, a second independent review and live validation. No in-game test of this release is inferred from the earlier sessions.

## 0.16.0 stability and integration

- The [fresh 0.16.0 process](RUNTIME_TESTS.md#existing-character-on-0160) loaded the original-save migration from 0.15.0. The tester confirmed gameplay and visible player and equipment appearance. All 89,388 existing body values matched the later manual save. The checker verified 764 records through another in-memory round trip. Two XPMSSE player equipment overrides were absent. All 154 logged GPU updates succeeded on the main thread.

- The 0.15.0 game logged an SKSE task on a loading thread with an ID different from the main thread. A later session logged mesh updates on seven threads. This gives a concrete thread-affinity risk. It does not identify the cause of either 0.14.0 hang.
- Added a ticket queue to each plugin that owns scene work. Workers postpone queued tasks until an external frame can wake them on the game thread. Work posted during a drain waits for the next wakeup. A drain checks time between tasks and processes at most 128 queued jobs. The backend and pinned companion preview now use the same policy. Actor retirement invalidates outstanding batches.
- Stress cases include 1,000 simulated world transitions and eight concurrent writers submitting 16,384 actors while low IDs stay busy. The actor queue merges flags, reserves room for the player and rotates the remainder. Slow resource reads run outside the cache mutex. Clearing the cache during a read prevents stale entries returning to the index.
- CPU deformation and hooks run outside the renderer and skin locks. Revalidation checks the session, actor, skin, partition, stream and external writes before publication. A stale head persisted in the initial Sculpt replacement test. The corrected path passed 512 WARP lifecycle iterations.
- The original-save session exposed differences in empty transform storage. The pinned NiTransform code removes the selected component without discarding the owner. A new test caught an equipment cleanup that removed unrelated empty nodes. Bare registrations are now retained. Explicit full-owner removal and automatic equipment retirement remain separate. The backend continues to preserve other mods' keys even if their names end in plugin extensions.
- Two multi-file mesh skips led to a read-only scan of 1,907 installed models. Sixteen had dual paths. The new resolver considers the tagged object, parent, resources and known view. The compiled resolver and deformation tests passed all 22 shapes in that group. No game asset is included.
- Added CLI coverage of PLGN and log remapping, item, job and name differences, and repeated in-memory restore. The client checker now follows an installed XPMSSE effect through its library. The [integration table](PARITY_MATRIX.md#third-party-compatibility) distinguishes the deployed and staged samples. See [runtime evidence](RUNTIME_TESTS.md#recorded-evidence) and [test procedures](RUNTIME_TESTS.md#0160-gameplay-checks).
- A second look at TintMaskInterface.cpp and FileUtils.cpp found recursive filename discovery missing in the replacement. Added nested folder, mixed-case precedence, hidden directory and cycle tests. The reference enumerates visible filenames and reads each through BSResource. It does not enumerate BSA-only paths.
- The 0.15.0 existing-save process ended after a manual save. The new pair and original pair were present, 728 ORMB records were stable across a simulated reload, and 89,388 body entries matched their encoded form. The two NPCs with 23 cleared OClothe entries apiece retained their OBody and XPMSE.esp values. No game files or saves were changed during the comparison.

## 0.17.0 second source review

The second pass used the pinned tree, the 0.16.0 sources and the method tables. It followed wrappers into the shared implementations and tracked each change back to the public entry points. The [430 method entries](PARITY_MATRIX.md#scaleform-callbacks) give source locations, checks and remaining runtime work. A reviewed row can still have implementation gaps.

| Area | Methods | Findings and decisions |
| --- | ---: | --- |
| BodyMorph | 27 | Gated preload, deformation and weight jobs when body morphs are off. Preserve keyed reads, zeros and explicit requests to evaluate BodyGen. Callback support extends the empty pinned registration. |
| NiTransform | 26 | Visitors require component zero for partial vectors. Keep queries read-only, Euler conversion, mode key 33 and separate storage for independently owned values. |
| Attachment | 4 | Bind against the selected view, including bones outside NPC Root. Validate a replacement before changing the current group. Reject a bone owned by a retiring group. |
| Command | 3 | Check duplicate handlers and folded command names. Use a snapshot for callbacks that register commands. Keep another plugin's console slot intact. |
| ItemData | 23 | Follow identity, rank, per-layer changes, read defaults, transfer and removal through the equipment adapter. The development client verifies both secondary observer positions on MSVC x64. |
| ActorUpdateManager | 15 | A flush requests player face morphs. Check the actor, view, equipment and registration before delivering the next attachment callback. Validate a shared first- and third-person root only once. |
| Overlay | 25 | Copy and reset all nine texture slots. Keep the separate eight-channel paint interface. Preserve foreign shapes and recheck the owner at installation. |
| Override | 39 | Read the exact live object. A missing overlay has no synthetic diffuse result. Choose worn armor, actor skin or race skin in order. Keep stored transform metadata separate from shader operations. |
| Preset | 4 | Report actual save status, constrain paths and protect unrelated morph owners and shared NPC bases. |
| FormTag | 13 | Follow form and part tags, duplicate labels, deletion, snapshot visitors and persistence across session resets. |
| FaceMorph | 4 | Follow player and NPC assignment, zero values, deletion and refresh. Actor-local entries and shared NPC bases have separate update rules. |
| TintMask | 10 | Keep slot aliases across geometry overrides. Check remapped targets and special color sources. Load, editor and explicit client cache requests have independent lifetimes. |
| Papyrus CharGen | 13 | Try a legacy slot when the matching JSON is missing or unreadable. Separate tint capture from availability of a rigged head template. |
| Papyrus NiOverride | 177 | Trace every typed binding through the target, conversion, persistence and live-update paths. Only apply a scripted node update to the current sex. Check suspended attachment adapters separately. |
| Scaleform CharGen | 43 | Resolve add-on callbacks from the active movie. Apply individual camera axes. Use the reference trackball, pixel-based Move, one sample per paint call and a second ray for mirror. Keep welded seams and one undo action per mirrored stroke. |
| Scaleform NiOverride | 4 | Verify empty and optional values, property names and expected layer counts. Keep classic 15-slot rows alongside the variable-length OpenRaceMenu arrays. |

The interface map also needed a separate check. The original `PluginInterface.cpp` uses a case-insensitive comparison. The backend now does so for queries, duplicate checks and removal. Built-ins stay protected. The public header comparison covers declarations. NativeAPI checks the x64 item, message and transform layouts, selected callback types, an extended message with preserved trailing bytes and the OBody consumer header. The test probes for twelve names only test routing. The reserved console command can still be unavailable.

The original event sinks and independent counterparts use different timing. The reference registers the object-load, initialization, unique-ID, load-game and optional NiNode listeners. The pinned cell callback has a definition but no corresponding event registration in the pinned main file. This backend observes the first ready player cell and uses the post-load message and game-thread queue for restoration. It observes armor from equipped biped data. It cannot deliver a pre-bind callback for a part that has already been skinned.

## 0.17.0 integration and verification

### Scope of the second comparison

The source inventory independently scans 132 files under the pinned skee64 tree. The table review covers the 193 native methods and callbacks, 190 Papyrus bindings and 47 Scaleform contracts. It checks registration, public virtual order and event sinks separately. The source check can detect a changed declaration or an omitted registration. Results for behavior remain specific to the code and tests named in the matrix. The additional ORM methods support the independent quests. Private C++ layouts, physics callbacks and Skyrim's VM are separate tests.

- The native actor and attachment paths recheck registered observers after each call. Deferred tint work holds the original scene reference and checks the world, cache generation, actor and current branch. A callback that changes the scene cannot continue processing the retired target. The bounded source cache has separate client, menu and load holds. GPU resources owned by live materials survive release of the cache.
- The morph and transform stores retain the registration order for reconstruction and replay. A copied MSVC hash table could reverse traversal even with four owners. The transform test compares two product orders with independent lower-case hashing and 2, 4, 9, 65, 129 and 512 entries, including copies and a serialization round trip. The reference chooses a mode owner by a pointer address. The replacement uses the lexically last name. An arbitrary old allocation order cannot be recovered from disk.
- The optional full ESPs were compared against local reference records. The quests, scripts, properties, aliases, light and local IDs matched. The color display label and author descriptions are independent. The reference sample had no SEQ files. The generated SEQs remain to start the quests. The [record checker](tools/master_references.py) tests both master orders, compressed quests, VMAD object formats 1 and 2, fragments, aliases, form lists and overrides. See the [TES5 record definitions](https://github.com/TES5Edit/TES5Edit/blob/dev-4.1.6/Core/wbDefinitionsTES5.pas#L2511-L2584). No active dependent sample with either ESP in MAST was identified.
- OBody 5.3.0 supplies a real native and script client. The [installation checker](tools/check_install.py) can verify its compiled NiOverride call and compare two session logs. Missing menu files, duplicate reference names, older SWFs, stale timestamps, mismatched threads and a midnight transition have separate fixtures.
- The [later 0.16.0 session](RUNTIME_TESTS.md#later-0160-session-on-24-december) motivated a four-worker replay of 12,053 form IDs. Only IDs with a tracked resident mesh can schedule a cleanup. Repeated events coalesce. A new actor or world invalidates the pending ticket. This bounds that source of stale work. The exact sources of the observed queue and the 0.14.0 hangs are unknown.

### OpenRaceMenu 1.0.1

The companion now builds from [04649d6](https://github.com/Wuerfelhusten/open-racemenu/commit/04649d66252c3ba0668a1fd8fb9c232b0f6a1247). The adapter still replaces the upstream SKEE client. The local task substitutions in four translation units are checked at configuration. The new companion and both independent renderers take graphics resources from the deferred context's owning device. The WARP test includes an adapter which can only forward context creation, a rejected immediate context and two failed creation cases.

The updated menu recognizes a particular first warpaint row before it requests hair color. A generic filename label did not trigger this path. The backend checks the stock mask and publishes its recognized label, restores custom hair first and consumes the initial zero readback once. A later palette index zero remains selectable. MenuInterop runs pinned frontend methods with real C++ responses, including a nested synthetic head import, incompatible parts, parent navigation, limited menu categories, controller actions and three widths. SliderInterop checks the pinned model separately. The tests do not run Scaleform or install SWFs.

### Overlay templates

The lighting reader follows linked controllers in source order. Scalar and point interpolators cover alpha, refraction, gloss, specular strength, emission, UV changes and two colors. The [NIF enumeration tables](https://github.com/niftools/nifxml/blob/develop/nif.xml#L1356-L1402) differ between effect and lighting controller blocks. The replacement targets private lighting materials. It keeps the indices of the supported prefix and logs a truncated chain. A synthetic 11-channel NIF checks cubic color, fixed and linear values, foreign targets, unrecognized channels, mismatched interpolators and a loop. The eight local reference templates retained their original alpha and material readings. Controller timing and publication are pending in game.

### Release boundary

The changes above have offline evidence. The [upgrade checklist](RUNTIME_TESTS.md#0170-upgrade-checks) separates confirmation on Skyrim 1.7.104 from address checks on other versions. Continue the remaining [integration checks](PARITY_MATRIX.md#third-party-compatibility) before labeling 1.0. A verified test ZIP remains immutable.

## 0.17.1 test build

The 0.17.0 packages remain unchanged. The new build uses the same 1.0.1 interface and retains the existing optional masters.

### Editor entry

- On 26 December the tester reported losing the entire applied appearance when the editor reopened. Gameplay looked correct before the transition. The player NPC record matched all 19 native morphs, four face preset values and six selected head parts in the original preset. The exact cause of the visual reset remains unconfirmed.
- Hold one recent gameplay sample separate from persistent state. Check the world, player, base, race, sex and editor session. Compare head parts by type, texture, hair palette, weight, vanilla face data and compatible tint slots. Resolve IDs before applying changes and consume the sample once. Skip a first New Game editor and abandon recovery on intentional input.
- Preserve the original baseline across copied FaceGen positions, request one model refresh on editor entry and count changed vertices independently in the offline co-save checker. The release summary now distinguishes geometry actions and mask operations. See [the 0.17.1 retest](RUNTIME_TESTS.md#0171-preset-reopening-test).

### Pending mesh operations

- Check both VM registries under the stack lock and keep the function alive while inspecting its signature. Read typed frame arguments only for a recognized legacy object that lost its strings. Require agreement on the remapped target, view, replace flag and filter count. Never follow saved addresses. The private v3 delay record carries only scalar evidence if SKSE saves it again before dispatch. Normal ATTA records are unchanged.
- Check the wait again after callbacks. Preserve completed results during a transient VM outage, skip stale tickets and cap polling at 16 operations with a two-millisecond budget between calls.
- The Windows delay host passed 5,000 attach and detach pairs across a DLL boundary. It checks the registry, cross-module casts, read cursor, re-save, duplicate arbitration and result ownership. The frame fixture also tests reused IDs and missing arguments. Address Library lookups for the frame accessor resolve in the five local libraries. This does not verify game execution.
- The 26 December read-only scan found no pending operation in the 1,200 complete local co-saves. Six more were incomplete or unreadable. See [the live test](RUNTIME_TESTS.md#suspended-mesh-operations).

### Equipment and base poses

- Track BNDT changes per scene. Remove only names supplied by this backend, keep a private block's identity and isolate blocks shared after the first publication. Reconcile dependency chains after a target disappears or an external provider supplies it again.
- Track the actual view and retain part clones through reconciliation. Look up a readable model before the first equipment scan on the main thread. Honor extension declaration order, include externally supplied nodes and skip unreachable authoring blocks.
- The portable scene host passed 3,500 equipment cycles in Release and Debug. The Windows Release NIF reader also passed five deployed skeletons against eight metadata samples in two views.

### Editor deployment diagnosis

- Reproduced the 26 December report with the actual seven rejected calls in an offline log fixture. Separate binding, accepted delivery and Sculpt entry. Warn once when both core methods fail and the mesh editor resource is missing. Late success suppresses the notification. No change to the 0.17.0 binaries.
- Verified the [deployment correction](RUNTIME_TESTS.md#0170-new-game-with-missing-interface-files) by comparing files and Vortex hard links. Added an inventory check independent of the DLL. The BSA reader accepts up to 15 zero padding bytes after a complete file name table. The 138 checked archives contained only the vanilla editor.
- The unchanged [0.17.0 retest](RUNTIME_TESTS.md#0170-new-game-after-deployment) reached the menu, previewed and applied a preset, opened Sculpt, closed the menu and produced a readable co-save. The full 1.0.1 download already supplies the required UI. No new binary or ZIP was required for this fix.

### Scene teardown and shading

- A worker reverting the game now hands old scene references to the game thread for destruction outside the queue lock. The transform cache swaps owners while a reader can still hold the old one. Cancellation preserves the release queue. Animated texture work can start again in a new world. Old attachment IDs cannot trigger a delayed detach against a different save.
- Restoring face lighting now compares the last published frame per vertex. Preserve changed tangent frames and other channels including positions, UV and skin data. Rebase on subsequent edits. Use a private partition for static and dynamic streams.
- Validate GPU strip and list layouts, reset winding per strip and advance parity across degenerate connectors. Recheck strip data and buffer bindings after native callbacks. Keep opaque attributes distinct on partitions with matching geometry. Independent NIF checks now recognize half XYZ and verify strip winding against global SSE triangles. See [runtime checks and asset counts](RUNTIME_TESTS.md#returning-to-the-menu-and-mesh-lighting).

## 0.17.5 preset and camera corrections

- Added LargePreset to the four standard test configurations. The two individually valid projections exceeded the 32 MiB appearance record limit when combined. All four development runs rejected the result before live activation. The full release evidence belongs in the companion test report. No 0.17.5 game session has been verified.

- Reproduced a second Camera.as reset at lines 99–106 after an outside movement. Rebase the panel before zoom, permit an already requested first restore during the next read and require the matching movie, world, camera identity, axes and panel. [CameraInterop](RUNTIME_TESTS.md#camera-capture-and-immediate-zoom) passed in both configurations, with the earlier disposal, Reset and fractional position checks.
- Audited the distinction between PapyrusCharGen.cpp lines 178, 215 and 252–294 and PresetInterface.cpp lines 69–92 and 1333. LoadCharacterPresetEx no longer registers a mapped face. Preserve later independent fields across a mapped reload or clear. Verify the final LOOK before applying a preset and [check menu event ordering](RUNTIME_TESTS.md#preset-application-and-clearing) around LoadPreset and ReloadSliders.
- Audited body owner traversal and active file handling against PresetInterface.cpp lines 302–311, 575–582, 680–690, 1236–1269 and 1668–1676 and ScaleformCharGenFunctions.cpp lines 295–308. [A preset round trip](RUNTIME_TESTS.md#preset-body-values) now covers all three calculation modes, zero markers, owner filters and the pinned OpenRaceMenu reader. Both recent co-saves passed in Release and Debug, using a synthetic preset in memory. This leaves each user's native registrations and files alone.
- Compared preset application at PresetInterface.cpp lines 253–280 and 1628–1652 against the node, armor, weapon and skin stores in OverrideInterface.cpp. Reproduced removal of unrelated material state and corrected address-based merging in the native, Papyrus and menu paths. [The regression](RUNTIME_TESTS.md#preset-material-retention) includes overlapping texture channels, mixed-case weapon targets, both perspectives, limits and repeated application.
- Fixed EXTN retry consumption on forced scans. Track each failed template and parent independently. React to changed parent identity without retaining a game reference. Keep the existing four timed retries and permit immediate attachment of a previously refused dependency. [Skeleton and transform checks](RUNTIME_TESTS.md#skeleton-extension-retries) passed on both Windows configurations. The portable scene checks also passed twice.
- The archived 0.17.4 package remains unchanged. At release the original source comparison, 351 archived files and 222 executed tests passed. Independent staging matched all 21 UI assets and both pairs of optional master files. The 14 checksum manifests covered 53 files.

## 0.17.4 camera and compatibility work

- The workspace verification ran all 38 portable tests and 73 Windows tests in each configuration. All 222 executions passed. The camera model ran against the pinned frontend in both Windows builds. The separate release test report covers the packaged build. No live result for 0.17.4 yet.

- Reproduced the numeric reset in OpenRaceMenu 1.0.1. Its capture method resets the origin on every entry. A second failure lost fractional Horizontal and Height values on wheel zoom when the game stored the node position as floats. The panel now keeps full precision for the three requested offsets while using the rendered float position for comparison.
- The optional VIEW v1 payload uses 24 bytes for relative x, y and z. The plan includes it only for nonzero offsets. A transaction publishes the validated values with the other stores. The previous 0.17.3 reader skipped the extension in a synthetic file and reported unchanged body and appearance data. A failed restore left the previous stores intact. The [in-game test](RUNTIME_TESTS.md#0174-camera-test) remains pending.

- The tester confirmed [New Game and exit](RUNTIME_TESTS.md#0173-new-game-and-exit) with two reloads. The 284 initial body keys retained their values. The next save added 32 zero-valued XPMSSE keys. Face fields agreed. The frontend test reproduces the separate Camera tab reset without any save operation.
- The native tint client now checks sparse channel data, declared values and template metadata. Material selection uses resolved model and texture paths with per-shape overrides. Both configurations passed the dye, cross-DLL tint and read-only body comparison checks.

- The first full run after skeleton and face model recovery passed 38 portable and 72 plugin tests in each configuration, 220 executions in total. These workspace changes are separate from the 0.17.3 archives.
- The direct co-save harness replayed both [visually confirmed saves](RUNTIME_TESTS.md#0173-results-on-two-saves) against the deployed 996-vertex head in Debug and Release. Clear changed 152,237 and 151,491 pixels respectively. Undo restored all pixels and original offsets. The 13 frontend gesture cases passed per save and configuration. Incorrect sex and host selections were rejected. Input hashes were unchanged.
- [Custom face models](RUNTIME_TESTS.md#development-checks-for-late-face-models) retry missing or invalid TRI data with a bounded delay. Each resolution pass counts active names separately from sculpt vertices. Missing shapes or wrong topology no longer count as a complete load. Both Windows backend builds and the portable Face and Menu tests passed.
- Reproduced a stale [base transform result](RUNTIME_TESTS.md#development-checks-for-skeleton-template-recovery) after a main-thread model change. The main read retires old requests. Cache failures now retry with increasing delays. The actor poll restores missing base and extension slots in declaration order without rescanning equipment. Tests retain earlier snapshots through eviction and release failed request slots.
- Added a [direct player co-save replay](RUNTIME_TESTS.md#development-replay-from-a-player-co-save) for SculptView and SculptInterop. Restore tests check multi-part selection, owner and sex selection, duplicate entries, damaged records and interrupted saves. Release replayed the installed 996-vertex head with 612 offsets, confirmed input hashes and rejected a different sex or host. Debug directly replayed the staged Expressive Facegen Morphs head. Clear changed 152,237 pixels and Undo restored all positions and pixels. All 13 frontend cases passed on the same saved data.
- Preserved the three 0.17.3 packages and their report after 220 successful tests. Verified 345 source files against the build tree at release, three versioned DLLs, six PEX, four isolated deployment layouts and all 49 entries across 13 checksum manifests. Runtime results are recorded below.
- The read-only checker now reports elapsed time from loading close separately for the first face check, first complete match and first exact dynamic measurement. The real 0.17.2 log gave six worker limits and 32.246 seconds. Tests cover midnight, missing timestamps, cell changes, out-of-order lines and world resets.
- Reproduced a suspended VM identifier and method being reused for another actor. Rechecked typed scalar arguments outside the stack lock. The test covers 1,024 cases each for a changed actor before execution, after a callback and a normal result, across two serialization cycles per case. Live frame availability is unverified.

## 0.17.3 test build

- Confirmed the [0.17.2 live failure](RUNTIME_TESTS.md#0172-observation-on-save-1). Reproduced 1,536 worker deliveries, six limit warnings and all 154 jobs still waiting. A verified main input frame can now claim one deferred pass and invalidate the former ticket. A loading-close check runs independently of regular jobs.
- Check the current player's third-person head for membership in the live scene. Compare only vertices displaced by the selected layer. Refresh a detected neutral reset without writing dynamic memory directly. Recheck on player 3D and camera transitions. Record separate measurements for FaceGen and the dynamic mesh.
- The portable queue and face suites passed in both configurations. Replaying 612 offsets against the installed NIF passed both WARP runs and 13 additional input scenarios per configuration. [Three 0.17.3 visual checks passed](RUNTIME_TESTS.md#0173-results-on-two-saves) on Skyrim 1.7.104. The first save displayed 612 offsets. The second displayed 651 after three mirrored actions and a reload. After a fresh process start all 651 positions matched at load and 20.613 s later. The tester confirmed the no-edit session with zero actions succeeded.

- Preserved 0.17.2 after 216 passing tests and checked the three DLLs, six PEX files and 339 source files. Four isolated layouts matched 32, 34, 34 and 36 expected files. All 45 files in the 12 published local checksum manifests matched. No game files were installed.
- Reproduced a delayed reset removing a newer same-view attachment. Split the four-method native Attachment v1 provider from engine operations, marked each group with a reset identifier and retained the prior group through activation. Reject stale actors, views, mismatched parents and failed insertions. Remove only the affected owner's registrations on unload. The [separate client](RUNTIME_TESTS.md#development-checks-for-native-attachments) exercised 1,024 worker resets in each build.

## 0.17.2 test build

- [Save 1 on 0.17.1](RUNTIME_TESTS.md#0171-loading-observation) failed visually before the editor opened. The player confirmed a manual exit. A reproduction with 153 queued jobs left 26 jobs pending after a single extra pass, including the nested player face job.
- Give a successful load with player Sculpt or custom sliders a dedicated first slot in the next game-thread batch. Require current world, revision, sex, base and race. Check the selected live face, count matched offsets once per host, refresh replacement geometry and confirm at increasing intervals. A late camera or cell transition can recheck a hidden head. Cancel on editor entry. Re-read the active appearance on every check and never assign a preset here.
- A Windows one-shot timer requests only a numeric SKSE wake. It cannot touch actors, geometry, UI or reference ownership. Ordinary batches remain limited to 128 jobs and three milliseconds between jobs. Delayed wakes back off from 16 to 512 ms and stop at 256 consecutive worker deliveries. A real input or menu frame can still resume. The two DLLs have independent queues.
- The two portable profiles passed the 512 no-input backlogs and the 1,024-cycle face test. The deployed head and Save 1 offsets also passed [the offline replay](RUNTIME_TESTS.md#0172-third-person-face-test). A visual Skyrim retest is pending.
- The separate Windows service client exercises 39 calls across ActorUpdateManager, Command, Preset, FaceMorph and FormTag alongside a BodyMorph provider. The simulated host tests 1,024 combined rounds per profile, including callback re-registration, worker flush, mutable ID isolation and zero-form rejection. No live attachment or file action is inferred from this client.

- Added the [native transform client](RUNTIME_TESTS.md#development-checks-for-the-native-transform-client) against the production provider. Separated live scene work in `TransformScene.cpp`. Reproduced a zero-ID reference clear affecting unrelated actors, separated global selection and verified two-actor isolation. The private codec reproduced in-memory bytes for all three versions on Saves 1, 48 and 54.
- Matched the two scale-quest control traces across eight settings and verified [paint paths and file-master evidence](RUNTIME_TESTS.md#development-checks-for-compatibility-masters-and-paints). The 231 Data headers, 176 staged headers and 1,086 downloaded plugin entries contain no third-party hard-dependent sample. Four archive-only optional textures have no local Data provider. A full paint list now preserves the first hair readback row if supplied.
- Resolved an equipment path where missing inventory data suppressed declared mask colors. The [attachment tests](RUNTIME_TESTS.md#development-checks-for-equipment-masks) now separate current biped models from worn instance identity in both views. The tests also cover ownership changes between rank and color reads, 32 automatic update configurations and 4,096 visual ownership cycles with a concurrent reader. The live renderer, observer and cell unload still require a test.

- The real NiOverride capability branch of one installed client failed with script level 6. The 0.5.0.0 beta 7 PEX returns 8. Corrected the getter while retaining the existing SKSE identity and RaceMenu quest minimum. The compiled client now passes through the script branch. Also added the alternate UIExtensions category event. Direct getter and event registration regressions failed before the fixes. Exercised 20 deployed and 21 staged scenarios per configuration in a bounded host. [Coverage and limits](RUNTIME_TESTS.md#development-checks-for-papyrus-clients).

- Preserve the 0.17.1 test package and its matching source archive. All 190 automated test executions passed. The release asset checks covered 59 head and face-part shapes and five skeletons with eight gear files in both views.
- Added a [read-only player face comparison](README.md#read-only-save-comparison) to distinguish saved changes from display problems. The tool follows the save's change table to the player NPC, verifies its face field and resolves full and light plugin identifiers. The separate PlayerFace regression includes a decoy actor, slot changes, ambiguous records, compressed and raw inputs, malformed lengths and untouched input files.
- Fixed loss of precision in saved Sculpt offsets after touching a different vertex or undoing edits. A 128-session regression failed before the change. All 38 portable suites passed in Debug and Release. The independent WARP replay used the 996-vertex deployed head and 612 recorded offsets. Clearing changed 152,237 pixels. Undo restored the frame and every saved offset through 64 additional redo/undo pairs. This does not explain the original appearance reset or establish the origin of these offsets.
- Installation diagnostics now compare the last logged backend version to the package version, parse each editor's field comparison and distinguish changed values from restored values. Results do not establish what was visible.
- Cancel stale gameplay snapshots before the native or Papyrus player preset path can change race or appearance. Reject a late sample captured before a cancellation. Keep mapped NPC recovery on the original race unless the caller applies a new preset to a different race. In that case record the new baseline after switching race. The Menu and Characters tests passed in Debug and Release, including 2,000 repeated mapping cycles.
- Validate entire shader controller chains before cloning or editing any links. Reject cycles, original and sibling aliases, repeated outputs, missing copies and foreign targets. The portable Materials test passed 2,048 repeated two-channel copies in Debug and Release. The Windows Release backend rebuilt against the engine controller types.
- Read the [NIF TBC key format](https://www.niftools.org/nifxml/KeyType.html) for float and RGB tracks. Convert [Kochanek–Bartels tangents](https://splines.readthedocs.io/en/0.2.0/euclidean/kochanek-bartels-uniform.html) with [interval adjustment](https://splines.readthedocs.io/en/0.2.0/euclidean/kochanek-bartels-non-uniform.html) to the existing Hermite representation when reading the template. At endpoints extend the adjacent chord. The Materials test checks sampled values and invalid inputs. HeadFiles verifies serialized scalar and color controllers and rejection without channel reordering. Engine interpolation at endpoints remains unverified.
- Empty-key transform calls can request missing immutable rig tables from workers. A cold call remains a miss. A game task resolves the reference and model for later reads. Separate first-person, third-person and sex keys. Limit the index to 64 weak entries and eight outstanding requests. Invalidate late replies on object, scene or race changes and on world reset. The synthetic concurrency test issued 8,192 requests on eight readers and saw one load. A revised NIF reader rejected oversized and truncated fixtures and passed the 5 × 8 × 2 asset matrix in Windows Release.
- Ordinary editor entry now compares primary and secondary mask values separately. Recheck slot identity after rebuilding sliders and invalidate a pending refresh on an intentional edit. A hidden head mesh no longer blocks a snapshot when player 3D is loaded. Portable and Windows Menu tests passed in Debug and Release, including a changed preview with unchanged base colors, texture sharing, a single object exposed twice and a mismatched type. [The local replay](RUNTIME_TESTS.md#development-checks-for-editor-tints) used 33 actual preset colors through 2,048 simulated openings.
- Live Sculpt publication now prepares changed hosts before locking the appearance store and checks all of them before the first swap. Mask-only history and camera gestures cannot republish an older mesh. An explicit preset assignment invalidates the open player capture even if the game reuses its head pointers. The next display reports its original offset count. Both portable profiles passed 512 [conflict scenarios](RUNTIME_TESTS.md#development-checks-for-sculpt-after-preset-changes). Release and Debug WARP replays retained all 612 offsets, passed 64 undo pairs and rejected a stale clear. No origin is inferred for the original 612 values.
- Selective dye updates compare all layers of a texture slot and recheck their live owners before carrying a private image forward. Preserve working images on failed recoloring and suppress callbacks for those slots. Snapshot output, path and material before foreign calls. Revalidate them after a callback and block recursive notification of the same branch. See [the slot and callback tests](RUNTIME_TESTS.md#development-checks-for-selective-dye-updates).
- Aligned the ItemData v3 event sink and attachment observer with a separately compiled client. Confirm ownership before transferring dye data. Reject ambiguous IDs and schedule one removal event with the old identity after releasing the store lock. [The Windows ABI checks](RUNTIME_TESTS.md#development-checks-for-native-item-and-tint-clients) passed in Debug and Release. Each profile ran 2,048 ItemData transfers and removals and 2,048 TintMask v0 callback exchanges. No change to the packaged 0.17.1 DLLs. Live event fields and rendering still need verification.
- The native item and tint milestone passed all 198 test executions across 38 portable and 61 Windows suites per build type. The 430-method inventory now also checks the forwarding adapter. All 41 artifacts in the existing 11 checksum files verified.
- Corrected a path that forgot applied face offsets when a selected shape disappeared briefly. Release the old geometry and keep only numeric positions. Recheck missing parts with the live appearance, without repeating the editor-entry snapshot writes. The [new rebuild and cancellation tests](RUNTIME_TESTS.md#development-checks-for-temporarily-missing-head-parts) passed in Debug and Release. A second regression exposed an early exit when only the eyes and hair existed and the missing face used custom sliders alone. Development now checks whether an absent selected part carries an active target in its extension or its base TRI on editor entry and retry. This is independent of the user's Test file, which contains only native face values. The original rendering issue still requires a visual result.
- Verified the production BodyMorph v5 map and keyed store across a real DLL boundary against the OBody NG 5.3.0 declaration. The [static and shared runtime tests](RUNTIME_TESTS.md#development-checks-for-the-obody-client) passed 1,024 cycles per client in Debug and Release. Each replayed three local ORMB co-saves. All body record bytes matched and all input hashes stayed intact. Static Debug requires provider cleanup for owning vectors from a private extension, documented in Known Issues. The gameplay DLLs export no test helpers.
- Reproduced a template pose and unrelated child leak in exported FaceGen skeletons. Compared the remap to `NifUtils.cpp` lines 53–114 and 393–610. New nodes retain flags, weights and inverse binds. Added static and dynamic binary checks and a narrow exception for the stock child-eye marker. [Local head and hair checks](RUNTIME_TESTS.md#development-checks-for-remapped-facegen-bones) covered 487 inputs including four explained rejections. A live NPC still needs visual verification.
- Reproduced an external FaceGen pair left behind after a simulated target rejection. [External character loads](RUNTIME_TESTS.md#development-checks-for-external-character-loads) now validate hair, reserve face storage and defer race changes until the files are in place. The game callback runs without the transaction mutex. A nested FaceGen writer cannot replace an in-flight pair. The rollback tests include a linked mesh, an outside writer and an exception. Game-side race handlers remain unverified.
- Reproduced loss of the template lighting type and shadow flags. Four lighting types and two donor shadow flags now survive the independent [overlay checks](RUNTIME_TESTS.md#development-checks-for-overlay-materials). The development effect path uses the pinned stream constructor and destructor IDs 70324 and 70325 with a single generated property and a local controller list. All 27 direct and selected library IDs resolved on each of five runtime files. Both builds matched eight b7 templates and 1,795 property records from local stock meshes. Template rendering and actual game calls are unverified.
- The complete regression through effect templates passed 206 executions. The next [overlay client](RUNTIME_TESTS.md#development-checks-for-the-overlay-client) exercised all 25 v2 entries through a DLL in Release and Debug. Game lookups are separate from pointer conversion, notification and dispatch. Unregistering on a second thread no longer requires a lock held across the caller. An installed callback can replace an entry without causing a second invocation in the same notification.
- All 208 test executions passed after the overlay provider change. The [Override v2 client](RUNTIME_TESTS.md#development-checks-for-the-override-client) then exercised all 39 slots through the production dispatch template in Debug and Release, with 1,024 in-memory appearance reloads per build. The remaining seven compilation-only native method rows now have dispatch tests. Scene writes, texture loading and restoration on live equipment remain pending.
