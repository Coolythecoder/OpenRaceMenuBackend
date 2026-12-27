// SPDX-License-Identifier: GPL-3.0-or-later
// Execute the actual pinned Camera panel, numeric formatter and menu teardown.
// No game files, live movie or user settings are read or written.
'use strict';
const assert = require('node:assert/strict');
const vm = require('node:vm');
const {extract, source} = require('./FrontendSource');
const camera = source('Camera.as', '71bf7d213affa2b7344de2f9d733787f865dc73cff633a236b1be8a2929bcb9e');
const menu = source('Menu.as', 'c894daa8458ef4fcd3dbe5c5ebea27e1c6697eb502e548831ae4e4fe9384c0b9');
const widgets = source('Widgets.as', 'ee7f406c1ed9823d5b5c27a235f58e9039b6d8592832a59def6248407ea5d3bb');
const methods = ['copy','enter','capture','render','choose','setValue','zoom','toggleZoom','handleKey','reset','restore'];
const noop = () => {};
const {Camera, dispose} = vm.runInNewContext([
    extract(camera, 'Camera'), ...methods.map(n => extract(camera,n)),
    'Object.assign(Camera.prototype,{' + methods.join(',') + '});',
    extract(widgets,'number'), 'openracemenu.Widgets.number=number;',
    extract(menu,'dispose'), '({Camera,dispose})'
].join('\n'), {
    clearInterval:noop, Mouse:{removeListener:noop}, gfx:{ui:{NavigationCode:{UP:'up',RIGHT:'right'}}},
    openracemenu:{Widgets:{title:noop, list(panel,rows) {
        panel.rows=rows;
        rows.forEach((data,i)=>{panel["row"+i]={data};});
    }}}
}, {timeout:1000});
const identity = [1,0,0,0,1,0,0,0,1];
function editor(start, axes=identity) {
    let position = {...start}, rotation = identity;
    const writes = [];
    const owner = {
        mode:2, ui:{settings:{}}, status:noop, presets:{application:{cancel:noop},cancelSync:noop},
        textEntry:{close:noop}, endSliderDrag:noop, flush:noop, colors:{clearTextureColors:noop},
        sculpt:{leave:noop}, apprentice:{send:noop}, inputDelegate:{removeEventListener:noop},
        dispose, bridge:{dispose:noop, game:noop, nativeCall(name,args) {
            switch (name) {
            case 'GetPlayerPosition': return {x:1,y:2,z:3};
            case 'GetPlayerRotation': return rotation.slice();
            case 'SetPlayerRotation': rotation = Array.from(args[0]); return;
            case 'GetRaceSexCameraPos': return {...position};
            case 'GetRaceSexCameraRot': return axes.slice();
            case 'SetRaceSexCameraPos':
                position = {...args[0]};
                writes.push({position,disposing:!!owner.disposed});
                return;
            default: assert.fail(name);
            }
        }}
    };
    const panel = owner.camera = new Camera(owner);
    return {panel,owner,writes, move:p=>{position={...p};}, position:()=>position, rotation:()=>rotation,
        display:()=>Array.from(owner.ui.settings.rows.slice(0,3),r=>r.display)};
}
const base = {x:50,y:-100,z:120};
const a = editor(base);
a.panel.enter();
assert.deepEqual(Array.from(a.owner.ui.settings.rows.slice(0,3), r => r.name),
    ['Horizontal offset','Distance offset','Height offset']);
