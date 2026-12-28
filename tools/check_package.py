"""Verify the mod and corresponding source ZIPs against a local build and frontend."""
import argparse
import json
from collections import Counter
from pathlib import Path
import re
import struct
import subprocess
import zipfile
from check_scaleform import contract


def arity(code):
    """Count outer array arguments, skipping nested objects, calls and strings."""
    depth = count = 0
    quote = None
    escaped = False
    for c in code:
        if escaped:
            escaped = False
        elif quote:
            if c == quote:
                quote = None
            elif c == "\\":
                escaped = True
        elif c in "'\"":
            quote = c
        elif c in "[({":
            depth += 1
        elif c == "]" and depth == 0:
            return count
        elif c in "])}":
            depth -= 1
        elif not depth and c == ",":
            count += 1
        if not c.isspace() and count == 0:
            count = 1
    raise ValueError("Unterminated argument list")


def movie_contract(source, dll, frontend):
    actionscript = "\n".join(f.read_text(encoding="utf-8") for f in frontend.rglob("*.as"))
    calls = {}
    for m in re.finditer(r'(?:nativeCall|dye)\("(\w+)"\s*,\s*\[', actionscript):
        calls.setdefault(m[1], set()).add(arity(actionscript[m.end():]))
    for verb, size in [("Begin", 2), ("Do", 2), ("End", 0)]:
        for gesture in ["Paint", "Rotate", "Pan"]:
            assert f'"{gesture}"' in actionscript
            calls.setdefault(f"{verb}{gesture}Mesh", set()).add(size)
    # These direct history controls are part of the original Scaleform API.
    # The OpenRaceMenu frontend currently seeks by absolute index instead.
    direct = len(calls)
    calls.update({"UndoAction": {0}, "RedoAction": {0}})
    signatures = contract(source.read("include/orm/MovieContract.h").decode())
    bound = {}
    for name in source.namelist():
        if name.startswith("src/plugin/") and name.endswith(".cpp"):
            body = source.read(name).decode()
            for key, size in re.findall(r'\{"(\w+)",\s*(\d+),\s*', body):
                if key in calls:
                    assert key not in bound, key
                    signature = signatures[key][0]
                    assert int(size) == len(signature), (key, size, signature)
                    assert calls[key] <= {len(signature), len(signature.rstrip("?"))}, (key, signature, calls[key])
                    assert (key + "\0").encode() in dll, key
                    bound[key] = int(size)
    assert direct >= 45 and len(bound) >= 47 and calls.keys() == bound.keys(), sorted(set(calls) - set(bound))
    print("Verified", direct, "frontend bindings and", len(bound), "total Scaleform bindings.")


def version_info(dll, *, legacy=None, filename_bridge=False):
    pe = struct.unpack_from("<I", dll, 0x3c)[0]
    assert dll[pe:pe+4] == b"PE\0\0"
    machine, nsec = struct.unpack_from("<HH", dll, pe+4)
    assert machine == 0x8664
    size = struct.unpack_from("<H", dll, pe+20)[0]
    table = pe+24+size

    def offset(rva):
        for i in range(nsec):
            _, va, length, raw = struct.unpack_from("<IIII", dll, table+40*i+8)
            if va <= rva < va+length:
                return rva-va+raw
        raise ValueError(rva)

    expo = offset(struct.unpack_from("<I", dll, pe+24+112)[0])
    count, func, names, ords = struct.unpack_from("<IIII", dll, expo+24)
    exports = {}
    for i in range(count):
        pos = offset(struct.unpack_from("<I", dll, offset(names)+i*4)[0])
        ordinal = struct.unpack_from("<H", dll, offset(ords)+i*2)[0]
        exports[dll[pos:dll.index(b"\0", pos)]] = offset(struct.unpack_from("<I", dll, offset(func)+ordinal*4)[0])
    start = exports[b"SKSEPlugin_Version"]
    assert b"SKSEPlugin_Load" in exports
    if legacy is not None:
        identity = dll[start+8:start+264].split(b"\0", 1)[0]
        assert (b"ORM_GetInterface_v1" in exports) == (identity == b"OpenRaceMenuBackend")
        assert (b"ORM_BridgeReady_v1" in exports) == (identity == b"OpenRaceMenuBackend")
        assert (b"ORM_FilenameBridge_v1" in exports) == filename_bridge
        if filename_bridge:
            record = struct.unpack_from("<IIB", dll, exports[b"ORM_FilenameBridge_v1"])
            assert identity == b"skee" and record == (
                struct.unpack_from("<I", dll, start+4)[0], 1597 if legacy else 16640, 0)
        assert (b"SKSEPlugin_Query" in exports) == legacy
        versions = struct.unpack_from("<16I", dll, start+0x30C)
        assert versions == ((0x01050610 if legacy else 0),) + (0,) * 15
    return (struct.unpack_from("<II", dll, start), dll[start+8:start+264].split(b"\0", 1)[0],
            struct.unpack_from("<II", dll, start+0x304))


def metadata(dll, version, name, legacy, *, filename_bridge=False):
    info, identity, flags = version_info(dll, legacy=legacy, filename_bridge=filename_bridge)
    major, minor, patch = map(int, version.split("."))
    assert info == (1, major << 24 | minor << 16 | patch << 4)
    assert identity == name.encode()
    assert flags == ((0, 0) if legacy else (2, 5))
    print("Verified x64 plugin", name, version, "for", "1.5.97" if legacy else "AE")


