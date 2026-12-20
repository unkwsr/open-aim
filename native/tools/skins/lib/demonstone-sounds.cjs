'use strict';
// Sounds for the Prelude to Chaos Vandal in upstream's media layout (app/site/media/<family>/):
// fire1..5.wav and kill1..5.mp3, as media/kuronami-vandal-white/ has them. Wwise events are
// decoded offline with vgmstream and ffmpeg; nothing is played.
//
// kill1..kill4 are the kill banner events Play_UI_KillBanner_DStone_1..4 and kill5 is _5 (the ace
// sound). Fire is layered in Wwise, so each fire variant sums the first person layers of
// Play_Wp_AK47_DStone_Fire: the stock transient, tail and mech layers plus the DemonStone
// transient, tail, mech and element layers. The per layer gains live in the Wwise hierarchy and
// were not read, so layers are summed at equal gain and the result is peak normalized (provisional).
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const { execFileSync } = require('node:child_process');
const { createHash } = require('node:crypto');

const vgmstream = process.env.AIMVAL_VGMSTREAM ||
  path.join(path.resolve(__dirname, '../../..'), 'FModel/Output/.data/vgmstream-cli.exe');
const ffmpeg = process.env.AIMVAL_FFMPEG || 'ffmpeg';

function walk(dir, found = []) {
  for (const entry of fs.readdirSync(dir, { withFileTypes: true }).sort((a, b) => a.name < b.name ? -1 : 1)) {
    const full = path.join(dir, entry.name);
    if (entry.isDirectory()) walk(full, found);
    else found.push(full);
  }
  return found;
}

