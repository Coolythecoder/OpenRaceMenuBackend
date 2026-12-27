"""Read-only D3D11 test for local overlay assets. Never launches Skyrim."""
import argparse
from collections import Counter
from pathlib import Path
import struct
import subprocess
import sys


def masks(program, files):
    """Stream one texture at a time and validate the engine-independent draw."""
    stats = Counter()
    errors = 0
    with subprocess.Popen([str(program), "--masks"], stdin=subprocess.PIPE, stdout=subprocess.PIPE) as proc:
        try:
            for path in files:
                if not 128 <= path.stat().st_size <= 128 << 20:
                    print(path.name, "outside test size limit", file=sys.stderr)
                    errors += 1
                    continue
                data = path.read_bytes()
                proc.stdin.write(struct.pack("<I", len(data)))
                proc.stdin.write(data)
                proc.stdin.flush()
                line = proc.stdout.readline().split()
                if len(line) != 5:
                    print(path.name, "could not draw", file=sys.stderr)
                    errors += 1
                    if proc.poll() is not None:
                        break
                    continue
                w, h, fmt, mips, changed = map(int, line)
                header_h, header_w = struct.unpack_from("<II", data, 12)
                if (w, h) != (header_w, header_h) or not 1 <= mips <= 14 or not 0 <= changed <= 128**2:
                    raise ValueError(f"{path.name} invalid draw metadata")
                stats[w, h, fmt, mips, bool(changed)] += 1
        finally:
            proc.stdin.close()
        if proc.wait() != 0:
            raise RuntimeError(f"EffectsTests exited with {proc.returncode}")
    for (w, h, fmt, mips, changed), n in sorted(stats.items()):
        signal = "visible signal" if changed else "no signal at 128px"
        print(f"{n} at {w}x{h}, DXGI {fmt}, {mips} mips, {signal}")
    print(f"{sum(stats.values())} decoded and composited, {errors} failed")
    return bool(errors or not stats)


def compare(program, folder):
    count = errors = 0
    for ext, flag in [("fx", "--source"), ("cso", "--compare")]:
        for path in sorted(folder.rglob("*."+ext)):
            if not path.is_file() or path.stat().st_size > 1 << 20:
                continue
            with path.open("rb") as data:
                run = subprocess.run([str(program), flag, path.stem], stdin=data)
            errors += run.returncode != 0
            count += 1
    print(f"{count} comparisons, {errors} failed")
    return bool(errors or not count)


def registrations(base, clients, files):
    from papyrus import Script, check
    provider = Script(base)
    if provider.name != 'racemenubase':
        raise ValueError("Expected a compiled RaceMenuBase script")
    paths = {str(p).replace('\\', '/').lower().split('/textures/')[-1] for p in files}
    for client in clients:
        script = Script(client)
        if script.parent != provider.name:
            raise ValueError(f"{client.name} does not extend RaceMenuBase")
        problems = check({provider.name: provider}, [script])
        for method, signature in script.methods.items():
            if method.endswith("paintrequest") and provider.methods.get(method, ())[:2] != signature[:2]:
                problems.append(f"{method} signature")
        calls = Counter(method for target, method, _ in script.calls
                        if target in ('self', 'parent') and method.startswith('add') and 'paint' in method)
        literals = {s.replace('\\', '/').lower().removeprefix('textures/')
                    for s in script.strings if s.lower().endswith('.dds')}
        if problems or not calls or not literals or not literals.issubset(paths):
            raise ValueError(f"{client.name} call or texture mismatch {problems}, "
                             f"{len(literals - paths)} unresolved DDS literals")
        print(f"{client.name} -- {dict(calls)}, {len(literals)} local texture paths")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("--program", type=Path, default=Path("build/plugin/EffectsTests.exe"))
    parser.add_argument("--compare-effects", action="store_true",
                        help="Compare locally supplied NiOverride .fx and .cso effect files")
    parser.add_argument("--base", type=Path, help="Compiled RaceMenuBase.pex for checking add-on calls")
    parser.add_argument("--client", action="append", type=Path, default=[], help="A compiled paint add-on")
    args = parser.parse_args()
    if not args.directory.is_dir() or not args.program.is_file():
        parser.error("Supply the asset directory and an EffectsTests build")
    if args.compare_effects:
        return compare(args.program.resolve(), args.directory)
    files = [p for p in sorted(args.directory.resolve().rglob("*.dds")) if p.is_file()]
    if args.client:
        if not args.base:
            parser.error("Specify --base with --client")
        registrations(args.base, args.client, files)
    return masks(args.program.resolve(), files)


if __name__ == "__main__":
    raise SystemExit(main())
