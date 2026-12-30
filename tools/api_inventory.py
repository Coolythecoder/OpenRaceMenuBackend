"""Cross-reference a pinned local SKEE checkout with the independent backend.

The inventory locates declarations and registrations. Behavioral notes are
maintained separately by reviewers. Missing notes never imply verification.
"""
import argparse
from collections import Counter
import check_scaleform
from dataclasses import dataclass
from functools import lru_cache
from pathlib import Path
import re

PROJECT = Path(__file__).resolve().parent.parent
PIN = 'cf9f41119c9c9759072d1521f80b063c96c496d9'
API = {
    'BodyMorph': (5, 'NativeAPI'),
    'NiTransform': (3, 'plugin/Transforms'),
    'Attachment': (1, 'plugin/Attachments'),
    'ItemData': (3, 'Dyes'),
    'Command': (0, 'Commands'),
    'ActorUpdateManager': (2, 'ActorUpdates'),
    'Overlay': (2, 'OverlayProvider'),
    'Override': (2, 'plugin/Overrides'),
    'Preset': (1, 'Characters'),
    'FormTag': (1, 'FormTags'),
    'FaceMorph': (2, 'FaceAPI'),
    'TintMask': (0, 'plugin/NativeTints'),
}


@dataclass(frozen=True)
class Location:
    file: str
    line: int

    def __str__(self):
        return f'{self.file} L{self.line}'


@dataclass(frozen=True)
class Entry:
    kind: str
    owner: str
    name: str
    reference: Location
    local: Location
    signature: str = ''
    slot: int = 0
    binding: Location = None

    @property
    def key(self):
        return self.kind + '.' + self.owner + '.' + self.name


@lru_cache(None)
def read(path):
    return path.read_text(encoding='utf-8-sig', errors='replace')


def number(text, match):
    # A pattern can include blank lines. Point to its first actual token.
    return 1 + text.count('\n', 0, match.start() + len(match[0]) - len(match[0].lstrip()))


def locate(folder, files, patterns, offset=0):
    if isinstance(files, str):
        files = [files]
    for pattern in patterns:
        for filename in files:
            if not (folder/filename).is_file():
                continue
            text = read(folder/filename)
            match = re.compile(pattern, re.M).search(text, offset)
            if match:
                return Location(filename, number(text, match))
    return None


def native_implementation(name):
    # Require a body on out-of-line definitions to skip calls to a base
    # method. A reference return can put '&' next to the class name.
    method = re.escape(name)
    return [r'^[\w:<>*& ]+::'+method+r'\s*\([^;{}]*?\)\s*(?:noexcept\s+)?(?:try\s*)?\{',
            r'^[ \t]+[\w:<>*& ]+\b'+method+r'\s*\([^;{}]*?\)\s*(?:noexcept\s+)?override']


