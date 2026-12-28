# Third-party notices

OpenRaceMenuBackend is an independent implementation. The package contains a
modified OpenRaceMenu native companion. No original RaceMenu DLL, OBody DLL,
game meshes, textures, presets, SKSE or Address Library files are distributed.

## Components and changes through 28 December 2026

- [SKSE Menu Framework 3 API](https://github.com/QTR-Modding/SKSE-Menu-Framework-3-API/blob/1dcb70179076aae4ab626f43c5baab2735ca5877/SKSEMenuFramework.h#L43-L66)
  by QTR-Modding and contributors. The OBody preview optionally registers
  for the public after-render event after checking the [version exports](https://github.com/QTR-Modding/SKSE-Menu-Framework-3/blob/a63fb6c8e40cd12e9f835c731db8703f84a5c564/include/SKSEMenuFramework.h).
  No framework binaries or headers are bundled.

- OpenBodyMorph 1.0.0, GPL-3.0-or-later. The TRI decoder, deformer, cache,
  data store, tests and offline inspection tools are in `include/obm`,
  `src/obm`, `tests/Body*` and `tools`. The store has keyed deletion and
  per-actor replacement. The adapted renderer in `src/plugin/body/Engine.cpp`
  uses this project's SKSE lifecycle, private vertex buffers, native
  callbacks, attachment updates and co-save. The original patched OBody
  client, diagnostics, configuration and standalone plugin are excluded.
- [SKEE](https://github.com/expired6978/SKSE64Plugins/tree/cf9f41119c9c9759072d1521f80b063c96c496d9/skee64)
  by expired6978 and contributors, GPL-3.0. The public C++ ABI declaration
  `IPluginInterface.h` is included unchanged in `include/orm/interop`.
- [OBody NG 5.3.0](https://github.com/Aietos/OBody-NG/tree/59fd0412395aa5b46e5c8bf67d58ce3e482db14c)
  by Aietos and contributors, GPL-3.0. Its `include/SKEE.h` is reproduced in
  `tests/interop/OBody530.h` for a cross-interface consumer test.
- [OpenRaceMenu 1.0.1](https://github.com/Wuerfelhusten/open-racemenu/tree/04649d66252c3ba0668a1fd8fb9c232b0f6a1247),
  by Wuerfelhusten and contributors. Development builds use the
  [frontend fork](https://github.com/Coolythecoder/open-racemenu/tree/d6396d52a623b135139c59d3888bc44a52718eeb)
  with the appearance client replaced by `src/companion/Appearance.cpp`.
  The build generates local copies of selected preview sources and routes
  their queued scene work through the game-thread scheduler. The pinned
  checkout remains unchanged. The plugin tests use its preset parser.
  The 1.5.97 build maps stream, message and texture functions to SE IDs
  and excludes the independent preset actor. See `src/companion/LegacyFrontend.cmake`.
  All builds use `include/orm/RuntimeTarget.h` for loader checks.
  The fork retains OpenRaceMenu's preview renderer derived from the GPLv3 SKEE
  renderer and uses [nifly](https://github.com/ousnius/nifly/tree/cca0a770094bb962fb28ea1fec5ea903e68fda8e)
  with half and Miniball. The backend uses OpenRaceMenu's external texture
  helpers to display the sculpt view and links nifly for NIF import and
  export. The upstream notices accompany the DLL.
- VR builds use the [Valve OpenVR SDK](https://github.com/ValveSoftware/openvr/tree/60eb187801956ad277f1cae6680e3a410ee0873b)
  selected by CommonLib. The package includes Valve's license under `OpenVR`.
  The [reference captures](https://github.com/outtamercy/SSE-and-VR-exe-dump/tree/81c501ea383d477b54057809a12c7c5a4db1df36)
  by outtamercy provided menu layout evidence. No captured data is bundled.
- [Caprica 0.3.0](https://github.com/Orvid/Caprica/releases/tag/v0.3.0) is a
  build tool. Papyrus code and compile-only import declarations in this
  project are original. The compiler is excluded from the mod.

## Format references

The independent co-save checker follows SKSE's [plugin list records](https://github.com/ianpatt/skse64/blob/master/skse64/InternalSerialization.cpp)
and [form resolution](https://github.com/ianpatt/skse64/blob/master/skse64/Serialization.cpp).
It reads records and log rows without linking SKSE into the offline tool.
The message bridge and client replay do not include third-party client PEX
files. Users supply their own resources for the optional asset checks.

## Build dependencies

- [JSON for Modern C++ 3.12.0](https://github.com/nlohmann/json/tree/v3.12.0)
  by Niels Lohmann and contributors. The package includes its MIT license.
- [TinyXML-2 11.0.0](https://github.com/leethomason/tinyxml2/tree/11.0.0)
  by Lee Thomason and contributors, zlib license. The package includes
  its license in the tinyxml2 folder.
- [Glaze 8.1.0](https://github.com/stephenberry/glaze/tree/v8.1.0) and
  [DirectXTex](https://github.com/microsoft/DirectXTex) are used by the companion.
  The backend also uses DirectXTex for face texture capture and validation.
- [CommonLibSSE-NG 7.2.0](https://github.com/alandtse/CommonLibSSE-NG/tree/7a60f4de794095d7b0f8928d1b930a52e9a7da83)
  from alandtse and contributors. See the project's COPYING, EXCEPTIONS.md and
  legacy MIT attribution in the package. This revision provides typed
  RaceSexMenu arrays and the Address Library v5 reader.
- [DirectXMath](https://github.com/microsoft/DirectXMath),
  [DirectXTK](https://github.com/microsoft/DirectXTK),
  [fmt](https://github.com/fmtlib/fmt), [rapidcsv](https://github.com/d99kris/rapidcsv)
  and [spdlog](https://github.com/gabime/spdlog). The package includes the
  individual notices from vcpkg under `docs/OpenRaceMenuBackend`.

## Compatibility references

The public [CharGen](https://papyrus.bellcube.dev/skyrimse/script/chargen/),
[NiOverride](https://papyrus.bellcube.dev/skyrimse/script/nioverride/) and
[RaceMenuBase](https://papyrus.bellcube.dev/skyrimse/script/racemenubase/)
indexes and [compiler declarations](https://github.com/russo-2025/papyrus-compiler-test-sources/tree/main/RaceMenu)
were consulted for Papyrus signatures, event names and version constants.
The script bodies are original. The additional FaceMorph and TintMask
interfaces follow the corresponding public SKEE C++ headers at the pin above.
The original-save reader implements the record formats exposed by the same
project's StringTable, BodyMorph, FaceMorph, NiTransform, Override, Overlay
and ItemData serialization functions.

Local RaceMenu 0.4.20 and 0.5.0 beta 7 installations supplied test
references for public Papyrus signatures, quest aliases, form IDs and
editor IDs. The optional TES4 plugins and SEQ lists are independently
generated. The archives contain no original RaceMenu plugins, scripts,
textures or meshes. The head exporter was tested against local Skyrim
NIFs and custom head models. Those files are not distributed.

The user-facing contract comes from
[OpenRaceMenu](https://github.com/Wuerfelhusten/open-racemenu/tree/04649d66252c3ba0668a1fd8fb9c232b0f6a1247)
by Wuerfelhusten and contributors. The public
[SKSE menu definitions](https://github.com/ianpatt/skse64/blob/master/skse64/GameMenus.h)
and [SKEE behavior](https://github.com/expired6978/SKSE64Plugins/blob/cf9f4111/skee64/ScaleformCharGenFunctions.cpp)
were consulted to check native slider indexing and local camera transforms.
The [AE slider refresh binding](https://github.com/expired6978/SKSE64Plugins/blob/cf9f4111/skee64/SKEEHooks.h)
and [preset format](https://github.com/expired6978/SKSE64Plugins/blob/cf9f4111/skee64/PresetInterface.cpp)
served as references for the in-game preset integration.

The independent saved mesh reader uses the public [SKSE object registry](https://github.com/ianpatt/skse64/blob/master/skse64/PapyrusObjects.h)
and [delay functor](https://github.com/ianpatt/skse64/blob/master/skse64/PapyrusDelayFunctors.h)
binary interfaces. The game supplies the registry, VM and serializer.
This distribution contains no SKSE implementation or original co-save data.
