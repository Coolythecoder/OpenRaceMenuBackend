"""Assemble one mod-manager installer from the three verified Data archives."""
from pathlib import Path
from xml.etree import ElementTree as XML
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo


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


def verify(path, version, modern, legacy, masters):
    """Resolve each choice from the packaged XML and compare the resulting Data trees."""
    with ZipFile(path) as archive:
        files = payload(archive)
    info = XML.fromstring(files.pop("fomod/info.xml"))
    config = XML.fromstring(files.pop("fomod/ModuleConfig.xml"))
    assert info.find("Version").get("MachineVersion") == version
    runtime, optional = config.findall("./installSteps/installStep/optionalFileGroups/group")
    assert runtime.get("type") == "SelectExactlyOne" and optional.get("type") == "SelectAny"
    newer, older = runtime.findall("./plugins/plugin")
    assert "1.6.640" in newer.get("name") and "1.5.97" in older.get("name")
    extra, = optional.findall("./plugins/plugin")
    assert all(p.find("typeDescriptor/type").get("name") == "Optional" for p in (newer, older, extra))
    assert not config.findall(".//file") and len(config.findall(".//folder")) == 4
    used = set()
    for choice, reference in ((newer, modern), (older, legacy)):
        for enable in (False, True):
            folders = config.findall("requiredInstallFiles/folder") + choice.findall("files/folder")
            if enable:
                folders += extra.findall("files/folder")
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
            assert data == expected, (choice.get("name"), enable)
            print(f"Verified {choice.get('name')}, masters {enable}, {len(data)} matching files")
    assert used == files.keys(), "Unreferenced installer files"


def build_installer(directory, version):
    if not __debug__:
        raise RuntimeError("Run without -O for package verification")
    base = "OpenRaceMenuBackend-" + version
    with ZipFile(directory / (base + ".zip")) as archive:
        modern = payload(archive)
    with ZipFile(directory / (base + "-se-1.5.97.zip")) as archive:
        legacy = payload(archive)
    with ZipFile(directory / (base + "-masters.zip")) as archive:
        masters = payload(archive)
    dlls = {f"SKSE/Plugins/{name}.dll" for name in
            ("OpenRaceMenu", "OpenRaceMenuBackend", "OpenRaceMenuNative")}
    if modern.keys() != legacy.keys() or {n for n in modern if modern[n] != legacy[n]} != dlls:
        raise ValueError("The two runtime packages must differ only in the three SKSE plugins")
    if masters.keys() & modern.keys():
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
        if name in dlls:
            files["Modern/" + name] = content
            files["Legacy/" + name] = legacy[name]
        else:
            files["Common/" + name] = content
    files.update({"Masters/" + name: data for name, data in masters.items()})
    path = directory / installer_name(version)
    with ZipFile(path, "w") as archive:
        for name in sorted(files):
            archive.writestr(ZipInfo(name), files[name], compress_type=ZIP_DEFLATED)
    verify(path, version, modern, legacy, masters)
