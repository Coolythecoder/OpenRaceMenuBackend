"""Run the compiled companion quests, wrappers and player alias with fake native services."""
from collections import defaultdict
from pathlib import Path
import sys
import struct
import re

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from check_scripts import native_contract, providers, compare, engine, version_contract
from papyrus import Script
from skyrim_archive import entries
from PapyrusHost import Host


class World:
    def __init__(self):
        self.events, self.menu, self.morphs = {}, set(), {}
        self.calls, self.output = [], defaultdict(list)
        self.quest = None
        self.mod, self.female, self.nodes = 255, True, True
        self.success = True
        self.generations = {'announcedSliders': 0, 'model.generation': 0}

    def __call__(self, target, name, *args):
        self.calls.append((target, name, args))
        if name == 'registerformodevent':
            self.events[args[0]] = args[1]
        elif name == 'unregisterformodevent':
            self.events.pop(args[0], None)
        elif name == 'unregisterforallmodevents':
            self.events.clear()
        elif name == 'registerformenu':
            self.menu.add(args[0])
        elif name == 'unregisterformenu':
            self.menu.discard(args[0])
        elif name in ('getplayer', 'getreference'):
            return 'player'
        elif name == 'getowningquest':
            return self.quest
        elif name == 'getactorbase':
            return 'npc'
        elif name == 'getrace':
            return 'race'
        elif name == 'getsex':
            return int(self.female)
        elif name == 'getmodbyname':
            return self.mod
        elif name == 'getformfromfile':
            assert args == (0x801, 'RaceMenu.esp')
            return 'hair'
        elif name == 'loadcharacterpresetex':
            return self.success
        elif name == 'sendmodevent':
            return None
        elif name == 'logicaland':
            return args[0] & args[1]
        elif name == 'ismenuopen':
            return args[0] in self.menu
        elif target == 'ui' and name == 'getint':
            assert args[0] == 'RaceSex Menu' and args[1].startswith('_root.OpenRaceMenu.')
            return self.generations[args[1].removeprefix('_root.OpenRaceMenu.')]
        elif name in ('invokestringa', 'invokestring'):
            assert args[0] in self.menu
            rows = args[2] if isinstance(args[2], list) else [args[2]]
            self.output[args[1].split('.')[-1]].extend(row for row in rows if row)
        elif name == 'hasnode':
            assert args[2] is False
            return self.nodes
        elif name == 'hasnodetransformscale':
            return False
        elif name in ('addnodetransformscale', 'removenodetransformscale', 'updatenodetransform'):
            return True
        elif name == 'hasbodymorph':
            return args in self.morphs
        elif name == 'setbodymorph':
            self.morphs[args[:3]] = args[3]
        elif name == 'getbodymorph':
            return self.morphs.get(args, 0.0)
        elif name == 'clearbodymorph':
            self.morphs.pop(args, None)
        elif name in ('getnumtintmasks', 'getnumplayableraces'):
            return 0
        elif name == 'ormmenulabels':
            assert target == 'chargen' and isinstance(args[0], list)
            return args[0]
        elif name == 'ormpaintrows':
            return [x for x in args[1] if x]
        elif name == 'ormrecordpaints':
            assert target == 'chargen' and args[0] is self.quest
            assert 0 <= args[1] <= 4 and isinstance(args[2], list) and 0 <= args[3] <= 16777215
        elif name in ('ormmenuaction', 'applynodeoverrides', 'ormrecoverquest'):
            return None
        else:
            raise AssertionError(('unexpected call', target, name, args))

    def invoke(self, event, text='', value=0.0):
        method = self.events[event]
        self.quest.call(method, event, text, value, None)

    def args(self, name):
        return [a for _, m, a in self.calls if m == name]


def version_tests(scripts):
    version_contract(scripts)
    world = World()
    assert Host(scripts, 'NiOverride', world).call('GetScriptVersion') == 8
    assert Host(scripts, 'CharGen', world).call('GetScriptVersion') == 4
    assert Host(scripts, 'RaceMenuBase', world).call('GetScriptVersionRelease') == 7
    # An older compatibility level preserves the declaration and can still block a client.
    ni = scripts['nioverride']
    assert ni.methods['ormgetskintextures'] == ('string[]', ['actor', 'bool', 'int'], 3)
    old = Script(ni.path, ni.raw, instructions=True)
    old.instructions['', 'getscriptversion'] = [(26, [6])]
    previous = {**scripts, 'nioverride': old}
    assert compare(previous, scripts) == ['nioverride.getscriptversion constant result differs']
    try:
        version_contract(previous)
    except ValueError as error:
        assert 'nioverride.getscriptversion' in str(error)
    else:
        raise AssertionError('Old NiOverride level accepted')


