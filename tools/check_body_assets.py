#!/usr/bin/env python3
"""Check local BODYTRI assets through the compiled OpenBodyMorph deformer.

Reads NIF/TRI files; writes only the requested report. Does not deploy assets or
start Skyrim. Passing establishes offline deformation, not GPU/physics support.
"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile

from inspect_body_meshes import FormatError, Reader, header, inspect, skin_partition


def coverage(checker, tri, shapes):
    if not shapes:
        raise FormatError("No NIF shapes")
    names = [row["shape"] for row in shapes]
    result = subprocess.run([str(checker), "--coverage", str(tri), *names],
                            capture_output=True, text=True, timeout=120)
    marks = result.stdout.strip()
    if result.returncode or len(marks) != len(shapes) or not set(marks) <= {"T", "-"} or "T" not in marks:
        raise FormatError(result.stderr.strip() or "Invalid shape coverage result")
    return marks


def classify(checker, tri, shapes):
    for mark, row in zip(coverage(checker, tri, shapes), shapes):
        row["tri_target"] = mark == "T"
    return all(row["passed"] if row["tri_target"] else
               row["result"] == "FAIL: No unambiguous TRI shape match" for row in shapes)


def mesh_path(name, data, overlay):
    name = name.replace("\\", "/")
    if not name or name.startswith("/") or ":" in name or any(ord(ch) < 32 for ch in name):
        raise FormatError("Invalid BODYTRI path")
    relative = Path(name)
    if not relative.parts or relative.is_absolute() or relative.drive or ".." in relative.parts:
        raise FormatError("Invalid BODYTRI path")
    if relative.parts[0].lower() == "data":
        relative = Path(*relative.parts[1:])
    if relative.suffix.lower() != ".tri":
        raise FormatError("Missing TRI filename")
    if relative.parts[0].lower() != "meshes":
        relative = Path("meshes") / relative
    return overlay / relative if overlay and (overlay / relative).is_file() else data / relative


def bindings(checker, blocks, metadata, data, overlay, view):
    """Walk actual extra-data references, ignoring unreferenced blocks."""
    extras = {e["block"]: e["value"] for e in metadata["string_extra_data"] if e["name"] == "BODYTRI"}
    indexes, resources, rows = {}, [], []
    if len(metadata["roots"]) != 1:
        raise FormatError("Expected a single attachment root")
    stack = [(metadata["roots"][0], -1)]
    while stack:
        index, parent = stack.pop()
        if index >= len(blocks) or index in indexes or len(indexes) >= 8192:
            raise FormatError("Invalid or shared attachment child")
        kind, content = blocks[index]
        if kind not in ("NiNode", "BSFadeNode", "BSTriShape"):
            raise FormatError("Unsupported attachment node " + kind)
        position = len(rows)
        indexes[index] = position
        reader = Reader(content)
        reader.u32()
        extra = [reader.u32() for _ in range(reader.count(65535))]
        if any(i >= len(blocks) for i in extra):
            raise FormatError("Invalid extra data reference")
        tags = [extras[i] for i in extra if i in extras]
        rows.append([f"{parent} {len(tags)}"])
        for name in tags:
            path = mesh_path(name, data, overlay)
            present = False
            if path.is_file():
                with path.open("rb") as stream:
                    present = stream.read(4) in (b"PIRT", b"\0IRT")
            resources.append(path)
            rows[-1].append(f"{int(present)} {json.dumps(name, ensure_ascii=False)}")
        if kind != "BSTriShape":
            reader.take(64)  # Controller and NiAVObject fields, through collision.
            children = [reader.u32() for _ in range(reader.count(8192))]
            stack.extend((child, position) for child in reversed(children) if child != 0xFFFFFFFF)
    payload = str(len(rows)) + "\n" + "\n".join(" ".join(row) for row in rows) + "\n"
    proc = subprocess.run([str(checker), "--bindings", view], input=payload.encode("utf-8"),
                          capture_output=True, timeout=120)
    if proc.returncode:
        raise FormatError(proc.stderr.decode(errors="replace").strip() or "Invalid binding data")
    selected = [int(i) for i in proc.stdout.split()]
    if len(selected) != len(rows):
        raise FormatError("Incomplete attachment walk")
    result = []
    for shape in metadata["shapes"]:
        if shape["block"] not in indexes:
            raise FormatError("Unreachable shape")
        ordinal = selected[indexes[shape["block"]]]
        if not 0 <= ordinal < len(resources):
            raise FormatError("Unresolved BODYTRI owner")
        result.append(resources[ordinal])
    return result


def classify_routes(checker, resolved, shapes):
    # Different owners can each declare the whole armor. An effective target
    # must have one NIF shape, selected by a file that declares that shape.
    if not shapes or len(resolved) != len(shapes):
        raise FormatError("Incomplete shape binding data")
    masks = {}
    for tri in set(resolved):
        masks[tri] = [mark == "T" for mark in coverage(checker, tri, shapes)]
    passed = True
    for i, (tri, row) in enumerate(zip(resolved, shapes)):
        expected = any(mask[i] for mask in masks.values())
        row["tri_target"] = expected
        if expected:
            passed &= masks[tri][i] and row["passed"]
        else:
            passed &= row["result"] == "FAIL: No unambiguous TRI shape match"
    return passed


def check(nif, data, checker, overlay=None, declared=False, view="unknown"):
    blocks, _, _, _ = header(Path(nif).read_bytes())
    # The inspector deliberately decodes only BSTriShape. A mixed file must not
    # gain a whole-asset pass merely because its unsupported geometry was omitted.
    unsupported = sorted({kind for kind, _ in blocks if kind in {
        "BSDynamicTriShape", "BSSubIndexTriShape", "BSMeshLODTriShape",
        "NiTriShape", "NiTriStrips", "NiLines", "NiParticles",
    }})
    if unsupported:
        raise FormatError("Unsupported geometry is outside this asset check: " + ", ".join(unsupported))
    metadata = inspect(nif)
    resolved = bindings(checker, blocks, metadata, data, overlay, view)
    results = []
    with tempfile.TemporaryDirectory(prefix="obm-asset-check-") as directory:
        for shape, tri in zip(metadata["shapes"], resolved):
            raw = blocks[shape["skin_partition_block"]][1]
            indices = bytearray()
            skin_partition(raw, indices)
            topology = Path(directory) / "triangles.bin"
            topology.write_bytes(indices)
            reader = Reader(raw)
            reader.u32()
            byte_count, stride = reader.unpack("II")
            descriptor = reader.u64()
            stream = Path(directory) / "stream.bin"
            stream.write_bytes(reader.take(byte_count))
            result = subprocess.run([str(checker), str(stream), hex(descriptor),
                                     str(byte_count // stride), str(tri), shape["name"], str(topology)],
                                    capture_output=True, text=True, timeout=120)
            results.append({"shape": shape["name"], "tri": str(tri), "passed": result.returncode == 0,
                            "result": (result.stdout + result.stderr).strip()})
    report = {"nif": str(Path(nif).resolve()), "nif_sha256": metadata["sha256"],
              "resources": {str(f.resolve()): hashlib.sha256(f.read_bytes()).hexdigest()
                            for f in sorted(set(resolved))},
              "shapes": results, "passed": bool(results) and all(item["passed"] for item in results)}
    if len(report["resources"]) == 1:
        report["tri"], report["tri_sha256"] = next(iter(report["resources"].items()))
    if declared:
        try:
            report["targets_passed"] = classify_routes(checker, resolved, results)
        except (OSError, ValueError, subprocess.SubprocessError) as error:
            report.update(targets_passed=False, coverage_error=str(error))
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--data", required=True, type=Path)
    parser.add_argument("--overlay", type=Path)
    parser.add_argument("--view", choices=["first", "third", "unknown"], default="unknown")
    parser.add_argument("--declared-targets", action="store_true",
                        help="Require all declared TRI targets and report untargeted shapes separately")
    parser.add_argument("--checker", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("nifs", nargs="+", type=Path)
    args = parser.parse_args()
    results = []
    for nif in args.nifs:
        try: results.append(check(nif, args.data, args.checker.resolve(), args.overlay, args.declared_targets, args.view))
        except (OSError, ValueError, subprocess.SubprocessError) as error:
            results.append({"nif": str(nif), "passed": False, "error": str(error)})
    passed = all(item["passed"] for item in results)
    report = {"scope": "Offline CPU deformation only; no Skyrim, GPU or physics validation",
              "passed": passed, "assets": results}
    if args.declared_targets:
        report["targets_passed"] = all(item.get("targets_passed", False) for item in results)
        report["untargeted_shapes"] = sum(row.get("tri_target") is False
                                           for item in results for row in item.get("shapes", []))
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report, indent=2))
    return 0 if report.get("targets_passed", passed) else 1


if __name__ == "__main__":
    raise SystemExit(main())
