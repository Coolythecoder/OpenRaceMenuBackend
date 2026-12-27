"""Inspect locally supplied PEX clients and replay selected calls against the compiled backend."""
from collections import Counter
from pathlib import Path
import argparse
import re
import subprocess
import sys

from check_package import version_info
from check_scripts import providers, engine
from papyrus import Script, check, lookup
from skyrim_archive import entries

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tests'))
from PapyrusHost import Host
from PapyrusTests import World

MAX_SCRIPT = 16 << 20
CLIENT_NAMES = re.compile(b'nioverride|racemenu|chargen', re.I)


class ClientWorld(World):
    """Only the services used on the exercised paths in the client scripts."""
    def __init__(self, bridge):
        super().__init__()
        self.bridge = bridge
        self.menu = {'RaceSex Menu'}
        self.transforms = {'getnodetransformposition': [1., 2., 3.],
                           'getnodetransformrotation': [10., -15., 25.],
                           'getnodetransformscale': 1.125}

    def __call__(self, target, name, *args):
        if target == 'nioverride' and name in self.transforms:
            self.calls.append((target, name, args))
            value = self.transforms[name]
            return value[:] if isinstance(value, list) else value
        if ((target == 'nioverride' and name in ('enabletinttexturecache', 'releasetinttexturecache')) or
                (target == 'ui' and name in ('invokeform', 'invokebool', 'invokeint'))):
            self.calls.append((target, name, args))
            return
        if name == 'getleveledactorbase':
            return 'npc'
        if name == 'getpluginversion':
            return self.bridge if args[0].lower() == 'skee' else -1
        if name == 'createstringarray':
            assert type(args[0]) is int and 0 <= args[0] <= 4096
            return [args[1]] * args[0]
        if name in ('getversion', 'getversionrelease', 'getversionminor', 'getversionmajor'):
            return 0
        if name == 'getmodbyname':
            return 255
        if name == 'jsoninfolder':
            return []
        if name == 'split':
            return args[0].split(args[1])
        if name == 'find':
            return args[0].find(args[1], args[2])
        if name == 'getlength':
            return len(args[0])
        if name == 'substring':
            return args[0][args[1]:][:args[2]] if args[2] else args[0][args[1]:]
        if name == 'clearbodymorphkeys':
            self.morphs = {k: v for k, v in self.morphs.items() if (k[0], k[2]) != args}
        if name in ('updatemodelweight', 'addnodetransformposition', 'removenodetransformposition',
                    'addnodetransformrotation', 'removenodetransformrotation', 'setnodedestination',
                    'removenodedestination', 'clearbodymorphkeys', 'trace'):
            self.calls.append((target, name, args))
            return True
        return super().__call__(target, name, *args)


def records(folders, archives):
    for directory in folders:
        for file in sorted(directory.glob('*.pex')):
            if file.stat().st_size > MAX_SCRIPT:
                raise ValueError(f'{file.name} exceeds the script inspection limit')
            yield file, file.read_bytes()
    for archive in archives:
        for path, raw in entries(archive, lambda n: n.startswith('scripts\\') and n.endswith('.pex')):
            yield archive / path.split('\\')[-1], raw


def relevant(script, providers):
    return (script.parent in providers or any(target in providers for target, _, _ in script.calls) or
            any(t in providers for t in script.variables.values()) or
            any(t in providers for types in script.locals.values() for t in types.values()) or
            any(t in providers for args in script.parameters.values() for _, t in args))


def quote(value):
    if not isinstance(value, str) or not value or len(value) > 1024 or any(ord(c) < 32 for c in value):
        raise ValueError('Invalid client name')
    return '"' + value.replace('\\', '\\\\').replace('"', '\\"') + '"'


def trace(name, key, value, update):
    return f'{quote(name)} {quote(key)} {value} {int(update)}\n'


def replay(slots, exe):
    if not slots:
        return
    subprocess.run([str(exe.resolve()), '--trace'], input=''.join(slots).encode('utf-8'), check=True, timeout=180)


def xpmse_owners(host, world):
    # Distinct nonzero values make a wrong owner visible even when the signature matches.
    cases = ((0, 'XPMSE.esp', .125), (1, 'XPMSE', -.25), (2, 'RSMBodyGen', .625))
    for _, owner, value in cases:
        world.morphs['npc1', 'Weapon', owner] = value
    world.calls.clear()
    for level, owner, expected in cases:
        assert host.call('readxpmsedata', 'npc1', 'Weapon', level) == expected, (level, owner)
    assert world.args('getbodymorph') == [('npc1', 'Weapon', owner) for _, owner, _ in cases]


