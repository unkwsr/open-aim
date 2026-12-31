const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');

const dir = path.join(__dirname, '../app/i18n');
const runtime = fs.readFileSync(path.join(dir, 'runtime.js'), 'utf8');
const fields = [
  ['First-person legs', 'See your agent’s legs when looking down'],
  ['Leg field of view', 'Match the world camera or set a separate horizontal FOV'],
  ['Leg position', 'Distance from the camera back to your hips'],
];

for (const code of ['en', 'ko', 'ja', 'zh', 'ru', 'pt-BR', 'es-419']) {
  test('camera settings use the ' + code + ' catalog', () => {
    const strings = code === 'en' ? {} : JSON.parse(fs.readFileSync(path.join(dir, code + '.json'), 'utf8'));
    const window = { __aimLangPack: { code, strings }, addEventListener() {} };
    const document = { documentElement: { dataset: {} }, addEventListener() {} };
    vm.runInNewContext(runtime, { window, document, MutationObserver: class { observe() {} }, setTimeout() {} });
    const t = window.__aimLang.t;
    for (const label of ['Camera FOV', 'Body camera distance', 'Default 103°. Aiming down sights keeps the original zoom.',
      'Pull back from Jett’s body. Default 0 cm.', 'Match camera FOV', ...fields.map(f => f[0])]) {
      assert.equal(t(label), code === 'en' ? label : strings[label]);
    }
    for (const [, hint] of fields) {
      const shown = t(hint + '. Native rounds only');
      assert.ok(shown.includes(code === 'en' ? hint : strings[hint]));
      assert.ok(shown.includes(code === 'en' ? 'Native rounds only' : strings['Native rounds only']));
    }
    assert.equal(t('22 cm'), code === 'en' ? '22 cm' : strings['{} cm'].replace('{}', '22'));
    const pickerHint = '1-8 or click to pick · arrows + Enter · N or Esc to close';
    if (code !== 'en') assert.notEqual(t(pickerHint), pickerHint);
    assert.equal(t('A missing camera label'), 'A missing camera label');
  });
}
