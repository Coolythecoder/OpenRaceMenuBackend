"""Assemble the verified Data archives and alternate bridges into one installer."""
from io import BytesIO
from itertools import product
from pathlib import Path
from tempfile import TemporaryDirectory
from xml.etree import ElementTree as XML
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

import vortex


BRIDGE = "SKSE/Plugins/OpenRaceMenuNative.dll"
FILENAME_BRIDGE = "SKSE/Plugins/skee64.dll"
PLUGINS = {BRIDGE, "SKSE/Plugins/OpenRaceMenu.dll", "SKSE/Plugins/OpenRaceMenuBackend.dll"}
THEME = "Interface/openrm/skin.ini"
THEME_SOURCE = Path(__file__).resolve().parents[1] / "config/skin.ini"


def installer_name(version):
    return f"OpenRaceMenuBackend-{version.removesuffix('.0')}-fomod.zip"


def payload(archive):
    files = {}
    seen = set()
    for entry in archive.infolist():
        if entry.is_dir():
            continue
        name = entry.filename
        if (name.casefold() in seen or "\\" in name or ":" in name or
                any(p in ("", ".", "..") for p in name.split("/")) or
                name.lower().endswith((".zip", ".7z", ".rar"))):
            raise ValueError(f"Unexpected archive entry {name}")
        seen.add(name.casefold())
        files[name] = archive.read(entry)
    return files


def verify(path, version, modern, legacy, masters, compatibility):
    """Resolve each choice from the packaged XML and compare the resulting Data trees."""
    with ZipFile(path) as archive:
        files = payload(archive)
    info = XML.fromstring(files.pop("fomod/info.xml"))
    config = XML.fromstring(files.pop("fomod/ModuleConfig.xml"))
    assert info.find("Version").get("MachineVersion") == version
    runtime, optional = config.findall("./installSteps/installStep/optionalFileGroups/group")
    assert runtime.get("type") == "SelectExactlyOne" and optional.get("type") == "SelectAny"
    choices = runtime.findall("./plugins/plugin")
    sources = ("Modern", "Legacy", "ModernCompat", "LegacyCompat")
    assert len(choices) == len(sources)
    extra, theme = optional.findall("./plugins/plugin")
    assert all(p.find("typeDescriptor/type").get("name") == "Optional" for p in (*choices, extra, theme))
    assert not config.findall(".//file") and len(config.findall(".//folder")) == len(choices) + 3
    assert config.find("requiredInstallFiles/folder").get("source") == "Common"
    assert extra.find("files/folder").get("source") == "Masters"
    assert theme.find("files/folder").get("source") == "Frost"
    assert THEME not in modern and THEME not in masters
    used = set()
    for choice, source in zip(choices, sources):
        assert choice.find("files/folder").get("source") == source
        target = source.removesuffix("Compat")
        assert ("1.6.640" if target == "Modern" else "1.5.97") in choice.get("name")
        reference = (modern if target == "Modern" else legacy).copy()
        if source != target:
            assert "Filename compatibility" in choice.get("name")
            del reference[BRIDGE]
            reference[FILENAME_BRIDGE] = compatibility[target]
        else:
            assert "Standard" in choice.get("name")
        for enable, frost in product((False, True), repeat=2):
            folders = config.findall("requiredInstallFiles/folder") + choice.findall("files/folder")
            if enable:
                folders += extra.findall("files/folder")
            if frost:
                folders += theme.findall("files/folder")
            data = {}
            for folder in folders:
                assert folder.get("destination") == ""
                prefix = folder.attrib["source"] + "/"
                for name, content in files.items():
                    if name.startswith(prefix):
                        used.add(name)
                        destination = name[len(prefix):]
                        assert destination not in data, destination
                        data[destination] = content
            expected = reference | masters if enable else reference
            if frost:
                expected = expected | {THEME: THEME_SOURCE.read_bytes()}
            assert data == expected, (choice.get("name"), enable, frost)
            print(f"Verified {choice.get('name')}, masters {enable}, Frost {frost}, {len(data)} matching files")
    assert used == files.keys(), "Unreferenced installer files"


def desktop_archive(directory, version, compatibility):
    """Return an in-memory intermediate for the desktop and combined packagers."""
    if not __debug__:
        raise RuntimeError("Run without -O for package verification")
    base = "OpenRaceMenuBackend-" + version
    with ZipFile(directory / (base + ".zip")) as archive:
        modern = payload(archive)
    with ZipFile(directory / (base + "-se-1.5.97.zip")) as archive:
        legacy = payload(archive)
    with ZipFile(directory / (base + "-masters.zip")) as archive:
        masters = payload(archive)
    if modern.keys() != legacy.keys() or {n for n in modern if modern[n] != legacy[n]} != PLUGINS:
        raise ValueError("The two runtime packages must differ only in the three SKSE plugins")
    if ({n for n in modern if n.lower().endswith(".dll")} != PLUGINS or
            any(not package[n] for package in (modern, legacy) for n in PLUGINS)):
        raise ValueError("Unexpected standard SKSE plugin set")
    if (not isinstance(compatibility, dict) or compatibility.keys() != {"Modern", "Legacy"} or
            any(not isinstance(b, bytes) or not b for b in compatibility.values()) or
            compatibility["Modern"] == compatibility["Legacy"] or
            any(b == package[n] for b in compatibility.values() for package in (modern, legacy) for n in PLUGINS)):
        raise ValueError("Expected two distinct, dedicated filename compatibility bridges")
    required = {"RaceMenu.esp", "RaceMenuPlugin.esp", "SEQ/RaceMenu.seq", "SEQ/RaceMenuPlugin.seq"}
    if {n for n in masters if not n.startswith("docs/")} != required or any(
            n.lower().endswith(".dll") for n in masters):
        raise ValueError("Unexpected optional masters payload")
    if set(map(str.casefold, masters)) & set(map(str.casefold, modern)):
        raise ValueError("Optional masters would overwrite a required file")
    info = f"""<fomod>
  <Name>OpenRaceMenuBackend</Name>
  <Author>Coolythecoder</Author>
  <Version MachineVersion="{version}">{version.removesuffix('.0')}</Version>
  <Website>https://www.nexusmods.com/skyrimspecialedition/mods/205760</Website>
</fomod>
"""
    config = Path(__file__).with_name("ModuleConfig.xml").read_text(encoding="utf-8")
    files = {"fomod/info.xml": info.encode(), "fomod/ModuleConfig.xml": config.encode()}
    for name, content in modern.items():
        if name in PLUGINS:
            for target, package in (("Modern", modern), ("Legacy", legacy)):
                files[target + "/" + name] = package[name]
                if name == BRIDGE:
                    files[target + "Compat/" + FILENAME_BRIDGE] = compatibility[target]
                else:
                    files[target + "Compat/" + name] = package[name]
        else:
            files["Common/" + name] = content
    files.update({"Masters/" + name: data for name, data in masters.items()})
    files["Frost/" + THEME] = THEME_SOURCE.read_bytes()
    buffer = BytesIO()
    with ZipFile(buffer, "w") as archive:
        for name in sorted(files):
            archive.writestr(ZipInfo(name), files[name], compress_type=ZIP_DEFLATED)
    verify(buffer, version, modern, legacy, masters, compatibility)
    buffer.seek(0)
    return buffer


def build_installer(directory, version, compatibility):
    contents = desktop_archive(directory, version, compatibility)
    with TemporaryDirectory(dir=directory) as temp:
        candidate = Path(temp) / installer_name(version)
        candidate.write_bytes(contents.getbuffer())
        vortex.validate(candidate, combined=False)
        candidate.replace(directory / candidate.name)
