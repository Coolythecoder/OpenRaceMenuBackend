"""Compare compiled Papyrus providers and check locally supplied add-ons, without writing to game data."""
import argparse
import hashlib
import json
from pathlib import Path

from papyrus import Script, check, hierarchy, lookup

NAMES = ('CharGen', 'NiOverride', 'RaceMenuBase', 'RaceMenu', 'RaceMenuLoad', 'RaceMenuPlugin')
EXTENSIONS = {'orminverse', 'ormmenuaction', 'ormpaintrows', 'ormrecoverquest', 'ormmenulabels',
              'ormrequestpaints', 'ormpaintrevision', 'ormgetpaints', 'ormrecordpaints', 'ormgetskintextures'}
# Normalized native method names, return and parameter types, flags and
# argument names from an independently inspected 0.5.0.0 script set.
NATIVE = {
    'chargen': (13, '15ca9a32fd022b6fdecb51b7896f9cdf992697fb11db555591b35b0acfbf0e08'),
    'nioverride': (177, 'c5d0c4d3d18e97f346534b35907607d790a443a3faf1ac841dd4bec8dfa13c2a'),
}


def providers(folder, instructions=False):
    result = {}
    for name in NAMES:
        script = Script(Path(folder) / (name + '.pex'), instructions=instructions)
        if script.name != name.lower():
            raise ValueError(f'Wrong script object in {script.path}')
        result[script.name] = script
    return result


def native_contract(scripts):
    for name, expected in NATIVE.items():
        script = scripts[name]
        entries = [(key, *sig, script.parameters['', key])
                   for key, sig in sorted(script.methods.items()) if sig[2] & 2 and key not in EXTENSIONS]
        digest = hashlib.sha256(json.dumps(entries, separators=(',', ':')).encode()).hexdigest()
        if (len(entries), digest) != expected:
            raise ValueError(f'{name} changed the reference native calling contract ({len(entries)} declarations)')
    return sum(n for n, _ in NATIVE.values())


def version_contract(scripts):
    """The script compatibility levels are separate from the native plugin version."""
    for name, method, level in (('nioverride', 'getscriptversion', 8),
                                ('chargen', 'getscriptversion', 4),
                                ('racemenubase', 'getscriptversionrelease', 7)):
        script = scripts[name]
        body = (script.instructions or {}).get(('', method))
        if (script.methods.get(method) != ('int', [], 1) or body != [(26, [level])]
                or type(body[0][1][0]) is not int):
            raise ValueError(f'{name}.{method} must return compatibility level {level}')


def compare(scripts, reference):
    issues = []
    for name, old in sorted(reference.items()):
        cur = scripts.get(name)
        if cur is None:
            issues.append(f'Missing object {name}')
            continue
        if old.parent != cur.parent or old.start_state != cur.start_state:
            issues.append(f'{name} parent or initial state differs')
        for prop, info in old.properties.items():
            if info != cur.properties.get(prop):
                issues.append(f'{name} property {prop} differs')
            if info[2] and old.variables.get(info[2]) != cur.variables.get(info[2]):
                issues.append(f'{name} property storage {prop} differs')
        for state, methods in old.states.items():
            if state not in cur.states:
                issues.append(f'{name} missing state {state}')
            for method, sig in methods.items():
                if not state and name in NATIVE and method in ('onbeginstate', 'onendstate'):
                    continue  # CK's implicit events on globals, supplied by the VM
                if sig != lookup(scripts, cur, method, state):
                    issues.append(f'{name}.{state}.{method} signature differs')
                    continue
                key = (state, method)
                actual = next((p.parameters[key] for p in hierarchy(scripts, cur) if key in p.parameters), None)
                # The public getters have constant return operands in this reference.
                before = (old.instructions or {}).get(key)
                if (before and len(before) == 1 and before[0][0] == 26
                        and type(before[0][1][0]) in (int, float, bool, str)):
                    after = next((p.instructions[key] for p in hierarchy(scripts, cur)
                                  if p.instructions and key in p.instructions), None)
                    if (after != before or type(after[0][1][0]) is not type(before[0][1][0])):
                        issues.append(f'{name}.{method} constant result differs')
                if old.parameters[key] != actual:
                    issues.append(f'{name}.{state}.{method} parameter names differ')
    return issues


def engine(folder, archive=None):
    result = {}
    names = ('Form', 'Quest', 'ReferenceAlias', 'Alias', 'ObjectReference', 'Actor',
             'ActorBase', 'Game', 'Math', 'NetImmerse', 'UI', 'Race', 'SKSE', 'StringUtil')
    for name in names:
        file = Path(folder) / (name + '.pex')
        if file.is_file():
            script = Script(file)
            if script.name != name.lower():
                raise ValueError(f'Unexpected engine script name in {file}')
            result[script.name] = script
    if archive:
        from skyrim_archive import entries
        # Loose scripts take precedence over the base game's archive.
        want = {'scripts\\' + name.lower() + '.pex' for name in names if name.lower() not in result}
        for path, data in entries(archive, want.__contains__):
            script = Script(path, data)
            if path != 'scripts\\' + script.name + '.pex':
                raise ValueError(f'Unexpected archived script name in {path}')
            result.setdefault(script.name, script)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('scripts', type=Path)
    parser.add_argument('--reference', type=Path, help='Optional directory containing the six reference PEX files')
    parser.add_argument('--engine', type=Path, help='Optional directory containing inherited engine PEX files')
    parser.add_argument('--engine-archive', type=Path, help='Optional Skyrim - Misc.bsa containing ReferenceAlias')
    parser.add_argument('--clients', type=Path, nargs='*', default=[])
    args = parser.parse_args()
    scripts = providers(args.scripts, instructions=True)
    version_contract(scripts)
    count = native_contract(scripts)
    problems = []
    if args.reference:
        reference = providers(args.reference, instructions=True)
        problems.extend(compare(scripts, reference))
    clients = [Script(path) for path in args.clients]
    if args.engine:
        clients.extend(scripts.values())
        scripts.update(engine(args.engine, args.engine_archive))
    problems.extend(check(scripts, clients))
    if problems:
        raise SystemExit('\n'.join(problems))
    print(f'{count} native contracts verified. Checked resolved calls in {len(clients)} scripts.')


if __name__ == '__main__':
    main()
