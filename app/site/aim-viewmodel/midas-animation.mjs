export function applyMidasBodyTrim(material) {
  material.onBeforeCompile = shader => {
    shader.fragmentShader = shader.fragmentShader.replace('#include <emissivemap_fragment>', `
      // Sample across the projected mask so broad gold areas stay metallic
      // while the edges and fine lines emit light.
      vec2 trimUV = vEmissiveMapUv;
      vec2 trimDx = dFdx(trimUV) * 1.4;
      vec2 trimDy = dFdy(trimUV) * 1.4;
      float trim = texture2D(emissiveMap, trimUV).r;
      vec4 trimNeighbors = vec4(
        texture2D(emissiveMap, trimUV - trimDx).r,
        texture2D(emissiveMap, trimUV + trimDx).r,
        texture2D(emissiveMap, trimUV - trimDy).r,
        texture2D(emissiveMap, trimUV + trimDy).r
      );
      float trimMin = min(min(trimNeighbors.x, trimNeighbors.y), min(trimNeighbors.z, trimNeighbors.w));
      float trimCore = clamp(trim - trimMin, 0.0, 1.0);
      float trimHalo = dot(trimNeighbors, vec4(0.25));
      totalEmissiveRadiance *= (0.045 * trim + 0.18 * trimHalo);
      totalEmissiveRadiance += vec3(1.0, 0.82, 0.58) * trimCore * 0.95;
    `);
    shader.fragmentShader = shader.fragmentShader.replace('#include <lights_physical_fragment>', `
      diffuseColor.rgb *= 1.0 - 0.12 * trim;
      #include <lights_physical_fragment>
    `);
    shader.fragmentShader = shader.fragmentShader.replace('#include <lights_fragment_end>', `
      #include <lights_fragment_end>
      // Keep the atlas colors and balance the warm reflection map with a
      // cooler highlight so polished faces remain distinct from the gold trim.
      vec3 midasReflection = reflectedLight.indirectSpecular;
      float midasReflectionLuma = dot(midasReflection, vec3(0.2126, 0.7152, 0.0722));
      float midasHighlight = 0.58 * smoothstep(0.02, 0.22, midasReflectionLuma);
      reflectedLight.indirectSpecular = mix(
        midasReflection, midasReflectionLuma * vec3(0.92, 1.03, 1.2), midasHighlight
      );
    `);
  };
  material.customProgramCacheKey = () => 'midas-body-trim-v2';
  return material;
}

function applyMidasDecalTrim(material) {
  material.onBeforeCompile = shader => {
    shader.fragmentShader = shader.fragmentShader.replace('#include <map_fragment>', `
      // The decal alpha carries the individual strokes. Keep the bronze atlas
      // color out of the light and give each stroke a tight ivory core.
      float lineMask = texture2D(map, vMapUv).a;
      float core = smoothstep(0.32, 0.84, lineMask);
      vec2 dx = dFdx(vMapUv) * 0.85;
      vec2 dy = dFdy(vMapUv) * 0.85;
      float halo = 0.25 * (
        texture2D(map, vMapUv - dx).a + texture2D(map, vMapUv + dx).a +
        texture2D(map, vMapUv - dy).a + texture2D(map, vMapUv + dy).a
      );
      diffuseColor.rgb = mix(vec3(1.0, 0.57, 0.22), vec3(1.0, 0.94, 0.79), core);
      diffuseColor.a *= min(1.0, 1.4 * core + 0.17 * halo);
    `);
  };
  material.customProgramCacheKey = () => 'midas-decal-trim';
  return material;
}

