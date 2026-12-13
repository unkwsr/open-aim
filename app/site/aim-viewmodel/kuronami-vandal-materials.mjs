export function isKuronamiVandal(id) {
  return /^kuronami-vandal-(standard|black-red)$/.test(id);
}

export function applyKuronamiMaps(material, mode) {
  if (!mode) return;
  const sheriffWater = mode === 'sheriff-white-water' || mode === 'sheriff-black-water';
  if (sheriffWater) material.userData.kuronamiSheriffWaterTime = { value: 0 };
  material.customProgramCacheKey = () => 'kuronami-vandal-' + mode;
  material.onBeforeCompile = shader => {
    if (mode === 'decal') {
      shader.fragmentShader = shader.fragmentShader.replace('#include <emissivemap_fragment>',
        'totalEmissiveRadiance *= diffuseColor.a;');
      return;
    }
    if (mode === 'legion-edge') {
      // The shared blade has no emissive mask. Use its bind-space bevel so the
      // highlight follows the mesh through equip, inspect and reload.
      const varying = 'varying vec3 vLegionBind;\n';
      shader.vertexShader = varying + shader.vertexShader.replace('#include <begin_vertex>',
        '#include <begin_vertex>\nvLegionBind = position;');
      shader.fragmentShader = varying + shader.fragmentShader.replace('#include <emissivemap_fragment>', `
        float legionTip = smoothstep(61.0, 72.0, vLegionBind.x);
        float legionBevel = 1.0 - smoothstep(0.0, 0.96, abs(vLegionBind.y));
        float legionFacet = smoothstep(-3.0, 4.6, vLegionBind.z);
        float legionGlow = legionTip * (0.085 + 0.14 * legionFacet + 0.94 * legionBevel);
        totalEmissiveRadiance *= legionGlow;
        totalEmissiveRadiance += vec3(0.32 * legionTip * pow(legionBevel, 4.0));
      `);
    }
    // Keep the original packed textures and sample their Unreal channels directly.
    shader.fragmentShader = shader.fragmentShader
      .replace('#include <metalnessmap_fragment>',
        'float kuronamiMetal = texture2D(metalnessMap, vMetalnessMapUv).r;\nfloat metalnessFactor = metalness * kuronamiMetal;')
      .replace('#include <emissivemap_fragment>',
        'vec3 kuronamiAem = texture2D(aoMap, vAoMapUv).rgb;\ntotalEmissiveRadiance *= kuronamiAem.g;');

    if (mode === 'sheriff-white-steel') {
      // Restore the bright silver-white atlas under the trainer's darker lighting.
      shader.fragmentShader = shader.fragmentShader.replace('#include <opaque_fragment>', `
        vec3 silver = pow(max(diffuseColor.rgb, vec3(0.0)), vec3(.78)) * vec3(1.04, 1.04, 1.06);
        outgoingLight = mix(outgoingLight, max(outgoingLight, silver), .78);
        #include <opaque_fragment>
      `);
    } else if (mode === 'sheriff-white-water' || mode === 'sheriff-black-water') {
      const glow = mode === 'sheriff-white-water' ? 'vec3(.48,.62,.85)' : 'vec3(.06,.10,.16)';
      shader.uniforms.kuronamiSheriffWaterTime = material.userData.kuronamiSheriffWaterTime;
      shader.fragmentShader = 'uniform float kuronamiSheriffWaterTime;\n' + shader.fragmentShader;
      shader.fragmentShader = shader.fragmentShader.replace('#include <opaque_fragment>', `
        // Source material specifies tiling .35 and panner (.02, .08).
        vec2 waterUv = fract(vEmissiveMapUv * .35 + vec2(.02,.08) * kuronamiSheriffWaterTime);
        float foam = texture2D(emissiveMap, waterUv).r;
        float vein = smoothstep(.18,.8,foam);
        outgoingLight += ${glow} * (.22 + vein * .9);
        #include <opaque_fragment>
      `);
    } else if (mode === 'standard-steel') {
      // The Standard atlas has authored steel reflections. Retain them where
      // the trainer's first-person environment would otherwise darken the metal.
      shader.fragmentShader = shader.fragmentShader.replace('#include <opaque_fragment>', `
        vec3 authoredSteel = pow(max(diffuseColor.rgb, vec3(0.0)), vec3(0.72));
        float silver = smoothstep(0.32, 0.87, kuronamiMetal);
        float blueSteel = smoothstep(0.005, 0.045, diffuseColor.b - diffuseColor.r);
        float steelValue = dot(authoredSteel, vec3(0.2126, 0.7152, 0.0722));
        vec3 coolSteel = mix(authoredSteel, steelValue * vec3(0.90, 1.02, 1.20), 0.32);
        vec3 restored = mix(coolSteel, authoredSteel * 1.06, silver);
        float coverage = max(0.91 * silver, 0.80 * blueSteel);
        outgoingLight = mix(outgoingLight, max(outgoingLight, restored), coverage);
        #include <opaque_fragment>
      `);
    } else if (mode === 'black-steel') {
      // Keep the authored edge glints while darkening the wider steel faces.
      shader.fragmentShader = shader.fragmentShader.replace('#include <opaque_fragment>', `
        vec3 authored = pow(max(diffuseColor.rgb, vec3(0.0)), vec3(0.64));
        float silver = smoothstep(0.32, 0.84, kuronamiMetal);
        float value = dot(authored, vec3(0.2126, 0.7152, 0.0722));
        vec3 burgundy = mix(authored, value * vec3(1.05, 0.97, 0.97), 0.46);
        float trimContrast = mix(0.24, 1.0, smoothstep(0.23, 0.51, value));
        vec3 trim = mix(authored, vec3(value), 0.62) * vec3(1.26, 1.22, 1.22) * trimContrast;
        vec3 restored = mix(burgundy, trim, silver);
        float shadowLift = mix(0.68, 1.0, smoothstep(0.025, 0.24, value));
        outgoingLight = mix(outgoingLight, max(outgoingLight, restored), mix(0.76, 0.96, silver) * shadowLift);
        #include <opaque_fragment>
      `);
    } else if (mode === 'standard-water') {
      // The blue AEM channel traces the brighter center of the crystal seams.
      shader.fragmentShader = shader.fragmentShader.replace('#include <opaque_fragment>', `
        float crystal = pow(kuronamiAem.b, 0.66);
        outgoingLight += crystal * vec3(0.055, 0.34, 0.61);
        outgoingLight += diffuseColor.rgb * 0.46;
        #include <opaque_fragment>
      `);
    } else if (mode === 'black-water') {
      shader.fragmentShader = shader.fragmentShader.replace('#include <opaque_fragment>', `
        float crystal = pow(kuronamiAem.b, 0.66);
        outgoingLight += crystal * vec3(0.034, 0.036, 0.045);
        outgoingLight += diffuseColor.rgb * 0.34;
        #include <opaque_fragment>
      `);
    }
  };
}
