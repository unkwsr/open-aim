'use strict';
// Mesh-particle VFX generator for a weapon skin. Cascade particle systems store water ribbons,
// waves and rings as ParticleModuleTypeDataMesh static meshes, not sprites. This reads those mesh
// emitters from the extracted VFX/Particle JSON and packs the real glTF meshes plus their material
// masks, LUTs and transforms.
const fs = require('node:fs');
const path = require('node:path');
const { readJson, emitters, fxcParticles, findFile } = require('./cascade.cjs');
const material = require('./ue-material.cjs');

function slug(value) {
  return String(value).toLowerCase().replace(/[^a-z0-9]+/g, '-').replace(/^-|-$/g, '');
}

function textureStem(objectName) {
  return String(objectName).split("'")[1]?.split('.')[0] || '';
}

function generate({ work, family, prefix, events }) {
  const jsonDir = path.join(work, 'json');
  const gltf = path.join(work, 'gltf');
  const actorx = fs.existsSync(path.join(work, 'actorx')) ? path.join(work, 'actorx') : path.join(work, 'assets');
  const effects = {};
  const textures = {};
  const meshes = {};
  const packedTextures = new Set();
  const packedMeshes = new Set();

  const textureOf = (mat, key, channel = 'r') => {
    const object = mat?.texture(key);
    if (!object) return null;
    const stem = textureStem(object);
    const file = stem && findFile(actorx, stem + '.png');
    if (!file) return null;
    const name = prefix + slug(stem) + '.png';
    if (!packedTextures.has(name)) {
      textures[name] = { file, channel };
      packedTextures.add(name);
    }
    return name;
  };
  const layerOf = (mat) => {
    if (!mat) return null;
    const crystal = textureOf(mat, 'Crystal Inner');
    if (crystal) {
      const tiling = mat.scalar('Texture Tiling', 1);
      return {
        texture: crystal,
        scale: [tiling, tiling],
        scroll: [mat.scalar('Panner X', 0), mat.scalar('Panner Y', 0)]
      };
    }
    for (const key of ['TrailTex', 'MainTex', 'TextureA', 'Param', 'Tex']) {
      const texture = textureOf(mat, key);
      if (texture) {
        const mask = key === 'TrailTex';
        return {
          texture,
          scale: mask ? [mat.scalar('U_MaskTile', 1), mat.scalar('V_MaskTile', 1)] : [1, 1],
          scroll: mask ? [0, 0] : [0, 0],
          ...(mask ? { clamp: true } : {})
        };
      }
    }
    return null;
  };
  // A Cascade dynamic parameter table is sampled by normalized particle age. Convert it to a
  // simple [age, value] curve so the renderer can sample it at any point in the effect.
  const curveOf = (emitter, name) => {
    const parameter = (emitter.dynamic || []).find(entry => entry.name === name);
    if (!parameter?.values?.length) return undefined;
    const values = parameter.values;
    const points = [];
    for (let i = 0; i <= 16; i++) {
      const age = i / 16;
      const at = Math.min(1, Math.max(0, age * parameter.timeScale + parameter.timeBias)) *
        (values.length - 1);
      const index = Math.floor(at);
      const fraction = at - index;
      const value = values[index] * (1 - fraction) +
        values[Math.min(index + 1, values.length - 1)] * fraction;
      points.push([Number(age.toFixed(4)), Number(value.toFixed(5))]);
    }
    return points;
  };
  const lutOf = (mat) => {
    if (!mat) return null;
    for (const key of ['Emissive Gradient', 'WaterColor', 'ColorTex', 'Color Gradient', 'LUT']) {
      const texture = textureOf(mat, key, 'rgb');
      if (texture) return texture;
    }
    return null;
  };
  const colorOf = (mat, emitter) => {
    if (mat) {
      for (const key of ['WhiteWaterColor', 'Trail Color', 'Bri Color', 'Param',
        'Variant Color', 'TopColor']) {
        const value = mat.vector(key);
        if (value && (value[0] || value[1] || value[2])) return value.slice(0, 3);
      }
      const value = mat.anyVector();
      if (value && (value[0] || value[1] || value[2])) return value.slice(0, 3);
    }
    return emitter.color;
  };
  const distortOf = (mat) => {
    const noise = textureOf(mat, 'WaterTex');
    if (!noise) return undefined;
    return { texture: noise, scale: [1, 1], scroll: [0.2, 0.2], strength: 0.03 };
  };

  // Case-insensitive lookup: some cooked glTF names differ only in case from the emitter mesh.
  const findCase = (dir, name) => {
    if (!fs.existsSync(dir)) return null;
    for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
      const full = path.join(dir, entry.name);
      if (entry.isDirectory()) {
        const found = findCase(full, name);
        if (found) return found;
      } else if (entry.name.toLowerCase() === name.toLowerCase()) {
        return full;
      }
    }
    return null;
  };

  for (const [event, fxcName] of Object.entries(events)) {
    const fxcFile = findFile(jsonDir, fxcName.replace(/\.json$/i, '') + '.json');
    if (!fxcFile) continue;
    const systems = fxcParticles(readJson(fxcFile));
    for (const system of systems) {
      // Resolve the FXC's exact package path. A filename-only search picks the first chroma
      // variant (v1 or v3) when the standard skin needs the base VFX/Particle package.
      const relative = String(system.systemPath || '').replace(/^\/Game\//, '').split('.')[0];
      const exact = relative && path.join(jsonDir, 'ShooterGame', 'Content', relative + '.json');
      const file = exact && fs.existsSync(exact) ? exact
        : findFile(jsonDir, system.system + '.json');
      if (!file) continue;
      const emitterList = emitters(readJson(file));
      for (const [index, emitter] of emitterList.entries()) {
        if (!emitter.enabled) continue;
        const isMesh = emitter.kind === 'mesh' && emitter.mesh;
        const isSprite = emitter.kind === 'sprite';
        if (!isMesh && !isSprite) continue;
        let key = null;
        if (isMesh) {
          const glb = findCase(gltf, emitter.mesh + '.glb');
          if (!glb) continue;
          key = slug(emitter.mesh);
          if (!packedMeshes.has(key)) {
            meshes[key] = { file: glb, bones: ['Root'] };
            packedMeshes.add(key);
          }
        }
        const mat = material.read(work, emitter.material);
        const layer = layerOf(mat);
        const lut = lutOf(mat);
        const color = colorOf(mat, emitter);
        const name = slug(`${event}-${system.system}-${index}-${emitter.emitter || (isMesh ? 'mesh' : 'sprite')}`);
        const size = emitter.size.map(value => value > 0 ? value : 1).slice(0, 3);
        const offsetCurve = curveOf(emitter, 'MaskUOffset');
        const dissolve = curveOf(emitter, 'Dissolve');
        // Cascade stores mesh rotation in turns (0.25 = 90 degrees); the FXC spawn transform is
        // already in degrees. The descriptor takes UE roll, pitch, yaw in degrees.
        const spawn = system.rotation || [0, 0, 0];
        const rotation = emitter.rotation.map((value, index) => value * 360 + spawn[index]);
        const subUv = emitter.subUv || [1, 1];
        effects[name] = {
          type: isMesh ? 'mesh' : 'sprite',
          ...(isMesh ? { mesh: key } : { extent: [size[0], size[1]] }),
          ...(!isMesh && (subUv[0] > 1 || subUv[1] > 1) ? { flipbook: subUv } : {}),
          bone: system.attach || 'Root',
          ...(system.arms ? { arms: true } : {}),
          location: emitter.location.map((value, index) => value + (system.offset?.[index] || 0)),
          rotation,
          ...(isMesh ? { size } : {}),
          alpha: 1,
          vertexColor: false,
          ...(layer ? { layers: [{ ...layer, ...(offsetCurve ? { offsetCurve } : {}) }] } : {}),
          ...(dissolve ? { dissolve } : {}),
          ...(distortOf(mat) ? { distort: distortOf(mat) } : {}),
          color: {
            standard: lut
              ? { rgb: color, lut, exponent: 1, rampFloor: false }
              : { rgb: color }
          },
          on: [event],
          delay: emitter.delay,
          lifetime: emitter.lifetime
        };
      }
    }
  }
  const names = Object.keys(effects);
  return {
    descriptor: {
      skin: family,
      bloom: { threshold: 1, strength: 0.5, smoothness: 0.1, size: 0.4 },
      levels: { base: [], vfx: names, finisher: [] },
      effects
    },
    textures,
    meshes
  };
}

module.exports = { generate, slug };
