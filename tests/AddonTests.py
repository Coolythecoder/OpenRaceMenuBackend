"""Exercise the client check with independent synthetic PEX compiled in the test tree."""
from pathlib import Path
import re
import subprocess
import sys
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
from check_addons import audit, quote, records, replay, trace
from check_scripts import providers
from papyrus import check, Script
from check_install import Report, check_obody_script
from PapyrusTests import Host, World

# A minimal caller using the public event entry point. Never installed.
CLIENT = """Scriptname OBodyNative Hidden

Function MarkForReprocess(Actor subject) Global
    NiOverride.ClearBodyMorphKeys(subject, "OBody")
    NiOverride.SetBodyMorph(subject, "obody_processed", "OBody", 0.0)
EndFunction

Float Function ReadValue(Actor subject, String name) Global
    Return NiOverride.GetBodyMorph(subject, name, "OBody")
EndFunction
"""


# Independently written clients cover string dispatch, a script-level gate, and the
# named-state transform cleanup. No game resources are needed for these cases.
EXAMPLES = {
    'MenuProbe': """Scriptname MenuProbe extends RaceMenu
Function Bind(String dynamicName)
    RegisterForModEvent("Probe_CategoriesInitialized", "OnCategoriesInitialized")
    RegisterForModEvent("Probe_Custom", dynamicName)
EndFunction
""",
    'sslSystemConfig': """Scriptname sslSystemConfig extends Quest
Bool Property HasNiOverride Auto
Bool Property RemoveHeelEffect Auto
Bool Function CheckSystemPart(String feature)
    Return feature == "NiOverride" && NiOverride.GetScriptVersion() >= 7
EndFunction
""",
    'sslActorAlias': """Scriptname sslActorAlias extends ReferenceAlias
Actor Property ActorRef Auto
sslSystemConfig config
Bool isRealFemale
Function ResetActor()
EndFunction
State Prepare
    Function ResetActor()
        If config.HasNiOverride
            Bool moved = NiOverride.RemoveNodeTransformPosition(ActorRef, False, isRealFemale, "NPC", "SexLab.esm")
            Bool scaled = NiOverride.RemoveNodeTransformScale(ActorRef, False, isRealFemale, "NPC", "SexLab.esm")
            If moved || scaled
                NiOverride.UpdateNodeTransform(ActorRef, False, isRealFemale, "NPC")
            EndIf
        EndIf
    EndFunction
EndState
""",
    'XPMSEMCM': """Scriptname XPMSEMCM extends Quest
Float Function ReadXPMSEData(Actor target, String key, Int layer)
    String owner = "RSMBodyGen"
    If layer == 0
        owner = "XPMSE.esp"
    ElseIf layer == 1
        owner = "XPMSE"
    EndIf
    Return NiOverride.GetBodyMorph(target, key, owner)
EndFunction
"""
}


