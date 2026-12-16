const fs=require('fs');const [glb,re]=process.argv.slice(2);const g=fs.readFileSync(glb);const L=g.readUInt32LE(12);const j=JSON.parse(g.subarray(20,20+L));
const r=new RegExp(re);const names=new Set(),bad=new Set();
for(const n of j.nodes){if(n.mesh==null)continue;const ms=j.meshes[n.mesh].primitives.map(p=>j.materials[p.material]?.name||'');if(ms.every(m=>r.test(m)))names.add(n.name);else if(ms.some(m=>r.test(m)))bad.add(n.name);}
for(const n of j.nodes)if(n.mesh!=null&&names.has(n.name)){const ms=j.meshes[n.mesh].primitives.map(p=>j.materials[p.material]?.name||'');if(!ms.every(m=>r.test(m)))bad.add(n.name)}
for(const b of bad)names.delete(b);console.log(JSON.stringify([...names]));console.error('hide',names.size,'skipped mixed/shared',bad.size);
