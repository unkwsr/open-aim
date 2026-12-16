'use strict';
// Packs the meshes and textures that data/skins/prelude-chaos-vandal.vfx.json names into the
// per-skin files the viewmodel loader reads: <id>.vfx.json, <id>.vfx.bin and the effect textures
// (aim-viewmodel/prelude-chaos-vandal-vfx-*.png).
//
// Mask textures end in "-orm" because the importer decodes that suffix as linear data (not sRGB),
// and keep their mask in red (R/G for distortion, alpha/shading in R/G for muzzle). LUT and gradient textures
// are color.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const { readGlb, emptyMesh, addGlb } = require('./glb.cjs');
const { pack } = require('./glb.cjs');
const { readPng, encodePng } = require('./png.cjs');
const { convert } = require('./vfx-pack.cjs');
const { spawnSync } = require('node:child_process');

const prefix = 'prelude-chaos-vandal-vfx-';

// Pack name -> source texture stem and channels. 'ar' keeps alpha and emission in R/G.
const masks = {
  'rune-orm': ['DStone_MainRune_TFX', 'r'],
  'rune-v1-orm': ['Z_FireShapeTile_TFX-1', 'r'],
  'rune-v2-orm': ['Z_FireShapeTile_TFX-2', 'r'],
  'xclouds-orm': ['XClouds_TEX', 'rg'],
  'fireshape-orm': ['Z_FireShapeTile_TFX', 'r'],
  'elecbeam-orm': ['ElecBeamHardEdgeA_TEX', 'r'],
  'dissolve-orm': ['Wraith_Dissolve_Strip', 'r'],
  'gradient5-orm': ['Gradient5_VFX', 'r'],
  'mflash-orm': ['DStone_MFlash_TFX', 'ar'],
  'circle-orm': ['T_Mask_Circle_01', 'r'],
  'gradient42-orm': ['00_Gradient_4x2', 'r']
};
const colors = {
  'lut-v2-ads': 'Equippables/Guns/SubMachineGuns/Vector/DemonStone/VFX/Chromas/v2/' +
    'greenYellowAlt/LUT_DStonev2_GreenYellow_TEX',
  'lut-v2-beam': 'LUT_DStonev2_GreenYellow_TEX4',
  'lut-v2-tips': 'LUT_DStonev2_GreenYellow_TEX3',
  'lut-v2-dome': 'LUT_DStonev2_GreenYellow_TEX',
  'lut-v2-main': 'LUT_DStonev2_GreenYellow_TEX2',
  'lut-v3-beam': 'LUT_DStonev2_BlueSpectrum_TEX_02',
  'lut-v3-tips': 'LUT_DStonev2_BlueSpectrum_TEX_03',
  'lut-v3-main': 'LUT_DStonev2_BlueSpectrum_TEX',
  'lut-v3-mflash': 'LUT_DStonev2_BlueSpectrum_TEX_04',
  'lut-v3-rays': 'LUT_DStonev2_BlueSpectrum_TEX_03',
  iridescence: 'DStone_VFX_Iridescence_Grad3'
};
const meshes = {
  orb: 'Orb_SM', turbine: 'Demonstone_AK_TurbineVFX_SM', godrays: 'Demonstone_Logo_Godrays_SM',
  fakelight: 'Demonstone_Logo_Fakelight_SM', dome: 'DStone_DomePlanarUV_Optimized_STAT',
  geosprite: 'GeoSprite'
};

function find(dir, name) {
  for (const entry of fs.readdirSync(dir, { withFileTypes: true }).sort((a, b) => a.name < b.name ? -1 : 1)) {
    const full = path.join(dir, entry.name);
    if (entry.isDirectory()) {
      const found = find(full, name);
      if (found) return found;
    } else if (entry.name === name) return full;
  }
  return null;
}

// Packed layout: positions, normals and uvs as float32, then (only when the source glb carried
// _UE_COLOR_0) one RGBA8 vertex color per vertex, then 16 bit indices. The renderer multiplies
// opacity by the vertex color alpha; a mesh without the attribute reads as 1.
function packStatic(mesh) {
  const verts = mesh.position.length;
  assert(verts < 65536);
  const parts = [];
  for (const [key, width] of [['position', 3], ['normal', 3], ['uv', 2]]) {
    const b = Buffer.alloc(verts * width * 4);
    mesh[key].forEach((row, i) => row.forEach((v, j) => b.writeFloatLE(v, (i * width + j) * 4)));
    parts.push(b);
  }
  const meta = { verts, tris: mesh.indices.length / 3 };
  if (mesh.hasColor) {
    const b = Buffer.alloc(verts * 4);
    mesh.color.forEach((row, i) => row.forEach((v, j) => {
      assert(Number.isInteger(v) && v >= 0 && v <= 255, 'Invalid vertex color ' + v);
      b[i * 4 + j] = v;
    }));
    parts.push(b);
    meta.color = true;
  }
  if (mesh.hasUv1) {
    const b = Buffer.alloc(verts * 8);
    mesh.uv1.forEach((row, i) => row.forEach((v, j) => b.writeFloatLE(v, (i * 2 + j) * 4)));
    parts.push(b);
    meta.uv1 = true;
  }
  const indices = Buffer.alloc(mesh.indices.length * 2);
  mesh.indices.forEach((v, i) => indices.writeUInt16LE(v, i * 2));
  parts.push(indices);
  return { blob: Buffer.concat(parts), meta };
}

function radial() {
  const size = 128;
  const rgba = Buffer.alloc(size * size * 4);
  for (let y = 0; y < size; y++) {
    for (let x = 0; x < size; x++) {
      const d = Math.hypot(x + 0.5 - size / 2, y + 0.5 - size / 2) / (size / 2);
      const v = Math.round(255 * Math.pow(Math.max(0, 1 - d), 2));
      rgba.set([v, v, v, 255], (y * size + x) * 4);
    }
  }
  return encodePng({ width: size, height: size, rgba });
}

