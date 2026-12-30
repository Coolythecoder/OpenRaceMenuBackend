// Exercise the ECMAScript subset of the pinned ActionScript model. The
// checkout is a build input only. No frontend source is embedded here.
'use strict';
const fs = require('node:fs');
const path = require('node:path');
const crypto = require('node:crypto');
const assert = require('node:assert/strict');

const folder = process.argv[2];
// The 1.4 source bundle includes the editor tools. Native-only builds can
// still test the original pinned 1.0.1 companion and its movie contracts.
const editorFiles = {
    'Menu.as': '8dd55f8175703a8026fc358f42bb080da950c4eed6f4a47210a03feaa6cdb8bf',
    'Presets.as': 'bc72e40319c8dd3dc5234d3c3cd09a0bfed6df8cbe2e1e8324c9e3347674813c',
    'Sculpt.as': 'a4fc4d4c96c565182481b431f993e3697e3093b53f9abfeb3ab600f4190759b0',
    'Colors.as': '280f2a5a44ed61cd93bda9d8d66934bd39271fae6df35e4530d7f0afba80f1ab',
};
function source(file, digest) {
    if (fs.existsSync(path.join(folder,'EditorTools.as')) && editorFiles[file]) digest = editorFiles[file];
    const body = fs.readFileSync(path.join(folder, file), 'utf8').replace(/\r\n/g, '\n');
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
module.exports = {source, extract, model, bridge};
