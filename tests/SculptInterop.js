// SPDX-License-Identifier: GPL-3.0-or-later
// Use the checked-in build dependency as input. No frontend implementation
// or player mesh is copied into the test fixtures.
'use strict';
const vm = require('node:vm');
const fs = require('node:fs');
const assert = require('node:assert/strict');
const {spawnSync} = require('node:child_process');
const {extract, source, layerController} = require('./FrontendSource');
const sculpt = source('Sculpt.as', '44380b6870e74d034bc5648f10e0d115a4cf16681212c73eb9b49336960d853f');
const mesh = source('../../MeshEditor/openrm/MeshEditor.as',
    'eeb77492b589bc5fb2ec09f88c8daf76e7b17bb7b9560314db21a42903898713');
const modelMethods = ['enter', 'hide', 'leave', 'editorReady', 'releaseImport', 'secondary', 'point',
    'inside', 'beginGesture', 'startGesture', 'moveGesture', 'endGesture', 'controller', 'updateCursor', 'addAction', 'undo', 'redo', 'actionName'];
const viewMethods = ['press', 'pressAux', 'move', 'release'];
const body = [extract(sculpt, 'Sculpt'), ...modelMethods.map(name => extract(sculpt, name)),
    ...viewMethods.map(name => extract(mesh, name)),
    'Object.assign(Sculpt.prototype,{' + modelMethods.join(',') + '});',
    '({Sculpt, actions:{' + viewMethods.join(',') + '}})'].join('\n');
class Loader {
    addListener() {}
    removeListener() {}
    loadClip() {return true;}
    unloadClip() {}
}
const keys = new Set();
const {Sculpt, actions} = vm.runInNewContext(body, {
    Key: {isDown: key => keys.has(key)}, MovieClipLoader: Loader, Selection: {setFocus() {}},
    setInterval() {return 1;}, clearInterval() {}
}, {timeout: 1000});
const layerMethods = layerController && vm.runInNewContext(
    ['available','call','beginLayers','canSculpt','changed'].map(n => extract(layerController, n)).join('\n') +
    '\n({available,call,beginLayers,canSculpt,changed})');
