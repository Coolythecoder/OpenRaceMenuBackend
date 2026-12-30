// Exercise the ECMAScript subset of the pinned ActionScript model. The
// checkout is a build input only. No frontend source is embedded here.
'use strict';
const fs = require('node:fs');
const path = require('node:path');
const crypto = require('node:crypto');
const assert = require('node:assert/strict');

const folder = process.argv[2];
// Use the controller hash to select an entire reviewed set. Mixing menu
// sources from different releases must fail even when each file is known.
const editor14 = {
    'Menu.as': '8dd55f8175703a8026fc358f42bb080da950c4eed6f4a47210a03feaa6cdb8bf',
    'Presets.as': 'bc72e40319c8dd3dc5234d3c3cd09a0bfed6df8cbe2e1e8324c9e3347674813c',
    'Sculpt.as': 'a4fc4d4c96c565182481b431f993e3697e3093b53f9abfeb3ab600f4190759b0',
    'Colors.as': '280f2a5a44ed61cd93bda9d8d66934bd39271fae6df35e4530d7f0afba80f1ab',
};
const editor15 = {
    ...editor14,
    'Menu.as': 'feb87b6b2ed82f66226c300e56217ef554e5e241ecbc4d4fc581e082333e71af',
    'Sculpt.as': 'e9c1bd9e80c78cb5707dcd1898edda6e9d17ae5fbfe800c7bd61eed9c08d71d8',
};
const controllers = new Map([
    ['a1315e2295004f943a62c171baf9ca2939ec1d9050b9147d59aa044c8ba0be17', editor14],
    ['818c7db26504c36317518d9fd04c72fd8c85e9d1039f08fe7bd03803207cda99', editor15],
    // The combined 1.5 release extends the earlier test controller with saved projects and looks.
    ['378d3e92eef9a8b49e6f0e42aa0e93edc743f4f61edfbf171e994a4781dead39', editor15],
]);
const controller = path.join(folder, 'EditorTools.as');
let editorFiles = {};
let layerController;
if (fs.existsSync(controller)) {
    const bytes = fs.readFileSync(controller, 'utf8').replace(/\r\n/g, '\n');
    editorFiles = controllers.get(crypto.createHash('sha256').update(bytes).digest('hex'));
    assert(editorFiles, 'Review the editor controller before running movie methods');
    if (editorFiles === editor15) layerController = bytes;
}
function source(file, digest) {
    if (editorFiles[file]) digest = editorFiles[file];
    const body = fs.readFileSync(path.join(folder, file), 'utf8').replace(/\r\n/g, '\n');
    // The on-demand menu updates the comment on the head-part page callback.
    if (file === 'Details.as' && body.includes('Ask for the visible page only.'))
        digest = 'cd8ef739e9bcae8314a434a6fe9c76dd5d306e310952d08b5ebb815f876249cc';
    assert.equal(crypto.createHash('sha256').update(body).digest('hex'), digest,
        'Review the pinned frontend model before running its methods');
    return body;
}
const model = source('Model.as', 'baa842c7f8c599c622b3c5f16df31c739a4bbf3b1e245ed2512bbb4a6e91f736');
const bridge = source('Bridge.as', '33aa76c5924d4d3f422d789392414c2f42335e3a8fdc6d51726d4352ab8ef12a');
function extract(body, name) {
    const start = body.indexOf('function ' + name + '(');
    assert(start >= 0);
    let depth = 0;
    for (let i = body.indexOf('{', start); i < body.length; ++i) {
        if (body[i] === '{') ++depth;
        if (body[i] === '}' && --depth === 0) return body.slice(start, i + 1);
    }
    throw Error('Unclosed method ' + name);
}
module.exports = {source, extract, model, bridge, layerController};