a.panel.setValue(12.5,'x');
a.panel.setValue(-6,'y');
a.panel.setValue(8.1,'z');
assert.deepEqual(a.display(),['12.5','-6','8.1']);
assert.deepEqual(a.position(),{x:62.5,y:-106,z:128.1});
// The unmodified frontend treats the current view as its new zero on tab entry.
a.panel.enter();
assert.deepEqual(a.display(),['0','0','0']);
assert.deepEqual(a.position(),{x:62.5,y:-106,z:128.1});
a.panel.setValue(19,'z');
a.panel.setValue(45,'yaw');
assert.notDeepEqual(a.rotation(),identity);
a.owner.dispose();
assert.deepEqual(a.writes.at(-1), {position:base,disposing:true});
assert.deepEqual(a.rotation(),identity);
const closed = a.writes.length;
a.owner.dispose();
assert.equal(a.writes.length,closed);
const b = editor(base);
b.panel.enter();
assert.deepEqual(b.display(),['0','0','0']);
b.panel.setValue(-2,'x');
b.panel.reset();
assert.deepEqual(b.writes.at(-1), {position:base,disposing:false});
assert.deepEqual(b.display(),['0','0','0']);
b.panel.handleKey({value:'keyDown',navEquivalent:'up'},'');
assert.equal(b.position().z,base.z+5);
assert.deepEqual(b.display(),['0','0','0']);
b.panel.zoom(1);
assert.deepEqual(b.display(),['0','-2','0']);
b.owner.dispose();
assert.deepEqual(b.position(),base);
console.log('Pinned 1.0.1 camera recaptures zero, distinguishes Reset from disposal and restores the original transform.');

// Send only the live camera fields to the backend adapter. Feed its result
// into the actual frontend and check the displayed strings and next edit.
const {spawnSync} = require('node:child_process');
const executable=process.argv[3];
assert(executable,'The backend camera interop test executable is required');
function backend(editor,details,overrides={}) {
    const {mode,disposed,camera:{position,original,axes,panOrigin,offsets,selected}}=editor.owner;
    const input={captured:editor.captured,samePosition:editor.captured===position,
        owner:{mode,disposed,camera:{position,original,axes,panOrigin,offsets,selected,...overrides}},...details};
    const result=spawnSync(executable,[],{input:JSON.stringify(input),encoding:'utf8',windowsHide:true});
    if (result.error) throw result.error;
    assert.equal(result.status,0,result.stderr);
    return JSON.parse(result.stdout);
}
function restore(editor,saved,applied) {
    const next=backend(editor,{saved,applied});
    assert(next);
    assert.deepEqual(next.original,{...editor.panel.original});
    Object.assign(editor.panel,next);
    editor.captured=editor.panel.position;
    editor.cameraState={saved,applied:true};
    if (!applied) editor.move(next.position);
    editor.panel.render();
}
function track(editor,single=false) {
    const native=editor.owner.bridge.nativeCall;
    const edits=[];
    editor.owner.bridge.nativeCall=(name,args)=>{
        const old=editor.position();
        const result=native(name,args);
        if (name==='GetRaceSexCameraRot' && editor.owner.mode===2) {
            editor.captured=editor.panel.position;
            if (editor.cameraState) editor.cameraState.pending=true;
        }
        if (name==='GetRaceSexCameraPos') editor.lastRead=result;
        if (name==='GetRaceSexCameraPos' && editor.cameraState) {
            const {x,y,z}=result;
            const next=backend(editor,{...editor.cameraState, read:[x,y,z]});
            if (next) {
                Object.assign(editor.panel,next);
                editor.captured=editor.panel.position;
                if (!editor.cameraState.applied) editor.move(next.position);
                editor.cameraState.applied=true;
                editor.cameraState.pending=false;
                editor.lastRead={...editor.position()};
                return editor.lastRead;
            }
        }
        if (name==='SetRaceSexCameraPos') {
            const {x,y,z}=args[0];
            const update=backend(editor,{request:[x,y,z],fromRead:editor.lastRead===args[0],
                ...editor.cameraState,current:[old.x,old.y,old.z]});
            if (update) {
                edits.push(update.offsets);
                editor.cameraState={saved:update.offsets,applied:true};
                if (update.merged) {
                    Object.assign(editor.panel,update.merged);
                    editor.captured=editor.panel.position;
                    editor.move(update.merged.position);
                    return result;
                }
                editor.panel.position=update.position;
                editor.captured=editor.panel.position;
            }
            // The engine camera node always stores float positions.
            if (single) editor.move({x:Math.fround(x),y:Math.fround(y),z:Math.fround(z)});
        }
        return result;
    };
    return edits;
}
const c=editor(base);
const values=track(c);
c.panel.enter();
c.panel.setValue(12.5,'x');
c.panel.setValue(-6,'y');
c.panel.setValue(8.1,'z');
c.owner.dispose();
assert.deepEqual(c.position(),base);
assert.deepEqual(values,[[12.5,0,0],[12.5,-6,0],[12.5,-6,8.1]]);
const saved=values.at(-1);
// A new world has a different camera orientation and origin.
const origin={x:-12,y:50,z:10};
const d=editor(origin,[0,-1,0,1,0,0,0,0,1]);
const changed=track(d);
d.panel.enter();
const first={saved,applied:false};
assert.equal(backend(d,first,{axes:[]}),null);
assert.equal(backend(d,first,{offsets:{x:0,y:0}}),null);
assert.equal(backend(d,first,{position:{x:2,y:5,z:8}}),null);
assert.equal(backend(d,first,{panOrigin:{x:0,y:0,z:0}}),null);
for (const reject of ['position','panOrigin','offsets','_ormViewPosition'])
    assert.equal(backend(d,first,{reject}),null);
