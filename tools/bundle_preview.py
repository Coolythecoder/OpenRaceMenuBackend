"""Bundle verified CPack targets and the fork's package_ui archive into one release installer.

Run from the backend root after building package on plugin, plugin-se and plugin-vr:
python -B tools/bundle_preview.py --ui path/to/OpenRaceMenu-UI-1.0.1-backend.zip
"""
import argparse
from copy import deepcopy
from hashlib import sha256
import json
from pathlib import Path
from shutil import copyfile
from tempfile import TemporaryDirectory
from xml.etree import ElementTree as XML
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

import check_install
import fomod
import vortex


VERSION = json.loads((Path(__file__).resolve().parents[1] / "vcpkg.json").read_text())["version-semver"]
DISPLAY_VERSION = VERSION.removesuffix(".0")
BASE = "OpenRaceMenuBackend-" + VERSION
TITLE = f"Open Source RaceMenu {DISPLAY_VERSION}"
INSTALLER = f"Open-Source-RaceMenu-{DISPLAY_VERSION}.zip"
DOC = "docs/OpenRaceMenuBackend/"
VR_LICENSE = DOC + "OpenVR/LICENSE"
CONFIG = "fomod/ModuleConfig.xml"
INFO = "fomod/info.xml"


def read(path):
    with ZipFile(path) as archive:
        return fomod.payload(archive)


def menu(path):
    names = {n.casefold(): n for n in check_install.FRONTEND}
    files = {names.get(n.casefold(), n): b for n, b in read(path).items()}
    required = set(names.values()) | {"docs/OpenRaceMenuUI/LICENSE", "docs/OpenRaceMenuUI/THIRD_PARTY_NOTICES.md"}
    if set(files) != required or not all(files.values()):
        raise ValueError("Expected the complete UI-only ZIP from the pinned fork")
    movies = [sha256(files[n]).digest() for n in sorted(files, key=str.casefold) if n.endswith(".swf")]
    if sha256(b"".join(movies)).hexdigest() != check_install.MOVIES_BACKEND:
        raise ValueError("Interface movies do not match the backend API preview")
    return files


def desktop(build, temp):
    # Use the existing 16-layout desktop packager and never modify an input ZIP.
    for preset, suffix in (("plugin", ""), ("plugin-se", "-se-1.5.97"), ("plugin", "-masters")):
        name = BASE + suffix + ".zip"
        copyfile(build / preset / "candidates" / name, temp / name)
    bridges = {name: (build / preset / "compat/skee64.dll").read_bytes()
               for name, preset in (("Modern", "plugin"), ("Legacy", "plugin-se"))}
    return read(fomod.desktop_archive(temp, VERSION, bridges))


def xml(node):
    XML.indent(node)
    # Vortex Lite validates the decoded script via a UTF-16 stream. A
    # single-quoted UTF-8 declaration survives conversion and breaks parsing.
    return XML.tostring(node, encoding="utf-8", xml_declaration=False)


def configure(files):
    info = XML.fromstring(files[INFO])
    info.find("Name").text = TITLE
    info.find("Version").text = DISPLAY_VERSION
    files[INFO] = xml(info)

    root = XML.fromstring(files[CONFIG])
    root.find("moduleName").text = TITLE
    steps = root.find("installSteps")
    first = steps.find("installStep")
    first.set("name", "Choose your game build. The interface is included.")
    groups = first.find("optionalFileGroups")
    runtime, extras = groups
    runtime.set("name", "Select one build for your game executable")
    plugins = runtime.find("plugins")
    vr = deepcopy(plugins[0])
    vr.set("name", "Skyrim VR 1.4.15 - Experimental")
    vr.find("files/folder").set("source", "VR")
    plugins.append(vr)
    for option in plugins:
        source = option.find("files/folder").get("source")
        flags = XML.Element("conditionFlags")
        XML.SubElement(flags, "flag", name="ORMPlatform").text = "VR" if source == "VR" else "Desktop"
        option.insert(list(option).index(option.find("typeDescriptor")), flags)
        if source == "VR":
            text = ("Headset testing pending. Use a separate VR profile with SKSEVR 2.0.12 and unmodified "
                    "VR Address Library 0.328.0. Disable skeevr.dll and skee64.dll. Desktop camera controls, "
                    "the 3D preset model, compatibility masters and desktop extras are unavailable.")
        else:
            text = ("Use SKSE 2.0.20 and the Special Edition Address Library. The separate 3D preset model is disabled."
                    if source.startswith("Legacy") else "Use matching SKSE and Address Library versions.")
            if source.endswith("Compat"):
                text += (" Installs the bridge as skee64.dll for DDNG and Poser Hotkeys Plus. Keep the mods' own "
                         "scripts and dependencies. Disable any DDNG override, OpenRaceMenuNative.dll and mods "
                         "that patch original RaceMenu DLL offsets. Such patches can crash Skyrim.")
            else:
                text += " Uses OpenRaceMenuNative.dll. Disable any previous skee64.dll."
        option.find("description").text = text + " Disable original RaceMenu, older backends and standalone OpenRaceMenu UI packages."

    groups.remove(extras)
    second = XML.SubElement(steps, "installStep", name="Optional desktop files")
    XML.SubElement(XML.SubElement(second, "visible"), "flagDependency", flag="ORMPlatform", value="Desktop")
    XML.SubElement(second, "optionalFileGroups", order="Explicit").append(extras)
    extras.find("plugins/plugin[2]/description").text = (
        "Cool blue panels, square swatches and a matching thumbnail palette. Leave unchecked for the "
        "default theme or if you use a different skin.ini. This does not change character textures.")
    files[CONFIG] = xml(root)


