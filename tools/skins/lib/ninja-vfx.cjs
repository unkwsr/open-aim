'use strict';
// Packs the Kuronami Vandal effect textures and writes the per-chroma vfx files the viewmodel
// loader reads. The effect recipe follows the extracted Ninja_AK_* particle systems and the water
// material instances: a camera facing water card (TrailTex / WaterTex / WaterColor), the muzzle
// water flash and the small glow cards.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const { readPng, encodePng } = require('./png.cjs');
const { pack } = require('./glb.cjs');

const prefix = 'kuronami-vandal-vfx-';
const ninja = 'ShooterGame/Content/Equippables/Guns/Rifles/AK/Ninja/VFX';
const vfxTexture = ninja + '/Texture/';
const shared = 'ShooterGame/Content/VFX/Textures/';

// Pack name -> source path and channel layout. 'r' copies red as a linear mask; 'ar' keeps alpha
// and emission detail in red and green (the muzzle flash convention).
const masks = {
  'gradient3soft': [vfxTexture + 'Ninja_AK_Gradient3soft_Beam_TEX_01.png', 'r'],
  'trailmask4': [vfxTexture + 'Ninja_AK_TrailMask_004_Tex.png', 'r'],
  'water-noise': [vfxTexture + 'Ninja_AK_Water_Maximize_TFX.png', 'r'],
  'circle': [shared + 'Mask/T_Mask_Circle_Gradient.png', 'r'],
  'circle2': [shared + 'Mask/T_Mask_Circle_Gradient_02.png', 'r'],
  'splash01': [vfxTexture + 'Ninja_AK_Splash_01_Tex.png', 'r'],
  'waterflash': [vfxTexture + 'Ninja_AK_WaterMuzzleFlash_Tex.png', 'ar'],
  'mag-glow': [vfxTexture + 'Ninja_AK_Magzine_Glowing_Tex.png', 'r'],
  'charge-glow': [vfxTexture + 'Ninja_AK_ChargingHandle_Glowing_Tex.png', 'r'],
  'glow-mask': [vfxTexture + 'Ninja_AK_Glowing_Mask_Tex_01.png', 'r'],
  'waterdrop': [vfxTexture + 'Ninja_AK_WaterDrop001_Tex.png', 'a'],
  'trail013': [vfxTexture + 'Ninja_AK_Water_Trail013_Tex.png', 'a'],
  'trail012': [vfxTexture + 'Ninja_AK_Water_Trail012.png', 'a']
};
const colors = {
  'lut03': vfxTexture + 'Ninja_AK_LUT_03_Tex.png',
  'lut06': vfxTexture + 'Ninja_AK_LUT_06_Tex.png'
};

function find(dir, name) {
  for (const entry of fs.readdirSync(dir, { withFileTypes: true }).sort((a, b) => a.name < b.name ? -1 : 1)) {
    const full = path.join(dir, entry.name);
    if (entry.isDirectory()) {
      const found = find(full, name);
      if (found) return full;
    } else if (entry.name === name) return full;
  }
  return null;
}

function source(actorx, relative) {
  const file = path.join(actorx, relative);
  assert(fs.existsSync(file), 'Missing extracted texture ' + relative);
  return file;
}