d.owner.mode=0;
assert.equal(backend(d,first),null);
d.owner.mode=2;
restore(d,saved,false);
assert.deepEqual(d.display(),['12.5','-6','8.1']);
assert.deepEqual(d.position(),{x:-6,y:62.5,z:Math.fround(18.1)});
assert.equal(backend(d,first),null);
d.panel.enter();
restore(d,saved,true);
assert.deepEqual(d.display(),['12.5','-6','8.1']);
assert.deepEqual(d.position(),{x:-6,y:62.5,z:Math.fround(18.1)});
d.panel.handleKey({value:'keyDown',navEquivalent:'up'},'');
assert.deepEqual(changed,[]);
restore(d,saved,true);
assert.deepEqual(d.position(),{x:-6,y:62.5,z:Math.fround(23.1)});
d.panel.setValue(20,'x');
assert.deepEqual(d.position(),{x:-6,y:70,z:Math.fround(23.1)});
assert.deepEqual(changed,[[20,-6,8.1]]);
d.panel.reset();
assert.deepEqual(d.position(),origin);
assert.deepEqual(d.display(),['0','0','0']);
assert.deepEqual(changed.at(-1),[0,0,0]);
assert.equal(backend(d,{saved:changed.at(-1),applied:false}),null);
d.owner.dispose();
assert.equal(changed.length,2);
assert.equal(backend(d,first),null);
console.log('Checked three offset edits, save codec, new axes, restored display, repeated capture, pan, Reset, disposal and rejected updates.');
const fractional=editor(base);
const zoomEdits=track(fractional,true);
fractional.panel.enter();
fractional.panel.setValue(12.1,'x');
fractional.panel.setValue(8.1,'z');
fractional.panel.zoom(1);
fractional.panel.zoom(1);
assert.deepEqual(fractional.display(),['12.1','-4','8.1']);
assert.deepEqual(zoomEdits.at(-1),[12.1,-4,8.1]);
fractional.owner.dispose();
assert.deepEqual(fractional.position(),base);
const afterLoad=editor(base);
const nextEdits=track(afterLoad,true);
afterLoad.panel.enter();
restore(afterLoad,[12.1,-4,8.1],false);
afterLoad.panel.zoom(-1);
assert.deepEqual(afterLoad.display(),['12.1','-2','8.1']);
assert.deepEqual(nextEdits.at(-1),[12.1,-2,8.1]);
console.log('Fractional offsets survived float node reads and multiple wheel zooms, including after load.');

