"""Build and inspect Skyrim PEX files. No game assets are needed for a build."""
from pathlib import Path
import argparse
import re
import struct
import subprocess


class Identifier(str):
    """A VM identifier operand, distinct from a literal string."""


class Script:
    def __init__(self, path, data=None, *, instructions=False):
        self.path = Path(path)
        self.raw = self.path.read_bytes() if data is None else bytes(data)
        self.at = 0
        self.instructions = {} if instructions else None
        self.locals, self.initial = {}, {}
        self.dispatch = []
        self.methods, self.calls, self.variables, self.events = {}, [], {}, set()
        self.properties, self.states, self.parameters, self.invocations = {}, {}, {}, []
        if self.take(8) != bytes.fromhex('fa 57 c0 de 03 02 00 01'):
            raise ValueError(f'{self.path}: expected Skyrim PEX 3.2')
        self.take(8)
        self.header = [self.string() for _ in range(3)]
        self.payload = self.at
        self.strings = [self.string() for _ in self.items()]
        if self.num(1):
            self.take(8)
            for _ in self.items():
                self.take(7)
                self.take(2 * self.num(2))
        self.take(3 * self.num(2))
        self.object_sizes = {}
        objects = self.num(2)
        if objects != 1:
            raise ValueError(f'{self.path}: expected one Skyrim script, got {objects}')
        for _ in range(objects):
            self.name = self.symbol()
            offset = self.at
            size = self.num(4)
            end = self.at + size
            self.parent = self.symbol()
            self.take(6)
            self.start_state = self.symbol()
            for _ in self.items():
                name, kind = self.symbol(), self.symbol()
                self.variables[name] = kind
                self.take(4)
                self.initial[name] = self.operand()
            for _ in self.items():
                name, kind = self.symbol(), self.symbol()
                self.take(6)
                flags = self.num(1)
                if name in self.properties:
                    raise ValueError(f'{self.path}: duplicate property {name}')
                backing = self.symbol() if flags & 4 else None
                self.properties[name] = (kind, flags, backing)
                if not flags & 4:
                    if flags & 1:
                        self.function('get:' + name)
                    if flags & 2:
                        self.function('set:' + name)
            for _ in self.items():
                state = self.symbol()
                if state in self.states and state:
                    raise ValueError(f'{self.path}: duplicate state {state}')
                self.states.setdefault(state, {})
                for _ in self.items():
                    self.function(self.symbol(), state)
            # Caprica 0.3 writes this one size little-endian without its own
            # four bytes. Skyrim CK output uses big-endian including the size.
            count = self.at - offset
            alternate = int.from_bytes(self.raw[offset:offset + 4], 'little')
            if self.at != end - 4 and alternate != count - 4:
                raise ValueError(f'{self.path}: inconsistent object size {end} vs {self.at}')
            self.object_sizes[offset] = count
        if self.at != len(self.raw):
            raise ValueError(f'{self.path}: trailing PEX data')

    def take(self, size):
        data = self.raw[self.at:self.at + size]
        if len(data) != size:
            raise ValueError(f'{self.path}: truncated PEX')
        self.at += size
        return data

    def num(self, size):
        return int.from_bytes(self.take(size), 'big')

    def items(self):
        return range(self.num(2))

    def string(self):
        return self.take(self.num(2)).decode('utf-8', errors='replace')

    def symbol(self, literal=False):
        index = self.num(2)
        if index >= len(self.strings):
            raise ValueError(f'{self.path}: string index {index} outside table')
        return self.strings[index] if literal else self.strings[index].lower()

    def operand(self):
        tag = self.num(1)
        if tag == 0:
            return None
        if tag == 1:
            return Identifier(self.symbol())
        if tag == 2:
            return self.symbol(literal=True)
        if tag == 3:
            return int.from_bytes(self.take(4), 'big', signed=True)
        if tag == 4:
            return struct.unpack('>f', self.take(4))[0]
        if tag == 5:
            return bool(self.num(1))
        raise ValueError(f'{self.path}: unknown operand {tag} at {self.at}')

    def function(self, name, state=''):
        result, _ = self.symbol(), self.symbol()
        self.take(4)
        flags = self.num(1)
        params = [(self.symbol(), self.symbol()) for _ in self.items()]
        signature = (result, [kind for _, kind in params], flags)
        methods = self.states.setdefault(state, {})
        if name in methods:
            raise ValueError(f'{self.path}: duplicate function {state}.{name}')
        methods[name] = signature
        self.parameters[state, name] = params
        if not state:
            self.methods[name] = signature
        self.locals[state, name] = {self.symbol(): self.symbol() for _ in self.items()}
        if self.instructions is not None:
            self.instructions[state, name] = []
        sizes = [0] + [3] * 9 + [2] * 5 + [3] * 5 + [1, 2, 2, 3, 2, 3, 1, 3, 3, 3, 2, 2, 3, 3, 4, 4]
        for _ in self.items():
            op = self.num(1)
            if op >= len(sizes):
                raise ValueError(f'{self.path}: invalid opcode {op} at {self.at}')
            args = [self.operand() for _ in range(sizes[op])]
            if op in (23, 24, 25):
                count = self.operand()
                if type(count) is not int or not 0 <= count <= 512:
                    raise ValueError(f'{self.path}: invalid call arity')
                operands = tuple(self.operand() for _ in range(count))
                target, method = (args[0], args[1]) if op == 25 else (args[1] if op == 23 else Identifier('parent'), args[0])
                if not isinstance(target, Identifier) or not isinstance(method, Identifier):
                    raise ValueError(f'{self.path}: malformed call target in {name}')
                self.calls.append((target, method, count))
                self.invocations.append((state, name, target, method, operands))
                self.dispatch.append((op, args[-1]))
                if method == 'registerformodevent' and count == 2:
                    self.events.add(operands)
                if self.instructions is not None:
                    args.extend(operands)
            if self.instructions is not None:
                self.instructions[state, name].append((op, args))

    def export(self, directory):
        # Strip the compiler's full source path, time, username and computer.
        def field(value):
            encoded = value.encode('utf-8')
            return struct.pack('>H', len(encoded)) + encoded
        result = self.raw[:8] + bytes(8) + field(self.path.stem + '.psc') + field('') + field('')
        dest = directory / self.path.name
        payload = bytearray(self.raw)
        for offset, size in self.object_sizes.items():
            struct.pack_into('>I', payload, offset, size)
        dest.write_bytes(result + payload[self.payload:])
        written = Script(dest)
        if any(getattr(written, attr) != getattr(self, attr)
               for attr in ('name', 'parent', 'start_state', 'methods', 'variables',
                            'properties', 'states', 'parameters', 'invocations', 'dispatch')):
            raise ValueError(f'Export changed {self.path.name}')