// A round water orb with swirl bands. The game draws a shaded sphere; a camera-facing card needs
// the radial falloff and a broken swirl mask baked in because the VFX layer samples red only.
function orbTexture(actorx) {
  const noise = readPng(source(actorx, vfxTexture + 'Ninja_AK_Water_Maximize_TFX.png'));
  const size = 512;
  const rgba = Buffer.alloc(size * size * 4);
  const sample = (u, v) => {
    const x = Math.max(0, Math.min(noise.width - 1, Math.floor(u * noise.width)));
    const y = Math.max(0, Math.min(noise.height - 1, Math.floor(v * noise.height)));
    return noise.rgba[(y * noise.width + x) * 4] / 255;
  };
  for (let y = 0; y < size; y++) {
    for (let x = 0; x < size; x++) {
      const dx = (x + 0.5) / size * 2 - 1;
      const dy = (y + 0.5) / size * 2 - 1;
      const r = Math.hypot(dx, dy);
      const angle = Math.atan2(dy, dx);
      const radial = r >= 1 ? 0 : Math.pow(1 - r, 0.55);
      const swirl = sample(0.5 + dx * 0.55 + 0.10 * Math.sin(angle * 3 + r * 7),
        0.5 + dy * 0.55 + 0.10 * Math.cos(angle * 3 - r * 5));
      const alpha = Math.round(255 * radial * (0.30 + 0.70 * swirl));
      const at = (y * size + x) * 4;
      rgba.set([alpha, alpha, alpha, 255], at);
    }
  }
  return encodePng({ width: size, height: size, rgba });
}

const water = {
  type: 'sprite',
  bone: 'Muzzle',
  location: [-48, 0, 0],
  extent: [44, 30],
  alpha: 0.42,
  layers: [{ texture: prefix + 'gradient3soft.png', scale: [0.55, 0.95], scroll: [-0.5, 0.15], power: 1 }],
  distort: { texture: prefix + 'water-noise.png', scale: [0.55, 0.55], scroll: [0.3, 0.2], strength: 0.05 },
  color: {
    standard: { rgb: [0.6, 1.2, 2.0], lut: prefix + 'lut03.png', exponent: 1.2, rampFloor: false }
  },
  on: ['equip'],
  lifetime: 0.62
};