// A game-side pan leaves the previous panel in place. Camera.zoom then
// reads the node, immediately recaptures if it differs and edits distance
// before a queued UI task gets a chance to run.
afterLoad.move({x:100,y:-80,z:114});
afterLoad.panel.zoom(1);
assert.deepEqual(afterLoad.display(),['12.1','-4','8.1']);
assert.deepEqual(afterLoad.position(),{x:100,y:-82,z:114});
assert.deepEqual(nextEdits.at(-1),[12.1,-4,8.1]);
afterLoad.panel.enter(); // offsets zeroed again, before the queued rebase
afterLoad.panel.zoom(-1);
assert.deepEqual(afterLoad.display(),['12.1','-2','8.1']);
assert.deepEqual(afterLoad.position(),{x:100,y:-80,z:114});
afterLoad.panel.setValue(15,'x');
assert.deepEqual(afterLoad.position(),{x:Math.fround(102.9),y:-80,z:114});
afterLoad.owner.dispose();
assert.deepEqual(afterLoad.position(),base);
const immediate=editor(base);
const immediateEdits=track(immediate,true);
immediate.panel.enter();
immediate.cameraState={saved:[12.1,-4,8.1],applied:false};
immediate.panel.zoom(1);
assert.deepEqual(immediate.display(),['12.1','-6','8.1']);
assert.deepEqual(immediate.position(),{x:Math.fround(62.1),y:-106,z:Math.fround(128.1)});
assert.deepEqual(immediateEdits.at(-1),[12.1,-6,8.1]);
immediate.panel.reset();
assert.deepEqual(immediate.position(),base);
assert.deepEqual(immediate.display(),['0','0','0']);
console.log('Kept the other axes when zoom followed a game-side pan or preceded a queued restore.');

// A number can be submitted while Camera.capture has cleared all three
// axes and the queued restore has not yet run. Preserve the siblings.
for (const [axis,value,expected] of [
    ['x',17.5,[17.5,-4,8.1]], ['y',-20,[12.1,-20,8.1]], ['z',9.5,[12.1,-4,9.5]]
]) {
    const fast=editor(base);
    const log=track(fast,true);
    fast.cameraState={saved:[12.1,-4,8.1],applied:false};
    fast.panel.enter();
    fast.panel.setValue(value,axis);
    assert.deepEqual(log.at(-1),expected,'first number overwrote a saved sibling');
    assert.deepEqual(fast.display(),expected.map(String));
    const shot={x:Math.fround(base.x+expected[0]),y:Math.fround(base.y+expected[1]),z:Math.fround(base.z+expected[2])};
    assert.deepEqual(fast.position(),shot);
    fast.panel.enter();
    fast.panel.setValue(value,axis);
    assert.deepEqual(log.at(-1),expected,'recapture dropped another axis');
    assert.deepEqual(fast.position(),shot,'repeat capture doubled a camera offset');
    fast.panel.setValue(-11,'y');
    assert.deepEqual(log.at(-1),[expected[0],-11,expected[2]]);
    fast.panel.enter();
    fast.panel.reset();
    assert.deepEqual(log.at(-1),[0,0,0]);
    assert.deepEqual(fast.position(),base);
    fast.owner.dispose();
}
console.log('Preserved two other values when typing before the queued camera restore, including after recapture.');

// Menu initialization can still translate the same camera after capture.
// Neither those extra five units nor the temporarily empty rows are edits.
for (const action of ['x','z','wheel','zero','reset','queued']) {
    const game=editor(base);
    const log=track(game,true);
    const saved=[12.1,-4,8.1];
    game.cameraState={saved,applied:false};
    game.panel.enter();
    const moved={...base,z:base.z+5};
    game.move(moved);
    const expected=saved.slice();
    if (action==='x') game.panel.setValue(expected[0]=17.5,'x');
    if (action==='z') game.panel.setValue(expected[2]=9.5,'z');
    if (action==='wheel') {game.panel.zoom(1);expected[1]-=2;}
    if (action==='zero') {game.panel.selected=2;game.panel.setValue(expected[2]=0,'z');}
    if (action==='reset') {game.panel.reset();expected.fill(0);}
    if (action==='queued') {
        const details={...game.cameraState,queued:[moved.x,moved.y,moved.z]};
        assert.equal(backend(game,{...details,captured:{...base,y:base.y+1}}),null);
        assert.equal(backend(game,{...details,samePosition:false}),null);
        const next=backend(game,details);
        assert(next);
        Object.assign(game.panel,next);
        game.move(next.position);
        game.panel.render();
        assert.deepEqual(log,[]);
    } else assert.deepEqual(log.at(-1),expected,'camera moved before first '+action);
    assert.deepEqual(game.display(),expected.map(String));
    assert.deepEqual(game.position(),action==='reset'?base:{
        x:Math.fround(moved.x+expected[0]),y:Math.fround(moved.y+expected[1]),z:Math.fround(moved.z+expected[2])
    });
    if (action==='x' || action==='z') {
        game.panel.enter();
        const later={...game.position(),x:game.position().x+8};
        game.move(later);
        game.panel.setValue(expected[1]=-10,'y');
        assert.deepEqual(log.at(-1),expected);
        assert.deepEqual(game.position(),{...later,y:later.y-6});
    }
    game.owner.dispose();
    assert.deepEqual(game.position(),base);
}
console.log('Kept the three camera rows through initial movement and later recapture on the same camera.');

