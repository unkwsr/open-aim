import * as T from '/studio/vendor/three.module.js';
import {createRazeVfx} from './raze-vfx.mjs';
const ROOT='/local/raze-intercept/';
const decode=(b,C)=>{const a=Uint8Array.from(atob(b),v=>v.charCodeAt(0));return new C(a.buffer)};
const v0=new T.Vector3(),v1=new T.Vector3(),dir=new T.Vector3(),up=new T.Vector3(0,1,0);
import {razeHold} from './raze-intercept.mjs';
export function createRazeInterceptDisplay(){
 const group=new T.Group();group.name='raze-intercept-effects';let parent=null,ready=false,loading=false,failed=false,lastAttempt=-1;
 // Centre ring: a large filled dot, its edge is exactly the allowed angle.
 const ringMat=new T.MeshBasicMaterial({transparent:true,opacity:.85,depthTest:false,depthWrite:false,side:T.DoubleSide,toneMapped:false}),dotMat=ringMat.clone();
 const ring=new T.Group(),dot=new T.Mesh(new T.CircleGeometry(1,64),dotMat);ring.add(dot);ring.renderOrder=dot.renderOrder=20;ring.position.set(razeHold.x,razeHold.y,razeHold.z);ring.visible=false;group.add(ring);const eye=new T.Vector3();
 let data,materials,gun=null;const packs=[],packAt=[new T.Vector3(),new T.Vector3()],packLive=[false,false];let aliveNow=false;
 // The real rocket has no mesh (Projectile_Clay_X_Rocket: SkeletalMesh null): it is its trail and glow (raze-vfx.mjs).
 const vfx=createRazeVfx(),done=new Set(),rocketPos=new T.Vector3(),tip=new T.Vector3();let rocketBorn=null;
 async function load(){loading=true;try{
  const tex=async(name,color=true)=>{const r=await fetch(ROOT+name);if(!r.ok)throw Error(name+': '+r.status);const t=new T.Texture(await createImageBitmap(await r.blob(),{imageOrientation:'flipY'}));t.colorSpace=color?T.SRGBColorSpace:T.NoColorSpace;t.needsUpdate=true;t.anisotropy=8;return t;};
  const [mesh,rigData,launcher,satchel,display,normal]=await Promise.all([fetch(ROOT+'meshes.json').then(r=>r.json()),fetch(ROOT+'launcher.json').then(r=>{if(!r.ok)throw Error('launcher.json '+r.status);return r.json()}),tex('launcher-color.png'),tex('satchel-color.png'),tex('launcher-display.png'),tex('launcher-normal.png',false)]);
  data=mesh;materials={launcher:new T.MeshStandardMaterial({map:launcher,normalMap:normal,roughness:.6,metalness:.25}),satchel:new T.MeshStandardMaterial({map:satchel,roughness:.8}),display:new T.MeshBasicMaterial({map:display,side:T.DoubleSide})};
  gun=makeLauncher(rigData);gun.name='showstopper-native-mesh';group.add(gun);for(let i=0;i<2;i++){const p=make('satchel');p.visible=false;packs.push(p);group.add(p);}
  ready=true;
 }catch(e){failed=true;console.warn('Raze assets:',e)}}
 function make(name){const g=new T.Group();for(const p of data[name]){const geo=new T.BufferGeometry();geo.setAttribute('position',new T.BufferAttribute(decode(p.position,Float32Array),3));geo.setAttribute('normal',new T.BufferAttribute(decode(p.normal,Float32Array),3));geo.setAttribute('uv',new T.BufferAttribute(decode(p.uv,Float32Array),2));geo.setIndex(new T.BufferAttribute(decode(p.index,Uint16Array),1));const m=new T.Mesh(geo,materials[p.material==='Display'?'display':name]);m.castShadow=true;g.add(m);}return g;}
 // The launcher with its native third-person tracks (tools/raze-intercept/build-launcher.cjs): rigid parts on its own bones.
 let rig=null;
 function makeLauncher(d){const root=new T.Group(),nodes=d.bones.map(b=>{const o=new T.Group();o.position.set(b.r[0],b.r[1],b.r[2]);o.quaternion.set(b.r[3],b.r[4],b.r[5],b.r[6]);return o});d.bones.forEach((b,i)=>(b.parent<0?root:nodes[b.parent]).add(nodes[i]));
  for(const p of d.parts){const geo=new T.BufferGeometry();geo.setAttribute('position',new T.BufferAttribute(decode(p.position,Float32Array),3));geo.setAttribute('normal',new T.BufferAttribute(decode(p.normal,Float32Array),3));geo.setAttribute('uv',new T.BufferAttribute(decode(p.uv,Float32Array),2));geo.setIndex(new T.BufferAttribute(decode(p.index,Uint16Array),1));const m=new T.Mesh(geo,/Display/.test(p.material)?materials.display:materials.launcher);m.frustumCulled=false;nodes[p.bone].add(m);}
  rig={nodes,moving:d.moving,barrel:d.bones.findIndex(b=>b.name==='Barrel'),clips:Object.fromEntries(Object.entries(d.clips).map(([k,c])=>[k,{...c,data:decode(c.data,Float32Array)}]))};return root;}
 const q0=new T.Quaternion(),q1=new T.Quaternion(),bx=new T.Vector3(),by=new T.Vector3(),bz=new T.Vector3(),basis=new T.Matrix4();
 function poseLauncher(name,time){const c=rig.clips[name];if(!c)return;const n=rig.moving.length,x=Math.min(c.frames-1,Math.max(0,time/c.duration*c.frames)),a=Math.floor(x),b=Math.min(c.frames-1,a+1),u=x-a,D=c.data;
  for(let i=0;i<n;i++){const o=(a*n+i)*7,e=(b*n+i)*7,node=rig.nodes[rig.moving[i]];node.position.set(D[o]+(D[e]-D[o])*u,D[o+1]+(D[e+1]-D[o+1])*u,D[o+2]+(D[e+2]-D[o+2])*u);q0.set(D[o+3],D[o+4],D[o+5],D[o+6]);q1.set(D[e+3],D[e+4],D[e+5],D[e+6]);node.quaternion.copy(q0.slerp(q1,u));}}
 function reset(){if(group.visible){vfx.clear();done.clear();rocketBorn=null;}group.visible=false;if(gun)gun.visible=false;for(const p of packs)p.visible=false;lastAttempt=-1;}
 const once=key=>{if(done.has(key))return false;done.add(key);if(done.size>200)for(const k of [...done].slice(0,100))done.delete(k);return true;};
 return{
  update(state,scene,snap,prev,alpha,camera){
   if(!state||state.waiting||!scene){reset();return;}
   if(!ready){if(!loading&&!failed){load();vfx.preload();}return;}
   if(parent!==scene){parent?.remove(group);scene.add(group);parent=scene;group.add(vfx.group);}group.visible=true;
   const s=state,sec=snap.tick/128;
   if(lastAttempt!==s.attempt)lastAttempt=s.attempt;
   const actor=snap.actors.find(a=>a.id===s.actorId),prior=prev?.actors?.find(a=>a.id===s.actorId),k=Math.max(0,Math.min(1,alpha??1));
   const p0=prior?.position||actor?.position||s.pos,p1=actor?.position||s.pos;
   const hd=s.hold;const free=hd?.state==='free';ring.visible=!!hd&&!!actor?.alive&&!s.result&&!s.killTick&&!(free&&snap.tick-hd.freeAt>96);
   if(ring.visible){camera.getWorldPosition(eye);ring.lookAt(eye);ring.scale.setScalar(Math.tan(razeHold.deg*Math.PI/180)*eye.distanceTo(ring.position));const c=free?0x39ff88:0xff3b30;dotMat.color.setHex(c);}
   gun.visible=!!actor?.alive&&!s.result&&s.launcher!==false;
   if(gun.visible){
    const entry=globalThis.__aimRazeBotModel,mine=entry?.id===actor.id?entry.mesh:null,hand=mine?.skin?.bones?.[55]; // Zw: R_WeaponPoint
    // Not drawn while the body is hidden / culled (its bones are not posed then).
    if(!hand||!mine.root.visible)gun.visible=false;
    else{
     hand.updateWorldMatrix(true,false);const e=hand.matrixWorld.elements;
     // The guns' attach: barrel along the weapon point's Z, top along -Y (the skeleton is mirrored).
     bx.set(e[8],e[9],e[10]).normalize();by.set(-e[4],-e[5],-e[6]).normalize();bz.crossVectors(bx,by).normalize();by.crossVectors(bz,bx);basis.makeBasis(bx,by,bz);
     gun.position.setFromMatrixPosition(hand.matrixWorld);gun.quaternion.setFromRotationMatrix(basis);gun.scale.setScalar(1);
     if(s.gunAnim)poseLauncher(s.gunAnim[0],s.gunAnim[1]+(k-1)/128);
    }
   }
   for(let i=0;i<2;i++){const p=s.satchels[i],m=packs[i];m.visible=!!p&&!p.done;if(m.visible){const age=Math.min(1,(snap.tick-p.at)/Math.max(1,p.detonateAt-p.at));m.position.set(p.x,p.run?p.y:p.y-.5*age,p.z);m.rotation.set(.2,sec*2,.4);}}
   // --- effects, on the same clock the positions are drawn at ---
   const now=(snap.tick-1+k)/128,A=s.attempt;
   if(s.rocket){const r=s.rocket,old=prev?.razeIntercept?.rocket,q=old&&old.born===r.born?old.position:r.position;rocketPos.set(q.x+(r.position.x-q.x)*k,q.y+(r.position.y-q.y)*k,q.z+(r.position.z-q.z)*k);rocketBorn=r.born;}else rocketBorn=null;
   const model=globalThis.__aimRazeBotModel,mine2=model?.id===actor?.id&&actor?.alive?model.mesh:null;
   const limb=i=>()=>{if(globalThis.__aimRazeBotModel!==model||!alive())return null;const b=model.mesh.skin?.bones?.[i];if(!b)return null;if(!model.mesh.root.visible){const r=model.mesh.root.position;return{x:r.x,y:r.y+(i>80?.4:1.3),z:r.z};}b.updateWorldMatrix(true,false);v0.setFromMatrixPosition(b.matrixWorld);return{x:v0.x,y:v0.y,z:v0.z};};
   aliveNow=!!actor?.alive;const alive=()=>aliveNow;
   for(let i=0;i<2;i++){const p=s.satchels[i];if(!p){packLive[i]=false;continue;}
    if(!p.done&&s.packs?.[i]&&s.t>=s.packs[i].stickT+1.5&&once(A+'led'+i+'.'+p.at)){packAt[i].set(p.x,p.y,p.z);const at=packAt[i];vfx.led(()=>packLive[i]?at:null,now,true);}
    packLive[i]=!p.done;
    if(p.done&&p.boomTick!==undefined&&snap.tick-p.boomTick<40&&once(A+'boom'+i+'.'+p.boomTick)){const t0=p.boomTick/128,armed=s.packs?.[i]?s.packs[i].boomT-s.packs[i].stickT>=1.5:false;vfx.satchelBoom(p,t0,true,armed);if(mine2){const q=mine2.root.position;vfx.boost({x:q.x,y:q.y+.4,z:q.z},t0,true);for(const b of[89,87,5])vfx.boostTrail(limb(b),t0);}}}
   if(s.rocket&&once(A+'rocket'+s.rocket.born)){const born=s.rocket.born,d=s.rocket.direction;vfx.rocket(()=>rocketBorn===born?rocketPos:null,now,true);
    if(gun?.visible&&rig){const n=rig.nodes[rig.barrel];n.updateWorldMatrix(true,false);tip.setFromMatrixPosition(n.matrixWorld);}else tip.copy(rocketPos);vfx.cast({x:tip.x,y:tip.y,z:tip.z},d,now,true);}
   if(s.boom&&snap.tick-s.boom.tick<60&&once(A+'blast'+s.boom.tick))vfx.rocketBoom(s.boom.position,s.boom.tick/128,true);
   vfx.update(now,camera);
   const entry=globalThis.__aimRazeBotModel,bones=entry?.id===actor?.id?entry.mesh.skin?.bones:null,head=bones?.[8]; // Zw: Head
   if(head){head.updateWorldMatrix(true,false);v0.setFromMatrixPosition(head.matrixWorld);}
   globalThis.__aimRazeDisplayStats={ready,gun:gun.visible,packs:packs.filter(p=>p.visible).length,rocket:!!s.rocket,vfx:vfx.stats,attempt:s.attempt,t:s.t,phase:s.phase,result:s.result,killTick:s.killTick,fired:s.fired,player:{position:{...snap.player.position},yaw:snap.player.yaw,pitch:snap.player.pitch,recoilYaw:snap.player.recoilYaw||0,recoilPitch:snap.player.recoilPitch||0},head:head?{x:v0.x,y:v0.y,z:v0.z}:null,actorAlive:actor?.alive,nativeModel:!!bones};
  },
  preload(){if(!loading)load();vfx.preload();},stats:()=>({ready,failed}),dispose(){parent?.remove(group);},
 };
}
