// Shared, world-projected crate theme for Studio previews and compiled gameplay blocks.
import {CanvasTexture,RepeatWrapping,LinearFilter,LinearMipmapLinearFilter} from '/studio/vendor/three.module.js';
import {crateAOUniforms,crateAOShader} from './studio-crate-occlusion.mjs';
const labels=new Map();
function labelTexture(wall){const key=wall?'wall':'crate';if(labels.has(key))return labels.get(key);const canvas=document.createElement('canvas');canvas.width=canvas.height=512;const ctx=canvas.getContext('2d');ctx.fillStyle='#000';ctx.fillRect(0,0,512,512);ctx.fillStyle='#fff';ctx.textBaseline='top';ctx.font='bold 18px Arial';ctx.fillText(wall?'WALL':'CRATE',12,436);ctx.fillRect(12,457,wall?70:58,1);ctx.font='bold 26px Arial';ctx.fillText(wall?'128×128':'64×64',12,462);const texture=new CanvasTexture(canvas);texture.wrapS=texture.wrapT=RepeatWrapping;texture.minFilter=LinearMipmapLinearFilter;texture.magFilter=LinearFilter;texture.anisotropy=16;texture.name='Studio '+key+' measurement label';labels.set(key,texture);return texture;}
export function applyCrateSurface(material,spec){const floor=spec.crateFloor===true,wall=spec.crateWall===true;
 material.userData.studioCrateSurface=true;crateAOUniforms(material);
 material.onBeforeCompile=shader=>{shader.uniforms.crateSeam={value:spec.seam};shader.uniforms.crateScale={value:spec.scale};if(!floor)shader.uniforms.crateLabel={value:labelTexture(wall)};
 shader.vertexShader='varying vec3 crateWorld;varying vec2 crateFaceUv;\n'+shader.vertexShader.replace('#include <begin_vertex>','#include <begin_vertex>\ncrateWorld=(modelMatrix*vec4(transformed,1.0)).xyz;crateFaceUv=uv;');
 Object.assign(shader.uniforms,crateAOUniforms(material));
 shader.fragmentShader=`varying vec3 crateWorld;varying vec2 crateFaceUv;uniform vec3 crateSeam;uniform float crateScale;${floor?'':'uniform sampler2D crateLabel;'}\n`+crateAOShader+shader.fragmentShader;
 shader.fragmentShader=shader.fragmentShader.replace('#include <aomap_fragment>','#include <aomap_fragment>\nreflectedLight.indirectDiffuse*=studioCrateOcclusion(crateWorld);');
 shader.fragmentShader=shader.fragmentShader.replace('#include <map_fragment>',`#include <map_fragment>
 vec3 crateN=abs(cross(dFdx(crateWorld),dFdy(crateWorld)));
 vec2 crateP=crateN.y>=crateN.x&&crateN.y>=crateN.z?crateWorld.xz:(crateN.x>=crateN.z?vec2(crateWorld.z,crateWorld.y):vec2(crateWorld.x,crateWorld.y));
 vec2 crateUV=crateP/max(crateScale,.25),crateF=fract(crateUV);
 vec2 crateDistance=min(crateF,1.0-crateF)*crateScale;
 float cratePixel=max(length(dFdx(crateP)),length(dFdy(crateP)))+0.00001;
 float crateEdge=1.0-smoothstep(0.002-cratePixel,0.002+cratePixel,min(crateDistance.x,crateDistance.y));
 ${floor||wall?'':'float crateUvArea=abs(dFdx(crateFaceUv.x)*dFdy(crateFaceUv.y)-dFdx(crateFaceUv.y)*dFdy(crateFaceUv.x));vec2 crateFaceDistance=min(crateFaceUv,1.0-crateFaceUv);float crateFrame=crateUvArea>0.000000000001?1.0-smoothstep(0.0,max(length(dFdx(crateFaceUv)),length(dFdy(crateFaceUv)))+0.0001,min(crateFaceDistance.x,crateFaceDistance.y)):0.0;crateEdge=max(crateEdge,crateFrame);'}
 ${floor?'':'/* labels read left to right on every face: +X and -Z sides and tops run the other way */bool crateTop=crateN.y>=crateN.x&&crateN.y>=crateN.z;vec2 crateFlip=crateTop?vec2(1.0,cameraPosition.y>crateWorld.y?-1.0:1.0):vec2(crateN.x>=crateN.z?(cameraPosition.x>crateWorld.x?-1.0:1.0):(cameraPosition.z>crateWorld.z?1.0:-1.0),1.0);'}
 float crateMask=${floor?'crateEdge':'max(crateEdge,texture2D(crateLabel,crateUV*crateFlip).r)'};
 ${floor?'':'diffuseColor.rgb*=mix(.88,1.04,smoothstep(0.0,3.7,crateWorld.y));'}
 diffuseColor.rgb=mix(diffuseColor.rgb,crateSeam,clamp(crateMask,0.0,1.0));
 `);};material.customProgramCacheKey=()=>`studio-crates-ao-v5-tiled-labels:${floor?'floor':wall?'wall':'crate'}`;material.needsUpdate=true;
}
