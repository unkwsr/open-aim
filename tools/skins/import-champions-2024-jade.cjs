'use strict';

// node tools/skins/import-champions-2024-jade.cjs [output-assets] [source-blade-pack]
// AIMVAL_ASSETS locates the Blender exports. AIMVAL_JADE_DESCRIPTOR_OUT regenerates the descriptor.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const { addGlb, emptyMesh, pack, packMesh, readGlb } = require('./lib/glb.cjs');
const { materialMaps } = require('./lib/jade-materials.cjs');
const { buildJadeVfx } = require('./lib/jade-vfx.cjs');
const { encodePng, readPng } = require('./lib/png.cjs');
const { readPackBlobs, validateEquip, validatePair } = require('./lib/viewmodel-pack.cjs');

const source = 'champions-2024-blade';
const id = 'champions-2024-jade-sword';
const title = 'Champions 2024 Jade Sword';
const stem = 'aim-viewmodel/' + source;
const add = (a, b) => a.map((x, i) => x + b[i]);
const sub = (a, b) => a.map((x, i) => x - b[i]);
const scale = (a, s) => a.map(x => x * s);
const dot = (a, b) => a.reduce((sum, x, i) => sum + x * b[i], 0);
const cross = ([x, y, z], [a, b, c]) => [y * c - z * b, z * a - x * c, x * b - y * a];
const unit = a => scale(a, 1 / Math.hypot(...a));
const cm = a => scale(a, 100);

function fitReference(file, manifest, bin) {
  const reference = emptyMesh();
  addGlb(reference, readGlb(file), [], () => 0);
  const [offset] = manifest.offsets['gun.mesh'];
  const target = Array.from({ length: manifest.gun.verts }, (_, i) =>
    [0, 4, 8].map(k => bin.readFloatLE(offset + i * 12 + k)));
  // Both exports start in UEFormat axes. Match nearby positions independently of UV splits
  // and triangle order, then solve the residual rigid transform in centimetres.
  const tolerance = 0.025;
  const nearby = [];
  // ponytail: scan the two fixed blade meshes, use a spatial index for larger meshes.
  for (const point of reference.position) {
    let closest = tolerance ** 2;
    let match;
    for (const vertex of target) {
      const x = point[0] - vertex[0];
      if (x * x >= closest) continue;
      const y = point[1] - vertex[1];
      const z = point[2] - vertex[2];
      const error = x * x + y * y + z * z;
      if (error < closest) {
        closest = error;
        match = vertex;
      }
    }
    if (match) nearby.push([point, match]);
  }
  assert(nearby.length >= reference.position.length * 0.95, 'Blade reference has too few matches');
  const origin = nearby.reduce((best, pair) => pair[0][2] < best[0][2] ? pair : best);
  const end = nearby.reduce((best, pair) => pair[0][2] > best[0][2] ? pair : best);
  const axis = unit(sub(end[0], origin[0]));
  const distance = pair => Math.hypot(...cross(axis, sub(pair[0], origin[0])));
  const side = nearby.reduce((best, pair) => distance(pair) > distance(best) ? pair : best);
  const basis = i => {
    const z = unit(sub(end[i], origin[i]));
    const y = unit(cross(z, sub(side[i], origin[i])));
    return [cross(y, z), y, z];
  };
  const from = basis(0);
  const to = basis(1);
  const direction = v => to.reduce((sum, a, i) => add(sum, scale(a, dot(v, from[i]))), [0, 0, 0]);
  const point = v => add(origin[1], direction(sub(v, origin[0])));
  const maxError = Math.max(...nearby.map(([a, b]) => Math.hypot(...sub(point(a), b))));
  assert(maxError < tolerance * 2, `Blade reference fit residual ${maxError} cm`);
  console.log(`Reference fit: ${nearby.length} matches, ${maxError.toFixed(4)} cm max residual`);
  return { point, direction };
}

const conjugate = ([x, y, z, w]) => [-x, -y, -z, w];
function multiply(a, b) {
  const av = a.slice(0, 3);
  const bv = b.slice(0, 3);
  return [...add(add(scale(av, b[3]), scale(bv, a[3])), cross(av, bv)),
    a[3] * b[3] - dot(av, bv)];
}

const rotate = (q, v) => multiply(multiply(q, [...v, 0]), conjugate(q)).slice(0, 3);

function bindBone(rig, index) {
  const q = unit(rig.q.slice(index * 4, index * 4 + 4));
  const t = rig.t.slice(index * 3, index * 3 + 3);
  const parent = rig.parents[index];
  if (parent < 0) return { q, t };
  const p = bindBone(rig, parent);
  return { q: multiply(p.q, q), t: add(p.t, rotate(p.q, t)) };
}

