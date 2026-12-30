// Execute the pinned frontend's own logic with a minimal Scaleform host.
// The two native programs use generated data and a private temporary Data tree.
'use strict';
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const {spawnSync} = require('node:child_process');
const {source, extract, model, bridge, layerController} = require('./FrontendSource');
const [, , , checker, fixture] = process.argv;
const menu = source('Menu.as', 'c894daa8458ef4fcd3dbe5c5ebea27e1c6697eb502e548831ae4e4fe9384c0b9');
const presets = source('Presets.as', '1b0ff746c6d90c0bc85f910c11d763d139dda4c63505d0e6bcdfecc5ead2cf44');
const sculpt = source('Sculpt.as', '44380b6870e74d034bc5648f10e0d115a4cf16681212c73eb9b49336960d853f');
const colors = source('Colors.as', 'd969d63ba92cae975c22fd2ce66c16fc3ef64eaee73dfc32ae02b584947f83ac');
const details = source('Details.as', 'f581478a2933b2dcf5174a19ef43324a59d1829eaece92308530a881dc1203c9');
const dyes = source('Dyes.as', 'c510ce0277480e84a8a026f2ab0810c829d376624c0bd4a21ecddb6873961b7e');
const layout = source('../../Common/openrm/Layout.as', 'f378ba845c1634ae50a8dce67f506648f6b6d08e985afe0fd73770b8771c8207');
const methods = (text, ...names) => names.map(name => extract(text, name)).join('\n')+'\n';
const code = (layerController ? methods(layerController, 'canSculpt') : '') +
    methods(model, 'Model', 'numeric', 'reject', 'setCategories', 'setChoices') +
    methods(bridge, 'padKey') + methods(menu, 'announceSliders', 'requestHair') +
    methods(layout, 'overhang', 'shift') + methods(sculpt, 'importHead', 'readHead') +
    methods(presets, 'chooseFile', 'listFiles', 'pickFile', 'parentPath', 'normalize');
