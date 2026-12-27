"""Check lighting overlay styles against independent Skyrim 83/100 property bytes.

Use a synthetic shape and texture set. Source scenes, paths, geometry and animation
links never enter this test's native input. inspect_controllers.py checks animations.
"""
from __future__ import annotations

import argparse
from collections import Counter
from itertools import islice
from pathlib import Path
import struct

from check_model_input import documents
from inspect_body_meshes import FormatError, header
from inspect_controllers import LIGHT, Template, convert, nif, offset
from inspect_overlay import NONE, check

# Float counts after the common SE fields, indexed by shader type.
EXTRA = {0: 0, 1: 1, 2: 0, 3: 0, 4: 0, 5: 3, 6: 3, 7: 2, 11: 5, 14: 4, 16: 7}


def pack(fmt, *values):
    return struct.pack("<" + fmt, *values)


def expected(kind, block):
    """Serialized fields at the controller link, excluding the two references."""
    check(kind in EXTRA, f"Unrecognized lighting type {kind}")
    check(len(block) == 88 + 4 * EXTRA[kind], f"Unexpected property length {len(block)}")
    flags1, flags2 = struct.unpack_from("<II", block, 4)
    first = sum(1 << bit for bit in (0, 8, 9, 15, 22, 26, 31))
    if kind == 16:
        first |= 1 << 7
    second = sum(1 << bit for bit in (0, 4, 25, 26, 28))
    alpha, = struct.unpack_from("<f", block, 52)
    return (pack("3I", kind, flags1 & first, flags2 & second) + block[12:28]
            + block[32:52] + pack("f", min(max(alpha, 0.), 1.)) + block[56:])


def unsafe_emission(block):
    # Emissive multiple may be zero on disk and later changed by an override.
    # The reader must never hand off a nonfinite or extreme color.
    return any(not -10000 <= v <= 10000 for v in struct.unpack_from("<3f", block, 32))


class LightingFixture(Template):
    def __init__(self, host):
        super().__init__(host, LIGHT)
        data = self.blocks[self.idx][1]
        pos = offset(LIGHT, data)
        self.identity = data[4:pos] + pack("I", NONE)
        self.reference, = struct.unpack_from("<I", data, pos + 28)
        check(self.blocks[self.reference][0] == "BSShaderTextureSet", "Wrong fixture texture set")

    def model(self, kind, block, *, reference=None):
        if reference is None:
            reference = self.reference
        blob = pack("I", kind) + self.identity + block[4:28] + pack("I", reference) + block[32:]
        blocks = self.blocks.copy()
        blocks[self.idx] = LIGHT, blob
        return nif(blocks, self.strings, self.roots)


def sample(kind):
    # Distinct values detect swapped UV, material, eye-center and layer fields.
    common = (pack("III4fI", NONE, 0x86c08381, 0x16000011, .125, -.25, 1.25, 2., NONE)
              + pack("4fI9f", .125, .25, .375, 1.5, 2, .875, .125, 16., .12, .37, .72, 1.2, .4, 3.))
    return common + pack("f" * EXTRA[kind], *(i + .25 for i in range(EXTRA[kind])))


def self_test(host, fixture):
    cases = []
    for kind, extra in EXTRA.items():
        block = sample(kind)
        cases.append((fixture.model(kind, block), expected(kind, block), f"type {kind}"))
        for idx in range(extra):
            for invalid in (float("nan"), float("inf"), -1.e20):
                bad = bytearray(block)
                struct.pack_into("<f", bad, 88 + idx * 4, invalid)
                cases.append((fixture.model(kind, bad), b"", f"invalid type {kind} field {idx}"))
    for invalid in (-1., 300.):
        bad = bytearray(sample(7))
        struct.pack_into("<f", bad, 88, invalid)
        cases.append((fixture.model(7, bad), b"", "unbounded pass count"))
    for channel in range(3):
        for value in (-10000., 10000., 10001., -1.e28, float("nan"), float("inf")):
            block = bytearray(sample(0))
            struct.pack_into("<f", block, 32 + 4 * channel, value)
            struct.pack_into("<f", block, 44, 0.)
            wanted = expected(0, block) if abs(value) <= 10000 else b""
            cases.append((fixture.model(0, block), wanted, f"zero multiplier and emission {value}"))
    for ref in (NONE, fixture.idx, len(fixture.blocks)):
        cases.append((fixture.model(4, sample(4), reference=ref), b"", "bad texture reference"))
    cases.append((fixture.model(999, sample(0)), b"", "unknown shader"))
    for (_, wanted, name), actual in zip(cases, convert(host, [c[0] for c in cases], "--lighting-stream"),
                                         strict=True):
        check(actual == wanted, f"Lighting mismatch for {name}")
    print(f"Checked {len(cases)} lighting cases across {len(EXTRA)} shader types")


def properties(sources, counts):
    for source in sources:
        for name, data in documents(source):
            if LIGHT.encode() not in data:
                continue
            try:
                blocks = header(data, legacy=True)[0]
            except FormatError as exc:
                counts["invalid"] += 1
                if counts["invalid"] <= 10:
                    print(f"{name} skipped invalid document ({exc})")
                continue
            counts["meshes"] += 1
            for i, (label, raw) in enumerate(blocks):
                if label != LIGHT:
                    continue
                kind, = struct.unpack_from("<I", raw)
                block = raw[offset(label, raw):]
                index, = struct.unpack_from("<I", block, 28)
                valid = index < len(blocks) and blocks[index][0] == "BSShaderTextureSet"
                yield name, i, kind, block, valid


def batch(host, fixture, sources, skip_invalid=False):
    counts = Counter()
    kinds = Counter()
    stream = properties(sources, counts)
    while group := list(islice(stream, 512)):
        models = [fixture.model(kind, data, reference=None if valid else NONE)
                  for _, _, kind, data, valid in group]
        results = convert(host, models, "--lighting-stream")
        for (name, index, kind, block, valid), raw in zip(group, results, strict=True):
            unsafe = unsafe_emission(block)
            wanted = expected(kind, block) if valid and not unsafe else b""
            if raw != wanted:
                counts["failed"] += 1
                if counts["failed"] <= 10:
                    diff = next((i for i, pair in enumerate(zip(wanted, raw)) if pair[0] != pair[1]), None)
                    print(f"{name} property {index} type {kind}, lengths {len(wanted)}/{len(raw)}, byte {diff}")
            elif not valid:
                counts["missing_texture_rejected"] += 1
            elif unsafe:
                counts["invalid_emission_rejected"] += 1
            else:
                kinds[kind] += 1
                counts["passed"] += 1
                alpha, = struct.unpack_from("<f", block, 52)
                if not 0 <= alpha <= 1:
                    counts["clamped"] += 1
    print("Lighting", dict(counts), "by shader", dict(sorted(kinds.items())))
    check(counts["passed"] and not counts["failed"], "No lighting properties or mismatched fields")
    check(skip_invalid or not counts["invalid"], "Invalid model documents")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host", type=Path, help="Built HeadFilesTests executable")
    parser.add_argument("sources", nargs="*", type=Path, help="Optional SE/LE files, folders or mesh archives")
    parser.add_argument("--skip-invalid", action="store_true",
                        help="Report and skip unreadable model envelopes in a mixed collection")
    args = parser.parse_args()
    model = LightingFixture(args.host)
    self_test(args.host, model)
    if args.sources:
        batch(args.host, model, args.sources, args.skip_invalid)
