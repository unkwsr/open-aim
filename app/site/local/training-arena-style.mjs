// Approved arena appearance, scoped to the two Aim Rush maps and Fast Reflex.
import * as T from '/studio/vendor/three.module.js';
import {arenaConfigs} from './training-arena-config.mjs';
import {flattenMapMaterial} from './map-style.mjs';
const styled=new WeakSet();
function occlusion(material,config,id){const count=config.footprints.length;material.onBeforeCompile=s=>{s.uniforms.arenaBoxes={value:config.footprints.map(f=>new T.Vector4(...f.shape))};s.uniforms.arenaAxes={value:config.footprints.map(f=>new T.Vector2(...f.axis))};s.vertexShader='varying vec3 arenaWorld;\n'+s.vertexShader.replace('#include <worldpos_vertex>','#include <worldpos_vertex>\narenaWorld=(modelMatrix*vec4(transformed,1.0)).xyz;');const [x0,x1,z0,z1]=config.bounds;s.fragmentShader=`varying vec3 arenaWorld;
 uniform vec4 arenaBoxes[${count}];uniform vec2 arenaAxes[${count}];
 float arenaOcclusion(){float ao=1.0;float nearGround=exp(-max(arenaWorld.y,0.0)*3.0);
 for(int j=0;j<${count};j++){vec2 p=arenaWorld.xz-arenaBoxes[j].xy;vec2 u=arenaAxes[j];vec2 q=abs(vec2(dot(p,u),dot(p,vec2(-u.y,u.x))))-arenaBoxes[j].zw;float d=length(max(q,vec2(0.0)));ao*=1.0-0.32*exp(-d*3.1)*nearGround;}
 float d=min(min(abs(arenaWorld.x-(${x0.toFixed(5)})),abs(arenaWorld.x-(${x1.toFixed(5)}))),min(abs(arenaWorld.z-(${z0.toFixed(5)})),abs(arenaWorld.z-(${z1.toFixed(5)}))));ao*=1.0-0.24*exp(-d*2.8)*nearGround;return max(ao,0.42);}
 `+s.fragmentShader;s.fragmentShader=s.fragmentShader.replace('#include <aomap_fragment>','#include <aomap_fragment>\nreflectedLight.indirectDiffuse*=arenaOcclusion();');};material.customProgramCacheKey=()=>`approved-arena-ao-v1:${id}`;}
export function applyArenaStyle(map,scene,id,renderer){
 const config=arenaConfigs[id],old=scene.userData.approvedArenaRig;
 if(!config||!map){if(old){scene.remove(old.group);old.group.traverse(o=>o.shadow?.dispose());if(renderer&&old.rendererState){renderer.toneMapping=old.rendererState.toneMapping;renderer.toneMappingExposure=old.rendererState.exposure;}delete scene.userData.approvedArenaRig;}for(const child of scene.children)if(child.name==='al-environment-lights')child.visible=true;return;}
 if(!styled.has(map)){map.traverse(o=>{if(!o.isMesh)return;const convert=c=>{if(!c?.name?.startsWith('AG_'))return c;const m=new T.MeshStandardMaterial({name:c.name,color:c.color,map:c.map,roughness:.95,metalness:0,side:c.side,vertexColors:c.vertexColors});if(m.map){m.map.anisotropy=16;m.map.needsUpdate=true;}if(c.name==='AG_TrainingFloor')o.castShadow=false;if(c.name==='AG_OrangeCrate')m.color.setRGB(1.35,1.15,1);occlusion(m,config,id);return flattenMapMaterial(m);};o.material=Array.isArray(o.material)?o.material.map(convert):convert(o.material);});styled.add(map);}
 for(const child of scene.children)if(child.name==='al-environment-lights')child.visible=false;
 let rig=old;if(!rig){const group=new T.Group();group.name='approved-arena-lighting';group.add(new T.HemisphereLight('#e6edf2','#777568',1.8));for(const [dx,dz]of [[-2,-2],[-2,2],[2,-2],[2,2]]){const sun=new T.DirectionalLight('#fff0cf',.55);sun.position.set(-16+dx,26,-10+dz);sun.castShadow=true;sun.shadow.mapSize.set(2048,2048);Object.assign(sun.shadow.camera,{left:-42,right:42,top:42,bottom:-42,near:1,far:130});sun.shadow.normalBias=.018;sun.shadow.bias=-.00015;sun.shadow.radius=2;group.add(sun);}rig={group,rendererState:null};scene.add(group);scene.userData.approvedArenaRig=rig;}
 if(renderer){if(!rig.rendererState)rig.rendererState={toneMapping:renderer.toneMapping,exposure:renderer.toneMappingExposure};renderer.toneMapping=T.ACESFilmicToneMapping;renderer.toneMappingExposure=.82;renderer.shadowMap.needsUpdate=true;}
 scene.userData.approvedArenaStyle={id,contactOcclusion:true,wallHeight:5.2};
}
