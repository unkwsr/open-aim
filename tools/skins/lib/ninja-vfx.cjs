'use strict';
// Packs the Kuronami Vandal effect textures and writes the per-chroma vfx files the viewmodel
// loader reads. The effect recipe follows the extracted Ninja_AK_* particle systems and the water
// material instances: a camera facing water card (TrailTex / WaterTex / WaterColor), the muzzle
// water flash and the small glow cards.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const { readPng, encodePng } = require('./png.cjs');
const { readGlb, emptyMesh, addGlb, pack } = require('./glb.cjs');
const { packStatic } = require('./vfx-pack.cjs');
const { findFile } = require('./cascade.cjs');
const { worldOf } = require('./skin-extras.cjs');

// A VFX mesh is drawn in the bone's animated frame, while the extracted glTF vertices are in the
// gun's bind pose. Move them into the bone frame so an unskinned Root/Shuriken mesh lands on the
// gun instead of being rotated by the skeleton's bind transform.
function boneLocal(mesh, skeleton, boneName) {
  const bone = worldOf(skeleton)[skeleton.names.indexOf(boneName)];
  assert(bone, 'Missing VFX mesh bone ' + boneName);
  const turn = ([x, y, z, w], v) => {
    const t = [2 * (y * v[2] - z * v[1]), 2 * (z * v[0] - x * v[2]), 2 * (x * v[1] - y * v[0])];
    return [v[0] + w * t[0] + (y * t[2] - z * t[1]), v[1] + w * t[1] + (z * t[0] - x * t[2]),
      v[2] + w * t[2] + (x * t[1] - y * t[0])];
  };
  const inverse = [-bone.q[0], -bone.q[1], -bone.q[2], bone.q[3]];
  mesh.position = mesh.position.map(p =>
    turn(inverse, p.map((value, index) => value - bone.t[index])));
  mesh.normal = mesh.normal.map(n => turn(inverse, n));
}