def paint_client(compiler, src, root, scripts):
    folder = root / 'catalog'
    folder.mkdir()
    addon = folder / 'PaintProbe.psc'
    addon.write_text('''Scriptname PaintProbe extends RaceMenuBase
Event OnWarpaintRequest()
    AddWarpaint("$Moon", "face.dds")
EndEvent
Event OnBodyPaintRequest()
    Int i = 0
    While i < 65
        AddBodyPaint("Stripe " + i, "body" + i + ".dds")
        i += 1
    EndWhile
EndEvent
Event OnHandPaintRequest()
    String[] wraps = New String[2]
    wraps[0] = "Wrap;;left.dds"
    wraps[1] = "Glove;;right.dds"
    AddHandPaints(wraps)
EndEvent
Event OnFeetPaintRequest()
    AddFeetPaint("Ankle", "foot.dds")
EndEvent
Event OnFacePaintRequest()
    AddFacePaintEx("Star", "star.dds", "normal.dds")
EndEvent
Bool Function ReadCatalog()
    If CharGen.ORMRequestPaints()
        Int revision = CharGen.ORMPaintRevision()
        String[] first = CharGen.ORMGetPaints(256)
        String[] more = CharGen.ORMGetPaints(256, 64)
        Return revision > 0 && first.Length == 64 && more.Length == 1
    EndIf
    Return False
EndFunction
String[] Function ReadSkin(Actor who, Bool first, Int region)
    Return NiOverride.ORMGetSkinTextures(who, first, region)
EndFunction
''', encoding='utf-8')
    subprocess.run([str(compiler), '--game=skyrim', '--ignorecwd', '--enable-debug-info=0',
                    '--async-write=0', '-i', f'{folder};{src};{src / "imports"}', '-f', str(src / 'flags.flg'),
                    '-o', str(folder), str(addon)], check=True, timeout=60)
    script = Script(addon.with_suffix('.pex'), instructions=True)
    assert not check(scripts, [script])
    catalog = {}

    class Consumer(World):
        def __call__(self, target, name, *args):
            if (target, name) == ('nioverride', 'ormgetskintextures'):
                actor, first, region = args
                assert actor == 'player' and region == 3
                return [] if first else ['Face.dds', 'Face_msn.dds'] + [''] * 7
            if target == 'chargen':
                if name == 'ormrequestpaints':
                    self.invoke('ORM_RequestPaints', value=3.)
                    return True
                if name == 'ormpaintrevision':
                    return 1
                if name == 'ormgetpaints':
                    kind, offset = args
                    return catalog[kind][offset:offset + 64]
                if name == 'ormrecordpaints':
                    _, region, rows, ticket = args
                    if ticket:
                        assert ticket == 3
                        catalog.setdefault(256 + region if region < 4 else 7, []).extend(x for x in rows if x)
            return super().__call__(target, name, *args)

    world = Consumer()
    host = world.quest = Host({**scripts, script.name: script}, script.name, world)
    host.call('OnInit')
    world.menu.clear()
    assert host.call('ReadCatalog') and not world.output
    assert host.call('ReadSkin', 'player', True, 3) == []
    assert host.call('ReadSkin', 'player', False, 3) == ['Face.dds', 'Face_msn.dds'] + [''] * 7
    assert catalog == {7: ['$Moon;;face.dds'], 256: [f'Stripe {i};;body{i}.dds' for i in range(65)],
                       257: ['Wrap;;left.dds', 'Glove;;right.dds'], 258: ['Ankle;;foot.dds'],
                       259: ['Star;;star.dds|normal.dds' + '|ignore' * 6]}
    batches = world.args('ormrecordpaints')
    world.menu.add('RaceSex Menu')
    world.invoke('RSM_Initialized')
    assert [(q, region, rows, 0) for q, region, rows, _ in batches] == world.args('ormrecordpaints')[len(batches):]
    assert world.output['RSM_AddBodyPaints'] == catalog[256]


