#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Validate Skyrim NIF envelopes against the compiled reader without extraction."""
import argparse
from collections import Counter
from pathlib import Path
import struct
import subprocess
import sys

from inspect_body_meshes import Reader
from skyrim_archive import entries

LIMIT = 128 << 20


def inspect(checker, models):
    packet = b"".join(struct.pack("<I", len(data)) + data for data in models)
    raw = subprocess.check_output([checker, "--document-stream"], input=packet, timeout=120)
    results = Reader(raw)
    errors = [results.take(results.count(4096)).decode("utf-8", errors="replace") for _ in models]
    results.finish()
    return errors


def documents(source):
    if source.is_file() and source.suffix.lower() == ".bsa":
        yield from entries(source, lambda name: name.endswith(".nif"), limit=LIMIT)
        return
    for path in sorted(source.rglob("*.nif")) if source.is_dir() else (source,):
        if not 0 < path.stat().st_size <= LIMIT:
            raise ValueError(f"Invalid document size for {path}")
        yield str(path), path.read_bytes()


def check_files(checkers, sources):
    counts, errors, batch = Counter(), Counter(), []

    def flush():
        if not batch:
            return
        bodies = [data for _, data in batch]
        results = [inspect(checker, bodies) for checker in checkers]
        for i, (name, _) in enumerate(batch):
            error = results[0][i]
            if any(row[i] != error for row in results[1:]):
                raise ValueError(f"Reader builds disagree on {name}")
            if error.startswith("tail "):
                counts["bounded resources"] += 1
                counts["ignored bytes"] += int(error[5:])
                error = ""
            if error:
                errors[error] += 1
                if errors[error] <= 5:
                    print(f"Declined {name} ({error})")
            counts["declined" if error else "read"] += 1
        batch.clear()

    for source in sources:
        size = 0
        for name, data in documents(source):
            if not 0 < len(data) <= LIMIT:
                raise ValueError(f"Invalid document size for {name}")
            if len(batch) >= 250 or size+len(data) > 32 << 20:
                flush()
                size = 0
            batch.append((name, data))
            size += len(data)
        flush()
        print(f"{source.name} running totals {dict(counts)}", flush=True)
    if errors:
        print(f"Reasons {dict(errors)}")
    return int(bool(errors) or not counts["read"])


def check_cases(checker):
    def fixture(option):
        return subprocess.check_output([checker, option], timeout=30)
    valid = [fixture(x) for x in ("--fixture", "--static-fixture", "--effect-fixture")]
    base = valid[0]
    model = Reader(base)
    model.take(base.index(b"\n")+1)
    _, _, _, count, _ = model.unpack("IBIII")
    for _ in range(3):
        model.take(model.u8())
    types = [model.string() for _ in range(model.u16())]
    indices = model.offset
    kinds = [types[model.u16()] for _ in range(count)]
    sizes = model.offset
    lengths = [model.u32() for _ in range(count)]
    strings = model.offset
    items = model.u32()
    model.u32()
    for _ in range(items):
        model.take(model.u32())
    groups = model.offset
    model.take(model.u32()*4)
    start = model.offset

    def change(at, value, code="I"):
        data = bytearray(base)
        struct.pack_into("<"+code, data, at, value)
        return bytes(data)

    def location(kind):
        index = kinds.index(kind)
        return start+sum(lengths[:index]), lengths[index]

    position, span = location("BSDynamicTriShape")
    dynamic = Reader(base[position:position+span])
    dynamic.u32()
    dynamic.take(dynamic.u32()*4 + 4 + 60 + 16)
    skin = position + dynamic.offset
    dynamic.take(3*4 + 8 + 2)
    vertex_count = position + dynamic.offset
    vertices = dynamic.u16()
    dynamic.take(dynamic.u32())
    if dynamic.u32():
        raise ValueError("Unexpected particle data in fixture")
    size = position + dynamic.offset
    partition, _ = location("NiSkinPartition")
    binding = start + sum(lengths[:struct.unpack_from("<I", base, skin)[0]])
    mutations = {
        "short block": change(sizes, lengths[0]-1),
        "long block": change(sizes, lengths[0]+1),
        "unknown index": change(indices, len(types), "H"),
        "string count": change(strings, len(base)),
        "group count": change(groups, len(base)),
        "empty roots": change(len(base)-8, 0),
        "root index": change(len(base)-4, count),
        "no live root": change(len(base)-4, 0xffffffff),
        "partition count": change(partition, len(base)),
        "partition stride": change(partition+8, 0),
        "partition bytes": change(partition+4, len(base)),
        "skin reference": change(skin, count),
        "partition reference": change(binding+4, count),
        "dynamic count": change(vertex_count, vertices+1, "H"),
        "dynamic size": change(size, vertices*16-1),
    }
    # Include an internally consistent shorter position block to exercise
    # the cross-reference check independently of the block and footer sizes.
    short = bytearray(base)
    struct.pack_into("<H", short, vertex_count, vertices-1)
    struct.pack_into("<I", short, size, (vertices-1)*16)
    struct.pack_into("<I", short, sizes+4*kinds.index("BSDynamicTriShape"), span-16)
    del short[position+span-16:position+span]
    mutations["incomplete position array"] = bytes(short)
    rejected = inspect(checker, list(mutations.values()))
    for name, error in zip(mutations, rejected):
        if not error:
            raise ValueError(f"Accepted damaged model ({name})")
    if "counts differ" not in rejected[-1]:
        raise ValueError("Did not check linked skin and position arrays")
    if any(inspect(checker, valid)):
        raise ValueError("Declined a valid static, dynamic or effect model")
    for tail in (base[-8:], b"\x80"+base[-8:], valid[-1], bytes(42061)):
        if inspect(checker, [base+tail]) != [f"tail {len(tail)}"]:
            raise ValueError("Read beyond the declared footer")
    for first in range(1, len(base), 256):
        if not all(inspect(checker, [base[:end] for end in range(first, min(first+256, len(base)))])):
            raise ValueError(f"Accepted a truncated model in prefix batch {first}")
    print(f"Read {len(valid)} valid models, isolated 4 tails, rejected {len(mutations)} structural changes and {len(base)-1} prefixes.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--checker", type=Path, action="append", required=True, help="HeadFilesTests executable")
    parser.add_argument("sources", type=Path, nargs="*", help="Skyrim NIF, folder or SSE BSA. Omit to test fixtures.")
    args = parser.parse_args()
    if args.sources:
        return check_files(args.checker, args.sources)
    for exe in args.checker:
        check_cases(exe)
    return 0


if __name__ == "__main__":
    sys.exit(main())
