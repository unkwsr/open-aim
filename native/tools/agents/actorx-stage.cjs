'use strict';
// Exchange geometry and full TRS tracks with import-agent.py without JSON float rounding.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const {readPsk, readPsa} = require('../skins/lib/actorx.cjs');
const dir = process.argv[2];
const work = JSON.parse(fs.readFileSync(path.join(dir, 'inputs.json')));
const results = [];
for (const [i,file] of work.entries()) {
  const prefix=path.join(dir,String(i));
  if (file.endsWith('.psa')) {
    const {name,frames,rate,bones,values}=readPsa(file);
    fs.writeFileSync(prefix+'.bin',Buffer.from(values.buffer));
    results.push({name,frames,rate,names:bones.map(b=>b.name),parents:bones.map(b=>b.parent)});
  } else {
    const mesh=readPsk(file);
    assert(mesh.stats.vertices<=65536 && mesh.bones.length<=256, 'Native mesh limit: '+file);
    fs.writeFileSync(prefix+'.json',JSON.stringify(mesh));
    results.push(mesh.stats);
  }
}
fs.writeFileSync(path.join(dir,'index.json'),JSON.stringify(results));
