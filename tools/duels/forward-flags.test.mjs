import assert from 'node:assert/strict';
import { mkdtemp, readFile, readdir, rm, writeFile } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import test from 'node:test';
import { forwardFlags } from './forward-flags.mjs';

test('flag delivery retains the same work after an ambiguous acknowledgement', async t => {
  const outbox = await mkdtemp(join(tmpdir(), 'aimval-flags-'));
  t.after(() => rm(outbox, { recursive: true, force: true }));
  const flag = { id: 'ab'.repeat(16) + '-2-7-1', map: 'ascent', scene: 'b-site',
    reason: 'unfairAngle', time: 1_764_800_000, round: 7, seat: 1 };
  const filename = flag.id + '.json';
  await writeFile(join(outbox, filename), JSON.stringify(flag));
  await writeFile(join(outbox, 'unfinished.tmp'), 'incomplete');
  const attempts = [];
  const options = { outbox, endpoint: 'http://127.0.0.1:8173/internal/duels/', key: 'test',
    fetchFlag: async (url, init) => {
      assert.equal(url.pathname, '/internal/duels/ascent/flag');
      assert.equal(init.headers['x-dashboard-key'], 'test');
      attempts.push(JSON.parse(init.body));
      return Response.json({ delivered: attempts.length > 1 });
    } };
  assert.deepEqual(await forwardFlags(options), { delivered: 0, pending: 1 });
  assert.deepEqual(JSON.parse(await readFile(join(outbox, filename), 'utf8')), flag);
  assert.deepEqual(await forwardFlags(options), { delivered: 1, pending: 0 });
  assert.deepEqual(attempts, [flag, flag]);
  assert.deepEqual(await readdir(outbox), ['unfinished.tmp']);
});
