"""Read-only comparison of the native player face in Skyrim SE saves (v12, form 78)."""
from __future__ import annotations

import argparse
from collections import Counter
from dataclasses import dataclass
import json
import math
from pathlib import Path
import re
import struct
import sys
import zlib


MAX_SAVE = 256 << 20
MAX_PLAYER = 4 << 20


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def read(path, limit):
    with path.open("rb") as file:
        size = path.stat().st_size
        require(0 < size <= limit, "Empty or oversized input")
        result = file.read(size + 1)
        require(len(result) == size, "File size changed during inspection")
        return result


def number(data, start, width=4):
    require(0 <= start <= len(data) - width, "Truncated field")
    return int.from_bytes(data[start:start + width], "little")


def inflate(source, size, mode, limit):
    require(0 < size <= limit, "Invalid uncompressed size")
    if mode == 1:
        decoder = zlib.decompressobj()
        result = decoder.decompress(source, size + 1)
        require(decoder.eof and not decoder.unused_data, "Truncated or oversized compressed data")
    elif mode == 2:
        try:
            from lz4 import block
        except ImportError as ex:
            raise ValueError("An LZ4 save requires the optional Python package lz4") from ex
        try:
            result = block.decompress(source, uncompressed_size=size)
        except block.LZ4BlockError as ex:
            raise ValueError("Invalid LZ4 block") from ex
    else:
        raise ValueError("Unsupported save compression")
    require(len(result) == size, "Incorrect uncompressed length")
    return result


def payload(raw):
    require(raw.startswith(b"TESV_SAVEGAME") and number(raw, 17) == 12, "Expected a Skyrim SE v12 save")
    end = 17 + number(raw, 13)
    require(31 <= end <= len(raw), "Invalid save header")
    width, height, mode = struct.unpack_from("<IIH", raw, end - 10)
    origin = end + width * height * 4
    require(origin < len(raw), "Invalid screenshot size")
    if mode == 0:
        return origin, memoryview(raw)[origin:]
    size, packed = struct.unpack_from("<II", raw, origin)
    require(origin + 8 + packed == len(raw), "Save length mismatch")
    return origin, memoryview(inflate(memoryview(raw)[origin + 8:], size, mode, MAX_SAVE))


def plugin_order(table):
    cursor = 0

    def take(width):
        nonlocal cursor
        value = number(table, cursor, width)
        cursor += width
        return value

    def entries(count, limit):
        nonlocal cursor
        require(count <= limit, "Invalid plugin count")
        names = []
        for _ in range(count):
            size = take(2)
            require(0 < size <= 1024 and cursor + size <= len(table), "Invalid plugin name")
            name = bytes(table[cursor:cursor + size]).decode("utf-8").casefold()
            require(name.isprintable() and "|" not in name, "Unexpected characters in plugin name")
            names.append(name)
            cursor += size
        return names

    full = entries(take(1), 254)
    light = entries(take(2), 4096)
    require(cursor == len(table) and full and full[0] == "skyrim.esm" and
            len(set(full + light)) == len(full) + len(light), "Unsupported or ambiguous plugin table")

    def identifier(form):
        if form == 0:
            return None
        slot = form >> 24
        if slot == 254:
            index = (form >> 12) & 4095
            require(index < len(light), "Unknown light plugin for face form")
            return light[index], form & 4095
        require(slot < len(full), "Unknown or dynamic face form")
        return full[slot], form & 0xFFFFFF

    return identifier


@dataclass(frozen=True)
class Face:
    morphs: bytes
    presets: bytes
    parts: tuple
    texture: tuple | None
    palette: tuple | None = None


