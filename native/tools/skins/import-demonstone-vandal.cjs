'use strict';
// Builds the Prelude to Chaos Vandal (VALORANT internal name DemonStone, weapon AK) and its three
// chromas as openVaim-format viewmodel files, in the same layout upstream's skin importers write
// (tools/import-kuronami-vandal.cjs, import-kuronami-vandal-chromas.cjs, import-gaia-vandal-blue.cjs
// @f74986c): <id>.json + .bin, <id>.equip.json + .bin, textures, and media/<family>/ sounds.
//
// Input: the headless extraction written by tools/skins/extract-demonstone.ps1
//   <work>/actorx  textures, material json, psk and psa      <work>/gltf   glb meshes
//   <work>/sounds  Wwise events as wem
// Output: <out>/aim-viewmodel/*, <out>/media/<family>/*, <out>/aim-ui/collection/*,
// and <out>/ui/ads/demonstone/* (the git-ignored AIMVAL_ASSETS layer).
// Riot-derived files never go anywhere else. The script is deterministic: a rerun rewrites
// byte-identical files.
//
// Usage: node tools/skins/import-demonstone-vandal.cjs [--work dir] [--out dir] [--upstream dir]
//        [--skip-sounds] [--sounds-only] [--ui-only]
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const { readPsa, readPskBones } = require('./lib/actorx.cjs');
const { readGlb, emptyMesh, addGlb, packMesh, pack } = require('./lib/glb.cjs');
const { validatePair, validateEquip } = require('./lib/viewmodel-pack.cjs');
const { readPng, encodePng } = require('./lib/png.cjs');
const sounds = require('./lib/demonstone-sounds.cjs');
const effects = require('./lib/demonstone-vfx.cjs');

const repo = path.resolve(__dirname, '../..');
// The checkout this script lives in: the launcher and the extractor defaults both start here.
const mainRepo = repo;

function option(name, fallback) {
  const at = process.argv.indexOf('--' + name);
  return at >= 0 ? process.argv[at + 1] : fallback;
}
const out = path.resolve(option('out', process.env.AIMVAL_ASSETS || path.join(mainRepo, 'assets-local')));
const work = path.resolve(option('work', path.join(out, '_work/demonstone')));
const upstream = path.resolve(option('upstream', process.env.AIMVAL_UPSTREAM ||
  path.join(mainRepo, '.upstream/open-aim')));
const viewmodels = path.join(upstream, 'app/site/aim-viewmodel');
const outModels = path.join(out, 'aim-viewmodel');

const family = 'prelude-chaos-vandal';
const content = 'ShooterGame/Content/Equippables';
const akDir = content + '/Guns/Rifles/AK/DemonStone';
const decalDir = content + '/_Core/Materials/SpecialMaterials/Demonstone';

// Chroma ids follow the display names in the game data: Variant 1 Green is the iridescent v1
// folder, Variant 2 White is v2, Variant 3 Blue is v3.
const chromas = [
  { id: 'standard', label: 'Standard', folder: '', swatch: '#fb2d1f' },
  { id: 'green', label: 'Variant 1 Green', folder: 'v1', swatch: '#36e07a' },
  { id: 'white', label: 'Variant 2 White', folder: 'v2', swatch: '#e6f2c8' },
  { id: 'blue', label: 'Variant 3 Blue', folder: 'v3', swatch: '#4a5cf0' }
];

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
function need(dir, name) {
  const found = find(dir, name);
  assert(found, 'Missing extracted file ' + name + ' under ' + dir + '. Run tools/skins/extract-demonstone.ps1.');
  return found;
}
const readJson = file => JSON.parse(fs.readFileSync(file, 'utf8'));

