// Double-satchel training choreography. Source force magnitudes and rocket curve/damage are in tuning.json.
// Routes (wall, exit, launch directions, fire time) are authored for the eight-wall yard by tools/raze-intercept/build-routes.mjs;
// not a full UE movement port. rules.razeIntercept.runs (tools/raze-intercept/build-runs.mjs) replace the routes: runs made with the
// playable Raze's own physics, so the launches, the ult cancel and the rocket's kick backwards are the kit's.
import {razeTuning as T} from './raze-intercept/tuning.mjs';
const clamp=(x,a,b)=>Math.max(a,Math.min(b,x));
const len=v=>Math.hypot(v.x,v.y,v.z);
const norm=v=>{const d=len(v)||1;return{x:v.x/d,y:v.y/d,z:v.z/d}};
const point=a=>({x:a.position.x+(a.offset?.x||0),y:a.position.y+(a.offset?.y||0),z:a.position.z+(a.offset?.z||0)});
export function rocketSpeed(age){
 const keys=T.rocketSpeed;
 if(age<=keys[0].Time)return keys[0].Value/100;
 for(let k=1;k<keys.length;k++)if(age<=keys[k].Time){const a=keys[k-1],b=keys[k],dt=b.Time-a.Time,u=(age-a.Time)/dt;
  if(a.InterpMode==='RCIM_Linear')return(a.Value+(b.Value-a.Value)*u)/100;
  return((2*u**3-3*u*u+1)*a.Value+(u**3-2*u*u+u)*dt*a.LeaveTangent+(-2*u**3+3*u*u)*b.Value+(u**3-u*u)*dt*b.ArriveTangent)/100;
 }return keys.at(-1).Value/100;
}
const BOOM1=1.05,BOOM2=1.55;
export const razeBooms=[BOOM1,BOOM2];
// KnockbackSelf: strength 1100 cm/s, horizontal multiplier .75, KnockUp 225 cm/s. A route gives each launch's heading and steepness;
// the second keeps the first's speed plus run-up, as the approved peek did.
export function razeBoost(route,number,v){
 const [heading,rise]=number===1?[route.heading1,route.rise1]:[route.heading2,route.rise2];
 const h=Math.min(19,(number===1?0:route.runUp+Math.hypot(v.x,v.z))+T.knockback*T.horizontal*Math.sqrt(1-rise*rise));
 return{x:Math.sin(heading)*h,y:Math.max(0,v.y)*.35+T.knockback*rise+T.knockUp,z:Math.cos(heading)*h};
}
// One flight step; after the peek she curves toward the player.
export function razeFly(route,t,pos,v,player,dt){
 if(t>BOOM2+route.turnDelay){
  const speed=Math.hypot(v.x,v.z),old=Math.atan2(v.x,v.z),want=Math.atan2(player.x-pos.x,player.z-pos.z),delta=Math.atan2(Math.sin(want-old),Math.cos(want-old)),angle=old+clamp(delta,-route.turn*dt,route.turn*dt);
  v.x=Math.sin(angle)*speed;v.z=Math.cos(angle)*speed;
 }
 v.y-=9.8*dt;pos.x+=v.x*dt;pos.y+=v.y*dt;pos.z+=v.z*dt;
 pos.x=clamp(pos.x,-13.6,13.6);pos.z=clamp(pos.z,-21,17);
}
// --- runs: rows of [x,y,z cm, yaw mrad, air] at 32 Hz for a left wall, mirrored for its right twin; events carry their time. ---
const ROW=5,HZ=32;
export function razeRunAt(run,mirror,t){
 const n=run.f.length/ROW,x=Math.min(n-1,Math.max(0,t*HZ)),i=Math.floor(x),j=Math.min(n-1,i+1),u=x-i,f=run.f,m=mirror?-1:1,a=i*ROW,b=j*ROW;
 const dy=Math.atan2(Math.sin((f[b+3]-f[a+3])/1e3),Math.cos((f[b+3]-f[a+3])/1e3));
 return{x:m*(f[a]+(f[b]-f[a])*u)/100,y:(f[a+1]+(f[b+1]-f[a+1])*u)/100,z:(f[a+2]+(f[b+2]-f[a+2])*u)/100,yaw:m*(f[a+3]/1e3+dy*u),air:f[a+4]};
}
// The player yaw convention (0 looks down -z) turned into the actors' facingYaw.
const facing=yaw=>yaw+Math.PI;
// Seconds the player sees her before the shot (run.see, from runs-check): fast under .55, mid under .95, slow above.
const shotSpeed=run=>{let d=run.see;if(d===undefined){let boom=0;for(const e of run.events)if(e.kind==='razeSatchelBoom')boom=e.t;d=run.fireAt-boom;}return d<.55?'fast':d<.95?'mid':'slow';};
export const razePlans=config=>config.runs.flatMap((run,i)=>[0,1].map(mirror=>({run:i,mirror,style:run.style,quality:run.quality,shot:shotSpeed(run),wall:(mirror?'R':'L')+run.wall[1]})));
// delay = how long she waits before starting, so the steps never fall on the same beat.
function startRun(s,run,mirror,delay){
 s.delay=delay;run={...run,fireAt:run.fireAt+delay,seconds:run.seconds+delay,events:run.events.map(e=>({...e,t:e.t+delay}))};
 const m=mirror?-1:1,at=e=>({x:m*e.position.x,y:e.position.y,z:e.position.z});
 s.packs=[];for(const e of run.events){const last=s.packs.at(-1);
  if(e.kind==='razeSatchelThrow')s.packs.push({throwT:e.t,from:at(e)});
  else if(e.kind==='razeSatchelStick'){last.stickT=e.t;last.to=at(e);}
  else if(e.kind==='razeSatchelBoom'){last.boomT=e.t;last.to=at(e);last.stickT??=e.t;}}
 s.launcherAt=run.events.filter(e=>/^raze(UltEquip|UltReequip|SatchelThrow)$/.test(e.kind)).map(e=>[e.t,e.kind==='razeSatchelThrow'?0:1]);
 s.equipT=run.events.find(e=>e.kind==='razeUltEquip').t;s.fireAt=run.fireAt;s.seconds=run.seconds;s.launchT=s.packs.map(p=>p.boomT)[0];s.lastBoomT=s.packs.at(-1).boomT;s.launcher=false;
}
function stepRun(s,run,actor,p,tick,dt,events){
 const t=s.t,here=razeRunAt(run,s.plan.mirror,t-s.delay),next=razeRunAt(run,s.plan.mirror,t-s.delay+1/HZ);
 s.velocity={x:(next.x-here.x)*HZ,y:(next.y-here.y)*HZ,z:(next.z-here.z)*HZ};s.pos={x:here.x,y:here.y,z:here.z};
 actor.position={...s.pos};actor.offset={x:0,y:0,z:0};actor.moving=true;
 for(const[i,k]of s.packs.entries()){
  let pack=s.satchels[i];
  if(!pack&&t>=k.throwT){pack=s.satchels[i]={...k.from,at:tick,detonateAt:s.start+Math.ceil(k.boomT/dt),done:false,run:1};cue(s,'throw',tick,pack);}
  if(pack&&!pack.done){
   const T=k.stickT-k.throwT,u=clamp((t-k.throwT)/T,0,1);pack.x=k.from.x+(k.to.x-k.from.x)*u;pack.z=k.from.z+(k.to.z-k.from.z)*u;pack.y=k.from.y+(k.to.y-k.from.y)*u+.5*17.5*T*T*u*(1-u);
   if(t>=k.boomT){pack.done=true;pack.boomTick=tick;Object.assign(pack,k.to);s.phase=i===0?'satchel-one':'satchel-two';cue(s,'satchel',tick,pack);events.push({tick,kind:'razeSatchel',number:i+1,position:{...k.to}});}
  }
 }
 if(!s.equipped&&t>=s.equipT){s.equipped=true;cue(s,'activate',tick,s.pos);}
 s.launcher=false;for(const[at,on]of s.launcherAt)if(t>=at)s.launcher=on===1;
 // Her own look until she is up, then onto the player, who may have moved.
 const want=Math.atan2(p.position.x-s.pos.x,p.position.z-s.pos.z),own=facing(here.yaw),w=clamp((t-s.lastBoomT)/Math.max(.1,s.fireAt-.1-s.lastBoomT),0,1);
 actor.facingYaw=own+Math.atan2(Math.sin(want-own),Math.cos(want-own))*w;actor.facingPitch=0;
 actor.behavior.airAnim={born:actor.bornTick,phase:here.air?(s.velocity.y>0?1:2):0,t:Math.max(0,t-s.launchT)};
 actor.razeMotion='raze-live';actor.razeTime=t;actor.razeAnim=bodyState(s,here,actor,p,t,dt);
}
// --- body animation, like the game's slots: LowerBody (run / jump blend spaces by movement against her facing), UpperBody (throw, equip,
// launcher), FullBody jump fire. Montage blend times from the files; the auto re-equip has no third-person montage (FXC_Clay_X_ReEquip).
const ease=(x,to,rate,dt)=>x+(to-x)*Math.min(1,rate*dt);
const THROW=.735,EQUIP=2,FIRE=1.3;
function bodyState(s,here,actor,p,t,dt){
 const a=s.anim??={air:here.air?1:0,airT:0,run:0,gait:0,f:0,r:0,was:true,old:0,mixed:1,N:1,E:0,S:0,W:0};
 const air=here.air===1||here.air>.5;if(air&&!a.was&&a.air>.02){a.old=a.airT;a.mixed=0}else if(a.mixed<1){a.mixed=Math.min(1,a.mixed+dt/.14);a.old+=dt}if(air&&!a.was)a.airT=0;a.was=air;a.airT+=dt;a.air=ease(a.air,air?1:0,12,dt);
 const c=Math.cos(actor.facingYaw),n=Math.sin(actor.facingYaw),fwd=s.velocity.x*n+s.velocity.z*c,right=s.velocity.x*-c+s.velocity.z*n,speed=Math.hypot(fwd,right);
 a.f=ease(a.f,fwd,14,dt);a.r=ease(a.r,right,14,dt);a.run=ease(a.run,air?a.run:Math.min(1,speed/2),12,dt);a.gait+=dt*Math.min(1.6,Math.max(.3,speed/5.85));
 const dir=(f,r,max)=>{let N=Math.max(0,f)/max,S=Math.max(0,-f)/max,E=Math.max(0,r)/max,W=Math.max(0,-r)/max;const sum=N+S+E+W;if(sum>1){N/=sum;S/=sum;E/=sum;W/=sum}return{N,S,E,W,left:Math.max(0,1-N-S-E-W)}};
 const l=[],ground=1-a.air;
 if(ground>.002){const h=Math.hypot(a.f,a.r);if(h>.4){const d=dir(a.f,a.r,h),sum=d.N+d.S+d.E+d.W;for(const k of'NESW')a[k]=ease(a[k],d[k]/sum,10,dt);}l.push(['l.idle',t,ground*(1-a.run)]);for(const k of'NESW')l.push(['l.run'+k,a.gait,ground*a.run*a[k]]);}
 if(a.air>.002){const d=dir(a.f,a.r,7.2);for(const[jt,w]of a.mixed<1?[[a.old+.05,1-a.mixed],[a.airT+.05,a.mixed]]:[[a.airT+.05,1]]){l.push(['l.jump',jt,a.air*w*d.left]);for(const k of'NESW')if(d[k]>0)l.push(['l.jump'+k,jt,a.air*w*d[k]]);}}
 // Upper body: the last thing she did, blended in over the one before.
 let from=['u.rest',0],to=['u.rest',0],at=0,blend=.15;
 const act=[];for(const k of s.packs)act.push([k.throwT,'throw']);act.push([s.equipT,'equip']);for(const[x,on]of s.launcherAt)if(on&&Math.abs(x-s.equipT)>.01)act.push([x,'back']);act.sort((x,y)=>x[0]-y[0]);
 const clip=(x,kind)=>{const u=t-x;if(kind==='throw')return['u.throw',u];if(kind==='equip')return u<EQUIP?['u.equip',u]:['u.idle',u-EQUIP];return['u.idle',u]};
 let out=0,when=-9;for(const[x,kind]of act){if(t<x)break;from=to;to=clip(x,kind);at=x;blend=kind==='throw'?.06:kind==='equip'?.1:.22;if(kind!=='throw'){if(!out)when=x;out=1}else{out=0;when=x}
  if(kind==='throw'&&t-x>THROW-.2&&!act.some(q=>q[1]==='back'&&q[0]>x&&q[0]<x+1)){/* hands back to rest, unless the launcher returns */from=to;to=['u.rest',0];at=x+THROW-.2;blend=.2}}
 const fired=t>=s.fireAt,ft=t-s.fireAt;
 if(fired&&!air&&ft<FIRE&&!s.jumpFire){from=to;to=['u.fire',ft];at=s.fireAt;blend=.02}
 if(fired&&s.jumpFire===undefined)s.jumpFire=air;
 if(fired&&ft>.7&&!(s.jumpFire&&ft<FIRE)){from=to;to=['u.rest',0];at=s.fireAt+(s.jumpFire?FIRE:.7);blend=.2;out=0}
 const w=Math.min(1,Math.max(0,(t-at)/blend));
 const f=fired&&s.jumpFire&&ft<FIRE?[ft,Math.min(1,ft/.05)*Math.min(1,(FIRE-ft)/.1)]:null;
 // Aim pitch with the launcher out: her shoulder to the player's floor.
 const pitch=out?Math.atan2(p.position.y+.12-(s.pos.y+1.5),Math.hypot(p.position.x-s.pos.x,p.position.z-s.pos.z))*Math.min(1,(t-when)/.3)*clamp((t-s.launchT+.1)/.2,0,1):0;
 // Launcher model: folds out with the equip, idle, native fire.
 s.gunAnim=fired&&ft<FIRE?['fire',ft]:t-s.equipT<EQUIP?['equip',Math.max(0,t-s.equipT)]:['idle',0];if(fired&&ft>.7)s.launcher=false;
 return{l,u:[from,to,w],f,p:pitch};
}
function fireRocket(s,p,tick,events){
 s.fired=true;s.phase='rocket';s.fireTick=tick;
 const toward=norm({x:p.position.x-s.pos.x,y:0,z:p.position.z-s.pos.z});
 const from={x:s.pos.x+toward.x*.75,y:s.pos.y+1.3,z:s.pos.z+toward.z*.75};
 // Aim at the player's floor on firing. A fired rocket never homes or disappears when Raze dies.
 const target={x:p.position.x,y:p.position.y+.12,z:p.position.z};
 s.rocket={position:from,direction:norm({x:target.x-from.x,y:target.y-from.y,z:target.z-from.z}),age:0,born:tick};
 cue(s,'fire',tick,from);events.push({tick,kind:'razeRocketFired',position:from});
}
function cue(s,kind,tick,pos){s.cues.push({kind,tick,pos:{...pos}});if(s.cues.length>12)s.cues.shift();}
function finish(s,kind,tick,dt,events){if(s.result)return;s.result=kind;s.resultTick=tick;s.resultAt=(tick-s.start)*dt;events.push({tick,kind:'razeInterceptResult',result:kind,attempt:s.attempt});}
// --- centre hold: she only starts while the crosshair is on the middle of the yard; leaving it before the dot turns green sends her to
// another wall (not counted), so hearing her is no reason to pre-aim a wall.
export const razeHold={x:0,y:3,z:-23.2,deg:1.5,ready:.2,grace:.15,beforeBoom:.3,beforeSeen:.5};
const offCentre=p=>{const dx=razeHold.x-p.position.x,dz=razeHold.z-p.position.z,yaw=Math.atan2(-dx,-dz)-p.yaw,pitch=Math.atan2(razeHold.y-(p.position.y+1.75),Math.hypot(dx,dz))-p.pitch;return Math.hypot(Math.atan2(Math.sin(yaw),Math.cos(yaw)),pitch)*180/Math.PI};
export function razeBefore({config,player:p,actors,tick,dt,events,spawn}){
 let s=p.razeIntercept;
 const actor=actors.find(a=>a.alive&&a.templateId===config.templateId);
 if(actor&&(!s||s.actorId!==actor.id||s.born!==actor.bornTick||s.redo)){
  const redo=!!s&&s.actorId===actor.id&&s.born===actor.bornTick,attempt=(s?.attempt||0)+(redo?0:1),totals=s?.totals||{wins:0,tries:0,streak:0,best:0};
  // A wall she has not used in the last three attempts, then one of that wall's exits, then one of its flights.
  const recent=(s?.recent||[]).slice(-3),plans=config.runs?.length?razePlans(config):config.routes.map(r=>({...r,style:r.exit})),walls=[...new Set(plans.map(r=>r.wall))].filter(w=>!recent.includes(w));
  const pick=a=>a[Math.floor(actor.rng.next()*a.length)],wall=pick(walls),choices=plans.filter(r=>r.wall===wall);
  // Runs: never one of the last 24, then a fast / mid / slow shot 46 / 38 / 16 %, then perfect / good / sloppy 45 / 30 / 25 %, then a style, then a run. Nothing to memorize.
  const used=(s?.used||[]).slice(-24),fresh=choices.filter(r=>r.run===undefined||!used.includes(r.run)),open=fresh.length?fresh:choices;
  const when=actor.rng.next(),want=when<.46?'fast':when<.84?'mid':'slow',pool=open.some(r=>r.shot===want)?open.filter(r=>r.shot===want):open;
  const roll=actor.rng.next(),wish=roll<.45?'perfect':roll<.75?'good':'sloppy',tier=pool.some(r=>r.quality===wish)?pool.filter(r=>r.quality===wish):pool;
  const style=pick([...new Set(tier.map(r=>r.style))]),plan=pick(tier.filter(r=>r.style===style)),run=plan.run===undefined?null:config.runs[plan.run];
  s=p.razeIntercept={attempt,totals,actorId:actor.id,born:actor.bornTick,start:tick,hold:plan.run===undefined?null:{state:redo?'left':'wait',inside:0,outside:0,at:tick},wall,recent:[...recent,wall],used:[...used,...plan.run===undefined?[]:[plan.run]],plan,route:plan.style,result:null,resultTick:null,cues:[],satchels:[],rocket:null,boom:null,killedAir:false,killTick:null,dismissed:false,phase:'equip',fireAt:plan.fireAt};
  // Each run stands still for its first .35 s: .25 s of that is skipped.
  if(run)startRun(s,run,plan.mirror,actor.rng.next()*.9-.25);
  const at=run?razeRunAt(run,plan.mirror,0):plan.start;actor.position={x:at.x,y:0,z:at.z};actor.offset={x:0,y:0,z:0};actor.facingYaw=Math.PI;actor.facingPitch=0;actor.razeGround=0;
  s.pos={...actor.position};s.velocity={x:0,y:0,z:0};
  // Only the first attempt uses the spawn: after a try the player stays where they are, looking where they look.
  if(attempt===1&&!redo){p.position={...spawn.position};p.yaw=spawn.yaw||0;p.pitch=0;p.velocity={x:0,y:0,z:0};p.verticalVelocity=0;p.airSpeedCap=0;p.grounded=false;}
  if(!redo)p.health=100;
  if(!redo){p.reOrbs=[];p.reCharges=2;for(const k of ['reDismissAt','reDismissUntil','reRecoveryUntil','reHeal','reHealLostAt','reOverhealUntil','slowTick','slowModule','tagId'])delete p[k];p.reOverheal=0;}
  if(!run)cue(s,'activate',tick,s.pos);if(!redo)events.push({tick,kind:'razeInterceptStart',attempt});
 }
 if(!s)return;
 const h=s.hold;
 if(h&&actor&&!s.result&&h.state!=='free'){
  const on=offCentre(p)<=razeHold.deg;h.inside=on?h.inside+dt:0;h.outside=on?0:h.outside+dt;h.on=on;
  if(h.state==='wait'||h.state==='left'){s.start=tick;if(h.inside>=razeHold.ready)h.state='hold';}
  else if((tick-s.start)*dt>=Math.max(s.launchT-razeHold.beforeBoom,s.fireAt-(config.runs[s.plan.run].see??.5)-razeHold.beforeSeen)){h.state='free';h.freeAt=tick;}
  else if(h.outside>razeHold.grace)s.redo=true;
 }
 s.t=(tick-s.start)*dt;
 if(actor&&!s.result){
  const t=s.t;
  if(s.plan.run!==undefined){
   stepRun(s,config.runs[s.plan.run],actor,p,tick,dt,events);
   if(t>=s.fireAt&&!s.fired)fireRocket(s,p,tick,events);
   if(s.fired&&s.pos.y<=.05&&t>s.fireAt+.1){s.landed=true;s.phase='landed';}
   if(t>=s.seconds&&!s.rocket)finish(s,'missed',tick,dt,events);
   return;
  }
  // Throw each pack slightly behind/below Raze, then detonate on the next beat.
  for(const [i,throwAt,detonateAt] of [[0,BOOM1-.2,BOOM1],[1,BOOM2-.2,BOOM2]]){
   if(t>=throwAt&&!s.satchels[i]){const heading=i?s.plan.heading2:s.plan.heading1;s.satchels[i]={x:s.pos.x-Math.sin(heading)*.6,y:Math.max(.5,s.pos.y-.7),z:s.pos.z-Math.cos(heading)*.6,at:tick,detonateAt:s.born+Math.ceil(detonateAt/dt),done:false};cue(s,'throw',tick,s.satchels[i]);}
   const pack=s.satchels[i];
   if(pack&&!pack.done&&t>=detonateAt){
    pack.done=true;pack.boomTick=tick;
    s.velocity=razeBoost(s.plan,i+1,s.velocity);
    s.phase=i===0?'satchel-one':'satchel-two';cue(s,'satchel',tick,pack);events.push({tick,kind:'razeSatchel',number:i+1,position:{...pack}});
   }
  }
  if(t>=BOOM1){
   razeFly(s.plan,t,s.pos,s.velocity,p.position,dt);
   actor.position={...s.pos};actor.offset={x:0,y:0,z:0};actor.moving=true;
  }
  actor.facingYaw=Math.atan2(p.position.x-s.pos.x,p.position.z-s.pos.z);actor.facingPitch=0;
  actor.behavior.airAnim={born:actor.bornTick,phase:t<BOOM1?0:s.velocity.y>0?1:2,t:Math.max(0,t-BOOM1)};
  actor.razeMotion=t<BOOM1?'raze-equip':t<s.fireAt?'raze-air':'raze-fire';
  actor.razeTime=t<BOOM1?t:t<s.fireAt?t-BOOM1:t-s.fireAt;
  if(t>=s.fireAt&&!s.fired){
   fireRocket(s,p,tick,events);
  }
  if(s.pos.y<=.05&&t>1.7){actor.position.y=0;s.pos.y=0;s.landed=true;s.phase='landed';}
  if((s.landed&&t>4.2)||t>=5){finish(s,'missed',tick,dt,events);}
 }
}
export function razeAfter({player:p,actors,tick,dt,events,ray,damage}){
 const s=p.razeIntercept;if(!s)return;
 const a=actors.find(a=>a.id===s.actorId);
 const kill=events.find(e=>e.kind==='kill'&&e.actorId===s.actorId);
 if(kill&&!s.killTick){s.killTick=tick;s.killedAir=!!a&&point(a).y>.6&&s.t>=(s.launchT??BOOM1)&&!s.landed;s.phase=s.fired?'dismiss':'early-kill';/* counter-raze-ult-v1 (30 Nov 2026): killing her in the air before her rocket is the goal of the mode -> win */if(!s.fired){if(s.killedAir)s.winAir=true;finish(s,s.killedAir?'win':'early-kill',tick,dt,events);}}
 if(events.some(e=>e.kind==='dismissStart')&&s.killTick&&s.rocket)s.dismissed=true;
 const r=s.rocket;
 if(r){
  const d=rocketSpeed(r.age+dt*.5)*dt,old=r.position,dir=r.direction;
  let hit=ray(old,dir,d);
  // Direct player capsule approximation (rocket collision only); Dismiss makes it pass through you.
  if(!(p.reDismissUntil>tick)){
   const c={x:p.position.x,y:p.position.y+.9,z:p.position.z};const v={x:c.x-old.x,y:c.y-old.y,z:c.z-old.z};
   const along=v.x*dir.x+v.y*dir.y+v.z*dir.z;
   const closest=clamp(along,0,d),dist=Math.hypot(old.x+dir.x*closest-c.x,old.y+dir.y*closest-c.y,old.z+dir.z*closest-c.z);
   if(dist<.4&&(!hit||closest<hit.t))hit={t:closest};
  }
  r.position={x:old.x+dir.x*(hit?.t??d),y:old.y+dir.y*(hit?.t??d),z:old.z+dir.z*(hit?.t??d)};r.age+=dt;
  if(hit||r.age>=T.life){
   const boom=r.position,center={x:p.position.x,y:p.position.y+.9,z:p.position.z};
   const distance=Math.hypot(boom.x-center.x,boom.y-center.y,boom.z-center.z);
   const delta={x:center.x-boom.x,y:center.y-boom.y,z:center.z-boom.z},length=len(delta);
   const wall=length>.1?ray({x:boom.x+delta.x/length*.08,y:boom.y+delta.y/length*.08,z:boom.z+delta.z/length*.08},norm(delta),Math.max(0,length-.15)):null;
   const inBlast=distance<=T.radius&&!wall;
   const raw=inBlast?T.maxDamage+(T.minDamage-T.maxDamage)*clamp((distance-T.inner)/(T.radius-T.inner),0,1):0;
   const protectedNow=p.reDismissUntil>tick;
   const dealt=damage(protectedNow?0:raw);
   s.boom={position:{...boom},tick,damage:dealt,blocked:protectedNow&&raw>0,radius:T.radius};s.rocket=null;
   cue(s,'explode',tick,boom);events.push({tick,kind:'razeRocketExplosion',damage:dealt,blocked:protectedNow&&raw>0,position:boom});
   // Win (after her shot) = Raze killed, Dismiss used against that rocket, and it did no damage. An air kill before the shot wins above.
   if(!s.result)finish(s,p.health<=0?'hit':s.killTick&&s.dismissed&&dealt===0?'win':s.killTick?'no-dismiss':'missed',tick,dt,events);
  }
 }
 if(s.result&&!s.counted){s.counted=true;s.totals.tries++;if(s.result==='win'){s.totals.wins++;s.totals.streak++;s.totals.best=Math.max(s.totals.best,s.totals.streak);}else s.totals.streak=0;}
 if(s.result&&a?.alive){a.alive=false;a.visible=false;a.expiredTick=tick;delete a.leaveAt;}
}
export function razeSnapshot(p){const s=p.razeIntercept;if(!s)return {waiting:true};return structuredClone(s);}
