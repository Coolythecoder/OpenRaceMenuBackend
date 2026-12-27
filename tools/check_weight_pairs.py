#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Read-only check of paired SSE attachment meshes using the compiled skin tests."""
import argparse
from collections import Counter
import json
import math
from pathlib import Path
import struct
import subprocess
import sys

from check_head_streams import legacy, streams
from inspect_body_meshes import FormatError
from skyrim_archive import entries


def packet(row):
    return struct.pack("<QII", *row[2:5]) + row[5]


def check_pair(checkers, low, high):
    payload = packet(low) + packet(high)
    outputs = []
    for checker in checkers:
        result = subprocess.run([str(checker), "--weights"], input=payload, capture_output=True, timeout=60)
        if result.returncode:
            raise FormatError(result.stderr.decode(errors="replace").strip() or f"Checker exit {result.returncode}")
        response = result.stdout.decode("ascii", errors="replace").strip()
        if response.startswith("rejected "):
            raise FormatError(response)
        if response.startswith("kept-high "):
            outputs.append((response, 0., 0))
            continue
        mode, radius, shaded = response.split()
        if mode not in ("0", "1", "2", "3") or not math.isfinite(float(radius)) or float(radius) < 0:
            raise FormatError("Invalid weight result")
        if not 0 <= int(shaded) <= high[3]:
            raise FormatError("Invalid normal count")
        outputs.append((("indexed", "diagonal", "remapped", "seams")[int(mode)], float(radius), int(shaded)))
    if any(r[0] != outputs[0][0] or r[2] != outputs[0][2] or
           not math.isclose(r[1], outputs[0][1], abs_tol=1e-5, rel_tol=1e-5) for r in outputs[1:]):
        raise FormatError("Checker disagreement")
    return outputs[0]


def converted(checker, raw, totals):
    if not legacy(raw):
        return raw
    p = subprocess.run([str(checker), "--weight-sse"], input=raw, capture_output=True, timeout=60)
    if p.returncode or len(p.stdout) > 128*1024*1024:
        raise FormatError(p.stderr.decode(errors="replace").strip() or f"Conversion exit {p.returncode}")
    extra = int(p.stderr.strip())
    if extra:
        totals["files with additional slot tags"] += 1
        totals["slot tags omitted for geometry check"] += extra
    return p.stdout


def check_mesh(label, low, high, checkers, totals, converter=None):
    if legacy(low) or legacy(high):
        totals["older format"] += 1
        if not converter:
            return
        low, high = converted(converter, low, totals), converted(converter, high, totals)
        totals["converted pairs"] += 1
    groups = {}
    for row in streams(low):
        groups.setdefault(row[0].lower(), []).append(row)
    shapes = list(streams(high))
    if not shapes:
        totals["no skinned shapes"] += 1
        return
    totals["parsed pairs"] += 1
    for row in shapes:
        name = row[0]
        options = groups.get(name.lower(), [])
        if not name or not options:
            totals["no named partner"] += 1
            print(f"Unpaired shape {label} {name}")
            continue
        if len(options) != 1:
            totals["ambiguous"] += 1
            print(f"Ambiguous shape {label} {name}")
            continue
        try:
            mode, radius, shaded = check_pair(checkers, options[0], row)
        except (ValueError, FormatError, subprocess.TimeoutExpired) as exc:
            totals["rejected"] += 1
            print(f"Rejected {label} {name} {exc}")
            continue
        if mode.startswith("kept-high "):
            totals["kept high"] += 1
            print(f"Kept high {label} {name} {mode[10:]}")
            continue
        totals[mode] += 1
        totals["vertices"] += row[3]
        totals["triangles"] += row[4]
        totals["normals"] += shaded
        totals[row[1]] += 1
        totals["tested shapes"] += 1
        if mode != "indexed":
            print(f"{mode} {label} {name} {row[3]} vertices, maximum displacement {radius:g}")


def pairs(root, totals):
    if root.is_dir():
        for high in sorted(root.rglob("*_1.nif")):
            label = high.relative_to(root)
            low = high.with_name(high.stem[:-1]+"0.nif")
            totals["high files"] += 1
            if not low.is_file():
                totals["no low file"] += 1
                continue
            try:
                if max(low.stat().st_size, high.stat().st_size) > 128*1024*1024:
                    raise FormatError("File exceeds 128 MiB")
                yield label, low.read_bytes(), high.read_bytes()
            except (OSError, FormatError) as exc:
                totals["unreadable"] += 1
                print(f"Unreadable {label} {exc}")
        return
    # The BSA reader streams each folder. Keep only unmatched counterparts
    # in memory. No loose files are mixed in and nothing is extracted.
    pending, seen, size = {}, set(), 0
    for name, data in entries(root, lambda n: n.endswith(("_0.nif", "_1.nif")), limit=128 << 20):
        if name in seen:
            raise FormatError(f"Repeated BSA name {name}")
        seen.add(name)
        if name.endswith("_1.nif"):
            totals["high files"] += 1
        prefix = name[:-5]
        other = pending.pop(prefix, None)
        if other is not None:
            size -= len(other)
            low, high = (other, data) if name.endswith("_1.nif") else (data, other)
            yield prefix+"1.nif", low, high
        else:
            size += len(data)
            if size > 256 << 20:
                raise FormatError("Unpaired BSA model data exceeds 256 MiB")
            pending[prefix] = data
    totals["no low file"] += sum(name+"1.nif" in seen for name in pending)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--checker", type=Path, action="append", required=True,
                        help="SkinStreamTests executable, repeat to compare builds")
    parser.add_argument("--legacy-checker", type=Path, help="HeadFilesTests to convert v83 input in memory")
    parser.add_argument("root", type=Path, help="Folder or Skyrim SE BSA containing *_1.nif and *_0.nif")
    args = parser.parse_args()
    if (not (args.root.is_dir() or args.root.is_file() and args.root.suffix.lower() == ".bsa")
            or not all(checker.is_file() for checker in args.checker)
            or args.legacy_checker and not args.legacy_checker.is_file()):
        parser.error("Supply a mesh folder or BSA and a built checker")
    totals = Counter()
    try:
        for number, (label, low, high) in enumerate(pairs(args.root, totals), 1):
            try:
                check_mesh(label, low, high, args.checker, totals, args.legacy_checker)
            except (OSError, ValueError, FormatError, struct.error, subprocess.TimeoutExpired) as exc:
                totals["unreadable"] += 1
                print(f"Unreadable {label} {exc}")
            if number % 100 == 0:
                print(f"Checked {number} file pairs", flush=True)
    except (OSError, ValueError, FormatError, struct.error) as exc:
        totals["unreadable"] += 1
        print(f"Scan stopped. {exc}")
    print(json.dumps(totals, sort_keys=True))
    return int(not totals["tested shapes"] or any(totals[k] for k in ("rejected", "ambiguous", "unreadable")))


if __name__ == "__main__":
    sys.exit(main())