function importUi() {
  const stage = path.join(work, 'actorx', 'ShooterGame/Content');
  const collection = 'UI/Screens/OutOfGame/MainMenu/Collection/Assets/Large';
  const optic = 'Equippables/Guns/Attachments/RedDot/DemonStone/VFX';
  const cards = chromas.map(({ id, folder }) => [
    collection + `/Vandal_DemonStone_${folder || 'Level1-2'}_SideView_DisplayIcon.png`,
    `aim-ui/collection/vandal--${family}-${id}.png`
  ]);
  for (const [source, target] of [
    ...cards,
    [optic + '/DStone_Reticle_TFX.png', 'ui/ads/demonstone/DStone_Reticle_TFX.png']
  ]) {
    const destination = path.join(out, target);
    fs.mkdirSync(path.dirname(destination), { recursive: true });
    fs.copyFileSync(path.join(stage, source), destination);
  }
}

// ---------- materials ----------
function materialInstance(relative) {
  const json = readJson(path.join(work, 'actorx', content, relative + '.json'));
  const texture = (...keys) => {
    for (const key of keys) {
      const ref = json.Textures?.[key]?.ObjectPath;
      if (ref) {
        const file = path.join(work, 'actorx', 'ShooterGame/Content', ref.replace(/^\/Game\//, '').replace(/\.\d+$/, '') + '.png');
        assert(fs.existsSync(file), 'Texture not extracted: ' + file);
        return file;
      }
    }
    throw new Error('No texture ' + keys + ' in ' + relative);
  };
  const color = key => {
    const c = json.Colors?.[key];
    return c ? [c.R, c.G, c.B] : null;
  };
  return { json, texture, color, scalar: key => json.Scalars?.[key] };
}

function resample(png, width, height) {
  if (png.width === width && png.height === height) return png;
  const rgba = Buffer.alloc(width * height * 4);
  for (let y = 0; y < height; y++) {
    const sy = Math.min(png.height - 1, Math.floor((y + 0.5) * png.height / height));
    for (let x = 0; x < width; x++) {
      const sx = Math.min(png.width - 1, Math.floor((x + 0.5) * png.width / width));
      png.rgba.copy(rgba, (y * width + x) * 4, (sy * png.width + sx) * 4, (sy * png.width + sx) * 4 + 4);
    }
  }
  return { width, height, rgba };
}

function channelStats(pixels, channel) {
  let max = 0;
  for (let i = channel; i < pixels.length; i += 4) max = Math.max(max, pixels[i]);
  return max;
}

// Packs DF, NM, MRS and AEM into the four textures the renderer reads:
//   color (DF), normal (NM, DirectX green handled by normalScaleY -1),
//   orm (R occlusion from AEM.R, G roughness and B metalness from MRS.G and MRS.R),
//   emissive-orm (linear AEM.G mask, multiplied by the .blend Emissive Color * Intensity).
function buildBody(mi, prefix, report, glows = true) {
  const df = readPng(mi.texture('Albedo', 'PM_Diffuse'));
  const fit = png => resample(png, df.width, df.height);
  // An instance can pair maps of different sizes (the v2 red dot uses the 512 standard AEM with
  // 2048 maps); they share one UV set, so the smaller one is sampled up to the diffuse size.
  const nm = fit(readPng(mi.texture('Normal', 'PM_Normals')));
  const mrs = fit(readPng(mi.texture('MRS', 'PM_SpecularMasks')));
  const aem = fit(readPng(mi.texture('AEM')));
  const size = df.width * df.height * 4;
  const color = Buffer.from(df.rgba);
  const orm = Buffer.alloc(size);
  const glow = Buffer.alloc(size);
  const useAem = glows && channelStats(aem.rgba, 1) > 8;
  for (let i = 0; i < size; i += 4) {
    color[i + 3] = 255;
    orm[i] = aem.rgba[i];
    orm[i + 1] = mrs.rgba[i + 1];
    orm[i + 2] = mrs.rgba[i];
    orm[i + 3] = 255;
    const m = useAem ? aem.rgba[i + 1] : 0;
    glow[i] = m;
    glow[i + 1] = m;
    glow[i + 2] = m;
    glow[i + 3] = 255;
  }
  report.push(prefix + ' emissive mask from ' + (useAem ? 'AEM.G' : 'none (zero in .blend/AEM.G)'));
  const dims = { width: df.width, height: df.height };
  return {
    color: encodePng({ ...dims, rgba: color }),
    normal: encodePng({ ...dims, rgba: nm.rgba }),
    orm: encodePng({ ...dims, rgba: orm }),
    'emissive-orm': encodePng({ ...dims, rgba: glow })
  };
}

function srgbByte(linear) {
  const c = Math.min(1, Math.max(0, linear));
  const v = c <= 0.0031308 ? 12.92 * c : 1.055 * Math.pow(c, 1 / 2.4) - 0.055;
  return Math.round(v * 255);
}

// Material values from PreludeToChaos_Vandal.blend (source of truth for all 4 chromas).
const blendMaterials = {
  standard: {
    bodyEmit: [0.984 * 0.72, 0.127 * 0.72, 0.082 * 0.72],
    glowEmit: [1 * 1.2, 0.11125 * 1.2, 0.07125 * 1.2],
    decal: { base: [0.4, 0.4, 0.4], c1: [0.368, 0.368, 0.368], c2: [0.4, 0.4, 0.4], c3: [0.4, 0.4, 0.4] }
  },
  green: {
    bodyEmit: [0.1, 0.1, 0.1],
    glowEmit: [0.71 * 2.7, 0.01 * 2.7, 1 * 2.7],
    decal: { base: [0.703, 0.703, 0.703], c1: [0.651, 0.275, 0.08], c2: [0.4, 0.4, 0.4], c3: [0.4, 0.4, 0.4] }
  },
  white: {
    bodyEmit: [0.51 * 0.3, 0.024 * 0.3, 0.169 * 0.3],
    glowEmit: [0.4235 * 0.84, 1 * 0.84, 0.0265 * 0.84],
    decal: { base: [0.389, 0.389, 0.389], c1: [0.385, 0.235, 0], c2: [0.4, 0.423, 0.08], c3: [0.352, 0, 1] }
  },
  blue: {
    bodyEmit: [0.281 * 0.9, 0.281 * 0.9, 0.948 * 0.9],
    glowEmit: [0.005 * 12, 0.005 * 12, 1 * 12],
    decal: { base: [0.536, 0.536, 0.536], c1: [0.413, 0.082, 0.026], c2: [0.4, 0.4, 0.4], c3: [0.4, 0.4, 0.4] }
  }
};

// ---------- clips ----------
function convert(file, skeleton, label) {
  const source = readPsa(file);
  const indices = new Map(source.bones.map((bone, i) => [bone.name, i]));
  const map = skeleton.names.map((bone, i) => {
    const from = indices.get(bone);
    assert(from !== undefined, label + ' is missing bone ' + bone);
    assert.equal(source.bones[source.bones[from].parent]?.name, skeleton.names[skeleton.parents[i]], bone);
    return from;
  });
  const data = new Float32Array(source.frames * map.length * 10);
  for (let frame = 0; frame < source.frames; frame++) {
    for (let i = 0; i < map.length; i++) {
      const at = (frame * source.bones.length + map[i]) * 10;
      data.set(source.values.subarray(at, at + 10), (frame * map.length + i) * 10);
    }
  }
  const dot = [0, 1, 2, 3].reduce((s, k) => s + data[3 + k] * skeleton.q[k], 0);
  assert(Math.abs(dot) > 0.9999, label + ' uses a different scene-root basis');
  assert(data.every(Number.isFinite), label + ' has invalid keys');
  return {
    source, data,
    spec: {
      source: path.basename(file, '.psa'), frames: source.frames, duration: +(source.frames / source.rate).toFixed(6),
      format: 'trs32', bones: map.map((_, i) => i), hold: []
    },
    bytes: Buffer.from(data.buffer)
  };
}

function skeletonOf(bones) {
  return {
    names: bones.map(b => b.name), parents: bones.map(b => b.parent),
    t: bones.flatMap(b => b.t), q: bones.flatMap(b => b.q)
  };
}

function worldOf(skeleton) {
  const mul = (a, b) => [a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1],
    a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
    a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3],
    a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]];
  const rotate = ([x, y, z, w], v) => {
    const t = [2 * (y * v[2] - z * v[1]), 2 * (z * v[0] - x * v[2]), 2 * (x * v[1] - y * v[0])];
    return [v[0] + w * t[0] + (y * t[2] - z * t[1]), v[1] + w * t[1] + (z * t[0] - x * t[2]),
      v[2] + w * t[2] + (x * t[1] - y * t[0])];
  };
  const world = [];
  skeleton.names.forEach((_, i) => {
    const t = skeleton.t.slice(i * 3, i * 3 + 3);
    const q = skeleton.q.slice(i * 4, i * 4 + 4);
    const p = skeleton.parents[i];
    if (p < 0) world.push({ t, q });
    else world.push({ t: rotate(world[p].q, t).map((v, k) => v + world[p].t[k]), q: mul(world[p].q, q) });
  });
  return world;
}

