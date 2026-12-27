"""Check isolated overlay effect properties with an independent reader and local NIFs."""
import argparse
import collections
import pathlib
import struct
import subprocess

from inspect_body_meshes import FormatError, Reader, header

EFFECT = "BSEffectShaderProperty"
BLANK = r"textures\interface\OpenRaceMenuBackend\ORMEmptyOverlay.dds"
NONE = 0xFFFFFFFF


def check(ok, message):
    if not ok:
        raise FormatError(message)


def fields(block):
    r = Reader(block)
    name, extra = r.u32(), r.count(1024)
    r.take(extra * 4)
    controller, first, second = r.unpack("3I")
    uv = r.unpack("4f")
    path, mode = r.string(), r.u32()
    values, grey = r.unpack("10f"), r.string()
    r.finish()
    return (name, extra, controller), first, second, uv, path, mode, values, grey


def convert(host, templates):
    request = b"".join(struct.pack("<I", len(v)) + v for v in templates)
    output = subprocess.check_output([host, "--effect-stream"], input=request, timeout=60)
    r = Reader(output)
    values = [r.take(r.count(8192)) for _ in templates]
    r.finish()
    return values


def texture_key(value):
    return value.replace("/", "\\").casefold().removeprefix("textures\\")


def compare(raw, expected):
    blocks, strings, roots, _ = header(raw)
    check(len(blocks) == 1 and blocks[0][0] == EFFECT and roots == [0] and not strings,
          "Expected a single anonymous effect property")
    refs, first, second, uv, path, mode, values, grey = fields(blocks[0][1])
    check(refs == (NONE, 0, NONE), "Template name, controller or extra data escaped")
    _, f1, f2, exp_uv, source, clamp, params, ramp = expected
    # The fixture donor has skinning, model-space normals, vertex colors and no vertex alpha.
    check(first == (f1 & ~0x100A | 0x1002) and second == (f2 | 32), "Wrong donor flags")
    check(uv == exp_uv and mode == clamp, "UV or clamping changed")
    check(texture_key(path) == texture_key(source or BLANK) and texture_key(grey) == texture_key(ramp),
          "Effect texture or gradient changed")
    bounded = list(params)
    for index in (0, 1, 2, 3, 7):
        bounded[index] = max(-1 if index < 2 else 0, min(1, bounded[index]))
    check(tuple(bounded) == values, "Effect falloff, color or depth changed")


class Fixture:
    """Use the synthetic scene, replacing only the bytes after the property links."""
    def __init__(self, host):
        self.raw = subprocess.check_output([host, "--effect-fixture"], timeout=30)
        blocks = header(self.raw)[0]
        idx, = [i for i, (kind, _) in enumerate(blocks) if kind == EFFECT]
        self.original = blocks[idx][1]
        sizes = b"".join(struct.pack("<I", len(data)) for _, data in blocks)
        check(self.raw.count(sizes) == self.raw.count(self.original) == 1, "Ambiguous synthetic fixture")
        self.length = self.raw.index(sizes) + 4 * idx
        self.start = self.raw.index(self.original)
        self.end = self.start + len(self.original)
        check(self.length + 4 <= self.start and fields(self.original)[0][1] == 0, "Unexpected fixture layout")

    def wrap(self, block):
        # Do not copy links from the original asset. Keep the fixture's
        # name, extra-data count and complete synthetic controller chain.
        extra = fields(block)[0][1]
        replacement = self.original[:12] + block[12 + extra * 4:]
        return (self.raw[:self.length] + struct.pack("<I", len(replacement)) +
                self.raw[self.length + 4:self.start] + replacement + self.raw[self.end:])


def self_test(host):
    fixture = Fixture(host)
    block = fixture.original
    # A bad clamp enum and a nonfinite angle must be rejected before the engine.
    start = 40 + len(fields(block)[4].encode())
    malformed = [fixture.wrap(block[:start] + b"\xff" + block[start + 1:]),
                 fixture.wrap(block[:start + 4] + struct.pack("<f", float("nan")) + block[start + 8:])]
    result, invalid1, invalid2, repeated = convert(host, [fixture.raw, *malformed, fixture.wrap(block)])
    check(result and result == repeated and not invalid1 and not invalid2, "Effect rejection or stability")
    compare(result, fields(block))
    # Some stock opacity curves begin or end outside the display range.
    def alpha(value):
        at = start + 4 + 7 * 4
        return block[:at] + struct.pack("<f", value) + block[at + 4:]
    values = [alpha(v) for v in (-.35, 1.3, float("inf"), float("nan"), 1e20)]
    lower, upper, *bad = convert(host, [fixture.wrap(v) for v in values])
    check(lower and upper and not any(bad), "Opacity excursion or malformed number")
    compare(lower, fields(values[0]))
    compare(upper, fields(values[1]))
    for broken in (result[:-1], result + b"\x00", fixture.raw):
        try:
            compare(broken, fields(block))
        except FormatError:
            continue
        raise FormatError("Accepted a damaged or linked property")
    print("Isolated effect properties, donor flags, falloff, texture paths and rejection checks passed.")
    return fixture


def archive_data(paths, all_models=False):
    from skyrim_archive import entries
    from check_model_input import documents
    for path in paths:
        source = documents(path) if all_models else entries(
            path, lambda value: value.startswith("meshes\\effects\\") and value.endswith(".nif"))
        for name, raw in source:
            if EFFECT.encode() not in raw:
                continue
            for index, (kind, blob) in enumerate(header(raw, legacy=all_models)[0]):
                if kind == EFFECT:
                    yield name, index, blob


def batch(host, paths, fixture, all_models=False):
    import itertools
    counts = collections.Counter()
    files = set()
    stream = archive_data(paths, all_models)
    while group := list(itertools.islice(stream, 128)):
        result = convert(host, [fixture.wrap(blob) for _, _, blob in group])
        for (name, index, blob), out in zip(group, result, strict=True):
            files.add(name)
            expected = fields(blob)
            try:
                check(bool(out), "Property rejected")
                compare(out, expected)
            except FormatError as error:
                print(f"{name} block {index} failed with {error}")
                counts["failed"] += 1
            else:
                counts["passed"] += 1
                if not expected[4]:
                    counts["blank"] += 1
    print(f'{len(files)} meshes, {counts["passed"]} passed, {counts["blank"]} blank, {counts["failed"]} failed')
    check(counts["passed"] and not counts["failed"], "Missing or mismatched effect properties")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host", type=pathlib.Path, help="Built HeadFilesTests executable")
    parser.add_argument("archives", nargs="*", type=pathlib.Path, help="Optional local Skyrim mesh archives")
    parser.add_argument("--all-models", action="store_true",
                        help="Read all Skyrim 83/100 NIFs in archives, directories or individual files")
    args = parser.parse_args()
    fixture = self_test(args.host)
    if args.archives:
        batch(args.host, args.archives, fixture, args.all_models)
