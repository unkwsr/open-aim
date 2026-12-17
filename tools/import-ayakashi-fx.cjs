// Ayakashi Phantom (Valorant "Carbine/Yokai") Lv3/Lv4 effects -> packs for aim-viewmodel/kogitsune-sim.mjs, played by
// prime-kunai.mjs through the manifest's "primeKunai" block, one per chroma: ayakashi-fx{,-red,-pink,-blue}.{json,bin}
// + shared ayakashi-fx-tex-*.png. Conversion: tools/yokai-fx.cjs.
// Usage: node tools/import-ayakashi-fx.cjs <FModel Exports/ShooterGame/Content> <output aim-viewmodel dir>
// Sets from the Lv3 FXCs (chromas: Chromas/vN/..._vN): WhileEquipped_1P_Smoke -> idle, Equip, Reload, Inspect, and
// Silenced_Fire's first-person muzzle flash -> fire. Gun attach points are bones of the Lv3 gun (Root, Face_Brow);
// MuzzlePoint_Silencer is the silencer tip on the Barrel bone; character attachments hang on the arms rig.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const { rotatorQuat } = require('./cascade.cjs');
const { createPacker, cleanKeys } = require('./yokai-fx.cjs');

const [content, out] = process.argv.slice(2);
if (!content || !out) throw Error('usage: import-ayakashi-fx.cjs <Exports/ShooterGame/Content> <out dir>');
const fxc = path.join(content, 'Equippables/Guns/Rifles/Carbine/Yokai/FXC');

const SETS = { idle: 'WhileEquipped_1P_Smoke', equip: 'Equip', reload: 'Reload', inspect: 'Inspect', fire: 'Silenced_Fire' };
const CHROMAS = [['', 0], ['-red', 1], ['-pink', 2], ['-blue', 3]];
// Silencer tip in the Barrel bone frame (cm): the silencer's Muzzle bone is 25.48 cm along its root, and
// import-ayakashi-phantom.cjs lays the silencer mesh along the Barrel bone's +X.
const SILENCER_TIP = [25.48, 0, 0];
const packer = createPacker({ content, out, prefix: 'ayakashi-fx',
  // shortcut: same rule as the Kogitsune (same Yokai material family): idle/inspect/equip/reload smoke, fire and gradient
  // cards need shader graphs the export lacks and drew as flat cards; skipped until those graphs are rebuilt.
  // Inspect's UV_Dissolve strips (Material_GunBodyFire) were tried: whole they drew as large white slabs, edge-only as
  // grey outlines off to the side, never like the video's thin crimson lines, so they stay cut too.
  cut: (set, text) => /^(idle|inspect|equip|reload)$/.test(set) && /Smoke|Idle_Fire|UV_Dissolve|gradientvertc/i.test(text)
    // idle forehead glow: a 2 cm white disc in front of the brow that the game's depth fade all but hides
    || set === 'idle' && /Carbine_Yokai_Glow_MAT/.test(text)
    // idle flames: the user had them removed while they drew as red blotches; back on test with the reworked shading
    || process.env.AYAKASHI_IDLE_FLAMES !== '1' && set === 'idle' && /Yokai_Fire_MAT/.test(text),
  // Valorant draws one quality level: the "_LQ" emitters duplicate their HQ siblings
  cutEmitter: name => /_LQ$/.test(name),
  // The Yokai smoke/fire graphs (compiled away) are read from their parameters and the reference video: the LUT runs black ->
  // crimson and the flames read as dark smoke with crimson edges, so the shape picks from the dark end and the particle
  // colour (a graph input, often black) does not tint. Families whose Dissolve curves run negative (whole) up to ~1 (gone)
  // burn the other way round from the Kogitsune's.
  tune: (mat, set, emitter, sim) => {
    // eye glows: camera-facing quads centred on the eye slits. The face cut the near one in half and the far one spilled
    // past the snout as a disc (the game's depth fade hides both). Drawn 3 cm toward the camera, softer, and only for the
    // eye on the side facing the camera, they sit on the eye. The equip/fire flashes (EyseGlow*_HighLight, _Once, B) are the
    // same quads, up to 5 cm wide: without the depth fade they bloomed white over the whole face.
    if (/^EyseGlow/.test(emitter)) { sim.facing = true; mat.alpha = 0.45; }
    if (emitter === 'EyseGlowA') sim.cameraOffset = 3;
    if (!mat.lut || !/^Yokai_/.test(mat.family)) return;
    mat.ramp = [0.1, 0.62]; mat.tint = 0; mat.noisePan = [0.05, 0.45];
    // (Equip_Fire_MAT and ReloadFire_MAT hold Dissolve at 1 while visible and sweep their mask by the V offset: normal burn)
    if (/^Yokai_(Fire_MAT_S1|Equip_MAT[12])/.test(mat.family)) mat.dissolveInv = true;
    if (/^Yokai_(Equip_Fire_MAT|ReloadFire_MAT)/.test(mat.family)) mat.maskBurn = true;
    // the flame strips along the spine fade where they pass in front of the gun (soft particles); the equip/reload smoke
    // wraps the gun and must cover it
    if (/^Yokai_Fire_MAT_S1/.test(mat.family)) mat.softFade = true;
  } });

