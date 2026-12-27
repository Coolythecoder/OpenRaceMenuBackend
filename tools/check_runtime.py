"""Read-only Address Library and direct relocation checks for the backend and pinned preview companion."""
import argparse
from pathlib import Path
import re
import struct

RUNTIMES = ((1, 6, 640, 0), (1, 6, 659, 0), (1, 6, 1170, 0), (1, 6, 1179, 0), (1, 7, 104, 0))
ROOT = Path(__file__).resolve().parents[1]
MAX_BYTES = 64 << 20


class Cursor:
    def __init__(self, data):
        self.data = data
        self.pos = 0

    def read(self, count):
        end = self.pos + count
        if end > len(self.data):
            raise ValueError('Truncated Address Library')
        raw = self.data[self.pos:end]
        self.pos = end
        return raw

    def number(self, count=4):
        return int.from_bytes(self.read(count), 'little')

    def delta(self, mode, previous):
        if mode > 7:
            raise ValueError('Unknown delta encoding')
        if mode == 1:
            return previous + 1
        size = (8, 0, 1, 1, 2, 2, 2, 4)[mode]
        value = self.number(size)
        if mode in (2, 4):
            return previous + value
        if mode in (3, 5):
            return previous - value
        return value


def resolve(data, version, required):
    if len(data) > MAX_BYTES:
        raise ValueError('Address Library exceeds maximum test size')
    src = Cursor(data)
    fmt = src.number()
    if fmt != (5 if version[1] == 7 else 2):
        raise ValueError('Unexpected library format for runtime')
    if struct.unpack('<4I', src.read(16)) != version:
        raise ValueError('Runtime and library versions differ')
    size = 64 if fmt == 5 else src.number()
    if size > 256 or src.read(size).split(b'\0', 1)[0].lower() != b'skyrimse.exe':
        raise ValueError('Wrong game image')
    if src.number() != 8 or (fmt == 5 and src.number() != 0):
        raise ValueError('Unsupported pointer size or data layout')
    count = src.number()
    if not count or count > 4000000:
        raise ValueError('Invalid address count')
    if fmt == 5:
        if len(data) != src.pos + count * 4:
            raise ValueError('Incorrect dense table length')
        hits = {key: struct.unpack_from('<I', data, src.pos + 4*key)[0]
                for key in required if 0 <= key < count}
    else:
        key = offset = 0
        hits = {}
        for _ in range(count):
            code = src.number(1)
            key = src.delta(code & 15, key)
            scale = 8 if code & 0x80 else 1
            offset = src.delta((code >> 4) & 7, offset // scale) * scale
            if not (0 <= key < 1 << 64 and 0 <= offset < 1 << 64):
                raise ValueError('Invalid delta result')
            if key in required:
                if key in hits:
                    raise ValueError('Duplicate requested address ID')
                hits[key] = offset
        if src.pos != len(data):
            raise ValueError('Extra bytes after compressed table')
    return {key: offset for key, offset in hits.items() if 0 < offset < 0xffffffff}


def direct_ids(folder):
    files = (p for p in folder.rglob('*') if p.suffix in ('.cpp', '.h', '.hpp'))
    return {int(value) for path in files
            for value in re.findall(r'\bREL::ID\s*\(\s*(\d+)\s*\)', path.read_text(encoding='utf-8-sig'))}


def required_for(version, backend, frontend):
    # The preview renderer changed texture registration in 1.6.1130.
    texture = 443440 if version >= (1, 6, 1130, 0) else 82317
    # Check selected CommonLib lookups for the console, script and actor paths.
    # CommonLib material constructors and the overlay type checks.
    lighting = {106711, 106728, 106740, 106752, 106762, 106772, 106784, 106794,
                106802, 106825, 106832}
    shader_types = {410523, 410644, 414563, 414675, 414781}
    return backend | frontend | lighting | shader_types | {texture, 52269, 365650, 21910, 37925, 104484}


def audit(folder, frontend, runtimes=RUNTIMES, root=ROOT):
    backend = direct_ids(root / 'src')
    preview = direct_ids(frontend)
    if not {27044, 70717, 52409, 106510, 106507, 70324, 70325} <= backend or not {71014, 71016, 401743} <= preview:
        raise ValueError('Expected backend and native preview source trees')
    failures = []
    for runtime in runtimes:
        suffix = '-'.join(map(str, runtime))
        file = folder / ('versionlib-' + suffix + '.bin')
        name = '.'.join(map(str, runtime[:3]))
        if not file.is_file():
            failures.append(f'{name} missing library')
            continue
        if file.stat().st_size > MAX_BYTES:
            raise ValueError('Address Library is too large')
        required = required_for(runtime, backend, preview)
        matches = resolve(file.read_bytes(), runtime, required)
        missing = required - matches.keys()
        if missing:
            failures.append(f'{name} missing IDs {sorted(missing)}')
        print(f'{name} resolved {len(matches)}/{len(required)} direct and selected supporting IDs')
    if failures:
        raise ValueError(', '.join(failures))
    print('Library presence only. No game launched or ABI behavior inferred.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path, help='Folder containing versionlib-*.bin')
    parser.add_argument('--frontend', type=Path, default=ROOT / 'build/plugin/_deps/openrm_frontend-src/source/native/previews')
    parser.add_argument('--runtime', action='append', help='Optional runtime in 1.6.640 format. May be repeated.')
    args = parser.parse_args()
    versions = [tuple(map(int, v.split('.'))) + (0,) for v in args.runtime] if args.runtime else RUNTIMES
    if any(len(v) != 4 or v[0] != 1 or v < (1, 6, 640, 0) or v[1] > 7 for v in versions):
        parser.error('Expected a supported AE runtime with three numbers')
    audit(args.folder, args.frontend, versions)
