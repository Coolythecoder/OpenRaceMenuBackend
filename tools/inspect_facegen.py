"""Independent little-endian SSE head and DDS inspector. No game or nifly calls."""
import argparse
import math
from pathlib import Path
import struct
import subprocess
import sys

from inspect_body_meshes import FormatError, Reader, header, skin_partition, digest


def need(test, why):
    if not test:
        raise FormatError(why)


def weights(indices, values, count):
    row = {}
    for k, v in zip(indices, values):
        if not v:
            continue
        need(k < count and k not in row and 0 < v <= 1.001, "Bad bone or weight")
        row[k] = v
    need(abs(sum(row.values())-1) <= .002, "Skin weights do not sum to one")
    return row


def agree(left, right):
    need(all(abs(left.get(k, 0)-right.get(k, 0)) <= .001 for k in left.keys() | right.keys()),
         "Packed, per-partition and per-bone influences differ")


def transform(reader):
    m = reader.unpack("13f")
    need(all(math.isfinite(v) for v in m) and abs(m[-1]) > .00001, "Invalid bind transform")
    return m


def check_skin(skin, table, count, bones, desc, dynamic, partitions):
    info = skin_partition(skin, dynamic=dynamic)
    # Static skinned BSTriShape stores zero in the shape header. Its full
    # vertex count is carried by the validated NiSkinPartition stream.
    if not count and dynamic is None:
        count = info["vertices"]
    need(info["vertices"] == count and int(info["descriptor"], 16) == desc, "Shape and partition layout")
    need(partitions is None or info["partitions"] == len(partitions), "Wrong body partition count")
    data = Reader(skin)
    n, length, step, desc = data.unpack("IIIQ")
    stream = data.take(length)
    offset = ((desc >> 28) & 15)*4
    need(desc >> 44 & 64 and offset+12 <= step, "Missing packed bone data")
    packed = []
    for i in range(count):
        record = struct.unpack_from("<4e4B", stream, i*step+offset)
        packed.append(weights(record[4:], record[:4], bones))

    info["weights_sha256"] = influences(stream, count, step, desc)
    info["binds"] = binds(Reader(table.data))

    # Distinguish the local bone palette from global NiSkinInstance order.
    for _ in range(n):
        vertices, faces, size, strips, width = data.unpack("5H")
        need(0 < size <= 80 and not strips and width == 4, "Unexpected partition data")
        palette = data.unpack(f"{size}H")
        need(max(palette) < bones and data.flag(), "Missing palette or vertex map")
        ids = data.unpack(f"{vertices}H")
        members = set(ids)
        need(len(members) == vertices and data.flag(), "Repeated vertex ID or missing weights")
        factors = [data.unpack("4f") for _ in ids]
        need(data.flag(), "Missing triangles")
        data.take(faces*6)
        need(data.flag(), "Missing bone map")
        for v, w in zip(ids, factors):
            local = weights(data.unpack("4B"), w, size)
            need(len({palette[i] for i in local}) == len(local), "Duplicate palette entry")
            agree({palette[i]: value for i, value in local.items()}, packed[v])
        data.take(10)
        for v in data.unpack(f"{faces*3}H"):
            need(v in members, "Triangle references an unmapped vertex")
    data.finish()

    per_bone = [{} for _ in packed]
    transform(table)
    need(table.u32() == bones and table.flag(), "Absent bone table")
    for i in range(bones):
        m = transform(table)
        cx, cy, cz, radius = table.unpack("4f")
        need(radius >= 0 and math.isfinite(radius), "Invalid bone radius")
        for _ in range(table.u16()):
            v, weight = table.unpack("Hf")
            need(v < count and i not in per_bone[v] and 0 < weight <= 1.001, "Invalid sparse weights")
            pos = struct.unpack_from("<3f", dynamic, v*16) if dynamic else struct.unpack_from("<3f", stream, v*step)
            bound = tuple(m[9+r]+m[12]*sum(m[3*r+c]*pos[c] for c in range(3)) for r in range(3))
            need(math.dist(bound, (cx, cy, cz)) <= radius+.002, "Edited vertex outside bone sphere")
            per_bone[v][i] = weight
    table.finish()
    for a, b in zip(packed, per_bone):
        agree(a, b)
    info["multi"] = sum(len(v) > 1 for v in packed)
    return info


