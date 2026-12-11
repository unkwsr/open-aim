// Registers the Kogitsune dual blades (assets from tools/import-kogitsune.cjs, sounds from build-kogitsune-audio.py).
// Applies on top of tools/patch-prime-karambit.cjs (its anchors are the Prime/Reaver lines), so run that one first.
// usage: node tools/patch-kogitsune.cjs <site dir> <app js dir (extracted app.asar)>
// Kogitsune melee kills play the default kill sounds, like the Reaver Karambit (user's choice).
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const [siteArg, appArg] = process.argv.slice(2);
assert(siteArg && appArg, 'usage: patch-kogitsune.cjs <site dir> <app js dir>');
const site = path.resolve(siteArg), appDir = path.resolve(appArg);
const mark = '/* kogitsune-v7 */';

function edit(file, transform) {
  let before = fs.readFileSync(file, 'utf8');
  if (before.includes(mark)) return console.log('already patched', file);
  const backup = file + '.kogitsune-backup';
  // an older kogitsune patch is redone from the file as it was before it
  if (/kogitsune-v\d/.test(before)) { assert.ok(fs.existsSync(backup), 'no backup for ' + file); before = fs.readFileSync(backup, 'utf8'); }
  const after = transform(before);
  assert.notEqual(after, before, file);
  if (!fs.existsSync(backup)) fs.writeFileSync(backup, before);
  fs.writeFileSync(file, after);
  console.log('patched', file);
}
function replace(text, from, to, count = 1) {
  assert.equal(text.split(from).length - 1, count, from);
  return text.split(from).join(to);
}
const killGate = /^(reaver-karambit|kogitsune)/.source;

// All four chromas share one .bin/.equip/.motions family; the manifest's dualMelee mounts the offhand blade.
edit(path.join(site, 'aim-viewmodel/vct-sigil-materials.mjs'), t => {
  t = replace(t, '    /^phaseguard-splitter(-blue|-black|-gold)?$/.test(id);',
    '    /^kogitsune(-red|-pink|-blue|-red-lv1)?$/.test(id) || ' + mark + '\n    /^phaseguard-splitter(-blue|-black|-gold)?$/.test(id);');
  return replace(t, "/^reaver-karambit/.test(String(id)) ? 'reaver-karambit' :",
    "/^reaver-karambit/.test(String(id)) ? 'reaver-karambit' : /^kogitsune/.test(String(id)) ? 'kogitsune' :");
});

// Kogitsune parts carry fx.dissolve: Yokai fire has broad soft masks (or none), shaped in Unreal by a noise dissolve.
// mask (or a soft UV window), lightly roughened by noise, is cut by a threshold that rises as the part fades: dark smoke body, chroma-coloured
// hot cores. Without this the planes render as opaque slabs.
edit(path.join(site, 'aim-viewmodel/reaver-fx-material.mjs'), t => {
  t = replace(t, 'uniform vec4 uEdge;', 'uniform vec4 uEdge;\nuniform float uDissolve, uHasMask, uFade; ' + mark);
  t = replace(t, '  float m = shape(uMask, vUv * uMaskTile + vec2(uScroll, 0.0));\n', `  float m = shape(uMask, vUv * uMaskTile + vec2(uScroll, 0.0));
  if (uDissolve > 0.5) {
    float g = uHasMask > 0.5 ? m : smoothstep(0.0, 0.2, vUv.x) * smoothstep(0.0, 0.2, 1.0 - vUv.x) * smoothstep(0.0, 0.3, vUv.y) * smoothstep(0.0, 0.3, 1.0 - vUv.y);
    // the shape mask leads; the (cellular) noise only roughens it, or the ribbons break into blotches
    float v = g * edge * mix(1.0, n, 0.3), th = 1.0 - 0.8 * uFade;
    float body = smoothstep(th, th + 0.35, v), hot = smoothstep(th + 0.25, th + 0.75, v);
    gl_FragColor = vec4((uBase * 0.6 + uBright * hot * 0.8) * uTint * body, body * uDarken);
    #include <colorspace_fragment>
    return;
  }
`);
  t = replace(t, 'uEdge: { value: new Vector4(...f.edge) }', 'uEdge: { value: new Vector4(...f.edge) }, uDissolve: { value: f.dissolve ? 1 : 0 }, uHasMask: { value: texture(f.mask ?? part.texture) ? 1 : 0 }, uFade: { value: 0 }');
  return replace(t, '      U.uAlpha.value = Math.max(0, alpha) * Math.min(f.strength, 2) * f.alphaScale;\n',
    '      U.uAlpha.value = Math.max(0, alpha) * Math.min(f.strength, 2) * f.alphaScale;\n      if (U.uFade) U.uFade.value = Math.min(1, Math.max(0, alpha) * Math.min(f.strength, 1.5));\n');
});