const scenarios = [];
function scenario(label, operate, expected = 'clean', tool = 2) {
    let calls = [];
    let cursor = {x: 512, y: 512};
    const bridge = {
        chargen: {bEnableSculpting: true},
        textInput() {},
        available(name) { return name === 'EditorAction' && !!layerMethods; },
        nativeCall(name,args) {
            if (name === 'EditorAction') {
                assert.equal(args[0], 'status');
                args[1].layersSupported = true;
                return false;
            }
            calls.push([name,...args]);
            if (name === 'CreateMorphEditor') return {width:1024,height:1024};
            if (name === 'GetBrushes') return [0,1,2,3,4,5].map(type => ({type}));
            if (name === 'GetCurrentBrush') return tool;
            if (name === 'GetMeshes') return [{visible:true,locked:false}];
            if (name === 'GetActionLimit') return 512;
            if (name === 'BeginPaintMesh') return true;
            if (name === 'EndPaintMesh' && expected==='history') {
                const {active,session,history,limit}=api;
                const run=spawnSync(process.argv[3],['--history'],{
                    input:JSON.stringify({active,session,history,limit}), encoding:'utf8',windowsHide:true});
                assert.equal(run.status,0,run.stderr);
                api.addAction(JSON.parse(run.stdout));
            }
            if (name === 'GoToAction') return args[0];
        }
    };
    const menu = {bridge, ui: {meshEditorHost: {content: {}}}, status() {}, bottomHints() {}};
    if (layerMethods) {
        menu.presets = {};
        menu.editorTools = {...layerMethods, bridge, menu, dirty:false, schedule() {}};
    }
    const api = new Sculpt(menu);
    api.render = () => {};
    keys.clear();
    function enter() {
        assert(api.enter());
        const view = {...actions, owner:api, imageReady:true, ui:{}, point:() => cursor,
            dispose() {this.disposed = true;}, updateCursor() {}};
        api.editorReady(view);
        return view;
    }
    operate(api,enter(),enter,(x,y) => {cursor = {x,y};},menu);
    api.leave();
    if (layerMethods) {
        assert.equal(api.layersEnabled, false);
        assert.equal(menu.editorTools.layerData, undefined);
        if (expected === 'history') assert(menu.editorTools.dirty);
        if (expected === 'clean') assert(!menu.editorTools.dirty);
    }
    assert.equal(calls.filter(row => row[0] === 'CreateMorphEditor').length, 1);
    assert.equal(calls.filter(row => row[0] === 'ReleaseMorphEditor').length, 1);
    if (expected === 'clean') assert(!calls.some(row => row[0].includes('PaintMesh')), label);
    scenarios.push({label,calls,expected});
}
scenario('idle', () => {});
if (layerMethods) {
    for (const layer of [{visible:false,opacity:100},{visible:true,opacity:50}]) {
        scenario(layer.visible ? 'faded layer' : 'hidden layer', (s,v,enter,move,menu) => {
            assert.equal(s.layersEnabled, true);
            menu.editorTools.layerData = {active:0,layers:[layer]};
            v.press(); move(522,526); v.move(); v.release();
            s.controller('gamepad_A','keyDown'); s.controller('gamepad_A','keyUp');
        });
    }
}
scenario('hover only', (s,v,enter,move) => {
    for (let i=0;i<200;i++) {move(480+i%64,512);v.move();}
    v.release();
});
scenario('camera and presets tabs', (s,v,enter) => {
    for (let i=0;i<32;i++) {
        v.move(); s.hide(); v.press(); v.move(); v.release(); v=enter();
    }
});
scenario('modal, preview, pending texture and outside', (s,v,enter,move,menu) => {
    menu.modal={};v.press();v.move();menu.modal=undefined;
    s.livePreview=true;v.press();s.livePreview=false;
    v.imageReady=false;v.press();v.imageReady=true;
    move(-32,512);v.press();move(512,512);v.move();v.release();
});
for (const [name,aux,key,secondary] of [['right rotate',true,0,false],['right pan',true,0,true],
    ['space rotate',false,32,false],['shift pan',false,16,false]]) {
    scenario(name, (s,v,enter,move) => {
        if (key) keys.add(key);
        if (secondary) s.secondary(true);
        if (aux) v.pressAux(); else v.press();
        move(525,525);v.move();v.release();v.move();
    });
}
scenario('controller navigation', s => {
    for (const key of ['left','right','up','down']) s.controller(key,'keyHold');
    for (const key of ['gamepad_X','gamepad_Y']) {
        s.controller(key,'keyDown');s.controller('left','keyHold');s.controller(key,'keyUp');
    }
    s.controller('gamepad_A','keyUp');
});
scenario('mask', (s,v)=>{v.press();v.release();}, 'mask',0);
scenario('mouse press and release', (s,v)=>{v.press();v.release();}, 'geometry');
scenario('controller accept', (s)=>{s.controller('gamepad_A','keyDown');s.controller('gamepad_A','keyUp');},'geometry');
scenario('mouse drag then camera tab', (s,v,enter,move)=>{
    v.press();move(520,517);v.move();s.hide();enter().move();
}, 'geometry');
// hide() ends an active stroke before setting active=false. The normal
// queued path drops an action delivered during Camera. The active 1.0.1
// panel gets the history row before EndPaintMesh returns instead.
scenario('stroke still held when switching to Camera', (s,v,enter)=>{
    v.press();
    s.hide();
    assert.equal(s.active,false);
    assert.equal(s.history.length,1);
    assert.equal(s.historyIndex,0);
    assert.equal(s.history[0].part,"Face");
    assert.match(s.actionName(s.history[0]),/^Inflate/);
    enter();
    s.undo();assert.equal(s.historyIndex,-1);
    s.redo();assert.equal(s.historyIndex,0);
    s.undo();assert.equal(s.historyIndex,-1);
},'history');
const args = process.argv.slice(4);
const input = {scenarios, layers: !!layerMethods};
if (args.length===1 && args[0]!=='--cosave') input.look=JSON.parse(fs.readFileSync(0,'utf8'));
const run=spawnSync(process.argv[3],args,{input:JSON.stringify(input), encoding:'utf8',windowsHide:true});
if (run.error) throw run.error;
process.stdout.write(run.stdout);
process.stderr.write(run.stderr);
assert.equal(run.status,0);
