'use strict';

const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const { emptyMesh } = require('./glb.cjs');
const { readPng } = require('./png.cjs');
const { build } = require('./vfx-pack.cjs');

const ramp = [
  [0, [0.005, 0.05, 0.01]], [0.3, [0.02, 0.35, 0.06]],
  [0.7, [0.15, 1, 0.25]], [1, [0.75, 1, 0.75]]
];
const green = [0.12, 1, 0.25];
const energy = n => green.map(v => v * n);
const linear = v => v <= 0.04045 ? v / 12.92 : ((v + 0.055) / 1.055) ** 2.4;
const srgb = v => v <= 0.0031308 ? v * 12.92 : 1.055 * v ** (1 / 2.4) - 0.055;
const lerp = (a, b, t) => a + (b - a) * t;
const cm = p => p.map(v => v * 100);
const ue = ([x, y, z]) => [x, -y, z];
const tidy = value => Math.round(value * 1e6) / 1e6;
const cross = ([x, y, z], [a, b, c]) => [y * c - z * b, z * a - x * c, x * b - y * a];
const dot = (a, b) => a.reduce((sum, v, i) => sum + v * b[i], 0);

function greenRamp(source) {
  const width = source?.width || 256;
  const rgba = Buffer.alloc(width * 4);
  for (let x = 0; x < width; ++x) {
    const i = 4 * (x + Math.floor((source?.height || 1) / 2) * width);
    const value = source ? [0.2126, 0.7152, 0.0722].reduce((sum, w, c) =>
      sum + w * linear(source.rgba[i + c] / 255), 0) : x / (width - 1);
    const hi = ramp.findIndex(([stop]) => stop >= value);
    const [a, low] = ramp[Math.max(0, hi - 1)];
    const [b, high] = ramp[hi];
    const t = a === b ? 0 : (value - a) / (b - a);
    rgba.set([...low.map((v, c) => Math.round(255 * srgb(lerp(v, high[c], t)))), 255], x * 4);
  }
  return { width, height: 1, rgba };
}

function ribbon(points) {
  const mesh = emptyMesh();
  points.forEach((p, i) => {
    const from = points[Math.max(0, i - 1)];
    const to = points[Math.min(i + 1, points.length - 1)];
    const tangent = to.map((v, k) => v - from[k]);
    for (const side of [0, 1]) {
      mesh.position.push(cm(p));
      mesh.normal.push(tangent);
      mesh.uv.push([side, i / (points.length - 1)]);
    }
    const at = i * 2;
    if (i > 0) mesh.indices.push(at - 2, at - 1, at + 1, at - 2, at + 1, at);
  });
  return mesh;
}

function motes(points, count, seed) {
  const mesh = emptyMesh();
  mesh.hasUv1 = true;
  const random = () => {
    seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0;
    return seed / 4294967296;
  };
  for (let i = 0; i < count; ++i) {
    const t = random() * (points.length - 1);
    const at = Math.floor(t);
    const p = points[at].map((v, k) => lerp(v, points[at + 1][k], t - at));
    p[0] += lerp(-0.03, 0.03, random());
    p[1] += lerp(-0.015, 0.015, random());
    const phase = random();
    for (const corner of [[0, 1], [1, 1], [1, 0], [0, 0]]) {
      mesh.position.push(cm(p));
      mesh.normal.push([0, 0, 1]);
      mesh.uv.push(corner);
      mesh.uv1.push([phase, 0]);
    }
    const start = i * 4;
    mesh.indices.push(start, start + 1, start + 2, start, start + 2, start + 3);
  }
  return mesh;
}

const apply = (matrix, point, w) => matrix.slice(0, 3).map(row =>
  row[0] * point[0] + row[1] * point[1] + row[2] * point[2] + row[3] * w);
const basis = [ [1, 0, 0], [0, 1, 0], [0, 0, 1] ];
function affine(origin, direction) {
  const columns = basis.map(direction);
  return [...origin.map((v, row) => [...columns.map(col => tidy(col[row])), tidy(v)]), [0, 0, 0, 1]];
}