def native(ref):
    header = read(ref/'IPluginInterface.h')
    backend = read(PROJECT/'include/orm/interop/IPluginInterface.h')
    if header.split() != backend.split():
        raise ValueError('Public ABI header drift')
    for owner, (version, stem) in API.items():
        typ = owner + ('' if owner == 'ActorUpdateManager' else 'Interface')
        src = f'src/{stem}.cpp'
        hdr = f'include/orm/{stem}.h'
        if owner in ('FaceMorph', 'TintMask'):
            filename = typ+'.h'
            lines = read(ref/filename)
            extensions = {'FaceMorph': ('GetMorphValueByName','SetMorphValue'),
                          'TintMask': ('ApplyMasks','ManageTints','ReleaseTints','IsDyeable',
                                       'GetTemplateColorMap','GetSlotTextureIndexMap','LoadMods')}[owner]
            actual = [m[1] for m in re.finditer(r'^\s*virtual\s+[^\n(]+?\b(\w+)\(', lines, re.M)
                      if m[1] in extensions]
            if actual != list(extensions):
                raise ValueError(f'Extended {owner} declaration drift')
            methods = list(extensions)
        else:
            segment = re.search(r'^class I'+typ+r'\s*:\s*public IPluginInterface\b(.*?)^};',
                                header, re.S|re.M)[1]
            methods = re.findall(r'^\tvirtual\s+[^\n(]+?\b(\w+)\s*\(', segment, re.M)
        extra = {
            'BodyMorph': ('GetCachedMorphNames',),
            'NiTransform': ('Save','Load'),
            'ActorUpdateManager': ('OnAttach',),
            'Overlay': ('SetupOverlay','UninstallOverlay','InstallOverlay','ResetOverlay',
                        'GetDefaultTexture','SetDefaultTexture','RelinkOverlay','RelinkOverlays',
                        'BuildOverlays','RebuildOverlays'),
        }.get(owner, ())
        observer = owner in ('BodyMorph','ItemData','Overlay','Override','TintMask')
        concrete = read(ref/(typ+'.h'))
        appended = re.findall(r'^[ \t]*virtual[ \t]+[^\n(]+?\b(\w+)\s*\(', concrete, re.M)
        if [n for n in appended if n in extra]!=list(extra):
            raise ValueError(f'Concrete {owner} method order drift')
        if observer and ('OnAttach' not in appended or 'public IAddonAttachmentInterface' not in concrete):
            raise ValueError(f'Missing {owner} attachment observer')
        primary=['GetVersion','Revert',*methods,*extra]
        for slot, name in enumerate(primary+(['OnAttach'] if observer else []), 1):
            definition = [typ+r'::'+name+r'\s*\(',typ+r'::Impl_'+name+r'\s*\(',
                          r'^[ \t]*(?:virtual\s+)?[\w:<>* ]+\b'+name+r'\s*\(']
            old = locate(ref, [typ+'.cpp', typ+'.h'], definition)
            files = [src, hdr]
            if owner=='Attachment':
                files = ['include/orm/AttachmentProvider.h', src]
            if owner=='Override':
                files = ['include/orm/OverrideProvider.h', src]
            if owner=='ItemData':
                if name in ('Revert', 'OnAttach'):
                    files = ['src/plugin/Items.cpp']
                elif name=='GetVersion':
                    files = ['include/orm/interop/ItemInterface.h']
            new = locate(PROJECT, files, native_implementation(name))
            # A secondary base is a separate vtable, never append it to the primary.
            yield Entry('Native', owner, name, old, new, str(version), slot if slot<=len(primary) else 0)


def papyrus(ref):
    sources = list(sorted((PROJECT/'src/plugin').rglob('*.cpp')))
    local = {}
    binding = re.compile(r'(RegisterFunction|bindLatentBool)\("(\w+)",\s*"(NiOverride|CharGen)"')
    for path in sources:
        text = read(path)
        for m in binding.finditer(text):
            key = (m[3],m[2])
            if key in local:
                raise ValueError('Duplicate binding '+str(key))
            filename = path.relative_to(PROJECT).as_posix()
            registered = Location(filename, number(text, m))
            tail = text[m.end():].splitlines()[0]
            callback = re.match(r',\s*(?:vm\s*,\s*)?(\w+)', tail)
            implemented = None
            if callback:
                implemented = locate(PROJECT, filename, [
                    r'^[ \t]*[\w:<>,*& ]+[ \t]+\b'+callback[1]+r'\s*\([^;\n]*\b(?:Tag|VM|VirtualMachine|IVirtualMachine)\b'])
            local[key] = (implemented or registered, m[1]=='bindLatentBool', registered)
    for owner in ('CharGen','NiOverride'):
        filename = 'Papyrus'+owner+'.cpp'
        source = read(ref/filename)
        script = read(PROJECT/'scripts'/f'{owner}.psc')
        native = re.compile(r'^\s*a_vm->(Register(?:Latent)?Function)(?:<bool>)?\("(\w+)",\s*"'+
                            owner+r'",\s*papyrus\w+::(\w+)',re.M)
        for match in native.finditer(source):
            name = match[2]
            old = locate(ref,filename,[r'^[ \t]*[\w:<>*, ]+\b'+match[3]+r'\s*\([^;\n]*(?:StaticFunctionTag|VirtualMachine)'])
            if not old:
                old = Location(filename, number(source,match))
            psc = re.search(r'^\s*([^\n;]*?\bFunction\s+'+name+r'\(.*?\).*?\bNative)\s*$',script,re.I|re.M)
            new, latent, registered = local.pop((owner,name), (None,None,None))
            if new and latent != ('Latent' in match[1]):
                raise ValueError('Latent mismatch '+name)
            signature = psc[1].strip() if psc else ''
            yield Entry('Papyrus',owner,name,old,new,signature,binding=registered)
    if local:
        print('Additional backend natives:', ', '.join(k[0]+'.'+k[1] for k in sorted(local)))


