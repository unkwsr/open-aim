'use strict';
const assert = require('node:assert/strict');

const sub = (a,b) => a.map((v,k) => v-b[k]);
const dot = (a,b) => a.reduce((s,v,k) => s+v*b[k],0);
const cross = ([x,y,z],[u,v,w]) => [y*w-z*v,z*u-x*w,x*v-y*u];
const unit = a => a.map(v => v/(Math.hypot(...a) || 1));

module.exports = function geometry(buf, chunks, bones) {
  assert(chunks.has('ACTRHEAD'), 'Not an ActorX mesh');
  function rows(name, sizes, fn, optional = false) {
    const c = chunks.get(name);
    if (!c && optional) return [];
    assert(c && (!c.count || sizes.includes(c.size)), 'Invalid ' + name);
    return Array.from({length:c.count}, (_,i) => fn(c.at+i*c.size,c.size));
  }
  const floats = (p,n) => {
    const a = Array.from({length:n}, (_,i) => buf.readFloatLE(p+i*4));
    assert(a.every(Number.isFinite), 'Non-finite mesh data');
    return a;
  };
  // ActorX exports already use the native mirrored Y, Z-up centimeter frame.
  // UV0, like the GLB importer, is top-down. No second V reflection.
  const points = rows('PNTS0000',[12],p => floats(p,3));
  const wide = chunks.has('VTXW0001');
  const wedges = rows(wide ? 'VTXW0001':'VTXW0000',[16],p => {
    const point = wide ? buf.readUInt32LE(p) : buf.readUInt16LE(p);
    assert(point < points.length, 'Bad point index');
    return {point,uv:floats(p+4,2),material:buf[p+12]};
  });
  const materials = rows('MATT0000',[88],p => buf.toString('latin1',p,p+64).split('\0')[0]);
  const normals = rows('VTXNORMS',[12],p => floats(p,3),true);
  assert(!normals.length || normals.length === wedges.length || normals.length === points.length);
  const supplied = i => normals[normals.length === wedges.length ? i : wedges[i].point];
  const wideFace = chunks.has('FACE3200');
  const faces = rows(wideFace?'FACE3200':'FACE0000',wideFace?[18,20]:[12],(p,size) => {
    const width = wideFace?4:2;
    const ids = [0,1,2].map(k => buf.readUIntLE(p+k*width,width));
    assert(ids.every(i => i<wedges.length),'Bad wedge index');
    const material = buf[p+3*width];
    assert(material < materials.length,'Bad face material');
    const [a,b,c] = ids.map(i => points[wedges[i].point]);
    return {ids,material,smoothing:buf.readUInt32LE(p+size-4),area:cross(sub(b,a),sub(c,a))};
  });
  assert(faces.length && points.length && wedges.length);
  const raw = points.map(() => new Map());
  rows('RAWWEIGHTS',[12],p => {
    const w=buf.readFloatLE(p), v=buf.readUInt32LE(p+4), j=buf.readUInt32LE(p+8);
    assert(v<points.length && j<bones.length && Number.isFinite(w) && w>=0,'Bad skin weight');
    if (w) raw[v].set(j,(raw[v].get(j)||0)+w);
  },true);
  bones.forEach(({parent},i) => assert(parent>=-1 && parent<i,'Invalid bone hierarchy'));
  const influences = raw.map(row => {
    const list = [...row].sort((a,b) => b[1]-a[1] || a[0]-b[0]).slice(0,4);
    if (!bones.length) list.push([0,1]);
    const total = list.reduce((s,a) => s+a[1],0);
    return list.map(([j,w]) => [j,w/total]);
  });
  // CUE4Parse mirrors the winding. Confirm against authored normals when present.
  let agreement=0;
  if (normals.length) for (const f of faces) for (const i of f.ids) agreement+=dot(f.area,supplied(i));
  const reverse = agreement <= 0;
  const adjacent = points.map(() => []);
  for (const f of faces) {
    if (reverse) { f.ids.reverse(); f.area=f.area.map(x => -x); }
    for (const i of f.ids) adjacent[wedges[i].point].push(f);
  }
  const mesh = {bones,materials,position:[],normal:[],uv:[],joints:[],weights:[],indices:[],submeshes:[]};
  const byMaterial=materials.map(() => []);
  faces.forEach((f,i) => { f.id=i; byMaterial[f.material].push(f); });
  const bound = [[Infinity,Infinity,Infinity],[-Infinity,-Infinity,-Infinity]];
  const weighted=new Set();
  let maxWeights=0;
  for (const [material,group] of byMaterial.entries()) {
    if (!group.length) continue;
    const start=mesh.indices.length, cache=new Map();
    for (const f of group) for (const i of f.ids) {
      const {point,uv}=wedges[i];
      const authored=supplied(i);
      const hasNormal=authored && Math.hypot(...authored)>1e-8;
      const key=i+':'+(hasNormal?'n':f.smoothing || 'flat'+f.id);
      if (!cache.has(key)) {
        const pos=points[point];
        const smooth=f.smoothing ? adjacent[point].filter(other => other.smoothing & f.smoothing) : [f];
        // Join across UV seams by point, split hard edges by face or smoothing group.
        const n=hasNormal ? authored : smooth.reduce((a,t) => a.map((x,k)=>x+t.area[k]),[0,0,0]);
        cache.set(key,mesh.position.length);
        mesh.position.push(pos); mesh.uv.push(uv); mesh.normal.push(unit(Math.hypot(...n)>0?n:[0,0,1]));
        pos.forEach((x,k)=>{bound[0][k]=Math.min(bound[0][k],x);bound[1][k]=Math.max(bound[1][k],x);});
        const list=influences[point];
        assert(list.length && Math.abs(list.reduce((s,a)=>s+a[1],0)-1)<1e-6,'Missing skin weight');
        if (bones.length) {
          list.forEach(([j])=>weighted.add(j));
          maxWeights=Math.max(maxWeights,list.length);
        }
        mesh.joints.push([0,1,2,3].map(k=>list[k]?.[0]??0));
        mesh.weights.push([0,1,2,3].map(k=>list[k]?.[1]??0));
      }
      mesh.indices.push(cache.get(key));
    }
    mesh.submeshes.push({material,start,count:mesh.indices.length-start});
  }
  mesh.stats={vertices:mesh.position.length,triangles:faces.length,submeshes:mesh.submeshes.length,
    bones:bones.length,weighted:weighted.size,maxWeights,bbox:bound,reverse,agreement};
  return mesh;
};
