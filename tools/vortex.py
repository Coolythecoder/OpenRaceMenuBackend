# SPDX-License-Identifier: GPL-3.0-or-later
"""Check every installer choice with Vortex's native FOMOD parser, without deploying anything."""
import argparse
from base64 import b64encode
from hashlib import sha256, sha512
from io import BytesIO
import json
import os
from pathlib import Path
import subprocess
import tarfile
from tempfile import TemporaryDirectory
from urllib.request import urlopen
from zipfile import ZipFile

VERSION = "0.13.3"
CACHE = Path(__file__).resolve().parents[1] / "build" / "vortex-parser" / VERSION
BINDING = "modinstaller.napi.node"
LIBRARY = "ModInstaller.Native.dll"
INTEGRITY = "Xb05QlkzIy2Ge1Y8N4SheTeOWAKNtsCYZBJO9BUKG7BA3pjwzzmTXjr3Ikn2Fr7UsX5uLMYMa4JhSbgkszUZUA=="
HASHES = {
    BINDING: "1e058f3043d030d53ed1e4f58ead56653bc27730f48369aadfe6150f7aab3527",
    LIBRARY: "ed3016119a7b0510ac9fddd58e15a8c8d6573c50cc30e7df0ed3c8014b42ef55",
}
DESKTOP = ("Modern", "Legacy", "ModernCompat", "LegacyCompat")


def prepare():
    """Explicit opt-in for a build host without Vortex. Never run package install scripts."""
    url = f"https://registry.npmjs.org/@nexusmods/fomod-installer-native/-/fomod-installer-native-{VERSION}.tgz"
    with urlopen(url, timeout=60) as response:
        data = response.read(16 * 1024 * 1024)
    if b64encode(sha512(data).digest()).decode() != INTEGRITY:
        raise RuntimeError("Unexpected Vortex installer package digest")
    CACHE.mkdir(exist_ok=True, parents=True)
    with tarfile.open(fileobj=BytesIO(data), mode="r:gz") as package:
        for name, digest in HASHES.items():
            raw = package.extractfile("package/prebuilds/win32-x64/" + name).read()
            if sha256(raw).hexdigest() != digest:
                raise RuntimeError("Unexpected Vortex parser binary " + name)
            path = CACHE / name
            if not path.exists():
                with path.open("xb") as stream:
                    stream.write(raw)
            elif path.read_bytes() != raw:
                raise RuntimeError("Unexpected existing file " + str(path))
    print(f"Prepared @nexusmods/fomod-installer-native {VERSION} for Windows x64.")


def binding():
    explicit = os.getenv("ORM_VORTEX_NATIVE")
    if explicit:
        path = Path(explicit)
        if not path.is_absolute() or not path.is_file() or not path.with_name(LIBRARY).is_file():
            raise RuntimeError("Set ORM_VORTEX_NATIVE to the absolute path of Vortex's modinstaller.node beside " + LIBRARY)
        return path
    for name, digest in HASHES.items():
        path = CACHE / name
        if not path.is_file() or sha256(path.read_bytes()).hexdigest() != digest:
            raise RuntimeError("Vortex parser unavailable. Set ORM_VORTEX_NATIVE or run python -B tools/vortex.py --prepare")
    return CACHE / BINDING


def check_plan(plan, files, roots):
    if plan.get("message") != "Installation successful":
        raise ValueError(f"Vortex rejected the installer: {plan.get('message')}")
    expected = {(n, n.split("/", 1)[1]) for n in files if n.split("/", 1)[0] in roots}
    actual = []
    for item in plan["instructions"]:
        if item["type"] == "enableallplugins":
            continue
        if item["type"] != "copy":
            raise ValueError("Unexpected Vortex instruction " + item["type"])
        actual.append((item["source"].replace("\\", "/"), item["destination"].replace("\\", "/")))
    if len({dst.casefold() for _, dst in actual}) != len(actual) or set(actual) != expected:
        raise ValueError(f"Incorrect or duplicate Vortex copies for {sorted(roots)}: {sorted(set(actual) ^ expected)[:4]}")


def validate(path, *, combined):
    from fomod import payload

    native = binding()
    reserved = getattr(os.path, 'isreserved', lambda name: Path(name).is_reserved())
    variants = DESKTOP + (("VR",) if combined else ())
    folders = set(variants) | {"Common", "Masters", "Frost", "fomod"}
    shape = "combined" if combined else "desktop"
    count = 0
    with ZipFile(path) as archive, TemporaryDirectory(prefix="orm-fomod-") as stage:
        files = payload(archive)
        if {n.partition("/")[0] for n in files} != folders or not {"fomod/ModuleConfig.xml", "fomod/info.xml"} <= files.keys():
            raise ValueError("Unexpected installer layout")
        for n, data in files.items():
            if "/" not in n or any(s.rstrip(" .") != s or reserved(s) for s in n.split("/")):
                raise ValueError("Unexpected installer path " + n)
            target = Path(stage) / n
            target.parent.mkdir(parents=True, exist_ok=True)
            with target.open("xb") as stream:
                stream.write(data)
        for mode, runtime in enumerate(variants):
            for flags in range(1 if runtime == "VR" else 4):
                roots = {"Common", runtime}
                if flags & 1:
                    roots.add("Masters")
                if flags & 2:
                    roots.add("Frost")
                result = subprocess.run(["node", str(Path(__file__).with_name("vortex_plan.cjs")),
                                         str(native), stage, str(mode), str(flags), shape],
                                        capture_output=True, timeout=20)
                if result.returncode:
                    message = result.stderr.decode("utf-8", "replace")[:1500]
                    raise RuntimeError(f"Vortex parser failed for {runtime} options {flags}: {message}")
                check_plan(json.loads(result.stdout), files, roots)
                count += 1
    print(f"Vortex native parser passed all {count} {shape} installation plans for {path.name}.")
    return count


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--prepare", action="store_true", help="Download and verify the pinned native parser")
    parser.add_argument("--desktop", action="store_true", help="Check the desktop-only 16-plan layout")
    parser.add_argument("archive", nargs="?", type=Path)
    args = parser.parse_args()
    if not args.prepare and args.archive is None:
        parser.error("Provide the installer ZIP or --prepare")
    if args.prepare:
        prepare()
    if args.archive is not None:
        validate(args.archive, combined=not args.desktop)