def movie(ref):
    signatures = check_scaleform.contract(read(PROJECT/'include/orm/MovieContract.h'))
    assert signatures.pop("EditorAction") == ("so", "error")
    source = read(ref/'main.cpp')
    files = ['src/plugin/'+name+'.cpp' for name in
             ('Bindings','DyeMenu','SculptMenu','Sliders','Camera','PresetBrowser','Presets')]
    for m in re.finditer(r'SKEERegisterScaleformFunction<SKSEScaleform_(\w+)>\(root, view, "(\w+)"\)', source):
        name = m[2]
        old = locate(ref,['ScaleformCharGenFunctions.cpp','ScaleformFunctions.cpp'],
                     [r'SKSEScaleform_'+m[1]+r'::Call\('])
        binding = locate(PROJECT,files,[r'\{"'+name+r'",\s*\d+,'])
        if not binding:
            raise ValueError('Missing registration '+name)
        owner = 'NiOverride' if binding.file.endswith('/DyeMenu.cpp') else 'CharGen'
        line = read(PROJECT/binding.file).splitlines()[binding.line-1]
        target = re.search(r'&(?:PresetSession|Session)::(\w+)',line)
        if not target:
            target = re.search(r',\s*(\w+)\}',line)
        if name == 'GetActionLimit' and 'Editor::limit' in line:
            definition = binding
        elif target:
            definition = locate(PROJECT,[binding.file, *files],
                                [r'^[ \t]*void (?:PresetSession::)?'+target[1]+r'\('])
        else:
            raise ValueError('Unknown callback expression '+line)
        args, result = signatures.pop(name)
        yield Entry('Scaleform',owner,name,old,definition,f'({args}) → {result}',binding=binding)
    if signatures:
        raise ValueError('Unregistered Scaleform signatures '+str(sorted(signatures)))


def declarations(source, name):
    """Read the outer class only, independently of indentation and reviewed names."""
    text = re.sub(r'//[^\n]*|/\*[\s\S]*?\*/', '', source)
    start = re.search(r'\b(?:class|struct)\s+' + re.escape(name) + r'\b[^;{]*\{', text)
    if not start:
        return []
    body = []
    depth = 0
    for c in text[start.end():]:
        if c == '}':
            depth -= 1
            if depth < 0:
                break
        if not depth:
            body.append(c)
        if c == '{':
            depth += 1
    else:
        raise ValueError('Unclosed class ' + name)
    return re.findall(r'\bvirtual\s+[^(){};]*?\b(\w+)\s*\(', ''.join(body))


def check_names(description, actual, expected):
    difference = Counter(actual)
    difference.subtract(expected)
    if any(difference.values()):
        raise ValueError(description + ' drift ' + str({k: v for k, v in difference.items() if v}))


