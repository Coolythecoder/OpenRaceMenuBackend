"""Check the experimental VR companion against its CSV and optional local game capture."""
from pathlib import Path
import argparse
import hashlib
import struct

from check_runtime import SE, ROOT, backend_pairs, preview_ids, required_for

LIBRARY = '910679f6b2a276385bfb3b67b31f7fa2d76b53915d7e752abfa757f1af477a18'
MOVIE = {80244, 80245, 80222, 80268, 80233, 80214, 80218, 80265, 80248,
         517043, 524907, 524728, 80295, 82382, 82383}
SLOTS = ((0x173F2C8, 6, 0x52EDE0), (0x173F328, 1, 0x8E0AC0))


def addresses(csv, previews):
    if len(csv) != 386219 or hashlib.sha256(csv).hexdigest() != LIBRARY:
        raise ValueError('Expected the original VR Address Library 0.328.0 CSV')
    pairs = backend_pairs(ROOT / 'src')
    ids = required_for(SE, {se for se, _ in pairs}, preview_ids(previews, True)) | MOVIE
    table = {int(key): int(offset, 16) for key, offset in
             (line.split(b',') for line in csv.splitlines()[2:]) if int(key) in ids}
    if ids != table.keys() or len(set(table.values())) != len(ids):
        raise ValueError('Missing or ambiguous VR address')
    for key, offset in table.items():
        low, high = (0x1000, 0x157E55C) if key < 500000 else (0x1E6D000, 0x36F3528)
        if not low <= offset < high:
            raise ValueError(f'Unexpected image section for VR ID {key}')
    return table


def inspect_dump(read, table):
    """Use the module list, memory map, two menu slots and x64 unwind metadata only.

    read(offset, size) reads exactly size bytes relative to the start of the
    SkyrimVR minidump. The module's actual load address cancels out below.
    """
    signature, _, count, directory = struct.unpack('<4sIII', read(0, 16))
    if signature != b'MDMP' or not 1 <= count <= 128:
        raise ValueError('Invalid minidump directory')
    streams = {kind: (size, off) for kind, size, off in
               struct.iter_unpack('<III', read(directory, 12 * count))}
    if not {4, 9} <= streams.keys() or streams[4][0] < 112:
        raise ValueError('Expected module list and full memory map')
    modules, base, size, _, stamp = struct.unpack('<IQIII', read(streams[4][1], 24))
    if not modules or not base or (size, stamp) != (0x3959000, 0x5AEADAA0):
        raise ValueError('Expected SkyrimVR 1.4.15 as the main image')
    length, off = streams[9]
    if not 32 <= length <= 4 << 20:
        raise ValueError('Invalid memory map size')
    memory = read(off, length)
    segments, start = struct.unpack_from('<QQ', memory)
    if 16 + 16 * segments != length:
        raise ValueError('Invalid memory descriptor count')
    regions = []
    for address, length in struct.iter_unpack('<QQ', memory[16:]):
        if base <= address < base + size:
            regions.append((address - base, length, start))
        start += length

    def at(rva, n):
        for first, length, file_offset in regions:
            if first <= rva and rva + n <= first + length:
                return read(file_offset + rva - first, n)
        raise ValueError(f'Capture lacks image metadata at {rva:#x}')

    for vtable, slot, target in SLOTS:
        if int.from_bytes(at(vtable + 8 * slot, 8), 'little') != base + target:
            raise ValueError(f'Unexpected RaceSexMenu entry at {vtable:#x} slot {slot}')
    starts = {begin for begin, end, _ in struct.iter_unpack('<III', at(0x36F4000, 1421400))
              if begin < end <= size}
    # Two leaf functions have no x64 unwind record in either supplied capture.
    for key, offset in table.items():
        if key < 500000 and key not in {80214, 99865} and offset not in starts:
            raise ValueError(f'No function start at VR ID {key}')
    if SLOTS[1][2] not in starts:
        raise ValueError('No CanProcess function start')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('csv', type=Path)
    parser.add_argument('--frontend', type=Path, default=ROOT / 'build/plugin-vr/vr-native/previews')
    parser.add_argument('--dump', type=Path, help='Local, extracted SkyrimVR full .dmp')
    args = parser.parse_args()
    with args.csv.open('rb') as source:
        verified = addresses(source.read(386220), args.frontend)
    print(f'{len(verified)} VR IDs resolved in the expected sections')
    if args.dump:
        with args.dump.open('rb') as dump:
            def read_exact(offset, size):
                dump.seek(offset)
                data = dump.read(size)
                if len(data) != size:
                    raise ValueError('Truncated dump')
                return data

            inspect_dump(read_exact, verified)
        print('Both RaceSexMenu slots and expected unwind entries matched')
    print('Static checks only. No gameplay behavior inferred.')
