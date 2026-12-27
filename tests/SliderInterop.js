'use strict';
const vm = require('node:vm');
const assert = require('node:assert/strict');
const {spawnSync} = require('node:child_process');
const {extract, model, bridge} = require('./FrontendSource');
const checker = process.argv[3];
const methods = ['Model', 'numeric', 'reject', 'isChoice', 'setNative', 'addSliders'];
const init = methods.map(name => extract(model, name)).join('\n') + '\n' + extract(bridge, 'finite') +
    '\nvar openracemenu={Model:{numeric},Bridge:{finite}};\n' +
    'Object.assign(Model.prototype,{reject,isChoice,setNative,addSliders}); new Model()';
const live = vm.runInNewContext(init, {}, {timeout: 1000});
const cases = [];
const missing = 0xffffffff;
const query = (label, id, callback, match = null, female = true) =>
    cases.push({label, model: JSON.parse(JSON.stringify(live)), id, callback, match, female});

assert(live.setNative(['Sex', 4, 'Sex', 0, 1, 0, 1, -1, 'Hair', 8, 'Style', 0, 9, 4, 1, 0]));
live.addSliders(['First;;8;;Other.Slot;;0;;1;;1;;0', 'bad row', 'Invalid;;8;;Skip;;9;;1;;1;;0']);
live.addSliders(['Hair;;8;;ORM.Face.Hair;;-1;;7;;1;;3', 'Jaw;;8;;ORM.Face.Jaw;;-1;;1;;0.01;;0']);
assert.equal(live.nextCustomId, 1003);
query('native', 0, '');
query('other plugin', 1000, 'Other.Slot');
query('head part', 1001, 'ORM.Face.Hair', [200, 2, 3]);
query('continuous morph', 1002, 'ORM.Face.Jaw', [201, 0, missing]);
query('race no longer has that callback', 1002, 'ORM.Face.Jaw', null, false);
query('unknown', 1003, '');
assert(live.setNative(['Sex', 4, 'Sex', 0, 1, 1, 1, -1]));
query('reset', 1001, '');
live.addSliders(['Brow;;8;;ORM.Face.Brow;;0;;6;;1;;2']);
query('reuse after new model', 1000, 'ORM.Face.Brow', [200, 1, missing], false);
const row = live.sliders[live.sliders.length-1];
row.addon = false;
query('wrong kind', 1000, '');
row.addon = true;
row.id = 1001;
query('wrong ID', 1000, '');
row.id = 1000;
row.callback = 1;
query('wrong callback type', 1000, '');
live.nextCustomId = 2000;
query('truncated model', 1000, '');
const result = spawnSync(checker, [], {input: JSON.stringify(cases), encoding: 'utf8', windowsHide: true});
if (result.error) throw result.error;
process.stdout.write(result.stdout);
process.stderr.write(result.stderr);
assert.equal(result.status, 0);
