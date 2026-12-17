// Registers the Prime//2.0 Karambit (assets from tools/import-prime-karambit.cjs + import-prime-karambit-fx.cjs).
// Applies on top of tools/patch-reaver-karambit.cjs (its anchors are the Reaver lines), so run that one first.
// usage: node tools/patch-prime-karambit.cjs <site dir> <app js dir (extracted app.asar)>
// Melee kills stay silent, as upstream (user's choice).
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const [siteArg, appArg] = process.argv.slice(2);
assert(siteArg && appArg, 'usage: patch-prime-karambit.cjs <site dir> <app js dir>');
const site = path.resolve(siteArg), appDir = path.resolve(appArg);
const mark = '/* prime-karambit-v1 */';

function edit(file, transform) {
  let before = fs.readFileSync(file, 'utf8');
  if (before.includes(mark)) return console.log('already patched', file);
  const backup = file + '.prime-karambit-backup';
  // an older prime-karambit patch is redone from the file as it was before it
  if (/prime-karambit-v\d/.test(before)) { assert.ok(fs.existsSync(backup), 'no backup for ' + file); before = fs.readFileSync(backup, 'utf8'); }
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

// Each level is its own family: the .bin/.motions are the same, the .equip differs (Lv2 spins the knife open).
edit(path.join(site, 'aim-viewmodel/vct-sigil-materials.mjs'), t => {
  t = replace(t, '    /^phaseguard-splitter(-blue|-black|-gold)?$/.test(id);',
    '    /^prime-karambit(-lv1)?$/.test(id) || ' + mark + '\n    /^phaseguard-splitter(-blue|-black|-gold)?$/.test(id);');
  return replace(t, "/^reaver-karambit/.test(String(id)) ? 'reaver-karambit' :",
    "/^reaver-karambit/.test(String(id)) ? 'reaver-karambit' : /^prime-karambit(-lv1)?$/.test(String(id)) ? String(id) :");
});

// Effects hang off the folding blade (Blade_Rotate) and the knife component (MasterWeapon = the skinned mesh's frame).
edit(path.join(site, 'aim-viewmodel/prime-kunai.mjs'), t => replace(t,
  "const knifeBones = { Root: byName('Root'), Ro_jiont_A: byName('Ro_jiont_A'), Ro_jiont_B: byName('Ro_jiont_B') };",
  "const knifeBones = { Root: byName('Root'), Ro_jiont_A: byName('Ro_jiont_A'), Ro_jiont_B: byName('Ro_jiont_B'), " +
  "Blade_Rotate: byName('Blade_Rotate'), MasterWeapon: byName('Skeleton')?.parent ?? byName('Root') }; " + mark));

for (const route of ['next/js/', '_assets/r20261021-1/next/js/']) {
  edit(path.join(site, route, 'DXHU7cEs.js'), t => {
    // Anisotropy, preload skips and frustum culling: same lists as the other family knives.
    let n = 0;
    t = t.replace(/(\w+|J\.skin\?\.id\?)\.startsWith\('reaver-karambit'\)\)/g, (_, v) =>
      (n++, `${v}.startsWith('reaver-karambit')||${v}.startsWith('prime-karambit'))`));
    assert.equal(n, 4, 'DXHU7cEs reaver lists');
    return mark + t;
  });
  edit(path.join(site, route, 'OkAdunfX.js'), t => replace(t, '/^reaver-karambit/.test(window.__aimMeleeSkin||"")?3',
    '/^prime-karambit/.test(window.__aimMeleeSkin||"")?3' + mark + ':/^reaver-karambit/.test(window.__aimMeleeSkin||"")?3'));
}

const variants = [['', 'Level 2', '#e3b23c'], ['-lv1', 'Level 1', '#d9d9de']];
edit(path.join(appDir, 'collection.js'), t => {
  const eol = t.includes('\r\n') ? '\r\n' : '\n';
  const anchor = '      { id: "reaver-karambit-lv1", name: "Reaver Karambit", family: "reaver-karambit", swatch: "#5a5368", variant: "Level 1" },' + eol;
  return replace(t, anchor, anchor + '      ' + mark + eol + variants.map(([s, label, swatch]) =>
    `      { id: "prime-karambit${s}", name: "Prime Karambit", family: "prime-karambit", swatch: "${swatch}", variant: "${label}" },` + eol).join(''));
});
edit(path.join(appDir, 'local-customization.js'), t => replace(t, "['reaver-karambit-lv1','Reaver Karambit (Level 1)'],",
  "['reaver-karambit-lv1','Reaver Karambit (Level 1)']," + mark + variants.map(([s, label]) => `['prime-karambit${s}','Prime Karambit (${label})'],`).join('')));
// Sound packs from tools/build-prime-karambit-audio.py.
edit(path.join(appDir, 'fan-audio.js'), t => replace(t, "if(/^reaver-karambit/.test(id))",
  "if(/^prime-karambit/.test(id))return id==='prime-karambit-lv1'?'melee-prime-karambit-lv1':'melee-prime-karambit';" + mark + "if(/^reaver-karambit/.test(id))"));
