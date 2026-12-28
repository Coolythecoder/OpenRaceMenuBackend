# Configuration

All settings are optional. Put the files in `Data/SKSE/Plugins`. The plugin reads them once during startup, in this order.

1. `skee64.ini`
2. `skee64_custom.ini`
3. `OpenRaceMenuBackend.ini`

The last nonempty value wins for each section and key. The [supplied file](config/OpenRaceMenuBackend.ini) lists the compiled defaults with each key commented out. Remove the leading semicolon from a setting to override it. Keep personal changes in a separate mod so that upgrades preserve them. No original RaceMenu files are required.

For example, this configuration increases the retained body TRI budget, gives the player six body paint slots and sets a square 768-pixel Sculpt view.

```ini
[General]
uBodyMorphMemoryLimit=256000000

[Overlays/Body]
iNumOverlays=6

[Sculpting]
iWidth=768
iHeight=768
```

## Parsing and limits

The reader uses case-insensitive ASCII names. Within each file the first matching section and key win. Surrounding whitespace and matching outer quotes are removed. Numeric values accept a decimal prefix with trailing comments. Use decimal 0 and 1 for switches. A nonzero integer is true. An empty override inherits the preceding value. A malformed nonempty override masks earlier values and falls back to the compiled default. The log shows which files were read and warns about rejected input.

The reference uses a 256-byte profile buffer. Values are limited to 255 bytes. The replacement accepts narrow text, a UTF-8 BOM and UTF-16 LE with a BOM. It rejects embedded NULs, nonfinite numbers, overflowing fields and files larger than 1 MiB. Use loose configuration files. The loader resolves them from the executable's directory before data resources become available.

## Reference and coverage

