#!/usr/bin/env python3
"""Read-only topology/UV inspection for Skyrim SE 20.2.0.7 body NIFs.

Supports little-endian user version 12 / Bethesda version 100, BSTriShape and
NiSkinPartition with a full SSE triangle copy. This tool compares data offline.
No input files are modified.

Schema reference: https://github.com/niftools/nifxml/blob/develop/nif.xml
Header, NiObjectNET, NiAVObject, BSTriShape, NiSkinPartition, SkinPartition.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
from pathlib import Path
import struct


class FormatError(ValueError):
    pass


class Reader:
    def __init__(self, data: bytes):
        self.data, self.offset = data, 0

    def take(self, count: int) -> bytes:
        if count < 0 or count > len(self.data) - self.offset:
            raise FormatError(f"Truncated NIF data at {self.offset}, requested {count}")
        out = self.data[self.offset:self.offset + count]
        self.offset += count
        return out

    def unpack(self, fmt):
        return struct.unpack("<" + fmt, self.take(struct.calcsize("<" + fmt)))

    def u8(self): return self.unpack("B")[0]
    def u16(self): return self.unpack("H")[0]
    def u32(self): return self.unpack("I")[0]
    def u64(self): return self.unpack("Q")[0]

    def flag(self):
        value = self.u8()
        if value > 1: raise FormatError("Invalid boolean")
        return bool(value)

    def count(self, limit):
        value = self.u32()
        if value > limit: raise FormatError(f"Count exceeds {limit}")
        return value

    def string(self, short=False):
        size = self.u8() if short else self.count(4096)
        return self.take(size).rstrip(b"\0").decode("utf-8", errors="replace")

    def finish(self):
        if self.offset != len(self.data):
            raise FormatError(f"Unparsed block bytes: {len(self.data) - self.offset}")


def digest(data):
    return hashlib.sha256(data).hexdigest()


def header(data, *, legacy=False):
    reader = Reader(data)
    newline = data.find(b"\n", 0, 128)
    if newline < 0: raise FormatError("Missing NIF header line")
    if reader.take(newline + 1) != b"Gamebryo File Format, Version 20.2.0.7\n":
        raise FormatError("Unsupported NIF header")
    version, endian, user, blocks = reader.unpack("IBII")
    bs_version = reader.u32()
    if (version, endian, user) != (0x14020007, 1, 12) or bs_version not in ((83, 100) if legacy else (100,)):
        raise FormatError(f"Unsupported versions: {(version, endian, user, bs_version)}")
    if blocks > 65535: raise FormatError("Too many blocks")
    export = [reader.string(short=True) for _ in range(3)]
    type_count = reader.u16()
    types = [reader.string() for _ in range(type_count)]
    indices = [reader.u16() for _ in range(blocks)]
    if any(index >= len(types) for index in indices):
        raise FormatError("Invalid block type index")
    sizes = [reader.u32() for _ in range(blocks)]
    strings_count = reader.count(65535)
    if reader.u32() > 4096: raise FormatError("Excessive string size")
    strings = [reader.string() for _ in range(strings_count)]
    groups = reader.count(65535)
    reader.take(groups * 4)
    contents = [(types[index], reader.take(size)) for index, size in zip(indices, sizes)]
    roots = [reader.u32() for _ in range(reader.count(blocks))]
    if any(root >= blocks for root in roots): raise FormatError("Invalid root block")
    reader.finish()
    return contents, strings, roots, export


def attribute_summary(vertices, stride, descriptor, dynamic=None):
    if not stride or stride > 256 or len(vertices) % stride:
        raise FormatError("Invalid vertex stream size")
    flags = descriptor >> 44
    if ((descriptor & 15) * 4 != stride or bool(flags & 1) != (dynamic is None)
            or not flags & 64 or flags & ~0x57f or flags & 16 and not flags & 8):
        raise FormatError("Unsupported vertex descriptor")
    if ((descriptor & 240) != (64 if dynamic is not None else 0)
            or dynamic is not None and len(dynamic) != len(vertices) // stride * 16):
        raise FormatError("Incomplete dynamic vertex block")

    # SSE frequently omits the precision flag for float XYZ. The stride
    # and all attribute offsets together determine the actual encoding.
    fields = [(i, 12 if i == 6 else 4) for i in range(1, 9) if flags & (1 << i)]
    position_bytes = stride - sum(size for _, size in fields)
    if dynamic is not None:
        if position_bytes:
            raise FormatError("Overlapping dynamic position data")
    elif position_bytes != 16 and (position_bytes != 8 or flags & 1024):
        raise FormatError("Unsupported position encoding")
    next_offset = position_bytes
    for i, size in fields:
        if ((descriptor >> (4 * i + 4)) & 15) * 4 != next_offset:
            raise FormatError("Inconsistent vertex attribute offsets")
        next_offset += size
    uv_offset = ((descriptor >> 8) & 15) * 4
    has_uv = bool(flags & 2)
    positions, uv = bytearray(), bytearray()
    for offset in range(0, len(vertices), stride):
        start = offset // stride * 16
        if position_bytes == 8:
            position = struct.pack("<3f", *struct.unpack_from("<3e", vertices, offset))
        elif dynamic is None:
            position = vertices[offset:offset + 12]
        else:
            position = dynamic[start:start + 12]
        if not all(math.isfinite(value) for value in struct.unpack("<3f", position)):
            raise FormatError("Nonfinite position")
        positions.extend(position)
        if has_uv:
            value = vertices[offset + uv_offset:offset + uv_offset + 4]
            if not all(math.isfinite(component) for component in struct.unpack("<2e", value)):
                raise FormatError("Nonfinite UV")
            uv.extend(value)
    return {"vertices": len(vertices) // stride, "stride": stride,
            "descriptor": hex(descriptor), "positions_sha256": digest(positions),
            "uv_order_sha256": digest(uv) if has_uv else None}


def skin_partition(data, indices=None, dynamic=None):
    reader = Reader(data)
    count = reader.count(128)
    if not count:
        raise FormatError("Missing partition table")
    data_size, stride = reader.unpack("II")
    descriptor = reader.u64()
    vertices = reader.take(data_size)
    result = attribute_summary(vertices, stride, descriptor, dynamic)
    if not result["vertices"] or result["vertices"] > 65535:
        raise FormatError("Unsupported vertex count")
    triangles = bytearray()
    for _ in range(count):
        num_vertices, num_triangles, num_bones, strips, weights = reader.unpack("5H")
        if weights > 4:
            raise FormatError("More than four weights are unsupported")
        if len(triangles) + num_triangles * 6 > 6 * 1024 * 1024:
            raise FormatError("Triangle budget exceeded")
        vertex_map = None
        reader.take(num_bones * 2)
        if reader.flag():
            vertex_map = reader.unpack(f"{num_vertices}H")
            if any(index >= result["vertices"] for index in vertex_map):
                raise FormatError("Partition vertex map outside full stream")
        if reader.flag(): reader.take(num_vertices * weights * 4)
        lengths = reader.unpack(f"{strips}H")
        if strips and (min(lengths) < 3 or sum(lengths) > 3 * 65535
                       or sum(lengths) - 2 * strips < num_triangles):
            raise FormatError("Invalid partition strip lengths")
        has_faces = reader.flag()
        strip_faces = []
        if strips:
            if not has_faces:
                raise FormatError("Missing strip indices")
            for length in lengths:
                run = reader.unpack(f"{length}H")
                if any(i >= result["vertices"] for i in run):
                    raise FormatError("Strip outside vertex stream")
                for i in range(2, length):
                    a, b, c = run[i-2:i+1]
                    strip_faces.append((b, a, c) if i % 2 else (a, b, c))
        elif has_faces:
            reader.take(num_triangles * 6)
        if reader.flag(): reader.take(num_vertices * weights)
        reader.u8()  # LOD level
        reader.flag()  # Global VB
        partition_descriptor = reader.u64()
        if partition_descriptor != descriptor:
            raise FormatError("Mixed partition vertex descriptors")
        # SSE Triangles Copy uses the full/global vertex stream.
        full = reader.take(num_triangles * 6)
        if strips:
            def oriented(faces):
                return sorted(min(t, (t[1], t[2], t[0]), (t[2], t[0], t[1]))
                              for t in faces if len(set(t)) == 3)

            expected = oriented(struct.iter_unpack("<3H", full))
            actual = oriented(strip_faces)
            if num_triangles not in (len(strip_faces), len(actual)):
                raise FormatError("Inconsistent strip count")
            if actual != expected:
                if vertex_map is None or any(i >= len(vertex_map) for t in strip_faces for i in t):
                    raise FormatError("Invalid local strip map")
                mapped = oriented(tuple(vertex_map[i] for i in t) for t in strip_faces)
                if mapped != expected:
                    raise FormatError("Strip disagrees with the SSE triangle copy")
        triangles.extend(full)
    reader.finish()
    indexed = list(struct.iter_unpack("<3H", triangles))
    if any(index >= result["vertices"] for triangle in indexed for index in triangle):
        raise FormatError("Triangle index outside full vertex stream")
    if indices is not None:
        indices.extend(triangles)
    # Ignore partition/triangle ordering and cyclic corner rotation, but preserve
    # vertex indices, winding and repeated triangles.
    canonical = sorted(min(t, (t[1], t[2], t[0]), (t[2], t[0], t[1])) for t in indexed)
    canonical_bytes = b"".join(struct.pack("<3H", *triangle) for triangle in canonical)
    result.update(partitions=count, triangles=len(indexed),
                  triangle_order_sha256=digest(triangles),
                  indexed_topology_sha256=digest(canonical_bytes))
    return result


def inspect(path):
    path = Path(path)
    if path.stat().st_size > 128 * 1024 * 1024:
        raise FormatError("NIF exceeds 128 MiB")
    data = path.read_bytes()
    blocks, strings, roots, export = header(data)

    def string(index):
        if index == 0xffffffff: return ""
        if index >= len(strings): raise FormatError("Invalid string index")
        return strings[index]

    def block(index, allowed):
        if index >= len(blocks) or blocks[index][0] not in allowed:
            raise FormatError(f"Block {index} is not one of {allowed}")
        return blocks[index][1]

    extras, shapes = [], []
    for index, (kind, content) in enumerate(blocks):
        if kind == "NiStringExtraData":
            reader = Reader(content)
            extras.append({"block": index, "name": string(reader.u32()),
                           "value": string(reader.u32())})
            reader.finish()
        if kind != "BSTriShape": continue
        reader = Reader(content)
        name = string(reader.u32())
        extra = [reader.u32() for _ in range(reader.count(65535))]
        reader.u32()  # Controller
        reader.take(60)  # NiAVObject flags, transform and collision reference.
        reader.take(16)  # Bounding sphere
        skin, shader, alpha = reader.unpack("III")
        descriptor = reader.u64()
        triangle_count, vertex_count, data_size = reader.unpack("HHI")
        if data_size:
            raise FormatError("Inline/unskinned BSTriShape data is outside this inspector's scope")
        particle_size = reader.u32()
        if particle_size: raise FormatError("Particle shape data is outside scope")
        reader.finish()
        skin_reader = Reader(block(skin, ("NiSkinInstance", "BSDismemberSkinInstance")))
        skin_reader.u32()
        partition = skin_reader.u32()
        summary = skin_partition(block(partition, ("NiSkinPartition",)))
        shapes.append({"block": index, "name": name, "type": kind,
                       "skin_partition_block": partition, "extra_blocks": extra,
                       "shape_descriptor": hex(descriptor),
                       "shape_vertices": vertex_count, "shape_triangles": triangle_count,
                       **summary})
    if not shapes: raise FormatError("No supported BSTriShape skin streams found")
    return {"file": str(path.resolve()), "sha256": digest(data), "roots": roots,
            "root_types": [blocks[index][0] for index in roots],
            "export": export, "shapes": shapes, "string_extra_data": extras}


def compare(reference, other):
    matches = []
    for shape in reference["shapes"]:
        candidates = [item for item in other["shapes"] if item["name"] == shape["name"]]
        match = {"name": shape["name"], "unique_name_match": len(candidates) == 1}
        if len(candidates) == 1:
            match.update({field: shape[field] == candidates[0][field] for field in
                          ("vertices", "triangles", "indexed_topology_sha256",
                           "triangle_order_sha256", "uv_order_sha256", "positions_sha256")})
        matches.append(match)
    return {"reference": reference["file"], "other": other["file"], "shapes": matches}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("files", type=Path, nargs="+")
    args = parser.parse_args()
    inspected = [inspect(path) for path in args.files]
    print(json.dumps({"files": inspected,
                      "comparisons": [compare(inspected[0], other) for other in inspected[1:]]},
                     indent=2))


if __name__ == "__main__":
    main()
