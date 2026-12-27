"""Synthetic hard dependents use ordinal FormIDs, VMAD and full master identities."""
from pathlib import Path
from struct import pack
import sys
import tempfile
import unittest
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from check_install import check, masters, RUNTIME, FRONTEND
from master_references import FORMS, references, records, vmad
from masters import files


def field(tag, data):
    return pack("<4sH", tag, len(data)) + data


def record(kind, form, body, compress=False):
    if compress:
        body = pack("<I", len(body)) + zlib.compress(body)
    return pack("<4sIIIIHH", kind, len(body), 0x40000 if compress else 0, form, 0, 44, 0) + body


def group(tag, data):
    return pack("<4sI4sIII", b"GRUP", len(data) + 24, tag, 0, 0, 0) + data


def string(text):
    return pack("<H", len(text)) + text.encode("ascii")


def client(names, fmt=2, *, alias=1, missing=False, wrong=False):
    header = field(b"HEDR", pack("<fII", 1.7, 6, 0x804))
    for name in names:
        header += field(b"MAST", name.encode() + b"\0") + field(b"DATA", bytes(8))
    indices = {name.lower(): i << 24 for i, name in enumerate(names)}
    main, addon = indices["racemenu.esp"], indices["racemenuplugin.esp"]
    own = len(names) << 24

    def obj(form, link=-1):
        return pack("<HhI", 0, link, form) if fmt == 2 else pack("<IhH", form, link, 0)

    def prop(name, kind, value, flags=1):
        return string(name) + bytes((kind, flags)) + value

    def script(props):
        return (pack("<3H", 5, fmt, 1) + string("TestDependent") +
                pack("<BH", 0, len(props)) + b"".join(props))

    # The same local ID 801 denotes a CLFM in the first master and a
    # quest in the second. Both aliases must resolve against their owner.
    data = script([
        prop("Description", 2, string("Example")),
        prop("Targets", 11, pack("<I", 3) + obj(main | 0x801) +
             obj(addon | 0x801, 0) + obj(main | 0x800, alias)),
        prop("IgnoredNumber", 3, pack("<I", main | 0x815)),
        prop("IgnoredObject", 1, obj(main | 0x819), flags=3),
        prop("Numbers", 14, pack("<Iff", 2, 0.25, 0.75)),
        prop("Descriptions", 12, pack("<I", 2) + string("a") + string("b")),
    ])
    data += pack("<BH", 2, 1) + string("QF_Example")
    data += pack("<IIB", 10, 0, 1) + string("QF_Example") + string("Fragment_0")
    data += pack("<H", 1) + obj(own | 0x800, 0)
    data += script([prop("Light", 1, obj(main | 0x803))])
    quest = field(b"EDID", b"TestDependent\0") + field(b"VMAD", data)
    listing = field(b"EDID", b"ClientList\0")
    for entry in [main | (0x804 if missing else 0x800), addon | 0x801, own | 0x800, 0x14]:
        listing += field(b"LNAM", pack("<I", entry))
    kind = b"LIGH" if wrong else b"CLFM"
    return (record(b"TES4", 0, header) +
            group(b"QUST", record(b"QUST", own | 0x800, quest, True)) +
            group(b"FLST", record(b"FLST", own | 0x802, listing)) +
            group(kind, record(kind, main | 0x801, field(b"EDID", b"ColorPatch\0"))))


class Consumers(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        root = Path(temp.name)
        self.data = root / "Data"
        self.profile = root / "plugins.txt"
        self.profile.write_bytes(b"*RaceMenu.esp\n*RaceMenuPlugin.esp\n*Client.esp\n")
        self.client = self.data / "Client.esp"
        self.names = ["Skyrim.esm", "RaceMenu.esp", "RaceMenuPlugin.esp"]
        for name, data in files().items():
            path = self.data / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
        for item in (*RUNTIME, *FRONTEND):
            path = self.data / item
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(b"fixture")

    def test_records(self):
        for name, expected in FORMS.items():
            path = self.data / next(n for n in files() if n.lower() == name)
            with path.open("rb") as f:
                observed = {form & 0xffffff: kind for kind, form, body in records(f)}
            self.assertEqual(observed, {n: v[0] for n, v in expected.items()})
        for fmt in (1, 2):
            for names in (self.names, ["Skyrim.esm", "RacEMenuPlugin.esp", "RACEMENU.ESP"]):
                raw = client(names, fmt)
                self.client.write_bytes(raw)
                refs = references(self.client, masters(self.client))
                self.assertEqual(len(refs), 7)
                self.assertEqual({(r.master, r.local, r.alias) for r in refs if r.alias != -1},
                                 {("racemenu.esp", 0x800, 1), ("racemenuplugin.esp", 0x801, 0)})
                report = check(self.data, self.profile, check_refs=True)
                self.assertFalse(report.errors + report.warnings, report)
                self.assertEqual(self.client.read_bytes(), raw)

    def test_bad_dependency(self):
        for case, message in [({"wrong": True}, "wrong override type"),
                              ({"missing": True}, "no such local form"),
                              ({"alias": 0}, "no such alias 0")]:
            self.client.write_bytes(client(self.names, **case))
            self.assertFalse(check(self.data, self.profile).errors)
            report = check(self.data, self.profile, check_refs=True)
            self.assertEqual(len(report.errors), 1, report)
            self.assertIn(message, report.errors[0])
        self.profile.write_bytes(b"*RaceMenu.esp\n*Client.esp\nRaceMenuPlugin.esp\n")
        self.client.write_bytes(client(self.names))
        report = check(self.data, self.profile, check_refs=True)
        self.assertIn("lacks active master RaceMenuPlugin.esp", report.errors[0])

    def test_incomplete(self):
        good = client(self.names)
        invalid = bytearray(good)
        pos = invalid.index(b"GRUP") + 24
        invalid[pos+24:pos+28] = pack("<I", 0xffffffff)
        for raw in (good[:-1], invalid, good + bytes(2)):
            self.client.write_bytes(raw)
            report = check(self.data, self.profile, check_refs=True)
            self.assertTrue(any("Incomplete reference check" in w for w in report.warnings))
        for body in (b"", pack("<HHH", 6, 2, 0), pack("<HHH", 5, 3, 0), pack("<HHH", 5, 2, 1)):
            with self.assertRaises(ValueError):
                list(vmad(body, True))


if __name__ == "__main__":
    unittest.main()
