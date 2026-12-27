"""Read selected entries from Skyrim SE BSA v105 files. No extraction or installation."""
from pathlib import Path
import io
import struct


def _read(stream, length):
    raw = stream.read(length)
    if len(raw) != length:
        raise ValueError('Truncated archive')
    return raw


def _decode(raw, limit):
    if len(raw) < 4:
        raise ValueError('Missing uncompressed length')
    size, = struct.unpack_from('<I', raw)
    if size > limit:
        raise ValueError('Expanded entry exceeds limit')
    try:
        from lz4.frame import LZ4FrameDecompressor
    except ImportError as exc:
        raise ValueError('Install the Python lz4 package to inspect compressed BSA entries') from exc
    frame = LZ4FrameDecompressor()
    data = frame.decompress(raw[4:], max_length=size+1)
    if len(data) != size or not frame.eof or frame.unused_data:
        raise ValueError('Invalid LZ4 frame or entry length')
    return data


def entries(source, accept, *, limit=16 << 20):
    """Yield (normalized virtual path, bytes) for matching records in directory order."""
    with (io.BytesIO(source) if isinstance(source, bytes) else Path(source).open('rb')) as stream:
        length = stream.seek(0, 2)
        stream.seek(0)
        tag, ver, offset, flags, dirs, files, dir_len, name_len, _ = struct.unpack('<4s8I', _read(stream, 36))
        if tag != b'BSA\0' or ver != 105 or flags & 3 != 3 or offset < 36:
            raise ValueError('Expected a named Skyrim SE BSA v105 archive')
        minimum = offset + dirs * 25 + files * 16 + dir_len + name_len
        if (dirs > 100000 or files > 1000000 or minimum > length or
                name_len > 64 << 20 or dir_len > 32 << 20):
            raise ValueError('Invalid archive directory sizes')
        stream.seek(offset)
        groups = [struct.unpack('<QIIQ', _read(stream, 24))[1] for _ in range(dirs)]
        if sum(groups) != files:
            raise ValueError('Inconsistent file count')
        rows = []
        for count in groups:
            folder = _read(stream, _read(stream, 1)[0])
            if not folder.endswith(b'\0'):
                raise ValueError('Unterminated folder name')
            path = folder[:-1].decode('cp1252', errors='replace').lower()
            for _ in range(count):
                _, bits, pos = struct.unpack('<QII', _read(stream, 16))
                size = bits & 0x3fffffff
                if pos + size > length:
                    raise ValueError('Entry extends past archive')
                rows.append((path, pos, size, bool(flags & 4) ^ bool(bits & 0x40000000)))
        # A few stock archives include zero padding in the declared name
        # table. Consume exactly one non-empty name per file before padding.
        names = _read(stream, name_len).split(b'\0', files)
        if (len(names) != files + 1 or len(names[-1]) > 15 or
                any(names[-1]) or not all(names[:-1])):
            raise ValueError('Invalid filename table')
        first = stream.tell()
        for (folder, pos, size, compressed), item in zip(rows, names):
            full = (folder + '\\' + item.decode('cp1252', errors='replace').lower()).lstrip('\\')
            if not accept(full):
                continue
            if pos < first or size > limit + (limit >> 7) + 512:
                raise ValueError('Entry offset or length outside limits')
            stream.seek(pos)
            raw = _read(stream, size)
            if flags & 0x100:
                if not raw or 1 + raw[0] > size:
                    raise ValueError('Truncated embedded file name')
                raw = raw[1 + raw[0]:]
            if compressed:
                raw = _decode(raw, limit)
            if len(raw) > limit:
                raise ValueError('Entry exceeds limit')
            yield full, raw
