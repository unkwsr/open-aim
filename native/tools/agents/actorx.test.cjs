'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const {readPsk} = require('../skins/lib/actorx.cjs');

function chunk(id, size, count, fill) {
  const b = Buffer.alloc(32 + size*count);
  b.write(id);
  b.writeInt32LE(size,24);
  b.writeInt32LE(count,28);
  if (fill) fill(b.subarray(32));
  return b;
}

function fixture({wide=false, smooth=true, bad=false, skin=false, nan=false}={}) {
  const n=wide ? 65537 : 5, w=wide ? 4 : 2;
  const blocks=[
    chunk('ACTRHEAD',0,0),chunk('FUTURE',7,3),
    chunk('PNTS0000',12,n,b=>{
      b.writeFloatLE(nan?NaN:1,12);
      b.writeFloatLE(1,28);
      b.writeFloatLE(1,(n-1)*12+8);
    }),
    chunk(wide?'VTXW0001':'VTXW0000',16,n,b=>{
      for (const [k,p] of [[0,0],[1,1],[2,2],[3,0],[n-1,n-1]]) b.writeUIntLE(p,16*k,w);
      b.writeFloatLE(.75,3*16+8);
    }),
    chunk(wide?'FACE3200':'FACE0000',w*3+6,2,b=>{
      const s=w*3+6;
      [0,1,2].forEach((x,i)=>b.writeUIntLE(x,i*w,w));
      [3,bad?n:n-1,1].forEach((x,i)=>b.writeUIntLE(x,s+i*w,w));
      b.writeUInt32LE(1,s-4);
      b.writeUInt32LE(smooth?1:2,2*s-4);
    }),
    chunk('MATT0000',88,1,b=>b.write('test'))
  ];
  if (skin) {
    blocks.push(chunk('REFSKELT',120,256,b=>{
      for(let i=0;i<256;i++){
        b.writeInt32LE(i-1,i*120+72);
        b.writeFloatLE(1,i*120+88);
      }
    }),chunk('RAWWEIGHTS',12,20,b=>{
      for(let i=0;i<20;i++){
        b.writeFloatLE(1+i%5,i*12);
        b.writeInt32LE([0,1,2,4][Math.floor(i/5)],i*12+4);
        b.writeInt32LE(251+i%5,i*12+8);
      }
    }));
  }
  return Buffer.concat(blocks);
}

test('wide wedge and face indices, unknown chunks, static geometry and UV seam',()=>{
  const mesh=readPsk(fixture({wide:true}));
  assert.equal(mesh.stats.bones,0);
  assert.equal(mesh.stats.triangles,2);
  assert.equal(mesh.stats.vertices,5);
  assert.deepEqual(mesh.stats.bbox,[[0,0,0],[1,1,1]]);
  assert.ok(mesh.uv.some(v=>v[1]===.75));
  const seam=mesh.normal.filter((_,i)=>mesh.position[i].every(x=>!x));
  assert.equal(seam.length,2);
  assert.deepEqual(...seam);
  assert.ok(Math.abs(seam[0][1])>.7 && Math.abs(seam[0][2])>.7);
});
test('hard edges split the shared wedge, unweighted joints survive, strongest four normalized',()=>{
  const m=readPsk(fixture({smooth:false,skin:true}));
  assert.equal(m.stats.vertices,6);
  assert.equal(m.bones.length,256);
  assert.deepEqual(m.joints[0],[255,254,253,252]);
  for (const row of m.weights) assert.ok(Math.abs(row.reduce((x,y)=>x+y)-1)<1e-6);
});
test('static magazines keep socket records without skin weights',()=>{
  const m=readPsk(Buffer.concat([fixture(),chunk('REFSKELT',120,1,b=>b.write('BulletPoint')),
    chunk('RAWWEIGHTS',12,0)]));
  assert.equal(m.bones.length,0);
  assert.equal(m.sockets[0].name,'BulletPoint');
  assert.ok(m.weights.every(w=>w[0]===1));
});
test('corrupt geometry is rejected',()=>{
  assert.throws(()=>readPsk(fixture({bad:true})),/index/);
  assert.throws(()=>readPsk(fixture({nan:true})),/finite/);
  assert.throws(()=>readPsk(fixture().subarray(0,-1)),/Corrupt/);
});
