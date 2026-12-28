"""Exercise desktop filename checks and the legacy DDNG override."""
from itertools import product
from pathlib import Path
from tempfile import TemporaryDirectory
from zipfile import ZipFile
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
from ddng_patch import BACKEND, SKYRIM, VR, SCRIPT, generate, inspect, patch
from papyrus import Script
from PapyrusHost import Host


def warnings(raw, installed):
    script = Script(SCRIPT, raw, instructions=True)
    messages = []

    def native(target, function, arg):
        if (target, function) == ('zadnativefunctions', 'plugininstalled'):
            return arg in installed
        assert (target, function) == ('debug', 'messagebox')
        messages.append(arg)

    Host({script.name: script}, script.name, native).call('CheckNativePlugins')
    return messages


def test(compiler, folder):
    stubs = {
        'MiscUtil': 'ScriptName MiscUtil Hidden Native\nBool Function FileExists(String path) Global Native',
        'PoserProbe': '''ScriptName PoserProbe Hidden
Bool Function CheckNiOverride() Global
    Return MiscUtil.FileExists("Data/SKSE/Plugins/skee64.dll") && NiOverride.GetScriptVersion() >= 6
EndFunction
''',
        'zadBaseDeviceQuest': 'ScriptName zadBaseDeviceQuest Extends Quest',
        'zadNativeFunctions': 'ScriptName zadNativeFunctions Hidden Native\n'
                              'Bool Function PluginInstalled(String filename) Global Native',
        'Debug': 'ScriptName Debug Hidden Native\nFunction MessageBox(String text) Global Native',
        'zadBQ00': '''ScriptName zadBQ00 Extends zadBaseDeviceQuest
Function CheckNativePlugins()
    If !zadNativeFunctions.PluginInstalled("mfgfix.dll")
        Debug.MessageBox("expressions")
    EndIf
    If !zadNativeFunctions.PluginInstalled("skee64.dll") && !zadNativeFunctions.PluginInstalled("skeevr.dll")
        Debug.MessageBox("missing skee64.dll")
    EndIf
EndFunction
Function Other()
    Debug.MessageBox("unrelated!")
EndFunction
'''}
    for name, text in stubs.items():
        (folder / (name + '.psc')).write_text(text, encoding='utf-8')
    src = ROOT / 'scripts'
    for source in ('zadBQ00.psc', 'PoserProbe.psc'):
        subprocess.run([str(compiler), '--game=skyrim', '--ignorecwd', '--enable-debug-info=0',
                        '--async-write=0', '-i', f'{folder};{src};{src / "imports"}', '-f', str(src / 'flags.flg'),
                        '-o', str(folder), str(folder / source)], check=True, timeout=60)
    poser = Script('PoserProbe.pex', (folder / 'PoserProbe.pex').read_bytes(), instructions=True)
    nio = Script('NiOverride.pex', (folder.parent / 'scripts/NiOverride.pex').read_bytes(), instructions=True)
    for present in (False, True):
        def native(target, method, path):
            assert (target, method, path) == ('miscutil', 'fileexists', 'Data/SKSE/Plugins/skee64.dll')
            return present
        host = Host({poser.name: poser, nio.name: nio}, poser.name, native)
        assert host.call('CheckNiOverride') == present
    path = folder / 'zadBQ00.pex'
    raw = path.read_bytes()
    report = inspect(path)
    assert len(report) == 2 and any('plugininstalled(skee64.dll)' in s for s in report)
    probe = [sys.executable, '-B', str(ROOT / 'tools/ddng_patch.py'), '--inspect']
    empty = folder / 'empty'
    empty.mkdir()
    assert subprocess.run(probe + [str(empty)], capture_output=True).returncode
    (folder / 'bad.pex').write_bytes(b'broken')
    partial = subprocess.run(probe + [str(folder)], capture_output=True)
    assert partial.returncode and b'Incomplete inspection' in partial.stderr and b'skee64.dll' in partial.stdout
    assert subprocess.run(probe + [str(path)], capture_output=True).returncode == 0
    out = generate(path, folder / 'desktop.zip')
    assert path.read_bytes() == raw
    with ZipFile(out) as archive:
        assert archive.namelist() == [SCRIPT]
        result = archive.read(SCRIPT)
    for enabled in product((False, True), repeat=4):
        installed = {name for name, on in zip(['mfgfix.dll', SKYRIM, VR, BACKEND], enabled) if on}
        for candidate, alternative in [(raw, VR), (result, BACKEND)]:
            actual = warnings(candidate, installed)
            expected = [] if 'mfgfix.dll' in installed else ['expressions']
            if not {SKYRIM, alternative}.intersection(installed):
                expected.append('missing skee64.dll')
            assert actual == expected
    try:
        generate(path, out)
        raise AssertionError('Overwrote an existing ZIP')
    except FileExistsError:
        pass
    for bad in (raw[:-1], result, raw.replace(b'skeevr.dll', b'otherx.dll'),
                raw.replace(b'unrelated!', b'skeevr.dll')):
        try:
            patch(bad)
            raise AssertionError('Accepted an unsupported or ambiguous check')
        except ValueError:
            pass


if __name__ == '__main__':
    if not __debug__:
        raise RuntimeError('Run without -O for verification')
    with TemporaryDirectory(dir=sys.argv[2]) as tmp:
        test(Path(sys.argv[1]).resolve(), Path(tmp).resolve())
