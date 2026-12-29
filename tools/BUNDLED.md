# OpenRaceMenuBackend 1.3.2 with OpenRaceMenu

**Version 1.3.2 public preview.** This installer includes the matching
OpenRaceMenu frontend. No separate interface or original RaceMenu download is
needed. The backend and bridge report 1.3.2. The forked interface companion
keeps its own version number, 1.0.1.

## Preset previews in 1.3.2

If the browser says “SKEE could not load this preset”, check that this
package supplies `SKSE/Plugins/OpenRaceMenu.dll` and the interface. Disable
the standalone UI and restart Skyrim. Version 1.3.2 handles the standalone
browser's generated tint name and checks optional cosmetics during preview.
The separate 3D model is available only on modern desktop Skyrim.

## Project Legacy compatibility test

Install Project Legacy and its requirements separately. Select the standard
runtime if Project Legacy is the only client that needs RaceMenu. Keep its
OBody exclusion file. Try binding a character
with a hairstyle, face paint, a partially transparent tattoo and a sculpt
edit. Change the face paint, update the same slot and check the vessel again
before and after saving and reloading. Watch for missing hair, changes in
tattoo opacity or a vessel that stays invisible. If binding fails, keep
ProjectLegacy.log and the backend log from that session.

ReLight and the Mood Pack are optional. The separate lamp override for the
December 24 pack must win the conflict for `wizardlamp.json`. Check the
wizard lamp after enabling the shelter bedroom upgrade.

## Install with MO2 or Vortex

1. Start with a separate test profile and a disposable save. Keep a backup of
   your original profile, load order, save and matching SKSE co-save.
2. Disable original RaceMenu, its archives and patches, the earlier standalone
   OpenRaceMenu UI, and any other backend or bridge. Replace old installations
   completely to avoid leftover DLLs. Back up your own settings.
3. Open the ZIP directly in your mod manager. Choose one build for the game
   executable in that profile. Launch through the corresponding SKSE loader.

| Game | Required separately | Installer choice |
| --- | --- | --- |
| Skyrim SE 1.5.97 | [SKSE 2.0.20](https://skse.silverlock.org/) and [SE Address Library](https://www.nexusmods.com/skyrimspecialedition/mods/32444) | 1.5.97 Standard |
| Skyrim 1.6.640 through 1.7.x | Matching [SKSE](https://skse.silverlock.org/) and [Address Library](https://www.nexusmods.com/skyrimspecialedition/mods/32444) | 1.6.640 through 1.7.x Standard |
| Skyrim VR 1.4.15 | [SKSEVR 2.0.12](https://skse.silverlock.org/) and unmodified [VR Address Library 0.328.0](https://github.com/alandtse/skyrim_vr_address_library/releases/tag/v0.328.0) | VR 1.4.15 Experimental |

### Desktop options

- Select **Filename compatibility** in place of Standard if a mod such as
  DDNG or Poser Hotkeys Plus checks for `skee64.dll`. Never combine bridges or
  use mods that patch the original RaceMenu DLL. Keep each mod's own scripts
  and dependencies. Disable any separate DDNG override.
- Enable **RaceMenu.esp and RaceMenuPlugin.esp** only if required by a mod,
  a save or the node-scale quest. OBody NG alone does not need these files.
  Preserve existing masters and their load order. These generated plugins
  cover selected forms. [Check the supported references](https://github.com/Coolythecoder/OpenRaceMenuBackend/blob/main/README.md#optional-masters).
- **Frost** changes the interface colors. Leave it unchecked for the default theme.

### VR limitations

**Headset testing is pending.** Read the [VR checklist](VR.md) before use.
VR does not install the desktop add-ons. Keep both `skee64.dll` and
`skeevr.dll` out of the VR profile. The desktop camera, preview light,
character rotation, OBody camera switch and separate preset preview model
are disabled. The separate preset model is also disabled on desktop 1.5.97.

## Try the new interface

Open an overlay or tint slot and choose **Texture**. Check several packs, cancel
a preview, then apply a paint. Makeup follows the current race and sex. The
catalog can list a registration even when its source mod is missing a texture.
**View base skin texture** shows the detected diffuse path when available.
Try a small Sculpt edit and Undo. Save to a new slot, quit, reload and check
the appearance before reopening the editor.

To roll back, disable the whole preview, restore the earlier profile and load
the original save with its matching co-save. Keep test saves separate.

The [settings reference](https://github.com/Coolythecoder/OpenRaceMenuBackend/blob/main/CONFIGURATION.md)
and [known issues](https://github.com/Coolythecoder/OpenRaceMenuBackend/blob/main/KNOWN_ISSUES.md)
cover the underlying backend. Follow the installation steps above for this
bundle. References to installing a separate UI apply to the older installer.

## Source and credits

- The matching source package is `OpenRaceMenuBackend-1.3.2-source.zip`. The [backend repository](https://github.com/Coolythecoder/OpenRaceMenuBackend) tracks development.
- [Frontend and UI build sources](https://github.com/Coolythecoder/open-racemenu/tree/d6396d52a623b135139c59d3888bc44a52718eeb), based on Wuerfelhusten's OpenRaceMenu 1.0.1
- [Backend notices](THIRD_PARTY_NOTICES.md) and [interface notices](../OpenRaceMenuUI/THIRD_PARTY_NOTICES.md)
