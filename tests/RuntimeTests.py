"""Synthetic dense and delta Address Library checks with no installed game."""
from pathlib import Path
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from check_runtime import required_for, resolve


def invalid(data, version):
    try:
        resolve(data, version, {1})
    except ValueError:
        return
    raise AssertionError('Invalid library accepted')


def run():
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
    assert required_for(new, {702}, {901}) == {702, 901, 443440, 52269, 365650, 21910, 37925, 104484,
                                                106711, 106728, 106740, 106752, 106762, 106772, 106784,
                                                106794, 106802, 106825, 106832,
                                                410523, 410644, 414563, 414675, 414781}
    assert 82317 in required_for(old, set(), set())
    assert 443440 in required_for((1, 6, 1130, 0), set(), set())
    for data, version in ((dense, new), (packed, old)):
        for last in range(len(data)):
            invalid(data[:last], version)
        invalid(data + b'x', version)
        invalid(data.replace(b'Skyrim', b'Editor'), version)
        invalid(data, (1, 6, 1179, 0))
    invalid(delta(b'\x18'), old)
    invalid(delta(b'\x13\x02'), old)
    invalid(delta(b'\x11', b'\x12\0'), old)
    print('Dense and delta ID decoding, runtime branches and invalid library cases passed')


if __name__ == '__main__':
    run()
