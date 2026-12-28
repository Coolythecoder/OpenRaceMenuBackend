# DDNG startup check for desktop Skyrim

Use this optional tool only if Devious Devices NG warns that it cannot find
`skee64.dll` while OpenRaceMenuBackend is installed. The tool reads your
own DDNG script and makes a separate mod manager ZIP. Nothing is installed
automatically. No game files or third-party scripts come with the tool.

## Create the override

1. Unpack the **tool** ZIP outside Skyrim. You need Python 3.9 or later.
2. Run `python -B ddng_patch.py` from that folder. The file picker uses Tk,
   included with standard Windows Python installations.
3. Select the **winning** `Scripts\zadBQ00.pex` from your DDNG mod or its
   current patch. Save a **new ZIP** outside the game directory.
4. Install that new ZIP in MO2 or Vortex after DDNG, on a desktop test
   profile. Verify that it supplies only `Scripts\zadBQ00.pex`. Keep the
   backend's `NiOverride.pex` and all three backend DLLs active.
5. Restart Skyrim. Check the warning and verify that a heel adjustment
   applies and clears. Other dependency warnings should still appear when
   their respective plugins are missing.

For the command line without the picker, run

```powershell
python -B ddng_patch.py "D:\My Mods\DDNG\Scripts\zadBQ00.pex" --out "D:\Test Mods\DDNG-desktop.zip"
```

**Disable the override before updating DDNG, changing quest patches or
switching profiles.** Regenerate it from the new winning script. For
rollback, disable the generated mod. Never install it on VR.

## What changes

The [DDNG startup check](https://github.com/IHateMyKite/DeviousDevicesNG/blob/f521932f2c479dd0389c0ad3ee830cc5e86fa5bb/dist/scripts/source/zadBQ00.psc#L257-L264)
looks for desktop RaceMenu and then RaceMenu VR by DLL filename. Its
[native probe](https://github.com/IHateMyKite/DeviousDevicesNG/blob/f521932f2c479dd0389c0ad3ee830cc5e86fa5bb/src/LibFunctions.cpp#L438-L450)
does not check SKSE's registered name. On desktop the generator redirects
the VR alternative to `OpenRaceMenuBackend.dll`. It preserves the original
desktop check, missing-provider warning, Mfg Fix check and quest logic.
Detection alone cannot establish that the backend initialized correctly or
that every feature works. Never rename a DLL to `skee64.dll`.

The tool checks the compiled quest, calls and string references, then parses
the result again. It refuses unrecognized checks and existing output files.
The [2026-10-12 nightly](https://github.com/IHateMyKite/DeviousDevicesNG/releases/tag/nightly-20261012)
was tested offline. The tool cannot patch older single-probe scripts.

## Inspect another mod

Run the following with the loose Scripts folder from the affected mod,
or give a single PEX path. This operation only reads script data.

```powershell
python -B ddng_patch.py --inspect "D:\My Mods\Poser Hotkeys Plus SSE\Scripts"
```

The report lists direct calls that mention the DLL, SKSE name or NiOverride.
It can miss checks in DLLs, archives or dynamically constructed strings.
It does not patch Poser Hotkeys Plus. For a compatibility report, include
the mod version, exact warning and relevant lines, with personal paths removed.
