"""Exercise the capture checker using only synthetic module and memory records."""
from pathlib import Path
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from check_vr import SLOTS, inspect_dump
from check_runtime import preview_ids


def reject(blocks, table):
    try:
        inspect_dump(lambda off, n: blocks[off][:n], table)
    except ValueError:
        return
    raise AssertionError('Invalid VR reference accepted')


def main(folder):
    assert preview_ids(folder, True) == {69636, 69638, 80294}
    hooks = (folder / 'src/Hooks.cpp').read_text(encoding='utf-8-sig')
    assert 'idx{ 0x6 }' in hooks
    for rva, slot, target in SLOTS:
        field = 'PostDisplay::idx' if slot == 6 else str(slot)
        assert f'0x{rva:X}, {field}, 0x{target:X}' in hooks

    # Use a relocated image and discontiguous ranges to catch absolute
    # address assumptions and confusion between file and virtual offsets.
    base = 0x7ff300000000
    pdata = 0x36f4000
    unwind = struct.pack('<III', SLOTS[1][2], SLOTS[1][2] + 16, 0).ljust(1421400, b'\0')
    blocks = {
        0: struct.pack('<4sIII', b'MDMP', 0, 2, 32),
        32: struct.pack('<6I', 4, 112, 64, 9, 48, 192),
        64: struct.pack('<IQIII', 1, base, 0x3959000, 0, 0x5AEADAA0),
        192: struct.pack('<6Q', 2, 256, base + 0x173f000, 4096, base + pdata, len(unwind)),
        4352: unwind
    }
    slots = [256 + rva - 0x173f000 + 8 * slot for rva, slot, _ in SLOTS]
    for off, (_, _, target) in zip(slots, SLOTS):
        blocks[off] = struct.pack('<Q', base + target)
    table = {123: SLOTS[1][2]}
    inspect_dump(lambda off, n: blocks[off][:n], table)
    for off in [0, 32, 64, 192, *slots, 4352]:
        reject({**blocks, off: bytes(len(blocks[off]))}, table)
    reject(blocks, {123: SLOTS[1][2] + 1})


if __name__ == '__main__':
    if not __debug__:
        raise RuntimeError('Run without -O')
    main(Path(sys.argv[1]))