function build({ work, out, ids, descriptor }) {
  const actorx = path.join(work, 'actorx');
  const gltf = path.join(work, 'gltf');
  const dir = path.join(out, 'aim-viewmodel');
  const wanted = new Set();
  const wantedMeshes = new Set();
  const collect = block => {
    for (const layer of block.layers ?? []) wanted.add(layer.texture);
    if (block.distort?.texture) wanted.add(block.distort.texture);
  };
  for (const effect of Object.values(descriptor.effects)) {
    collect(effect);
    for (const override of Object.values(effect.chroma ?? {})) collect(override);
    const colorSpecs = effect.color.rgb || Array.isArray(effect.color) ? [effect.color] : Object.values(effect.color);
    for (const spec of colorSpecs) {
      if (spec.lut) wanted.add(spec.lut);
      if (spec.gradient) wanted.add(spec.gradient);
    }
    if (effect.mesh) wantedMeshes.add(effect.mesh);
  }
  const textures = [...wanted].filter(Boolean).sort();
  // Effects merged from tools/skins/fx-translate.cjs (merge-generated-fx.cjs) name textures and
  // meshes this file has no table for; the translator resolves those from the extraction.
  let translated;
  const translation = () => {
    if (translated) return translated;
    // The asset index only supplies the skin root and codename; fall back to the known values
    // when tools/asset_index is not set up.
    const assetdb = path.join(__dirname, '../../asset_index/assetdb.py');
    let skin = { root: '/Game/Equippables/Guns/Rifles/AK/DemonStone', codename: 'DemonStone' };
    const index = path.join(work, '../../index/valorant.sqlite');
    if (fs.existsSync(assetdb) && fs.existsSync(index)) {
      const lookup = spawnSync('python', [assetdb, '--json', 'skin', 'Prelude', 'to', 'Chaos', 'Vandal'],
        { encoding: 'utf8' });
      assert.equal(lookup.status, 0, lookup.stderr || 'assetdb skin lookup failed');
      skin = JSON.parse(lookup.stdout);
    }
    translated = require('./fx-translate.cjs').translate({
      work, family: 'prelude-chaos-vandal', root: skin.root, codename: skin.codename,
      variants: [{ id: 'standard', folder: '' }, { id: 'green', folder: 'v1' },
        { id: 'white', folder: 'v2' }, { id: 'blue', folder: 'v3' }],
      prefix, includeGeneric: false
    });
    return translated;
  };
  for (const name of textures) {
    assert(name.startsWith(prefix) && name.endsWith('.png'), 'Bad effect texture name ' + name);
    const key = name.slice(prefix.length, -4);
    let bytes;
    if (key === 'radial-orm') bytes = radial();
    else if (key === 'ads-reticle-orm') {
      // VFX samples R in linear space. The source RGBA PNG already carries the mask in R.
      bytes = fs.readFileSync(path.join(out, 'ui/ads/demonstone/DStone_Reticle_TFX.png'));
    }
    else if (masks[key]) {
      const [stem, channel] = masks[key];
      const source = readPng(find(actorx, stem + '.png') ?? assert.fail('Missing texture ' + stem));
      const rgba = Buffer.alloc(source.rgba.length);
      if (channel === 'ar') {
        for (let i = 0; i < rgba.length; i += 4) rgba.set([source.rgba[i + 3], source.rgba[i], 0, 255], i);
      } else if (channel === 'rg') {
        for (let i = 0; i < rgba.length; i += 4) rgba.set([source.rgba[i], source.rgba[i + 1], 0, 255], i);
      } else {
        const at = { r: 0, g: 1, b: 2, a: 3 }[channel];
        for (let i = 0; i < rgba.length; i += 4) rgba.set([source.rgba[i + at], source.rgba[i + at], source.rgba[i + at], 255], i);
      }
      bytes = encodePng({ width: source.width, height: source.height, rgba });
    } else if (colors[key]) {
      const source = colors[key] + '.png';
      const file = source.includes('/') ? path.join(actorx, 'ShooterGame/Content', source)
        : find(actorx, source);
      bytes = fs.readFileSync(file ?? assert.fail('Missing texture ' + source));
    } else if (translation().textures[name]) {
      const source = translation().textures[name];
      bytes = convert(source.file, source.channel || 'r');
    } else assert.fail('No source for effect texture ' + name);
    fs.writeFileSync(path.join(dir, name), bytes);
  }

  const entries = [];
  const table = {};
  for (const name of [...wantedMeshes].sort()) {
    const mesh = emptyMesh();
    if (meshes[name]) {
      addGlb(mesh, readGlb(find(gltf, meshes[name] + '.glb') ?? assert.fail('Missing mesh ' + meshes[name])), ['Root'], () => 0);
    } else {
      const source = translation().meshes[name] ?? assert.fail('No source for effect mesh ' + name);
      addGlb(mesh, readGlb(source.file), source.bones || ['Root'], () => 0);
    }
    const packed = packStatic(mesh);
    table[name] = packed.meta;
    entries.push([name + '.mesh', packed.blob]);
  }
  const binary = pack(entries);
  for (const id of ids) {
    fs.writeFileSync(path.join(dir, id + '.vfx.json'), JSON.stringify({ meshes: table, offsets: binary.offsets, textures }));
    fs.writeFileSync(path.join(dir, id + '.vfx.bin'), binary.bytes);
  }
  return { textures, meshes: Object.keys(table) };
}

module.exports = { build };