def registrations(source, kind):
    # Keep this scan independent of the binding locator, including other files,
    # other script owners, unfamiliar callback spellings and new providers.
    start, signature = {
        'Native': (r'\bg_interfaceMap\s*\.\s*AddInterface\b', r'\s*\(\s*"([^"]+)"'),
        'Scaleform': (r'\bSKEERegisterScaleformFunction\s*<', r'[^>]+>\s*\([^,]+,[^,]+,\s*"([^"]+)"'),
        'Papyrus': (r'\bRegister(?:Latent)?Function\b', r'(?:\s*<[^>]+>)?\s*\(\s*"([^"]+)"\s*,\s*"([^"]+)"'),
    }[kind]
    result = re.findall(start + signature, source)
    if len(result) != len(re.findall(start, source)):
        raise ValueError('Unrecognized ' + kind + ' registration. Inspect the original declaration.')
    return result


EVENTS = {
    'ActorUpdateManager': ['TESObjectLoadedEvent', 'TESCellFullyLoadedEvent', 'TESInitScriptEvent', 'TESLoadGameEvent'],
    'ItemData': ['TESUniqueIDChangeEvent'],
    'TintMask': ['NiNodeUpdateEvent'],
}


def audit_surface(ref, entries):
    paths = sorted(p for p in ref.rglob('*') if p.suffix in ('.cpp', '.h', '.hpp') and p.is_file())
    source = '\n'.join(re.sub(r'//[^\n]*|/\*[\s\S]*?\*/', '', read(p)) for p in paths)
    check_names('Original providers', registrations(source, 'Native'), API.keys())
    plugin = read(PROJECT/'src/plugin/Plugin.cpp')
    check_names('Backend providers', re.findall(r'\bservices\.provide\("([^"]+)"', plugin), [*API, "ORM_PaintCatalog"])
    sdk = read(PROJECT/'include/orm/Client.h')
    requests = re.findall(r'\bservice<[\w:]+>\{"(\w+)",\s*(\d+)\}', sdk)
    check_names('Direct SDK versions', [(name,int(version)) for name,version in requests],
                [(name,entry[0]) for name,entry in API.items()] + [("ORM_PaintCatalog", 1)])
    check_names('Original Papyrus', registrations(source, 'Papyrus'),
                [(e.name, e.owner) for e in entries if e.kind == 'Papyrus'])
    check_names('Original Scaleform', registrations(source, 'Scaleform'),
                [e.name for e in entries if e.kind == 'Scaleform'])
    owners = sorted({e.owner for e in entries if e.kind == 'Scaleform'})
    check_names('Original Scaleform roots', re.findall(r'\bsf->Register\([^,]+,\s*"([^"]+)"', source), owners)
    check_names('Backend Scaleform roots',
                re.findall(r'GetScaleformInterface\(\)->Register\([^,]+,\s*"([^"]+)"', plugin), owners)

    header = read(ref/'IPluginInterface.h')
    base = declarations(header, 'IPluginInterface')
    if base != ['IPluginInterface', 'GetVersion', 'Revert']:
        raise ValueError('Unexpected base interface ' + str(base))
    for owner in API:
        name = owner + ('' if owner == 'ActorUpdateManager' else 'Interface')
        concrete = read(ref/(name+'.h'))
        inherited = base[1:] + declarations(header, 'I'+name)  # omit slot 0, the deleting destructor
        methods = declarations(concrete, name)
        events = re.findall(r'\bProcessEvent\s*\(\s*const\s+(?:\w+::)*(\w+)\s*\*', concrete)
        check_names(owner + ' event sinks', events, EVENTS.get(owner, []))
        if owner == 'ItemData':
            proxy = read(PROJECT/'include/orm/interop/ItemInterface.h')
            forwarded = re.findall(r'\bdata_\.(\w+)\s*\(', proxy)
            check_names('ItemData forwarded calls', forwarded, inherited + ['transfer'])
        # Attachment observers are secondary, except for the update manager's
        # own public OnAttach. ProcessEvent belongs to separate event sinks.
        extra = [n for n in methods if n not in inherited and n != 'ProcessEvent']
        listed = [e.name for e in entries if e.kind == 'Native' and e.owner == owner]
        if inherited + extra != listed or methods.count('ProcessEvent') != len(events):
            raise ValueError(owner + ' virtual method drift ' + str(inherited + extra))
    print(f'Independently checked {len(paths)} source files, provider names, registrations, virtuals and event sinks.')