def main():
    if not __debug__:
        raise RuntimeError("Run without -O for verification")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, default=Path("build/plugin"))
    parser.add_argument("--se-build", type=Path, help="Check the 1.5.97 ZIP against this build and the shared source and masters")
    parser.add_argument("--candidates", action="store_true", help="Verify unpublished build output")
    parser.add_argument("--frontend", type=Path)
    args = parser.parse_args()
    p = args.build
    version = re.search(r"project\(OpenRaceMenuBackend VERSION ([0-9.]+)", Path("CMakeLists.txt").read_text())[1]
    assert json.loads(Path("vcpkg.json").read_text())["version-semver"] == version
    archives = p / "candidates" if args.candidates else p
    legacy = args.se_build is not None
    suffix = "-se-1.5.97" if legacy else ""
    mod = archives / f"OpenRaceMenuBackend-{version}{suffix}.zip"
    frontend = args.frontend or p/"_deps"/"openrm_frontend-src"
    if legacy:
        p = args.se_build
    src = archives / f"OpenRaceMenuBackend-{version}-source.zip"
    from check_configuration import check as check_configuration
    check_configuration()
    from masters import archive as build_masters
    masters = archives / f"OpenRaceMenuBackend-{version}-masters.zip"
    assert masters.read_bytes() == build_masters()
    with zipfile.ZipFile(masters) as add_on:
        assert add_on.testzip() is None
        assert {"RaceMenu.esp", "RaceMenuPlugin.esp", "SEQ/RaceMenu.seq", "SEQ/RaceMenuPlugin.seq"} <= set(add_on.namelist())
    with zipfile.ZipFile(mod) as package, zipfile.ZipFile(src) as source:
        for archive in [package, source]:
            assert archive.testzip() is None
            assert all(c == 1 for c in Counter(archive.namelist()).values())
        plugins = {"OpenRaceMenuBackend.dll": p, "OpenRaceMenuNative.dll": p, "OpenRaceMenu.dll": p/"frontend"}
        expected = {"SKSE/Plugins/" + leaf for leaf in plugins}
        assert not any(n.lower().endswith((".esp", ".bsa", ".seq", ".swf")) or
                       n.lower().startswith("interface/") for n in package.namelist())
        assert {n for n in package.namelist() if n.lower().endswith(".dll")} == expected
        for leaf, folder in plugins.items():
            assert package.read("SKSE/Plugins/"+leaf) == (folder/leaf).read_bytes()
        from sculpt_display import display
        assert package.read("Textures/Interface/OpenRaceMenuBackend/ORMBackendSculpt.dds") == display()
        assert package.read("Textures/Interface/OpenRaceMenuBackend/ORMEmptyOverlay.dds") == display(4)
        assert package.read("SKSE/Plugins/OpenRaceMenuBackend.ini") == source.read("config/OpenRaceMenuBackend.ini")
        scripts = list(Path("scripts").glob("*.psc"))
        assert {n for n in package.namelist() if n.lower().endswith(".pex")} == {"Scripts/"+s.stem+".pex" for s in scripts}
        for script in scripts:
            name = script.stem+".pex"
            assert package.read("Scripts/"+name) == (p/"scripts"/name).read_bytes()
            assert package.read("Source/Scripts/"+script.name) == script.read_bytes()
        assert "docs/OpenRaceMenuBackend/tinyxml2/LICENSE.txt" in package.namelist()
        files = {n for n in source.namelist() if not n.endswith("/")}
        assert all(source.read(n) == Path(n).read_bytes() for n in files)
        assert not any("__pycache__" in n or n.lower().endswith((".pyc", ".dll", ".pex", ".zip")) for n in files)
        for doc in ("README.md", "LICENSE", "THIRD_PARTY_NOTICES.md", "PARITY_MATRIX.md",
                    "IMPLEMENTATION_PROGRESS.md", "KNOWN_ISSUES.md", "RUNTIME_TESTS.md", "CONFIGURATION.md", "CHANGELOG.md",
                    "RELEASE_NOTES.md", "tools/DDNG.md"):
            assert package.read("docs/OpenRaceMenuBackend/"+doc) == source.read(doc)
        assert version.encode() in source.read("CHANGELOG.md") and version.encode() in source.read("README.md")
        assert source.read("RELEASE_NOTES.md").splitlines()[0] == f"# OpenRaceMenuBackend {version}".encode()
        alternate = (p/"compat/skee64.dll").read_bytes()
        for leaf, image in [("compat/skee64.dll", alternate)] + [
                (name, package.read("SKSE/Plugins/" + name)) for name in plugins]:
            # A CodeView reference can carry the absolute path to the build machine's PDB.
            for path in re.findall(rb"RSDS.{20}([^\x00]+)\x00", image, flags=re.S):
                assert b"/" not in path and b"\\" not in path, (leaf, path)
        if Path(".git").exists():
            tracked = subprocess.check_output(["git", "ls-files", "--cached", "--others", "--exclude-standard"], text=True)
            assert files == set(tracked.splitlines()), files ^ set(tracked.splitlines())
        print("Verified main, masters and source archives,", len(files), "source files,", len(plugins), "plugins and", len(scripts), "scripts.")
        dll = package.read("SKSE/Plugins/OpenRaceMenuBackend.dll")
        metadata(dll, version, "OpenRaceMenuBackend", legacy)
        metadata(package.read("SKSE/Plugins/OpenRaceMenuNative.dll"), version, "skee", legacy)
        metadata(alternate, version, "skee", legacy, filename_bridge=True)
        metadata(package.read("SKSE/Plugins/OpenRaceMenu.dll"), "1.0.1", "OpenRaceMenu", legacy)
        movie_contract(source, dll, frontend/"source/actionscript/OpenRaceMenu/openracemenu")


if __name__ == "__main__":
    main()
