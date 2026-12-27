"""Check the distinction between all NIF children and the actual BODYTRI targets."""
from pathlib import Path
from tempfile import TemporaryDirectory
import struct
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from inspect_body_meshes import attribute_summary, skin_partition
from check_body_assets import bindings, classify, classify_routes, mesh_path, FormatError


def fixture(names):
    output = bytearray(b'PIRT' + struct.pack('<H', len(names)))
    for name in names:
        output.extend(bytes([len(name)]) + name + b'\1\0\5Width')
        output.extend(struct.pack('<fHHhhh', .125, 1, 0, 1, 2, 3))
    return output


def check_routes(executable, tmp):
    root = Path(tmp)
    folder = root / "meshes"
    folder.mkdir()
    # The reader follows actual node and shape extra-data references. An
    # unused resource block must never participate in the selection.
    node = struct.pack("<II", 0, 0) + bytes(64) + struct.pack("<III", 2, 1, 2)
    blocks = [("NiNode", node), ("BSTriShape", struct.pack("<III", 0, 1, 3)),
              ("BSTriShape", struct.pack("<III", 0, 1, 4))] + [("NiStringExtraData", b"")] * 3
    gloves, hands = (folder / name for name in ("gloves.tri", "1stpersongloves.tri"))
    gloves.write_bytes(fixture([b"Gauntlet", b"Hand"]))
    hands.write_bytes(fixture([b"Hand"]))
    metadata = {"roots": [0], "shapes": [{"block": 1}, {"block": 2}],
                "string_extra_data": [{"block": i, "name": "BODYTRI", "value": name}
                                      for i, name in enumerate((gloves.name, hands.name, "missing.tri"), 3)]}
    read = lambda view: bindings(executable, blocks, metadata, root, None, view)
    assert read("unknown") == [gloves, hands]
    shapes = [{"shape": name, "passed": True, "result": "PASS"} for name in ("Gauntlet", "Hand")]
    assert classify_routes(executable, [gloves, hands], shapes)
    assert not classify_routes(executable, [hands, gloves], shapes)
    blocks[1] = "BSTriShape", struct.pack("<IIII", 0, 2, 5, 3)
    assert read("third") == [gloves, hands]
    blocks[1] = "BSTriShape", struct.pack("<IIII", 0, 2, 4, 3)
    assert read("first") == [hands, hands] and read("third") == [gloves, hands]
    try:
        read("unknown")
    except FormatError:
        pass
    else:
        raise AssertionError("Guessed perspective")
    for path in ("", "../missing.tri", "Data/../../wrong.tri", "C:/missing.tri", "/missing.tri", "data", "wrong.nif"):
        try:
            mesh_path(path, root, None)
        except FormatError:
            continue
        raise AssertionError("Accepted invalid path")
    for invalid in ("1\n0 0", "8193\n", "1\n-1 17", "1\n-1 1 1 \"../a.tri\"", "1\n-1 0\njunk"):
        proc = subprocess.run([str(executable), "--bindings", "unknown"], input=invalid,
                              capture_output=True, text=True, timeout=10)
        assert proc.returncode == 1


def check_partition_layouts():
    def invalid(call):
        try:
            call()
        except FormatError:
            return
        raise AssertionError("Invalid partition accepted")

    def stream(half):
        words = 2 if half else 4
        desc = (0x43 << 44) | ((words + 1) << 28) | (words << 8) | (words + 4)
        row = struct.pack("<4e" if half else "<4f", 1, -2, 3.5, 4) + struct.pack("<2e", 0.5, -0.5) + bytes(12)
        return row, desc

    half, packed = stream(True)
    full, desc = stream(False)
    small = attribute_summary(half, len(half), packed)
    wide = attribute_summary(full, len(full), desc)
    assert small["positions_sha256"] == wide["positions_sha256"]
    assert small["uv_order_sha256"] == wide["uv_order_sha256"]
    invalid(lambda: attribute_summary(half, len(half), packed | (1024 << 44)))
    invalid(lambda: attribute_summary(half, len(half), packed ^ (1 << 28)))
    invalid(lambda: attribute_summary(b"\0\x7c" + half[2:], len(half), packed))
    invalid(lambda: attribute_summary(full, len(full), desc | 64))
    invalid(lambda: attribute_summary(full, len(full), desc ^ (1 << 44), bytes(16)))

    # Local strip indices map to global SSE vertices. Winding reverses on
    # every second face. The parser checks the redundant triangle copy.
    def part(run=(0, 1, 2, 3), ids=(2, 0, 3, 1), faces=(2, 0, 3, 3, 0, 1), present=True):
        head = struct.pack("<IIIQ", 1, 4 * len(half), len(half), packed) + half * 4
        meta = struct.pack("<5HB4HBHB", 4, 2, 0, 1, 4, 1, *ids, 0, len(run), present)
        indices = struct.pack(f"<{len(run)}H", *run) if present else b""
        return head + meta + indices + struct.pack("<BBBQ6H", 0, 0, 1, packed, *faces)

    actual = bytearray()
    info = skin_partition(part(), actual)
    assert info["vertices"] == 4 and info["triangles"] == 2
    assert actual == struct.pack("<6H", 2, 0, 3, 3, 0, 1)
    assert skin_partition(part(run=(2, 0, 3, 1))) == info
    for bad in [part(run=(0, 1)), part(run=(0, 1, 2, 4)), part(present=False),
                part(faces=(2, 0, 3, 0, 3, 1)), part()[:-2], part(ids=(4, 0, 3, 1))]:
        invalid(lambda: skin_partition(bad))
    invalid(lambda: skin_partition(bytes(4)))


def run(executable):
    check_partition_layouts()
    def target(name):
        return {'shape': name, 'passed': True, 'result': 'PASS'}

    with TemporaryDirectory() as tmp:
        check_routes(executable, tmp)
        file = Path(tmp) / 'example.tri'
        file.write_bytes(fixture([b'Hood']))
        rigid = {'shape': 'Cover', 'passed': False, 'result': 'FAIL: No unambiguous TRI shape match'}
        shape = target('Hood')
        assert classify(executable, file, [rigid, shape]) and not rigid['tri_target'] and shape['tri_target']
        assert not rigid['passed']
        assert not classify(executable, file, [dict(rigid, result='FAIL: Broken stream'), shape])
        assert not classify(executable, file, [dict(shape, passed=False)])
        for batch in [[], [rigid], [shape, target('HOOD')]]:
            try:
                classify(executable, file, batch)
            except FormatError:
                continue
            raise AssertionError('Empty, missing or duplicate target accepted')
        file.write_bytes(fixture([b'Hood', b'Body']))
        assert classify(executable, file, [shape, rigid, target('body')])
        try:
            classify(executable, file, [shape, rigid])
        except FormatError:
            return
        raise AssertionError('Missed a TRI target')


if __name__ == '__main__':
    if not __debug__:
        raise RuntimeError('Run without -O for verification')
    run(Path(sys.argv[1]).resolve())
