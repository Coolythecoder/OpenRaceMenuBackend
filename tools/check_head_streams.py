"""Read-only static and dynamic skin check for supplied SSE NIFs. Pipe one mesh with '-'."""
import argparse
from pathlib import Path
import struct
import subprocess
import sys

from inspect_body_meshes import FormatError, Reader, header, skin_partition


def streams(raw):
    """Yield named skin streams in block order. No game objects or writes."""
    blocks, strings, _, _ = header(raw)

    def block(index, *kinds):
        if index >= len(blocks) or blocks[index][0] not in kinds:
            raise FormatError("Unexpected skin block")
        return blocks[index][1]

    for kind, data in blocks:
        if kind not in {"BSDynamicTriShape", "BSTriShape"}:
            continue
        shape = Reader(data)
        name = shape.u32()
        if name != 0xffffffff and name >= len(strings):
            raise FormatError("Invalid shape name")
        shape.take(shape.count(65535) * 4 + 4 + 60 + 16)
        binding, _, _, desc, _, count, size = shape.unpack("IIIQHHI")
        if not (desc >> 44) & 64:
            continue
        if size or shape.u32():
            raise FormatError("Inline data or particles")
        positions = None
        if kind == "BSDynamicTriShape":
            if not count or shape.u32() != count * 16:
                raise FormatError("Incomplete float4 position stream")
            positions = shape.take(count * 16)
        shape.finish()
        instance = Reader(block(binding, "NiSkinInstance", "BSDismemberSkinInstance"))
        instance.u32()
        skin = block(instance.u32(), "NiSkinPartition")
        triangle_ids = bytearray()
        summary = skin_partition(skin, triangle_ids, positions)
        # A skinned static shape may declare zero inline vertices. The
        # corresponding partition still has a full vertex array.
        if int(summary["descriptor"], 16) != desc or (count and summary["vertices"] != count):
            raise FormatError("Shape and partition disagree")
        count = summary["vertices"]
        vertices = Reader(skin)
        vertices.u32()
        byte_count, _, layout = vertices.unpack("IIQ")
        packed = vertices.take(byte_count)
        yield (strings[name] if name != 0xffffffff else "", kind, layout, count,
               summary["triangles"], packed + (positions or b"") + triangle_ids)


def inspect(raw, checker):
    results = []
    for _, kind, layout, count, triangles, data in streams(raw):
        result = subprocess.run([str(checker), "--stream", hex(layout), str(count), str(triangles)],
                                input=data, capture_output=True, timeout=30)
        if result.returncode:
            raise FormatError(result.stderr.decode(errors="replace").strip() or f"Checker exit {result.returncode}")
        results.append((count, triangles, int(result.stdout), kind))
    return results


def legacy(raw):
    prefix = b"Gamebryo File Format, Version 20.2.0.7\n"
    return raw.startswith(prefix) and len(raw) >= len(prefix) + 17 and (
        struct.unpack_from("<IBI", raw, len(prefix)) == (0x14020007, 1, 12) and
        struct.unpack_from("<I", raw, len(prefix) + 13)[0] == 83)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--checker", required=True, type=Path, help="Built SkinStreamTests executable")
    parser.add_argument("--legacy-checker", type=Path, help="HeadFilesTests for version 83 paths")
    parser.add_argument("meshes", nargs="+")
    args = parser.parse_args()
    total, older, failures, dynamic = 0, 0, 0, 0
    for name in args.meshes:
        try:
            limit = 128 * 1024 * 1024
            if name == "-":
                raw = sys.stdin.buffer.read(limit + 1)
            else:
                with Path(name).open("rb") as stream:
                    raw = stream.read(limit + 1)
            if len(raw) > limit:
                raise FormatError("Mesh exceeds 128 MiB")
            if legacy(raw) and args.legacy_checker and name != "-":
                check = subprocess.run([str(args.legacy_checker), name], timeout=60)
                if check.returncode:
                    raise FormatError(f"Legacy NIF round trip failed with {check.returncode}")
                older += 1
                continue
            results = inspect(raw, args.checker)
            if not results:
                raise FormatError("No supported skinned mesh")
            for vertices, triangles, normals, kind in results:
                dynamic += kind == "BSDynamicTriShape"
                print(f"{name}   {kind}, {vertices} vertices, {triangles} triangles, {normals} regenerated normals")
            total += len(results)
        except (OSError, ValueError, subprocess.TimeoutExpired) as ex:
            failures += 1
            print(f"Failed {name} ({ex})", file=sys.stderr)
    print(f"{dynamic} dynamic and {total - dynamic} static shapes passed, "
          f"{older} legacy files round-tripped, {failures} failures")
    return int(bool(failures or not (total or older)))


if __name__ == "__main__":
    raise SystemExit(main())
