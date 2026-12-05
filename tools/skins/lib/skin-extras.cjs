'use strict';
// Non-VFX skin assets that a weapon import can otherwise miss: kill banner art, Wwise sounds,
// the ADS reticle PNG and a static attachment mesh such as the reflex sight. Every input is
// optional in the profile; a missing source is reported and skipped instead of writing a bad pack.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const { execFileSync } = require('node:child_process');
const { readGlb, emptyMesh, addGlb, packMesh, pack } = require('./glb.cjs');

function copy(source, target) {
  if (!source || !fs.existsSync(source)) return false;
  fs.mkdirSync(path.dirname(target), { recursive: true });
  fs.copyFileSync(source, target);
  return true;
}

function find(dir, name) {
  if (!fs.existsSync(dir)) return null;
  for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
    const full = path.join(dir, entry.name);
    if (entry.isDirectory()) {
      const found = find(full, name);
      if (found) return found;
    } else if (entry.name === name) return full;
  }
  return null;
}

function importKillBanner({ work, out, key }) {
  const actorx = path.join(work, 'actorx', 'ShooterGame/Content');
  const base = path.join(actorx, 'UI/InGame/KillBanner/Base/Assets');
  const family = path.join(actorx, 'UI/InGame/KillBanner', key);
  const target = path.join(out, 'ui/killbanner');
  const result = { default: false, family: false };
  result.default = copy(path.join(base, 'Base_Emblem.png'), path.join(target, 'default/kill1.png')) &&
    copy(path.join(base, 'Base_FrameBG.png'), path.join(target, 'default/frame.png')) &&
    copy(path.join(base, 'Base_RingBG.png'), path.join(target, 'default/ring.png')) &&
    copy(path.join(base, 'Base_KillPip_Up.png'), path.join(target, 'default/pip.png'));
  const headshot = find(path.join(path.dirname(actorx), 'L10N/Mature'), 'Icon_HUD_one_kill.png');
  copy(headshot || path.join(base, 'Base_headshot.png'), path.join(target, 'default/headshot.png'));
  copy(path.join(base, 'Base_headshot.png'), path.join(target, 'default/headshot_x.png'));
  result.family = copy(path.join(family, key + '_Emblem.png'), path.join(target, key, 'kill1.png')) &&
    copy(path.join(family, key + '_FrameBG.png'), path.join(target, key, 'frame.png')) &&
    copy(path.join(family, key + '_KillPip_Up.png'), path.join(target, key, 'pip.png'));
  for (let tier = 1; tier <= 3; tier++) {
    copy(path.join(family, `${key}_EmblemV${tier}.png`), path.join(target, key, `kill${tier + 1}.png`));
  }
  return result;
}

function vgmstreamPath() {
  return process.env.AIMVAL_VGMSTREAM ||
    path.join(path.resolve(__dirname, '../../..'), 'FModel/Output/.data/vgmstream-cli.exe');
}

function ffmpegPath(repo = path.resolve(__dirname, '../../..')) {
  if (process.env.AIMVAL_FFMPEG) return process.env.AIMVAL_FFMPEG;
  const exe = process.platform === 'win32' ? 'ffmpeg.exe' : 'ffmpeg';
  for (const dir of (process.env.PATH || '').split(path.delimiter)) {
    if (dir && fs.existsSync(path.join(dir, exe))) return path.join(dir, exe);
  }
  // A sibling checkout that bundles ffmpeg, when one exists next to this repo.
  return path.resolve(repo, '../Upscaler/Upscaler/Tools', exe);
}

function decodeSounds(work) {
  const vgm = vgmstreamPath();
  const ffmpeg = ffmpegPath();
  const wemDir = path.join(work, 'sounds');
  if (!fs.existsSync(wemDir)) return { wavs: new Map(), ffmpeg, vgm };
  if (!fs.existsSync(vgm)) throw new Error('vgmstream-cli not found: ' + vgm);
  if (!fs.existsSync(ffmpeg)) throw new Error('ffmpeg not found: ' + ffmpeg);
  const wavDir = path.join(work, 'wav');
  fs.mkdirSync(wavDir, { recursive: true });
  const wavs = new Map();
  const walk = dir => {
    for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
      const full = path.join(dir, entry.name);
      if (entry.isDirectory()) walk(full);
      else if (entry.name.endsWith('.wem')) {
        const name = path.basename(full, '.wem').replace(/ \(SFX\)$/, '');
        const wav = path.join(wavDir, name + '.wav');
        if (!fs.existsSync(wav)) {
          try {
            execFileSync(vgm, ['-o', wav, full], { stdio: 'ignore' });
          } catch {
            return;
          }
        }
        if (fs.existsSync(wav)) wavs.set(name, wav);
      }
    }
  };
  walk(wemDir);
  return { wavs, ffmpeg, vgm };
}

