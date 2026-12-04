import {createBotVisibility} from '../aim-ui/bot-visibility.mjs';
import {getMapSections,getMapSectionIndex,applyMapSections,restoreMapSection,mapSectionStateValid,releaseMapSections} from './map-sections.mjs';
import {createObjectPvs} from './map-object-pvs.mjs';
export function attachMapSectionVisibility(stage,{proof=createBotVisibility({queryBudget:4,retestFrames:30})}={}){
 const original={setMapVisual:stage.setMapVisual,render:stage.render,dispose:stage.dispose};
 // Opt in with F9: player comparison found smoother motion without this work.
 let currentMap=null,states=[],entries=[],generation=0,cursor=0,ready=false,enabled=false;
 // tiny-cull-v1 (24 Nov 2026): with Map culling On, single map objects smaller than TINY_PX on screen are skipped too.
 // Size depends on distance and zoom only (not on turning), so it is re-checked after 0.3 m of movement or a zoom change.
 // An object comes back at TINY_BACK_PX, so it does not flicker at the limit. Measured share of map triangles under 5 px: 1-5%.
 const TINY_PX=5,TINY_BACK_PX=6.5;let tiny=false,tinyEye=null,tinyScale=0,tinyStats={parts:0,triangles:0};
 function tinyClear(){for(const state of states)if(state.tinyCount){state.tinyParts.fill(0);state.tinyCount=0;state.tinyVersion++;}tinyStats={parts:0,triangles:0};tinyEye=null;}
 function tinyUpdate(camera){
  const e=camera.matrixWorld.elements,x=e[12],y=e[13],z=e[14],height=stage.renderer.getContext().drawingBufferHeight||1080;
  const scale=height*camera.projectionMatrix.elements[5]; // on-screen diameter in px = radius*scale/distance
  if(tinyEye&&(x-tinyEye[0])**2+(y-tinyEye[1])**2+(z-tinyEye[2])**2<.09&&Math.abs(scale-tinyScale)<=tinyScale*.02)return;
  tinyEye=[x,y,z];tinyScale=scale;let parts=0,triangles=0;
  for(const state of states){
   const w=state.partWorld,flags=state.tinyParts;if(!w)continue;let count=0,changed=false;
   for(let i=0;i<flags.length;i++){
    const b=i*4,r=w[b+3],d=Math.max(.1,Math.hypot(w[b]-x,w[b+1]-y,w[b+2]-z)-r),px=r*scale/d,hide=flags[i]?px<TINY_BACK_PX:px<TINY_PX;
    if(hide!==!!flags[i]){flags[i]=hide?1:0;changed=true;}
    if(hide){count++;triangles+=state.parts[i].count/3;}
   }
   state.tinyCount=count;parts+=count;if(changed)state.tinyVersion++;
  }
  tinyStats={parts,triangles};
 }
 // object-pvs-v1 (25 Nov 2026): with Map culling On, single objects that the per-object PVS says cannot be seen from the
 // camera's cell are skipped too (map-object-pvs.mjs). Shared with map-instance-visibility.mjs as stage.objectPvs.
 const objectPvs=createObjectPvs();let pvsGeneration=-1,pvsStats={parts:0,triangles:0};stage.objectPvs=objectPvs;
 function pvsUpdate(camera){
  const e=camera.matrixWorld.elements;objectPvs.update(e[12],e[13],e[14]);if(objectPvs.generation===pvsGeneration)return;
  pvsGeneration=objectPvs.generation;let parts=0,triangles=0;
  for(const state of states){const r=objectPvs.flags(state.object,state.pvsParts);if(r.changed)state.pvsVersion++;state.pvsCount=r.hidden;
   if(r.hidden){parts+=r.hidden;for(let i=0;i<state.parts.length;i++)if(state.pvsParts[i])triangles+=state.parts[i].count/3;}}
  pvsStats={parts,triangles};
 }
 let stats={hidden:0,sections:0,frustumHidden:0,occlusionHidden:0,indexUploadBytes:0};
 const view=stage.camera.projectionMatrix.clone(),planes=new Float64Array(24),planeLengths=new Float64Array(6);
 function inView(sphere){const {center:c,radius:r}=sphere;for(let i=0;i<24;i+=4)if(planes[i]*c.x+planes[i+1]*c.y+planes[i+2]*c.z+planes[i+3]<-(r+.02)*planeLengths[i>>2])return false;return true;}
 function restore(){for(const state of states)restoreMapSection(state);stats.hidden=0;}
 stage.setMapVisual=function(map){
  restore();if(currentMap&&map!==currentMap)releaseMapSections(currentMap,states);currentMap=map;
  const token=++generation;ready=false;original.setMapVisual.call(stage,map);
  states=getMapSections(map);entries=states.flatMap(state=>state.sections.map(section=>({...section,state})));
  for(const state of states)state.nextHidden=[];
  stats={hidden:0,sections:entries.length,frustumHidden:0,occlusionHidden:0,indexUploadBytes:0};tinyStats={parts:0,triangles:0};tinyEye=null;
  pvsGeneration=-1;pvsStats={parts:0,triangles:0};objectPvs.setMap(map,o=>getMapSectionIndex(o)?.parts??o.userData.alMergedRanges).catch(()=>{});
  proof.setMap(null);proof.setMap(map).then(()=>{if(token===generation)ready=proof.snapshot().ready}).catch(()=>{});
 };
 stage.render=function(){
  const capture=globalThis.__aimDetailedPerformance,measure=capture?.enabled,started=measure?performance.now():0;
  stats.hidden=0;stats.frustumHidden=0;stats.occlusionHidden=0;stats.indexUploadBytes=0;
  // A shadow refresh needs off-camera casters too. Native shadows are cached;
  // restore full topology for their refresh, then cull only normal camera draws.
  const shadows=stage.renderer.shadowMap,shadowRefresh=shadows.enabled&&(shadows.autoUpdate!==false||shadows.needsUpdate);
  if(!enabled||shadowRefresh)restore();
  else{
   stage.updateMapVisibility(stage.camera,false);proof.begin(stage.camera);
   const m=view.multiplyMatrices(stage.camera.projectionMatrix,stage.camera.matrixWorldInverse).elements;
   for(let axis=0;axis<3;axis++)for(let sign=-1;sign<=1;sign+=2){const at=(axis*2+(sign===1?1:0))*4;for(let column=0;column<4;column++)planes[at+column]=m[column*4+3]+sign*m[column*4+axis];planeLengths[at>>2]=Math.hypot(planes[at],planes[at+1],planes[at+2])}
   for(const state of states){state.frameValid=mapSectionStateValid(state);state.nextHidden.length=0;}
   for(let n=0;n<entries.length;n++){
    const entry=entries[(cursor+n)%entries.length],state=entry.state;
    if(!state.frameValid||!state.object.visible)continue;
    const {center,radius}=entry.sphere;
    const outside=!inView(entry.sphere),occluded=ready&&!outside&&proof.hidden(entry,center.x,center.y,center.z,radius);
    if(outside||occluded){state.nextHidden.push(entry.id);stats.hidden++;if(outside)stats.frustumHidden++;else stats.occlusionHidden++;}
   }
   cursor=(cursor+4)%Math.max(1,entries.length);
   if(tiny)tinyUpdate(stage.camera);
   pvsUpdate(stage.camera);
   for(const state of states){
    if(state.frameValid)stats.indexUploadBytes+=applyMapSections(state,state.nextHidden.sort((a,b)=>a-b));
    else restoreMapSection(state);
   }
  }
  if(measure)capture.measure('mapCullingCpuMs',performance.now()-started);
  return original.render.call(stage);
 };
 stage.mapSectionVisibility={get metrics(){return stats},get enabled(){return enabled},setEnabled(value){restore();enabled=!!value;pvsGeneration=-1;if(!enabled){for(const state of states){state.pvsParts?.fill(0);state.pvsCount=0;state.pvsVersion++;}pvsStats={parts:0,triangles:0};}},setTiny(value){value=!!value;if(value===tiny)return;tiny=value;restore();tinyClear();},snapshot:()=>({...proof.snapshot(),...stats,ready,enabled,tiny,tinyHidden:tinyStats.parts,tinyTriangles:tinyStats.triangles,objectPvs:{ready:objectPvs.ready,cellFound:objectPvs.cellFound,hiddenParts:pvsStats.parts,hiddenTriangles:pvsStats.triangles}})};
 stage.dispose=function(){restore();generation++;proof.setMap(null);if(currentMap)releaseMapSections(currentMap,states);states=[];entries=[];return original.dispose.call(stage)};
 return stage;
}
