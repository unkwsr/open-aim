// Local Legion finisher. The first strong transient after the buildup lands at 2.58 s.
import {AdditiveBlending, BufferGeometry, DoubleSide, Float32BufferAttribute, Group,
  Mesh, MeshBasicMaterial, MeshStandardMaterial, RingGeometry, Scene, PointLight,
  AmbientLight, OctahedronGeometry, InstancedMesh, Object3D, Color} from '/studio/vendor/three.module.js';
import {vertices, faces} from './legion-blade.mjs';

const colors = {'legion-vandal':0xffbc52,'legion-vandal-v1':0xffefd0,
  'legion-vandal-v2':0x70caff,'legion-vandal-v3':0xd0a0ff};
const clamp = x => Math.min(1,Math.max(x,0));
const impact = 2.58, duration = 5.5;
let active;
function create(skin, actor, player, now) {
  const scene = new Scene(), root = new Group(), tint = new Color(colors[skin]);
  const pos = actor.position, offset = actor.offset ?? {};
  root.position.set(pos.x+(offset.x??0),pos.y+.04,pos.z+(offset.z??0));
  root.rotation.y = Math.atan2(player.x-root.position.x,player.z-root.position.z);
  const distance = Math.hypot(player.x-root.position.x,player.z-root.position.z);
  root.scale.setScalar(Math.min(2.6,Math.max(.68,distance*.084)));
  scene.add(root,new AmbientLight(0xffffff,1.2));
  const lamp = new PointLight(tint,20);
  lamp.position.set(1,2,2);
  root.add(lamp);
  const shape = new BufferGeometry();
  shape.setAttribute('position',new Float32BufferAttribute(vertices.map(n=>n*.0001),3));
  shape.setIndex(faces);
  shape.computeVertexNormals();
  const blade = new Mesh(shape,new MeshStandardMaterial({color:tint,metalness:.4,roughness:.28,
    side:DoubleSide,emissive:tint,transparent:true,depthWrite:false}));
  blade.scale.setScalar(4.6);
  root.add(blade);
  const glow = () => new MeshBasicMaterial({color:tint,transparent:true,depthWrite:false,
    blending:AdditiveBlending,side:DoubleSide});
  const rings = [0,1,2].map(i=>{
    const ring=new Mesh(new RingGeometry(i===1 ? .93 : .98,1,96),glow());
    ring.rotation.x=-Math.PI/2;
    root.add(ring);
    return ring;
  });
  const halo=new Mesh(new RingGeometry(.975,1,96),glow());
  root.add(halo);
  const sparks=new InstancedMesh(new OctahedronGeometry(1),glow(),96), tmp=new Object3D();
  sparks.frustumCulled=false;
  root.add(sparks);
  function update(t){
    const dt=t-impact, rise=clamp(t/.55), fade=clamp((duration-t)/1.15);
    const flash=Math.exp(-Math.abs(dt)*6), drop=clamp(1+dt/.44);
    blade.position.y=2.8+.22*rise-1.92*drop**3+.12*Math.sin(4*t)*(1-drop);
    blade.rotation.y=4.5*(1-clamp(t/2))**2+.14*Math.sin(3*t);
    blade.material.opacity=rise*fade;
    blade.material.emissiveIntensity=.22+1.9*flash;
    lamp.intensity=(22+100*flash)*root.scale.x**2;
    halo.position.y=1.72;
    halo.scale.setScalar(.15+clamp(t/2.25)*.97+.4*flash);
    halo.material.opacity=rise*fade*(.5+.4*flash);
    rings.forEach((r,i)=>{
      const life=clamp((dt-.16*i)/1.45);
      r.scale.setScalar(.35+2.1*(1-(1-life)**3));
      r.material.opacity=Math.sin(life*Math.PI)*fade;
      r.position.y=.02+i*.045;
    });
    sparks.material.opacity=rise*fade;
    for(let i=0;i<sparks.count;i++){
      const angle=i*2.39996+t*.64, u=(i*.618034+t*.57)%1;
      const flight=clamp(dt/(1.3+i%8*.19));
      const radius=dt<0 ? .35+.65*(1-u):.13+(1.1+i%9*.17)*flight;
      const y=dt<0?u*3.2:Math.max(.02,.15+flight*(1-flight)*(5+i%7));
      tmp.position.set(Math.cos(angle)*radius,y,Math.sin(angle)*radius);
      tmp.rotation.set(0,-angle,dt<0?0:-flight*2);
      const size=.019*(dt<0?Math.sin(u*Math.PI):1-flight);
      tmp.scale.set(size,size*(3+4*flash),size);
      tmp.updateMatrix();
      sparks.setMatrixAt(i,tmp.matrix);
    }
    sparks.instanceMatrix.needsUpdate=true;
  }
  return {scene,now,update,dispose(){
    scene.traverse(obj=>{if(obj.isMesh){obj.geometry.dispose();obj.material.dispose();}});
    sparks.dispose();
  }};
}

export function startLegion(de,hit,snap,weapon,audio){
  if(weapon!=='vandal')return 0;
  const skin=window.__aimVandalSkin||localStorage.getItem('es-vandal-skin');
  if(!Object.hasOwn(colors,skin)||!de.targetsExhausted?.())return 0;
  const actors=snap.actors, actor=Array.isArray(actors)?actors.find(x=>x.id===hit.hitActorId):actors?.get?.(hit.hitActorId);
  if(!actor?.position||!snap.player?.position)return 0;
  const now=performance.now();
  if(active&&now-active.now<duration*1000)return 0;
  active?.dispose();
  active=create(skin,actor,snap.player.position,now);
  window.__aimLocalAudio?.playLegionFinisher?.(audio);
  return now+duration*1000;
}

export function renderLegion(renderer,camera){
  if(!active)return;
  const t=(performance.now()-active.now)/1000;
  if(t>=duration){active.dispose();active=null;return;}
  const clear=renderer.autoClear;
  try{
    active.update(t);
    renderer.autoClear=false;
    renderer.render(active.scene,camera);
  }finally{renderer.autoClear=clear;}
}