const mirror = q => [-q[0], q[1], -q[2], q[3]].map(v => +v.toFixed(6));
function attachOf(point, character) {
  if (character) return ['arms', point.replace(/Socket$/, '')];
  if (point === 'MuzzlePoint_Silencer') return ['weapon', 'Barrel'];
  return ['weapon', point];
}
function entryOf(system, point, character, off, r, q) {
  const [owner, attach] = attachOf(point, character);
  const at = [off.X, -off.Y || 0, off.Z];
  return { system, owner, attach, spawnOffset: point === 'MuzzlePoint_Silencer' ? at.map((v, i) => v + SILENCER_TIP[i]) : at,
    spawnRotation: r ? rotatorQuat(r.Roll, r.Pitch, r.Yaw) : q ? mirror([q.X, q.Y, q.Z, q.W]) : [0, 0, 0, 1] };
}
function fxcEntries(stem, chroma) {
  const file = chroma ? path.join(fxc, 'Chromas', chroma, `FXC_Carbine_Yokai_${stem}_Lv3_${chroma}.json`) : path.join(fxc, `FXC_Carbine_Yokai_${stem}_Lv3.json`);
  const entries = [];
  for (const o of JSON.parse(fs.readFileSync(file))) for (const [key, list] of Object.entries(cleanKeys(o.Properties ?? {}))) {
    if (!Array.isArray(list)) continue;
    if (/Particle ?Info$/.test(key)) for (const raw of list) {
      const e = cleanKeys(raw), system = e.Particle?.AssetPathName?.split('.')[0];
      if (!system) continue;
      entries.push(entryOf(system, e.VFXAttachPoint ?? e.AttachPoint, key === 'Character Particle Info' || e.IsCharacterAttachment === true,
        e.ParticleSpawnLocationOffset ?? e.SpawnTransform?.Translation ?? { X: 0, Y: 0, Z: 0 }, e.ParticleSpawnRotationOffset, e.SpawnTransform?.Rotation));
    }
    // Gun firing component: first-person flashes. Entries with a raised stability bound (the inaccuracy flash, from 1.5
    // spread up) are left out: the app has no spread value to gate them on.
    if (key === 'FXs1P') for (const e of list.map(cleanKeys)) {
      const system = e.FX?.AssetPathName?.split('.')[0];
      if (!system || (e.StabilityRange?.LowerBound?.Value ?? 0) > 0) continue;
      entries.push(entryOf(system, e.AttachPointName, e.AttachToVFX_Camera === true, e.SpawnTransform?.Translation ?? { X: 0, Y: 0, Z: 0 }, null, e.SpawnTransform?.Rotation));
    }
  }
  return entries;
}

// self-check: the base FXCs hang the idle runes on the fox face, the flashes on the silencer tip and the face, reload smoke on the camera
{
  const idle = fxcEntries('WhileEquipped_1P_Smoke'), fire = fxcEntries('Silenced_Fire'), reload = fxcEntries('Reload');
  assert.deepEqual(idle.map(e => e.attach), ['Face_Brow', 'Root', 'Face_Brow'], 'idle attach points');
  assert.deepEqual(fire.map(e => [e.attach, ...e.spawnOffset]), [['Barrel', ...SILENCER_TIP], ['Face_Brow', 0, 0, 0]], 'fire attach');
  assert.ok(reload.some(e => e.owner === 'arms' && e.attach === 'VFX_Camera'), 'reload camera smoke');
}

const result = CHROMAS.map(([suffix, k], i) => {
  const chroma = i ? 'v' + i : null;
  const entries = Object.fromEntries(Object.entries(SETS).map(([set, stem]) => {
    const own = chroma ? fxcEntries(stem, chroma) : [];
    return [set, own.length ? own : fxcEntries(stem)]; // a chroma FXC without its own entries keeps the base set
  }));
  return packer.buildPack(suffix, k, entries,
    'Ayakashi Phantom (Carbine Yokai) Lv3 Cascade emitters and material parameters from the exports, simulated by kogitsune-sim.mjs.');
});
for (const r of result) console.log(r.stem, (r.bytes / 1024).toFixed(0) + ' KB',
  Object.entries(r.sets).map(([k, v]) => `${k}:${v.filter(p => !p.hidden).length}/${v.length}`).join(' '));
console.log('textures', packer.textureCount());
