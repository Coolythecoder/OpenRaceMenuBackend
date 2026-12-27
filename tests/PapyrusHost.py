"""Small, bounded test host for the opcodes in our own compiled Skyrim scripts.

Models ordinary Papyrus calls using test services. Optional client checks
accept trusted local PEX files. No game VM, native libraries or mod code
outside the bounded interpreter are invoked by this module.
"""
import operator

from papyrus import Identifier, hierarchy


def default(kind):
    return {'string': '', 'float': 0.0, 'int': 0, 'bool': False}.get(kind)


class Host:
    def __init__(self, scripts, name, native):
        self.scripts = scripts
        self.native = native
        self.script = scripts[name.lower()]
        self.fields = {}
        self.methods = []
        self.budget = 500000
        for obj in reversed(list(hierarchy(scripts, self.script))):
            for key, value in obj.initial.items():
                self.fields[key] = value if value is not None else default(obj.variables[key])

    def call(self, method, *values, base=None, state=''):
        """A named state selects the entry frame. Nested calls have their own dispatch."""
        method = method.lower()
        entry = (state.lower(), method)
        owner = next((x for x in hierarchy(self.scripts, base or self.script) if entry in x.instructions), None)
        if not owner:
            if state:
                raise AssertionError(('missing state entry', state, method))
            return self.native(self, method, *values)
        if owner.states[entry[0]][method][2] & 2:
            return self.native(owner.name, method, *values)
        self.methods.append((owner.name, method))
        params = owner.parameters[entry]
        if len(params) != len(values):
            raise AssertionError((method, params, values))
        types = {**owner.locals[entry], **dict(params)}
        local = {k: default(v) for k, v in types.items()}
        local.update({k: v for (k, _), v in zip(params, values)})
        local['self'] = self

        def read(v):
            if not isinstance(v, Identifier):
                return v
            if v in local:
                return local[v]
            if v in self.fields:
                return self.fields[v]
            raise AssertionError(f'{method} read an unknown variable {v}')

        def assign(k, value):
            if k == '::nonevar':
                return
            if k in local:
                local[k] = value
            elif k in self.fields:
                self.fields[k] = value
            else:
                raise AssertionError(f'{method} wrote an unknown variable {k}')

        ops = {1: operator.add, 3: operator.sub, 15: operator.eq, 16: operator.lt, 17: operator.le,
               18: operator.gt, 19: operator.ge, 27: operator.add}
        pc = 0
        program = owner.instructions[entry]
        while pc < len(program):
            self.budget -= 1
            if self.budget < 0 or pc < 0:
                raise AssertionError((method, 'invalid jump or loop'))
            op, a = program[pc]
            step = 1
            if op in ops:
                left, right = read(a[1]), read(a[2])
                if op == 15 and isinstance(left, str) and isinstance(right, str):
                    left, right = left.lower(), right.lower()
                if op==27 and (not isinstance(left,str) or not isinstance(right,str) or
                               len(left)+len(right)>65536):
                    raise AssertionError('Invalid or oversized string expression')
                if op==1 and (type(left) is not int or type(right) is not int):
                    raise AssertionError('Invalid integer addition')
                assign(a[0], ops[op](left, right))
            elif op == 10:
                assign(a[0], not read(a[1]))
            elif op in (11, 12):
                value = read(a[1])
                if type(value) not in (float, int):
                    raise AssertionError('Invalid negation')
                assign(a[0], -value)
            elif op in (13, 14):
                value = read(a[1])
                if op == 14:
                    convert = {'bool': bool, 'string': str, 'int': int, 'float': float}.get(types.get(a[0]))
                    if convert:
                        value = convert(value)
                assign(a[0], value)
            elif op == 20:
                step = a[0]
            elif op in (21, 22):
                if bool(read(a[0])) == (op == 21):
                    step = a[1]
            elif op == 23:
                target = read(a[1])
                args = [read(v) for v in a[3:]]
                result = (target.call(a[0], *args) if isinstance(target, Host)
                          else self.native(target, a[0], *args))
                assign(a[2], result)
            elif op == 24:
                parent = self.scripts[owner.parent]
                assign(a[1], self.call(a[0], *(read(v) for v in a[2:]), base=parent))
            elif op == 25:
                target = self.scripts.get(a[0])
                args = [read(v) for v in a[3:]]
                if target:
                    result = self.call(a[1], *args, base=target)
                else:
                    result = self.native(a[0], a[1], *args)
                assign(a[2], result)
            elif op == 26:
                return read(a[0])
            elif op in (28, 29):
                target = read(a[1])
                provider = next(o for o in hierarchy(self.scripts, target.script) if a[0] in o.properties)
                storage = provider.properties[a[0]][2]
                if op == 28:
                    assign(a[2], target.fields[storage] if storage else target.call('get:' + a[0]))
                elif storage:
                    target.fields[storage] = read(a[2])
                else:
                    target.call('set:' + a[0], read(a[2]))
            elif op == 30:
                count = read(a[1])
                if not 0 <= count <= 128:
                    raise AssertionError('VM array length')
                assign(a[0], [default(types[a[0]][:-2])] * count)
            elif op == 31:
                assign(a[0], len(read(a[1]) or []))
            elif op == 32:
                index = read(a[2])
                if index < 0:
                    raise AssertionError('negative index')
                assign(a[0], read(a[1])[index])
            elif op == 33:
                index = read(a[1])
                if index < 0:
                    raise AssertionError('negative index')
                read(a[0])[index] = read(a[2])
            elif op != 0:
                raise AssertionError(f'Unhandled opcode {op} in {method}')
            pc += step
        if pc != len(program):
            raise AssertionError('Jump past end of method')
        return None
