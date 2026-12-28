"""Synthetic dense and delta Address Library checks with no installed game."""
from pathlib import Path
import struct
import sys
from tempfile import TemporaryDirectory

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from check_runtime import audit, preview_ids, required_for, resolve


def invalid(data, version):
    try:
        resolve(data, version, {1})
    except ValueError:
        return
    raise AssertionError('Invalid library accepted')


def check_se_audit():
    # Use the real backend sources and a library containing only the SE IDs.
    # An AE-only lookup in either preview path must fail even if other IDs match.
    se = (1, 5, 97, 0)
    backend = {26458, 69335, 51534, 68971, 68972, 99862, 99865}
    ids = backend | {69636, 69638, 80215, 80262, 80294, 51420, 501797, 21425, 36901, 97746, 516573, 67844,
                     100004, 100021, 100033, 100045, 100055, 100065, 100077, 100087,
                     100095, 100118, 100125, 523943, 524063, 527634, 527752, 527834}
    header = struct.pack('<6I12sII', 1, *se, 12, b'SkyrimSE.exe', 8, len(ids))
    with TemporaryDirectory() as temp:
        folder = Path(temp)
        library = folder / 'version-1-5-97-0.bin'
        library.write_bytes(header + b''.join(struct.pack('<BII', 0x77, key, 8*key) for key in sorted(ids)))
        preview = folder / 'preview.cpp'
        pinned = (71014, 71016, 401743, 14642, 19544, 15443, 15676, 24731, 24732, 15678)
        preview.write_text('MESSAGE_BOX_ID = 52269; REL::ID(newer ? 443440 : 82317);\n' +
                           ''.join(f'REL::ID({key});\n' for key in pinned))
        assert preview_ids(folder, False) == set(pinned)
        assert required_for(se, backend, preview_ids(folder, True)) == ids
        audit(folder, folder, (se,))
        adapted = 'MESSAGE_BOX_ID = 51420; REL::ID(69636); REL::ID(69638); REL::ID(80294);'
        preview.write_text(adapted)
        assert required_for(se, backend, preview_ids(folder, True)) == ids
        audit(folder, folder, (se,))
        for unsafe in (adapted + ' REL::ID(401743);', adapted.replace('51420', '52269'),
                       adapted.replace('80294', '82317')):
            preview.write_text(unsafe)
            try:
                audit(folder, folder, (se,))
            except ValueError:
                continue
            raise AssertionError('AE preview relocation accepted for SE')


def run():
    se = (1, 5, 97, 0)
    new = (1, 7, 104, 0)
    old = (1, 6, 640, 0)
    name = b'SkyrimSE.exe'
    dense = struct.pack('<5I64s3I', 5, *new, name, 8, 0, 4)
    dense += struct.pack('<4I', 0, 64, 0xffffffff, 96)
    assert resolve(dense, new, {0, 1, 2, 3, 4}) == {1: 64, 3: 96}

    def delta(*chunks):
        return (struct.pack('<6I12sII', 2, *old, len(name), name, 8, len(chunks))
                + b''.join(chunks))

    packed = delta(struct.pack('<BQQ', 0, 10, 800), bytes([0x91]),
                   bytes([0x22, 4, 13]), bytes([0x33, 2, 1]),
                   struct.pack('<BHH', 0x44, 501, 600),
                   struct.pack('<BHH', 0x55, 2, 400),
                   struct.pack('<BHH', 0x66, 40, 70),
                   struct.pack('<BII', 0xf7, 100000, 200000))
    expected = {10: 800, 11: 808, 15: 821, 13: 820, 514: 1420, 512: 1020, 40: 70, 100000: 1600000}
    assert resolve(packed, old, set(expected)) == expected
    # Formats 1 and 2 share compression but cannot be used interchangeably.
    legacy = struct.pack('<5I', 1, *se) + packed[20:]
    assert resolve(legacy, se, set(expected)) == expected
    invalid(struct.pack('<I', 2) + legacy[4:], se)
    invalid(struct.pack('<I', 1) + packed[4:], old)
    unsupported = (1, 5, 80, 0)
    invalid(struct.pack('<5I', 1, *unsupported) + packed[20:], unsupported)
    assert required_for(new, {702}, {901}) == {702, 901, 82238, 82286, 443440, 52269, 365650, 21910, 37925, 104484, 402775, 443410,
                                                106711, 106728, 106740, 106752, 106762, 106772, 106784,
                                                106794, 106802, 106825, 106832,
                                                410523, 410644, 414563, 414675, 414781}
    assert {82317, 69188, 402775, 82238, 82286} <= required_for(old, set(), set())
    assert 443440 in required_for((1, 6, 1130, 0), set(), set())
    for data, version in ((dense, new), (packed, old), (legacy, se)):
        for last in range(len(data)):
            invalid(data[:last], version)
        invalid(data + b'x', version)
        invalid(data.replace(b'Skyrim', b'Editor'), version)
        invalid(data, (1, 6, 1179, 0))
    invalid(delta(b'\x18'), old)
    invalid(delta(b'\x13\x02'), old)
    invalid(delta(b'\x11', b'\x12\0'), old)
    check_se_audit()
    print('Dense and delta ID decoding, runtime branches and invalid library cases passed')


if __name__ == '__main__':
    run()