def inspect(raw, tint=None, *, neutral_rig=False):
    blocks, names, roots, _ = header(raw)
    need(len(roots) == 1, "Expected one root")

    def block(index, *expected):
        need(index < len(blocks) and blocks[index][0] in expected, "Wrong block reference")
        return Reader(blocks[index][1])

    def object_name(reader):
        key = reader.u32()
        need(key < len(names) and names[key], "Missing name")
        reader.take(reader.count(65535)*4 + 4 + 60)
        return names[key]

    flags = {}
    def node(index, kind="NiNode"):
        reader = block(index, kind)
        key = reader.u32()
        need(key < len(names) and names[key], "Missing node name")
        name = names[key]
        extras = reader.count(65535)
        reader.take(extras*4)
        controller, flags[index] = reader.unpack("II")
        pose = reader.unpack("13f")
        collision = reader.u32()
        if neutral_rig:
            need(not extras and controller == collision == 0xFFFFFFFF, "Unexpected node data or controller")
            need(pose == (0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 1), "Template pose on remapped node")
        children = reader.unpack(f"{reader.count(65535)}I")
        need(all(k < len(blocks) for k in children), "Unresolved child")
        reader.take(reader.count(65535)*4)
        reader.finish()
        return name, children

    root, children = node(roots[0], "BSFadeNode")
    groups = [i for i in children if blocks[i][0] == "NiNode" and node(i)[0] == "BSFaceGenNiNodeSkinned"]
    need(len(groups) == 1, "Expected one skinned group")
    group = groups[0]
    shapes = node(group)[1]
    need(shapes and len(set(shapes)) == len(shapes), "Repeated or empty FaceGen shapes")
    parts = {}
    used = {group}
    for i in shapes:
        shape = block(i, "BSDynamicTriShape", "BSTriShape")
        name = object_name(shape)
        need(name not in parts, "Duplicate shape")
        sphere = shape.unpack("4f")
        need(all(math.isfinite(f) for f in sphere) and sphere[3] >= 0, "Invalid shape bound")
        binding, shader, alpha, desc, _, count, embedded = shape.unpack("IIIQHHI")
        need((count or blocks[i][0] == "BSTriShape") and not embedded and not shape.u32(), "Incorrect split geometry")
        dynamic = None
        if blocks[i][0] == "BSDynamicTriShape":
            need(shape.u32() == count*16, "Truncated dynamic data")
            dynamic = shape.take(count*16)
        shape.finish()
        skin = block(binding, "BSDismemberSkinInstance", "NiSkinInstance")
        table, stream, target = skin.unpack("III")
        refs = skin.unpack(f"{skin.count(256)}I")
        need(target == group and set(refs) <= set(children), "Skin not linked to scene")
        decoded = [node(ref) for ref in refs]
        bones = [name for name, _ in decoded]
        if neutral_rig:
            need(all(not branch for _, branch in decoded), "Nonempty exported bone")
            used.update(refs)
        need(len(set(bones)) == len(refs) and "NPC Head [Head]" in bones, "Missing or duplicated head bone")
        partitions = None
        if blocks[binding][0] == "BSDismemberSkinInstance":
            partitions = [skin.unpack("HH")[1] for _ in range(skin.count(128))]
        skin.finish()
        mesh = check_skin(block(stream, "NiSkinPartition").data, block(table, "NiSkinData"),
                          count, len(bones), desc, dynamic, partitions)
        material = block(shader, "BSLightingShaderProperty")
        feature = material.u32()
        material.u32()
        material.take(material.count(65535)*4+4)
        need(material.u32() & 2, "Shader not skinned")
        material.take(20)
        textures = block(material.u32(), "BSShaderTextureSet")
        material.take(20)
        opacity, _, gloss, red, green, blue, strength = material.unpack("7f")
        need(0 <= opacity <= 1 and all(math.isfinite(v) for v in (red, green, blue, gloss, strength)),
             "Invalid lighting property")
        paths = [textures.string() for _ in range(textures.count(32))]
        textures.finish()
        if alpha != 0xFFFFFFFF:
            prop = block(alpha, "NiAlphaProperty")
            prop.u32()
            prop.take(prop.count(65535)*4+4)
            mesh["alpha"] = prop.unpack("HB")
            prop.finish()
        if feature == 4 and tint:
            need(len(paths) >= 7 and paths[0] and paths[1] and paths[6].lower() == tint.lower(), "Face tint paths")
        mesh.update(kind=blocks[i][0], bones=bones, bone_flags=[flags[ref] for ref in refs], feature=feature, paths=paths, body_parts=partitions,
                    material=(opacity, gloss, red, green, blue, strength))
        parts[name] = mesh
    if neutral_rig:
        need(used == set(children) and len(used) == len(children), "Extraneous FaceGen skeleton branch")
    return root, parts


