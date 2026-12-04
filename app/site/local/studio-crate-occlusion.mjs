// Geometry-aware contact occlusion for authored Studio box parts, including raised/rotated pieces.
import {Vector3,Vector4} from '/studio/vendor/three.module.js';
export const CRATE_AO_LIMIT=128;
const contexts=new WeakMap(),boundsCache=new WeakMap();
export function crateAOUniforms(material){return material.userData.crateAOUniforms ||= {crateAOCount:{value:0},crateAOBoxes:{value:Array.from({length:CRATE_AO_LIMIT},()=>new Vector4())},crateAOAxes:{value:Array.from({length:CRATE_AO_LIMIT},()=>new Vector4())},crateAOStrength:{value:1}};}
export const crateAOShader=`
uniform int crateAOCount;
uniform vec4 crateAOBoxes[${CRATE_AO_LIMIT}];
uniform vec4 crateAOAxes[${CRATE_AO_LIMIT}];
uniform float crateAOStrength;
float studioCrateOcclusion(vec3 p){
 float ao=1.0;
 for(int j=0;j<${CRATE_AO_LIMIT};j++){
  if(j>=crateAOCount)break;
  vec4 box=crateAOBoxes[j],axis=crateAOAxes[j];vec3 delta=p-box.xyz;
  vec3 q=abs(vec3(dot(delta.xz,axis.zw),delta.y,dot(delta.xz,vec2(-axis.w,axis.z))))-vec3(axis.x,box.w,axis.y);
  float d=length(max(q,vec3(0.0)))+min(max(q.x,max(q.y,q.z)),0.0);
  // A fragment's own box surface must never darken the entire face.
  if(d<0.004||d>1.6)continue;
  float fade=1.0-smoothstep(0.8,1.6,d);
  ao*=1.0-0.34*exp(-d*3.4)*fade;
 }
 return mix(1.0,max(ao,0.45),crateAOStrength);
}
`;
function worldBox(mesh){const e=mesh.matrixWorld.elements,geometry=mesh.geometry,signature=e.join(',')+':'+geometry.uuid,cached=boundsCache.get(mesh);if(cached?.signature===signature)return cached;
 geometry.computeBoundingBox();const b=geometry.boundingBox;if(!b)return null;
 const sx=Math.hypot(e[0],e[1],e[2]),sy=Math.hypot(e[4],e[5],e[6]),sz=Math.hypot(e[8],e[9],e[10]);
 // Box pieces only rotate around Y in Studio. Avoid false occlusion from tilted bounding boxes.
 if(sx<1e-6||sy<1e-6||sz<1e-6||Math.abs(e[1])/sx>.001||Math.abs(e[9])/sz>.001)return null;
 const center=b.getCenter(new Vector3()).applyMatrix4(mesh.matrixWorld),size=b.getSize(new Vector3());
 const box={signature,center,shape:new Vector4(center.x,center.y,center.z,size.y*sy/2),axis:new Vector4(size.x*sx/2,size.z*sz/2,e[0]/sx,e[2]/sx)};boundsCache.set(mesh,box);return box;
}
export function updateCrateOcclusion(root,anchor={x:0,y:0,z:0}){
 const materials=new Set(),meshes=[],candidates=[];
 root.traverse(o=>{if(!o.isMesh)return;const list=Array.isArray(o.material)?o.material:[o.material],crate=list.some(m=>m?.userData?.studioCrateSurface);for(const m of list)if(m?.userData?.studioCrateSurface)materials.add(m);
  if(!o.visible||o.geometry.type!=='BoxGeometry'||(!o.userData.blockId&&!o.userData.surface))return;
  if(list.every(m=>m.transparent&&m.opacity<.95)&&!crate)return;
  meshes.push(o);
 });
 if(!materials.size){delete root.userData.studioCrateOcclusion;return;}
 root.updateMatrixWorld();for(const mesh of meshes){const box=worldBox(mesh);if(box)candidates.push(box);}
 const at=anchor.position||anchor;
 // Large floors and enclosing walls stay in the list; remaining parts are nearest-first.
 candidates.sort((a,b)=>{const rank=c=>c.axis.x>8||c.axis.y>8?-1e9:(c.center.x-(at.x||0))**2+(c.center.z-(at.z||0))**2;return rank(a)-rank(b);});
 const selected=candidates.slice(0,CRATE_AO_LIMIT),signature=selected.map(b=>b.signature).join('|');let context=contexts.get(root);
 if(!context){context={signature:null,boxes:Array.from({length:CRATE_AO_LIMIT},()=>new Vector4()),axes:Array.from({length:CRATE_AO_LIMIT},()=>new Vector4())};contexts.set(root,context);}
 if(context.signature!==signature){context.signature=signature;selected.forEach((b,i)=>{context.boxes[i].copy(b.shape);context.axes[i].copy(b.axis);});}
 for(const material of materials){const uniforms=crateAOUniforms(material);uniforms.crateAOCount.value=selected.length;uniforms.crateAOBoxes.value=context.boxes;uniforms.crateAOAxes.value=context.axes;}
 root.userData.studioCrateOcclusion={occluders:selected.length,available:candidates.length,materials:materials.size,signature};
 return root.userData.studioCrateOcclusion;
}