def quest_tests(scripts):
    world = World()
    quest = world.quest = Host(scripts, 'RaceMenuPlugin', world)
    alias = Host(scripts, 'RaceMenuLoad', world)
    quest.call('OnInit')
    methods = [method for _, method in quest.methods]
    assert methods.index('oninitialized') < methods.index('onstartup')
    assert quest.fields['::_targetactor_var'] == 'player'
    assert quest.fields['::_targetactorbase_var'] == 'npc'
    assert {'RSM_Initialized', 'RSM_Reinitialized', 'RSM_SliderChange', 'RSM_LoadPlugins',
            'RSM_CategoriesInitialized', 'RSMDT_SendPrefix', 'RSMDT_SendDataRequest'} <= world.events.keys()
    world.invoke('RSM_CategoriesInitialized')
    world.invoke('RSM_Initialized')
    rows = [row.split(';;') for row in world.output['RSM_AddSliders']]
    assert len(rows) == 20 and all(len(row) == 9 for row in rows)
    bounds = {row[2]: [round(float(v), 3) for v in row[3:6]] for row in rows}
    assert len(bounds) == 20 and bounds['ChangeHeight'] == [0.25, 2.0, 0.01]
    assert bounds['ChangeHeadSize'] == [0.01, 3.0, 0.01]
    assert bounds['ChangeRightBiceps2'] == [0.1, 2.0, 0.01]
    assert bounds['ChangeShieldScale'] == [0.1, 3.0, 0.01]
    assert len(world.output['RSM_AddCategories']) == 1
    world.invoke('RSM_SliderChange', 'ChangeHeight', 1.2)
    assert world.args('addnodetransformscale') == [
        ('player', first, True, 'NPC', 'RSMPlugin', 1.2) for first in (False, True)]
    world.invoke('RSM_SliderChange', 'ChangeHeight', 1.0)
    assert world.args('removenodetransformscale') == [
        ('player', first, True, 'NPC', 'RSMPlugin') for first in (False, True)]
    assert len(world.args('updatenodetransform')) == 4
    world.output.clear()
    world.female = False
    world.invoke('RSM_Reinitialized')
    assert len(world.output['RSM_AddSliders']) == 14
    assert not world.output['RSM_AddCategories']
    world.output.clear()
    world.nodes = False
    world.invoke('RSMDT_SendPrefix', 'EXT')
    assert 'RSM_SliderChange' not in world.events and 'EXT_SliderChange' in world.events
    world.invoke('RSMDT_SendMenuName', 'External Menu')
    world.invoke('RSMDT_SendRootName', '', 0)
    quest.call('OnReceiveTargetActor', 'second')
    world.invoke('RSMDT_SendDataRequest', '', 32.0)
    assert len(world.output['RSM_AddSliders']) == 5 and not world.output['RSM_AddCategories']
    world.invoke('EXT_SliderChange', 'ChangeHeight', 1.1)
    assert world.args('addnodetransformscale')[-1][0] == 'second'
    world.invoke('RSMDT_SendRestore')
    assert world.menu == {'RaceSex Menu'} and 'EXT_SliderChange' not in world.events
    assert quest.fields['::_targetactor_var'] == 'player'
    for event, expected in [('onload', 'on3dloaded'), ('oncellload', 'oncellloaded'),
                            ('onraceswitchcomplete', 'onchangerace'), ('onplayerloadgame', 'ongamereload')]:
        quest.methods.clear()
        alias.call(event)
        assert expected in [name for _, name in quest.methods]
    # Add-on bursts cross the 64 element buffer limit. Every row must arrive once.
    world.output.clear()
    quest.fields['building'] = True
    for i in range(139):
        quest.call('AddWarpaint', str(i), f'test{i}.dds')
    quest.call('FlushBuffer', 1)
    assert world.output['RSM_AddWarpaints'] == [f'{i};;test{i}.dds' for i in range(139)]
    assert quest.fields['paintrows'] is None and not quest.fields['paintcount']


