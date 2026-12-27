"""Construct two independent SKSE v1 containers and check the read-only CLI."""
import json
from pathlib import Path
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory


def words(*values):
    return struct.pack("<" + "I" * len(values), *values)


def tag(text):
    return int.from_bytes(text.encode("ascii"), "big")


def record(name, payload, version=1):
    return words(tag(name), version, len(payload)) + payload


def section(provider, *records):
    payload = b"".join(records)
    return words(provider, len(records), len(payload)) + payload


def counted(name, width=1):
    data = name.encode("ascii")
    return len(data).to_bytes(width, "little") + data


def fixture(full, light, changed=False, omit_light=False, player=None, extra=(), view=None):
    order = b"\0" + counted("Skyrim.esm", 2) + bytes([full]) + counted("Test.esp", 2)
    if not omit_light:
        order += struct.pack("<BH", 254, light) + counted("Small.esl", 2)
    mods = record("PLGN", struct.pack("<H", 2 if omit_light else 3) + order, 0)
    actor = full << 24 | 0x456
    other = 0xFE000000 | light << 12 | 0x123
    entries = [(20, "Width", "OBody", 0.), (other, "Hands", "XPMSE.esp", .2)]
    if not changed:
        entries.append((actor, "Clothes", "OClothe", -.125))
    else:
        entries.append((actor, "Height", "OBody", .6))
    entries.extend(extra)
    values = b"OBM1" + words(1, len(entries))
    for ref, name, owner, value in sorted(entries):
        values += words(ref) + counted(name) + counted(owner) + struct.pack("<f", value)
    props = [] if changed else [{"key": 30, "type": 4, "index": 0, "data": 1.125}]
    look = {"transforms": [{"node": "WEAPON", "keys": [{"name": "XPMSE.esp", "values": props}]}]}
    names = words(1, actor) + counted("Clothes" if changed else "Unused")
    records = [record("BODY", values), record("BNAM", names),
               record("LOOK", words(actor) + b"\1" + json.dumps(look).encode()),
               record("ITEM", b'{"next":1}')]
    if view is not None:
        records.append(record("VIEW", struct.pack("<ddd", *view)))
    if player is not None:
        records.append(record("LOOK", words(20) + b"\1" + json.dumps(player).encode()))
    return (b"SKSE" + words(1, 0, 0, 2) + section(0, mods) +
            section(tag("ORMB"), record("PLAN", words(len(records))), *records))


