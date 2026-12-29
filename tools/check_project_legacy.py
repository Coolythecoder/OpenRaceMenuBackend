"""Check a local Project Legacy Scripts directory against compiled ORM scripts.

Only vessel and dummy Papyrus functions run in the bounded test host. All game,
JContainers and native plugin calls use in-memory fixtures. No DLLs are loaded.
"""
import argparse
from itertools import product
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tests'))
from PapyrusHost import Host
from check_scripts import native_contract, providers, version_contract
from papyrus import Script, check


VESSEL = 'pl_vesselactor'
DUMMY = 'pl_dummyactorscript'
SLOT = 'PL_Slot3'
NAME = 'A Test Character'
NIF = f'Data/Meshes/CharGen/Exported/{NAME}.nif'
PRESET = f'Data/SKSE/Plugins/ProjectLegacy/{NAME}.jslot'
NODE = 'Body [Ovl0]'

# These tags exercise the client's four JContainers branches. They are not
# ORM's serializer tags (which use 4 for floats and 5 for booleans).
VALUES = [
    {'key': 8, 'index': -1, 'type': 1, 'data': 0.625},
    {'key': 9, 'index': 0, 'type': 2, 'data': 'overlays/test.dds'},
    {'key': 7, 'index': -1, 'type': 3, 'data': -12345},
    {'key': 20, 'index': 0, 'type': 4, 'data': 1},
]


class Services:
    def __init__(self, *, external=False, ece=False, nif=False, success=True, female=False, preset=True):
        self.calls = []
        self.files = {NIF: nif, PRESET: preset}
        self.results = {
            'chargen': {'isexternalenabled': external, 'savecharacter': None,
                        'saveexternalcharacter': None, 'loadcharacterex': success,
                        'loadexternalcharacterex': success},
            'game': {'getmodbyname': 1 if ece else 255, 'getplayer': 'player'},
            VESSEL: {'fixuppresethair': 0},
            'player': {'getactorbase': 'playerbase'},
            'playerbase': {'getfacetextureset': 'texture', 'gethaircolor': 'hair'},
            'actor': {'getactorbase': 'base'},
            'base': {'getsex': int(female), 'getnumheadparts': 0,
                     'setfacetextureset': None, 'sethaircolor': None},
        }

    def __call__(self, target, method, *args):
        if target == 'debug' and method == 'trace':
            return
        if target == 'jcontainers' and method == 'fileexistsatpath':
            self.calls.append((target, method, *args))
            return self.files[args[0]]
        if target == 'jvalue' and method == 'readfromfile':
            self.calls.append((target, method, *args))
            return {'overrides': [{'node': NODE, 'values': VALUES}]}
        if target == 'jmap' and method in ('getobj', 'getstr', 'getint', 'getflt'):
            return args[0].get(args[1], args[2])
        if target == 'jarray' and method == 'count':
            return len(args[0])
        if target == 'jarray' and method == 'getobj':
            return args[0][args[1]]
        self.calls.append((target, method, *args))
        if target != 'nioverride':
            return self.results[target][method]


def verify(actual, expected):
    # Plain Python equality would accept integer 1 in place of boolean true.
    if repr(actual) != repr(expected):
        raise ValueError(f'Expected {expected!r}, got {actual!r}')


def replay(scripts):
    methods = scripts[VESSEL].methods
    verify(methods.get('exportslotface'), ('none', ['string'], 1))
    verify(methods.get('loadslotface'), ('bool', ['actor', 'race', 'string'], 1))
    verify(methods.get('applypresetoverlays'), ('none', ['actor', 'string'], 1))

    for external, ece in product((False, True), repeat=2):
        services = Services(external=external, ece=ece)
        Host(scripts, VESSEL, services).call('ExportSlotFace', SLOT)
        save = 'saveexternalcharacter' if external or ece else 'savecharacter'
        expected = [('chargen', 'isexternalenabled')]
        if not external:
            expected.append(('game', 'getmodbyname', 'EnhancedCharacterEdit.esp'))
        verify(services.calls, expected + [('chargen', save, SLOT)])

    for nif, success, female, preset in product((False, True), repeat=4):
        services = Services(nif=nif, success=success, female=female, preset=preset)
        host = Host(scripts, VESSEL, services)
        verify(host.call('LoadSlotFace', 'actor', 'race', NAME), success)
        load = 'loadexternalcharacterex' if nif else 'loadcharacterex'
        expected = [('jcontainers', 'fileexistsatpath', NIF),
                    ('chargen', load, 'actor', 'race', NAME, 15)]
        if not nif:
            expected.append((VESSEL, 'fixuppresethair', 'actor', NAME))
        if success:
            expected.append(('jcontainers', 'fileexistsatpath', PRESET))
            if preset:
                expected.extend([('jvalue', 'readfromfile', PRESET), ('nioverride', 'addoverlays', 'actor')])
                for kind, item in zip(('float', 'string', 'int', 'bool'), VALUES):
                    data = bool(item['data']) if kind == 'bool' else item['data']
                    expected.append(('nioverride', 'addnodeoverride' + kind, 'actor', female, NODE,
                                     item['key'], item['index'], data, True))
                expected.append(('nioverride', 'updatemodelweight', 'actor'))
        verify([call for call in services.calls if call[0] not in ('game', 'actor', 'player', 'base', 'playerbase')],
               expected)