def guides(files):
    # Ship the concise installer guide in place of the repository documentation.
    common = "Common/" + DOC
    for page in ("README", "RELEASE_NOTES", "RUNTIME_TESTS", "KNOWN_ISSUES", "IMPLEMENTATION_PROGRESS",
                 "PARITY_MATRIX", "CONFIGURATION", "CHANGELOG", "tools/DDNG"):
        del files[common + page + ".md"]
    files[common + "README.md"] = Path(__file__).with_name("BUNDLED.md").read_bytes()
    vr = common + "VR.md"
    text = files[vr].decode().split("## Reproduction for developers")[0].rstrip()
    files[vr] = (text + "\n").encode()
    guide = "Masters/" + DOC + "Masters/README.md"
    heading, install, details = files[guide].decode().replace("\r\n", "\n").split("\n\n", 2)
    if "OpenRaceMenu 1.0.1 interface" not in install:
        raise ValueError("Review the changed desktop masters guide before packaging")
    install = "These are the optional desktop masters. See the [installation guide](../README.md)."
    files[guide] = "\n\n".join((heading, install, details)).encode()


def assemble(build, assets, temp):
    files = desktop(build, temp)
    vr = read(build / "plugin-vr/candidates" / (BASE + "-vr-1.4.15-experimental.zip"))
    shared = {n.removeprefix("Common/"): b for n, b in files.items() if n.startswith("Common/")}
    if vr.keys() != shared.keys() | fomod.PLUGINS | {VR_LICENSE} or any(vr[n] != b for n, b in shared.items()):
        raise ValueError("Desktop and VR common assets differ or the VR payload is incomplete")
    for name in fomod.PLUGINS:
        if not vr[name] or vr[name] in (files["Modern/" + name], files["Legacy/" + name]):
            raise ValueError("Expected a separate VR build for " + name)
        files["VR/" + name] = vr[name]
    files["VR/" + VR_LICENSE] = vr[VR_LICENSE]
    for name, data in assets.items():
        if name in shared:
            raise ValueError("UI asset conflicts with backend " + name)
        files["Common/" + name] = data
    for target in ("Modern", "Legacy", "VR"):
        dll = files[target + "/SKSE/Plugins/OpenRaceMenu.dll"]
        if not all(key in dll for key in (b"ORM_GetInterface_v1", b"ORM_PaintCatalog", b"CatalogPaints")):
            raise ValueError("Missing the matching API companion for " + target)
        if (b"Verified and installed VR" in dll) != (target == "VR"):
            raise ValueError("Unexpected hook target for " + target)
    configure(files)
    guides(files)
    return files


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, default=Path("build"))
    parser.add_argument("--ui", type=Path, required=True)
    parser.add_argument("--output", type=Path, default=Path("build") / f"release-{DISPLAY_VERSION}-final")
    args = parser.parse_args()
    name = INSTALLER
    path = args.output / name
    if path.exists() or path.with_suffix(".sha256").exists():
        raise FileExistsError("Choose a fresh output directory to preserve previous builds")
    args.output.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=args.output) as staging:
        temp = Path(staging)
        files = assemble(args.build, menu(args.ui), temp)
        candidate = temp / name
        with ZipFile(candidate, "x") as archive:
            for entry, content in sorted(files.items()):
                archive.writestr(ZipInfo(entry), content, compress_type=ZIP_DEFLATED)
        if read(candidate) != files:
            raise ValueError("Unexpected installer content")
        vortex.validate(candidate, combined=True)
        checksum = sha256(candidate.read_bytes()).hexdigest() + "  " + name
        candidate.rename(path)
        path.with_suffix(".sha256").write_text(checksum + "\n", encoding="ascii")
        print(checksum)


if __name__ == "__main__":
    main()