def dds(raw):
    """Check a single non-array D3D11 image, including all declared mips."""
    need(len(raw) >= 128, "Truncated DDS")
    h = struct.unpack_from("<32I", raw)
    need(h[0] == 0x20534444 and h[1] == 124 and h[19] == 32, "Invalid DDS header")
    width, height, levels = h[4], h[3], max(1, h[7])
    need(0 < width <= 8192 and 0 < height <= 8192 and levels <= max(width, height).bit_length() and
         h[6] <= 1 and not h[28], "Invalid DDS dimensions")
    start, compressed = 128, False
    if h[21] == 0x30315844:  # DX10
        need(len(raw) >= 148, "Truncated DX10 DDS")
        fmt, dimension, flags, array, _ = struct.unpack_from("<5I", raw, start)
        need(dimension == 3 and not flags & 4 and array == 1, "Unsupported DDS array or cube")
        start += 20
        compressed = fmt in (71, 72, 74, 75, 77, 78, 98, 99)
        need(compressed or fmt in (10, 11, 28, 29, 87, 91), "Unsupported DXGI format")
        size = (8 if fmt in (71, 72) else 16) if compressed else (8 if fmt in (10, 11) else 4)
    elif h[20] & 4:
        need(raw[84:88] in (b"DXT1", b"DXT3", b"DXT5"), "Unsupported DDS FourCC")
        compressed, size = True, 8 if raw[84:88] == b"DXT1" else 16
    else:
        need(h[20] & 0x40 and h[22] == 32 and h[24] == 0xFF00 and
             {h[23], h[25]} == {0xFF, 0xFF0000}, "Unknown DDS pixel layout")
        size = 4
    expected = start
    for mip in range(levels):
        w, hgt = max(1, width >> mip), max(1, height >> mip)
        expected += ((w+3)//4 * ((hgt+3)//4) if compressed else w*hgt)*size
    need(len(raw) == expected, "Incorrect DDS data length")
    return width, height, levels, start


def texture_key(path):
    # Use a single optional texture root and separator convention. Preserve
    # opaque markers and reject changes to their spelling or position.
    if any(ord(ch) < 32 for ch in path):
        return path
    return path.replace("/", "\\").lower().removeprefix("textures\\")


def round_trip(checker, raw):
    """Apply one small edit in memory and compare the serialized copy to its input."""
    result = subprocess.run([checker, "--stream"], input=raw, capture_output=True, timeout=90)
    if result.returncode:
        raise FormatError(result.stderr.decode(errors="replace").strip() or f"Head check exit {result.returncode}")
    tint = r"Textures\Actors\Character\FaceGenData\FaceTint\Test.esl\00000ABC.dds"
    root, output = inspect(result.stdout, tint, neutral_rig=True)
    from check_head_streams import legacy
    if legacy(raw):
        return root, output  # the independent decoder covers SSE output only
    blocks, names, _, _ = header(raw)
    seen = set()
    for kind, content in blocks:
        if kind not in ("BSDynamicTriShape", "BSTriShape"):
            continue
        shape = Reader(content)
        name = names[shape.u32()]
        need(name in output and name not in seen, "Lost or duplicate exported shape")
        seen.add(name)
        after = output[name]
        need(after["kind"] == kind, "Shape type changed")
        shape.take(shape.count(65535)*4+4+60+16)
        binding, shader, _, desc, _, vertices, size = shape.unpack("IIIQHHI")
        need(not size and not shape.u32(), "Expected split skin stream")
        positions = shape.take(shape.u32()) if kind == "BSDynamicTriShape" else None
        instance = Reader(blocks[binding][1])
        table, stream, _, count = instance.unpack("4I")
        bones, flags = [], []
        for _ in range(count):
            node = Reader(blocks[instance.u32()][1])
            bones.append(names[node.u32()])
            node.take(node.count(65535)*4+4)
            flags.append(node.u32())
        need(flags == after["bone_flags"], "Bone flags changed")
        need(bones == after["bones"], "Bone order changed")
        source_table = Reader(blocks[table][1])
        need(binds(source_table) == after["binds"], "Skin transforms changed")
        if blocks[binding][0] == "BSDismemberSkinInstance":
            ids = [instance.unpack("HH")[1] for _ in range(instance.count(128))]
            need(ids == after["body_parts"], "Partition identity changed")
        before = skin_partition(blocks[stream][1], dynamic=positions)
        for key in ("uv_order_sha256", "indexed_topology_sha256", "partitions", "vertices"):
            need(before[key] == after[key], f"Changed {key}")
        if not vertices and kind == "BSTriShape":
            vertices = before["vertices"]
        src = Reader(blocks[stream][1])
        _, length, step, _ = src.unpack("IIIQ")
        packed = src.take(length)
        need(influences(packed, vertices, step, desc) == after["weights_sha256"], "Bone influences changed")
        material = Reader(blocks[shader][1])
        feature = material.u32()
        need(feature == after["feature"], "Shader feature changed")
        material.u32()
        material.take(material.count(65535)*4+4+24)
        textures = Reader(blocks[material.u32()][1])
        for index in range(textures.count(32)):
            original = textures.string()
            if feature != 4 or index != 6:
                need(texture_key(original) == texture_key(after["paths"][index]), "Texture changed")
    need(seen == output.keys(), "Unexpected exported shape")
    return root, output


def binds(table):
    matrices = [transform(table)]
    count = table.count(256)
    weighted = table.flag()
    for _ in range(count):
        matrices.append(transform(table))
        table.take(16)
        entries = table.u16()
        if weighted:
            table.take(entries*6)
    table.finish()
    return matrices


def influences(stream, vertices, step, desc):
    offset = ((desc >> 28) & 15)*4
    need(offset+12 <= step, "Invalid weight offset")
    return digest(b"".join(stream[i*step+offset:i*step+offset+12] for i in range(vertices)))


def self_test(head, graphics):
    raw = subprocess.check_output([head, "--fixture"], timeout=60)
    tint = r"Textures\Actors\Character\FaceGenData\FaceTint\Test.esl\00000ABC.dds"
    root, parts = inspect(raw, tint, neutral_rig=True)
    mesh = parts["Face"]
    need(root == "00000ABC.NIF" and mesh["multi"] == 2 and mesh["body_parts"] == [230] and
         mesh["bones"] == ["NPC Spine2 [Spn2]", "NPC Head [Head]"], "Unexpected NPC rig")
    need(mesh["bone_flags"][1] == 0x4000E, "Head flags changed")
    need(mesh.get("alpha") == (4845, 97) and mesh["material"] == (.625, 1.25, .25, .5, .75, 2.0),
         "Live head lighting or alpha did not survive NPC conversion")
    static_raw = subprocess.check_output([head, "--static-fixture"], timeout=60)
    static_root, static_parts = inspect(static_raw, tint, neutral_rig=True)
    static = static_parts["Face"]
    need(static_root == root and static["kind"] == "BSTriShape" and mesh["kind"] == "BSDynamicTriShape" and
         static["vertices"] == 3 and all(static[key] == mesh[key] for key in (
             "triangles", "multi", "bones", "bone_flags", "binds", "body_parts", "weights_sha256",
             "alpha", "feature", "material", "paths")), "Static skinned NPC face changed")
    pixels = subprocess.check_output([graphics, "--dds"], timeout=60)
    need(dds(pixels) == (3, 2, 2, 128), "Unexpected GPU export")
    need(struct.unpack_from("<2I", pixels, 128) == (0xEEBBAA11, 0x90804020), "Unexpected DDS colors")
    for check, bad in ((inspect, raw[:-3]), (dds, pixels[:-1]), (dds, pixels + b"x")):
        try:
            check(bad)
        except FormatError:
            continue
        raise FormatError("Accepted malformed asset")
    print("Independent rig, palette, bone spheres, NPC tint, DDS pixels and mip checks passed.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--self-test", nargs=2, type=Path, metavar=("HEAD_TEST", "GRAPHICS_TEST"))
    parser.add_argument("--round-trip", type=Path, help="Built HeadFilesTests to check supplied template files")
    parser.add_argument("assets", nargs="*", type=Path)
    args = parser.parse_args()
    if args.self_test:
        self_test(*args.self_test)
    if not args.assets and not args.self_test:
        parser.error("Provide --self-test or paths to NIF / DDS exports")
    for path in args.assets:
        limit = 128*1024*1024
        if str(path) == "-":
            raw = sys.stdin.buffer.read(limit+1)
        else:
            with path.open("rb") as stream:
                raw = stream.read(limit+1)
        need(len(raw) <= limit, "File exceeds 128 MiB")
        if raw.startswith(b"DDS "):
            print(path, dds(raw))
        else:
            root, parts = round_trip(args.round_trip, raw) if args.round_trip else inspect(raw)
            for name, item in parts.items():
                print(path, root, name, item["vertices"], "vertices,", item["multi"], "with multiple bones,",
                      item["partitions"], "partitions")