function driver(text) {
  const parsed = /^([\d.]+|radians\([\d.]+\))\*sin\((2\*)?2\*pi\*frame\/60\+([-\d.]+)\)$/.exec(text);
  assert(parsed, 'Unsupported Float driver: ' + text);
  const [, magnitude, harmonic, phase] = parsed;
  const amplitude = magnitude.startsWith('radians(')
    ? Number(magnitude.slice(8, -1)) * Math.PI / 180 : Number(magnitude);
  return frame => amplitude * Math.sin((harmonic ? 2 : 1) * Math.PI * frame / 30 + Number(phase));
}

function appendFloatTracks(manifest, entries, floats, rootIndex, root, fit) {
  const rig = manifest.gun.skeleton;
  const inv = conjugate(root.q);
  const rootDirection = v => rotate(inv, fit.direction(v));
  const rootPoint = v => rotate(inv, sub(fit.point(v), root.t));
  const idle = manifest.anims.gunIdle;
  const original = entries.get('gunIdle.anim');
  const oldStride = idle.bones.length * 40;
  const stride = oldStride + floats.length * 40;
  const bytes = Buffer.alloc(idle.frames * stride);
  assert.equal(idle.format, 'trs32');
  assert.equal(idle.duration, 2);
  for (let i = 0; i < idle.frames; ++i) original.copy(bytes, i * stride, i * oldStride, (i + 1) * oldStride);
  floats.forEach(({ bone, head, drivers, matrixLocal }, track) => {
    const rest = rootPoint(cm(head));
    idle.bones.push(rig.names.length);
    rig.names.push(bone);
    rig.parents.push(rootIndex);
    rig.t.push(...rest);
    rig.q.push(0, 0, 0, 1);
    const axis = i => unit(rootDirection(matrixLocal.slice(0, 3).map(row => row[i])));
    const [x, y, z] = [axis(0), axis(1), axis(2)];
    const [dx, dy, ry, rz] = ['location[0]', 'location[1]', 'rotation_euler[1]', 'rotation_euler[2]']
      .map(key => driver(drivers[key]));
    for (let i = 0; i < idle.frames; ++i) {
      const frame = 60 * i / (idle.frames - 1);
      const position = add(rest, add(scale(x, 100 * dx(frame)), scale(y, 100 * dy(frame))));
      const axisAngle = (v, angle) => [...scale(v, Math.sin(angle / 2)), Math.cos(angle / 2)];
      const q = multiply(axisAngle(z, rz(frame)), axisAngle(y, ry(frame)));
      [...position, ...q, 1, 1, 1].forEach((v, k) =>
        bytes.writeFloatLE(v, i * stride + oldStride + track * 40 + k * 4));
    }
    const first = bytes.subarray(oldStride + track * 40, oldStride + track * 40 + 40);
    const last = (idle.frames - 1) * stride + oldStride + track * 40;
    for (let i = 0; i < 40; i += 4) {
      assert(Math.abs(first.readFloatLE(i) - bytes.readFloatLE(last + i)) < 1e-5,
        `${bone} idle seam does not loop`);
    }
  });
  entries.set('gunIdle.anim', bytes);
}