const descriptor = {
  skin: 'kuronami-vandal',
  bloom: { threshold: 1.0, strength: 0.45, smoothness: 0.1, size: 0.4 },
  levels: {
    base: [],
    vfx: [
      'idle-shimmer',
      'equip-water', 'equip-water-back', 'equip-glow', 'equip-charge', 'equip-mag', 'equip-reflex',
      'muzzle-flash', 'muzzle-splash', 'muzzle-glow',
      'reload-impact', 'reload-shuriken', 'reload-mag', 'reload-charge',
      'inspect-orb', 'inspect-swirl', 'inspect-droplets'
    ],
    finisher: []
  },
  effects: {
    'idle-shimmer': {
      type: 'sprite', bone: 'Muzzle', location: [-46, 0, 0], extent: [32, 22], alpha: 0.10,
      layers: [{ texture: prefix + 'trailmask4.png', scale: [0.8, 1], scroll: [-0.35, 0.05] }],
      distort: { texture: prefix + 'water-noise.png', scale: [0.5, 0.5], scroll: [0.2, 0.1], strength: 0.03 },
      color: { standard: { rgb: [0.35, 0.7, 1.1], lut: prefix + 'lut03.png', exponent: 1.2, rampFloor: false } },
      on: ['idle']
    },
    'equip-water': water,
    'equip-water-back': {
      ...water,
      location: [-32, 0, 0],
      extent: [38, 26],
      alpha: 0.28,
      layers: [{ texture: prefix + 'trailmask4.png', scale: [0.8, 1.0], scroll: [-0.6, 0.0] }],
      lifetime: 0.7
    },
    'equip-glow': {
      type: 'sprite', bone: 'Muzzle', location: [-28, 0, 0], extent: [18, 18], alpha: 0.28,
      layers: [{ texture: prefix + 'circle.png' }],
      color: { standard: { rgb: [0.4, 0.8, 1.2] } },
      on: ['equip'], lifetime: 0.5
    },
    'equip-charge': {
      type: 'sprite', bone: 'Charging_Handle', extent: [6, 6], alpha: 0.5,
      layers: [{ texture: prefix + 'circle.png' }],
      color: { standard: { rgb: [0.7, 1.5, 2.5] } },
      on: ['equip'], lifetime: 0.5
    },
    'equip-mag': {
      type: 'sprite', bone: 'Magazine_Main', extent: [8, 8], alpha: 0.45,
      layers: [{ texture: prefix + 'circle.png' }],
      color: { standard: { rgb: [2.0, 4.0, 6.0] } },
      on: ['equip'], lifetime: 0.5
    },
    'equip-reflex': {
      type: 'sprite', bone: 'Reflex', extent: [5, 5], alpha: 0.5,
      layers: [{ texture: prefix + 'circle.png' }],
      color: { standard: { rgb: [3, 3, 3] } },
      on: ['equip'], lifetime: 0.42
    },
    'muzzle-flash': {
      type: 'sprite', bone: 'Muzzle', location: [2, 0, -0.8], axis: 'x', rotation: [0, -4, 0],
      extent: [8, 20], pivot: 0.45, alpha: 0.9, flipbook: [3, 1], textureEmission: true,
      layers: [{ texture: prefix + 'waterflash.png', clamp: true }],
      color: { standard: { rgb: [4.0, 5.0, 8.0], lowRgb: [0.5, 0.9, 1.5] } },
      on: ['fire'], lifetime: 0.15
    },
    'muzzle-splash': {
      type: 'sprite', bone: 'Muzzle', location: [4, 0, -0.8], axis: 'x',
      extent: [16, 10], alpha: 0.55,
      layers: [{ texture: prefix + 'splash01.png', clamp: true }],
      color: { standard: { rgb: [0.6, 1.0, 1.5] } },
      on: ['fire'], lifetime: 0.16
    },
    'muzzle-glow': {
      type: 'sprite', bone: 'Muzzle', location: [1, 0, -0.8], extent: [8, 8], alpha: 0.35,
      layers: [{ texture: prefix + 'circle2.png' }],
      color: { standard: { rgb: [2.5, 2.5, 2.5] } },
      on: ['fire'], lifetime: 0.09
    },
    'reload-impact': {
      type: 'sprite', bone: 'Magazine_Main', location: [0, 0, 10], extent: [30, 24], alpha: 0.55, noDepth: true,
      layers: [{ texture: prefix + 'gradient3soft.png', scale: [0.8, 1], scroll: [-0.8, 0] }],
      distort: { texture: prefix + 'water-noise.png', scale: [0.5, 0.5], scroll: [0.3, 0.2], strength: 0.05 },
      color: { standard: { rgb: [0.6, 1.2, 2.0], lut: prefix + 'lut03.png', exponent: 1.1, rampFloor: false } },
      on: ['reload'], lifetime: 0.55
    },
    'reload-shuriken': {
      type: 'sprite', bone: 'Shuriken', extent: [10, 10], alpha: 0.35,
      layers: [{ texture: prefix + 'trailmask4.png', scale: [1, 1], scroll: [-0.6, 0] }],
      color: { standard: { rgb: [0.4, 0.8, 1.3], lut: prefix + 'lut06.png', exponent: 1.0, rampFloor: false } },
      on: ['reload'], lifetime: 0.6
    },
    'reload-mag': {
      type: 'sprite', bone: 'Magazine_Main', extent: [7, 7], alpha: 0.45,
      layers: [{ texture: prefix + 'circle.png' }],
      color: { standard: { rgb: [2.0, 4.0, 6.0] } },
      on: ['reload'], lifetime: 0.5
    },
    'reload-charge': {
      type: 'sprite', bone: 'Charging_Handle', extent: [6, 6], alpha: 0.5,
      layers: [{ texture: prefix + 'circle.png' }],
      color: { standard: { rgb: [0.7, 1.5, 2.5] } },
      on: ['reload'], lifetime: 0.5
    },
    'inspect-orb': {
      type: 'sprite', bone: 'Muzzle', location: [-38, 18, 12], extent: [16, 16], alpha: 0.8, noDepth: true,
      layers: [{ texture: prefix + 'orb.png', power: 1.0, scroll: [0.02, 0.04] }],
      distort: { texture: prefix + 'water-noise.png', scale: [0.8, 0.8], scroll: [0.2, 0.3], strength: 0.05 },
      color: { standard: { rgb: [2.4, 4.8, 8.0], lut: prefix + 'lut06.png', exponent: 1.0, rampFloor: false } },
      on: ['inspect'], lifetime: 2.5
    },
    'inspect-swirl': {
      type: 'sprite', bone: 'Muzzle', location: [-40, 0, 6], extent: [22, 34], alpha: 0.28,
      layers: [{ texture: prefix + 'gradient3soft.png', scale: [1.2, 1.8], rotate: 0.25, scroll: [-0.8, 0.1] }],
      distort: { texture: prefix + 'water-noise.png', scale: [0.5, 0.5], scroll: [0.3, 0.2], strength: 0.06 },
      color: { standard: { rgb: [0.7, 1.5, 2.6], lut: prefix + 'lut03.png', exponent: 1.1, rampFloor: false } },
      on: ['inspect'], lifetime: 2.5
    },
    'inspect-droplets': {
      type: 'sprite', bone: 'Muzzle', location: [-46, -8, 8], extent: [12, 12], alpha: 0.25,
      layers: [{ texture: prefix + 'waterdrop.png' }],
      color: { standard: { rgb: [1.0, 2.0, 3.0] } },
      on: ['inspect'], lifetime: 2.5
    }
  }
};

