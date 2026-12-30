# Open Source RaceMenu 1.4

This installer includes the matching
OpenRaceMenu frontend. No separate interface or original RaceMenu download is
needed. The backend and bridge report 1.4.0. The forked interface companion
keeps its own version number, 1.0.1.

## Preset tools and history

Use a test profile and keep 1.3.2 for rollback. The 1.4 installer includes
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

## Head-part thumbnails

The menu now creates individual thumbnails for player choices. Attached
meshes still appear with their parent. A lower image count is expected.
You can keep your existing thumbnail cache.

## Preset previews

If the browser says “SKEE could not load this preset”, check that this
package supplies `SKSE/Plugins/OpenRaceMenu.dll` and the interface. Disable
the standalone UI and restart Skyrim. Version 1.4 handles the standalone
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

To roll back, disable the 1.4 package, restore the earlier profile and load
the original save with its matching co-save. Keep test saves separate.

The [settings reference](https://github.com/Coolythecoder/OpenRaceMenuBackend/blob/main/CONFIGURATION.md)
and [known issues](https://github.com/Coolythecoder/OpenRaceMenuBackend/blob/main/KNOWN_ISSUES.md)
cover the underlying backend. Follow the installation steps above for this
bundle. References to installing a separate UI apply to the older installer.

## Source and credits

- The matching source package is `OpenRaceMenuBackend-1.4.0-source.zip`. The [backend repository](https://github.com/Coolythecoder/OpenRaceMenuBackend) tracks development.
- The combined source ZIP includes the [matching 1.4 frontend](https://github.com/Coolythecoder/open-racemenu/tree/1075b6eefdc7935f858709f5e66f2b4348f4995d), based on Wuerfelhusten's OpenRaceMenu 1.0.1.
- [Backend notices](THIRD_PARTY_NOTICES.md) and [interface notices](../OpenRaceMenuUI/THIRD_PARTY_NOTICES.md)
