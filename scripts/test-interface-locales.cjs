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
const studio = fs.readFileSync(path.join(__dirname, '../app/studio/studio.js'), 'utf8');
const customControls = studio.slice(studio.indexOf('function adCustomFields('), studio.indexOf('function botPanel('));
const adLabels = [...customControls.matchAll(/field\(prefix \+ "([^"]+)"/g)].map(m => m[1]);
const adHints = [...customControls.matchAll(/"((?:\\.|[^"\\])*)"/g)].map(m => m[1])
  .filter(text => text.length > 30 && /^[A-Z]/.test(text) && text.endsWith('.'));
const adModeHints = [...studio.matchAll(/"([^"\r\n]*Custom times each direction[^"\r\n]*)"/g)].map(m => m[1]);
assert.equal(adLabels.length, 6, 'audit all six Custom A-D controls');
assert.equal(adHints.length, 5, 'audit every Custom A-D help paragraph');
const peekHints = [
  'How far it strafes A-D at the peek spot, end to end (default 1.8 m). This sets every spot; drag the orange dots at a spot to change just that one.',
  'A wall is in the way: it strafes 2.4 m here (the red part is cut off). Or drag the orange end dots on the map.',
  'It turns to keep facing you; its A-D strafe runs across your view.',
  'It turns to keep facing you.',
  'Holds that direction while it peeks and strafes A-D along its own left and right. Drag the white dot in front of the bot on the map, or use the slider.',
  'Holds that direction while it peeks. Drag the white dot in front of the bot on the map, or use the slider.',
];
const randomZoneHint = studio.match(/"(Each peek swings out[^"\r\n]+)"/)[1];
const arrivalShotHint = studio.match(/"(Chance to shoot during the arrival stop[^"\r\n]+)"/)[1];
const orbitFields = studio.slice(studio.indexOf('function orbitFields('), studio.indexOf('function adCustomFields('));
const orbitStrings = [...orbitFields.matchAll(/"([^"\r\n]+)"/g)].map(m => m[1])
  .filter(s => /^[A-Z0-9]/.test(s) && !['Faces', 'Always faces you'].includes(s));
// Use the actual panel text, including combinations of spots, turns and notes.
const spotsSource = studio.slice(studio.indexOf('  const what =', studio.indexOf('function randomSpotsGroup(')),
  studio.indexOf('  return h(', studio.indexOf('function randomSpotsGroup(')));
const spotHelp = new Function('b', 'extra', 'turns', 'S', spotsSource + '\nreturn help + note;');
const randomSpotHints = [];
for (const move of ['peek', 'cross', 'strafe', 'copycat']) {
  for (const extra of [0, 1, 4]) {
    for (const turns of [false, true]) {
      for (const goal of ['clear', 'kills']) {
        for (const options of [{}, { tradeOf: 'other' }, { trigger: {} }]) {
          randomSpotHints.push(spotHelp({ move, ...options }, extra, turns, { drill: { round: { goal } } }));
        }
      }
    }
  }
}

for (const code of ['en', 'ko', 'ja', 'zh', 'ru', 'pt-BR']) {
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
    for (const prefix of ['', 'At the peek: ', 'While fighting: ']) {
      for (const label of adLabels) {
        const key = prefix + label;
        if (code !== 'en') assert.ok(strings[key], `${code}: missing ${key}`);
        assert.equal(t(key), code === 'en' ? key : strings[key]);
      }
    }
    for (const hint of [...adHints, ...adModeHints]) {
      if (code !== 'en') assert.ok(strings[hint], `${code}: missing ${hint}`);
      assert.equal(t(hint), code === 'en' ? hint : strings[hint]);
    }
    assert.equal(t('up to 5'), code === 'en' ? 'up to 5' : strings['up to {}'].replace('{}', '5'));
    for (const hint of [...peekHints, ...orbitStrings, 'Orbit', 'Orbit 2', 'Moves along a circular arc',
      'Moves around a fixed center. Full circles loop; shorter arcs go back and forth.',
      randomZoneHint, arrivalShotHint, 'Shoot first at peek', ...randomSpotHints, 'Faces', 'Always faces you', 'A direction I pick',
      'Drag the white dot in front of the bot on the map, or use the slider.']) {
      if (code === 'en') assert.equal(t(hint), hint);
      else assert.notEqual(t(hint), hint, `${code}: untranslated peek help: ${hint}`);
    }
  });
}