def simulate(script, scripts, plugin_version, slots):
    world = ClientWorld(plugin_version)
    host = Host({**scripts, script.name: script}, script.name, world)
    host.budget = 2000000
    world.quest = host
    if script.name == 'obodynative':
        host.call('markforreprocess', 'player')
        assert world.morphs == {('player', 'obody_processed', 'OBody'): 0.0}
        for (_, name, key), value in world.morphs.items():
            slots.append(trace(name, key, value, False))
        return 'MarkForReprocess emitted the zero marker'
    if script.name in ('racemenumorphscbbe', '_racemenumorphshimbo'):
        world.female = 'himbo' not in script.name
        if 'checknioverride' in script.methods:
            assert host.call('checknioverride')
        host.call('oninit')
        world.invoke('RSM_CategoriesInitialized')
        world.invoke('RSM_Initialized')
        rows = world.output['RSM_AddSliders']
        assert rows and world.output['RSM_AddCategories']
        tested = 0
        for row in list(rows):
            fields = row.split(';;')
            assert len(fields) >= 7
            callback = fields[2]
            if 'reset' in callback.lower():
                continue
            start = len(world.calls)
            world.invoke('RSM_SliderChange', callback, 0.375)
            calls = world.calls[start:]
            written = [a for _, m, a in calls if m == 'setbodymorph']
            updates = [a for _, m, a in calls if m == 'updatemodelweight']
            assert written and updates and all(v == ('player',) for v in updates), callback
            actor, name, key, value = written[-1]
            assert actor == 'player' and value == 0.375 and name and key, callback
            if 'getbodymorph' in script.methods:
                assert host.call('getbodymorph', name) == value
            slots.append(trace(name, key, value, True))
            tested += 1
        assert tested
        return f'{tested} slider changes with model updates, {len(rows)} total controls'
    if script.name in ('racemenupluginxpmse', 'racemenupluginbeast', 'racemenuplugincamera',
                        'racemenupluginfemales', 'racemenupluginsos', 'racemenupluginweapons'):
        host.call('onstartup')
        assert host.fields['_versionvalid']
        camera = script.name == 'racemenuplugincamera'
        kinds = ['position'] if camera else ['position', 'scale']
        if 'getnoderotation' in script.methods:
            kinds.append('rotation')
        for female in (False, True):
            for first in ((False, True) if camera else (False,)):
                for kind in kinds:
                    actor, node, key = 'npc1', 'Arm', 'XPMSE.esp'
                    method = 'getnodetransform' + kind
                    expected = (actor, first, female, node, key) + ((0,) if kind == 'rotation' else ())
                    world.calls.clear()
                    actual = host.call('getnode' + kind, actor, female, node, key, *([first] if camera else []))
                    assert world.args(method) == [expected], (method, world.calls)
                    assert actual == world.transforms[method]
        if 'isnodehidden' in script.methods:
            for scale, hidden in ((1.0, False), (.005, True)):
                world.transforms['getnodetransformscale'] = scale
                assert bool(host.call('isnodehidden', 'npc1', True, 'Arm', 'XPMSE.esp')) == hidden
        if 'readxpmsedata' in script.methods:
            xpmse_owners(host, world)
        return 'version gate, node reads and perspective for both sexes'
    if script.name in ('xpmsemcm', 'xpmseweaponquest', 'xpmseweaponstylescaleeffect'):
        xpmse_owners(host, world)
        return 'three independent body morph owners by save level'
    if script.name == 'sslsystemconfig':
        assert host.call('checksystempart', 'NiOverride')
        assert ('nioverride', 'getscriptversion') in host.methods
        return 'NiOverride capability check through the compiled script version'
    if script.name == 'uidyemenu':
        for _ in range(8):
            world.calls.clear()
            host.call('onloadmenu', 'UIDyeMenu_LoadMenu', '', 0., None)
            host.call('onunloadmenu', 'UIDyeMenu_CloseMenu', '', 0., None)
            calls = [(target, method) for target, method, args in world.calls if isinstance(target, str)]
            assert calls == [('nioverride', 'enabletinttexturecache'), ('ui', 'invokeform'),
                             ('ui', 'invokeform'), ('ui', 'invokebool'), ('ui', 'invokeint'),
                             ('nioverride', 'releasetinttexturecache')], calls
            assert all(args[0] == 'CustomMenu' for t, _, args in world.calls if t == 'ui')
        return 'eight tint cache and menu initialization cycles'
    if script.name == 'cosmeticmenu':
        host.call('oninit')
        for event, method in world.events.items():
            expected = ['form'] if event == 'RSMDT_SendTargetActor' else ['string', 'string', 'float', 'form']
            assert lookup(host.scripts, script, method.lower()) == ('none', expected, 0), (event, method)
        world.invoke('RSMDT_SendMenuName', 'External Menu')
        world.invoke('RSMDT_SendRootName', '_root.')
        host.call(world.events['RSMDT_SendTargetActor'], 'npc1')
        world.invoke('TTM_CategoriesInitialized')
        assert host.fields['prepared'] and host.fields['::_targetactor_var'] == 'npc1'
        assert host.methods.count(('racemenubase', 'oncategoryrequest')) == 1
        world.invoke('RSMDT_SendDataRequest', '', 64.)
        assert host.methods.count(('racemenubase', 'oncategoryrequest')) == 2
        world.invoke('RSMDT_SendRestore')
        assert host.fields['::_targetactor_var'] == 'player' and 'External Menu' not in world.menu
        return 'custom category callback, target routing, data request and player restore'
    if script.name == 'xpmselib':
        for kind, value, neutral in [('position', [1., 2., 3.], [0.] * 3),
                                     ('rotation', [10., 20., 30.], [0.] * 3), ('scale', 1.25, 1.)]:
            for requested, op in ((value, 'add'), (neutral, 'remove')):
                world.calls.clear()
                host.call('setnode' + kind, 'player', True, 'Arm', requested, 'XPMSE')
                expected = [('player', first, True, 'Arm', 'XPMSE') + ((requested,) if op == 'add' else ())
                            for first in (False, True)]
                assert world.args(op + 'nodetransform' + kind) == expected, (kind, op)
                assert world.args('updatenodetransform') == [item[:4] for item in expected]
        for requested, op in (('Back', 'set'), ('', 'remove')):
            world.calls.clear()
            host.call('setnodeparent', 'player', True, 'Arm', requested)
            expected = [('player', first, True, 'Arm') for first in (False, True)]
            assert world.args(op + 'nodedestination') == [r + ((requested,) if requested else ()) for r in expected]
            assert world.args('updatenodetransform') == expected
        return 'both perspectives, add and reset position, rotation, scale and destination'
    if script.name in ('ooobitattoos', 'vwa_script'):
        host.call('oninit')
        world.invoke('RSM_Initialized')
        rows = [row for method, batch in world.output.items() if 'paint' in method.lower() for row in batch]
        assert rows and all(';;' in row and '.dds' in row.lower() for row in rows)
        return f'{len(rows)} paint menu rows'
    return ''