def staging(scripts):
    """Run the real staging loop, including a failed switch followed by retry."""
    # Supply the inherited, read-only ObjectReference coordinates for trace strings.
    for axis in 'xyz':
        scripts[DUMMY].properties.setdefault(axis, ('float', 1, '::mock_' + axis))
    for failures in (0, 1, 6):
        services = Services(preset=False)
        events = []
        active = 'target'
        attempts = 0

        def stage(target, method, *args):
            nonlocal active, attempts
            if target is host:
                if method == 'setrace':
                    active = args[0]
                    events.append(('stage', active))
                elif method == 'getrace':
                    return active
                elif method == 'getscale':
                    return 1.0
                elif method == 'is3dloaded':
                    return True
                elif method in ('getparentcell', 'moveto', 'setscale'):
                    return None
                else:
                    target = 'actor'
                if target is host:
                    return None
            if target == 'utility' and method == 'wait':
                return None
            if target == DUMMY and method == 'deletefacegendata':
                return True
            if target == VESSEL and method in ('stageslotforload', 'acquirechargenlock',
                                              'releasechargenlock', 'unstageslotafterload'):
                events.append((method, *args))
                return True
            if target == 'chargen' and method == 'loadcharacterex':
                verify(args, (host, 'target', NAME, 15))
                events.append(('load', active))
                attempts += 1
                if attempts <= failures:
                    return False
                active = args[1]
                host.fields['raceswitchcomplete'] = True
                return True
            return services(target, method, *args)

        host = Host(scripts, DUMMY, stage)
        host.fields.update({'::mock_' + axis: 0.0 for axis in 'xyz'})
        host.fields.update({'::slotname_var': NAME, '::slotindex_var': 3})
        verify(host.call('LoadSlotFaceFFStaged', 'from', 'to', 'invisible', 'target'), failures < 6)
        verify(events, [('stage', 'invisible'), ('stageslotforload', 3, NAME), ('acquirechargenlock',)]
               + [('load', 'invisible')] * min(6, failures + 1)
               + [('releasechargenlock',), ('unstageslotafterload', 3, NAME)])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('backend', type=Path, help='Compiled ORM Scripts directory')
    parser.add_argument('legacy', type=Path, help='Extracted Project Legacy Scripts directory')
    args = parser.parse_args()
    scripts = providers(args.backend, instructions=True)
    version_contract(scripts)
    native_contract(scripts)
    clients = [Script(path, instructions=path.stem.lower() in (VESSEL, DUMMY))
               for path in args.legacy.iterdir() if path.suffix.lower() == '.pex']
    for name in (VESSEL, DUMMY):
        if sum(1 for s in clients if s.name == name and s.instructions) != 1:
            raise SystemExit(f'Expected {name}.pex in the Project Legacy Scripts directory')
    errors = check(scripts, clients)
    if errors:
        raise SystemExit('\n'.join(errors))
    sites = [(target, method) for s in clients for target, method, _ in s.calls if target in scripts]
    scripts.update({s.name: s for s in clients if s.name in (VESSEL, DUMMY)})
    replay(scripts)
    staging(scripts)
    print(f'{len(clients)} client scripts, {len(sites)} calls to {len(set(sites))} ORM methods. '
          '4 export, 16 load/overlay and 3 staging scenarios passed with mocked natives.')


if __name__ == '__main__':
    main()
