'use strict';
// First-pass descriptor generator for a weapon skin's extracted FXC and Cascade data. It turns
// each visible emitter into a camera-facing card on the FXC attach bone, using the material's
// mask and color parameters. A skin profile can replace this generator when a hand-tuned pass is
// needed (Kuronami uses lib/ninja-vfx.cjs).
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
  if (!Object.keys(events || {}).length) {
    return {
      descriptor: {
        skin: family,
        bloom: { threshold: 1, strength: 0.35, smoothness: 0.1, size: 0.4 },
        levels: { base: [], vfx: [], finisher: [] },
        effects: {}
      },
      textures: {},
      meshes: {}
    };
  }
  const jsonDir = path.join(work, 'json');
  if (!fs.existsSync(jsonDir)) {
    throw new Error('Missing extracted JSON folder ' + jsonDir +
      '. Run tools/skins/extract-demonstone.ps1 or the profile extractor first.');
  }
  const actorx = fs.existsSync(path.join(work, 'actorx'))
    ? path.join(work, 'actorx')
    : path.join(work, 'assets');
  const effects = {};
  const textures = {};
  const packed = new Set();
  const colorOf = (mat, emitter) => {
    if (mat) {
      if (mat.texture('Emissive Gradient')) return [1, 1, 1];
      for (const key of ['WhiteWaterColor', 'Bri Color', 'Param', 'Variant Color',
        'Trail Color', 'TopColor']) {
        const value = mat.vector(key);
        if (value && (value[0] || value[1] || value[2])) return value.slice(0, 3);
      }
      const value = mat.anyVector();
      if (value && (value[0] || value[1] || value[2])) return value.slice(0, 3);
    }
    return emitter.color;
  };
  const layerOf = (mat, emitter) => {
    if (!mat) return null;
    const crystal = mat.texture('Crystal Inner');
    if (crystal) {
      const stem = textureStem(crystal);
      const file = stem && findFile(actorx, stem + '.png');
      if (file) {
        const name = prefix + slug(stem) + '.png';
        if (!packed.has(name)) {
          textures[name] = { file, channel: 'r' };
          packed.add(name);
        }
        const tiling = mat.scalar('Texture Tiling', 1);
        return {
          texture: name,
          scale: [tiling, tiling],
          scroll: [mat.scalar('Panner X', 0), mat.scalar('Panner Y', 0)],
          power: 1
        };
      }
    }
    const strands = mat.texture('VFX_Tex');
    if (strands) {
      const stem = textureStem(strands);
      const file = stem && findFile(actorx, stem + '.png');
      if (file) {
        const name = prefix + slug(stem) + '.png';
        if (!packed.has(name)) {
          textures[name] = { file, channel: 'r' };
          packed.add(name);
        }
        const panner = mat.vector('Layer_tiling_panner', [1, 1, 0, 0]);
        return { texture: name, scale: [panner[0], panner[1]], scroll: [panner[2], panner[3]], power: 1 };
      }
    }
    for (const key of ['TrailTex', 'MainTex', 'TextureA', 'Param', 'Tex', 'Mask']) {
      const object = mat.texture(key);
      if (!object) continue;
      const stem = textureStem(object);
      const file = stem && findFile(actorx, stem + '.png');
      if (!file) continue;
      const name = prefix + slug(stem) + '.png';
      if (!packed.has(name)) {
        textures[name] = { file, channel: 'r' };
        packed.add(name);
      }
      return {
        texture: name,
        scale: [1, 1],
        scroll: key === 'TrailTex' ? [0.5, 0] : [0, 0],
        power: 1
      };
    }
    const fallback = mat.anyTexture();
    const stem = textureStem(fallback);
    const file = stem && findFile(actorx, stem + '.png');
    if (!file) return null;
    const name = prefix + slug(stem) + '.png';
    if (!packed.has(name)) {
      textures[name] = { file, channel: 'r' };
      packed.add(name);
    }
    return { texture: name, scale: [1, 1], scroll: [0.5, 0], power: 1 };
  };
  const lutOf = (mat) => {
    if (!mat) return null;
    for (const key of ['Emissive Gradient', 'WaterColor', 'ColorTex', 'Color Gradient', 'LUT']) {
      const object = mat.texture(key);
      if (!object) continue;
      const stem = textureStem(object);
      const file = stem && findFile(actorx, stem + '.png');
      if (!file) continue;
      const name = prefix + 'lut-' + slug(stem) + '.png';
      if (!packed.has(name)) {
        textures[name] = { file, channel: 'rgb' };
        packed.add(name);
      }
      return name;
    }
    return null;
  };

  const boundsOf = (mat) => {
    if (!mat) return null;
    const size = mat.vector('Bounding_Size', [0, 0, 0, 0]);
    if (!(size[0] > 1 || size[1] > 1 || size[2] > 1)) return null;
    const offset = mat.vector('Bounding_Offest', mat.vector('Bounding_Offset', [0, 0, 0, 0]));
    return { size, offset };
  };

  for (const [event, fxcName] of Object.entries(events)) {
    const fxcFile = findFile(jsonDir, fxcName.replace(/\.json$/i, '') + '.json');
    if (!fxcFile) continue;
    const systems = fxcParticles(readJson(fxcFile));
    const used = new Set();
    for (const system of systems) {
      if (used.has(system.system)) continue;
      used.add(system.system);
      const file = findFile(jsonDir, system.system + '.json');
      if (!file) continue;
      const candidates = emitters(readJson(file))
        .filter(emitter => emitter.material && Math.max(...emitter.size) > 0)
        .sort((a, b) => Math.max(...b.size) - Math.max(...a.size))
        .slice(0, 6);
      for (const emitter of candidates) {
        const mat = material.read(work, emitter.material);
        const layer = layerOf(mat, emitter);
        if (!layer) continue;
        const color = colorOf(mat, emitter);
        const name = slug(`${event}-${system.system}-${emitter.emitter || 'emitter'}`);
        const bounds = boundsOf(mat);
        const size = Math.min(160, Math.max(4, Math.max(...emitter.size) * 1.5));
        const extent = bounds
          ? [Math.min(160, Math.max(4, bounds.size[0])), Math.min(160, Math.max(4, bounds.size[2]))]
          : [size, size];
        const location = bounds
          ? emitter.location.map((value, index) => value + bounds.offset[index])
          : emitter.location;
        const lut = lutOf(mat);
        effects[name] = {
          type: 'sprite',
          bone: system.attach || 'Root',
          location,
          extent,
          alpha: Math.max(0.05, Math.min(1, emitter.alpha || 1)),
          layers: [layer],
          color: {
            default: lut
              ? { rgb: color, lut, exponent: 1, rampFloor: false }
              : { rgb: color }
          },
          on: [event],
          lifetime: Math.max(0.1, Math.min(2.5, emitter.lifetime || 0.5))
        };
      }
    }
  }
  const names = Object.keys(effects);
  return {
    descriptor: {
      skin: family,
      bloom: { threshold: 1, strength: 0.35, smoothness: 0.1, size: 0.4 },
      levels: { base: [], vfx: names, finisher: [] },
      effects
    },
    textures,
    meshes: {}
  };
}

module.exports = { generate, slug };