// Source panner speeds and equip curves are carried in each material manifest.
export function applyMidasAnimation(material,spec,textures={}) {
  if (spec.midasTrim) return applyMidasDecalTrim(material);
  const data=spec.midasAnimation;
  if(!data)return material;
  const state={time:{value:0},scroll:{value:0},fade:{value:1},data};
  material.userData.midasAnimation=state;
  material.onBeforeCompile=shader=>{
    Object.assign(shader.uniforms,{midasTime:state.time,midasScroll:state.scroll,midasFade:state.fade});
    let declarations='uniform float midasTime; uniform float midasScroll; uniform float midasFade;\n';
    let effect='diffuseColor.a *= midasFade;\n';
    if(data.kind==='red') {
      Object.assign(shader.uniforms,{midasMain:{value:textures.midasMain},midasNoise:{value:textures.midasNoise},
        midasMainPower:{value:data.mainPower},midasNoiseStrength:{value:Math.abs(data.noiseStrength)},
        midasSpeed:{value:data.speed},midasNoiseSpeed:{value:data.noiseSpeed},midasTile:{value:data.tile},midasNoiseTile:{value:data.noiseTile}});
      declarations+=`uniform sampler2D midasMain, midasNoise;
uniform vec2 midasSpeed, midasNoiseSpeed, midasTile, midasNoiseTile;
uniform float midasMainPower, midasNoiseStrength;
uniform vec3 midasTint;
`;
      // Red and green both carry authored glow shapes in the packed masks.
      effect+=`float movingMain = texture2D(midasMain, fract(vMapUv * midasTile + midasSpeed * midasTime)).r;
float movingNoise = texture2D(midasNoise, fract(vMapUv * midasNoiseTile + midasNoiseSpeed * midasTime)).r;
vec2 packedMask = texture2D(map, vMapUv).rg;
float glowMask = max(packedMask.r, packedMask.g);
diffuseColor.rgb = midasTint * glowMask * mix(0.35, 1.0, pow(movingMain, midasMainPower));
diffuseColor.a *= mix(1.0, movingNoise, clamp(midasNoiseStrength / 6.0, 0.0, 1.0));
`;
      shader.uniforms.midasTint={value:material.color};
    } else {
      Object.assign(shader.uniforms,{midasMain:{value:textures.midasMain},midasSpeed:{value:data.speed},midasTile:{value:data.tile}});
      declarations+='uniform sampler2D midasMain; uniform vec2 midasSpeed,midasTile;\n';
      // Move the source line reveal along UV during the exported equip timeline.
      effect+='float lineReveal=midasScroll<=0.0?1.0:smoothstep(midasScroll-0.05,midasScroll+0.05,vMapUv.x);\nfloat shimmer=texture2D(midasMain,fract(vMapUv*midasTile+midasSpeed*midasTime)).r;\ndiffuseColor.a *= lineReveal*mix(0.7,1.0,shimmer);\n';
    }
    shader.fragmentShader=declarations+shader.fragmentShader.replace('#include <map_fragment>','#include <map_fragment>\n'+effect);
  };
  material.customProgramCacheKey=()=>`midas-animation-v2:${data.kind}`;
  return material;
}
function sample(keys,time) {
  if(time<=keys[0].Time)return keys[0].Value;
  for(let i=1;i<keys.length;i++)if(time<=keys[i].Time){const a=keys[i-1],b=keys[i],t=(time-a.Time)/(b.Time-a.Time);return a.Value+(b.Value-a.Value)*t;}
  return keys.at(-1).Value;
}
export function updateMidasAnimation(meshes,frame) {
  const time=Number.isFinite(frame.seconds)?frame.seconds:0;
  for(const mesh of meshes)for(const material of Array.isArray(mesh?.material)?mesh.material:[mesh?.material]) {
    const state=material?.userData.midasAnimation;if(!state)continue;
    state.time.value=time;
    const elapsed=Number.isFinite(frame.equipAt)?Math.max(0,time-frame.equipAt):Infinity;
    state.scroll.value=sample(state.data.curves['Line Scroll'],elapsed);
    state.fade.value=frame.hidden?0:sample(state.data.curves.Opacity,elapsed);
  }
}
