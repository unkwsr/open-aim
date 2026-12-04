import {loadReflex,createReflex} from './device-runtime.mjs';
import {MeshBasicMaterial} from '/studio/vendor/three.module.js';
import {championsMaterial} from '/aim-viewmodel/champions-materials.mjs';
let cache;
export async function loadChampionsReflex(mvp=false){const shared=await (cache??=(async()=>{
 const shared=await loadReflex('viewmodel');if(!shared)throw Error('Missing shared Champions sight');
 const base='/aim-viewmodel/',bitmap=async name=>{const r=await fetch(base+name);if(!r.ok)throw Error(name);return createImageBitmap(await r.blob(),{imageOrientation:'none',premultiplyAlpha:'none'});};
 const [data,color,normal,orm]=await Promise.all([fetch(base+'champions-2021-reflex.json').then(r=>r.json()),...['color','normal','orm'].map(n=>bitmap('champions-2021-reflex-'+n+'.png'))]);
 return {...shared,data,bitmap:color,normal,orm};
})().catch(e=>{cache=null;console.warn('Champions sight',e);return null;}));return shared?{...shared,mvp}:null;}
export function createChampionsReflex(pack,environment,wrap){
 const device=createReflex(pack,environment,wrap);if(!device)return null;
 const body=device.mesh.material.find(m=>m.name!=='reddot:tritium'),Texture=body.map.constructor;
 const make=b=>{const t=new Texture(b);t.flipY=false;t.anisotropy=16;t.needsUpdate=true;return t;};
 const normal=make(pack.normal),orm=make(pack.orm);body.map.anisotropy=16;
 Object.assign(body,{normalMap:normal,aoMap:orm,roughnessMap:orm,metalnessMap:orm,roughness:1,metalness:1,envMapIntensity:.45});body.needsUpdate=true;
 const aura=[];
 if(pack.mvp){const groups=device.mesh.geometry.groups.filter(g=>device.mesh.material[g.materialIndex]===body).map(g=>({...g}));
  for(const [width,opacity]of [[1,.65],[2.5,.10],[4.5,.025]]){const m=new MeshBasicMaterial();m.color.setRGB(1,.72250976*.88,.1717604*.65);championsMaterial(m,{championsOutline:{near:.09*width,far:.15*width,distance:80,opacity}});const index=device.mesh.material.push(m)-1;for(const g of groups)device.mesh.geometry.addGroup(g.start,g.count,index);aura.push(m);}
 }
 device.mesh.name='gun:champions-reflex';const dispose=device.dispose;
 device.dispose=()=>{dispose();normal.dispose();orm.dispose();aura.forEach(m=>m.dispose());};return device;
}