function importSounds({ work, out, family, sounds = {} }) {
  if (!sounds || (!sounds.kill && !sounds.fire)) return false;
  const { wavs, ffmpeg } = decodeSounds(work);
  const target = path.join(out, 'media', family);
  fs.mkdirSync(target, { recursive: true });
  for (let stage = 1; stage <= 5; stage++) {
    const source = wavs.get((sounds.kill || '') + '_' + stage);
    if (!source) continue;
    execFileSync(ffmpeg, ['-y', '-v', 'error', '-i', source, '-map_metadata', '-1',
      '-fflags', '+bitexact', '-flags:a', '+bitexact', '-codec:a', 'libmp3lame', '-q:a', '2',
      path.join(target, `kill${stage}.mp3`)]);
  }
  const layers = (sounds.fireLayers || []).map(name => wavs.get(name)).filter(Boolean);
  if (layers.length) {
    // Sum equal-gain layers and peak normalize. This is a fallback when the Wwise hierarchy
    // gains are unavailable; it is not a first-person mix.
    const decoded = layers.map(file => decodeWav(fs.readFileSync(file)));
    const first = decoded[0];
    const length = Math.max(...decoded.map(layer => layer.samples.length));
    const samples = new Float32Array(length);
    for (const layer of decoded) {
      assert.equal(layer.rate, first.rate, 'sound layer rates differ');
      for (let i = 0; i < layer.samples.length; i++) samples[i] += layer.samples[i];
    }
    let peak = 0;
    for (const sample of samples) peak = Math.max(peak, Math.abs(sample));
    const gain = peak > 0 ? 0.89 / peak : 1;
    for (let i = 0; i < samples.length; i++) samples[i] *= gain;
    fs.writeFileSync(path.join(target, 'fire1.wav'), encodeWav({ ...first, samples }));
  }
  return fs.existsSync(path.join(target, 'kill1.mp3')) || fs.existsSync(path.join(target, 'fire1.wav'));
}

function decodeWav(buffer) {
  assert.equal(buffer.toString('ascii', 0, 4), 'RIFF');
  let at = 12;
  let format = null;
  while (at + 8 <= buffer.length) {
    const id = buffer.toString('ascii', at, at + 4);
    const size = buffer.readUInt32LE(at + 4);
    if (id === 'fmt ') {
      format = { channels: buffer.readUInt16LE(at + 10), rate: buffer.readUInt32LE(at + 12),
        bits: buffer.readUInt16LE(at + 22) };
    } else if (id === 'data') {
      assert(format && format.bits === 16, 'Expected 16 bit PCM');
      const count = Math.floor(size / 2);
      const samples = new Float32Array(count);
      for (let i = 0; i < count; i++) samples[i] = buffer.readInt16LE(at + 8 + i * 2) / 32768;
      return { ...format, samples };
    }
    at += 8 + size + (size & 1);
  }
  throw new Error('No data chunk');
}

function encodeWav({ channels, rate, samples }) {
  const data = Buffer.alloc(samples.length * 2);
  for (let i = 0; i < samples.length; i++) {
    data.writeInt16LE(Math.max(-32768, Math.min(32767, Math.round(samples[i] * 32767))), i * 2);
  }
  const head = Buffer.alloc(44);
  head.write('RIFF', 0, 'ascii');
  head.writeUInt32LE(36 + data.length, 4);
  head.write('WAVEfmt ', 8, 'ascii');
  head.writeUInt32LE(16, 16);
  head.writeUInt16LE(1, 20);
  head.writeUInt16LE(channels, 22);
  head.writeUInt32LE(rate, 24);
  head.writeUInt32LE(rate * channels * 2, 28);
  head.writeUInt16LE(channels * 2, 32);
  head.writeUInt16LE(16, 34);
  head.write('data', 36, 'ascii');
  head.writeUInt32LE(data.length, 40);
  return Buffer.concat([head, data]);
}

