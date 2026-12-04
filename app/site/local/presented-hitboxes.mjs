// Shots resolve against the target transforms in the presented frame. Keep the
// simulation actor separate: health, shields and damage still belong to it.
const MAX_AGE_MS=250,MAX_FRAMES=64;
let owner=null,frames=[],pressAt=null;
const epoch=()=>performance.timeOrigin+performance.now();
export function markPresentedPress(at){pressAt=Number.isFinite(at)?at:epoch();}
export function consumePresentedPress(){pressAt=null;}
export function beginPresentedFrame(nextOwner,tick){
 if(owner!==nextOwner){owner=nextOwner;frames=[];}
 return {owner:nextOwner,tick,targets:new Map(),at:0};
}
export function addPresentedTarget(frame,actor,position,yaw,pose){
 frame.targets.set(actor.id,{actor,position:{x:position.x,y:position.y,z:position.z},yaw,pose:typeof pose==='function'?pose:pose?new Float32Array(pose):null});/* presented-lazy-v1: a function = shapes built on first read */
}
export function finishPresentedFrame(frame){
 if(frame.owner!==owner)return;frame.at=epoch();frames.push(frame);
 while(frames.length>MAX_FRAMES||frames.length>1&&frame.at-frames[0].at>MAX_AGE_MS)frames.shift();
}
export function clearPresentedFrames(which){if(which===owner){frames=[];owner=null;pressAt=null;}}
export function presentedTargetsForShot(liveActors,clone){
 const now=epoch(),at=pressAt!==null&&now-pressAt>=0&&now-pressAt<=MAX_AGE_MS?pressAt:now;
 let frame=null;for(let i=frames.length-1;i>=0;i--)if(frames[i].at<=at){frame=frames[i];break;}
 if(!frame||now-frame.at>MAX_AGE_MS)return liveActors.map(actor=>({actor,pose:clone(actor)}));
 const targets=liveActors.map(actor=>{
  const shown=frame.targets.get(actor.id);
  if(!shown||shown.actor.bornTick!==actor.bornTick||shown.actor.templateId!==actor.templateId)return {actor,pose:clone(actor)};
  const pose=clone(shown.actor);pose.position={...shown.position};pose.offset={x:0,y:0,z:0};pose.facingYaw=shown.yaw;
  // Already includes direction blend, crouch, pitch and the displayed stride time.
  const shownPose=typeof shown.pose==='function'?shown.pose():shown.pose;if(shownPose)pose.__aimPresentedHitboxPose=shownPose;
  return {actor,pose};
 });
 if(frame.camera)targets.__aimPresentedOrigin={...frame.camera};
 return targets;
}
// The page's native event timestamp is also forwarded through the worker bridge.
if(typeof document!=='undefined')document.addEventListener('mousedown',e=>{
 if(e.button!==0)return;
 const t=e.aimInputAt??(e.timeStamp>1e12?e.timeStamp:performance.timeOrigin+e.timeStamp);
 markPresentedPress(t);
},{capture:true});
