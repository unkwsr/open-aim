import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { mkdtempSync, readFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join, resolve } from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';
import { CODE_ALPHABET, CODE_LENGTH, formatNginxInclude, generateCode } from './dev-access.mjs';

const here = fileURLToPath(new URL('.', import.meta.url));
const script = resolve(here, 'dev-access.mjs');
const nginxConf = resolve(here, 'server/aimval-nginx.conf');

test('generateCode produces 8 unambiguous uppercase alphanumeric characters', () => {
    for (let i = 0; i < 50; ++i) {
        const code = generateCode();
        assert.equal(code.length, CODE_LENGTH);
        assert.match(code, /^[A-Z0-9]{8}$/);
        for (const ch of code) {
            assert.ok(CODE_ALPHABET.includes(ch));
            assert.ok(!'0O1IlL'.includes(ch), `Ambiguous char ${ch} in ${code}`);
        }
    }
});

test('dev-access.mjs rotate and show against --root temp folder', () => {
    const root = mkdtempSync(join(tmpdir(), 'aimval-dev-access-'));
    try {
        const code1 = execFileSync(process.execPath, [script, 'rotate', '--root', root], {
            encoding: 'utf8',
        }).trim();
        assert.equal(code1.length, CODE_LENGTH);
        const include1 = readFileSync(join(root, 'etc/nginx/aimval-dev-access.conf'), 'utf8');
        assert.equal(include1, formatNginxInclude(code1));
        const state1 = JSON.parse(readFileSync(join(root, 'opt/aimval/dev-access.json'), 'utf8'));
        assert.equal(state1.code, code1);
        assert.ok(!Number.isNaN(Date.parse(state1.rotatedAt)));

        const shown = execFileSync(process.execPath, [script, 'show', '--root', root], {
            encoding: 'utf8',
        }).trim();
        assert.equal(shown, code1);

        const code2 = execFileSync(process.execPath, [script, 'rotate', '--root', root], {
            encoding: 'utf8',
        }).trim();
        assert.equal(code2.length, CODE_LENGTH);
        const include2 = readFileSync(join(root, 'etc/nginx/aimval-dev-access.conf'), 'utf8');
        assert.equal(include2, formatNginxInclude(code2));
        const shown2 = execFileSync(process.execPath, [script, 'show', '--root', root], {
            encoding: 'utf8',
        }).trim();
        assert.equal(shown2, code2);
    } finally {
        rmSync(root, { recursive: true, force: true });
    }
});

test('aimval-nginx.conf gates only dev manifest with X-AimVal-Access', () => {
    const conf = readFileSync(nginxConf, 'utf8');
    let depth = 0;
    for (const line of conf.split(/\r?\n/)) {
        const stripped = line.replace(/#.*$/, '');
        for (const ch of stripped) {
            if (ch === '{') ++depth;
            else if (ch === '}') --depth;
            assert.ok(depth >= 0, 'Unbalanced closing brace in aimval-nginx.conf');
        }
    }
    assert.equal(depth, 0, 'Unclosed brace in aimval-nginx.conf');
    assert.match(conf, /map \$http_x_aimval_access \$aimval_dev_allowed\s*\{/);
    assert.match(conf, /include \/etc\/nginx\/aimval-dev-access\.conf;/);
    assert.match(conf, /location = \/aimval\/dev\/manifest\.json\s*\{[\s\S]*?if \(\$aimval_dev_allowed = 0\) \{ return 403; \}/);
    assert.match(conf, /add_header Vary "X-AimVal-Access" always;/);
    assert.match(conf, /location ~ "\^\/aimval\/\(\?<aimval_manifest>channels\\\.json\|live\/manifest\\\.json\)\$"/);
    assert.match(conf, /location = \/aimval\/setup\/AimValSetup\.exe/);
    assert.doesNotMatch(conf, /aimval_key_allowed/);
    assert.doesNotMatch(conf, /X-AimVal-Key/);
});
