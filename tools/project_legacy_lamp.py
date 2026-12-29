"""Build a local ReLight override for the 24 December 2026 Project Legacy pack."""
import argparse
from hashlib import sha256
from io import BytesIO
import json
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

from master_references import fields, records


TARGET = 'SKSE/Plugins/Relight/Configs/ProjectLegacy/wizardlamp.json'
ESP_HASH = 'f93f9c1634d315dbb2b5769983f1b95168279cc0273ade3471f454bc3204ae4b'
JSON_HASH = '438d9cba86de1adedcadd04c012831262131c2f6c6e79005242d2c365262a729'
PLACED = 0x1DD167
BASE = 0x1D8064


def original(path, name, limit, digest):
    if path.name.casefold() != name.casefold() or not path.is_file():
        raise ValueError(f'Expected an extracted {name} file')
    with path.open('rb') as stream:
        data = stream.read(limit + 1)
    if len(data) > limit or sha256(data).hexdigest() != digest:
        raise ValueError(f'Unsupported or edited {name}. Use the original 2026-12-24 files.')
    return data


def verify_lamp(plugin):
    # In this full ESP the on-disk prefix is the number of TES4 masters.
    size = int.from_bytes(plugin[4:8], 'little')
    prefix = sum(tag == b'MAST' for tag, _ in fields(plugin[24:24 + size])) << 24
    base = prefix | BASE
    placements = []
    lamps = []
    for kind, form, body in records(BytesIO(plugin)):
        if kind == b'REFR':
            for tag, value in fields(body):
                if tag == b'NAME' and value == base.to_bytes(4, 'little'):
                    placements.append(form)
        elif kind == b'STAT' and form == base:
            lamps.extend(bytes(value) for tag, value in fields(body) if tag == b'EDID')
    if placements != [prefix | PLACED] or lamps != [b'aaBennyStaticWizardLamp\0']:
        raise ValueError('Expected one wizard lamp placement linked to the named static')


def generate(plugin, config, output):
    if output.suffix.lower() != '.zip':
        raise ValueError('Select a new .zip output file')
    verify_lamp(original(plugin, 'Project Legacy.esp', 1 << 20, ESP_HASH))
    data = original(config, 'wizardlamp.json', 4096, JSON_HASH)
    old = f'0x{PLACED:X}~Project Legacy.esp'
    new = f'0x{BASE:X}~Project Legacy.esp'
    expected = json.loads(data)
    if expected.get('baseID') != old or data.count(old.encode()) != 1:
        raise ValueError('Expected the original placed reference as the sole baseID')
    expected['baseID'] = new
    patched = data.replace(old.encode(), new.encode())
    if json.loads(patched) != expected:
        raise ValueError('Unexpected changes to the lamp configuration')
    with ZipFile(output, 'x') as archive:
        archive.writestr(ZipInfo(TARGET), patched, compress_type=ZIP_DEFLATED)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('plugin', type=Path, help='Extracted Project Legacy.esp')
    parser.add_argument('config', type=Path, help='Original Mood Pack wizardlamp.json')
    parser.add_argument('output', type=Path, help='New override ZIP outside the game')
    args = parser.parse_args()
    try:
        generate(args.plugin, args.config, args.output)
    except (OSError, ValueError) as error:
        parser.error(str(error))
    print(f'Created {args.output} with {TARGET} targeting 0x{BASE:X}')


if __name__ == '__main__':
    main()