def inventory(ref):
    entries = [*native(ref),*papyrus(ref),*movie(ref)]
    counts = Counter((e.kind,e.owner) for e in entries)
    print(len(entries), 'API methods and callbacks',dict(counts))
    duplicates = [k for k,n in Counter(e.key for e in entries).items() if n!=1]
    if duplicates:
        raise ValueError(f'Duplicate methods {duplicates}')
    missing = [e.key for e in entries if not e.local or not e.reference]
    if missing:
        raise ValueError('Unlocated methods '+', '.join(missing))
    if any(e.kind=='Papyrus' and not e.signature for e in entries):
        raise ValueError('Missing native script declarations')
    audit_surface(ref, entries)
    return entries


TABLE = """| Method | Reference | Replacement | Behavior difference | Status | Automated test | In game | Remaining work |
| --- | --- | --- | --- | --- | --- | --- | --- |"""
REVIEWED = ('Scaleform', 'Native', 'Papyrus',)


def columns(e):
    """Only these three columns are computed. No status is inferred from names."""
    label = f'{e.owner}.{e.name}'
    if e.kind == 'Scaleform':
        label += e.signature
    local = str(e.local)
    if e.binding and e.local != e.binding:
        local += ' (bound at ' + (f'L{e.binding.line}' if e.local.file == e.binding.file else str(e.binding))+')'
    return [label, str(e.reference), local]


def table(entries, kind, notes):
    lines = [TABLE]
    for e in entries:
        if e.kind != kind:
            continue
        key = e.owner+'.'+e.name
        if key not in notes:
            raise ValueError('Missing review for '+key)
        fields = notes.pop(key)
        if len(fields)!=5 or not all(fields):
            raise ValueError('Incomplete review for '+key)
        lines.append('| '+' | '.join(columns(e)+fields)+' |')
    if notes:
        raise ValueError(f'Orphan reviews {sorted(notes)}')
    return '\n'.join(lines)


def refresh(doc, entries, kind):
    start, end = f'<!-- api:{kind} -->', f'<!-- end:{kind} -->'
    if doc.count(start)!=1 or doc.count(end)!=1:
        raise ValueError('Invalid table markers for '+kind)
    before, tail = doc.split(start)
    body, after = tail.split(end)
    notes = {}
    for line in body.strip().splitlines()[2:]:
        if not line.startswith('| ') or not line.endswith(' |'):
            raise ValueError('Unexpected table content '+line)
        fields = line[2:-2].split(' | ')
        key = fields[0].split('(')[0]
        if key in notes:
            raise ValueError('Duplicate review '+key)
        notes[key] = fields[3:]
    return before+start+'\n'+table(entries, kind, notes)+'\n'+end+after


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('reference', type=Path, help='Path to the skee64 directory at '+PIN)
    parser.add_argument('--write', action='store_true', help='Refresh locations in reviewed tables')
    args = parser.parse_args()
    check_scaleform.compare(args.reference)
    entries = inventory(args.reference)
    matrix = PROJECT/'PARITY_MATRIX.md'
    original = updated = read(matrix)
    for kind in REVIEWED:
        updated = refresh(updated, entries, kind)
    if updated != original:
        if not args.write:
            raise SystemExit('Stale API table. Review the changes and run with --write.')
        matrix.write_bytes(updated.encode('utf-8'))
    print('Checked review tables:', ', '.join(REVIEWED))


if __name__=='__main__':
    main()
