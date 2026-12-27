"""Parse and validate the optional masters independently of their writer."""
from io import BytesIO
from pathlib import Path
from struct import unpack
import sys
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
from masters import archive
from papyrus import Script


def word(reader):
    return unpack("<H", reader.read(2))[0]


def number(payload):
    return unpack("<I", payload)[0]


def fields(payload):
    result = {}
    data = BytesIO(payload)
    while data.tell() < len(payload):
        kind = data.read(4).decode()
        size = word(data)
        assert kind not in result
        result[kind] = data.read(size)
        assert len(result[kind]) == size
    return result


def record(reader, expected):
    kind, size, flags, form, _, version, _ = unpack("<4sIIIIHH", reader.read(24))
    assert kind == expected and flags == 0 and version == 44
    body = reader.read(size)
    assert len(body) == size
    return form, fields(body)


def inspect(raw):
    data = BytesIO(raw)
    form, header = record(data, b"TES4")
    assert not form and header["MAST"] == b"Skyrim.esm\0" and header["DATA"] == bytes(8)
    version, total, first = unpack("<fII", header["HEDR"])
    assert 1.69 < version < 1.71 and number(header["INTV"]) == 1
    records = {}
    while data.tell() < len(raw):
        start = data.tell()
        tag, size, kind, group, _, _ = unpack("<4sI4sIII", data.read(24))
        assert tag == b"GRUP" and size >= 48 and group == 0
        form, body = record(data, kind)
        assert form >> 24 == 1 and 0x800 <= form & 0xffffff < first
        assert form not in records and data.tell() == start+size
        records[form] = (kind, body)
    assert total == 2*len(records)
    assert first == (0x806 if 0x1000800 in records else 0x803)
    return records


def attached(reader):
    assert (word(reader), word(reader), word(reader)) == (5, 2, 1)
    script = reader.read(word(reader)).decode()
    assert reader.read(3) == bytes(3)
    return script


def check(esp, name, seq, scripts=None):
    records = inspect(esp)
    main = name == "RaceMenu"
    quest = 0x1000800 if main else 0x1000801
    alias = int(main)
    expected = {quest: (b"QUST", name)}
    if main:
        expected.update({0x1000801: (b"CLFM", "RaceMenuHairColor"), 0x1000803: (b"LIGH", "RaceMenuLight")})
        lamp = records[0x1000803][1]
        assert lamp["OBND"] == bytes(12) and unpack("<f", lamp["FNAM"]) == (1.0,)
        assert unpack("<iI4BI8f", lamp["DATA"]) == (
            -1, 256, 255, 255, 255, 0, 0, 1, 90, 1, 0, 0, 0, 0, 0)
        color = records[0x1000801][1]
        assert color["CNAM"] == bytes(4) and number(color["FNAM"]) == 1
        assert color["FULL"].endswith(b"\0")
    assert {form: (k, b["EDID"][:-1].decode()) for form, (k, b) in records.items()} == expected
    assert number(seq) == quest
    data = records[quest][1]
    assert unpack("<HBBfI", data["DNAM"]) == (0x111, 100 if main else 0, 255, 0, 0)
    assert number(data["FNAM"]) == 0 and number(data["VTCK"]) == 0
    assert not data["NEXT"] and not data["ALED"]
    assert number(data["ALFR"]) == 0x14 and number(data["ALST"]) == alias
    assert number(data["ANAM"]) == alias+1 and data["ALID"] == b"Player\0"
    vm = BytesIO(data["VMAD"])
    assert attached(vm) == name
    assert unpack("<BHHH", vm.read(7)) == (2, 0, 0, 1)
    assert unpack("<HHI", vm.read(8)) == (0, alias, quest)
    assert attached(vm) == "RaceMenuLoad" and vm.read() == b""
    if scripts:
        for script, parent in [(name, "racemenubase"), ("RaceMenuBase", "quest"), ("RaceMenuLoad", "referencealias")]:
            compiled = Script(scripts / (script + ".pex"))
            assert compiled.name == script.lower() and compiled.parent == parent
    return records


def test():
    raw = archive()
    assert raw == archive()
    scripts = Path(sys.argv[1]) if len(sys.argv) > 1 else None
    with zipfile.ZipFile(BytesIO(raw)) as contents:
        assert not contents.testzip()
        assert all(not item.endswith((".dll", ".bsa", ".pex")) for item in contents.namelist())
        for name in ("RaceMenu", "RaceMenuPlugin"):
            esp = contents.read(name + ".esp")
            seq = contents.read("SEQ/" + name + ".seq")
            check(esp, name, seq, scripts)
            damaged = [esp[:256], esp[:-1], esp.replace(b"RaceMenuLoad", b"BadAliasName"),
                       esp.replace(b"DNAM\x0c\0\x11", b"DNAM\x0c\0\x01"),
                       esp.replace(b"ALFR\x04\0\x14", b"ALFR\x04\0\x15")]
            if name == "RaceMenu":
                damaged += [esp.replace(b"DATA0\0\xff\xff\xff\xff\0\1", b"DATA0\0\xff\xff\xff\xff\x01\1"),
                            esp.replace(b"CNAM\x04\0\0", b"CNAM\x04\0\1")]
            for broken in damaged:
                try:
                    check(broken, name, seq)
                except (AssertionError, ValueError):
                    continue
                raise AssertionError("Accepted damaged master")
    print("Full ESP form IDs, player aliases, VMAD scripts and quest lists passed")


if __name__ == "__main__":
    test()
