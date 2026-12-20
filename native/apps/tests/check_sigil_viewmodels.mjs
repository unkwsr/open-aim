import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { mkdirSync, readFileSync } from 'node:fs';
import { join, resolve } from 'node:path';

const [client, content, output] = process.argv.slice(2).map(path => resolve(path));
assert.ok(client && content && output,
    'Usage: node apps/tests/check_sigil_viewmodels.mjs <client dir> <installed content dir> <output dir>');
const appdata = join(output, 'appdata');
mkdirSync(appdata, { recursive: true });
const env = {
    ...process.env,
    APPDATA: appdata,
    AIMVAL_ASSETS: '',
    AIMVAL_UPSTREAM: join(content, 'upstream'),
    AIMVAL_PACK_ROOT: join(content, 'packs'),
};
for (const skin of ['vct-2026-sigil-green', 'vct-2026-sigil-purple-red']) {
    const shot = join(output, skin + '.png');
    const result = spawnSync(join(client, 'aimval-engine.exe'), [
        '--shot', 'ascent', '0', '--state', 'fire', '--viewmodel', skin, '--out', shot,
    ], { cwd: client, env, timeout: 30_000, windowsHide: true, stdio: 'inherit' });
    if (result.error) throw result.error;
    assert.equal(result.status, 0, `${skin} failed to render`);
    assert.equal(readFileSync(shot).subarray(0, 8).toString('hex'), '89504e470d0a1a0a');
    console.log(shot);
}
