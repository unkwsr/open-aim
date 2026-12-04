// Source maps and timing, reconstructed for the trainer's Three renderer.
export function createChampions2021(gun,spec){
 if(!spec)return null;
 const controls={time:{value:0},inspect:{value:0},mvp:{value:spec.mvp?1:0},beat:{value:0}};
 for(const material of Array.isArray(gun.material)?gun.material:[gun.material])if(material.userData.champions2021)Object.assign(material.userData.champions2021,controls);
 let blockedAt=-Infinity,lastTime=-Infinity;
 return {controls,allowsInspect:at=>at>blockedAt,update(frame,visible){
  const seconds=frame.seconds??0,shot=(frame.shots||[]).at(-1),shotAt=typeof shot==='number'?shot:shot?.at??-Infinity;
  if(seconds<lastTime)blockedAt=-Infinity;
  const equipping=frame.equipAt!=null&&seconds-frame.equipAt<1.65;
  if(!visible||frame.reloadSince!=null||frame.adsBlend>0||equipping)blockedAt=seconds;
  const event=(frame.melee||[]).at(-1),elapsed=event?.inspect?seconds-event.at:-1;
  const inspecting=visible&&elapsed>=0&&elapsed<spec.inspectDuration&&event.at>blockedAt&&event.at>shotAt;
  controls.time.value=seconds;controls.inspect.value=inspecting?Math.min(1,elapsed/.25,(spec.inspectDuration-elapsed)/.2):0;
  const envelope=spec.musicEnvelope,beat=inspecting?(envelope?.values[Math.floor(elapsed*(envelope.rate||60))%envelope.values.length]??0):0,dt=Number.isFinite(lastTime)?Math.max(0,Math.min(.1,seconds-lastTime)):0;
  controls.beat.value=inspecting?controls.beat.value+(beat-controls.beat.value)*(1-Math.exp(-dt*(beat>controls.beat.value?512:10))):0;
  lastTime=seconds;
 },dispose(){}};
}
