import assert from 'node:assert/strict';
import test from 'node:test';
import { mergeFlagNotes, readFlags } from './flag-scenes.mjs';

const doc = () => ({
  map: 'ascent',
  revision: 4,
  setups: [
    { id: 'a-main', name: 'A main', notes: 'Existing note', sides: {} },
    { id: 'b-site', name: 'B site', sides: {} }
  ]
});

const flag = (scene, reason, extra = {}) => ({
  time: 1764800000, room: '0'.repeat(32), map: 'ascent', scene,
  round: 7, seat: 0, reason, tick: 900, ...extra
});

test('flag notes are appended once to the matching website scene', () => {
  const original = doc();
  const flags = [flag('a-main', 'seenAtSpawn')];
  const first = mergeFlagNotes(original, flags);
  assert.equal(first.merged, 1);
  assert.equal(first.unknown, 0);
  assert.match(original.setups[0].notes, /^Existing note\nFlag: seen at spawn \(round 7, seat 1, 2025-12-03 22:13 UTC\)$/);
  assert.equal(original.setups[1].notes, undefined);

  const second = mergeFlagNotes(original, flags);
  assert.equal(second.merged, 0);
  assert.equal(second.duplicates, 1);
});

test('unknown scenes, old flags and other reasons are handled', () => {
  const original = doc();
  const result = mergeFlagNotes(original, [
    flag('missing', 'unfairAngle'),
    flag('b-site', 'stuckSpawn', { time: 100, seat: 1 })
  ], { since: 200 });
  assert.equal(result.unknown, 1);
  assert.equal(result.old, 1);
  assert.equal(result.merged, 0);

  const current = mergeFlagNotes(original, [flag('b-site', 'other', { seat: 1 })]);
  assert.equal(current.merged, 1);
  assert.match(original.setups[1].notes, /Flag: other \(round 7, seat 2/);
});

test('the flags file parser keeps known reasons and rejects broken lines', () => {
  const parsed = readFlags([
    JSON.stringify(flag('a-main', 'stuckSpawn')),
    '',
    JSON.stringify(flag('b-site', 'made-up'))
  ].join('\n'));
  assert.equal(parsed.length, 2);
  assert.equal(parsed[0].reason, 'stuckSpawn');
  assert.equal(parsed[1].reason, 'other');

  assert.throws(() => readFlags('{'), /line 1 is not JSON/);
  assert.throws(() => readFlags('[]'), /line 1 is not an object/);
});

test('a full notes field reports overflow instead of breaking the website save', () => {
  const original = doc();
  original.setups[0].notes = 'x'.repeat(3990);
  const result = mergeFlagNotes(original, [flag('a-main', 'other')]);
  assert.equal(result.merged, 0);
  assert.equal(result.overflow, 1);
  assert.equal(original.setups[0].notes.length, 3990);
});

test('a scene file without setups is rejected', () => {
  assert.throws(() => mergeFlagNotes({}, []), /setups array/);
});
