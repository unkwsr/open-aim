import {getSettings,equippedSkin,legionPalette} from './settings.mjs';
// A skin's tracer replaces the look of the player's shots while that skin is equipped and its tracer is on.
const tourGold={enabled:true,color:'#ffd52a',brightness:2.5,width:.045,length:30,lifetime:.18};
const skinLooks=new Map(Object.entries(legionPalette).map(([id,[,color]])=>
 [id,{color,brightness:1.32,width:.047,length:14,lifetime:.105}]));
function claimsSkin(shot){
 return shot.source!=='enemy'&&skinLooks.has(equippedSkin(shot.weapon));
}
const lookFor=(s,style)=>s.mode==='original'&&skinLooks.has(style)?skinLooks.get(style):style==='tourGold'?tourGold:style==='player'||style==='enemy'?s[style]:s.skins[style]?.enabled?s.skins[style]:s.player;
// One fixed GPU batch and 96 reusable records, shared by incoming and outgoing trails.
export function createTracers(T,options={}){
 const LIMIT=96,positions=new Float32Array(LIMIT*12),colors=new Float32Array(LIMIT*16),uv=new Float32Array(LIMIT*8),indices=new Uint16Array(LIMIT*6),pool=Array.from({length:LIMIT},()=>({start:new T.Vector3(),end:new T.Vector3(),dir:new T.Vector3(),born:0,span:0,who:'player',style:'player',live:false}));
 for(let i=0;i<LIMIT;i++){const v=i*4;indices.set([v,v+1,v+2,v+2,v+1,v+3],i*6);uv.set([0,0,0,1,1,0,1,1],i*8);}
 const geometry=new T.BufferGeometry(),position=new T.BufferAttribute(positions,3).setUsage(T.DynamicDrawUsage),color=new T.BufferAttribute(colors,4).setUsage(T.DynamicDrawUsage);geometry.setAttribute('position',position);geometry.setAttribute('color4',color);geometry.setAttribute('uv',new T.BufferAttribute(uv,2));geometry.setIndex(new T.BufferAttribute(indices,1));geometry.setDrawRange(0,0);
 const styles=new Float32Array(LIMIT*4);
 const glow=new T.BufferAttribute(styles,1).setUsage(T.DynamicDrawUsage);
 geometry.setAttribute('legionGlow',glow);
 const material=new T.ShaderMaterial({vertexShader:'attribute float legionGlow; varying float vGlow; attribute vec4 color4; varying vec4 vColor; varying vec2 vUv; void main(){vGlow=legionGlow;vColor=color4;vUv=uv;gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.0);}',fragmentShader:'varying float vGlow; varying vec4 vColor; varying vec2 vUv; void main(){float edge=1.0-smoothstep(0.12,0.5,abs(vUv.y-0.5));float tip=smoothstep(0.0,0.12,vUv.x)*(1.0-smoothstep(0.88,1.0,vUv.x));if(vGlow>0.5){ float d=abs(2.0*vUv.y-1.0); float core=1.-smoothstep(.02,.26,d); float halo=exp(-4.*d*d); float head=smoothstep(.70,.96,vUv.x); float energy=tip*vColor.a*(.38+.62*vUv.x); vec3 light=vColor.rgb*(.77*core+.39*halo)+vec3(.23*head*core); gl_FragColor=vec4(light*energy,1.); return; } float a=vColor.a*edge*tip;gl_FragColor=vec4(vColor.rgb*a,a);}',transparent:true,depthTest:true,depthWrite:false,blending:2,side:2,toneMapped:false});
 const mesh=new T.Mesh(geometry,material),scene=new T.Scene();mesh.frustumCulled=false;scene.add(mesh);
 const eye=new T.Vector3(),start=new T.Vector3(),end=new T.Vector3(),side=new T.Vector3(),view=new T.Vector3(),up=new T.Vector3(),direction=new T.Vector3(),pending=[],counts=new Map(),rgb=new Map();let cursor=0,state=null,time=null,wasActive=false,disposed=false,drawn=0;
 function clear(){for(const item of pool)item.live=false;pending.length=0;counts.clear();geometry.setDrawRange(0,0);drawn=0;}
 function selected(shot,who,cfg){const key=who+':'+(shot.actorId??shot.weapon??''),n=counts.get(key)??0;if(!counts.has(key)&&counts.size>=256)counts.delete(counts.keys().next().value);counts.set(key,n+1);if(cfg.random){let seed=(shot.seed??n)|0;seed=Math.imul(seed^0x9e3779b9,0x85ebca6b);seed=Math.imul(seed^(seed>>>13),0xc2b2ae35);return ((seed^(seed>>>16))>>>0)/4294967296<cfg.chance;}return n%cfg.frequency===0;}
 function shoot(shot){
  if(disposed)return;
  if(getSettings().mode!=='custom'){
   if(!claimsSkin(shot))return;
   if(pending.length===LIMIT)pending.shift();
   pending.push({...shot,who:'player',style:equippedSkin(shot.weapon)});
   return;
  }
  const who=shot.source==='enemy'?'enemy':'player',cfg=getSettings()[who];if(!cfg.enabled||!selected(shot,who,cfg))return;if(pending.length===LIMIT)pending.shift();pending.push({...shot,who,style:who==='player'?(shot.weapon==='tourdeforce'?'tourGold':equippedSkin(shot.weapon)??'player'):who});}
 function spawn(shot,camera,now){const cfg=getSettings()[shot.who];if(getSettings().mode==='custom'&&!cfg.enabled)return;const muzzle=shot.who==='enemy'?shot.origin:options.muzzle?.(camera);if(!muzzle)return;start.copy(muzzle);if(shot.hitPoint)end.copy(shot.hitPoint);else end.copy(shot.origin).addScaledVector(direction.copy(shot.direction).normalize(),200);direction.subVectors(end,start);const span=direction.length();if(!Number.isFinite(span)||span<.001)return;direction.divideScalar(span);if(shot.who==='player'){view.copy(start).addScaledVector(direction,.1);if(options.rayBlocked?.(start,view))return;start.copy(view);}const item=pool[cursor];cursor=(cursor+1)%LIMIT;item.start.copy(start);item.end.copy(end);item.dir.copy(direction);item.span=item.start.distanceTo(item.end);item.born=now;item.who=shot.who;item.style=shot.style;item.live=true;}
 function render(renderer,camera){if(disposed||!state?.enabled||(!pending.length&&!drawn))return;const now=state.time;for(let i=0;i<pending.length;){const shot=pending[i];if(now+1e-9<shot.at+1/120){i++;continue;}spawn(shot,camera,now);pending.splice(i,1);}eye.setFromMatrixPosition(camera.matrixWorld);up.setFromMatrixColumn(camera.matrixWorld,1);let n=0;
  for(const item of pool){if(!item.live)continue;const s=getSettings(),cfg=lookFor(s,item.style),age=now-item.born;if((s.mode==='custom'&&!s[item.who].enabled)||age<0||age>=cfg.lifetime){item.live=false;continue;}const u=age/cfg.lifetime,head=Math.min(item.span,(200+cfg.length/cfg.lifetime)*age+Math.min(cfg.length,item.span)),tail=Math.max(0,head-cfg.length);start.copy(item.start).addScaledVector(item.dir,tail);end.copy(item.start).addScaledVector(item.dir,head);if(start.distanceToSquared(end)<1e-8)continue;view.subVectors(eye,start);side.crossVectors(item.dir,view);if(side.lengthSq()<1e-8)side.copy(up);side.normalize().multiplyScalar(cfg.width*.5);const j=n*12;positions[j]=start.x+side.x;positions[j+1]=start.y+side.y;positions[j+2]=start.z+side.z;positions[j+3]=start.x-side.x;positions[j+4]=start.y-side.y;positions[j+5]=start.z-side.z;positions[j+6]=end.x+side.x;positions[j+7]=end.y+side.y;positions[j+8]=end.z+side.z;positions[j+9]=end.x-side.x;positions[j+10]=end.y-side.y;positions[j+11]=end.z-side.z;
   let c=rgb.get(item.style);if(!c)rgb.set(item.style,c=[0,0,0,'']);if(c[3]!==cfg.color){const hex=parseInt(cfg.color.slice(1),16);c[0]=((hex>>16)&255)/255;c[1]=((hex>>8)&255)/255;c[2]=(hex&255)/255;c[3]=cfg.color;}styles.fill(skinLooks.has(item.style)&&(s.mode==='original'||s.skins[item.style]?.enabled)?1:0,n*4,n*4+4);const fade=(1-u)*(1-u);for(let v=0;v<4;v++){const j=n*16+v*4;colors[j]=c[0]*cfg.brightness;colors[j+1]=c[1]*cfg.brightness;colors[j+2]=c[2]*cfg.brightness;colors[j+3]=fade;}n++;
  }drawn=n;geometry.setDrawRange(0,n*6);if(!n)return;position.clearUpdateRanges();position.addUpdateRange(0,n*12);position.needsUpdate=true;color.clearUpdateRanges();color.addUpdateRange(0,n*16);color.needsUpdate=true;glow.needsUpdate=true;const auto=renderer.autoClear;renderer.autoClear=false;try{renderer.render(scene,camera);}finally{renderer.autoClear=auto;}
 }
 return{claimsSkin,get active(){return getSettings().mode==='custom';},shoot,frame(next){const active=this.active;if(active!==wasActive||time!==null&&next.time<time||!next.enabled)clear();wasActive=active;time=next.time;state=next;},render,clear,stats(){return{capacity:LIMIT,live:pool.filter(x=>x.live).length,pending:pending.length,drawn,geometryCount:1};},dispose(){disposed=true;clear();geometry.dispose();material.dispose();}};
}
