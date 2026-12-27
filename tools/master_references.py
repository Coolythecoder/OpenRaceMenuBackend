"""Read-only checks for consumers of the two optional full-index ESPs.

Check explicit references in record headers, form lists and Skyrim VMAD v5.
Other subrecords and script code are outside this check. The upper byte of an
on-disk FormID indexes the file's own MAST list, not the active load order.
Layout reference https://github.com/TES5Edit/TES5Edit/blob/dev-4.1.6/Core/wbDefinitionsTES5.pas
"""
from dataclasses import dataclass
import struct
import zlib


# Local ID -> (record signature, supported quest aliases).
FORMS = {
    "racemenu.esp": {0x800: (b"QUST", {1}), 0x801: (b"CLFM", set()), 0x803: (b"LIGH", set())},
    "racemenuplugin.esp": {0x801: (b"QUST", {0})},
}
LIMIT = 32 << 20


@dataclass(frozen=True)
class Reference:
    master: str
    local: int
    alias: int
    source: str


def issue(ref):
    target = FORMS[ref.master].get(ref.local)
    if not target:
        return "no such local form"
    kind, aliases = target
    if ref.source.startswith("override ") and ref.source.removeprefix("override ") != kind.decode("ascii"):
        return "wrong override type, expected " + kind.decode("ascii")
    if ref.alias != -1 and ref.alias not in aliases:
        return f"no such alias {ref.alias}"
    return None


class Reader:
    def __init__(self, raw):
        self.data = memoryview(raw)
        self.pos = 0

    def take(self, size):
        end = self.pos + size
        if end > len(self.data):
            raise ValueError("truncated record or property")
        data = self.data[self.pos:end]
        self.pos = end
        return data

    def number(self, size, signed=False):
        return int.from_bytes(self.take(size), "little", signed=signed)

    def string(self):
        return self.take(self.number(2))

    def more(self):
        return self.pos < len(self.data)


def fields(body):
    reader = Reader(body)
    while reader.more():
        tag, length = struct.unpack("<4sH", reader.take(6))
        if tag == b"XXXX":
            if length != 4:
                raise ValueError("bad extended subrecord size")
            length = reader.number(4)
            tag, _ = struct.unpack("<4sH", reader.take(6))
            if tag == b"XXXX":
                raise ValueError("nested extended subrecord")
        yield tag, reader.take(length)


def vmad(data, quest):
    reader = Reader(data)

    def obj(fmt):
        if fmt == 1:
            form, alias, _ = struct.unpack("<IhH", reader.take(8))
        else:
            _, alias, form = struct.unpack("<HhI", reader.take(8))
        return form, alias, "VMAD"

    def scripts():
        version, fmt, count = struct.unpack("<HHH", reader.take(6))
        if version != 5 or fmt not in (1, 2):
            raise ValueError("unsupported VMAD version or object format")
        for _ in range(count):
            reader.string()
            status = reader.number(1)
            for _ in range(reader.number(2)):
                reader.string()
                kind, flags = reader.take(2)
                count = 1
                if 11 <= kind <= 15:
                    count = reader.number(4)
                    if count > 262144:
                        raise ValueError("excessive VMAD array size")
                    kind -= 10
                if kind == 1:
                    for _ in range(count):
                        entry = obj(fmt)
                        if not (status & 2) and flags != 3:
                            yield entry
                elif kind == 2:
                    for _ in range(count):
                        reader.string()
                elif kind in (3, 4, 5):
                    reader.take(count if kind == 5 else 4 * count)
                elif kind:
                    raise ValueError("unsupported VMAD property type")
        return fmt

    fmt = yield from scripts()
    if quest and reader.more():
        if reader.number(1) != 2:
            raise ValueError("unknown quest fragment version")
        count = reader.number(2)
        reader.string()
        for _ in range(count):
            reader.take(9)
            reader.string()
            reader.string()
        for _ in range(reader.number(2)):
            yield obj(fmt)
            yield from scripts()
        if reader.more():
            raise ValueError("unrecognized quest VMAD tail")


def records(stream):
    stream.seek(0, 2)
    end = stream.tell()
    stream.seek(0)
    ends = [end]
    budget = 512 << 20
    count = 0
    while ends:
        start = stream.tell()
        if start == ends[-1]:
            ends.pop()
            continue
        count += 1
        if ends[-1] - start < 24 or count > 500000:
            raise ValueError("invalid record boundary or record limit")
        header = stream.read(24)
        if len(header) != 24:
            raise ValueError("short record header")
        kind, size, flags, form = struct.unpack_from("<4sIII", header)
        if kind == b"GRUP":
            if size < 24 or start + size > ends[-1] or len(ends) >= 32:
                raise ValueError("invalid group extent or depth")
            ends.append(start + size)
            continue
        if size > LIMIT or start + 24 + size > ends[-1]:
            raise ValueError("invalid record size")
        body = stream.read(size)
        if len(body) != size:
            raise ValueError("short record")
        if flags & 0x40000:
            if size < 4:
                raise ValueError("missing uncompressed record size")
            expected = struct.unpack_from("<I", body)[0]
            if expected > LIMIT:
                raise ValueError("oversize compressed record")
            decoder = zlib.decompressobj()
            try:
                body = decoder.decompress(body[4:], expected + 1)
            except zlib.error as ex:
                raise ValueError("bad compressed record") from ex
            if len(body) != expected or not decoder.eof or decoder.unused_data or decoder.unconsumed_tail:
                raise ValueError("compressed record size mismatch")
        budget -= len(body)
        if budget < 0:
            raise ValueError("decoded plugin limit")
        if kind != b"TES4":
            yield kind, form, body


def references(path, masters):
    providers = {i: m.casefold() for i, m in enumerate(masters) if m.casefold() in FORMS}
    if not providers:
        return set()
    found = set()

    def visit(form, alias, source):
        master = providers.get(form >> 24)
        if master is not None and form not in (0, 0xffffffff):
            found.add(Reference(master, form & 0xffffff, alias, source))
            if len(found) > 4096:
                raise ValueError("too many distinct references")

    with path.open("rb") as stream:
        for kind, form, body in records(stream):
            visit(form, -1, "override " + kind.decode("ascii"))
            for tag, data in fields(body):
                if kind == b"FLST" and tag == b"LNAM":
                    if len(data) != 4:
                        raise ValueError("bad form list entry")
                    visit(int.from_bytes(data, "little"), -1, "form list")
                if tag == b"VMAD":
                    for entry in vmad(data, kind == b"QUST"):
                        visit(*entry)
    return found