def menu_label_tests(scripts):
    class Labels(World):
        def __call__(self, target, name, *args):
            result = super().__call__(target, name, *args)
            if name == 'ormmenulabels':
                return [row.replace('$Title', 'Translated') if row else row for row in result]
            return result

    world = Labels()
    addon = world.quest = Host(scripts, 'RaceMenuPlugin', world)
    addon.call('OnInit')
    for method, category, row in (
            ('AddCategories', True, 'key;;$Title;;1'),
            ('AddSliders', False, '$Title;;0;;callback;;0;;2;;0.1;;1;;key;;0'),
            ('AddWarpaints', False, '$Title;;paint.dds')):
        addon.call(method, None)
        addon.call(method, [])
        assert not world.output['RSM_' + method]
        # A partially filled batch must reach the UI with its slots intact.
        rows = [None, row, '', row]
        addon.call(method, rows)
        assert world.args('ormmenulabels')[-1] == (rows, category)
        rendered = world.args('invokestringa')[-1][2]
        label = row.replace('$Title', 'Translated')
        assert rendered == [None, label, '', label]
        assert world.output['RSM_' + method] == [label, label]


def late_addon_tests(scripts):
    # Older add-ons can call Parent.OnStartup directly, without replaying OnInit.
    world = World()
    addon = world.quest = Host(scripts, 'RaceMenuPlugin', world)
    addon.call('OnStartup')
    assert 'RSM_Initialized' in world.events and addon.fields['::_targetactor_var'] == 'player'
    world.invoke('RSM_Reinitialized')
    assert len(world.output['RSM_AddCategories']) == 1
    assert len(world.output['RSM_AddSliders']) == 20
    world.female = False
    world.output.clear()
    world.invoke('RSM_Reinitialized')
    assert not world.output['RSM_AddCategories'] and len(world.output['RSM_AddSliders']) == 14

    # The movie is already initialized when the quest starts. Publish once,
    # even if the corresponding SKSE announcement is still in the VM queue.
    for event in ('RSM_Initialized', 'RSM_Reinitialized'):
        world = World()
        world.generations.update({'announcedSliders': 3, 'model.generation': 3})
        addon = world.quest = Host(scripts, 'RaceMenuPlugin', world)
        addon.call('OnInit')
        assert len(world.output['RSM_AddSliders']) == 20
        world.invoke(event)
        assert len(world.output['RSM_AddSliders']) == 20
        world.generations.update({'announcedSliders': 4, 'model.generation': 4})
        world.invoke('RSM_Reinitialized')
        assert len(world.output['RSM_AddSliders']) == 40

    # Native rows have changed but the UI has not finished applying a preset.
    world = World()
    world.generations.update({'announcedSliders': 3, 'model.generation': 4})
    addon = world.quest = Host(scripts, 'RaceMenuPlugin', world)
    addon.call('OnInit')
    assert not world.output['RSM_AddSliders']
    world.generations['announcedSliders'] = 4
    world.invoke('RSM_Reinitialized')
    assert len(world.output['RSM_AddSliders']) == 20

    # A quest that starts after the movie's first announcement may see only
    # a slider refresh, even when its category announcement was received.
    for categories_ready in (True, False):
        world = World()
        paint = world.quest = Host(scripts, 'RaceMenu', world)
        paint.call('OnInit')
        assert world.args('registerformenu') == [('RaceSex Menu',)]
        if categories_ready:
            world.invoke('RSM_CategoriesInitialized')
        world.invoke('RSM_Reinitialized')
        world.invoke('RSM_Reinitialized')
        assert paint.methods.count(('racemenubase', 'oncategoryrequest')) == 1
        for region in ('Body', 'Face', 'Hand', 'Feet'):
            assert len(world.output['RSM_Add' + region + 'Paints']) == 1
        paint.call('OnMenuClose', 'RaceSex Menu')
        world.invoke('RSM_Reinitialized')
        assert len(world.output['RSM_AddBodyPaints']) == 2


