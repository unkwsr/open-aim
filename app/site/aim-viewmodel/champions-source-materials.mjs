// Built from the fresh material instance + parent defaults. Cooked exports omit
// expression graphs: the logo's planar projection remains an explicit inference.
export function applyChampionsSourceMaterial(material,spec){
 const source=spec.championsSourceSurface;if(!source)return material;
 const p=source.scalars,c=source.colors;
 const f=value=>Number(value).toFixed(8),rgb=name=>c[name].map(f).join(',');
 const controls={time:{value:0},inspect:{value:0},mvp:{value:0},beat:{value:0}};
 material.userData.champions2021=controls;
 for(const texture of new Set([material.map,material.normalMap,material.aoMap,material.roughnessMap,material.metalnessMap,material.championsLogo]))if(texture?.isTexture){texture.anisotropy=16;texture.needsUpdate=true;}
 material.onBeforeCompile=shader=>{
  Object.assign(shader.uniforms,{championsTime:controls.time,championsInspect:controls.inspect,championsMvp:controls.mvp,championsBeat:controls.beat,championsSourceLogo:{value:material.championsLogo},championsSourceAem:{value:material.aoMap},championsSourceGradient:{value:material.emissiveMap}});
  shader.vertexShader='varying vec3 championsSourcePosition;varying vec3 championsSourceNormal;\n'+shader.vertexShader;
  shader.vertexShader=shader.vertexShader.replace('#include <begin_vertex>','#include <begin_vertex>\nchampionsSourcePosition=position;championsSourceNormal=normal;');
  shader.fragmentShader=`varying vec3 championsSourcePosition;varying vec3 championsSourceNormal;
   uniform float championsTime,championsInspect,championsMvp,championsBeat;
   uniform sampler2D championsSourceLogo,championsSourceAem,championsSourceGradient;\n`+shader.fragmentShader;
  const width=p['Color Texture Scale'],height=width*p['Ratio Divisor'];
  shader.fragmentShader=shader.fragmentShader.replace('#include <emissivemap_fragment>',`
   // Preskinned planar coordinates inferred from the exported offset/scale names.
   vec2 logoUv=vec2(.5-(championsSourcePosition.x-${f(p['Texture Offset U'])})/${f(width)},.5-(championsSourcePosition.z-${f(p['Texture Offset V'])})/${f(height)});
   float bounds=step(0.,logoUv.x)*step(logoUv.x,1.)*step(0.,logoUv.y)*step(logoUv.y,1.);
   float side=step(.5,abs(normalize(championsSourceNormal).y));
   float logo=texture2D(championsSourceLogo,clamp(logoUv,0.,1.)).b*bounds*side*${source.logo?'1.':'0.'};
   // Local warm halo around the source lettering, without scene-wide bloom.
   vec2 haloStep=vec2(.006,.024);
   float halo=texture2D(championsSourceLogo,clamp(logoUv+vec2(haloStep.x,0.),0.,1.)).b;
   halo+=texture2D(championsSourceLogo,clamp(logoUv-vec2(haloStep.x,0.),0.,1.)).b;
   halo+=texture2D(championsSourceLogo,clamp(logoUv+vec2(0.,haloStep.y),0.,1.)).b;
   halo+=texture2D(championsSourceLogo,clamp(logoUv-vec2(0.,haloStep.y),0.,1.)).b;
   halo+=texture2D(championsSourceLogo,clamp(logoUv+haloStep,0.,1.)).b;
   halo+=texture2D(championsSourceLogo,clamp(logoUv-haloStep,0.,1.)).b;
   halo+=texture2D(championsSourceLogo,clamp(logoUv+vec2(haloStep.x,-haloStep.y),0.,1.)).b;
   halo+=texture2D(championsSourceLogo,clamp(logoUv+vec2(-haloStep.x,haloStep.y),0.,1.)).b;
   halo=max(0.,halo*.125-logo)*bounds*side*${source.logo?'1.':'0.'};
   // Albedo and MRS remain untouched outside the source's separate logo layer.
   vec3 gold=texture2D(championsSourceGradient,vec2(clamp(abs(dot(normalize(normal),normalize(vViewPosition))),0.,1.),.5)).rgb;
   diffuseColor.rgb=mix(diffuseColor.rgb,gold,logo);
   metalnessFactor=mix(metalnessFactor,${f(p['Logo Metallic'])},logo);
   roughnessFactor=mix(roughnessFactor,${f(p['Logo Rough'])},logo);
   float mask=texture2D(championsSourceAem,vMapUv).g;
   float song=championsInspect*championsBeat;
   // Keep studio reflection cards from turning the gold trim cream-white.
   float goldTrim=step(diffuseColor.b*1.25,diffuseColor.g)*step(diffuseColor.b*1.5,diffuseColor.r)*step(diffuseColor.r*.48,diffuseColor.g)*step(.08,diffuseColor.r);
   roughnessFactor=max(roughnessFactor,goldTrim*${f(source.referenceFinish?.goldMinRoughness??0)});
   totalEmissiveRadiance+=diffuseColor.rgb*goldTrim*(${f(source.referenceFinish?.goldFill??0)}+championsMvp*${f(source.referenceFinish?.mvpGoldFill??0)});
   totalEmissiveRadiance+=vec3(${rgb('Logo Emissive Color')})*logo*(${f(p['Logo Emissive Intensity'])}+championsMvp*${f(source.mvpLogoIntensity)}+song);
   totalEmissiveRadiance+=vec3(${rgb('Glow Color')})*halo*championsMvp*.15;
   totalEmissiveRadiance+=vec3(${rgb('Emissive Color')})*mask*(${f(p['Emissive Intensity'])}+song);
  `);
 };
 material.customProgramCacheKey=()=> 'champions-source-material-v1:'+JSON.stringify(source);
 return material;
}