function importReticle({ work, out, family, reticle }) {
  if (!reticle || !reticle.source) return false;
  const source = find(path.join(work, 'actorx', 'ShooterGame/Content'), path.basename(reticle.source));
  if (!source) return false;
  copy(source, path.join(out, 'ui/ads', family, 'reticle.png'));
  copy(source, path.join(out, 'aim-viewmodel', family + '-vfx-reticle.png'));
  return true;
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

function placeOnBone(mesh, bone) {
  const rotate = ([x, y, z, w], v) => {
    const t = [2 * (y * v[2] - z * v[1]), 2 * (z * v[0] - x * v[2]), 2 * (x * v[1] - y * v[0])];
    return [v[0] + w * t[0] + (y * t[2] - z * t[1]), v[1] + w * t[1] + (z * t[0] - x * t[2]),
      v[2] + w * t[2] + (x * t[1] - y * t[0])];
  };
  mesh.position = mesh.position.map(p => rotate(bone.q, p).map((v, k) => v + bone.t[k]));
  mesh.normal = mesh.normal.map(n => rotate(bone.q, n));
}

function copyBlocks(json, bin) {
  const blocks = [];
  for (const [name, [at, size]] of Object.entries(json.offsets)) blocks.push([name, bin.subarray(at, at + size)]);
  return blocks;
}

function remapMaterials({ work, out, ids, upstream, materials }) {
  if (!materials) return false;
  for (const [target, sourceName] of Object.entries(materials.textures || {})) {
    const source = find(path.join(work, 'actorx'), sourceName);
    if (source) copy(source, path.join(out, 'aim-viewmodel', target));
  }
  const sources = [path.join(out, 'aim-viewmodel'), path.join(upstream, 'app/site/aim-viewmodel')];
  for (const id of ids) {
    const folder = sources.find(base => fs.existsSync(path.join(base, id + '.json')));
    if (!folder) continue;
    const json = JSON.parse(fs.readFileSync(path.join(folder, id + '.json'), 'utf8'));
    for (const rule of materials.rules || []) {
      const pattern = new RegExp(rule.match);
      for (const entry of json.skinMaterials || []) {
        if (!pattern.test(entry.name || '')) continue;
        entry.materialMaps = { ...entry.materialMaps, ...rule.maps };
        if (rule.properties) Object.assign(entry, rule.properties);
      }
    }
    fs.mkdirSync(path.join(out, 'aim-viewmodel'), { recursive: true });
    fs.writeFileSync(path.join(out, 'aim-viewmodel', id + '.json'), JSON.stringify(json));
  }
  return true;
}

function importAttachment({ work, out, ids, attachment, upstream }) {
  if (!attachment || !attachment.glb || !attachment.part) return false;
  const glbFile = find(path.join(work, 'gltf'), path.basename(attachment.glb));
  if (!glbFile) return false;
  for (const [target, sourceName] of Object.entries(attachment.textures || {})) {
    const source = find(path.join(work, 'actorx'), sourceName);
    if (source) copy(source, path.join(out, 'aim-viewmodel', target));
  }
  const glb = readGlb(glbFile);
  const sources = [path.join(out, 'aim-viewmodel'), path.join(upstream, 'app/site/aim-viewmodel')];
  for (const id of ids) {
    const folder = sources.find(base => fs.existsSync(path.join(base, id + '.json')) && fs.existsSync(path.join(base, id + '.bin')));
    if (!folder) continue;
    const json = JSON.parse(fs.readFileSync(path.join(folder, id + '.json'), 'utf8'));
    const bin = fs.readFileSync(path.join(folder, id + '.bin'));
    const skeleton = json.gun?.skeleton;
    if (!skeleton || !skeleton.names) continue;
    const bone = skeleton.names.indexOf(attachment.bone || 'Reflex');
    if (bone < 0) continue;
    const mesh = emptyMesh();
    addGlb(mesh, glb, skeleton.names, new Map(Object.entries(attachment.materials || {})));
    mesh.joints = mesh.joints.map(() => [bone, 0, 0, 0]);
    mesh.weights = mesh.weights.map(() => [255, 0, 0, 0]);
    const boneFrame = worldOf(skeleton)[bone];
    placeOnBone(mesh, boneFrame);
    if (attachment.offset) {
      const rotate = ([x, y, z, w], v) => {
        const t = [2 * (y * v[2] - z * v[1]), 2 * (z * v[0] - x * v[2]), 2 * (x * v[1] - y * v[0])];
        return [v[0] + w * t[0] + (y * t[2] - z * t[1]), v[1] + w * t[1] + (z * t[0] - x * t[2]),
          v[2] + w * t[2] + (x * t[1] - y * t[0])];
      };
      const offset = rotate(boneFrame.q, attachment.offset);
      mesh.position = mesh.position.map(p => p.map((value, index) => value + offset[index]));
    }
    const packed = packMesh(mesh, skeleton.names.length);
    const blocks = copyBlocks(json, bin);
    blocks.push([attachment.part + '.mesh', packed.blob]);
    const updated = pack(blocks);
    json.offsets = updated.offsets;
    json[attachment.part] = { ...packed.meta, ...(attachment.spec || {}) };
    if (attachment.materialSpecs) json[attachment.part + 'Materials'] = attachment.materialSpecs;
    fs.mkdirSync(path.join(out, 'aim-viewmodel'), { recursive: true });
    fs.writeFileSync(path.join(out, 'aim-viewmodel', id + '.json'), JSON.stringify(json));
    fs.writeFileSync(path.join(out, 'aim-viewmodel', id + '.bin'), updated.bytes);
  }
  return true;
}

module.exports = { ffmpegPath, importKillBanner, importSounds, importReticle, remapMaterials,
  importAttachment, worldOf };
