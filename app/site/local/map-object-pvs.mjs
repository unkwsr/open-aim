// object-pvs-v1 (25 Nov 2026, MAP-OPTIMIZATION-BRIEF): per-object PVS. The map cost report (previews/map-cost) found that
// maps are triangle-bound and only 5-12% of the triangles drawn per frame belong to objects with a visible pixel: the
// batch PVS hides whole 48 m batches, so a batch with one visible object draws all of its hidden ones too.
// aim-maps/<id>.pvsobj.json.gz (previews/map-cost/bake-objects.cjs) lists, per PVS cell, which single map objects (a part
// of a merged batch, one instance, or a one-mesh batch) can be seen from anywhere in that cell or its 26 neighbours.
// Map culling On then skips the others inside their batches (map-sections.mjs index ranges, map-instance-visibility.mjs).
// Render only: collision, bullets and bot visibility read the untouched source geometry. A cell without data (or no
// file) hides nothing. A/B switch: localStorage 'aim-object-pvs-v1' = 'off' (applies at the next map load).
const files=new Map();// map id -> Promise<data|null>
function load(id){
 if(!files.has(id))files.set(id,(async()=>{
  try{
   const response=await fetch('/aim-maps/'+id+'.pvsobj.json.gz');if(!response.ok)return null;
   const text=await new Response(response.body.pipeThrough(new DecompressionStream('gzip'))).text(),data=JSON.parse(text);
   if(!Array.isArray(data.objects)||!data.cells||!(data.cell>0)||!(data.layer>0))return null;
   // A repeated baked name could attach one bit to two objects: then do not use the file at all.
   const index=new Map();data.objects.forEach((name,i)=>index.set(name,i));if(index.size!==data.objects.length)return null;
   return {cell:data.cell,layer:data.layer,eyeOffset:data.eyeOffset??0,cells:data.cells,index,decoded:new Map(),bytes:Math.ceil(data.objects.length/8)};
  }catch{return null;}
 })());
 return files.get(id);
}
// The same walk as the bake: batches in order; a repeated name gets "~n" (n-th repeat).
/* map-memory-v1 */export function forgetObjectPvs(id){files.delete(id);}
export function mapObjectNames(map,partsOf=o=>o.userData.alMergedRanges){
 const used=new Map(),list=[];const name=n=>{n=String(n??'');const c=used.get(n)||0;used.set(n,c+1);return c?n+'~'+c:n;};
 for(const o of map.children){
  if(!o.isMesh)continue;const parts=partsOf(o),names=o.userData.alInstanceNames,out=[];
  if(o.isInstancedMesh)for(let k=0;k<o.count;k++)out.push(name(names?.[k]??o.name));
  else if(Array.isArray(parts)&&parts.length)for(const p of parts)out.push(name(p.name));
  else out.push(name(o.name));
  list.push([o,out]);
 }
 return list;
}
export function createObjectPvs(){
 let data=null,objects=new WeakMap(),token=0,key=null,bits=null;const result={hidden:0,changed:false};
 const api={generation:0,ready:false,cellFound:false,
  // partsOf: full part lists (section states keep them while culling rewrites userData.alMergedRanges)
  async setMap(map,partsOf){
   const id=/^map:([a-z0-9_-]+)$/.exec(map?.name??'')?.[1],mine=++token;
   data=null;objects=new WeakMap();key=null;bits=null;api.ready=false;api.cellFound=false;api.generation++;
   let off=false;try{off=globalThis.localStorage?.getItem('aim-object-pvs-v1')==='off';}catch{}
   if(!id||off)return;const loaded=await load(id);if(mine!==token||!loaded)return;
   let matched=0,total=0;
   for(const [o,names]of mapObjectNames(map,partsOf)){
    const idx=new Int32Array(names.length);
    for(let i=0;i<names.length;i++){const f=loaded.index.get(names[i]);idx[i]=f===undefined?-1:f;total++;if(f!==undefined)matched++;}
    objects.set(o,idx);
   }
   // A different batching/naming than the bake (few names match) would hide the wrong things: then stay off.
   if(!total||matched<total*.98)return;
   data=loaded;api.ready=true;api.generation++;
  },
  // Call once per frame with the camera position; true when the visible set changed.
  update(x,y,z){
   if(!data)return false;
   const k=Math.floor(x/data.cell)+','+Math.floor((y-data.eyeOffset)/data.layer)+','+Math.floor(z/data.cell);if(k===key)return false;
   key=k;let next=data.decoded.get(k);
   // A cell that does not decode to exactly one bit per object hides nothing (fail open).
   if(next===undefined){const b64=data.cells[k];next=null;if(b64){try{const s=atob(b64);if(s.length===data.bytes){next=new Uint8Array(data.bytes);for(let i=0;i<s.length;i++)next[i]=s.charCodeAt(i);}}catch{}}data.decoded.set(k,next);}
   if(next===bits)return false;bits=next;api.cellFound=!!bits;api.generation++;return true;
  },
  // Fill flags (1 = hidden by the PVS) for one batch. Returns {hidden, changed}. No data / no cell: none hidden.
  flags(object,out){
   const idx=objects.get(object),bad=!bits||!idx||idx.length!==out.length;let hidden=0,changed=false;
   for(let i=0;i<out.length;i++){const f=bad?-1:idx[i],h=f>=0&&!(bits[f>>3]&1<<(f&7))?1:0;if(out[i]!==h){out[i]=h;changed=true;}hidden+=h;}
   result.hidden=hidden;result.changed=changed;return result;
  },
  reset(){key=null;bits=null;api.cellFound=false;api.generation++;},
 };
 return api;
}
