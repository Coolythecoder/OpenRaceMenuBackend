"""Small synthetic SE change tables for the read-only player face checker."""
import contextlib
import io
import json
from pathlib import Path
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import check_player_face as check


def u32(*values):
    return struct.pack("<" + "I" * len(values), *values)


def ref(value):
    return value.to_bytes(3, "big")


def names(labels):
    return b"".join(struct.pack("<H", len(name)) + name.encode() for name in labels)


def slot():
    return {"morphs": {"default": {"morphs": [0.125] * 18 + [3.4028234663852886e38],
                                    "presets": [5, -1, 12, 13]}},
            "headParts": [{"formIdentifier": "Hair.esm|000123", "formId": 0x89000123},
                          {"formIdentifier": "Eye.esl|806"}],
            "actor": {"headTexture": "Skyrim.esm|03B522"}}


def fixture(swapped=False, compress=False, change=False, parts=3, flags=0x870,
            duplicate=False, player=7, kind=9, width=1, packed=True, alter=lambda b: b):
    files = ["Other.esp", "Hair.esm"]
    light = ["Eye.esl", "Other.esl"]
    if swapped:
        files.reverse()
        light.reverse()
    plugins = b"\3" + names(["Skyrim.esm"] + files) + b"\2\0" + names(light)
    table = b"\x4e" + u32(len(plugins)) + plugins
    order = u32(3, (1 + files.index("Hair.esm")) << 24 | 0x123,
                0xFE000806 | (light.index("Eye.esl") << 12), player)
    header = b"TESV_SAVEGAME" + u32(18, 12, 1, 1, 1) + struct.pack("<H", int(compress)) + bytes(4)
    base = len(header) + len(table) + 100

    def record(key, body):
        content = zlib.compress(body) if packed else body
        code = (kind | ({1: 0, 2: 64, 4: 128}[width]))
        return (ref(key) + u32(flags) + bytes([code, 78]) + len(content).to_bytes(width, "little")
                + (len(body) if packed else 0).to_bytes(width, "little") + content)

    fields = slot()["morphs"]["default"]
    if change:
        fields["morphs"][1] = -0.2
    count = (parts * 4 + int(parts >= 64)).to_bytes(1 if parts < 64 else 2, "little")
    face = (b"\1" + ref(0x400801) + b"\xdd\xdd\xdd\0" + ref(0x43B522) + count +
            ref(1) + ref(2) + b"".join(ref(0x410000 + i) for i in range(2, parts)) +
            b"\1" + u32(19) + struct.pack("<19f", *fields["morphs"]) + u32(4, 5, 0xFFFFFFFF, 12, 13))
    # The decoy contains the complete morph block and belongs to a different actor.
    records = record(0x400014, face) + record(3, b"\0\0\0\0\0\0" + alter(face))
    if duplicate:
        records += record(0x400007, face)
    end = base + len(records)
    locations = u32(end, end + len(order), base, base, base, end, 0, 0, 0, 2 + int(duplicate))
    raw = table + locations + bytes(60) + records + order
    if compress:
        data = zlib.compress(raw)
        raw = u32(len(raw), len(data)) + data
    return header + raw


class PlayerFaceTests(unittest.TestCase):
    def test_remap(self):
        saved = check.saved_face(fixture())
        reference = check.preset_face(json.dumps(slot()))
        for packed in (False, True):
            for width in (1, 2, 4):
                self.assertEqual(saved, check.saved_face(fixture(True, True, width=width, packed=packed)))
        self.assertEqual(len(check.saved_face(fixture(parts=65, width=2)).parts), 65)
        with contextlib.redirect_stdout(io.StringIO()):
            self.assertTrue(check.compare(saved, reference, True))
            self.assertFalse(check.compare(saved, check.saved_face(fixture(parts=4)), False))
            self.assertFalse(check.compare(saved, check.saved_face(fixture(change=True)), False))
            changed = slot()
            changed["headParts"][0]["formIdentifier"] = "Other.esp|123"
            self.assertFalse(check.compare(saved, check.preset_face(json.dumps(changed)), True))

    def test_bad_data(self):
        for bad in [fixture(player=8), fixture(kind=1), fixture(duplicate=True), fixture(flags=0),
                    fixture(alter=lambda b: b[:12] + ref(4) + b[15:]),
                    fixture(alter=lambda b: b[:-101] + b"\0" + b[-100:]),
                    fixture(alter=lambda b: b[:-96] + struct.pack("<f", float("nan")) + b[-92:]),
                    fixture(alter=lambda b: b[:-20] + u32(3) + b[-16:]),
                    fixture(compress=True) + b"junk", fixture()[:-4]]:
            with self.assertRaises(ValueError):
                check.saved_face(bad)
        with self.assertRaises(ValueError):
            check.inflate(zlib.compress(bytes(8000)), 10, 1, 10000)
        with self.assertRaises(ValueError):
            check.inflate(b"", 2**32, 2, 10000)
        bad = slot()
        bad["morphs"]["default"]["morphs"].pop()
        with self.assertRaises(ValueError):
            check.preset_face(json.dumps(bad))

    def test_command(self):
        with TemporaryDirectory() as temp:
            root = Path(temp)
            before, after, preset = root / "one.ess", root / "two.ess", root / "test.jslot"
            originals = {before: fixture(), after: fixture(change=True), preset: json.dumps(slot()).encode()}
            for path, source in originals.items():
                path.write_bytes(source)
            for mode, path, expected in [("--preset", preset, 0), ("--compare-to", after, 1),
                                         ("--compare-to", preset, 2)]:
                result = subprocess.run([sys.executable, "-B", check.__file__, before, mode, path],
                                        capture_output=True, timeout=15)
                self.assertEqual(result.returncode, expected, result.stderr)
            self.assertEqual({p: p.read_bytes() for p in root.iterdir()}, originals)


if __name__ == "__main__":
    unittest.main()