const prefix = 'kuronami-vandal-vfx-';
const ninjaRoot = 'ShooterGame/Content/Equippables/Guns/Rifles/AK/Ninja';
const ninja = ninjaRoot + '/VFX';
const waterTexture = ninjaRoot + '/Materials/Ninja_Water/';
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
  'reticle': ['ShooterGame/Content/Equippables/Guns/Attachments/RedDot/Ninja/VFX/Ninja_ADS_Tex03.png', 'r'],
  'trail013': [vfxTexture + 'Ninja_AK_Water_Trail013_Tex.png', 'a'],
  'trail012': [vfxTexture + 'Ninja_AK_Water_Trail012.png', 'a'],
  'liquid-mask': [waterTexture + 'AK_Ninja_Water_Noise_F.png', 'r'],
  'liquid-wave': [waterTexture + 'AK_Ninja_Water_Noise_D.png', 'r'],
  'mage-water': ['ShooterGame/Content/Characters/Mage/S0/VFX/_Textures/Mage_Water_Maximize_TFX.png', 'r']
};
const colors = {
  'lut03': vfxTexture + 'Ninja_AK_LUT_03_Tex.png',
  'lut06': vfxTexture + 'Ninja_AK_LUT_06_Tex.png',
  'liquid-distort': vfxTexture + 'Ninja_AK_Water_Noise_C_01.png',
  'liquid-lut': vfxTexture + 'Ninja_AK_LUT_Inspect_TEX2.png'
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
      'body-water', 'equip-wave-02', 'equip-wave-05', 'equip-trail-01',
      'idle-shimmer',
      'equip-water', 'equip-water-back', 'equip-glow', 'equip-charge', 'equip-mag', 'equip-reflex',
      'muzzle-flash', 'muzzle-splash', 'muzzle-glow',
      'reload-impact', 'reload-shuriken', 'reload-mag', 'reload-charge',
      'inspect-wave-01', 'inspect-wave-02', 'inspect-wave-03',
      'inspect-swirl', 'inspect-shuriken'
    ],
    finisher: []
  },
  effects: {
    'body-water': {
      // AK_Ninja_Lv3_Skin: VFX Meshes entry AK_Ninja_VFXWater with AK_Ninja_Liquid_MI,
      // attached to Root at Pitch 90 / Yaw -90 / Roll -180. This is the water volume that
      // wraps the cosmetic body, separate from the AK_Ninja_Water_MI primitives in the gun mesh.
      type: 'mesh', mesh: 'water-shell', bone: 'Root',
      location: [0, 0, 0], rotation: [0, 0, 0], size: [1.06, 1.06, 1.06],
      alpha: 0.3, cull: 'back',
      layers: [
        { texture: prefix + 'liquid-mask.png', scale: [2.5, 1.8], scroll: [0.05, 0.25], power: 1.1 },
        { texture: prefix + 'liquid-wave.png', scale: [4, 3], scroll: [-0.1, 0.9], power: 0.5, multiply: false }
      ],
      distort: {
        texture: prefix + 'liquid-distort.png', scale: [2, 1.5], scroll: [0.15, -0.3], strength: 0.05
      },
      color: {
        standard: {
          rgb: [0.7, 1.2, 2.0], lut: prefix + 'liquid-lut.png', exponent: 1,
          rampFloor: false
        }
      },
      on: ['equip'], lifetime: 1.35
    },
    'equip-wave-02': {
      type: 'mesh', mesh: 'equip-wave-02', bone: 'Root', size: [1, 1, 1],
      alpha: 0.7,
      layers: [
        { texture: prefix + 'gradient3soft.png', scale: [0.54, 1], scroll: [1, 0], power: 1 },
        { texture: prefix + 'mage-water.png', scale: [0.4, 0.8], scroll: [1, 0], power: 0.8, multiply: false }
      ],
      color: { standard: { rgb: [1.33, 1.84, 2.2] } },
      on: ['equip'], lifetime: 0.5
    },
    'equip-wave-05': {
      type: 'mesh', mesh: 'equip-wave-05', bone: 'Root', size: [1, 1, 1],
      alpha: 0.65,
      layers: [
        { texture: prefix + 'gradient3soft.png', scale: [0.54, 1], scroll: [1, 0], power: 1 },
        { texture: prefix + 'mage-water.png', scale: [0.4, 0.8], scroll: [1, 0], power: 0.8, multiply: false }
      ],
      color: { standard: { rgb: [1.33, 1.84, 2.2] } },
      on: ['equip'], lifetime: 0.5
    },
    'equip-trail-01': {
      type: 'mesh', mesh: 'equip-trail-01', bone: 'Root', size: [1, 1, 1],
      alpha: 0.6,
      layers: [
        { texture: prefix + 'gradient3soft.png', scale: [0.54, 1], scroll: [1, 0], power: 1 },
        { texture: prefix + 'mage-water.png', scale: [0.4, 0.8], scroll: [1, 0], power: 0.7, multiply: false }
      ],
      color: { standard: { rgb: [1.33, 1.84, 2.2] } },
      on: ['equip'], lifetime: 0.6
    },
    'inspect-wave-01': {
      type: 'mesh', mesh: 'inspect-wave-01', bone: 'Root', size: [1, 1, 1],
      alpha: 0.55,
      layers: [{ texture: prefix + 'gradient3soft.png', scale: [0.54, 1], scroll: [0.6, 0], power: 1 }],
      color: { standard: { rgb: [1.33, 1.84, 2.2] } },
      on: ['inspect'], lifetime: 3.4
    },
    'inspect-wave-02': {
      type: 'mesh', mesh: 'inspect-wave-02', bone: 'Root', size: [1, 1, 1],
      alpha: 0.5,
      layers: [{ texture: prefix + 'gradient3soft.png', scale: [0.54, 1], scroll: [0.5, 0], power: 1 }],
      color: { standard: { rgb: [1.33, 1.84, 2.2] } },
      on: ['inspect'], lifetime: 3.4
    },
    'inspect-wave-03': {
      type: 'mesh', mesh: 'inspect-wave-03', bone: 'Root', size: [1, 1, 1],
      alpha: 0.5,
      layers: [{ texture: prefix + 'gradient3soft.png', scale: [0.54, 1], scroll: [0.7, 0], power: 1 }],
      color: { standard: { rgb: [1.33, 1.84, 2.2] } },
      on: ['inspect'], lifetime: 3.4
    },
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
    'inspect-shuriken': {
      type: 'mesh', mesh: 'shuriken', bone: 'Shuriken', size: [2.2, 2.2, 2.2],
      alpha: 0.9, cull: 'back', vertexColor: true, noDepth: true,
      layers: [{ texture: prefix + 'trailmask4.png', scale: [1, 1], scroll: [0.2, 0.1] }],
      color: { standard: { rgb: [2.5, 5.0, 8.0], lut: prefix + 'lut06.png', exponent: 1.0, rampFloor: false } },
      on: ['inspect'], lifetime: 2.5
    },
    'inspect-swirl': {
      type: 'sprite', bone: 'Muzzle', location: [-40, 0, 6], extent: [22, 34], alpha: 0.28,
      layers: [{ texture: prefix + 'gradient3soft.png', scale: [1.2, 1.8], rotate: 0.25, scroll: [-0.8, 0.1] }],
      distort: { texture: prefix + 'water-noise.png', scale: [0.5, 0.5], scroll: [0.3, 0.2], strength: 0.06 },
      color: { standard: { rgb: [0.7, 1.5, 2.6], lut: prefix + 'lut03.png', exponent: 1.1, rampFloor: false } },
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
  const meshes = {};
  const meshEntries = [];
  const repo = path.resolve(__dirname, '../../..');
  const upstream = path.resolve(process.env.AIMVAL_UPSTREAM || path.join(repo, '.upstream/open-aim'));
  const gun = JSON.parse(fs.readFileSync(path.join(upstream,
    'app/site/aim-viewmodel/kuronami-vandal-white.json'), 'utf8')).gun.skeleton;
  const waterGlb = findFile(path.join(work, 'gltf'), 'AK_Ninja_VFXWater.glb');
  if (waterGlb) {
    const mesh = emptyMesh();
    addGlb(mesh, readGlb(waterGlb), gun.names, () => 0);
    boneLocal(mesh, gun, 'Root');
    const packed = packStatic(mesh);
    meshes['water-shell'] = packed.meta;
    meshEntries.push(['water-shell.mesh', packed.blob]);
  }
  const gunGlb = findFile(path.join(work, 'gltf'), 'GN_AK_Ninja_Lv3_Skelmesh.glb');
  if (gunGlb) {
    const glb = readGlb(gunGlb);
    glb.json.meshes[0].primitives = glb.json.meshes[0].primitives.filter(primitive =>
      glb.json.materials[primitive.material]?.name === 'AK_Ninja_Shuriken_MI');
    const mesh = emptyMesh();
    addGlb(mesh, glb, gun.names, () => 0);
    boneLocal(mesh, gun, 'Shuriken');
    const packed = packStatic(mesh);
    meshes.shuriken = packed.meta;
    meshEntries.push(['shuriken.mesh', packed.blob]);
  }
  // The equip and inspect water ribbons are mesh particles, not camera-facing cards. Pack the
  // extracted glTF geometry in the Root frame so the effect system draws it on the gun.
  for (const [name, glbName] of Object.entries({
    'equip-wave-02': 'Ninja_AK_Wave_Mesh2_G_02_Mesh_New.glb',
    'equip-wave-05': 'Ninja_AK_Wave_Mesh2_G_05_Mesh.glb',
    'equip-trail-01': 'Ninja_AK_WaveTrail_new_01_Mesh_New.glb',
    'inspect-wave-01': 'Ninja_AK_Inspect_Second_Wave_Mesh.glb',
    'inspect-wave-02': 'Ninja_AK_Inspect_Second_Wave_Mesh_02_New.glb',
    'inspect-wave-03': 'Ninja_AK_Inspect_Second_Wave_Mesh_03_New.glb'
  })) {
    const file = findFile(path.join(work, 'gltf'), glbName);
    if (!file) continue;
    const mesh = emptyMesh();
    addGlb(mesh, readGlb(file), gun.names, () => 0);
    boneLocal(mesh, gun, 'Root');
    const packed = packStatic(mesh);
    meshes[name] = packed.meta;
    meshEntries.push([name + '.mesh', packed.blob]);
  }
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
  const binary = pack(meshEntries);
  for (const id of ids) {
    fs.writeFileSync(path.join(dir, id + '.vfx.json'),
      JSON.stringify({ meshes, offsets: binary.offsets, textures }));
    fs.writeFileSync(path.join(dir, id + '.vfx.bin'), binary.bytes);
  }
  return { textures, descriptor: withChromas(descriptor) };
}

module.exports = { build, descriptor };
