// World visuals for Raze's own Blast Pack / Showstopper (raze-kit-v1). Satchel mesh + texture are the native ones; the rocket (no mesh in
// the game), its trail and the blasts come from raze-vfx.mjs (the game's particle systems).
import * as T from '/studio/vendor/three.module.js';
import {createRazeVfx} from './raze-vfx.mjs';
const ROOT='/local/raze-intercept/';
const decode=(b,C)=>new C(Uint8Array.from(atob(b),v=>v.charCodeAt(0)).buffer);
export function createRazeKitDisplay(){
 const group=new T.Group();group.name='raze-kit';let parent=null,pack=null,loading=false;
 const dir=new T.Vector3(),fwd=new T.Vector3(0,0,-1),up=new T.Vector3(0,1,0),n=new T.Vector3();
 const vfx=createRazeVfx(),done=new Set(),rocketPos=new T.Vector3(),packPos=new T.Vector3();let rocketId=null,ledId=null;group.add(vfx.group);
 const once=key=>{if(done.has(key))return false;done.add(key);if(done.size>200)for(const k of [...done].slice(0,100))done.delete(k);return true;};
 async function load(){loading=true;try{
  const [data,tex]=await Promise.all([fetch(ROOT+'meshes.json').then(r=>r.json()),fetch(ROOT+'satchel-color.png').then(async r=>{const t=new T.Texture(await createImageBitmap(await r.blob(),{imageOrientation:'flipY'}));t.colorSpace=T.SRGBColorSpace;t.needsUpdate=true;return t})]);
  const mat=new T.MeshStandardMaterial({map:tex,roughness:.8}),g=new T.Group();
  for(const p of data.satchel){const b=new T.BufferGeometry();b.setAttribute('position',new T.BufferAttribute(decode(p.position,Float32Array),3));b.setAttribute('normal',new T.BufferAttribute(decode(p.normal,Float32Array),3));b.setAttribute('uv',new T.BufferAttribute(decode(p.uv,Float32Array),2));b.setIndex(new T.BufferAttribute(decode(p.index,Uint16Array),1));g.add(new T.Mesh(b,mat))}
  g.visible=false;g.scale.setScalar(2);pack=g;group.add(g);// ProjectileSkel RelativeScale3D 2
 }catch(e){console.warn('Raze kit assets:',e)}}
 return{update(s,scene,snap,prev,alpha,camera){
  if(!s||!scene){if(group.visible){vfx.clear();done.clear();rocketId=ledId=null}group.visible=false;return}
  if(!loading){load();vfx.preload()}if(parent!==scene){parent?.remove(group);scene.add(group);parent=scene}group.visible=true;
  const k=Math.max(0,Math.min(1,alpha??1)),old=prev?.raze,mix=(a,b)=>a+(b-a)*k;
  if(pack){const c=s.satchel;pack.visible=!!c;if(c){const o=old?.satchel?.id===c.id?old.satchel:c;pack.position.set(mix(o.x,c.x),mix(o.y,c.y),mix(o.z,c.z));if(c.stuck){n.set(c.nx,c.ny,c.nz);pack.quaternion.setFromUnitVectors(up,n)}else pack.rotation.set(.2,(snap.tick+k)/128*9,.4)}}
  const now=(snap.tick-1+k)/128,r=s.rocket,c=s.satchel;
  if(r){const o=old?.rocket?.id===r.id?old.rocket:r;rocketPos.set(mix(o.position.x,r.position.x),mix(o.position.y,r.position.y),mix(o.position.z,r.position.z));rocketId=r.id;if(once('r'+r.id)){const id=r.id;vfx.rocket(()=>rocketId===id?rocketPos:null,now,false)}}else rocketId=null;
  ledId=c?.armed?c.id:null;if(c)packPos.set(c.x,c.y,c.z);if(c?.armed&&once('led'+c.id)){const id=c.id;vfx.led(()=>ledId===id?packPos:null,now,false)}
  for(const b of s.booms)if(snap.tick-b.tick<40&&snap.tick>=b.tick&&once('b'+b.tick))vfx.satchelBoom(b,b.tick/128,false,!!b.armed);
  const B=s.rocketBoom;if(B&&snap.tick-B.tick<60&&snap.tick>=B.tick&&once('x'+B.tick))vfx.rocketBoom(B,B.tick/128,false);
  vfx.update(now,camera);
 }};
}