const root = fs.mkdtempSync(path.join(process.cwd(), 'menu-interop-'));
const folder = path.join(root, 'Data', 'SKSE', 'Plugins', 'CharGen', 'Test Têtes');
const head = path.join(folder, 'Neige 雪.nif');
const tint = path.join(folder, 'Neige 雪.dds');
function native(method, args) {
    const result = spawnSync(checker, [], {cwd: root, input: JSON.stringify({method,args}),
        encoding: 'utf8', windowsHide: true, timeout: 10000});
    if (result.error) throw result.error;
    assert.equal(result.status, 0, result.stderr);
    return result.stdout;
}
try {
    // Use the fork's real picker methods. Native tint ordinals must stay
    // independent of extra texture choices, including on race changes.
    const picker = vm.runInNewContext(methods(colors,'textureChoices','browseTextures','applyTexture','addTints','tintAction')+
        methods(details,'openTextures','applyPart','folder','masks')+
        '({textureChoices,browseTextures,applyTexture,addTints,tintAction,openTextures,applyPart,folder,masks})',
        {openracemenu:{Widgets:{plain:String},Model:{numeric:x=>Number.isFinite(Number(x))}}});
    const calls=[];
    const api={TintMasks:()=>['a.dds','b.dds']};
    const game={api:{plugins:{OpenRaceMenuPreviews:api}},event:(...args)=>calls.push(args)};
    const editor={model:{generation:5},modal:{},endSliderDrag(){},flush(){},closeDialog(){},
        presets:{tintsReceived(){}},notice:(...args)=>calls.push(args)};
    const stock=[{name:'Original',path:'Body/Stock.dds'}];
    const tintSlot={type:256,index:0,texture:'Body/Stock.dds',name:'Body 1'};
    const pal=editor.colors={...picker,bridge:game,menu:editor,currentTint:tintSlot,groups:{},textures:{256:stock},
        editable:()=>true,findTint:()=>tintSlot,maskType:()=>3};
    const browser=editor.detailBrowser={...picker,bridge:game,menu:editor,load(){}};
    assert.equal(pal.textureChoices(256),stock);
    api.CatalogPaints=()=>undefined;
    assert.equal(pal.textureChoices(256),stock);
    api.CatalogPaints=kind=>kind===256?['Dup;;body\\stock.dds','Ink;;Body/Ink.dds|Body/Ink_n.dds',
        'Dup2;;BODY/INK.dds','Bad','Name;;',';;Bad.dds']:['Liner;;Masks/F.dds'];
    pal.browseTextures();
    assert.equal(stock.length,1);
    assert.equal(browser.items.length,2);
    assert.equal(browser.items[1].cache.path,'Body/Ink.dds');
    assert(browser.applyPart(1,false));
    assert.equal(tintSlot.texture,'Body/Ink.dds');
    assert(browser.applyPart(browser.original,true));
    assert.deepEqual(calls,[['RSM_OverlayTextureChange','Body/Ink.dds|Body/Ink_n.dds',256000],
        ['RSM_OverlayTextureChange','Body/Stock.dds',256000]]);
    editor.model.generation++;
    assert.equal(browser.applyPart(1,false),false);
    assert.equal(pal.textureChoices(3)[0].path,'Masks/F.dds');
    api.CatalogPaints=()=>['Liner;;Masks/M.dds','Invalid;;A.dds|B.dds'];
    assert.deepEqual(Array.from(pal.textureChoices(3),row=>row.path),['Masks/M.dds']);
    assert.deepEqual(browser.masks({max:0}),['a.dds']);
    pal.addTints('body',['256;;42;;Body/Ink.dds;;0;;Skin/Base.dds']);
    pal.currentTint=pal.groups.body[0];
    pal.tintAction({action:'skin'});
    assert.deepEqual(calls.at(-1),['Base skin texture','Skin/Base.dds']);
    assert.equal(pal.currentTint.texture,'Body/Ink.dds');
    fs.mkdirSync(folder, {recursive: true});
    const nif = spawnSync(fixture, ['--fixture'], {cwd: root, windowsHide: true, timeout: 10000});
    assert.equal(nif.status, 0);
    assert.equal(nif.stdout.subarray(0,8).toString(), 'Gamebryo');
    fs.writeFileSync(head, nif.stdout);
    fs.writeFileSync(tint, 'not a NIF');
    // Use the shipped panel methods to build the actual native argument
    // list. Only the list widgets and the inventory itself are simulated.
    const panel = JSON.parse(native("dyePanel",[]));
    const actions = vm.runInNewContext(methods(dyes,"Dyes","show","chooseItem","chooseLayer",
        "chooseColor","setColor","previewColor","resetAll")+`
        let rows, picker;
        const calls=[];
        const owner={bridge:{dye(name,args) {
            assert(args[0]===20);
            if (name==="GetDyeableItems") return panel.items;
            if (name==="GetDyeItems") return panel.supplies;
            calls.push(JSON.parse(JSON.stringify([name,args])));
        }},leftList:{show(title,list) {rows=list;},active() {return true;}},
        colors:{picker(value,self,done,context,preview) {picker=next=>self[preview](next,context);}},
        confirm(title,name,receiver,method) {receiver[method]();}};
        Object.assign(Dyes.prototype,{show,chooseItem,chooseLayer,chooseColor,setColor,previewColor,resetAll});
        const ui=new Dyes(owner);
        ui.show();
        ui.chooseItem(rows[0]);
        assert(rows.length===3);
        ui.chooseLayer(rows[0]);
        assert(rows[2].name==="Potion" && rows[3].color===0);
        ui.chooseColor(rows[2]);
        ui.chooseLayer(rows[1]);
        ui.chooseColor(rows[3]);
        ui.chooseLayer(rows[0]);
        ui.chooseColor(rows[0]);
        picker(-1);
        picker(0xff445566);
        ui.chooseColor(rows[1]);
        ui.chooseLayer(rows[2]);
        JSON.stringify(calls);
    `, {panel,assert}, {timeout:1000});
    const replay=JSON.parse(native("dyePanel",JSON.parse(actions)));
    assert.deepEqual(replay.steps,[
        [0xff123456,0xff202020,0xff123456,2], [0xff123456,0,0xff123456,3],
        [0xffffffff,0,0xffffffff,3], [0xff445566,0,0xff445566,3],
        [0xff424242,0,0,1], [0xff424242,0xff202020,0,0]]);
    // Inspect the real order at both queue barriers. A final add-on
    // slider message may be waiting even when the movie has flushed.
    const presetTrace=methods(menu,'flush')+
        methods(presets,'loadFile','reloadSliders','cancelSync','isJson','trace');
    const flow=vm.runInNewContext(presetTrace+`
        const order=[];
        function clearInterval() {}
        function setInterval(obj,name,delay) {order.push([name,delay]); return 1;}
        function noop() {}
        const bridge={api:{},event:(...args)=>order.push(args),
            nativeCall(name,args) {order.push([name]); return false;}};
        const owner={bridge,mode:0,flush,ui:{dialog:{}},status:noop,bottomHints:noop,
            publishReadiness:noop,sculpt:{leave:noop},
            pending:{callback:"ORM_Hips",value:0.5,addon:true},
            colors:{changingSlider:noop,clearTextureColors:noop,
                applyPreset:()=>order.push(["colors"]),presetTintCount:()=>0}};
        const session={menu:owner,bridge,isJson,trace,application:{},cancelSync,loadFile,reloadSliders};
        session.loadFile({name:"test.jslot",path:"test.jslot"});
        session.reloadSliders();
        JSON.stringify(order);
    `,{},{timeout:1000});
    assert.deepEqual(JSON.parse(flow),[
        ['RSM_SliderChange','ORM_Hips',0.5],['LoadPreset'],['RSM_RequestTintSave','',0],
        ['reloadSliders',500],['ReloadSliders'],['RSM_RequestTintLoad','',0],['colors']]);
    // A second native preset can replace the first while the browser is
    // applying. Keep the timer and the exact-zero / hair edits in the
    // original ActionScript, including its local reference to sync.
    const colorTrace=presetTrace+methods(model,"numeric")+
        methods(colors,"applyPreset","applyTintColor","editable","findTint","presetTintCount");
    for (const mode of ["same","replace","reload","race","sex","foreign","refuse"]) {
        const result=JSON.parse(vm.runInNewContext(colorTrace+`
            const events=[],openracemenu={Model:{numeric}};
            function clearInterval() {}
            function setInterval() {return 1;}
            function noop() {}
            let retired,refused;
            const bridge={api:{},event:(...args)=>events.push(args),
                nativeCall(name,args) {
                    if(name==="LoadPreset") Object.assign(args[1],{
                        tints:[{index:4,color:0},{index:7,color:0xff203040}],hairColor:0x010203});
                    if(name==="ReloadSliders") {
                        const result=timer(session.sync);
                        retired=result.retired;
                        refused=result.refused;
                        Object.assign(session.sync,result.sync);
                    }
                    return false;
                }};
            const owner={bridge,mode:0,flush:noop,ui:{dialog:{}},status:noop,bottomHints:noop,
                refresh:noop,publishReadiness:noop,sculpt:{leave:noop}};
            owner.colors={bridge,menu:owner,clearTextureColors:noop,capability:()=>({enabled:true}),
                applyPreset,applyTintColor,editable,findTint,presetTintCount,
                groups:{face:[{type:7,index:3,nativeIndex:4},{type:9,index:1,nativeIndex:7}]}};
            const session={menu:owner,bridge,isJson,trace,application:{},cancelSync,loadFile,reloadSliders};
            session.loadFile({name:"test.jslot",path:"test.jslot"});
            session.reloadSliders();
            JSON.stringify({retired,refused,events,finished:session.sync===undefined});
        `,{timer:sync=>JSON.parse(native("presetTimer",[sync,mode]))},{timeout:3000}));
        const stale=["replace","reload","race","sex"].includes(mode);
        assert.equal(result.retired,stale);
        assert.equal(result.refused,mode==="refuse");
        assert(result.finished);
        const expected=[["RSM_RequestTintSave","",0],["RSM_RequestTintLoad","",0]];
        if (!stale) expected.push(["RSM_TintColorChange","0",7003],
            ["RSM_HairColorChange",String(0xff010203|0),0]);
        assert.deepEqual(result.events,expected);
    }
    // Sex changes replace the sliders but keep the movie's texture catalog.
    // Count reads of existing paths rather than timing the test machine.
    const paintTrace=methods(menu,'SetOptionSliders','announceSliders','RSM_AddWarpaints','requestHair')+
        methods(model,'Model','setNative','isChoice','numeric')+methods(bridge,'array')+
        methods(colors,'Colors','clearTextureColors','addTextures');
    const initial=JSON.parse(native('warpaints',[
        'Actors/Character/Character Assets/TintMasks/MaleHeadWarPaint_01.dds',
        ...Array.from({length:127},(_,i)=>'Paint'+i+'.dds')]));
    assert.equal(initial.length,128);
    const batches=[initial.slice(0,64),initial.slice(64)];
    const next=[...initial,'New;;New.dds'];
    const delta=JSON.parse(native('warpaintDelta',[batches,next]));
    assert.deepEqual(delta,['New;;New.dds']);
    assert.deepEqual(JSON.parse(native('warpaintDelta',[batches,initial])),[]);
    function switchSex(rows) {
        return JSON.parse(vm.runInNewContext(paintTrace+`
            const openracemenu={Model:{numeric},Bridge:{array}},events=[];
            function clearInterval() {}
            function noop() {}
            Object.assign(Model.prototype,{setNative,isChoice});
            Object.assign(Colors.prototype,{clearTextureColors,addTextures});
            const host={model:new Model(),modal:{},presets:{application:{},slidersReloaded:noop},
                bridge:{event:(...args)=>events.push(args)},trace:noop,refresh:noop,
                publishReadiness:announceSliders,SetOptionSliders,RSM_AddWarpaints,requestHair};
            host.colors=new Colors(host);
            host.SetOptionSliders('Sex',4,'ChangeSex',0,1,0,1,-1);
            for (const batch of batches) host.RSM_AddWarpaints(...batch);
            let reads=0;
            for (const item of host.colors.textures[7]) {
                const path=item.path;
                Object.defineProperty(item,'path',{get(){++reads;return path;}});
            }
            host.SetOptionSliders('Sex',4,'ChangeSex',0,1,1,1,-1);
            for (let i=0;i<rows.length;i+=64) host.RSM_AddWarpaints(...rows.slice(i,i+64));
            JSON.stringify({reads,events,paints:host.colors.textures[7]});
        `,{batches,rows},{timeout:1000}));
    }
    const full=switchSex(next),filtered=switchSex(delta);
    assert.equal(full.reads,initial.length*next.length);
    assert.equal(filtered.reads,initial.length);
    assert.equal(filtered.paints.length,next.length);
    assert.deepEqual(filtered.paints,full.paints);
    assert.deepEqual(filtered.events,[
        ['RSM_Initialized','',0],['RSM_SliderChange','ChangeHairColorPreset',0],['RSM_Reinitialized','',0]]);
    const tests = [
        'var openracemenu={Model:{numeric}}, Stage={};',
        'Object.assign(Model.prototype,{reject,setCategories,setChoices});',
        'var m=new Model();',
        'm.setChoices("class","Class",[]);',
        'assert(m.setCategories(["",2,"Body",4,"Head",8]));',
        'assert(m.limited && m.categories.length===3 && m.categories[2].key==="native:8");',
        'm.setChoices("trait","Trait",[]); assert(m.categories.length===3);',
        'assert(m.setCategories(["Race",2,"Body",4]));',
        'assert(!m.limited && m.categories[1].key==="race" && m.categories[3].key==="trait");',
        'assert(padKey("Ready Weapon")===278 && padKey("Sprint")===272 && padKey("Sneak")===272);',
        'var clip={globalToLocal:function(){}, button:{_x:20,ormPlace:{x:20}}};',
        'for (var excess of [0,200,640]) {',
        '    Stage.visibleRect={x:-excess,width:1280+2*excess};var d=overhang(clip);',
        '    assert(d.left===excess && d.right===excess);',
        '    shift(clip,["button","absent"],-d.left); assert(clip.button.ormPlace.x===20-excess);',
        '    shift(clip,["button"],d.left);assert(clip.button._x===20);',
        '}',
        'var events=[], wire=[];',
        'var bridge={event:(...args)=>events.push(args),nativeCall:(name,args)=>{',
        '    wire.push([name,args]); return JSON.parse(native(name,args));}};',
        'var host={bridge,model:{generation:1},announcedSliders:0,initialized:false,presets:{application:{}}};',
        'function clearInterval(){}',
        'announceSliders.call(host); assert(host.hairPending);',
        'requestHair.call(host,["Custom;;Other.dds"]);assert(events.length===1);',
        'var paints=JSON.parse(native("warpaints",["Other.dds","Textures/Actors/Character/Character Assets/TintMasks/MaleHeadWarPaint_01.dds"]));',
        'requestHair.call(host,paints);requestHair.call(host,paints);',
        'assert(!host.hairPending && events.length===2);',
        'host.model.generation=2; announceSliders.call(host); requestHair.call(host,paints);',
        'assert(events.length===3 && events[2][0]==="RSM_Reinitialized");',
        'bridge.event("RSM_SliderChange","ChangeHairColorPreset",0);',
        'assert(JSON.stringify(JSON.parse(native("hair",events)))==="[false,true]");',
        'Array.prototype.sortOn=function(key){this.sort((a,b)=>a[key].localeCompare(b[key]));};',
        'var rows=[],closed=0,mapped=0;',
        'var ui={showList:(title,list)=>rows=list,closeDialog:()=>++closed,status:msg=>{throw Error(msg);}};',
        'ui.presets={bridge,menu:ui,chooseFile,listFiles,pickFile,parentPath,normalize};',
        'var editor={menu:ui,bridge,readHead,endGesture:function(){},showMapping:()=>++mapped,',
        '    meshes:[{name:"Face",vertices:3,morphable:true},{name:"Hair",vertices:3,morphable:false}]};',
        // Run the 1.5 layer guard before opening the actual file picker.
        // The earlier controller has no layer state or import restriction.
        ...(layerController ? [
            'var notices=[],layer={visible:false,opacity:100};',
            'ui.editorTools={menu:{status:msg=>notices.push(msg)},canSculpt,layerData:{active:0,layers:[layer]}};',
            'importHead.call(editor);assert(rows.length===0 && notices.length===1);',
            'layer.visible=true;layer.opacity=50;',
            'importHead.call(editor);assert(rows.length===0 && notices.length===2);',
            'layer.opacity=100;',
        ] : []),
        'importHead.call(editor);',
        'assert(rows.length===1 && rows[0].directory && rows[0].name==="Test Têtes");',
        'ui.presets.pickFile(rows[0]);assert(rows.length===2 && rows[0].name==="Parent folder");',
        'ui.presets.pickFile(rows[0]);assert(rows.length===1);',
        'ui.presets.pickFile(rows[0]);assert(rows[1].name==="Neige 雪.nif");',
        'ui.presets.pickFile(rows[1]);',
        'assert(wire.at(-1)[0]==="ImportHead" && wire.at(-1)[1][0]==="SKSE/Plugins/CharGen/Test Têtes/Neige 雪.nif");',
        'assert(mapped===1 && closed===1 && editor.mapping[0]>=0 && editor.mapping[1]===-1);',
        'assert(JSON.parse(native("ImportHead",["SKSE/Plugins/CharGen/../Neige 雪.nif"])).length===0);',
    ];
    vm.runInNewContext(code+tests.join('\n'), {assert, native}, {timeout: 30000});
    console.log('OpenRaceMenu 1.0.1 limited categories, controller, layout, hair and nested Unicode head import passed');
} finally {
    for (const file of [head, tint]) if (fs.existsSync(file)) fs.unlinkSync(file);
    for (let dir=folder; dir.startsWith(root+path.sep); dir=path.dirname(dir)) {
        if (fs.existsSync(dir)) fs.rmdirSync(dir);
    }
    fs.rmdirSync(root);
}