def paint_discovery_tests(scripts):
    methods = scripts['chargen'].methods
    assert methods['ormrequestpaints'] == ('bool', [], 3)
    assert methods['ormpaintrevision'] == ('int', [], 3)
    assert methods['ormgetpaints'] == ('string[]', ['int', 'int'], 3)
    assert methods['ormrecordpaints'] == ('none', ['quest', 'int', 'string[]', 'int'], 3)
    request = 'ORM_RequestPaints'
    world = World()
    quest = world.quest = Host(scripts, 'RaceMenu', world)
    quest.call('OnInit')
    assert request in world.events
    world.invoke(request, value=11.)
    world.invoke('RSMDT_SendMenuName', 'External Menu')
    world.menu = {'External Menu'}
    world.invoke(request, value=12.)
    world.menu = {'RaceSex Menu'}
    world.invoke(request, value=13.)
    assert not world.args('ormrecordpaints')
    quest.call('OnGameReload')
    world.menu.clear()
    for bad in (0., -1., 1.5, 16777216., float('nan')):
        world.invoke(request, value=bad)
    assert not world.args('ormrecordpaints')
    quest.fields.update(paintrows=['stale;;invalid.dds'], paintcount=1, paintregion=2)
    quest.methods.clear()
    world.calls.clear()
    world.invoke(request, value=16777215.)
    batches = world.args('ormrecordpaints')
    assert [(r, ticket) for _, r, rows, ticket in batches] == [(r, 16777215) for r in range(4)]
    assert all([x for x in rows if x] == [r'Default;;Actors\Character\Overlays\Default.dds']
               for _, _, rows, _ in batches)
    assert not world.output and not world.args('ormpaintrows')
    assert not any(n in ('onsliderrequest', 'oncategoryrequest', 'oninitializemenu') for _, n in quest.methods)
    assert not any(call[1] in ('getplayer', 'getrace', 'getactorbase', 'getsex') for call in world.calls)
    assert all(not quest.fields[f] for f in ('ormpaintticket', 'building', 'paintrows', 'paintcount'))
    # A save made during a request cannot leave the next session in capture mode.
    quest.fields.update(ormpaintticket=17, building=True, paintrows=['stale'], paintcount=1)
    quest.call('OnGameReload')
    world.calls.clear()
    world.invoke('RSM_Initialized')
    assert [ticket for *_, ticket in world.args('ormrecordpaints')] == [0] * 4
    assert len(world.output['RSM_AddBodyPaints']) == 1

    class Opening(World):
        def __call__(self, target, name, *args):
            result = super().__call__(target, name, *args)
            if name == 'ormrecordpaints' and len(self.args(name)) == 1:
                self.invoke(request, value=19.)
                self.menu.add('RaceSex Menu')
                self.invoke('RSM_CategoriesInitialized')
                self.invoke(open_event)
                assert not self.output
            return result

    for open_event in ('RSM_Initialized', 'RSM_Reinitialized'):
        world = Opening()
        quest = world.quest = Host(scripts, 'RaceMenu', world)
        quest.call('OnInit')
        world.menu.clear()
        world.invoke(request, value=18.)
        assert [ticket for *_, ticket in world.args('ormrecordpaints')] == [18] * 4 + [0] * 4
        assert len(world.output['RSM_AddBodyPaints']) == 1
        assert quest.methods.count(('racemenubase', 'onsliderrequest')) == 1


def menu_tests(scripts):
    world = World()
    main = world.quest = Host(scripts, 'RaceMenu', world)
    main.call('OnInit')
    world.events['RSM_ToggleLight'] = 'OnToggleLight'
    main.call('OnGameReload')
    assert not world.args('ormrecoverquest')
    legacy = {'_customhair': True, '_color': -16711936, '_tinttypes': [2],
              '_tintcolors': [123], '_tinttextures': ['Paint.dds']}
    for name, value in legacy.items():
        assert name in scripts['racemenu'].variables
        main.fields[name] = value
    main.call('OnGameReload')
    assert world.args('ormrecoverquest') == [tuple(legacy.values())]
    assert 'RSM_ToggleLight' not in world.events and 'RSM_ShadersInvalidated' in world.events
    # UIExtensions registers this alternate name directly by string.
    main.call('OnCategoriesInitialized', 'TTM_CategoriesInitialized', '', 0., None)
    assert main.fields['prepared'] and not main.fields['collecting']
    assert main.methods.count(('racemenubase', 'oncategoryrequest')) == 1
    world.invoke('RSM_Initialized')
    assert main.methods.count(('racemenubase', 'oncategoryrequest')) == 1
    for region in ('Body', 'Face', 'Hand', 'Feet'):
        assert world.output['RSM_Add' + region + 'Paints'] == [
            'Default;;Actors\\Character\\Overlays\\Default.dds']
    world.invoke('RSM_Reinitialized')
    assert len(world.output['RSM_AddBodyPaints']) == 1
    world.invoke('RSM_ShadersInvalidated')
    assert world.args('ormmenuaction')[-1][0] == 'ORM_InvalidateShaders'
    main.call('OnMenuClose', 'RaceSex Menu')
    assert not main.fields['building'] and not main.fields['prepared']


