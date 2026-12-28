"""Build, test and check a versioned local release candidate. Never installs to Skyrim."""
import argparse
import hashlib
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
from xml.etree import ElementTree
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

from fomod import build_installer, installer_name
from native_sdk import build_sdk

ROOT = Path(__file__).resolve().parents[1]


def run(*command):
    subprocess.run(command, cwd=ROOT, check=True)


def build_ddng_tool(target):
    # Package the generator only. Never distribute somebody's mod scripts.
    files = {'LICENSE': ROOT / 'LICENSE', 'README.md': ROOT / 'tools/DDNG.md',
             'ddng_patch.py': ROOT / 'tools/ddng_patch.py', 'papyrus.py': ROOT / 'tools/papyrus.py'}
    with ZipFile(target, 'w') as archive:
        for name, path in files.items():
            archive.writestr(ZipInfo(name), path.read_bytes(), compress_type=ZIP_DEFLATED)
    with ZipFile(target) as archive:
        if set(archive.namelist()) != set(files) or any(
                archive.read(name) != path.read_bytes() for name, path in files.items()):
            raise RuntimeError('DDNG tool failed verification')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--jobs", default=3, type=int)
    parser.add_argument("--debug", action="store_true", help="Also require the two configured Debug presets")
    parser.add_argument("--se", action="store_true", help="Also build and test 1.5.97 and package a combined FOMOD")
    parser.add_argument("--reference", type=Path, help="Check API and configuration tables against a local skee64 source tree")
    args = parser.parse_args()
    project = (ROOT / "CMakeLists.txt").read_text()
    version = re.search(r"project\(OpenRaceMenuBackend VERSION ([0-9.]+)", project)[1]
    name = "OpenRaceMenuBackend-" + version
    build = ROOT / "build" / "plugin"
    candidates = build / "candidates"
    filenames = [name + suffix for suffix in (".zip", "-masters.zip", "-source.zip", "-tests.md", ".sha256")]
    if args.se:
        se_zip = name + "-se-1.5.97.zip"
        filenames[:0] = [installer_name(version), se_zip, name + "-sdk.zip", name + "-ddng-tool.zip"]
    if any((build / filename).exists() for filename in filenames):
        parser.error("A verified candidate already exists. Preserve it and select the next version.")
    if not 1 <= args.jobs <= 64:
        parser.error("Choose 1 to 64 build jobs.")
    notes = []
    if args.reference:
        reference = str(args.reference.resolve())
        run(sys.executable, "-B", "tools/api_inventory.py", reference)
        run(sys.executable, "-B", "tools/check_configuration.py", "--reference", reference)
        notes.append("API inventory and configuration tables matched the local reference checkout. "
                     "These checks cover declarations, registrations and settings.\n\n")
    presets = ["core", "plugin"]
    if args.se:
        presets.append("plugin-se")
    if args.debug:
        presets += ["core-debug", "plugin-debug"]
    for preset in presets:
        run("cmake", "--build", "--preset", preset, "--parallel", str(args.jobs))
        with tempfile.TemporaryDirectory(dir=build) as temp:
            junit = Path(temp) / "result.xml"
            run("ctest", "--preset", preset, "--output-on-failure", "--output-junit", str(junit))
            results = ElementTree.parse(junit).findall(".//testcase")
            if not results or any(t.get("status") != "run" or t.find("failure") is not None
                                  or t.find("skipped") is not None or t.find("error") is not None for t in results):
                raise RuntimeError(f"Missing, skipped or failed tests for {preset}")
            kind = "Debug" if preset.endswith("-debug") else "Release"
            notes.append(f"## {preset.removesuffix('-debug')} {kind}\n\n{len(results)} passed. No failures or skipped tests.\n\n")
            notes += [f"- {t.get('name')} passed in {t.get('time')} s\n" for t in results]
            notes.append("\n")
    for target in ("package", "source_zip"):
        run("cmake", "--build", "--preset", "plugin", "--target", target, "--parallel", str(args.jobs))
    run(sys.executable, "-B", "tools/check_package.py", "--candidates")
    if args.se:
        se_build = build.with_name("plugin-se")
        run("cmake", "--build", "--preset", "plugin-se", "--target", "package", "--parallel", str(args.jobs))
        shutil.copyfile(se_build / "candidates" / se_zip, candidates / se_zip)
        run(sys.executable, "-B", "tools/check_package.py", "--candidates", "--se-build", str(se_build))
        build_installer(candidates, version)
        build_sdk(candidates, version)
        build_ddng_tool(candidates / (name + "-ddng-tool.zip"))
        notes.append("## Native client SDK\n\nThe SE example compiled and passed the SKSE loader checks. "
                     "A separate C++ client exercised the production export with simulated game objects.\n\n")
        notes.append("## Combined FOMOD\n\nBoth runtime selections with and without optional masters "
                     "matched the standalone packages byte for byte.\n\n")
    report = candidates / (name + "-tests.md")
    report.write_text(f"# OpenRaceMenuBackend {version} offline tests\n\n" + "".join(notes) +
                      "All ZIPs passed the package checks. "
                      "See RUNTIME_TESTS.md for separate in-game evidence and pending validation.\n",
                      encoding="utf-8")
    manifest = candidates / (name + ".sha256")
    with manifest.open("w", encoding="ascii", newline="\n") as output:
        for filename in filenames[:-1]:
            path = candidates / filename
            output.write(f"{hashlib.sha256(path.read_bytes()).hexdigest()}  {path.name}\n")
    # Rebuilding the project must never rewrite an already verified package.
    # Copy to independent files, committing the manifest last.
    for filename in filenames:
        with (build / filename).open("xb") as output:
            output.write((candidates / filename).read_bytes())
    for row in manifest.read_text(encoding="ascii").splitlines():
        expected, filename = row.split("  ", 1)
        if hashlib.sha256((build / filename).read_bytes()).hexdigest() != expected:
            raise RuntimeError("Checksum mismatch for " + filename)
    print(manifest.read_text(encoding="ascii"))


if __name__ == "__main__":
    main()