function buildJadeVfx({ jade, work, output, id, point, direction, descriptorPath }) {
  const texture = {
    edge: 'Champs24_Melee_EdgeShape_TFX.png', topo: 'Champs24_TopoGrayB_TFX.png',
    jelly: 'Champs2024_Melee_JellyMaskGrad_TFX.png', shine: 'T_Motorbike_Melee_Shine_D_2.png',
    grad: '00_Grad2x2_Grayscale.png', lead: 'Lead_Gradient.png',
    beam: 'AlphaGrad_CenterBeam.png', glow: 'Glow.png'
  };
  const textures = {};
  const fxFile = name => path.join(work, 'fx_textures', name);
  const mask = (key, fields) => {
    const name = id + '-' + key + '-orm.png';
    textures[name] = { file: fxFile(texture[key]), channel: 'r' };
    return { texture: name, ...fields };
  };
  const lut = (key, source) => {
    const name = id + '-' + key + '.png';
    textures[name] = { pixels: greenRamp(source && readPng(fxFile(source))) };
    return name;
  };
  const jellyLut = lut('green-ramp');
  const laserLut = lut('laser-ramp', 'LUT_Champions2024_TEX.png');
  const highlightLut = lut('highlight-ramp', 'LUT_EdgeTest_TEX.png');
  const edge = (u, start, end) => ({
    additive: true, fadeWithLife: false, color: energy(20),
    layers: [mask('edge', { scale: [u, 1], center: false, offset: [start, 0],
      ageScroll: [tidy(end - start), 0], power: 1.4, clip: true })]
  });
  const jelly = (u, topo) => ({
    color: { lut: jellyLut, rampFloor: false, rampLayer: 2, rampAgeScroll: 2 },
    layers: [
      mask('shine', { scale: [u, 1], center: false }),
      mask('jelly', { scale: [u, 1], center: false, offset: [1.047619, 0],
        ageScroll: [-2.2, 0], clamp: true }),
      mask('topo', { scale: [topo, 1.25], center: false, ageScroll: [-1, 0.5] })
    ]
  });
  const glow = (extent, color) => ({
    type: 'sprite', extent: [extent, extent], additive: true, color,
    layers: [mask('glow', { clip: true })]
  });
  const materials = {
    FX_Edge: edge(1, 0.65, -1),
    FX_Edge_Half: edge(0.5, 1, -0.75),
    FX_Jelly: jelly(1, 1.75),
    FX_JellyB: jelly(4, 1),
    FX_EdgeHighlight: { additive: true, fadeWithLife: false,
      color: { rgb: [20, 20, 20], lut: highlightLut, rampFloor: false, rampLayer: 1 },
      layers: [mask('lead', { power: 1.585, clamp: true }), mask('grad', { power: 1.257, clamp: true })] }
  };
  const points = jade.anchors.laserCentreLine;
  const weaponFrame = jade.swordMeshToBladeRoot;
  const weaponOrigin = p => point(apply(weaponFrame, p, 1));
  const weaponDirection = v => direction(apply(weaponFrame, v, 0));
  const [x, y, z] = basis.map(v => apply(weaponFrame, v, 0));
  const scale = Math.hypot(...x);
  const origin = apply(weaponFrame, [0, 0, 0], 1);
  const inverse = [cross(y, z), cross(z, x), cross(x, y)];
  const determinant = dot(x, inverse[0]);
  assert(determinant > 0);
  const toWeapon = p => inverse.map(row => dot(row, p.map((v, i) => v - origin[i])) / determinant);
  // Billboard extents and camera lift are authored in the scaled weapon frame.
  const extent = n => tidy(n * scale);
  const meshes = { laser: { mesh: ribbon(points) },
    motes: { mesh: motes(points.map(toWeapon), 40, 7) } };
  const rootMatrix = affine(point([0, 0, 0]), direction);
  const idle = { bone: 'Root', on: ['idle'] };
  const gem = point(jade.anchors.gemCentre);
  const gemHead = point(jade.floats.find(f => f.bone === 'Float_2').head);
  const effects = {
    laser: { ...idle, type: 'mesh', mesh: 'laser', matrix: rootMatrix, ribbon: [extent(1.25), extent(1.2)],
      color: { lut: laserLut, rampFloor: false, rampAlongMesh: true },
      layers: [mask('beam', { clamp: true })] },
    'tip-glow': { ...idle, ...glow(extent(4), energy(10.5)),
      location: ue(point(jade.anchors.tipGlowBladeRoot)).map(tidy) },
    'gem-halo': { ...idle, ...glow(extent(10), [0.15, 0.45, 1]), bone: 'Float_2',
      location: ue(gem.map((v, i) => v - gemHead[i])).map(tidy),
      pulse: [0.5, 0.8 * 0.535, 0.8 * 0.235] },
    motes: { ...idle, type: 'mesh', mesh: 'motes',
      matrix: affine(weaponOrigin([0, 0, 0]), weaponDirection), color: energy(2),
      additive: true, extent: [extent(1.6), extent(1.6)], moteLoop: 2, moteOffset: [1.2, 0.6, 6] }
  };
  for (const row of jade.swipes) {
    const [group] = /^FX_(Equip|Inspect|Attack1|Alt)_/.exec(row.name).slice(1);
    const event = { Equip: 'equip', Inspect: 'inspect', Attack1: 'fire', Alt: 'heavyFire' }[group];
    const clip = { Equip: 'equip', Inspect: 'inspect', Attack1: 'attack1', Alt: 'attackAlt' }[group];
    const arms = row.attach.startsWith('arms ');
    const bone = row.attach.includes('CameraSocket') ? 'CameraSocket' : 'Root';
    const delay = tidy((row.startFrame - jade.clipStarts[clip]) / 30);
    const lifetime = tidy((row.endFrame - row.startFrame) / 30);
    assert(delay >= 0 && lifetime > 0);
    const timing = { on: [event], delay, lifetime };
    if (group === 'Attack1') timing.primaryOnly = true;
    const localOrigin = apply(row.matrix, [0, 0, 0], 1);
    if (row.material === 'FX_Lightglow') {
      effects[row.name] = { ...timing, ...glow(extent(40), energy(20)), bone,
        fadeWithLife: false, location: ue(weaponOrigin(localOrigin)).map(tidy),
        scaleCurve: [[0, 0], [1 / 3, 1.5], [2 / 3, 0.8], [1, 1]] };
      continue;
    }
    const mesh = path.basename(row.mesh, '.glb');
    meshes[mesh] = { file: path.join(work, row.mesh) };
    const matrix = arms ? affine(cm(localOrigin), v => apply(row.matrix, v, 0))
      : affine(weaponOrigin(localOrigin), v => weaponDirection(apply(row.matrix, v, 0)));
    assert(materials[row.material], row.material);
    effects[row.name] = { type: 'mesh', bone, ...(arms ? { arms } : {}), mesh, matrix,
      ...timing, ...materials[row.material] };
  }
  assert.equal(Object.keys(effects).length, 4 + jade.swipes.length);
  effects['jade-emission'] = {
    type: 'material', group: 'M_Jade', base: 0.3, idleGain: 2.5, inspectGain: 4, smoothInspect: true
  };
  effects['gem-emission'] = { type: 'material', group: 'M_Ball', base: 2, idleGain: 3, inspectGain: 4 };
  effects['gold-emission'] = { type: 'material', group: 'M_Gold', base: 1.4 };
  const { peakAtFractionOfInspectClip, rampFraction } = jade.glow.inspect;
  const descriptor = { skin: id, idleBones: jade.floats.map(f => f.bone),
    materialMotion: { rise: [0.17, 0.27], fall: [0.3, 0.5], amplitude: [0.55, 1],
      gap: [0.13, 0.47], inspectWindow: [peakAtFractionOfInspectClip, rampFraction] },
    levels: { base: [], vfx: Object.keys(effects) }, effects };
  if (descriptorPath) {
    const formatted = JSON.stringify(descriptor, null, 2)
      .replace(/\[\n\s+(-?\d[^\[\]{}]*?)\n\s*\]/g,
        (_, values) => '[' + values.trim().replace(/\s+/g, ' ') + ']');
    fs.writeFileSync(descriptorPath, formatted + '\n');
  }
  build({ out: output, ids: [id], textures, meshes });
}

module.exports = { buildJadeVfx };