// Moves a mesh authored in a bone's own frame into model space by that bone's bind transform.
function placeOnBone(mesh, bone) {
  const rotate = ([x, y, z, w], v) => {
    const t = [2 * (y * v[2] - z * v[1]), 2 * (z * v[0] - x * v[2]), 2 * (x * v[1] - y * v[0])];
    return [v[0] + w * t[0] + (y * t[2] - z * t[1]), v[1] + w * t[1] + (z * t[0] - x * t[2]),
      v[2] + w * t[2] + (x * t[1] - y * t[0])];
  };
  mesh.position = mesh.position.map(p => rotate(bone.q, p).map((v, k) => v + bone.t[k]));
  mesh.normal = mesh.normal.map(n => rotate(bone.q, n));
}

function buildViewmodels(report) {
  const template = readJson(path.join(viewmodels, 'default-vandal.json'));
  const templateBin = fs.readFileSync(path.join(viewmodels, 'default-vandal.bin'));
  const block = key => {
    const [at, size] = template.offsets[key];
    return templateBin.subarray(at, at + size);
  };
  const actorx = path.join(work, 'actorx');
  const gltf = path.join(work, 'gltf');

  // Skeleton and gun mesh (Lv3, the full model).
  const bones = readPskBones(need(actorx, 'GN_AK_DemonStone_Lv3_Skelmesh.psk'));
  const skeleton = skeletonOf(bones);
  const gunMaterials = new Map([['AK_DemonStone_v1_MI', 0], ['Demonstone_Emissive_v1_MI', 1],
    ['1P_Demonstone_Decals_v1_MI', 2]]);
  const gunMesh = emptyMesh();
  addGlb(gunMesh, readGlb(need(gltf, 'GN_AK_DemonStone_Lv3_Skelmesh.glb')), skeleton.names, gunMaterials);
  const gun = packMesh(gunMesh, skeleton.names.length);

  // Magazine: a static mesh bound to Magazine_Main. The spare is the same mesh moved to
  // Magazine_Extra (checked against upstream's stock Vandal: same world offset).
  const main = skeleton.names.indexOf('Magazine_Main');
  const extra = skeleton.names.indexOf('Magazine_Extra');
  assert(main > 0 && extra > 0);
  const magMaterials = new Map([['AK_DemonStone_Magazine_v1_MI', 0], ['Demonstone_Emissive_v1_MI', 1],
    ['1P_Demonstone_Decals_v1_MI', 2]]);
  const magMesh = emptyMesh();
  addGlb(magMesh, readGlb(need(gltf, 'GN_AK_Magazine_DemonStone_Staticmesh.glb')), skeleton.names, magMaterials);
  const spareMesh = JSON.parse(JSON.stringify(magMesh));
  const world = worldOf(skeleton);
  const shift = world[extra].t.map((v, k) => v - world[main].t[k]);
  magMesh.joints = magMesh.joints.map(() => [main, 0, 0, 0]);
  spareMesh.joints = spareMesh.joints.map(() => [extra, 0, 0, 0]);
  spareMesh.position = spareMesh.position.map(p => p.map((v, k) => v + shift[k]));
  placeOnBone(magMesh, world[main]);
  placeOnBone(spareMesh, world[main]);
  const magazine = packMesh(magMesh, skeleton.names.length);
  const spare = packMesh(spareMesh, skeleton.names.length);

  // Red dot: a static mesh attached to the Reflex bone, on the top rail.
  const reflex = skeleton.names.indexOf('Reflex');
  assert(reflex > 0, 'The gun skeleton has no Reflex bone');
  const dotMesh = emptyMesh();
  addGlb(dotMesh, readGlb(need(gltf, 'GN_RedDot_DemonStone_Staticmesh.glb')), skeleton.names,
    new Map([['RedDot_DemonStone_MI', 0], ['Demonstone_Emissive_MI', 1], ['1P_Demonstone_Decals_MI', 2]]));
  dotMesh.joints = dotMesh.joints.map(() => [reflex, 0, 0, 0]);
  placeOnBone(dotMesh, world[reflex]);
  const redDot = packMesh(dotMesh, skeleton.names.length);

  // Clips.
  const clip = name => convert(need(actorx, name + '.psa'), skeleton, name);
  const armsClip = name => convert(need(actorx, name + '.psa'), template.arms.skeleton, name);
  const equipArms = armsClip('FP_Core_AK_DemonStone_Equip');
  const equipGun = clip('GN_Core_AK_DemonStone_Equip_Cosmetic');
  const reloadArms = armsClip('FP_Core_AK_DemonStone_Reload');
  const reloadGun = clip('GN_Core_AK_DemonStone_Reload_Cosmetic');
  const inspectArms = armsClip('FP_Core_AK_DemonStone_Inspect');
  const inspectGun = clip('GN_Core_AK_DemonStone_Inspect_Cosmetic');
  const fireGun = clip('GN_Core_AK_DemonStone_Fire_Cosmetic');
  assert(Math.abs(equipArms.spec.duration - equipGun.spec.duration) < 0.002, 'equip clips differ in length');
  assert(Math.abs(reloadArms.spec.duration - reloadGun.spec.duration) < 0.002, 'reload clips differ in length');
  assert(Math.abs(inspectArms.spec.duration - inspectGun.spec.duration) < 0.002, 'inspect clips differ in length');

  // Idle: the pose clip for every bone, with the IdleAdd orb bob and turbine spin looped on top.
  // IdleAdd keys are already absolute in the export. Its scale 2.0 is dropped (brain notes).
  const idlePose = clip('GN_Core_AK_DemonStone_IdlePose_Cosmetic');
  const idleAdd = clip('GN_Core_AK_DemonStone_IdleAdd_Cosmetic');
  const n = skeleton.names.length;
  const idle = new Float32Array(idleAdd.spec.frames * n * 10);
  // The bones that move in IdleAdd (orb bob, turbine spin), found from the keys themselves.
  const animated = new Set();
  for (let i = 0; i < n; i++) {
    const first = idleAdd.data.subarray(i * 10, i * 10 + 7);
    for (let f = 1; f < idleAdd.spec.frames && !animated.has(skeleton.names[i]); f++) {
      const at = f * n * 10 + i * 10;
      if (first.some((v, k) => Math.abs(idleAdd.data[at + k] - v) > 1e-4)) animated.add(skeleton.names[i]);
    }
  }
  console.log('idle cosmetic bones: ' + [...animated].join(', '));
  assert(animated.size > 0, 'IdleAdd moves no bone');
  for (let f = 0; f < idleAdd.spec.frames; f++) {
    for (let i = 0; i < n; i++) {
      const from = animated.has(skeleton.names[i]) ? idleAdd.data : idlePose.data;
      const at = (animated.has(skeleton.names[i]) ? f : 0) * n * 10 + i * 10;
      const pose = Array.from(from.subarray(at, at + 10));
      pose[7] = pose[8] = pose[9] = 1;
      idle.set(pose, (f * n + i) * 10);
    }
  }
  const gunIdle = {
    spec: { source: 'GN_Core_AK_DemonStone_IdleAdd_Cosmetic', frames: idleAdd.spec.frames,
      duration: idleAdd.spec.duration, format: 'trs32', bones: skeleton.names.map((_, i) => i), hold: [] },
    bytes: Buffer.from(idle.buffer)
  };

  // Equip file.
  const equipPack = pack([['arms.anim', equipArms.bytes], ['gun.anim', equipGun.bytes]]);
  const equipManifest = {
    readySeconds: 1,
    arms: { ...equipArms.spec, rate: 1, blendOut: 0.1 },
    gun: { ...equipGun.spec, rate: 1, blendOut: 0.1 },
    offsets: equipPack.offsets
  };

  // Shared binary.
  const anims = {
    armsIdle: template.anims.armsIdle, armsFire: template.anims.armsFire, armsWalk: template.anims.armsWalk,
    gunFire: fireGun.spec, armsAds: template.anims.armsAds,
    armsReload: { ...reloadArms.spec, rig: 'arms' }, gunReload: { ...reloadGun.spec, rig: 'gun' },
    armsInspect: { ...inspectArms.spec, rig: 'arms' }, gunInspect: { ...inspectGun.spec, rig: 'gun' },
    gunIdle: { ...gunIdle.spec, rig: 'gun' }
  };
  anims.gunFire = { ...fireGun.spec, rig: 'gun' };
  const binary = pack([
    ['gun.mesh', gun.blob], ['arms.mesh', block('arms.mesh')],
    ['magazine.mesh', magazine.blob], ['magazineSpare.mesh', spare.blob], ['redDot.mesh', redDot.blob],
    ['armsIdle.anim', block('armsIdle.anim')], ['armsFire.anim', block('armsFire.anim')],
    ['armsWalk.anim', block('armsWalk.anim')], ['gunFire.anim', fireGun.bytes],
    ['armsAds.anim', block('armsAds.anim')], ['armsReload.anim', reloadArms.bytes],
    ['gunReload.anim', reloadGun.bytes], ['armsInspect.anim', inspectArms.bytes], ['gunInspect.anim', inspectGun.bytes],
    ['gunIdle.anim', gunIdle.bytes]
  ]);

  fs.mkdirSync(outModels, { recursive: true });
  const registry = [];
  for (const chroma of chromas) {
    const id = family + '-' + chroma.id;
    const v = chroma.folder;
    const bodyMi = materialInstance(v ? `Guns/Rifles/AK/DemonStone/Chromas/${v}/Materials/AK_DemonStone_${v}_MI`
      : 'Guns/Rifles/AK/DemonStone/Materials/AK_DemonStone_MI');
    const magMi = materialInstance(!v ? 'Guns/Rifles/AK/DemonStone/Materials/AK_DemonStone_Magazine_MI'
      : v === 'v3' ? 'Guns/Rifles/AK/DemonStone/Chromas/v3/Materials/AK_DemonStone_Mag_v3_MI'
        : `Guns/Rifles/AK/DemonStone/Chromas/${v}/Materials/AK_DemonStone_Magazine_${v}_MI`);
    const glowMi = materialInstance(v ? `_Core/Materials/SpecialMaterials/Demonstone/Chromas/Demonstone_Emissive_${v}_MI`
      : '_Core/Materials/SpecialMaterials/Demonstone/Demonstone_Emissive_MI');
    const decalMi = materialInstance(v ? `_Core/Materials/SpecialMaterials/Demonstone/Chromas/1P_Demonstone_Decals_${v}_MI`
      : '_Core/Materials/SpecialMaterials/Demonstone/1P_Demonstone_Decals_MI');

    // v1 uses the .blend iridescence sheen (LayerWeight Facing mapped to [0.77, 0.83]).
    const gradientRef = bodyMi.json.Textures?.['Iridescence Gradient'];
    const iridescent = !!gradientRef;
    const bm = blendMaterials[chroma.id];
    const dotMi = materialInstance(v ? `Guns/Attachments/RedDot/DemonStone/Chromas/${v}/Materials/RedDot_DemonStone_${v}_MI`
      : 'Guns/Attachments/RedDot/DemonStone/Materials/RedDot_DemonStone_MI');
    const body = buildBody(bodyMi, id + ' body', report, true);
    const dot = buildBody(dotMi, id + ' reddot', report, false);
    const mag = buildBody(magMi, id + ' magazine', report, false);
    const files = new Map();
    for (const [part, set] of [['body', body], ['magazine', mag], ['reddot', dot]]) {
      for (const [kind, bytes] of Object.entries(set)) files.set(`${id}-${part}-${kind}.png`, bytes);
    }
    // Decal graphic: Demonstone_Decals_DF is the opacity clip (> 0.3333) and
    // Demonstone_Decals_Color_Mask picks between Base Color and Color 01..03 from .blend.
    const decalPng = readPng(decalMi.texture('Demonstone_Decals_DF', 'Decal Texture'));
    const maskPng = resample(readPng(decalMi.texture('Decal Color Mask')), decalPng.width, decalPng.height);
    const decal = Buffer.alloc(decalPng.rgba.length);
    for (let i = 0; i < decal.length; i += 4) {
      const m = maskPng.rgba[i] / 255;
      const c = (m > 0.77647 && m < 0.83922) ? bm.decal.c1
        : (m > 0.47843 && m < 0.54118) ? bm.decal.c2
          : (m > 0.38039 && m < 0.44314) ? bm.decal.c3
            : bm.decal.base;
      decal.set([srgbByte(c[0]), srgbByte(c[1]), srgbByte(c[2]), decalPng.rgba[i]], i);
    }
    files.set(`${id}-decal-color.png`, encodePng({ width: decalPng.width, height: decalPng.height, rgba: decal }));
    if (iridescent) files.set(`${id}-iridgrad.png`, fs.readFileSync(bodyMi.texture('Iridescence Gradient')));
    for (const [name, bytes] of files) fs.writeFileSync(path.join(outModels, name), bytes);

    const emissive = bm.glowEmit.map(x => +x.toFixed(4));
    const maps = part => ({
      map: `${id}-${part}-color.png`, normalMap: `${id}-${part}-normal.png`,
      roughnessMap: `${id}-${part}-orm.png`, metalnessMap: `${id}-${part}-orm.png`,
      aoMap: `${id}-${part}-orm.png`, emissiveMap: `${id}-${part}-emissive-orm.png`,
      ...(iridescent && part === 'body' ? { iridescenceGradient: `${id}-iridgrad.png` } : {})
    });
    const iridescence = iridescent ? { mode: 2, minU: 0.77, maxU: 0.83, sheen: 0.03 } : null;
    const bodyMaterial = part => ({
      name: `${chroma.label} ${part}`, baseColorTexture: false, normalTexture: false, ormTexture: false,
      emissiveTexture: false, normalScale: 1, normalScaleY: -1, roughness: 1, metalness: 1,
      baseColorFactor: [1, 1, 1, 1],
      emissiveFactor: part === 'body' ? bm.bodyEmit.map(x => +x.toFixed(4)) : [0, 0, 0],
      alphaMode: 'OPAQUE', materialMaps: maps(part),
      ...(iridescence && part === 'body' ? { iridescence } : {})
    });
    const glowMaterial = {
      name: chroma.label + ' emissive', baseColorTexture: false, normalTexture: false, ormTexture: false,
      emissiveTexture: false, normalScale: 1, roughness: 1, metalness: 0,
      baseColorFactor: [0, 0, 0, 1], emissiveFactor: emissive, alphaMode: 'OPAQUE', materialMaps: {}
    };
    const decalMaterial = {
      name: chroma.label + ' decals', baseColorTexture: false, normalTexture: false, ormTexture: false,
      emissiveTexture: false, normalScale: 1, roughness: 0.2,
      metalness: 0.95, baseColorFactor: [1, 1, 1, 1],
      emissiveFactor: [0, 0, 0], alphaMode: 'MASK', alphaCutoff: 0.3333, doubleSided: true,
      materialMaps: { map: `${id}-decal-color.png` }
    };

    const manifest = {
      note: `Prelude to Chaos Vandal (DemonStone Lv3), ${chroma.label}. Arms, ADS and walk clips are the stock ` +
        'Vandal ones; equip, reload, inspect, fire and idle are the DemonStone cosmetic clips.',
      toViewQuat: template.toViewQuat, camera: template.camera, attach: template.attach,
      gun: { ...gun.meta, skeleton, texture: `${id}-body-color.png` },
      arms: template.arms, anims,
      magazine: { ...magazine.meta, texture: `${id}-magazine-color.png` },
      magazineSpare: { ...spare.meta, texture: `${id}-magazine-color.png` },
      redDot: { ...redDot.meta, texture: `${id}-reddot-color.png` },
      skin: { id, name: 'Prelude to Chaos Vandal (' + chroma.label + ')', family, chroma: chroma.id },
      skinMaterials: [bodyMaterial('body'), glowMaterial, decalMaterial],
      magazineMaterials: [bodyMaterial('magazine'), glowMaterial, decalMaterial],
      magazineSpareMaterials: [bodyMaterial('magazine'), glowMaterial, decalMaterial],
      redDotMaterials: [bodyMaterial('reddot'), glowMaterial, decalMaterial],
      offsets: binary.offsets
    };
    // The native loader exits on a mesh joint or clip bone outside the pack's own skeleton.
    // Fail here with the mesh and bone named instead of shipping a pack that kills the client.
    const problems = validatePair(manifest, binary.bytes);
    assert.equal(problems.length, 0, id + ': ' + problems.join('; '));
    const equipProblems = validateEquip(equipManifest, equipPack.bytes,
      template.arms.skeleton.names.length, skeleton.names.length);
    assert.equal(equipProblems.length, 0, id + ' equip: ' + equipProblems.join('; '));
    fs.writeFileSync(path.join(outModels, id + '.json'), JSON.stringify(manifest));
    fs.writeFileSync(path.join(outModels, id + '.bin'), binary.bytes);
    fs.writeFileSync(path.join(outModels, id + '.equip.json'), JSON.stringify(equipManifest));
    fs.writeFileSync(path.join(outModels, id + '.equip.bin'), equipPack.bytes);
    registry.push({ id, label: chroma.label, folder: v || 'standard', swatch: chroma.swatch,
      emissive: glowMi.color('Emissive Color') });
  }
  return registry;
}

// The registry in data/skins/registry.json is what the picker and the VFX loader read.
const registered = readJson(path.join(repo, 'data/skins/registry.json')).skins
  .find(skin => skin.family === family).variants.map(variant => variant.id);
assert.deepEqual(registered, chromas.map(chroma => family + '-' + chroma.id), 'registry.json is out of date');

const report = [];
const uiOnly = process.argv.includes('--ui-only');
const soundsOnly = process.argv.includes('--sounds-only');
assert(!(uiOnly && soundsOnly), '--ui-only and --sounds-only are mutually exclusive');
if (!soundsOnly) {
  importUi();
}
if (!uiOnly && !soundsOnly) {
  const registry = buildViewmodels(report);
  console.log('Built ' + registry.length + ' viewmodels in ' + outModels);
  const descriptor = readJson(path.join(repo, 'data/skins/' + family + '.vfx.json'));
  const built = effects.build({ work, out, ids: chromas.map(chroma => family + '-' + chroma.id), descriptor });
  report.push('vfx: ' + built.meshes.length + ' meshes, ' + built.textures.length + ' textures');
}
if (!uiOnly && !process.argv.includes('--skip-sounds')) {
  sounds.build({ work, out, family, chromas, report });
}
for (const line of report) console.log('  ' + line);