The settings contract is based on [the reference initialization code](https://github.com/expired6978/SKSE64Plugins/blob/cf9f41119c9c9759072d1521f80b063c96c496d9/skee64/main.cpp#L706-L869) and [brush initialization](https://github.com/expired6978/SKSE64Plugins/blob/cf9f41119c9c9759072d1521f80b063c96c496d9/skee64/CDXBrush.cpp#L13-L94). The file lists 143 applicable reference settings and one additional [editor option](#editor). The reference also reads `[Hooks] bSuppressPatternWarnings`. The replacement does no instruction-pattern scanning, so this option is inapplicable. The pinned code does not read `[Debug] iLogLevel`, `bHeadProcessing` or the misspelled `bAlloyAnyGenderPart` from the distribution. Logging uses the SKSE logger.

Defaults differ between the compiled reference and the configuration shipped in the Anniversary Edition 0.5.0.0 b7 download.

| Setting | No override | Original b7 INI |
| --- | --- | --- |
| General / uBodyMorphMemoryLimit | Zero retained bytes after applying morphs | 256000000 |
| General / uTintHairSlot | 1 | 2050 |
| Overlays/Body / iNumOverlays | 3 | 6 |
| Overlays/Face / iSpellOverlays | 1 | 0 |
| FaceGen / fSliderMultiplier | 1 | 3 |
| Sculpting / fFOV | 45 | 60 |
| Sculpting / iWidth and iHeight | 1024 each | 768 each |
| Sculpting / fOffsetX | 0 | 0.11 |

The reference cache initializes its limit to its own empty size. It sets a custom byte limit only when parsing succeeds. The 256000000 local initializer in `main.cpp` has no effect when that key is absent. The backend retains a bounded temporary preload for clients such as OBody until mesh application. Zero budget then releases decoded entries. Nonzero budgets are capped at 1 GiB and 512 retained files. A valid oversized file can be processed without retention.

## Editor

`bRememberCameraOffsets` defaults to 1 in 0.17.4. The Camera tab remembers Horizontal, Distance and Height in its local axes on each save. Each value ranges from −1000 to 1000. Closing the editor still restores the original view. The backend never saves absolute camera coordinates, player rotation, movement rate, light state or zoom mode. The offsets do not travel with a preset or an NPC.

Set `bRememberCameraOffsets=0` under `[Editor]` to use OpenRaceMenu 1.0.1's temporary Camera tab behavior. The setting prevents both recording new edits and applying a loaded view. It preserves previously stored values when saving. With the setting enabled, use Reset camera and save to a new slot to clear the offsets there. A pre-0.17.4 save, a legacy migration or a new game starts with zeros.

## General

| Keys | Effect |
| --- | --- |
| iBodyMorphMode | 0 adds, 1 averages including stored zeros, 2 applies the original ordered comparison and addition. Empty values produce a finite zero. Invalid modes fall back to 0. |
| iScaleMode | 0 multiplies, 1 averages, 2 adds, 3 uses the largest contribution. Aggregates include the initial scale of 1. A targeted single-node update uses the reference product behavior. |
| bDeferredBodyMorph | Queue even an immediate request on the game task interface. The reference reads this flag without using it in the pinned deformation code. A meshless preload is always read during its original call. |
| bParallelMorphing | Use one extra worker on immutable inputs and private, disjoint vertex ranges for at least 8192 vertices. Accumulation order is unchanged. Mesh publication remains on the game thread. |
| bBodyMorphGPUCopy, bBodyMorphRebind | Select the private upload path and vertex buffer binding strategy. Owned copies protect unrelated meshes in all combinations. |
| uBodyMorphMemoryLimit | Decoded body TRI retention in bytes, as described above. |
| uTintHairSlot | Biped bitmask shared by armor and addon. The mask 2050 covers hair and long hair. |

## Features

| Keys | Effect |
| --- | --- |
| bEnableOverlays, bEnableFaceOverlays | Gate painting and available layer counts. A disabled face group reports zero normal and spell slots. Existing stored values survive. |
| bEnableSculpting | Advertise Sculpt availability and gate editor creation. Existing offsets still load. |
| bEnableHeadExport | Gate head NIF and corresponding tint exports. Character JSON export remains available. |
| bEnableBodyGen, bEnableBodyMorph | Control automatic rules and mesh application. Existing morph data survives a disabled renderer. Automatic BodyGen yields to OBody. |
| bEnableAutoTransforms, bEnableEquippableTransforms | Apply stored node changes on load and process equipment-defined transform metadata independently. |
| bEnableTintSync | Refresh clothing tints when the menu changes hair or skin. Existing mask colors still resolve on attachment. |
| bEnableTintInventory | Refresh a selected armor preview in inventory, container and barter menus. Unique item identity takes precedence over a legacy rank. The dye menu remains available. |
| bEnableTintHairSlot | Match hair lighting on the configured armor slots to the actor override, NPC or template palette, then the race default. |
| bEnableTangentSpaceCorrection | Correct the model-space flag on a private material for matching race skin textures. |
| bEnableFaceNormalRecalculate, bEnableBodyNormalRecalculate | Rebuild supported shading channels after face and body changes respectively. Missing normal streams are left alone. |
| bEnableEarlyRegistration | Opt in to native interface exchange at plugin load. Default registration waits for PostLoad. A client must dispatch after both backend DLLs are available. |

## Hooks

These switches gate the corresponding behavior in the replacement. The backend uses SKSE events and tasks. Timing can differ from the original executable hooks.

| Key | Effect and limits |
| --- | --- |
| bBipedAttach | Enable automatic equipment inspection and equip-event requests. Explicit calls and normal actor loading remain independent. |
| bNativeSliders | Publish custom face sliders to OpenRaceMenu. |
| bSliderCallbacks | Accept custom face slider edits. |
| bMorphUpdates | Apply stored face changes on automatic actor refresh. Explicit menu edits still apply. |
| bMorphExtensions | Use additional TRI hosts when extended morphs are enabled. |
| bHeadPreprocessing | Recover a mapped unique NPC's face data if it is missing or reverted to the pre-preset value on load. Disabled by external heads. This recovery is limited to mappings in the current session. |
| bFaceOverlays | Update face paint during automatic equipment refresh. Explicit overlay requests remain available. |
| bTintInventory, bTinting | Gate inventory preview and color synchronization in addition to their respective feature switches. |

## Overlays

`[Overlays]` contains `bPlayerOnly`, `bImmediateArmor` and `bImmediateFace`. Explicitly enrolled NPCs can use layers even with player-only automatic enrollment. A region set to immediate updates during the current equipment task. A deferred region receives another task that resolves the actor again. Layers with no visible texture are created lazily.

`[Overlays/Body]`, `[Overlays/Hands]`, `[Overlays/Feet]` and `[Overlays/Face]` each have independent `iNumOverlays` and `iSpellOverlays`, capped at 127 per group.

`[Overlays/Data]` controls private alpha properties with `bAlphaOverride`, `iAlphaFlags` and `iAlphaThreshold`. Thresholds are capped at 255. `bForceDecal` forces the decal flag. `sDefaultTexture` names the unpainted diffuse DDS. Invalid or traversing paths are rejected.

## FaceGen

| Keys | Effect and limits |
| --- | --- |
| sTemplateRace | Use matching face TRI paths or compatible nonempty vertex counts to inherit missing slider definitions by sex. Explicit definitions win. Vertex count alone cannot prove a custom mesh has the same vertex order. |
| fSliderMultiplier, fSliderInterval | Adjust continuous custom sliders. Values at or below zero become 0.01. The interval is capped at 1 and the multiplier at 10. Head parts and presets retain integer steps. |
| bDisableFaceGenCache | Drop the backend's cached face TRI data at menu boundaries. The original global engine cache patch is omitted. |
| bExternalHeads | Report external-head mode through CharGen and disable mapped NPC recovery. The caller must still supply valid head files. |
| bExtendedMorphs | Load continuous and preset face sliders. Turning this off also excludes extended TRI hosts. Valid head-part sliders remain available. |
| bAllowAllMorphs | Expand the available race preset flags for the four face variants with valid game-setting counts up to 64. |
| bAllowAnyRacePart, bAllowAnyGenderPart | Relax the respective filters for playable custom head-part sliders and for loading a preset that uses those parts. Extra parts stay hidden. A modded part can still be unsuitable for the selected skeleton or face. |
| bExportSkinToBone | Preserve bind transforms or reset them to identity on an independent copy before converting the exported vertices. |

## Sculpting and brushes

`[Sculpting]` accepts `fPanSpeed` including negative values, `fFOV` in degrees from 1 through 175, and `iWidth` and `iHeight` in multiples of 8 from 64 to 4096. The editor auto-frames the primary part and projects both rendering and picking through the same perspective camera. The fixed 1024-square display DDS stays engine-owned. Other render sizes use GPU resampling. The menu receives the logical dimensions. Rotation uses a trackball with a diameter of 90 percent of the viewport along each axis. Pan speed changes the camera target relative to the original press. Move strength scales the cursor displacement in pixels at every zoom level.

`fBackgroundR`, `fBackgroundG`, `fBackgroundB` and `fBackgroundA` are clamped to the unit interval. `fOffsetX`, `fOffsetY` and `fOffsetZ` move the displayed model without changing export coordinates. `bDrawBrushPoint` and `bDrawBrushRadius` toggle the cursor and ring independently.

For every combination of `MaskAdd`, `MaskSubtract`, `Inflate`, `Deflate`, `Move` or `Smooth` with `Radius`, `Strength` or `Falloff`, use a section such as `[Brush/Inflate/Strength]`. The four keys are `dbDefault`, `dbMin`, `dbMax` and `dbInterval`. Inconsistent limits revert to safe defaults. The initial value is clamped within a valid range. Mask tools operate on binary selection. Their strength and falloff ranges are reported to the UI and default to fixed zeros. Smoothing strength is limited to one. The radial curve uses cubic smoothstep on one minus clamped falloff times normalized distance.

## Verification

`ConfigurationTests` exercises each documented setting independently, all examples together, override order, malformed files and file decoding. Run `python -B tools/check_configuration.py --reference PATH` with the pinned `skee64` source folder to compare the contract. The release check compares the parser and sample without a reference checkout. Refer to [runtime tests](RUNTIME_TESTS.md) for outstanding visual and interoperation checks.

## Interface reskins

For an example, select **Frost** in the FOMOD. To supply your own theme, leave Frost off and provide one loose `Data/Interface/openrm/skin.ini`. Keep the upstream `openrm.ini` alongside it. Both the backend and its matching companion read the winning theme. The theme can be removed without changing the user's preset sort, columns or dates. Restart Skyrim after changing a theme so preview colors are also refreshed.

```ini
[PanelTints]
sNavigation=#C0DDFC
sTitle=#A5DAFF
sStatus=#C9E7F6
sBottom=#BDDDFC
sDialog=#AED4F0

[Text]
bUppercaseTitles=1
bUppercaseTabs=1

[Colors]
bDiamondSwatches=0

[BottomBar]
fButtonScale=1.0
iRowSpacing=5

[Thumbnails]
sHeadColor=212,218,224
sHairColor=34,43,55
sBackgroundColor=39,48,60
```

Panel colors multiply the existing artwork. `#FFFFFF` leaves it unchanged. They affect the navigation panel, settings title, status text, bottom bar and dialog background. Character textures and the Sculpt surface are separate. A missing panel is skipped. A compatible custom SWF can change the artwork while retaining the OpenRaceMenu scripting contract.

Other supported keys include `[Text] bUppercaseCategories` and `[BottomBar] iWrapWidth`. Switches accept 0/1 or false/true. Button scale accepts 0.5 to 2, row spacing accepts 0 to 100, and wrap width accepts 0 to 1000000 (0 disables wrapping). Thumbnail colors use three comma-separated values from 0 to 255. Invalid values leave the last valid setting in place. Use a text file up to 64 KiB. Settings in `[Presets]` are ignored in the theme.

Character reskins follow the winning body, head and hand meshes, texture sets and DDS files. Keep the matching body and UV layout. A texture replacer with no quest or race record replaces existing art and cannot contribute an independent paint registration. See [the paint and skin functions](README.md#discovering-paints-and-character-skins).
