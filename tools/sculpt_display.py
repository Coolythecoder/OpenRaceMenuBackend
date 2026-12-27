"""Build the private, uncompressed DDS that Scaleform displays for Sculpt."""
import struct
import sys
from pathlib import Path


def display(size=1024):
    # DXGI_FORMAT_R8G8B8A8_UNORM, 1 level, one texture, 32-bit pitch.
    header = [124, 0x100F, size, size, size * 4, 0, 1] + [0] * 11
    header += [32, 0x41, 0, 32, 0xff, 0xff00, 0xff0000, 0xff000000]
    header += [0x1000, 0, 0, 0, 0]
    return b"DDS " + struct.pack("<31I", *header) + bytes(size * size * 4)


if __name__ == "__main__":
    Path(sys.argv[1]).write_bytes(display())
    if len(sys.argv) > 2:
        # A transparent resource for unused overlay nodes and live resets.
        Path(sys.argv[2]).write_bytes(display(4))
