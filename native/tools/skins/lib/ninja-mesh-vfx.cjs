'use strict';
// Merges the cooked Cascade mesh particles into the hand-tuned Kuronami descriptor. The generic
// mesh-vfx generator reads every mesh emitter in the equip, inspect and reload FXCs, and this
// module packs the real glTF geometry and material masks and assigns event delays from the FXC
// sequence. Riot data stays in the git-ignored assets layer.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const { readPng, encodePng } = require('./png.cjs');
const { readGlb, emptyMesh, addGlb } = require('./glb.cjs');
const { packStatic } = require('./vfx-pack.cjs');
const { worldOf } = require('./skin-extras.cjs');
const { generate } = require('./mesh-vfx.cjs');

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

function packTexture(dir, name, source) {
  const file = path.join(dir, name);
  if (source.channel === 'rgb') {
    fs.copyFileSync(source.file, file);
    return;
  }
  const png = readPng(source.file);
  const rgba = Buffer.alloc(png.rgba.length);
  for (let i = 0; i < rgba.length; i += 4) {
    if (source.channel === 'ar') {
      rgba.set([png.rgba[i + 3], png.rgba[i], 0, 255], i);
    } else if (source.channel === 'a') {
      const alpha = png.rgba[i + 3];
      rgba.set([alpha, alpha, alpha, 255], i);
    } else {
      const red = png.rgba[i];
      rgba.set([red, red, red, 255], i);
    }
  }
  fs.writeFileSync(file, encodePng({ width: png.width, height: png.height, rgba }));
}

function merge({ work, gun, prefix, dir, effects, levels, textures, meshes, meshEntries }) {
  const generated = generate({
    work,
    family: 'kuronami-vandal',
    prefix,
    events: {
      equip: 'FXC_AK_Ninja_Equip_Lv3',
      inspect: 'FXC_AK_Ninja_Inspect_Lv3',
      reload: 'FXC_AK_Ninja_Reload_Lv3'
    }
  });
  for (const [name, source] of Object.entries(generated.textures)) {
    if (!source.file || !fs.existsSync(source.file)) continue;
    packTexture(dir, name, source);
    if (!textures.includes(name)) textures.push(name);
  }
  for (const [name, effect] of Object.entries(generated.descriptor.effects)) {
    const isMesh = effect.type === 'mesh';
    const source = isMesh ? generated.meshes[effect.mesh] : null;
    if (isMesh && (!source?.file || !fs.existsSync(source.file))) continue;
    const ring = name.includes('reload-vfx-003-shuriken-ring');
    if (!effect.arms && !gun.names.includes(effect.bone || 'Root')) continue;
    if (!effect.layers?.length) {
      effect.layers = [{
        texture: prefix + (isMesh ? 'liquid-mask.png' : 'circle2.png'),
        scale: isMesh ? [2, 2] : [1, 1],
        scroll: isMesh ? [0.2, 0.1] : [0, 0],
        power: 1
      }];
      effect.alpha = isMesh ? 0.35 : 0.4;
    }
    if (isMesh) {
      const mesh = emptyMesh();
      addGlb(mesh, readGlb(source.file), gun.names, () => 0);
      if (!effect.arms) {
        boneLocal(mesh, gun, effect.bone || 'Root');
      }
      const key = name + '-mesh';
      const packed = packStatic(mesh);
      meshes[key] = packed.meta;
      meshEntries.push([key + '.mesh', packed.blob]);
      effect.mesh = key;
      effect.cull = '';
      const wave = /wave|second/i.test(name);
      effect.size = (effect.size || [1, 1, 1]).map(value =>
        value * (wave ? 0.8 : ring ? 2.2 : 1));
    }
    const wave = /wave|second/i.test(name);
    if (/inspect-ninja-ak-inspect-vfx-005/.test(name)) {
      // FXC_AK_Ninja_Inspect_Lv3 adds a -90 roll and 2.54 inch->cm scale on top of bind-pose meshes.
      effect.rotation = [0, 0, 0];
      effect.size = (effect.size || [1, 1, 1]).map(value => value / 2.54);
    }
    if (/inspect-ninja-ak-inspect-vfx-sweepglow/.test(name)) {
      effect.rotation = [0, 0, 0];
    }
    if (/reload-ninja-ak-reload-vfx-impact/.test(name)) {
      // Mag-slam impact plays when the magazine locks in (~1.5s), not at t=0.
      effect.delay = Math.max(effect.delay || 0, 1.5);
    }
    if (/reload-ninja-ak-reload-glow-vfx-003-neo/.test(name)) {
      effect.extent = [12, 12];
      effect.location = [0, 0, 2];
      effect.color = { standard: { rgb: [0.3, 1.8, 4.5] } };
    }
    effect.alpha = ring ? 0.6 : /sweepglow/.test(name) ? 0.22 : /reload-vfx-trails/.test(name) ? 0.2 : wave ? 0.35 : /reload-glow/.test(name) ? 0.65 : isMesh ? (effect.layers?.length ? 0.3 : 0.18) : 0.35;
    effect.fade = {
      in: [0, 0.04],
      out: [Math.max(0.04, effect.lifetime * 0.9), Math.max(0.05, effect.lifetime)]
    };
    effects[name] = effect;
    if (!levels.includes(name)) levels.push(name);
  }
}

module.exports = { merge };