def weapon_scale_cleanup(scripts, bridge):
    """Exercise the indirect effect -> XPMSELib -> NiOverride call path."""
    nodes = {"WEAPON", "SHIELD", "ShieldBack", "PreWEAPON", "PreSHIELD"}
    for female in (False, True):
        world = ClientWorld(bridge)
        world.female = female
        host = Host(scripts, "xpmseweaponstylescaleeffect", world)
        host.fields["thisactor"] = "npc1"
        host.call("cleanupscale")
        removals = world.args("removenodetransformscale")
        # This effect explicitly selects third person for BOTH sexes.
        expected = {("npc1", False, sex, node, "XPMSE.esp") for sex in (False, True) for node in nodes}
        assert len(removals) == len(expected) and set(removals) == expected, removals
        assert world.args("updatenodetransform") == [row[:4] for row in removals]
        world.calls.clear()
        host.call("setnodescale", "npc1", female, "WEAPON", 1.17412, "XPMSE.esp")
        restored = ("npc1", False, female, "WEAPON", "XPMSE.esp", 1.17412)
        assert world.args("addnodetransformscale") == [restored]
        assert world.args("updatenodetransform") == [restored[:4]]


def actor_cleanup(scripts, bridge):
    """Drive the transform cleanup of a locally supplied actor alias. Stub unrelated services."""
    class Alias(Host):
        def call(self, method, *args, **options):
            if method.lower() in ('clearevents', 'gotostate', 'log', 'stopanimating', 'unlockactor',
                                  'restoreactordefaults', 'trackedevent', 'unstrip', 'trytoclear'):
                return None
            return super().call(method, *args, **options)

    class Services(ClientWorld):
        def __call__(self, target, method, *args):
            if method == 'isdead':
                return False
            if target == 'thread' and method == 'synceventdone':
                return
            if method in removals:
                assert target == 'nioverride'
                self.calls.append((target, method, args))
                return removals[method]
            return super().__call__(target, method, *args)

    for female in (False, True):
        for mask in range(4):
            removals = {'removenodetransformposition': bool(mask & 1),
                        'removenodetransformscale': bool(mask & 2)}
            world = Services(bridge)
            config = Host(scripts, 'sslsystemconfig', world)
            enabled = config.call('checksystempart', 'NiOverride')
            assert enabled and ('nioverride', 'getscriptversion') in config.methods
            config.fields[config.script.properties['hasnioverride'][2]] = enabled
            config.fields[config.script.properties['removeheeleffect'][2]] = False
            alias = Alias(scripts, 'sslactoralias', world)
            alias.fields.update({'::actorref_var': 'npc1', 'config': config, 'thread': 'thread',
                                 'isrealfemale': female, 'isplayer': False, 'iscreature': False})
            alias.call('resetactor', state='prepare')
            args = ('npc1', False, female, 'NPC')
            for method in removals:
                assert world.args(method) == [args + ('SexLab.esm',)], (method, world.calls)
            assert world.args('updatenodetransform') == ([args] if mask else []), world.calls