// In 1.0.1 a zero submitted through a number dialog and the controller's
// Reset shortcut can send exactly the same xyz. setValue replaces position
// while restore keeps the object returned by the original capture.
for (const row of [0,1,2]) {
    const zero=editor(base);
    const log=track(zero,true);
    const start=[12.1,-4,8.1];
    zero.cameraState={saved:start.slice(),applied:false};
    zero.panel.enter();
    const selected=zero.owner.ui.settings.rows[row];
    zero.owner.editNumber=(_title,_value,_min,_max,_step,scope,method,context)=>{
        assert.equal(scope,zero.panel);
        assert.equal(context,selected.axis);
        scope[method](0,context);
    };
    zero.panel.choose(selected);
    const expected=start.map((value,i)=>i===row?0:value);
    assert.deepEqual(log.at(-1),expected,'typing zero reset the other two axes');
    assert.deepEqual(zero.display(),expected.map(String));
    const view=zero.position();
    zero.panel.enter();
    zero.panel.choose(zero.owner.ui.settings.rows[row]);
    assert.deepEqual(log.at(-1),expected,'zero after recapture lost its siblings');
    assert.deepEqual(zero.position(),view);
    zero.owner.dispose();
    assert.deepEqual(zero.position(),base);

    const reset=editor(base);
    const cleared=track(reset,true);
    reset.cameraState={saved:start.slice(),applied:false};
    reset.panel.enter();
    reset.panel.selected=row;
    reset.panel.reset(); // controller Jump works with a number selected
    assert.deepEqual(cleared.at(-1),[0,0,0]);
    assert.deepEqual(reset.display(),['0','0','0']);
    assert.deepEqual(reset.position(),base);
}
console.log('Kept zero edits separate from controller Reset on all three rows.');

// A pan followed by the opposite numeric offset returns to the original
// coordinates. These are three separate actions even at the same xyz.
const back=editor(base);
const panEdits=track(back,true);
back.panel.enter();
back.panel.handleKey({value:'keyDown',navEquivalent:'up'},'');
assert.equal(back.position().z,base.z+5);
back.panel.setValue(-5,'z');
assert.deepEqual(back.position(),base);
assert.deepEqual(panEdits.at(-1),[0,0,-5],'centering the view erased a numeric height');
back.panel.reset();
assert.deepEqual(panEdits.at(-1),[0,0,0],'Reset failed while already centered');
back.owner.dispose();

const returning=editor(base);
const arrowEdits=track(returning,true);
returning.panel.enter();
returning.panel.setValue(-5,'z');
returning.panel.handleKey({value:'keyDown',navEquivalent:'up'},'');
assert.deepEqual(returning.position(),base);
assert.deepEqual(arrowEdits,[[0,0,-5]],'an arrow pan to the origin erased height');
restore(returning,[0,0,-5],true);
assert.deepEqual(returning.display(),['0','0','-5']);
returning.panel.reset();
assert.deepEqual(arrowEdits.at(-1),[0,0,0],'Reset failed after rebase');
returning.owner.dispose();
console.log('Distinguished arrow pan, numeric entry and Reset at the original position.');
