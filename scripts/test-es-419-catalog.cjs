// es-419 is the first language the native HUD draws too (native/apps/client/hud_text.hpp), so its catalog
// must hold every line the HUD looks up, and every line must keep the variables of its English line.
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');

const root = path.join(__dirname, '..');
const strings = JSON.parse(fs.readFileSync(path.join(root, 'app/i18n/es-419.json'), 'utf8'));
const runtime = fs.readFileSync(path.join(root, 'app/i18n/runtime.js'), 'utf8');

const translate = () => {
  const window = { __aimLangPack: { code: 'es-419', strings }, addEventListener() {} };
  const document = { documentElement: { dataset: {} }, addEventListener() {} };
  vm.runInNewContext(runtime, { window, document, MutationObserver: class { observe() {} }, setTimeout() {} });
  return window.__aimLang.t;
};

test('every es-419 line keeps the variables of its English line', () => {
  for (const [english, spanish] of Object.entries(strings)) {
    assert.ok(typeof spanish === 'string' && spanish.trim(), 'empty: ' + english);
    const wanted = (english.match(/\{\}/g) || []).length;
    const numbered = new Set(spanish.match(/\{\d+\}/g) || []);
    const got = numbered.size || (spanish.match(/\{\}/g) || []).length;
    assert.equal(got, wanted, english);
  }
});

test('the native HUD font can draw every es-419 HUD line', () => {
  // The HUD bakes Latin-1 plus a few punctuation marks; see build_atlas in ingame_hud.cpp.
  for (const key of ['Next group in {} s', 'All waves', 'REPLAY · PAUSED', 'ROCKET HIT: TRY AGAIN', 'Magazine', 'COVERS DROP']) {
    assert.ok(strings[key], key);
    assert.match(strings[key], /^[\u0020-\u00ff]+$/, key);
  }
});

test('lines built from parts are translated whole', () => {
  const t = translate();
  assert.equal(t('Next group in 3.2 s'), 'Siguiente grupo en 3.2 s');
  assert.equal(t('Wave 2/5'), 'Oleada 2/5');
  assert.equal(t('Not on the leaderboard: enemy rank was changed'), 'Fuera de la clasificación: se cambió el rango de los enemigos');
});

test("the windows before the lobby are in Spanish on a Spanish system, and in English elsewhere", () => {
  const { startupText } = require("../app/startup-text");
  const { page, explain, translate } = require("../app/game-files");
  const es = page({ version: "1.2.3", icon: "", t: startupText("es-CO") });
  assert.match(es, /Versión 1\.2\.3/);
  assert.match(es, /Configurando openVaim/);
  assert.match(es, /"\{\} of \{\}":"\{\} de \{\}"/);
  assert.doesNotMatch(es, />(Try again|Close|Restart as admin)</);
  assert.match(page({ version: "1.2.3", icon: "" }), /Setting up openVaim/);
  const t = translate(startupText("es"));
  for (const error of [{ kind: "not-published", status: 404 }, { kind: "no-write" }, { code: "EBUSY", path: "x" }, { code: "ENOSPC", path: "x" },
    { message: "fetch failed" }, { name: "AbortError" }, { kind: "damaged" }, { kind: "server", status: 500 }, { message: "no matching copy" }, { message: "?" }]) {
    const before = explain(error, "1.2.3"), after = t(before, "1.2.3");
    assert.notEqual(after.title, before.title);
    assert.notEqual(after.body, before.body);
    assert.equal(after.body.includes("1.2.3"), before.body.includes("1.2.3"));
    assert.equal(after.detail, before.detail);
  }
});
