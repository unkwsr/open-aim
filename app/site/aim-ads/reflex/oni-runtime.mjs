import {createReflex} from './device-runtime.mjs';
let cache;
export function loadOniReflex(){return cache??=(async()=>{
 const base='/aim-viewmodel/',get=async f=>{const r=await fetch(base+f);if(!r.ok)throw Error('Oni sight '+f);return r;};
 const bitmap=async f=>createImageBitmap(await (await get(f)).blob(),{imageOrientation:'none',premultiplyAlpha:'none'});
 const [data,bin,color,normal,orm]=await Promise.all([get('oni-reflex.json').then(r=>r.json()),get('oni-reflex.mesh.bin').then(r=>r.arrayBuffer()),...['color','normal','orm'].map(n=>bitmap('oni-reflex-'+n+'.png'))]);
 return {data,bin,bitmap:color,normal,orm};
})().catch(e=>{console.warn('Oni sight unavailable',e);cache=null;return null;});}
export function createOniReflex(pack,environment,wrap){const device=createReflex(pack,environment,wrap);if(!device)return null;
 const materials=device.mesh.material,body=materials.find(m=>m.name!=='reddot:tritium'),Tex=body.map.constructor;
 const tex=(b)=>{const t=new Tex(b);t.flipY=false;t.anisotropy=16;t.needsUpdate=true;return t;};const normal=tex(pack.normal),orm=tex(pack.orm);
 body.map.anisotropy=16;Object.assign(body,{normalMap:normal,aoMap:orm,roughnessMap:orm,metalnessMap:orm,roughness:.8,metalness:.3});body.needsUpdate=true;device.mesh.name='gun:oni-reflex';
 const dispose=device.dispose;device.dispose=()=>{dispose();normal.dispose();orm.dispose();};return device;}