def audit(inputs, scripts, engine_scripts, bridge, replay_exe=None):
    files = mentions = clients = cases = 0
    slots, problems = [], []
    direct = Counter()
    pairs = {}
    weapon = {"xpmselib", "xpmseweaponstylescaleeffect"}
    actor = {"sslsystemconfig", "sslactoralias"}
    for path, data in inputs:
        files += 1
        if not CLIENT_NAMES.search(data):
            continue
        mentions += 1
        try:
            script = Script(path, data, instructions=True)
            if script.name in scripts or not relevant(script, scripts):
                continue
            clients += 1
            direct.update((t, m) for t, m, _ in script.calls if t in scripts)
            errors = check({**scripts, **engine_scripts}, [script])
            if errors:
                problems.extend(errors)
                continue
            if replay_exe and (script.name in weapon or script.name in actor):
                # Keep staged packages and archived variants separate.
                group = pairs.setdefault(path.parent, {})
                if script.name in group:
                    raise ValueError(f'duplicate paired client {script.name}')
                group[script.name] = script
            result = simulate(script, scripts, bridge, slots) if replay_exe else ''
            if result:
                print(f'{path.name} -- {result}')
                cases += 1
        except (ValueError, KeyError, AssertionError, IndexError, RecursionError, TypeError, StopIteration) as error:
            problems.append(f'{path.name} failed {type(error).__name__} {str(error)[:240]}')
    for group in pairs.values():
        if actor <= group.keys():
            actor_cleanup({**scripts, **group}, bridge)
            print('sslActorAlias.pex -- named-state cleanup and conditional refresh for both sexes')
            cases += 1
        if weapon <= group.keys():
            weapon_scale_cleanup({**scripts, **group}, bridge)
            print("XPMSEWeaponStyleScaleEffect.pex -- third-person cleanup for both sexes and weapon rescale")
            cases += 1
    print(f'Inspected {files} PEX files, {mentions} mentions, {clients} dependent clients, '
          f'{sum(direct.values())} direct call sites across {len(direct)} methods')
    print('Direct methods', ', '.join(f'{t}.{m} ({n})' for (t, m), n in sorted(direct.items())))
    if problems:
        raise ValueError('\n'.join(problems[:50]))
    if not clients:
        raise ValueError('No client scripts to verify')
    if replay_exe:
        if not cases:
            raise ValueError('No supported client simulation found')
        replay(slots, replay_exe)
        print(f'{cases} client simulations passed with test game services')
    return clients, cases, direct


def main():
    if not __debug__:
        raise RuntimeError('Run without -O for verification')
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', type=Path, default=ROOT / 'build/plugin')
    parser.add_argument('--engine', type=Path, required=True, help='Engine scripts including SKSE')
    parser.add_argument('--engine-archive', type=Path)
    parser.add_argument('--folder', type=Path, action='append', default=[], help='Folder of loose PEX clients')
    parser.add_argument('--archive', type=Path, action='append', default=[], help='BSA with client scripts')
    parser.add_argument('--staging', type=Path, help='Check staged variants independently of deployment')
    parser.add_argument('--replay', action='store_true', help='Simulate supported trusted clients in a bounded host')
    options = parser.parse_args()
    folders, archives = options.folder, options.archive
    if options.staging:
        for prefix in ('*/', '*/Data/'):
            folders.extend(sorted(options.staging.glob(prefix + 'Scripts')))
            archives.extend(sorted(options.staging.glob(prefix + '*.bsa')))
        print('Staged packages can include disabled or conflicting variants. No activation inferred.')
    if not (folders or archives):
        parser.error('Provide at least one input folder, archive or staging root')
    scripts = providers(options.build / 'scripts', instructions=True)
    bridge = (options.build / 'OpenRaceMenuNative.dll').read_bytes()
    info, identity, flags = version_info(bridge)
    assert identity == b'skee' and flags in {(2, 5), (0, 0)} and info[0] == 1
    version_info(bridge, legacy=flags == (0, 0))
    audit(records(folders, archives), scripts, engine(options.engine, options.engine_archive), info[1],
          options.build / 'NativeAPITests.exe' if options.replay else None)


if __name__ == '__main__':
    main()
