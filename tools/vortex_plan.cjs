// SPDX-License-Identifier: GPL-3.0-or-later
// One process per plan. The native library retains global callback state.
'use strict';
const fs = require('node:fs');
const path = require('node:path');
const [binding, directory, variant, flags, layout] = process.argv.slice(2);
const native = require(path.resolve(binding));
const root = fs.realpathSync(directory);
const mode = Number(variant);
const extras = [0, 1].filter(i => Number(flags) & (1 << i));
const files = fs.readdirSync(root, {recursive: true}).filter(n => fs.statSync(path.join(root, n)).isFile());

function inside(p) {
    const relative = path.relative(root, path.resolve(p));
    return !path.isAbsolute(relative) && relative !== '..' && !relative.startsWith('..' + path.sep);
}
function read(p, offset, length) {
    if (!inside(p) || !fs.existsSync(p)) return null;
    const bytes = new Uint8Array(fs.readFileSync(p));
    return bytes.slice(offset, length === -1 ? undefined : offset + length);
}
function list(p, dirs) {
    if (!inside(p) || !fs.existsSync(p)) return null;
    return fs.readdirSync(p, {withFileTypes: true})
        .filter(e => dirs ? e.isDirectory() : e.isFile()).map(e => path.join(p, e.name));
}
const callbacks = new native.FileSystem(read, p => list(p, false), p => list(p, true));
callbacks.setCallbacks();

let select, next, started = false;
function show(_name, _image, choose, advance) {
    select = choose;
    next = advance;
}
function update(steps) {
    if (started) return;
    started = true;
    const combined = layout === 'combined';
    if (steps.length !== (combined ? 2 : 1)) throw Error('Unexpected installer step count');
    const first = steps[0], options = combined ? steps[1] : first;
    const groups = first.optionalFileGroups.group;
    const optional = options.optionalFileGroups.group[combined ? 0 : 1];
    if (groups[0].options.length !== (combined ? 5 : 4) || optional.options.length !== 2)
        throw Error('Unexpected installer choices');
    // Queue actions outside the native callback. Never execute the returned copy instructions.
    const actions = [() => select(first.id, groups[0].id, [mode])];
    if (combined) actions.push(() => next(true, first.id));
    if (mode !== 4) {
        actions.push(() => select(options.id, optional.id, extras), () => next(true, options.id));
    }
    actions.forEach((fn, i) => setTimeout(fn, 50 + i * 125));
}

const legacy = mode === 1 || mode === 3;
const installer = new native.ModInstaller(() => [], () => '2.6.3',
    () => mode === 4 ? '1.4.15' : legacy ? '1.5.97' : '1.6.1170',
    () => mode === 4 ? '2.0.12' : legacy ? '2.0.20' : '2.2.6', show, () => {}, update);
setTimeout(() => { console.error('Vortex parser timed out'); process.exit(2); }, 12000);
installer.install(files, ['^fomod$', '^skse$'], '', root, undefined, false, true)
    .then(plan => {
        if (!started || !plan) throw Error('No Vortex installation plan');
        fs.writeFileSync(1, JSON.stringify(plan));
        process.exit(0);
    })
    .catch(error => { console.error(String(error)); process.exit(1); });