def face_fields(record, resolve, identifier):
    # Inspect the fixed suffix of the player's own NPC record only. Earlier
    # fields (spells, factions, name, skills, etc.) have variable lengths.
    start = len(record) - 101
    require(start >= 12 and record[start:start + 5] == b"\x01\x13\x00\x00\x00" and
            number(record, start + 81) == 4, "Unsupported player morph block")
    morphs = bytes(record[start + 5:start + 81])
    require(all(map(math.isfinite, struct.unpack("<19f", morphs))), "Invalid saved morph")
    # One face flag, palette RefID, skin RGBA, texture RefID, VSVal
    # head count, then that many 3-byte RefIDs. Never use a preset to
    # decide which candidate to parse.
    candidates = []
    for count in range(1, min(256, (start - 12) // 3) + 1):
        width = 1 if count < 64 else 2
        offset = start - 3 * count - width
        if offset >= 11 and record[offset - 11] == 1 and number(record, offset, width) == 4 * count + width - 1:
            candidates.append((offset, offset + width))
    require(len(candidates) == 1, "Missing or ambiguous player head part list")
    offset, first = candidates[0]

    def form(i):
        return identifier(resolve(record[i:i + 3]))

    parts = tuple(form(i) for i in range(first, start, 3))
    require(all(parts), "Missing head part identifier")
    return Face(morphs, bytes(record[-16:]), parts, form(offset - 3), form(offset - 10))


def saved_face(raw):
    origin, data = payload(raw)
    require(number(data, 0, 1) == 78, "Unsupported save form version")
    table = 5 + number(data, 1)
    require(table + 100 <= len(data), "Truncated location table")
    identifier = plugin_order(data[5:table])
    locations = struct.unpack_from("<10I", data, table)
    refs, cursor, end = (locations[i] - origin for i in (0, 4, 5))
    require(table + 100 <= cursor < end <= refs <= len(data) - 4, "Invalid change form offsets")
    count = number(data, refs)
    require(refs + 4 * (1 + count) <= len(data), "Truncated form ID array")

    def resolve(field):
        kind, index = divmod(int.from_bytes(field, "big"), 1 << 22)
        if kind == 0:
            require(index <= count, "Unknown RefID")
            return number(data, refs + 4 * index) if index else 0
        if kind == 1:
            return index
        require(kind == 2, "Unsupported RefID")
        return index | 0xFF000000

    face = None
    require(locations[9] <= (end - cursor) // 11, "Excessive change form count")
    for _ in range(locations[9]):
        require(cursor + 11 <= end, "Truncated change form header")
        kind = data[cursor + 7]
        width = 1 << (kind >> 6)
        require(width <= 4 and cursor + 9 + 2 * width <= end, "Invalid change form width")
        stored = number(data, cursor + 9, width)
        start = cursor + 9 + 2 * width
        require(start + stored <= end, "Truncated change form")
        if kind & 63 == 9 and resolve(data[cursor:cursor + 3]) == 7:
            require(face is None, "Ambiguous player NPC")
            require(data[cursor + 8] == 78 and number(data, cursor + 3) & 0x800, "Missing player face change")
            size = number(data, cursor + 9 + width, width)
            require(stored <= MAX_PLAYER, "Oversized player NPC record")
            record = data[start:start + stored]
            if size:
                record = inflate(record, size, 1, MAX_PLAYER)
            face = face_fields(record, resolve, identifier)
        cursor = start + stored
    require(cursor == end and face is not None, "Incomplete change table or missing player NPC")
    return face


def preset_face(raw):
    def form(value):
        require(isinstance(value, str) and re.fullmatch(r"[^|]+\|[0-9A-Fa-f]{1,8}", value),
                "A plugin-qualified formIdentifier is required")
        name, local = value.split("|")
        require(name.isprintable() and 0 < int(local, 16) <= 0xFFFFFF, "Invalid local form ID")
        return name.casefold(), int(local, 16)

    result = json.loads(raw)
    default = result["morphs"]["default"]
    morphs, presets = default["morphs"], default["presets"]
    require(isinstance(morphs, list) and len(morphs) == 19 and
            all(type(v) in (float, int) and math.isfinite(v) for v in morphs), "Expected 19 finite morphs")
    require(isinstance(presets, list) and len(presets) == 4 and
            all(type(v) is int and -1 <= v <= 0xFFFFFFFF for v in presets), "Expected four preset indices")
    parts = result["headParts"]
    require(isinstance(parts, list) and 0 < len(parts) <= 256, "Invalid preset head part list")
    return Face(struct.pack("<19f", *morphs), struct.pack("<4I", *(v & 0xFFFFFFFF for v in presets)),
                tuple(form(part["formIdentifier"]) for part in parts), form(result["actor"]["headTexture"]))


def compare(saved, expected, preset):
    def indices(left, right):
        return [str(i // 4) for i in range(0, len(left), 4) if left[i:i + 4] != right[i:i + 4]]

    morphs = indices(saved.morphs, expected.morphs)
    slots = indices(saved.presets, expected.presets)
    left, right = Counter(saved.parts), Counter(expected.parts)
    missing, extra = sum((right - left).values()), sum((left - right).values())
    texture = saved.texture == expected.texture
    palette = preset or saved.palette == expected.palette
    print("Changed morph indices", ", ".join(morphs) or "none")
    print("Changed preset indices", ", ".join(slots) or "none")
    print(f"Head parts matched {len(expected.parts) - missing}/{len(expected.parts)}, extra {extra}")
    print("Face texture", "matches" if texture else "differs")
    if not preset:
        print("Hair color form", "matches" if palette else "differs")
    return not (morphs or slots or missing or (extra and not preset)) and texture and palette


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("save", type=Path)
    reference = parser.add_mutually_exclusive_group(required=True)
    reference.add_argument("--preset", type=Path, help="Test selected preset fields, allowing extra parts")
    reference.add_argument("--compare-to", type=Path, help="Compare two saved native faces")
    args = parser.parse_args()
    try:
        current = saved_face(read(args.save, MAX_SAVE))
        if args.preset:
            expected = preset_face(read(args.preset, 16 << 20))
        else:
            expected = saved_face(read(args.compare_to, MAX_SAVE))
        passed = compare(current, expected, args.preset is not None)
    except (ValueError, TypeError, KeyError, IndexError, RecursionError, OSError, OverflowError,
            zlib.error, struct.error) as ex:
        print(f"Cannot compare native faces. {ex}", file=sys.stderr)
        return 2
    print("This checks selected NPC fields only. It cannot verify the rendered face, tints or co-save.")
    return 0 if passed else 1


if __name__ == "__main__":
    sys.exit(main())