def wrapper_tests(scripts):
    world = World()
    ni = Host(scripts, 'NiOverride', world)
    key = ('actor', 'M')
    ni.call('SetMorphValue', *key, -0.5)
    assert world.morphs == {key+('RSMLegacy',): -0.5}
    assert ni.call('GetMorphValue', *key) == -0.5
    ni.call('ClearMorphValue', *key)
    assert not world.morphs
    world.morphs[key+('NiOverride',)] = 0
    ni.call('SetMorphValue', *key, 2.0)
    assert world.morphs == {key+('NiOverride',): 2.0}
    world.morphs[key+('RSMLegacy',)] = 0
    assert ni.call('GetMorphValue', *key) == 0
    char = Host(scripts, 'CharGen', world)
    assert char.call('LoadPreset', 'face')
    assert world.args('loadcharacterpresetex')[-1] == ('player', 'face', None, -1)
    assert not world.args('getformfromfile')
    world.mod = 15
    assert char.call('LoadPreset', 'face')
    assert world.args('loadcharacterpresetex')[-1] == ('player', 'face', 'hair', -1)
    world.success = False
    assert not char.call('LoadPreset', 'missing')
    assert world.args('sendmodevent') == [('RSM_RequestTintSave', '', 0.0)] * 2


def archive_tests(scripts):
    folder = b'scripts\0'
    names = b'RaceMenuBase.pex\0'
    raw = scripts['racemenubase'].raw
    offset = 36 + 24 + 1 + len(folder) + 16 + len(names)
    table = struct.pack('<4s8I', b'BSA\0', 105, 36, 3, 1, 1, len(folder), len(names), 0)
    table += struct.pack('<QIIQ', 0, 1, 0, 60 + len(names)) + bytes([len(folder)]) + folder
    archive = table + struct.pack('<QII', 0, len(raw), offset) + names + raw
    assert list(entries(archive, lambda name: name.startswith('scripts\\'))) == [(r'scripts\racemenubase.pex', raw)]
    assert not list(entries(archive, lambda name: name.endswith('.psc')))
    padded=struct.pack('<4s8I', b'BSA\0', 105, 36, 3, 1, 1, len(folder), len(names)+10, 0)
    padded+=struct.pack('<QIIQ', 0, 1, 0, 60+len(names)+10)+bytes([len(folder)])+folder
    padded+=struct.pack('<QII', 0, len(raw), offset+10)+names
    assert list(entries(padded+bytes(10)+raw,lambda _: True)) == [(r'scripts\racemenubase.pex', raw)]
    # Model a game with the parent of Actor available only in the BSA.
    base = b'ObjectReference'
    filename = base + b'.pex\0'
    renamed = re.sub(b'\x00\x0cRaceMenuBase', lambda _: struct.pack('>H', len(base)) + base,
                     raw, flags=re.I)
    new_table = struct.pack('<4s8I', b'BSA\0', 105, 36, 3, 1, 1, len(folder), len(filename), 0)
    new_table += struct.pack('<QIIQ', 0, 1, 0, 60 + len(filename)) + bytes([len(folder)]) + folder
    cursor = len(new_table) + 16 + len(filename)
    fallback = new_table + struct.pack('<QII', 0, len(renamed), cursor) + filename + renamed
    assert 'objectreference' in engine(Path(__file__).parent / 'missing-loose-scripts', fallback)
    for invalid in (archive[:32], archive[:-1], archive.replace(b'BSA', b'BAD'),
                    padded + bytes(9) + b'x' + raw,
                    table + struct.pack('<QII', 0, 1, offset-1) + names + raw):
        try:
            list(entries(invalid, lambda _: True))
        except ValueError:
            continue
        raise AssertionError('Malformed script archive accepted')


if __name__ == '__main__':
    scripts = providers(Path(sys.argv[1]), instructions=True)
    assert native_contract(scripts) == 190
    assert not compare(scripts, scripts)
    archive_tests(scripts)
    version_tests(scripts)
    quest_tests(scripts)
    menu_label_tests(scripts)
    paint_discovery_tests(scripts)
    late_addon_tests(scripts)
    menu_tests(scripts)
    wrapper_tests(scripts)
    for script in scripts.values():
        for raw in (script.raw[:16], script.raw[:-1], script.raw + b'x'):
            try:
                Script(script.path, raw)
            except ValueError:
                continue
            raise AssertionError('Malformed PEX accepted')
    print('190 native contracts, compiled quests, aliases, both cameras, target routing, paint and wrappers passed')