def client_variants(compiler, src, root, scripts, exe):
    folder = root / 'checks'
    folder.mkdir()
    for name, body in EXAMPLES.items():
        (folder / (name + '.psc')).write_text(body, encoding='utf-8')
    for dependency in ('Form', 'Quest'):
        (folder / (dependency + '.psc')).write_bytes((src / 'imports' / (dependency + '.psc')).read_bytes())
    subprocess.run([str(compiler), '--game=skyrim', '--ignorecwd', '--enable-debug-info=0',
                    '--async-write=0', '-i', f'{folder};{src};{src / "imports"}', '-f', str(src / 'flags.flg'),
                    '-o', str(folder), str(folder)], check=True, timeout=60)
    engine_scripts = {name: Script(folder / (name + '.pex')) for name in ('form', 'quest')}
    clients, cases, sites = audit(records([folder], []), scripts, engine_scripts, 1, exe)
    assert clients == 4 and cases == 3 and sites['nioverride', 'getscriptversion'] == 1
    path = folder / 'MenuProbe.pex'
    bad = re.sub(b'oncategoriesinitialized', b'NoCategoriesInitialized', path.read_bytes(), flags=re.I)
    reject(lambda: audit([(path, bad)], scripts, engine_scripts, 1), 'missing instance callback')
    alias = folder / 'sslActorAlias.pex'
    cfg = folder / 'sslSystemConfig.pex'
    # A pair split across two staged variants may not satisfy the joint case.
    separate = [(root / alias.name, alias.read_bytes()), (cfg, cfg.read_bytes())]
    assert audit(separate, scripts, engine_scripts, 1, exe)[:2] == (2, 1)
    invalid = alias.read_bytes().replace(b'SexLab.esm', b'ABCDEF.esm')
    try:
        audit([(alias, invalid), (cfg, cfg.read_bytes())], scripts, engine_scripts, 1, exe)
    except AssertionError as error:
        assert 'ABCDEF.esm' in str(error)
    else:
        raise AssertionError('Wrong transform owner passed')


def reject(fn, expected):
    try:
        fn()
    except ValueError as error:
        assert expected in str(error), error
        return
    raise AssertionError('Expected ' + expected)


def run(compiler, build, exe):
    src = ROOT / 'scripts'
    scripts = providers(build / 'scripts', instructions=True)
    with TemporaryDirectory(dir=build) as tmp:
        root = Path(tmp)
        file = root / 'OBodyNative.psc'
        file.write_text(CLIENT, encoding='utf-8')
        subprocess.run([str(compiler), '--game=skyrim', '--ignorecwd', '--enable-debug-info=0',
                        '--async-write=0', '-i', f'{root};{src};{src / "imports"}', '-f', str(src / 'flags.flg'),
                        '-o', str(root), str(file)], check=True, timeout=60)
        path = file.with_suffix('.pex')
        raw = path.read_bytes()
        clients, cases, sites = audit(records([root], []), scripts, {}, 1, exe)
        assert clients == cases == 1 and len(sites) == 3 and sites['nioverride', 'setbodymorph'] == 1
        report = Report()
        check_obody_script(report, path)
        assert not report.warnings and any("calls NiOverride.SetBodyMorph" in s for s in report.notes)
        instance = Script(path)
        provider = scripts['nioverride'].states['']
        original = provider['setbodymorph']
        result = provider['getbodymorph']
        assert not check(scripts, [instance])
        provider['setbodymorph'] = (original[0], original[1], original[2] & ~1)
        assert any('dispatch' in entry for entry in check(scripts, [instance]))
        provider['setbodymorph'] = (original[0], original[1][:-1] + ['string'], original[2])
        assert any('argument 4' in entry for entry in check(scripts, [instance]))
        provider['setbodymorph'] = original
        provider['getbodymorph'] = ('string', result[1], result[2])
        assert any('returning string' in entry for entry in check(scripts, [instance]))
        provider['getbodymorph'] = result
        reject(lambda: audit([(path, raw[:-1])], scripts, {}, 1), 'truncated')
        corrupt = re.sub(b'setbodymorph', b'getbodymorph', raw, flags=re.I)
        reject(lambda: audit([(path, corrupt)], scripts, {}, 1), 'getbodymorph/4')
        reject(lambda: audit([], scripts, {}, 1), 'No client')
        client_variants(compiler, src, root, scripts, exe)
        paint_client(compiler, src, root, scripts)
    for name in ('', 'a\nb', '\0', 'x' * 1025):
        reject(lambda: quote(name), 'Invalid client name')
    replay([trace('Width "Alias"', 'Driver\\Left', -.25, True),
            trace('Zero', 'Key', 0., False)], exe)


if __name__ == '__main__':
    if not __debug__:
        raise RuntimeError('Run without -O for verification')
    run(*(Path(arg).resolve() for arg in sys.argv[1:]))
