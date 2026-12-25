const { test } = require('node:test');
const assert = require('node:assert/strict');
const { createAimvalBoards } = require('../app/aimval-boards');

const code = 'a'.repeat(16);
const entry = (name, score, seconds = 30) => ({ name, score, seconds, accuracy: 0.5, createdUtc: '2026-12-25T00:00:00.000Z' });
const board = () => ({ top: [{ rank: 1, name: 'A', score: 900, seconds: 30, run: true }, { rank: 2, name: 'B', score: 700, seconds: 30, mine: true }],
  me: { rank: 2, score: 700, seconds: 30 }, players: 2 });
const online = (calls = []) => createAimvalBoards({ fetchImpl: async url => {
  calls.push(url);
  return new Response(JSON.stringify(url.includes('/scores?')
    ? { top: [entry('X', 1000), entry('Y', 800), { name: 'broken', score: 'x' }], playerCount: 2 }
    : { boards: { [code]: { players: 2, leader: entry('X', 1000) } } }));
} });

test('AIMVAL scores are ranked with openVaim scores and labelled', async () => {
  const calls = [], boards = online(calls), before = board();
  const merged = await boards.merge(code, before, 5);
  assert.deepEqual(merged.top.map(r => [r.rank, r.name, r.place]),
    [[1, 'X (AIMVAL)', undefined], [2, 'A', 1], [3, 'Y (AIMVAL)', undefined], [4, 'B', 2]]);
  assert.equal(merged.top[0].accuracy, 50);
  assert.equal(merged.me.rank, 4);
  assert.equal(merged.players, 4);
  assert.deepEqual(before, board());
  assert.equal((await boards.merge(code, board(), 2)).top.length, 2);
  assert.equal(calls.length, 1);
});
test('the board list gets the best leader, all players and your shared rank', async () => {
  const { boards, mine } = await online().mergeIndex(
    { [code]: { players: 2, leader: { name: 'A', score: 900, seconds: 30 } } }, { [code]: { rank: 2, score: 700, seconds: 30 } });
  assert.equal(boards[code].leader.name, 'X (AIMVAL)');
  assert.equal(boards[code].players, 4);
  assert.equal(mine[code].rank, 4);
});
test('a slow or broken AIMVAL is asked once a minute, not once per board', async () => {
  let time = 0, calls = 0;
  const boards = createAimvalBoards({ now: () => time, fetchImpl: async () => { calls++; throw new Error('timeout'); } });
  await boards.mergeIndex({}, {});
  for (const c of ['b', 'c', 'd']) assert.deepEqual(await boards.merge(c.repeat(16), board(), 5), board());
  assert.equal(calls, 1);
  time = 60_000;
  await boards.merge(code, board(), 5);
  assert.equal(calls, 2);
});
test('a drill AIMVAL does not have leaves the other boards working', async () => {
  const boards = createAimvalBoards({ fetchImpl: async url => url.includes('b'.repeat(16)) ? new Response('{}', { status: 404 }) :
    new Response(JSON.stringify({ top: [entry('X', 1000)], playerCount: 1 })) });
  assert.deepEqual(await boards.merge('b'.repeat(16), board(), 5), board());
  assert.equal((await boards.merge(code, board(), 5)).top[0].name, 'X (AIMVAL)');
});
test('boards stay as they were when AIMVAL cannot be reached', async () => {
  for (const fetchImpl of [async () => { throw new Error('offline'); }, async () => new Response('down', { status: 503 }), async () => new Response('<html>')]) {
    const boards = createAimvalBoards({ fetchImpl });
    assert.deepEqual(await boards.merge(code, board(), 5), board());
    assert.deepEqual(await boards.mergeIndex({}, {}), { boards: {}, mine: {} });
  }
});
