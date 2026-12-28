"""Make a local desktop DDNG override, or inspect script dependency checks."""
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile
import argparse
import hashlib
import sys

from papyrus import Script


SKYRIM = 'skee64.dll'
VR = 'skeevr.dll'
BACKEND = 'OpenRaceMenuBackend.dll'
LIMIT = 16 << 20
SCRIPT = 'Scripts/zadBQ00.pex'


def read(path):
    with path.open('rb') as stream:
        raw = stream.read(LIMIT + 1)
    if len(raw) > LIMIT:
        raise ValueError('Script exceeds 16 MiB')
    return raw


def patch(raw):
    script = Script(SCRIPT, raw, instructions=True)
    if script.name != 'zadbq00' or script.parent != 'zadbasedevicequest':
        raise ValueError('Expected the DDNG zadBQ00 quest')
    entry = ('', 'checknativeplugins')
    code = script.instructions.get(entry, [])
    probes = [(i, a[3:]) for i, (op, a) in enumerate(code)
              if op == 25 and a[:2] == ['zadnativefunctions', 'plugininstalled']]
    if ([args for _, args in probes] != [['mfgfix.dll'], [SKYRIM], [VR]] or
            not any(op == 25 and a[:2] == ['debug', 'messagebox'] and len(a) == 4
                    and type(a[3]) is str and SKYRIM in a[3].lower()
                    for op, a in code[probes[-1][0] + 1:])):
        raise ValueError('Unsupported or already patched DDNG startup check')
    # A PEX string is shared by all references to its index. Refuse to
    # redirect other checks, configuration defaults or dynamic uses.
    references = [(key, i) for key, body in script.instructions.items()
                  for i, (_, args) in enumerate(body) for arg in args
                  if type(arg) is str and arg.lower() == VR]
    if (references != [(entry, probes[-1][0])] or
            any(type(v) is str and v.lower() == VR for v in script.initial.values()) or
            script.strings.count(VR) != 1 or any(s.lower() == BACKEND.lower() for s in script.strings)):
        raise ValueError('Ambiguous or previously modified DLL check')

    # Only replace the spare VR probe on desktop. The original desktop
    # check, warning branch and all instruction offsets stay intact.
    pos = script.payload + 2
    for _ in range(script.strings.index(VR)):
        pos += 2 + int.from_bytes(raw[pos:pos+2], 'big')
    end = pos + 2 + len(VR)
    if raw[pos+2:end] != VR.encode():
        raise ValueError('Unexpected string table layout')
    updated = raw[:pos] + len(BACKEND).to_bytes(2, 'big') + BACKEND.encode() + raw[end:]
    verified = Script(SCRIPT, updated, instructions=True)
    code[probes[-1][0]][1][3] = BACKEND
    if verified.instructions != script.instructions or verified.initial != script.initial:
        raise ValueError('Generated script failed verification')
    return updated


def generate(path, out):
    if path.name.lower() != 'zadbq00.pex' or out.suffix.lower() != '.zip':
        raise ValueError('Select zadBQ00.pex and a new .zip output file')
    raw = read(path)
    result = patch(raw)
    with ZipFile(out, 'x', compression=ZIP_DEFLATED) as archive:
        archive.writestr(SCRIPT, result)
        archive.comment = ('Local DDNG desktop override. Changed VR probe to ' + BACKEND +
                           '. Original SHA256 ' + hashlib.sha256(raw).hexdigest()).encode('ascii')
    return out


def inspect(path):
    """Report direct probes without running any of the supplied scripts."""
    raw = read(path)
    script = Script(path, raw)
    rows = set()
    for state, caller, target, method, args in script.invocations:
        site = f'{script.name}.{state + "." if state else ""}{caller} -> {target}.{method}'
        if target == 'nioverride':
            rows.add(site)
        for arg in args:
            if type(arg) is str and arg.lower() in ('skee', SKYRIM, VR, BACKEND.lower(), 'nioverride.pex'):
                rows.add(f'{site}({arg})')
    if not rows and b'skee64.dll' in raw.lower():
        rows.add(f'{script.name} mentions skee64.dll without a direct call argument')
    return sorted(rows)


def choose():
    from tkinter import Tk, filedialog, messagebox
    window = Tk()
    window.withdraw()
    try:
        path = filedialog.askopenfilename(title='Desktop DDNG only — select the winning zadBQ00.pex',
                                          filetypes=[('DDNG quest', 'zadBQ00.pex')])
        if not path:
            return
        out = filedialog.asksaveasfilename(title='Create a separate override outside Skyrim',
                                         initialfile='DDNG-OpenRaceMenu-desktop.zip', defaultextension='.zip')
        if not out:
            return
        generate(Path(path), Path(out))
        messagebox.showinfo('DDNG desktop override', 'Install the new ZIP after DDNG on desktop Skyrim only. '
                            'Disable it before updating DDNG.\n\n' + out)
    except (OSError, ValueError) as error:
        messagebox.showerror('Could not create DDNG override', str(error))
    finally:
        window.destroy()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('script', nargs='?', type=Path, help='Desktop DDNG zadBQ00.pex')
    parser.add_argument('--out', type=Path, help='New override ZIP outside the game directory')
    parser.add_argument('--inspect', type=Path, help='Read-only report for one PEX or a loose Scripts folder')
    args = parser.parse_args()
    if args.inspect and not (args.script or args.out):
        files = [args.inspect] if args.inspect.is_file() else sorted(
            p for p in args.inspect.iterdir() if p.is_file() and p.suffix.lower() == '.pex')
        if not files:
            parser.error('No loose PEX scripts in the selected folder')
        failed = 0
        for path in files:
            try:
                for row in inspect(path):
                    print(row)
            except (OSError, ValueError) as error:
                failed += 1
                print(f'Unable to inspect {path.name}: {error}', file=sys.stderr)
        print(f'Scanned {len(files)-failed} of {len(files)} files. Dynamic and native checks may be absent.')
        if failed:
            sys.exit('Incomplete inspection')
    elif args.script and args.out and not args.inspect:
        print('Created', generate(args.script, args.out))
    elif len(sys.argv) == 1:
        choose()
    else:
        parser.error('Supply a script and --out, or --inspect alone')


if __name__ == '__main__':
    try:
        main()
    except (OSError, ValueError, ImportError) as error:
        sys.exit(str(error))