// Effect parts on the blades name their bone (R:Root, L:Root) in the dual skeleton, which has no plain "Root".
// Parts with `sim` (Kogitsune packs) are Cascade emitters run by kogitsune-sim.mjs instead of the static shapes.
fs.copyFileSync(path.join(__dirname, '../app/site/aim-viewmodel/kogitsune-sim.mjs'), path.join(site, 'aim-viewmodel/kogitsune-sim.mjs'));
edit(path.join(site, 'aim-viewmodel/prime-kunai.mjs'), t => {
  t = replace(t, "import { createReaverFx } from '/aim-viewmodel/reaver-fx-material.mjs';",
    "import { createReaverFx } from '/aim-viewmodel/reaver-fx-material.mjs';\nimport { createKogitsuneSim } from '/aim-viewmodel/kogitsune-sim.mjs'; " + mark);
  t = replace(t, 'reaverFx = createReaverFx(soft);', 'reaverFx = createReaverFx(soft), kogitsuneSim = createKogitsuneSim();');
  t = replace(t, '    sets[name] = data.sets[name].map(part => {', `    sets[name] = data.sets[name].map((part, index, all) => {
      if (part.sim) {
        const pivot = new Group();
        pivot.position.fromArray(part.spawnOffset);
        pivot.quaternion.fromArray(part.spawnRotation);
        (part.owner === 'weapon' ? knifeBones[part.attach] ?? byName(part.attach) ?? knifeBones.Root : armBone(part.attach))?.add(pivot);
        const sim = kogitsuneSim.emitter(part, all, pivot, part.kind === 'mesh' ? geometry(part) : null, data.textures, gun);
        return { object: sim.root, pivot, part, sim, material: { opacity: 0, dispose() {} }, map: null };
      }
`);
  t = replace(t, "(part.owner === 'weapon' ? knifeBones[part.attach] ?? knifeBones.Root :",
    "(part.owner === 'weapon' ? knifeBones[part.attach] ?? byName(part.attach) ?? knifeBones.Root :");
  t = replace(t, '      const life = Math.max(.001, e.part.life);',
    '      if (e.sim) { if (e.sim.update(t, loop || e.part.loop)) pending = true; continue; }\n      const life = Math.max(.001, e.part.life);');
  // A new swing used to hide the previous swing's effects at once, cutting trails off mid-fade. Simulated sets now play out.
  t = replace(t, 'active = null, idleOn = false;', 'active = null, idleOn = false, fading = [];');
  t = replace(t, '      if (!visible || !start) { if (active) { hide(sets[active.set]); active = null; } return; }',
    '      if (!visible || !start) { for (const f of fading) hide(sets[f.set]); fading = []; if (active) { hide(sets[active.set]); active = null; } return; }');
  t = replace(t, '      if (active?.at !== start.at || active?.set !== start.set) { if (active) hide(sets[active.set]); active = start; }',
    '      if (active?.at !== start.at || active?.set !== start.set) { if (active) { if (active.set !== start.set && sets[active.set]?.every(e => e.sim)) fading.push(active); else hide(sets[active.set]); } fading = fading.filter(f => f.set !== start.set); active = start; }\n' +
    '      fading = fading.filter(f => play(sets[f.set], now - f.at) || (hide(sets[f.set]), false)); // earlier swings play out instead of vanishing');
  return replace(t, 'radial.dispose(); soft.dispose(); reaverFx.dispose();', 'radial.dispose(); soft.dispose(); reaverFx.dispose(); kogitsuneSim.dispose();');
});

for (const route of ['next/js/', '_assets/r20261021-1/next/js/']) {
  edit(path.join(site, route, 'DXHU7cEs.js'), t => {
    // Anisotropy, preload skips and frustum culling: same lists as the other family knives.
    let n = 0;
    t = t.replace(/(\w+|J\.skin\?\.id\?)\.startsWith\('prime-karambit'\)\)/g, (_, v) =>
      (n++, `${v}.startsWith('prime-karambit')||${v}.startsWith('kogitsune'))`));
    assert.equal(n, 4, 'DXHU7cEs prime lists');
    return mark + t;
  });
  edit(path.join(site, route, 'OkAdunfX.js'), t => {
    t = replace(t, '/^prime-karambit/.test(window.__aimMeleeSkin||"")?3',
      '/^kogitsune/.test(window.__aimMeleeSkin||"")?3' + mark + ':/^prime-karambit/.test(window.__aimMeleeSkin||"")?3');
    return replace(t, '/^reaver-karambit/.test(window.__aimMeleeSkin||""))&&n.enabled',
      `/${killGate}/.test(window.__aimMeleeSkin||""))&&n.enabled`);
  });
}

const variants = [['', 'Standard', '#e8e2d6'], ['-red', 'Red', '#c0313a'], ['-pink', 'Pink', '#e07aa8'], ['-blue', 'Blue', '#3f7fd9'], ['-red-lv1', 'Red Lv1 (No VFX)', '#c0313a']];
edit(path.join(appDir, 'collection.js'), t => {
  const eol = t.includes('\r\n') ? '\r\n' : '\n';
  const anchor = '      { id: "prime-karambit-lv1", name: "Prime Karambit", family: "prime-karambit", swatch: "#d9d9de", variant: "Level 1" },' + eol;
  return replace(t, anchor, anchor + '      ' + mark + eol + variants.map(([s, label, swatch]) =>
    `      { id: "kogitsune${s}", name: "Kogitsune", family: "kogitsune", swatch: "${swatch}", variant: "${label}" },` + eol).join(''));
});
edit(path.join(appDir, 'local-customization.js'), t => {
  t = replace(t, "['prime-karambit-lv1','Prime Karambit (Level 1)'],",
    "['prime-karambit-lv1','Prime Karambit (Level 1)']," + mark + variants.map(([s, label]) => `['kogitsune${s}','Kogitsune (${label})'],`).join(''));
  return replace(t, "&&!/^reaver-karambit/.test(window.__aimMeleeSkin||''))return false;",
    `&&!/${killGate}/.test(window.__aimMeleeSkin||''))return false;`);
});
// One sound pack for all chromas (Lv2 events).
edit(path.join(appDir, 'fan-audio.js'), t => replace(t, "if(/^prime-karambit/.test(id))",
  "if(/^kogitsune/.test(id))return 'melee-kogitsune';" + mark + "if(/^prime-karambit/.test(id))"));