def hierarchy(scripts, script):
    seen = set()
    while script:
        if script.name in seen:
            raise ValueError(f'{script.name}: circular script inheritance')
        seen.add(script.name)
        yield script
        script = scripts.get(script.parent)


def lookup(scripts, provider, method, state=''):
    """Papyrus dispatch searches an object's active and default states."""
    for obj in hierarchy(scripts, provider):
        for bucket in (state, '') if state else ('',):
            if method in obj.states.get(bucket, {}):
                return obj.states[bucket][method]
    return None


def argument_type(script, state, caller, operand):
    if isinstance(operand, Identifier):
        return (script.locals[state, caller].get(operand) or
                dict(script.parameters[state, caller]).get(operand) or
                script.variables.get(operand))
    return {int: 'int', float: 'float', str: 'string', bool: 'bool'}.get(type(operand))


def mismatch(actual, expected):
    # The VM can widen an int to a float. Resolve object inheritance only
    # when a full engine type system is available, never by name alone.
    primitives = {'int', 'float', 'string', 'bool'}
    if not actual or actual == expected or (actual, expected) == ('int', 'float'):
        return False
    return (actual in primitives or expected in primitives or
            actual.endswith('[]') != expected.endswith('[]'))


def check(scripts, clients):
    """Check known call destinations. Unresolved external game APIs stay outside the result."""
    errors = []
    for script in clients:
        for site, (state, caller, target, method, params) in enumerate(script.invocations):
            arity = len(params)
            if method in ('onbeginstate', 'onendstate') and not arity:
                continue
            # Mod-event callbacks are often registered only as string literals.
            # The dispatcher supports custom argument lists, including single-form events.
            if (target == 'self' and method == 'registerformodevent' and arity == 2
                    and type(params[1]) is str and script.parent in ('racemenu', 'racemenubase', 'racemenuplugin')
                    and script.parent in scripts):
                callback = lookup(scripts, script, params[1].lower(), state)
                if callback is None or (callback[2] & 1):
                    errors.append(f'{script.name}.{caller} registers missing instance callback {params[1]}')
            provider = scripts.get(target)
            if target == 'parent':
                provider = scripts.get(script.parent)
            elif target == 'self':
                if script.parent not in scripts and script.name not in scripts:
                    continue
                provider = script
            elif not provider:
                # Compiled references to quest variables and parameters are
                # just as important as explicit static calls to NiOverride.
                obj_type = argument_type(script, state, caller, target)
                provider = scripts.get(obj_type)
            if provider is None:
                continue
            expected = lookup(scripts, provider, method, state if target == 'self' else '')
            if not expected or len(expected[1]) != arity:
                errors.append(f'{script.name}.{caller} calls {provider.name}.{method}/{arity}, '
                              f'provider has {len(expected[1]) if expected else "no declaration"}')
                continue
            if provider.name not in ('nioverride', 'chargen', 'racemenu', 'racemenubase',
                                      'racemenuplugin', 'racemenuload'):
                continue
            op, dest = script.dispatch[site]
            label = f'{script.name}.{caller} calls {provider.name}.{method}'
            if (op == 25) != bool(expected[2] & 1):
                errors.append(f'{label} with incompatible global/instance dispatch')
            for index, (value, kind) in enumerate(zip(params, expected[1]), 1):
                actual = argument_type(script, state, caller, value)
                if mismatch(actual, kind):
                    errors.append(f'{label} with argument {index} of type {actual}, expected {kind}')
            result = argument_type(script, state, caller, dest)
            if result and result != 'none' and mismatch(expected[0], result):
                errors.append(f'{label} returning {expected[0]} into {result}')
    return sorted(set(errors))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--caprica', type=Path, required=True)
    parser.add_argument('--source', type=Path, required=True)
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--clients', type=Path, nargs='*', default=[])
    args = parser.parse_args()
    src = args.source.resolve()
    tmp = args.out / 'raw'
    tmp.mkdir(parents=True, exist_ok=True)
    subprocess.run([str(args.caprica), '--game=skyrim', '--ignorecwd', '--enable-debug-info=0',
                    '--async-write=0', '-i', f'{src};{src / "imports"}', '-f', str(src / 'flags.flg'),
                    '-o', str(tmp.resolve()), str(src)], check=True)
    scripts = {}
    for source in src.glob('*.psc'):
        s = Script(tmp / source.with_suffix('.pex').name)
        if s.name != source.stem.lower():
            raise ValueError('Script and file names differ')
        s.export(args.out)
        scripts[s.name] = s
        print(f'{s.name} extends {s.parent or "(root)"}, {len(s.methods)} functions')
    if 'racemenubase' in scripts:
        for field in ('_targetActor', '_targetActorBase', '_playerActor', '_playerActorBase'):
            if f'::{field.lower()}_var' not in scripts['racemenubase'].variables:
                raise ValueError(f'Missing inherited variable {field}')
    for name, s in scripts.items():
        if name in ('nioverride', 'chargen'):
            source = '\n'.join(f.read_text(encoding='utf-8') for f in (src.parent / 'src').rglob('*.cpp'))
            declared = {key for key, sig in s.methods.items() if sig[2] & 2}
            pattern = r'(?:RegisterFunction|bindLatentBool)\("(\w+)",\s*"' + name + '"'
            bound = {key.lower() for key in re.findall(pattern, source, re.I)}
            if declared != bound:
                raise ValueError(f'{name} native/script mismatch: {sorted(declared ^ bound)}')
    problems = check(scripts, [Script(path) for path in args.clients])
    if problems:
        raise SystemExit('\n'.join(problems))
    if args.clients:
        print(f'Passed {len(args.clients)} compiled add-on contract checks.')


if __name__ == '__main__':
    main()