function build({ work, template, output }) {
  const blobs = readPackBlobs(template);
  const get = extension => {
    const value = blobs.get(stem + extension);
    assert(value, `Missing ${stem}${extension} in ${template}`);
    return value;
  };
  const manifest = JSON.parse(get('.json'));
  const bin = get('.bin');
  const entries = new Map(Object.entries(manifest.offsets).map(([key, [at, size]]) =>
    [key, bin.subarray(at, at + size)]));
  const jade = JSON.parse(fs.readFileSync(path.join(work, 'jade.json'), 'utf8'));
  const fit = fitReference(path.join(work, 'reference.glb'), manifest, bin);
  const rig = manifest.gun.skeleton;
  const rootIndex = rig.names.indexOf('Root');
  assert(rootIndex >= 0);
  const root = bindBone(rig, rootIndex);
  appendFloatTracks(manifest, entries, jade.floats, rootIndex, root, fit);

  const sword = readGlb(path.join(work, 'sword.glb'));
  const materials = new Map(sword.json.materials.map(({ name }, index) => [name, index]));
  const mesh = emptyMesh();
  for (const node of sword.json.nodes) {
    assert(!node.matrix && !node.translation && !node.rotation && !node.scale, 'Sword node is not baked');
    const start = mesh.position.length;
    addGlb(mesh, { ...sword, json: { ...sword.json, meshes: [sword.json.meshes[node.mesh]] } },
      rig.names, materials);
    const bone = node.name === 'Blade' ? rootIndex : rig.names.indexOf(node.name);
    assert(bone >= 0, 'Unmapped sword node ' + node.name);
    for (let i = start; i < mesh.position.length; ++i) {
      mesh.position[i] = fit.point(mesh.position[i]);
      mesh.normal[i] = fit.direction(mesh.normal[i]);
      mesh.joints[i][0] = bone;
    }
  }
  const gun = packMesh(mesh, rig.names.length);
  manifest.gun = { ...gun.meta, skeleton: rig };
  entries.set('gun.mesh', gun.blob);

  const motions = JSON.parse(get('.motions.json'));
  const motionBytes = get('.motions.bin');
  for (const [motion, suffix] of [['attack1', 'Fire'], ['heavy', 'FireAlt'], ['inspect', 'Inspect']]) {
    const { gun: gunClip, ...armsClip } = motions.montages[motion];
    for (const [part, clip, section] of [['arms', armsClip, motion], ['gun', gunClip, motion + '.gun']]) {
      assert.equal(clip.format, 'trs32');
      assert.equal(clip.hold.length, 0);
      const key = part + suffix;
      const [at, size] = motions.offsets[section + '.anim'];
      manifest.anims[key] = { ...clip, rig: part };
      entries.set(key + '.anim', motionBytes.subarray(at, at + size));
    }
  }
  const binary = pack(entries);
  manifest.offsets = binary.offsets;
  manifest.skin = { id, name: title, armsReplaced: false, viewEnvironment: manifest.skin.viewEnvironment };
  manifest.note = 'Jade sword on the Champions 2024 Blade first-person rig.';

  const dir = path.join(output, 'aim-viewmodel');
  fs.mkdirSync(dir, { recursive: true });
  manifest.skinMaterials = [...materials.keys()].map(name => {
    const prefix = id + '-' + name.slice(2).toLowerCase();
    const texture = key => path.join(work, 'textures', jade.materials[name][key]);
    const base = readPng(texture('Image Texture'));
    const { color, orm } = materialMaps(base, readPng(texture('Image Texture.001')));
    fs.writeFileSync(path.join(dir, prefix + '-color.png'), encodePng(color));
    fs.writeFileSync(path.join(dir, prefix + '-orm.png'), encodePng(orm));
    fs.copyFileSync(texture('Image Texture.002'), path.join(dir, prefix + '-normal.png'));
    const material = { name, baseColorTexture: true, normalTexture: true, normalScaleY: -1,
      roughness: 1, metalness: 1, materialMaps: {
        map: prefix + '-color.png', normalMap: prefix + '-normal.png',
        roughnessMap: prefix + '-orm.png', metalnessMap: prefix + '-orm.png',
        aoMap: prefix + '-orm.png'
      } };
    const jadeColor = name === 'M_Jade';
    if (jadeColor || jade.materials[name]['Image Texture.003']) {
      const emission = prefix + '-emissive.png';
      fs.copyFileSync(texture(jadeColor ? 'Image Texture' : 'Image Texture.003'), path.join(dir, emission));
      material.materialMaps.emissiveMap = emission;
      material.emissiveFactor = jadeColor ? [0.15, 1, 0.3] : [1, 1, 1];
    }
    return material;
  });
  assert.deepEqual(validatePair(manifest, binary.bytes), []);
  assert.deepEqual(validateEquip(JSON.parse(get('.equip.json')), get('.equip.bin'),
    manifest.arms.skeleton.names.length, rig.names.length), []);
  fs.writeFileSync(path.join(dir, id + '.json'), JSON.stringify(manifest));
  fs.writeFileSync(path.join(dir, id + '.bin'), binary.bytes);
  for (const suffix of ['.equip.json', '.equip.bin', '.motions.json', '.motions.bin']) {
    fs.writeFileSync(path.join(dir, id + suffix), get(suffix));
  }
  const inv = conjugate(root.q);
  buildJadeVfx({ jade, work, output, id,
    point: p => rotate(inv, sub(fit.point(cm(p)), root.t)),
    direction: v => rotate(inv, fit.direction(v)),
    descriptorPath: process.env.AIMVAL_JADE_DESCRIPTOR_OUT });
}

if (require.main === module) {
  const assets = path.resolve(process.env.AIMVAL_ASSETS || path.join(__dirname, '../../assets-local'));
  const [output = assets, template = path.join(assets, '../content/viewmodels', source + '.pack')] =
    process.argv.slice(2);
  build({ work: path.join(assets, '_work/champions-2024-jade'), template, output });
}
