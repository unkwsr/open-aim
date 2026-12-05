import {createReflex} from './device-runtime.mjs';
import {PlaneGeometry,Mesh,ShaderMaterial,Texture,Vector3,DoubleSide,NormalBlending} from '/studio/vendor/three.module.js';/* mystbloom-ads-v1 */
const caches=new Map();/* mystbloom-phantom-v1: stem + chroma textures */
export function loadOniReflex(stem='oni-reflex',tex=stem,emissive=false,ring=null){const key=stem+'|'+tex;let cache=caches.get(key);if(cache)return cache;cache=(async()=>{
 const base='/aim-viewmodel/',get=async f=>{const r=await fetch(base+f);if(!r.ok)throw Error('Oni sight '+f);return r;};
 const bitmap=async f=>createImageBitmap(await (await get(f)).blob(),{imageOrientation:'none',premultiplyAlpha:'none'});
 const [data,bin,color,normal,orm,glow]=await Promise.all([get(stem+'.json').then(r=>r.json()),get(stem+'.mesh.bin').then(r=>r.arrayBuffer()),...['color','normal','orm',...(emissive?['emissive']:[])].map(n=>bitmap(tex+'-'+n+'.png'))]);
 return {data,bin,bitmap:color,normal,orm,emissive:glow,stem,ring:ring?{...ring,bitmap:await bitmap(ring.file)}:null};
})().catch(e=>{console.warn('Oni sight unavailable',e);caches.delete(key);return null;});caches.set(key,cache);return cache;}
export function createOniReflex(pack,environment,wrap){const device=createReflex(pack,environment,wrap);if(!device)return null;
 const materials=device.mesh.material,body=materials.find(m=>m.name!=='reddot:tritium'),Tex=body.map.constructor;
 const tex=(b)=>{const t=new Tex(b);t.flipY=false;t.anisotropy=16;t.needsUpdate=true;return t;};const normal=tex(pack.normal),orm=tex(pack.orm),glow=pack.emissive?tex(pack.emissive):null;if(glow){body.emissiveMap=glow;body.emissive?.setRGB?.(1.2,1.2,1.2);}
 body.map.anisotropy=16;Object.assign(body,{normalMap:normal,aoMap:orm,roughnessMap:orm,metalnessMap:orm,roughness:.8,metalness:.3},pack.data.material||{});/* mystbloom-colors-v1: per-sight material override */body.needsUpdate=true;device.mesh.name='gun:'+(pack.stem||'oni-reflex');
 const ring=pack.ring?addRing(device,pack.ring):null;
 const dispose=device.dispose;device.dispose=()=>{dispose();normal.dispose();orm.dispose();glow?.dispose();ring?.dispose();};return device;}
// Skin ADS ring on the Lens bone (Mystbloom): white core + chroma glow from a soft mask, fades in after the sight opens.
function addRing(device,spec){const lens=device.bone('Lens');if(!lens)return null;
 const map=new Texture(spec.bitmap);map.flipY=false;map.anisotropy=8;map.needsUpdate=true;
 const material=new ShaderMaterial({uniforms:{maskMap:{value:map},hue:{value:new Vector3(...spec.color)},visibility:{value:0}},transparent:true,depthWrite:false,side:DoubleSide,blending:NormalBlending,
  vertexShader:'varying vec2 vUv;void main(){vUv=uv;gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.0);}',
  fragmentShader:`uniform sampler2D maskMap;uniform vec3 hue;uniform float visibility;varying vec2 vUv;void main(){float m=texture2D(maskMap,vec2(vUv.x,1.-vUv.y)).r;float core=smoothstep(.55,.95,m);float lum=dot(hue,vec3(.3,.59,.11)),lo=mix(.04,.34,smoothstep(.25,.7,lum));vec3 c=mix(hue*1.25,vec3(1.),core*.85);gl_FragColor=vec4(c,clamp(smoothstep(lo,.62,m)*visibility,0.,.97));/* mystbloom-ads-thin-v1: bright tints keep only the core, like purple */
#include <tonemapping_fragment>
#include <colorspace_fragment>
}`});
 const object=new Mesh(new PlaneGeometry(spec.width,spec.width),material);object.name='mystbloom-reflex:ring';object.frustumCulled=false;object.renderOrder=10000;object.visible=false;lens.add(object);
 const pose=device.pose;device.pose=(open,openAt,closeAt,time,enabled=true)=>{pose(open,openAt,closeAt,time);const elapsed=openAt==null?0:Math.max(0,time-openAt),fade=open&&enabled?Math.min(1,Math.max(0,(elapsed-spec.delay)/.12)):0;object.visible=fade>0;material.uniforms.visibility.value=fade;};
 device.ringStats=()=>({visible:object.visible,visibility:material.uniforms.visibility.value});
 return {dispose(){object.removeFromParent();object.geometry.dispose();material.dispose();map.dispose();}};}
