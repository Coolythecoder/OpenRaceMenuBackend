# Skyrim VR experimental build

This is a headset test build for **Skyrim VR 1.4.15**. It has passed offline
loader, layout and editor tests. It has not been run in a headset.
The combined 1.3.1 installer includes a dedicated VR choice.

## Installation for testing

1. Use an isolated VR profile and a disposable character. Keep a copy of the
   matching save and SKSE co-save outside this profile.
2. Use [SKSEVR 2.0.12](https://skse.silverlock.org/) and the original
   [VR Address Library 0.328.0](https://github.com/alandtse/skyrim_vr_address_library/releases/tag/v0.328.0).
   Keep its unedited `Data/SKSE/Plugins/version-1-4-15-0.csv`. This build checks
   that file before starting CommonLib. A different revision or edited file
   causes the loader to decline the plugin.
3. Disable original RaceMenu, its scripts and archives, any other copy of the
   desktop or VR backend, and patches that target the original DLL. Both
   `skeevr.dll` and `skee64.dll` conflict with this test. Use a profile free
   of mods requiring the original ESP masters for this first test.
4. Choose **Skyrim VR 1.4.15 - Experimental** in MO2 or Vortex. It includes the
   [forked interface](https://github.com/Coolythecoder/open-racemenu), scripts,
   and matching `OpenRaceMenu.dll`, `OpenRaceMenuBackend.dll` and
   `OpenRaceMenuNative.dll`. Keep these files together. Start via the VR loader.

## What to test

- Reach the main menu. Check the SKSE logs for all three plugins and the
  OpenRaceMenu log for `Verified and installed VR RaceSexMenu`. A conflict at
  either menu hook disables the companion. Stop the test if registration failed.
- On a disposable character, open the editor. Confirm the panel is readable in
  both eyes and head tracking stays in control. Try tab movement, a slider,
  color selection, Back, reopening, and the virtual keyboard for naming.
- In an overlay slot choose **Texture**. Look for entries from several packs,
  preview one, cancel, then apply one. Verify makeup changes when changing
  race or sex. **View base skin texture** appears only for a detected skin.
  A registered texture can still be missing from its source pack.
- Test an outfit and body morph, then a small mirrored Sculpt edit and Undo.
  Save to a new slot, exit fully, reload and verify the result. Test on a new
  game only after confirming that naming and exit work.
- To roll back, disable the test package and restore the earlier profile and
  matching save pair. Keep test saves separate.

The desktop camera, character rotation, preview lamp, OBody camera switch
and separate 3D preset browser actor are disabled in VR. Preset application
and Sculpt are separate features. The game handles wand and keyboard events.
Controller mapping, stereo rendering, character creation, saving and third-party
mod behavior need live confirmation.

## Reproduction for developers

Follow the [build prerequisites](README.md#build) and use a fresh build directory.

```powershell
cmake --preset plugin-vr
cmake --build --preset plugin-vr
ctest --preset plugin-vr --output-on-failure
cmake --build --preset plugin-vr --target package
```

The package target produces the native mod under `build/plugin-vr/candidates`.
Build the matching fork's `package_ui` separately. After also building the
two desktop package targets, run `python -B tools/bundle_preview.py --ui path/to/OpenRaceMenu-UI-1.0.1-backend.zip`.
The installer keeps the VR DLLs separate from the desktop builds and hides
the desktop options when VR is selected.

The loader tests distinguish the SKSEVR packed runtime 1.4.15.1 from the
1.4.15.0 executable and CSV version. CommonLib is compiled with the VR layout
alone. The build retrieves the pinned OpenVR headers, import library and license.
No game executable, captured memory or Address Library data is bundled.

Thanks to [outtamercy for the SE and VR captures](https://github.com/outtamercy/SSE-and-VR-exe-dump/tree/81c501ea383d477b54057809a12c7c5a4db1df36).
The comparison covered 50 selected mappings in each game, including the seven
direct backend IDs. In each capture, 38 selected function addresses have
x64 unwind entries. Two more code locations lack entries and ten mappings
refer to data. The VR menu tables identify the original PostDisplay and
CanProcess slots. The captured renderer data pointer matches the VR object
offset of 0x18. Address and layout checks alone cannot verify calling behavior.

Run `python -B tools/check_vr.py <path-to-csv>` after configuring the VR target.
With an already extracted local SkyrimVR dump, add `--dump <path-to-dmp>`
to check the module identity, menu slots and unwind entries. The checker reads
selected metadata locally. Never attach a full memory capture to a bug report.