def exercise(executable):
    with TemporaryDirectory() as tmp:
        root = Path(tmp)
        files = {"before.skse": fixture(2, 1), "after.skse": fixture(4, 2, True),
                 "incomplete.skse": fixture(2, 1)[:-3], "missing.skse": fixture(4, 2, True, True),
                 "trailing.skse": fixture(2, 1) + b"\1"}
        files["view.skse"] = fixture(2, 1, view=(12.5, -6, 8.1))
        files["view-outside.skse"] = fixture(2, 1, view=(0, 0, 1001))
        files["markers.skse"] = fixture(2, 1, extra=[
            (20, "HiddenSlot" + str(i), "XPMSE.esp", 0.) for i in range(32)
        ] + [(20, "Another", "OtherPrivateOwner.esp", 0.5)])
        def sculpt(edited):
            rows = [[1, 100, -200, 300], [4, 0, 0, 20]] if edited else [[1, 100, 0, 300], [3, 0, 0, 20]]
            look = {"morphs": {"custom": [{"name": "PrivateSlider", "value": 1 if edited else 0.125}],
                               "sculptDivisor": 10000,
                               "sculpt": [{"host": "PrivateHead.tri", "vertices": 6, "data": rows},
                                          {"host": "B.tri" if edited else "A.tri", "vertices": 6,
                                           "data": [[0, 0, 0, 1]]}]}}
            return fixture(2, 1, player=look)

        files["unmodified.skse"] = sculpt(False)
        files["edited.skse"] = sculpt(True)
        files["paint.skse"] = fixture(2, 1, player={"ormOverlays": True, "overrides": [
            {"node": node + " [Ovl0]", "values": [
                {"key": 9, "type": 2, "index": 0, "data": "Overlays/Private" + node + ".dds"},
                {"key": 8, "type": 4, "index": -1, "data": alpha / 255}]}
            for node, alpha in (("Body", 105), ("Hands", 108), ("Feet", 0))]})
        log = "Loading plugin list:\n\t(0 -> 0)\tSkyrim.esm\n\t(2 -> 4)\tTest.esp\n\t(1040385 -> 1040386)\tSmall.esl\n"
        files["skse64.log"] = log.encode()
        for name, data in files.items():
            (root / name).write_bytes(data)
        times = {p.name: p.stat().st_mtime_ns for p in root.iterdir()}

        def call(*args, code=0, stdin=""):
            result = subprocess.run([str(executable), *args], cwd=root, input=stdin, text=True,
                                    capture_output=True, timeout=30)
            assert result.returncode == code, (args, result.returncode, result.stdout, result.stderr)
            return result.stdout

        before, after = "before.skse", "after.skse"
        same = call(before, "--compare-to", before)
        assert "3 identical, 0 changed, 0 absent" in same and "1 identical, 0 changed, 0 absent" in same
        report = call(before, "--compare-to", after, "--female")
        for text in ("1 full and 1 light slots changed", "2 distinct translated IDs", "2 identical, 0 changed, 1 absent",
                     "Player differences: 0", "Other OClothe body removed = 1", "Other OBody body added = 1",
                     "Other XPMSE #30 removed = 1", "Other populated morph names cleared = 1",
                     "Other empty morph names removed = 1", "stable across an in-memory save"):
            assert text in report, report
        view = call("view.skse", "--compare-to", before)
        assert "6 ORMB records stable" in view and "Editor offsets changed" in view, view
        assert "Horizontal 12.5, Distance -6, Height 8.1" in view and "Player differences: 0" in view
        assert "Editor offsets changed" not in call("view.skse", "--compare-to", "view.skse")
        assert "Editor offsets" not in same
        paint = call("paint.skse", "--compare-to", "paint.skse", "--female")
        assert paint.count("eligible for early restore with default settings: 2.") == 2, paint
        assert "Private" not in paint and "Player paint slots" not in same
        call("view-outside.skse", code=1)
        markers = call(before, "--compare-to", "markers.skse")
        assert "Player XPMSE.esp body added = 32" in markers, markers
        assert "Player XPMSE.esp body added at zero = 32" in markers, markers
        assert "Player OBody body retained = 1" in markers, markers
        assert "Player unclassified body added = 1" in markers, markers
        assert "Player unclassified body added at zero" not in markers
        assert "HiddenSlot" not in markers and "OtherPrivateOwner" not in markers
        reverse = call("markers.skse", "--compare-to", before)
        assert "Player XPMSE.esp body removed at zero = 32" in reverse, reverse
        assert "33 absent (32 zero)" in reverse, reverse
        diff = call("unmodified.skse", "--compare-to", "edited.skse")
        for text in ("2 sculpt hosts, 3 vertex offsets, 1 custom sliders",
                     "Player sculpt host added = 1", "Player sculpt host removed = 1",
                     "Player sculpt vertex added = 2", "Player sculpt vertex removed = 2",
                     "Player sculpt vertex modified = 1", "Player custom slider modified = 1"):
            assert text in diff, diff
        assert "PrivateHead" not in diff and "PrivateSlider" not in diff
        same_face = call("edited.skse", "--compare-to", "edited.skse")
        assert "Player sculpt vertex" not in same_face and "Player differences: 0" in same_face
        assert "1 missing" in call(before, "--map-to", "missing.skse", code=2)
        assert "2 distinct translated IDs" in call(before, "--map-to", after)
        direct = call(before, "--map-log", "skse64.log")
        assert "2 distinct translated IDs" in direct and direct == call(before, "--map-log", "-", stdin=log)
        call(before, "--map-log", "-", stdin=log.split("Small.esl")[0], code=1)
        call(before, "--compare-to", "incomplete.skse", code=1)
        call("trailing.skse", code=1)
        assert {p.name: p.read_bytes() for p in root.iterdir()} == files
        assert times == {p.name: p.stat().st_mtime_ns for p in root.iterdir()}


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("Run without -O for verification")
    exercise(Path(sys.argv[1]).resolve())
