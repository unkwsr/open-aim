// Registers the Reaver Karambit family (assets from tools/import-reaver-karambit.cjs + import-reaver-karambit-fx.cjs).
// usage: node tools/patch-reaver-karambit.cjs [site dir] [app js dir]
//   repo:      defaults (app/site, app)
//   installed: <install>/resources/site <extracted app.asar>
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const root = path.resolve(__dirname, '..');
const site = path.resolve(process.argv[2] || path.join(root, 'app/site'));
const appDir = path.resolve(process.argv[3] || path.join(root, 'app'));
const mark = '/* reaver-karambit-v3 */';

function edit(file, transform) {
  let before = fs.readFileSync(file, 'utf8');
  if (before.includes(mark)) return console.log('already patched', file);
  const backup = file + '.reaver-backup';
  // an older reaver patch is redone from the untouched original
  if (/reaver-karambit-v\d/.test(before)) { assert.ok(fs.existsSync(backup), 'no backup for ' + file); before = fs.readFileSync(backup, 'utf8'); }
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

edit(path.join(site, 'aim-viewmodel/vct-sigil-materials.mjs'), t => {
  t = replace(t, '    /^phaseguard-splitter(-blue|-black|-gold)?$/.test(id);',
    '    /^reaver-karambit(-red|-black|-white|-lv1)?$/.test(id) || ' + mark + '\n    /^phaseguard-splitter(-blue|-black|-gold)?$/.test(id);');
  return replace(t, "/^phaseguard-splitter/.test(String(id)) ? 'phaseguard-splitter' :",
    "/^reaver-karambit/.test(String(id)) ? 'reaver-karambit' : /^phaseguard-splitter/.test(String(id)) ? 'phaseguard-splitter' :");
});

// Effect parts flagged dark (Valorant's grey-transmittance smoke) darken instead of adding light.
edit(path.join(site, 'aim-viewmodel/prime-kunai.mjs'), t => {
  t = replace(t, '  AdditiveBlending, BufferAttribute,', '  AdditiveBlending, NormalBlending, BufferAttribute,');
  t = replace(t, 'blending: AdditiveBlending, side: DoubleSide,', 'blending: part.dark ? NormalBlending : AdditiveBlending, side: DoubleSide,');
  t = replace(t, 'if (e.part.soft) e.material.opacity *= .5;',
    'if (e.part.soft) e.material.opacity *= .5; if (e.part.opacity != null) e.material.opacity *= e.part.opacity; ' + mark);
  // Parts with part.fx use the Reaver effect material (aim-viewmodel/reaver-fx-material.mjs) and their own curves.
  t = replace(t, "} from '/studio/vendor/three.module.js';",
    "} from '/studio/vendor/three.module.js';\nimport { createReaverFx } from '/aim-viewmodel/reaver-fx-material.mjs';");
  t = replace(t, 'soft = softTexture(), textures = new Map(), geometries = new Map();',
    'soft = softTexture(), textures = new Map(), geometries = new Map(), reaverFx = createReaverFx(soft);');
  t = replace(t, "      if (part.kind === 'mesh') {",
    "      if (part.fx && part.kind === 'mesh') { material = reaverFx.material(part); object = new Mesh(geometry(part), material); }\n      else if (part.kind === 'mesh') {");
  t = replace(t, '      const u = local / life;', '      const u = local / life;\n      if (e.part.fx) { reaverFx.update(e.material, e.part, u, local); continue; }');
  return replace(t, 'radial.dispose(); soft.dispose();', 'radial.dispose(); soft.dispose(); reaverFx.dispose();');
});

for (const route of ['next/js/', '_assets/r20261021-1/next/js/']) {
  edit(path.join(site, route, 'DXHU7cEs.js'), t => {
    // Anisotropy, preload skips and frustum culling: same lists as the other family knives.
    let n = 0;
    t = t.replace(/(\w+|J\.skin\?\.id\?)\.startsWith\('phaseguard-splitter'\)\)/g, (_, v) =>
      (n++, `${v}.startsWith('phaseguard-splitter')||${v}.startsWith('reaver-karambit'))`));
    assert.equal(n, 4, 'DXHU7cEs phaseguard lists');
    return mark + t;
  });
  edit(path.join(site, route, 'OkAdunfX.js'), t => {
    t = replace(t, '/^phaseguard-splitter/.test(window.__aimMeleeSkin||"")?5',
      '/^reaver-karambit/.test(window.__aimMeleeSkin||"")?3' + mark + ':/^phaseguard-splitter/.test(window.__aimMeleeSkin||"")?5');
    // Reaver knife kills get the standard kill sounds (other knives stay silent, as upstream).
    return replace(t, 'weapon&&weapon!=="melee"&&weapon!=="knife"&&n.enabled',
      'weapon&&(weapon!=="melee"&&weapon!=="knife"||/^reaver-karambit/.test(window.__aimMeleeSkin||""))&&n.enabled');
  });
}

const variants = [['', 'Purple', '#7b5cff'], ['-red', 'Red', '#c0313a'], ['-black', 'Black', '#1c1a24'], ['-white', 'White', '#e8edf0'],
  ['-lv1', 'Level 1', '#5a5368']];
edit(path.join(appDir, 'collection.js'), t => {
  const eol = t.includes('\r\n') ? '\r\n' : '\n';
  const anchor = '      { id: "phaseguard-splitter-gold", name: "Phaseguard Splitter", family: "phaseguard-splitter", swatch: "#d99414", variant: "Gold" },' + eol;
  return replace(t, anchor, anchor + '      ' + mark + eol + variants.map(([s, label, swatch]) =>
    `      { id: "reaver-karambit${s}", name: "Reaver Karambit", family: "reaver-karambit", swatch: "${swatch}", variant: "${label}" },` + eol).join(''));
});
edit(path.join(appDir, 'local-customization.js'), t => {
  t = replace(t, "['phaseguard-splitter-gold','Phaseguard Splitter (Gold)'],",
    "['phaseguard-splitter-gold','Phaseguard Splitter (Gold)']," + mark +
    variants.map(([s, label]) => `['reaver-karambit${s}','Reaver Karambit (${label})'],`).join(''));
  return replace(t, "if(!weapon||weapon==='melee'||weapon==='knife')return false;",
    "if(!weapon||(weapon==='melee'||weapon==='knife')&&!/^reaver-karambit/.test(window.__aimMeleeSkin||''))return false;");
});
// Sound packs from tools/build-reaver-karambit-audio.py.
edit(path.join(appDir, 'fan-audio.js'), t => replace(t, "if(/^phaseguard-splitter/.test(id))",
  "if(/^reaver-karambit/.test(id))return id==='reaver-karambit-lv1'?'melee-reaver-karambit-lv1':'melee-reaver-karambit';" + mark + "if(/^phaseguard-splitter/.test(id))"));