// The game's chroma materials shift the water from blue (standard) to violet (v1), white (v2)
// and dark red (v3). The VFX descriptor is authored once; these multipliers apply the same
// per-chroma shift to every effect without duplicating each color block.
const chromaTint = {
  v1: [0.55, 0.55, 1.35],
  v2: [1.7, 1.9, 2.5],
  v3: [0.30, 0.10, 0.09]
};

function withChromas(descriptor) {
  const copy = JSON.parse(JSON.stringify(descriptor));
  for (const effect of Object.values(copy.effects || {})) {
    const color = effect.color;
    if (!color || !color.standard || typeof color.standard !== 'object' ||
        Array.isArray(color.standard)) continue;
    for (const [key, tint] of Object.entries(chromaTint)) {
      color[key] = {
        ...color.standard,
        rgb: (color.standard.rgb || [1, 1, 1]).map((value, index) => value * tint[index])
      };
    }
  }
  return copy;
}

function build({ work, out, ids }) {
  const actorx = path.join(work, 'actorx');
  const dir = path.join(out, 'aim-viewmodel');
  fs.mkdirSync(dir, { recursive: true });
  const textures = [];
  for (const [name, [relative, channel]] of Object.entries(masks)) {
    const png = readPng(source(actorx, relative));
    const rgba = Buffer.alloc(png.rgba.length);
    if (channel === 'ar') {
      for (let i = 0; i < rgba.length; i += 4) rgba.set([png.rgba[i + 3], png.rgba[i], 0, 255], i);
    } else if (channel === 'a') {
      for (let i = 0; i < rgba.length; i += 4) rgba.set([png.rgba[i + 3], png.rgba[i + 3], png.rgba[i + 3], 255], i);
    } else {
      for (let i = 0; i < rgba.length; i += 4) rgba.set([png.rgba[i], png.rgba[i], png.rgba[i], 255], i);
    }
    const file = prefix + name + '.png';
    fs.writeFileSync(path.join(dir, file), encodePng({ width: png.width, height: png.height, rgba }));
    textures.push(file);
  }
  for (const [name, relative] of Object.entries(colors)) {
    const file = prefix + name + '.png';
    fs.copyFileSync(source(actorx, relative), path.join(dir, file));
    textures.push(file);
  }
  const orb = prefix + 'orb.png';
  fs.writeFileSync(path.join(dir, orb), orbTexture(actorx));
  textures.push(orb);
  const binary = pack([]);
  for (const id of ids) {
    fs.writeFileSync(path.join(dir, id + '.vfx.json'),
      JSON.stringify({ meshes: {}, offsets: binary.offsets, textures }));
    fs.writeFileSync(path.join(dir, id + '.vfx.bin'), binary.bytes);
  }
  return { textures, descriptor: withChromas(descriptor) };
}

module.exports = { build, descriptor };