function decodeWav(buffer) {
  assert.equal(buffer.toString('ascii', 0, 4), 'RIFF');
  let at = 12;
  let format = null;
  while (at + 8 <= buffer.length) {
    const id = buffer.toString('ascii', at, at + 4);
    const size = buffer.readUInt32LE(at + 4);
    if (id === 'fmt ') {
      format = { tag: buffer.readUInt16LE(at + 8), channels: buffer.readUInt16LE(at + 10),
        rate: buffer.readUInt32LE(at + 12), bits: buffer.readUInt16LE(at + 22) };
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

function toStereo(layer) {
  if (layer.channels === 2) return layer;
  assert.equal(layer.channels, 1, 'Only mono and stereo layers are supported');
  const samples = new Float32Array(layer.samples.length * 2);
  layer.samples.forEach((v, i) => {
    samples[i * 2] = v;
    samples[i * 2 + 1] = v;
  });
  return { ...layer, channels: 2, samples };
}

function mix(input) {
  const layers = input.map(toStereo);
  const first = layers[0];
  for (const layer of layers) assert.equal(layer.rate, first.rate, 'sample rates differ');
  const length = Math.max(...layers.map(l => l.samples.length));
  const samples = new Float32Array(length);
  for (const layer of layers) for (let i = 0; i < layer.samples.length; i++) samples[i] += layer.samples[i];
  let peak = 0;
  for (const v of samples) peak = Math.max(peak, Math.abs(v));
  const gain = peak > 0 ? 0.89 / peak : 1;
  for (let i = 0; i < length; i++) samples[i] *= gain;
  return { channels: first.channels, rate: first.rate, samples };
}

function build({ work, out, family, report }) {
  assert(fs.existsSync(vgmstream), 'vgmstream-cli not found: ' + vgmstream);
  assert(fs.existsSync(ffmpeg), 'ffmpeg not found: ' + ffmpeg);
  const wems = walk(path.join(work, 'sounds')).filter(f => f.endsWith('.wem'));
  const wavDir = path.join(work, 'wav');
  fs.mkdirSync(wavDir, { recursive: true });
  const wavs = new Map();
  for (const wem of wems) {
    const name = path.basename(wem, '.wem').replace(/ \(SFX\)$/, '');
    const wav = path.join(wavDir, name + '.wav');
    if (!fs.existsSync(wav)) execFileSync(vgmstream, ['-o', wav, wem], { stdio: 'ignore' });
    wavs.set(name, wav);
  }
  const wavOf = name => {
    assert(wavs.has(name), 'Missing sound ' + name + '. Run tools/skins/extract-demonstone.ps1.');
    return wavs.get(name);
  };
  const folder = path.join(out, 'media', family);
  fs.mkdirSync(folder, { recursive: true });

  // Kill banner stages 1 to 5, mp3 like upstream.
  for (let stage = 1; stage <= 5; stage++) {
    execFileSync(ffmpeg, ['-y', '-v', 'error', '-i', wavOf('UI_KillBanner_DStone_' + stage), '-map_metadata', '-1',
      '-fflags', '+bitexact', '-flags:a', '+bitexact', '-codec:a', 'libmp3lame', '-q:a', '2',
      path.join(folder, `kill${stage}.mp3`)]);
  }

  // Fire variants 1 to 5 (wav like upstream's fire1..5.wav).
  const hash = file => createHash('sha1').update(fs.readFileSync(file)).digest('hex');
  for (let i = 1; i <= 5; i++) {
    const names = [`Wp_AK47_Fire_FP_Transient_${i}`, 'Wp_AK47_DStone_Fire_FP_Transient_1',
      `Wp_AK47_Fire_FP_Tail_${i}`, `Wp_AK47_DStone_Fire_FP_Tail_${i}`, `Wp_AK47_Fire_Mech_${i}`,
      `Wp_AK47_DStone_Fire_Mech_${(i - 1) % 4 + 1}`, `Wp_AK47_DStone_Fire_Element_${(i - 1) % 3 + 1}`];
    const seen = new Set();
    const layers = [];
    for (const name of names) {
      const file = wavOf(name);
      const digest = hash(file);
      if (seen.has(digest)) {
        report.push(`fire${i}: ${name} duplicates an earlier layer, skipped`);
        continue;
      }
      seen.add(digest);
      layers.push(decodeWav(fs.readFileSync(file)));
    }
    fs.writeFileSync(path.join(folder, `fire${i}.wav`), encodeWav(mix(layers)));
  }

  // Weapon action layers (equip and reload). The registry entry schedules the reload rows
  // (data/skins/registry.json "audio.actions"). The exported Wwise events carry no delay data, so
  // the offsets come from the DemonStone reload animation
  // (GN_Core_AK_DemonStone_Reload_Cosmetic.psa, 177 frames at 60.341 Hz), measured on the hand and
  // charging handle bones against the 2.5 s Vandal reload the viewmodel samples: the right hand
  // pulls the magazine out at 0.99 s, the left hand starts the insert at 1.53 s, the magazine seats
  // at 1.97 s, and the charging handle is drawn back at 1.66 s and released at 2.05 s. The upstream
  // Primordium timeline (app/site/aim-audio/primordium-vandal/timelines.json @ f74986c) uses the
  // same phase shape for the stock Vandal reload.
  const action = (output, inputs) => {
    for (let i = 0; i < inputs.length; i++) {
      fs.copyFileSync(wavOf(inputs[i]), path.join(folder, output + (i + 1) + '.wav'));
    }
  };
  action('equip', ['Wp_AK47_DStone_Equip_Elem_A_1', 'Wp_AK47_DStone_Equip_Elem_A_2',
    'Wp_AK47_DStone_Equip_Elem_A_3']);
  action('reload-move-a', ['Wp_AK47_DStone_Reload_Mvt_A', 'Wp_AK47_DStone_Reload_Mvt_A_2',
    'Wp_AK47_DStone_Reload_Mvt_A_3']);
  action('reload-elem-a', ['Wp_AK47_DStone_Reload_Elem_A_1', 'Wp_AK47_DStone_Reload_Elem_A_2',
    'Wp_AK47_DStone_Reload_Elem_A_3']);
  action('reload-magout', ['Wp_AK47_Dstone_MagOut_1', 'Wp_AK47_Dstone_MagOut_2',
    'Wp_AK47_Dstone_MagOut_3']);
  action('reload-magin-start', ['Wp_AK47_Dstone_MagIn_Start_1', 'Wp_AK47_Dstone_MagIn_Start_2',
    'Wp_AK47_Dstone_MagIn_Start_3']);
  action('reload-move-b', ['Wp_AK47_DStone_Reload_Mvt_B', 'Wp_AK47_DStone_Reload_Mvt_B_2',
    'Wp_AK47_DStone_Reload_Mvt_B_3']);
  action('reload-elem-b', ['Wp_AK47_DStone_Reload_Elem_B_1', 'Wp_AK47_DStone_Reload_Elem_B_2',
    'Wp_AK47_DStone_Reload_Elem_B_3']);
  action('reload-bolt-back', ['Wp_AK47_DStone_Chg_Hndl_Back_1', 'Wp_AK47_DStone_Chg_Hndl_Back_2',
    'Wp_AK47_DStone_Chg_Hndl_Back_3']);
  action('reload-magin-end', ['Wp_AK47_Dstone_MagIn_End_1', 'Wp_AK47_Dstone_MagIn_End_2',
    'Wp_AK47_Dstone_MagIn_End_3']);
  action('reload-bolt-fwd', ['Wp_AK47_DStone_Chg_Hndl_Fwd_1', 'Wp_AK47_DStone_Chg_Hndl_Fwd_2',
    'Wp_AK47_DStone_Chg_Hndl_Fwd_3']);
  action('reload-move-c', ['Wp_AK47_DStone_Reload_Mvt_C', 'Wp_AK47_DStone_Reload_Mvt_C_2',
    'Wp_AK47_DStone_Reload_Mvt_C_3']);
  action('reload-elem-c', ['Wp_AK47_DStone_Reload_Elem_C_1', 'Wp_AK47_DStone_Reload_Elem_C_2',
    'Wp_AK47_DStone_Reload_Elem_C_3']);
  action('inspect-move-stock', ['Wp_AK47_Inspect_Mvt_A_1']);
  action('inspect-move-a', ['Wp_AK47_DStone_Inspect_Mvt_A']);
  action('inspect-elem-a', ['Wp_AK47_DStone_Inspect_Elem_A']);
  action('inspect-move-b', ['Wp_AK47_DStone_Inspect_Mvt_B']);
  action('inspect-elem-b', ['Wp_AK47_DStone_Inspect_Elem_B']);
  report.push('sounds written to ' + folder + ' (fire, kill, equip and reload action layers)');
}

module.exports = { build, decodeWav };
