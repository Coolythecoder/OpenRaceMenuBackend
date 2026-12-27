"""Build, test and check a versioned local release candidate. Never installs to Skyrim."""
import argparse
import hashlib
from pathlib import Path
import re
import subprocess
import sys
import tempfile
from xml.etree import ElementTree

ROOT = Path(__file__).resolve().parents[1]


def run(*command):
    subprocess.run(command, cwd=ROOT, check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--jobs", default=3, type=int)
    parser.add_argument("--debug", action="store_true", help="Also require the two configured Debug presets")
    parser.add_argument("--reference", type=Path, help="Check API and configuration tables against a local skee64 source tree")
    args = parser.parse_args()
    project = (ROOT / "CMakeLists.txt").read_text()
    version = re.search(r"project\(OpenRaceMenuBackend VERSION ([0-9.]+)", project)[1]
    name = "OpenRaceMenuBackend-" + version
    build = ROOT / "build" / "plugin"
    candidates = build / "candidates"
    suffixes = (".zip", "-masters.zip", "-source.zip", "-tests.md", ".sha256")
    if any((build / (name + suffix)).exists() for suffix in suffixes):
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
            notes.append(f"## {preset.split('-')[0]} {kind}\n\n{len(results)} passed. No failures or skipped tests.\n\n")
            notes += [f"- {t.get('name')} passed in {t.get('time')} s\n" for t in results]
            notes.append("\n")
    for target in ("package", "source_zip"):
        run("cmake", "--build", "--preset", "plugin", "--target", target, "--parallel", str(args.jobs))
    run(sys.executable, "-B", "tools/check_package.py", "--candidates")
    report = candidates / (name + "-tests.md")
    report.write_text(f"# OpenRaceMenuBackend {version} offline tests\n\n" + "".join(notes) +
                      "All three ZIPs passed the package checks. "
                      "See RUNTIME_TESTS.md for separate in-game evidence and pending validation.\n",
                      encoding="utf-8")
    manifest = candidates / (name + ".sha256")
    with manifest.open("w", encoding="ascii", newline="\n") as output:
        for suffix in suffixes[:-1]:
            path = candidates / (name + suffix)
            output.write(f"{hashlib.sha256(path.read_bytes()).hexdigest()}  {path.name}\n")
    # Rebuilding the project must never rewrite an already verified package.
    # Copy to independent files, committing the manifest last.
    for suffix in suffixes:
        filename = name + suffix
        with (build / filename).open("xb") as output:
            output.write((candidates / filename).read_bytes())
    for row in manifest.read_text(encoding="ascii").splitlines():
        expected, filename = row.split("  ", 1)
        if hashlib.sha256((build / filename).read_bytes()).hexdigest() != expected:
            raise RuntimeError("Checksum mismatch for " + filename)
    print(manifest.read_text(encoding="ascii"))


if __name__ == "__main__":
    main()
