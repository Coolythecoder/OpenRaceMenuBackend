# Open Source RaceMenu 1.5

Open Source RaceMenu brings character editing, presets, Sculpt and appearance saves together in one installer. The backend retains the name `OpenRaceMenuBackend` in filenames, logs and developer tools.

**Install the combined 1.5 FOMOD in MO2 or Vortex.** The ZIP includes the [OpenRaceMenu frontend fork](https://github.com/Coolythecoder/open-racemenu), the independent SKSE backend, matching native companion and scripts. Disable any standalone OpenRaceMenu interface and original RaceMenu in this test profile. No separate UI download is needed.

Version 1.5 loads head-part thumbnails on demand and stops preparing 3D previews for neighboring presets. It keeps saved Sculpt projects, A/B looks and the existing save format. See the [large library test](RUNTIME_TESTS.md#15-preview-memory).

The backend provides character editing, presets, Sculpt, desktop camera recall, body morphs, skeleton transforms, overlays and persistent appearance data. Mods can use the native, Papyrus and Scaleform interfaces. The backend and bridge report 1.5.0. The bundled `OpenRaceMenu.dll` companion retains version 1.0.1.

**[Nexus Mods](https://www.nexusmods.com/skyrimspecialedition/mods/205760) · [Release notes](RELEASE_NOTES.md) · [Installation](#installation-and-rollback) · [Optional masters](#optional-masters) · [Known issues](KNOWN_ISSUES.md) · [Build from source](#build)**

## Saved projects and looks

To keep editable layers, choose **Sculpt → Head parts → History and layers →
Sculpt layers → Save project as...** before returning to Sliders. Use
**Open project** in the same menu to resume work. Projects include hidden
layers, opacity, active layer, masks and the visibility and lock settings of
editable parts. Opening a project replaces the current Sculpt edits and
clears stroke undo. Save your current work first.

To reuse an appearance, go to **Sliders → History → Compare A / B**.
Store the current look in A or B, then choose **Save A as...** or **Save B as...**.
Later, select **Saved looks**, choose a name and load it into either slot.
The character changes only when you choose **Show A** or **Show B**.
A look captures the visible appearance. Save a Sculpt project as well if
you want to edit its layers again.

The lists show files for the current race and sex, including files from
other characters using the same folders. A project also needs the same
editable head meshes and underlying face shape. For a different character,
apply the matching look first, then open its Sculpt project. A look still
requires the mods that supplied its appearance.

Under `Data/SKSE/Plugins/CharGen/OpenRaceMenu/`, back up `Looks/*.ormlook`
and `Projects/*.ormsculpt`. In MO2 check the mod receiving generated files
or Overwrite. Use a name of 1–48 characters without a path or extension.
Each folder holds up to 256 documents. Keep names distinct across races
and sexes. The game save and a normal preset contain the visible Sculpt
result. Only the project contains the separate layers.

## Blending, comparison and Sculpt layers

1. In **Sliders**, open **History → Compare A / B** and store **A** before making edits.
   After changing the appearance, store **B**. Recall A or B in the same
   editor to compare. Each changed recall is undoable. These slots clear
   when the editor closes or you switch race or sex.
2. To blend a nose, highlight a preset and open **Tools → Choose parts to load**.
   Set **Nose** to **Load** and **Preset strength** to **50%**, review and apply.
   The native nose sliders move halfway toward the preset. Applying another
   blend starts from the new result. Recall A to try again from the original.
3. Partial strength (1–99%) supports native face, eye, nose and lip sliders,
   weight, body morphs by owner and compatible Sculpt offsets. Only supplied
   keys and vertices are blended. Hair, parts, custom sliders, textures,
   makeup and transforms stay as they were. Use **100%** for the usual
   eleven groups and cosmetic repair.
4. Open **Sculpt → Head parts → History and layers → Sculpt layers**. Make edits on separate layers and
   hide or fade one to see its effect. Edit a visible layer at 100% opacity.
   Changing layers or their composition clears stroke undo. Up to eight
   layers share the current head. Finish with the layers you want visible.
   **Save a project before returning to Sliders** to keep the layer stack.
   Keep a checkpoint before experimenting.

## Preset tools and history

If you have the earlier 1.5 test build, replace the entire package even if your mod manager shows the same version. Use a test profile and keep your previous package for rollback. The 1.5 installer includes
the new menu. Disable any older standalone UI.

1. Highlight a file in **Presets** and press **I** or choose **Tools**. On
   controller, use **List options → Tools and details**. **Check dependencies**
   can inspect a preset even when its separate 3D preview fails.
2. Open **Choose parts to load**. Every group starts on **Keep**. Set only
   the parts you want to **Load**, then choose **Review selection**. The eleven
   groups cover face and custom sliders, hair and facial hair, eyes and brows,
   nose, lips, makeup, Sculpt, body, overlays, skin and transforms. Nose and
   lips use vanilla slider indices. Custom sliders travel with the face.
3. **Repair missing cosmetics** can keep current parts and skip missing
   textures or inactive body owners. To substitute a hairstyle, set it on
   your character first and leave Hair on Keep. Review the warnings, then
   confirm **Apply selected parts**. This keeps your current race and sex.
   No source preset is rewritten. Incompatible Sculpt meshes and unresolved
   required parts can still block the selection. Ordinary Apply stays separate.
4. In **Sliders**, press **I** or use **History** to undo, redo or save a
   checkpoint. Sculpt keeps its own stroke history. The menu groups rapid
   edits after about 900 ms of inactivity. The history stores up to 32
   checkpoints within 64 MiB and resets on a race or sex change.

**Recovery is optional.** If Skyrim closes unexpectedly, reopen the editor
on the same character. Choose **Recover unfinished edits** or **Discard
recovery** and confirm. A draft is keyed by race ID and sex, so another
character can see it. Check the character before restoring. Edits made
just before a crash or while a picker was still open may be absent.
A pending draft is protected until you decide. A clean editor exit removes
the current session's draft. Your game saves and original presets stay separate.

## Choosing a download

Select one build for the game executable used by your profile. The installer includes the interface for every runtime. Install SKSE and Address Library separately.

| Installer choice | Requirements |
| --- | --- |
| Skyrim 1.6.640 through 1.7.x | Use matching SKSE and Address Library files. |
| Skyrim 1.5.97 only (supported) | Use [SKSE 2.0.20](https://skse.silverlock.org/) and the [Special Edition Address Library](https://www.nexusmods.com/skyrimspecialedition/mods/32444). |
| [Skyrim VR 1.4.15](VR.md) (experimental) | Use [SKSEVR 2.0.12](https://skse.silverlock.org/) and the unedited [VR Address Library 0.328.0](https://github.com/alandtse/skyrim_vr_address_library/releases/tag/v0.328.0). |

**VR has not been tested in a headset.** Follow the [headset checklist](VR.md) on an isolated profile. The desktop camera, character rotation, preview lamp, OBody camera switch and separate 3D preset actor are disabled. Keep `skee64.dll` and `skeevr.dll` out of this profile. Desktop add-ons are hidden when VR is selected.

**On desktop**, choose **Filename compatibility for DDNG / Poser Hotkeys Plus** if a mod checks for `skee64.dll`. This installs the backend's own bridge under that filename. Disable any earlier DDNG override and keep the original DDNG and Poser scripts. Use **Standard** for other setups. Both choices register `skee` with SKSE.

**Do not combine the two bridges or use original RaceMenu DLL patches.** A mod that writes to private offsets in the original DLL can crash Skyrim if it finds a different DLL by that name. [Read the compatibility instructions](tools/DDNG.md) before switching. Poser Hotkeys Plus SSE 2.5.1 checks separately for the 1.5.97 Address Library file.

The installer supplies three matching DLLs. Keep them together with the bundled interface. On 1.5.97, only the separate 3D model in the preset browser is disabled. Preset selection, application, the player in the editor and the Sculpt viewport remain enabled. See the [interface test checklist](RUNTIME_TESTS.md).

**Replacing RaceMenu and using reskins.** Disable original RaceMenu and its original scripts, DLL and archives. Use the bundled interface. On desktop, select the [optional masters](#optional-masters) only when required. Conventional character texture replacements can stay installed. Keep the correct meshes and texture paths for your body and head.

The desktop options include an optional **Frost** skin. Leave it unchecked to keep the normal interface or your own theme. Frost uses `Interface/openrm/skin.ini`. It leaves `openrm.ini` and the menu SWFs intact. Use artwork built for OpenRaceMenu. A replacement for original RaceMenu's `racesex_menu.swf` or a binary patch for `RaceMenu.bsa` can break the editor. See [theme settings](CONFIGURATION.md#interface-reskins).

**For mod authors**, the [native SDK](tools/sdk/README.md#discover-tattoos-overlays-and-makeup) and [Papyrus functions](#discovering-paints-and-character-skins) expose paint registrations and face masks from multiple sources. A mod that builds its own list must opt in. Installing the backend alone cannot change that mod's filtering.

### Staying on the published 1.2.4 release

> [!WARNING]
> **Do not update the OpenRaceMenu interface beyond [version 1.0.1](https://github.com/Wuerfelhusten/open-racemenu/releases/tag/v1.0.1) while using OpenRaceMenuBackend 1.2.4.**
> The OpenRaceMenu team [announced that the next interface update will block this backend](https://www.nexusmods.com/skyrimspecialedition/mods/205760?tab=posts&comment_id=182730624).
> Keep the complete 1.0.1 interface installed and save a copy of its archive in case you need to reinstall it.

The earlier `OpenRaceMenuBackend-1.2.4-fomod.zip` covers desktop only and requires that separate UI. When testing 1.5, switch profiles or disable both older packages first.

### Upgrading to 1.5

**If an earlier build rejected an original RaceMenu co-save**, retest the original pre-migration save pair in a separate profile. A later save cannot recover records that never imported. See the [1.2.2 migration and editor checks](RUNTIME_TESTS.md#122-save-import-and-editor-rebuilds).

**Mirror in Sculpt** now uses corresponding points on the undeformed head. Inflate, Deflate, Smooth and Move reflect each new change, including where the brush overlaps the center of the nose. Masks still protect individual vertices. Existing asymmetry is preserved. On custom parts without a reliable match, Sculpt uses the reflected brush ray.

**Replace the complete package**, including the previous standalone UI, `CharGen.pex` and `RaceMenuBase.pex`. The bundled interface, scripts and DLLs work together. Preserve custom INI changes. Keep the same optional masters enabled in the same load order. The compatibility ESPs, SEQ files and save format are unchanged from 1.0.0.

**Before loading a long-running save**, keep a backup of its `.ess` and matching `.skse` files together. Test on a separate profile. See [original RaceMenu saves](#original-racemenu-saves) for migration and rollback limits.

**SMP hairstyles** — Sculpt skips invisible collision meshes that could cover the face. Keep your hair and physics mods enabled. See the [test instructions](RUNTIME_TESTS.md#102-smp-hair-and-mod-organizer).

**Mod Organizer 2** — In the Data tab, check that both `Interface/racesex_menu.swf` and `SKSE/Plugins/OpenRaceMenu.dll` come from the 1.5 package. Changing ESP order cannot resolve a file conflict.

## Compatibility at a glance

- The optimized 1.5 build passed a [desktop smoke test](RUNTIME_TESTS.md#15-desktop-smoke-test) on Skyrim 1.7.104 with SKSE 2.3.1. The editor opened and closed, and the backend recorded two saves.
- The [Project Legacy integration](RUNTIME_TESTS.md#project-legacy) checks the vessel's active race and reloads staged face tints. Install Project Legacy separately. The optional ReLight lamp correction is independent. In-game validation is pending.
- The [1.0.2 Eldergleam NG retest](RUNTIME_TESTS.md#102-smp-hair-and-mod-organizer) passed on Skyrim 1.5.97. Sculpt recorded 12 mirrored edits on a male Nord. The original SMP hairstyle has off-screen coverage only.
- On Skyrim 1.7.104 with SKSE 2.3.1 and the OpenRaceMenu 1.0.1 companion, [1.0.0 passed launch, existing-save restoration and a fresh save comparison](RUNTIME_TESTS.md#100-release-check). [Earlier tests](RUNTIME_TESTS.md#current-profile-checklist) cover the editor and other gameplay features across the 0.17 series.
- The tester confirmed OBody NG 5.3.0, High Poly Head, equipment, skeletons and physics on one profile. The [compatibility matrix](PARITY_MATRIX.md#third-party-compatibility) distinguishes individual mod features, API dependencies and hard ESP masters.
- The desktop choices exclude other 1.6.x versions and builds between 1.5.97 and 1.6.640. VR has its own experimental option. Check each runtime and mod combination in a separate profile.
- Private hooks into `skee64.dll` and original RaceMenu assets are outside the replacement API. See the [known limitations](KNOWN_ISSUES.md), [method comparison](PARITY_MATRIX.md) and [release history](CHANGELOG.md).

## Installation and rollback

**If Presets says “SKEE could not load this preset”**, check which mod supplies
`SKSE/Plugins/OpenRaceMenu.dll`. Disable the standalone UI, let the combined
package supply the DLL and interface, then restart Skyrim. The message comes
from the standalone 3D preview. [Check the preset separately](KNOWN_ISSUES.md#preset-browser).

**If the stock editor opens and Sculpt is missing**, check that the 1.5 package supplies all 21 interface files. In MO2 check the Data tab. In Vortex check deployment and file conflicts. Reinstall the combined ZIP if files are missing, then restart Skyrim. The DLL alone cannot provide the menu.

1. Use a test profile and keep a save from before the update. Install SKSE,
   Address Library and the Microsoft x64 Visual C++ runtime for the companion's
   OpenMP dependency. VR users should follow the [VR checklist](VR.md).
2. Disable the separate OpenRaceMenu interface, earlier backend versions,
   original RaceMenu, its scripts, archives and any separate
   OpenBodyMorph fallback. Use the normal OBody NG 5.3.0 package if desired.
   The compatibility bridge owns the SKSE message address named `skee`.
   Do not combine it with a second provider of that name.
3. Open the FOMOD in MO2 or Vortex and select your runtime. Manually
   extracting the entire installer into Data leaves DLLs in the wrong folders.
   Verify `Interface/racesex_menu.swf`, all nine SWFs under `Interface/openrm/`,
   `Interface/openrm/openrm.ini` and all ten translations. Keep the bundled
   `SKSE/Plugins/OpenRaceMenu.dll`. On 1.6.640 and later it also provides the separate preset model.
   The other two plugins are `OpenRaceMenuBackend.dll` and
   one bridge, either `OpenRaceMenuNative.dll` (Standard) or `skee64.dll` (Filename compatibility).
   Keep the included `Textures/Interface/OpenRaceMenuBackend/ORMBackendSculpt.dds`
   at its original resolution and format. It is a blank display surface.
   Keep `ORMEmptyOverlay.dds` alongside it for unused overlay slots.
4. On desktop, leave the existing OBody DLL and ESP, CBBE or HIMBO add-ons and matching
   BodySlide output enabled. Meshes need their matching BODYTRI files.
5. Launch via SKSE. Confirm the log records native interfaces provided to
   OBody if installed. Its own log should say `BodyMorph Version 5`. In OpenRaceMenu.log
   look for `OpenRaceMenuBackend preview interface v1` on modern runtimes or
   `3D preset preview disabled for Skyrim 1.5.97` on the older runtime.
6. To roll back, disable this archive, restore the original OpenRaceMenu
   interface and matching previous backend, and use the pre-update save. This backend
   has its own co-save format. A migrated game needs the pre-migration
   save and its original co-save for a rollback to RaceMenu.

## Discovering paints and character skins

The bundled frontend calls `ORM_GetInterface_v1` through the SDK and reads `ORM_PaintCatalog` v1 when a texture picker opens. The picker keeps existing localized labels and deduplicates diffuse paths. It filters makeup by race and sex without changing native slider positions. The ordinary registration list remains available if the service is missing. The overlay slot's read-only **View base skin texture** uses the same attached-surface lookup as the Papyrus function below.

From a dependent Papyrus script with the packaged sources available (1.2.4 or later), request paint registrations once after loading, with the editor closed. The request starts asynchronous callbacks. Read again when `CharGen.ORMPaintRevision()` changes. A successful request does not mean every quest has replied. Rate-limit retries and stop polling when your menu closes.

```papyrus
; Start the request outside the editor. Keep the result for your own retry logic.
Bool started = CharGen.ORMRequestPaints()

; In a later update, read all pages in the desired category.
Int offset = 0
String[] rows = CharGen.ORMGetPaints(256, offset)
While rows && rows.Length > 0
    ; Consume rows here. Extended registrations preserve pipe-separated textures.
    offset += rows.Length
    rows = CharGen.ORMGetPaints(256, offset)
EndWhile
```

`ORMGetPaints` returns up to 64 `name;;textures` entries per call, with duplicate paths collapsed within each kind. Use 256 for body, 257 for hands, 258 for feet, 259 for face overlays and 7 for warpaint. Other face tint types are 0 through 14 except 6 (skin tone). Examples include lips (1), cheeks (2) and eyeliner (3). Native visitors can filter race masks by race ID, sex and tint index, and group add-on entries by quest ID. A quest can reuse a label or a folder used by another mod.

`NiOverride.ORMGetSkinTextures(actor, firstPerson, region)` reads the loaded skin surface. Regions 0, 1, 2 and 3 select body, hands, feet and head. The nine entries follow texture-set order. Missing channels have empty strings. An unavailable surface returns an empty array. First-person queries are for the player and exclude the head. Visibility depends on equipment and which mesh is attached. Use existing NiOverride skin functions to apply overrides. Reading these paths never changes the actor.

## Optional masters

On desktop, the installer checkbox adds `RaceMenu.esp`, `RaceMenuPlugin.esp` and their
matching SEQ files. It starts unchecked. Select it only if another plugin
lists one as a master, a save needs the old quest forms, or you want the
node-scale quest. If you already use a separate masters package, leave the
checkbox clear and keep that package enabled. Both ESPs are full plugins.
Keep the same ones enabled in their original slots when upgrading.

**OBody NG requires RaceMenu APIs.** Version 5.3.0 requests BodyMorph v5
through SKSE and its compiled OBodyNative script calls NiOverride.SetBodyMorph.
The main ZIP supplies both. OBody.esp in the tested package lists only
Skyrim.esm as a file master. A profile using OBody alone does not need the
optional ESPs for these calls.

| Plugin | Local form ID | Supplied record |
| --- | --- | --- |
| `RaceMenu.esp` | 000800 | RaceMenu quest and player alias 1 |
| `RaceMenu.esp` | 000801 | RaceMenuHairColor color form |
| `RaceMenu.esp` | 000803 | RaceMenuLight point light |
| `RaceMenuPlugin.esp` | 000801 | RaceMenuPlugin node-scale quest and player alias 0 |

Enable the required plugin before its dependents. Each depends only on
Skyrim.esm. Keep the original RaceMenu BSA, scripts, ESPs and original DLL
disabled. A separate mod such as `Faster Archives - Repacked` can still
deploy `RaceMenu.bsa` after RaceMenu is removed. An enabled matching ESP
can load those assets. See the [verified example](RUNTIME_TESTS.md#archive-provenance).
Do not compact the IDs, flag the plugins as light or rename
them. Restore the original load order and a pre-update save to roll back.

The optional masters retain both full plugin identities, the custom hair
palette entry and the white radius-256 light. Old saved quest variables can
supply the custom hair selection and tint slots after a valid SKEE import.
On desktop the menu uses its own temporary preview light even without the masters.

The build generates these records and SEQ files from `tools/masters.py`.
The form IDs, script bindings and aliases match the local 0.4.20 and 0.5.0
beta 7 interfaces checked during development. A hard master check alone
cannot establish that a mod's use of a quest, plugin internals or assets
will work. Try the dependent mod on a test profile first.

Run the read-only installation check against the active profile's Data
folder and `plugins.txt`. Supply the complete 1.5 FOMOD to check the 21 UI
files and match all three DLLs to one desktop or VR selection. The checker
also compares active compatibility masters against the installer. Omit
`--masters` and `--frontend` for the combined ZIP.

```powershell
python -B tools/check_install.py --data "<Skyrim>\Data" --plugins "<profile>\plugins.txt" --package "Open-Source-RaceMenu-1.5.zip" --references --logs "<SKSE log folder>"
```

For filename compatibility, supply the matching FOMOD with `--package` so the checker can verify the bridge byte for byte.
For standalone builds (Standard only), pass the selected runtime ZIP to `--package` and
the matching optional masters ZIP to `--masters`.

All switches except `--data` are optional. For standalone packages, use `--frontend`
to check the loose UI files against a matching interface ZIP. Changes to translations and the INI
produce warnings. The companion is checked against `--package`. With `--logs`
the checker reports any failed SKEE import in the latest session, the last
editor opening, rejected menu updates and entries into Sculpt. With 0.17.1
the release summaries include geometry,
mask, mirror and history counts. It also compares OBody startup, thread and exchange
times. A warning about a prior session can remain after a new deployment.
Verify the files now and the next launch separately. With `--references`
the checker examines explicit master references in record headers, form lists
and supported VMAD properties. Other fields and script lookups need separate checks.

The checker reports the deployed archive path separately from plugin
activation. With a matching Vortex deployment manifest it checks whether
the staging path and Data path refer to the same file. A missing or stale
record leaves ownership unconfirmed. Runtime loading needs a separate
check in a running game.

## Original RaceMenu saves

Keep the original `.ess` and matching `.skse` file together and **save in a
new slot**. The native bridge reads SKEE records when SKSE loads the save.
The backend uses its own records first if the file contains both providers.
The importer never edits the original files. Future saves write only the
backend's `ORMB` section for the migrated appearance.

- The reader handles keyed body values including zero, player face sliders
  and sculpt deltas, node transforms, overlay membership, node, armor,
  weapon and skin overrides, and item colors, textures and attributes.
  It resolves form IDs and handles through SKSE. Missing plugins can leave
  references unresolved. Check the log for `SKEE co-save` and the counts.
- From 0.15.0, new saves start with a record count (`PLAN`). A missing
  tail is rejected even when the preceding records are intact. Previous
  saves without a count remain readable. The importer builds all stores
  in memory and publishes them together after the last check.
- From 0.17.4, nonzero editor offsets use a separate `VIEW` record. The
  0.17.3 reader skips it and keeps the appearance. Saving with 0.17.3
  discards those camera offsets. Use a new slot when changing versions.
- Unknown top-level sections are skipped. A malformed known record or an
  unsupported version rejects the migration. Some older item records saved
  an in-memory address instead of a blend name. The importer skips the
  unrecoverable name and reports the count. If the log reports rejection,
  keep the original and avoid saving over it.
- This converts appearance data. It cannot restore missing plugin forms,
  update scripts inside the save, or supply missing assets. The offline
  checker uses saved IDs by default and can simulate a particular load order.
  Only the game can confirm that a dynamic reference still exists.

## Equipment and transforms

The engine reads EXTN triples from equipped objects and attaches private
copies of the requested NIFs. SDTA supplies local position, rotation in
degrees and scale. HH_OFFSET sets the NPC node's vertical translation.
The latest visible item wins for each channel. Removing it exposes the
remaining contributions. BNDT tracks the affected node names. The
equipment key `internal` is rebuilt from the current scene on load and
is omitted from presets. Existing per-mod keys stay separate.

Test a change of shoes and a second scale key on the same actor. Check the
first-person skeleton separately. In the plugin log look for `equipment bindings`
and warnings about unresolved EXTN entries. This implementation listens for
equipment and scene updates and polls a bounded set of actors for late changes.
It can apply a change later than a plugin that hooks armor attachment directly.

For the two transform switches, use [Features] `bEnableAutoTransforms`
and `bEnableEquippableTransforms`. Both default to 1. [General]
`iBodyMorphMode` uses 0 for addition, 1 for averaging or 2 for the original
order-dependent comparison and addition. [General] `iScaleMode` uses 0 for
multiplication, 1 for an average, 2 for a sum or 3 for a maximum. The latter
three include the initial identity scale of 1. The two modes default to 0.

## Configuration

At startup the plugin reads `Data/SKSE/Plugins/skee64.ini`, then
`skee64_custom.ini`, then `OpenRaceMenuBackend.ini`. All are optional.
The included defaults (`config/OpenRaceMenuBackend.ini`) are commented.
Use a separate override mod for customizations and restart the game to apply them.
See the [configuration guide](CONFIGURATION.md) for the 143 reference settings, the editor option, code
defaults, differences from the b7 download and the settings that need
in-game checks. The original archive and DLL are unnecessary.

## Native and script compatibility

**C++ plugin authors** can use the [native SDK](tools/sdk/README.md) on Skyrim SE 1.5.97 and the modern build. At SKSE `kPostPostLoad`, call `orm::api::connect().get<IBodyMorphInterface>()` and check the returned pointer. The versioned `ORM_GetInterface_v1` export resolves a built-in service directly from the loaded backend. This path does not require Papyrus, the editor or a message through the compatibility bridge. See the [SE example plugin](tools/sdk/Example.cpp).

- The public BodyMorph v5 and NiTransform v3 interfaces handle keyed
  morphs, visitor callbacks, scale, rotation and position. BodyGen reads
  templates and assignments under `Meshes/actors/character/BodyGenData`.
  Automatic assignment yields to OBody when both are present.
- An independent `RaceMenuBase` quest and `RaceMenuLoad` alias register
  add-on categories, sliders, texture lists and changes. `NiOverride`
  supplies the body, transform, override, overlay and item functions. The offline suite uses
  OBody 5.3.0's actual client header. It exercises both nonzero values and
  marker keys with a value of zero.
- The mesh path validates full or half positions, dynamic float4 position
  arrays and packed UVs. Every partition must use the same complete vertex
  stream. Missing or ambiguous topology skips shading. The backend checks
  ownership and refuses a changed dynamic array. GPU visibility, animation,
  physics and load order need testing in game. For a hard ESP dependency see
  [optional masters](#optional-masters).
- Papyrus `AttachMesh` and `DetachMesh` run on the game task queue. A pending
  call uses an `ATTA` record so its waiting script can resume on reload.
  A restored job waits for its stack and 3D, then retires its task ticket.
  Separate SKSE object readers accept legacy operations with serialized
  names. In 0.17.1, the reader can also recover
  missing names from a matching suspended Papyrus call. It checks the actor,
  view and remaining options first. A conflicting call keeps its own result.
  No saved pointer is dereferenced. This recovery still needs a live test.
  For a named `_1.nif` shape with a matching `_0.nif`, the backend checks
  the triangle and vertex correspondence before interpolating positions.
  An unmatched shape retains the high-weight model. The backend refuses
  shared writable positions or an ambiguous low-weight shape name.
  The native NiTransform interface returns an integer scale mode. The
  Papyrus getter exposes a float to match existing compiled clients.
- Native clients can request `BodyMorph` 5, `NiTransform` 3, `Override` 2,
  `Overlay` 2, `ItemData` 3, `ActorUpdateManager` 2, `Attachment` 1 and
  `FormTag` 1, plus `Preset` 1, `FaceMorph` 2, `TintMask` 0 and `Command` 0
  through the SKSE exchange.
  The console service is available only if the original JobListTool slot
  is available and no plugin has registered `skee`. Check each interface and
  version before using it. This list defines the current coverage.
- Native preset operations run synchronously on Skyrim's main thread.
  The CharGen script (`scripts/CharGen.psc`) provides the same save and load
  operations, with flags for overrides (1), body (2), transforms (4) and
  skin (8). The face always applies. The backend preserves unrelated
  morph keys. It restricts base edits to the player, unique NPCs and
  dynamic actor bases. An optional hair palette form remains unmodified.
- Run `skee help` and `skee diagnostics` in the console to see commands and
  check an actor. With an actor selected, use `skee preset-save Test01` and
  `skee preset-load Test01` for the Exported folder. The `erase` commands
  change the selected actor and can remove data belonging to other mods.
- Use `skee diagnostics updates` for outstanding actor requests and `skee diagnostics bodymorph` for TRI cache and BodyGen counts. `skee dump transforms` and `skee dump itembinding` show the selected reference's keys and item identities in the backend log. [More checks](RUNTIME_TESTS.md#development-console-diagnostics) cover the global reports.
- **`skee dump tints` writes files.** The command saves active rendered equipment textures under `Data/SKSE/Plugins/NiOverride/Exported/TintMasks` with a numbered suffix on collisions. Existing files stay intact. Wait for the log to report completion.

The `PapyrusContracts` test executes selected compiled functions and checks
the native signatures. To check a locally available add-on, run
`python -B tools/check_scripts.py build/plugin/scripts --clients path/to/addon.pex`.
The optional `--reference` directory is for comparing locally supplied PEX
files. No original scripts, assets or reference checkout are needed to use
the mod. See [compatibility limits](KNOWN_ISSUES.md#native-and-papyrus-compatibility).

## Implemented interfaces

| Area | Functions | Scope |
| --- | --- | --- |
| Native sliders | `GetSliderData`, `GetSliderPartData`, `GetModName` | Reads the current race and sex, slider metadata, head parts, original slot numbers, form IDs and source plugin tags. Skyrim applies selections through its existing menu callbacks. |
| Camera | `GetRaceSexCameraPos`, `GetRaceSexCameraRot`, `SetRaceSexCameraPos` | Reads the character creation camera and changes its local position. |
| Player preview | `GetPlayerPosition`, `GetPlayerRotation`, `SetPlayerRotation` | Rotates the third-person model in the menu. The UI sends the original matrix on reset. |
| Preset browser | `GetExternalFiles` | Lists folders and matching `.jslot` and `.slot` files under `Data/SKSE/Plugins/CharGen/Presets`. The UI visits subfolders. |
| Preset files | `ReadPreset`, `SavePreset`, `LoadPreset`, `ReloadSliders` | Reads JSON and legacy details, writes JSON or binary v3, applies supported fields and rebuilds the menu sliders. |
| Equipment | `GetDyeableItems`, `GetDyeItems`, `SetItemDyeColor`, `SetItemDyeColors` | Lists worn items, identifiable dyeable inventory armor and registered dye supplies, applies layer colors and resets individual or all layers. |
| Sculpting | 29 CharGen functions in `src/plugin/SculptMenu.cpp` | Edits the head mesh, rotates and pans the view, handles brush settings and undo, and imports and exports NIF geometry. |

## Appearance resources

- Face sliders use race, slider and morph definitions from
  `meshes/actors/character/FaceGenMorphs/<plugin>/`. Install compatible TRI
  extensions and meshes. Missing or incompatible vertex sets are skipped.
  The character editor also handles face slider paste, custom hair color,
  face tints, overlay selection and a temporary light.
- Node, armor, weapon and skin overrides use private materials. Body,
  hand, foot and face overlays reuse the actor's current skinned mesh.
  Normal and spell layers have independent names. Resetting live textures
  preserves stored NiOverride properties. Supply tattoo textures separately
  through compatible add-ons. Optional Skyrim overlay templates can provide
  lighting settings and ordered controllers for opacity, gloss, specular
  strength, emission, refraction, UVs and color. An unsupported controller
  stops import of the rest of that chain to preserve its slot numbers.
  The [override client](RUNTIME_TESTS.md#development-checks-for-the-override-client)
  and [overlay client](RUNTIME_TESTS.md#development-checks-for-the-overlay-client)
  check the public interface and simulated dispatch across DLLs.
  Offline tests cover [11 lighting types](RUNTIME_TESTS.md#development-overlay-animation-checks)
  and [effect templates](RUNTIME_TESTS.md#development-checks-for-overlay-materials).
  Eye overlays require a skinned mesh with an eye data channel. Parallax,
  parallax occlusion and multilayer parallax require UVs, normals and tangents.
  The engine still needs a visual test for these changes.
- Armor dyes read embedded `MASKT`, `MASKC`, `MASKA` data and loose
  XML definitions under `SKSE/Plugins/NiOverride/TintData` including subfolders.
  Case-insensitive path order determines precedence. Unmasked armor
  gets a neutral whole-surface tint option that excludes skin, hair and
  eyes. Direct3D 11 supports 2D inputs through 8192 pixels per side and
  environment cubes through 2048 pixels per face. It leaves the input
  textures intact. The renderer includes 15 reference blend techniques.
  Optional effects use `SKSE/Plugins/NiOverride/Shaders/Compiled/Effects`
  for compiled DXBC or `Shaders/Effects` for source. The entry point is
  the effect name. Include files and extra resource slots are unsupported.
- The native item service tracks inventory IDs through owner changes.
  A separate `ITEM` record in the backend co-save holds colors, blend
  modes, layer paths and registered dye forms. Build 3 co-saves can omit it.
- NPC base face morphs use `FACE` records. Reference-specific changes use
  `LOOK`. The same size checks run during save, load and offline inspection.
  Each JSON payload can be up to 32 MiB. Together these two record types
  can use 128 MiB including the five-byte actor and sex headers. The plugin
  checks the complete snapshot before writing any records. Check the
  backend log for save errors before retiring an earlier save.

## Preset compatibility

In the editor, a preset with an absent cosmetic plugin can keep the current
parts for missing categories. The browser lists dependencies and the backend
logs missing references. A unique primary face must resolve, and every
nonempty Sculpt entry needs a matching host among the resolved parts.
An invalid form in an installed plugin still blocks application. Native
and external character loads retain their strict dependency checks.

Use **a new filename** for each test. An export contains weight, primary head
parts, native face presets and morphs, hair color, face texture when present,
and native face tints. Files use UTF-8 JSON and are limited to 32 MiB.
Writes use a temporary file in the destination folder before replacing a
confirmed existing file. With a mod manager, check its output or Overwrite
folder for newly created files.

- Imports accept the native fields of RaceMenu JSON formats 1–3. Head parts
  resolve by plugin and local ID or editor ID. Missing required forms and
  incompatible head parts prevent application. Hair colors outside the
  native palette use the closest available palette entry and a runtime tint.
- Import and export preserve custom morphs, sculpt offsets, body values,
  transforms, face textures and node and skin properties. Head shapes,
  paints and custom morphs that need missing resources may look different.
  Saving over a confirmed existing file keeps the first original in a
  sibling `.bak`. Use new filenames to retain multiple revisions.
- CharGen reads binary v2 and v3 `.slot` files. `SavePreset(path,false)`
  writes v3 binary. This format omits Sculpt, body keys, overlays and
  transforms. Use JSON `.jslot` for these or for OpenRaceMenu's independent
  preview. The native Preset interface continues to write JSON.
- Sculpt supports mask, unmask, inflate, deflate, move and smooth. It
  provides mirror painting, per-mesh locking, wireframe and a 512-action
  history. Masks are editing aids. The preset and co-save store vertex
  offsets against compatible face morph hosts. The editor reads triangles,
  UVs and transforms from the equipped head part's NIF, and coordinates
  from the actor's neutral FaceGen data. Missing, ambiguous and incompatible
  models are skipped. Opening the editor does not reapply the face.
- Head export writes a NIF and DDS under `Data/SKSE/Plugins/CharGen`.
  It needs the live tint and a compatible rigged template for each part.
  Export checks the character, bone palettes, partitions, materials and
  tint link. Missing or ambiguous data stops the export before the pair is
  installed. Check the backend log for the result. Import requires matching
  vertex order and triangle winding. It accepts reordered faces, preserves
  masked vertices and leaves the actor's tint unchanged. When a face-only
  or eyes-only import would pull both eyelids away from the eyes, the
  editor cancels the import before applying any changes. Import compatible
  face and eye meshes together or mask the sockets to keep their positions.
  A matching `.jslot` is optional. Check the conversion itself if the
  source meshes already disagree.
- CharGen character exports use the `Exported` subfolders under
  `SKSE/Plugins/CharGen`, `Textures/CharGen` and `Meshes/CharGen`.
  External loads can write FaceGeom and FaceTint files for a unique NPC
  with a stable plugin ID. The backend writes a copy with that actor's
  tint path in the face shader. It checks the skin targets, vertex
  weights, diffuse paths, face normals and tint before writing the pair.
  The backend waits for both files before switching the target's
  race and attempts to restore them on rejection. See the
  [file rollback test](RUNTIME_TESTS.md#development-checks-for-external-character-loads).
  The backend cannot verify that another mod still supplies each texture. Missing
  or incomplete FaceGen data is rejected. To restore the previous files, disable the
  affected output or move the sibling `.bak` files back to the original
  names. Delete requests rename files to `.removed-<number>.bak`.
  Keep a separate save because clearing a mapping does not undo base edits.

## Build

Use an x64 Visual Studio 2026 developer shell with C++ tools, a Windows SDK,
CMake 3.25 or newer, Python 3.9+ and Ninja. For the plugin, set `VCPKG_ROOT` to a
bootstrapped [vcpkg](https://github.com/microsoft/vcpkg) Git checkout containing
the baseline in `vcpkg.json`. CMake fetches pinned sources for nlohmann/json, tinyxml2
and, for the plugin, CommonLibSSE-NG, the OpenRaceMenu fork, nifly and Caprica.
Install Node.js before configuration to include CameraInterop, SliderInterop,
MenuInterop and SculptInterop. They run the pinned ActionScript methods against C++ fixtures.
The optional [overlay scans](RUNTIME_TESTS.md#development-overlay-animation-checks)
require Python 3.10 or newer and the `lz4` package for compressed archives.

```powershell
cmake --preset plugin
cmake --build --preset plugin
ctest --preset plugin
cmake --build --preset plugin --target package
cmake --build --preset plugin --target source_zip
```

For Skyrim 1.5.97, configure, build and test with the separate `plugin-se` preset.
It uses the SE object layouts and the original SKSE query interface.
Run `cmake --build --preset plugin-se --target package` for the SE ZIP.

For VR, use `plugin-vr` and follow the [VR build instructions](VR.md#reproduction-for-developers).
CMake produces native ZIPs under each preset's `candidates` folder. These
standalone builds use the Standard bridge and need matching UI assets.
The [combined preview installer](#producing-a-local-candidate) adds the UI,
runtime selection and desktop options. The separate `-source.zip` contains
the backend source, build files, dependency pins and tests. The build does
not install anything in the game.

To run just the portable C++23 tests with CMake and Ninja, without Skyrim,
SKSE, CommonLib or vcpkg, use the following commands.

```sh
cmake --preset core
cmake --build --preset core
ctest --preset core
```

### Read-only save comparison

The development Windows tests also build a separate BodyMorph v5 client.
`build/plugin/BodyHost.exe --cosave path/to/file.skse` reads the backend's
body assignments through the OBody NG 5.3.0 interface. It verifies visitors,
owner keys, zero values and the original BODY and optional BNAM record bytes
after a memory-only reload. `BodySharedHost` repeats this with a shared
C++ runtime. Keep the test clients and their provider DLLs in the build
directory. They are excluded from the mod packages.

The development [NiTransform client](RUNTIME_TESTS.md#development-checks-for-the-native-transform-client)
also accepts `--cosave path/to/file.skse`. It reads actor transform lists
from backend LOOK records and verifies the three private serialization
formats in memory. No test client needs a running game.

`CosaveCheck path/to/file.skse` reads backend records, re-encodes them
in memory and reports any inconsistencies. With an original SKEE save it
performs a migration dry run. It skips unrelated plugins' data.

```powershell
build/core/CosaveCheck.exe old.skse --map-to target.skse --female
build/core/CosaveCheck.exe old.skse --map-log skse64.log --female
build/core/CosaveCheck.exe old.skse --compare-to later.skse --female
```

Use `--female` when the original SKEE player is female. It selects the
original player's face bucket. A target co-save supplies a modern SKSE
`PLGN` table. A log must contain the complete map for the source save.
It cannot identify new plugins. Comparison expects a later save of the
same playthrough. It translates IDs, models a save and reload in memory,
then reports differences including empty names, owner keys and pending
mesh jobs. It counts player Sculpt offsets and identifies added, modified and
removed vertices separately from sliders, hair, texture or transform changes.
Gameplay and mod scripts can legitimately change them.
A zero exit means the check ran without missing mappings. A difference
can still be present. Exit 2 means missing mappings. Exit 1 means the
check failed. The tool neither edits a save nor validates the `.ess`,
VM state, missing assets or rendered appearance.

For backend saves, the [development Sculpt replay](RUNTIME_TESTS.md#development-replay-from-a-player-co-save)
can also read the player's saved layer directly. It uses a local head NIF and the same ORMB
transaction as the plugin. Keep the in-game visual check separate.

The development tree includes an optional native face check for Skyrim SE
v12 saves with form version 78. LZ4 saves require the Python package
`lz4` in the interpreter running the tool. Neither Skyrim nor the backend
needs Python. Use completed files from the same character.

```powershell
python -B tools/check_player_face.py before.ess --preset Test.jslot
python -B tools/check_player_face.py after.ess --compare-to before.ess
```

This command compares the player NPC's 19 morphs and four preset indices
byte for byte. It resolves head parts and the face texture by plugin name
and local ID. A preset needs plugin-qualified identifiers and may omit
extra parts such as a hairline. Comparing two saves also checks the hair
color form and counts extra parts as a difference. Exit 0 means the selected
fields match, 1 means differences, and 2 means comparison was inconclusive.
The check excludes weight, makeup, hair RGB, custom sliders, Sculpt offsets,
body values and the actual rendered head. Use the co-save comparison above
for backend records. Never save over a known good pair to run either check.

### Additional offline tests

In the development tree, `tools/check_addons.py` checks compiled clients,
including menu callbacks registered by name. `tools/check_scripts.py`
checks script API levels separately from the SKSE plugin version.
See [add-on tests](RUNTIME_TESTS.md#development-checks-for-papyrus-clients). Inspecting compressed BSA entries requires Python's `lz4` package.
Use `--replay` only with trusted PEX files. The tests supply
simulated game services and send recorded slider writes through the
native morph implementation. `tools/check_body_assets.py` can distinguish
all children from declared targets with `--declared-targets`. Set
`--view first` or `--view third` for a known perspective. Conflicting
tags with no unique owner fail. See [offline checks](RUNTIME_TESTS.md#0160-offline-checks).
The plugin preset runs Direct3D WARP tests for dyes, face tint capture,
mesh rendering, picking, wireframe, undo and render state. To exercise
local assets, pass one or more NIFs to `HeadFilesTests`, or a single head
NIF to `SculptViewTests`. The [head export checks](RUNTIME_TESTS.md#development-checks-for-remapped-facegen-bones)
cover both static and dynamic skinned meshes. The second tool can also save a screenshot if
given a new PNG path as the second argument. To check the actual brush
and exact pixel restoration with Undo, pipe the raw NIF bytes of a human
head to `SculptViewTests.exe --mirror-stream`. See the
[off-screen nose tests](RUNTIME_TESTS.md#off-screen-results).

After building the three archives with CMake, run
`python -B tools/check_package.py --candidates` to verify their contents,
the 46 menu bindings and both direct history controls. Omit `--candidates`
to recheck the release files in `build/plugin` produced by `tools/release.py`.
Run `python -B tools/api_inventory.py PATH_TO_SKEE64`
against the pinned source to verify callback signatures and the matrix.
Debug presets are `core-debug` and `plugin-debug`.

To compare weight pairs in a mesh folder or one Skyrim SE BSA, use
`python -B tools/check_weight_pairs.py --checker build/plugin/SkinStreamTests.exe --legacy-checker build/plugin/HeadFilesTests.exe PATH`.
Repeat `--checker` with the Debug executable to compare both builds. For a
general model read check use `python -B tools/check_model_input.py --checker build/plugin/HeadFilesTests.exe PATH`.
These commands read local assets without installing or extracting them.
Compressed archives need the Python `lz4` package. See the
[attachment test](RUNTIME_TESTS.md#paired-attachment-models) for limitations.

To test installed NIFs without modifying them, pass one or more skeleton paths
to `SkeletonNifTests`, followed by `--gear` and one or more NIFs with SDTA or
HH_OFFSET. With no arguments the test uses an in-memory NIF.

To check files against the actual upstream preset parser, point
`ORM_FRONTEND_SOURCE` at a local OpenRaceMenu checkout. This optional test
fetches Glaze headers and compiles the upstream parser. The plugin presets
also exercise that parser against generated presets. You can also pass local `.jslot` paths to
`PresetInteropTests` for read-only compatibility checks. `PresetInteropTests --body <copy.skse>` checks the player’s ORMB body through an in-memory preset in all three calculation modes.

```powershell
cmake --preset core -B build/interop -DORM_FRONTEND_SOURCE=C:/src/open-racemenu
cmake --build build/interop
ctest --test-dir build/interop --output-on-failure
```

## Test in Skyrim

For VR use the [headset checklist](VR.md). The following steps cover desktop profiles.

The [current profile checklist](RUNTIME_TESTS.md#current-profile-checklist) is complete across several builds. The tester confirmed that [OBody NG and High Poly Head](RUNTIME_TESTS.md#obody-and-high-poly-head) work in regular gameplay. Physics, skeletons and equipment worked on 0.17.9. The steps below describe the broader test procedure for other setups.

1. Use the setup above and load a disposable character.
2. Open OBody, change the player preset, then change an NPC. Equip and
   remove armor. Check that the player and NPC remain independent.
3. Save to a new slot, quit and reload. Check both actors and reopen
   OBody. Test a preset hover without confirming in OpenRaceMenu.
4. Launch through SKSE and open character creation. Look for
   `Bound 16 CharGen functions` in `OpenRaceMenuBackend.log` in the SKSE logs
   directory. The log also records the game version and registration failures.
5. Browse a hair or eye slider. Check a source filter, preview a part, cancel
   and confirm the original part returns. Switch sex or race and reopen details.
   The list should reflect the new character.
6. Pan and zoom the camera, rotate the model, then reset and close the menu.
   Verify that the model and camera return to their original transforms.
7. Save a preset with a new name such as `Nord Female Test 01`. Include the
   character's actual race and sex to help the browser rank compatible choices.
   Confirm the file appears in the browser.
8. Change hair, weight, nose and war paint. Select the saved file, verify
   the **same race and sex** and confirm. Check both the character and the
   sliders after the refresh. Look for `Saved`, `Applied` and `Refreshed` in
   the backend log. Close the menu, save to a new slot and reload.
9. Only then try imports or a different race. The UI can switch race and sex
   before the final native checks. If a switch fails partway through, reload
   the test save. The backend cannot undo changes already made by the game.
10. Test a custom face slider, hair color and body paint. Check the changes
    after equipping an outfit, saving and reloading. Try one dye layer on
    equipped armor. Unequip it, equip a second copy and check the dye stays
    with the original item. Test reset and transfer to another actor.
11. Open Sculpt. Look for `Sculpt editor opened` and check the face
    is visible. Rotate, pan and zoom, mask one cheek and test Inflate on
    the other. Undo, redo and save a new preset. Check the edit persists
    through a reload. Export the head under a new name, then import the
    matching mesh and verify Undo restores the earlier state.
12. In a separate profile with the optional masters, check for missing
    masters and Papyrus binding errors. Confirm the quests are running
    with `sqv RaceMenu` and `sqv RaceMenuPlugin`. Exercise a dependent mod
    and check that changing and resetting head scale preserves its other
    node transforms. Save to a new slot and inspect after reload.

To roll back the plugin, disable this ZIP and re-enable the previous version.
Exported presets and changes saved to a character remain on disk.

## Integration notes

- [Bridge.as](https://github.com/Coolythecoder/open-racemenu/blob/1b59c579f66c9f7f7230f86aa662f1ee084f3afa/source/actionscript/OpenRaceMenu/openracemenu/Bridge.as)
  reads the CharGen and NiOverride namespaces separately. The backend exposes
  implemented functions only, on the character creation movie. It leaves
  `OpenRaceMenuPreviews` to the bundled companion.
- [PresetApply.as](https://github.com/Coolythecoder/open-racemenu/blob/1b59c579f66c9f7f7230f86aa662f1ee084f3afa/source/actionscript/OpenRaceMenu/openracemenu/PresetApply.as)
  can change the actor's race and sex between reading and loading. A menu
  session retains the validated document during that transition, then
  resolves forms and tint slots again before changing the player.
  The Scaleform preset calls expect boolean `false` on success.
- The companion is compiled from the pinned frontend fork with a narrow,
  versioned adapter. It refuses the player, shared NPC data and placed
  actors. Stock OBody connects separately through SKSE messaging.

## License

New code is GPL-3.0-or-later. The combined distribution uses GPLv3 and
retains the original licenses of its components. See [LICENSE](LICENSE) and
[third-party notices](THIRD_PARTY_NOTICES.md). Distribute corresponding
source with binaries and preserve the dependency sources at the pinned
revisions when publishing.

## Producing a local candidate

Every FOMOD must pass the native Vortex parser before its ZIP and checksum
are released. Use Windows x64 with Node.js 22 or newer. Set
`ORM_VORTEX_NATIVE` to the absolute path of your installed Vortex
`modinstaller.node` beside `ModInstaller.Native.dll`, or run
`python -B tools/vortex.py --prepare` once to download and verify the pinned
Nexus Mods parser (0.13.3). Its binaries stay in the build directory.
The packaging checks run offline in temporary folders. They compare every
planned copy and destination for all 17 combined or 16 desktop choices.
A missing parser, a parse error, an unexpected copy or a timeout blocks the ZIP.
To recheck an existing ZIP run `python -B tools/vortex.py path/to/installer.zip`.
Add `--desktop` for the desktop-only installer. Flat developer ZIPs have
no FOMOD script. Run `python -B tests/VortexTests.py` to exercise both
layouts with disposable files and verify failure handling.

The combined source ZIP includes the matching frontend in `frontend/`. CMake uses
that directory when present. A backend-only Git checkout fetches the
[pinned 1.5 frontend source](https://github.com/Coolythecoder/open-racemenu/tree/1b59c579f66c9f7f7230f86aa662f1ee084f3afa)
for native builds. To build the menu, use that same revision from
`build/plugin/_deps/openrm_frontend-src/` or the bundled `frontend/` directory.
From the frontend root, run `node tests/editor-tools.js` and
`node tests/preset-browsing.js` to check editor behavior and preview requests.

Build, test and run the `package` target for each of `plugin`, `plugin-se`
and `plugin-vr`. Build `package_ui` separately in the matching frontend tree.
From the backend root, run the following command with that ZIP.

```powershell
python -B tools/bundle_preview.py --ui path/to/OpenRaceMenu-UI-1.0.1-backend.zip
```

The combined installer is `build/release-1.5-final/Open-Source-RaceMenu-1.5.zip`.

### Desktop development packages

The following commands produce separate developer artifacts without the bundled UI.
Choose one release command per version in the configured x64 development shell.
For both desktop runtimes and a desktop FOMOD, configure `cmake --preset plugin-se`
and run `python -B tools/release.py --se`. This adds a third Release suite,
checks the standalone 1.5.97 package and builds the installer from the two
runtime packages and optional masters. To recheck the standalone 1.5.97 ZIP,
use `python -B tools/check_package.py --se-build build/plugin-se`.
Run `python -B tools/check_runtime.py "<Skyrim>\Data\SKSE\Plugins" --runtime 1.5.97`
to check the selected addresses against the local Special Edition Address Library.

For the modern runtime alone, run `python -B tools/release.py`. It builds
and runs the two Release suites, checks the three archives, and
writes a test report and SHA-256 file in `build/plugin`. The script stops
if a release file for that version exists. Pass `--debug` to include both configured
Debug suites in the report and `--reference PATH_TO_SKEE64` to require the API
and configuration checks against the pinned source. The separate Debug
presets can be run with `cmake --preset core-debug`,
`cmake --build --preset core-debug` and `ctest --preset core-debug`.
Use `plugin-debug` for the Windows plugin checks. Debug builds are for
diagnostics and are never packaged by the release script.
