"""Build independent full-index TES4 masters and start-game quest lists for the optional add-on."""
import argparse
import io
from pathlib import Path
import struct
import zipfile


def field(kind, payload=b""):
    return struct.pack("<4sH", kind.encode("ascii"), len(payload)) + payload


def label(kind, text):
    return field(kind, text.encode("ascii") + b"\0")


def uint(kind, value):
    return field(kind, struct.pack("<I", value))


def record(kind, form, body):
    return struct.pack("<4sIIIIHH", kind.encode("ascii"), len(body), 0, form, 0, 44, 0) + body


def group(kind, local, fields):
    body = record(kind, 0x01000000 | local, fields)
    return struct.pack("<4sI4sIII", b"GRUP", len(body)+24, kind.encode("ascii"), 0, 0, 0) + body


def script(name):
    # VMAD v5, object format 2. One attached Papyrus object without properties.
    payload = name.encode("ascii")
    return struct.pack("<4H", 5, 2, 1, len(payload)) + payload + struct.pack("<BH", 0, 0)


def quest(name, local, alias, priority):
    # After the quest object come the empty fragment section and the
    # alias object. Its form is the owning quest, not the forced reference.
    fragments = struct.pack("<BHHH", 2, 0, 0, 1)
    owner = struct.pack("<HHI", 0, alias, 0x01000000 | local)
    vmad = script(name) + fragments + owner + script("RaceMenuLoad")
    flags = 1 | 16 | 256  # enabled, starts enabled, run once
    data = struct.pack("<HBBfI", flags, priority, 255, 0.0, 0)
    player = (uint("ANAM", alias + 1) + uint("ALST", alias) + label("ALID", "Player") +
              uint("FNAM", 0) + uint("ALFR", 0x14) + uint("VTCK", 0) + field("ALED"))
    return group("QUST", local, label("EDID", name) + field("VMAD", vmad) + field("DNAM", data) +
                 field("NEXT") + player)


def light():
    # White point light with the preview radius used by the original quest.
    settings = struct.pack("<iI4BI8f", -1, 256, 255, 255, 255, 0, 0, 1, 90, 1, 0, 0, 0, 0, 0)
    return group("LIGH", 0x803, label("EDID", "RaceMenuLight") + field("OBND", bytes(12)) +
                 field("DATA", settings) + field("FNAM", struct.pack("<f", 1)))


def color():
    return group("CLFM", 0x801, label("EDID", "RaceMenuHairColor") + label("FULL", "Custom hair color") +
                 field("CNAM", bytes(4)) + uint("FNAM", 1))


def plugin(groups, next_id):
    header = (field("HEDR", struct.pack("<fII", 1.7, len(groups)*2, next_id)) +
              label("CNAM", "OpenRaceMenuBackend") +
              label("SNAM", "Independent compatibility records for OpenRaceMenuBackend.") +
              label("MAST", "Skyrim.esm") + field("DATA", bytes(8)) + uint("INTV", 1))
    return record("TES4", 0, header) + b"".join(groups)


def files():
    return {
        "RaceMenu.esp": plugin([light(), quest("RaceMenu", 0x800, 1, 100), color()], 0x806),
        "RaceMenuPlugin.esp": plugin([quest("RaceMenuPlugin", 0x801, 0, 0)], 0x803),
        "SEQ/RaceMenu.seq": struct.pack("<I", 0x01000800),
        "SEQ/RaceMenuPlugin.seq": struct.pack("<I", 0x01000801),
    }


def archive():
    result = io.BytesIO()
    folder = Path(__file__).resolve().parent.parent
    payload = files()
    payload["docs/OpenRaceMenuBackend/Masters/LICENSE"] = (folder / "LICENSE").read_bytes()
    payload["docs/OpenRaceMenuBackend/Masters/README.md"] = (folder / "tools/MASTERS.md").read_bytes()
    with zipfile.ZipFile(result, mode="w") as target:
        for name, data in payload.items():
            info = zipfile.ZipInfo(name)
            info.compress_type = zipfile.ZIP_DEFLATED
            info.create_system = 3
            info.external_attr = 0o100644 << 16
            target.writestr(info, data)
    return result.getvalue()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="Output ZIP for a mod manager")
    output = parser.parse_args().output
    if output.suffix.lower() != ".zip":
        parser.error("Use a ZIP destination")
    output.write_bytes(archive())
