import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { mkdtempSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import test from 'node:test';

import { createWorkshop } from '../workshop.mjs';

const doc = {
    schemaVersion: 2,
    meta: { id: 'studio-test', name: 'Test drill', seed: 1, createdAt: 0 },
    environment: { map: 'ascent', fogEnabled: false },
    blocks: [],
    spawners: [],
    actors: [],
    rules: { duration: 60, scoring: 'kills', weapon: 'vandal' }
};

async function start(t, options = {}) {
    const directory = mkdtempSync(join(tmpdir(), 'aimval-workshop-'));
    const workshop = createWorkshop({
        dbPath: join(directory, 'workshop.db'),
        maps: ['ascent', 'bonsai'],
        adminToken: 'fixture-admin',
        discord: {
            clientId: 'client',
            clientSecret: 'secret',
            redirectUri: 'http://127.0.0.1:7420/callback'
        },
        exchange: async ({ code }) => code === 'good-code'
            ? { id: 'discord-1', name: 'Fixture Player' }
            : null,
        ...options
    });
    await new Promise(resolve => workshop.listen(0, '127.0.0.1', resolve));
    const base = `http://127.0.0.1:${workshop.server.address().port}`;
    t.after(async () => {
        await workshop.close();
        rmSync(directory, { recursive: true, force: true });
    });
    return { workshop, base };
}

async function request(base, path, { method = 'GET', token, admin, body } = {}) {
    const response = await fetch(base + path, {
        method,
        headers: {
            ...(body ? { 'Content-Type': 'application/json' } : {}),
            ...(token ? { Authorization: `Bearer ${token}` } : {}),
            ...(admin ? { 'X-Workshop-Admin': admin } : {})
        },
        body: body ? JSON.stringify(body) : undefined
    });
    const json = await response.json();
    return { status: response.status, json, text: JSON.stringify(json) };
}

async function login(base) {
    const result = await request(base, '/v1/auth/discord/exchange', {
        method: 'POST',
        body: { code: 'good-code', verifier: 'v'.repeat(43) }
    });
    assert.equal(result.status, 200);
    assert.match(result.json.token, /^[0-9a-f]{64}$/);
    return result.json.token;
}

async function publish(base, token, extra = {}) {
    return request(base, '/v1/workshop', {
        method: 'POST',
        token,
        body: { title: 'Test drill', description: 'A drill', mapId: 'ascent', doc, ...extra }
    });
}

test('health is public and reports sign in state', async t => {
    const { base } = await start(t);
    const result = await request(base, '/v1/health');
    assert.equal(result.status, 200);
    assert.deepEqual(result.json, {
        ok: true, service: 'aimval-workshop', formatVersion: 1, discordConfigured: true
    });
});

test('publishing needs sign in and a valid schema 2 document', async t => {
    const { base } = await start(t);
    assert.equal((await publish(base, '')).status, 401);
    const token = await login(base);
    const badSchema = await publish(base, token, { doc: { ...doc, schemaVersion: 1 } });
    assert.equal(badSchema.status, 400);
    const badMap = await publish(base, token, {
        doc: { ...doc, environment: { map: 'nope' } }
    });
    assert.equal(badMap.status, 400);
    const oversized = await publish(base, token, {
        doc: { ...doc, meta: { ...doc.meta, name: 'x'.repeat(101 * 1024) } }
    });
    assert.equal(oversized.status, 413);
});

test('approved drills are public, pending ones are not', async t => {
    const { base } = await start(t);
    const token = await login(base);
    const created = await publish(base, token, { shareCode: '0123456789abcdef' });
    assert.equal(created.status, 201);
    assert.deepEqual(created.json, { shareCode: '0123456789abcdef', status: 'pending' });
    assert.equal((await publish(base, token, { shareCode: '0123456789abcdef' })).status, 409);

    const pending = await request(base, '/v1/workshop?page=1');
    assert.equal(pending.json.items.length, 0);
    assert.equal((await request(base, '/v1/scenes/0123456789abcdef')).status, 404);

    const approved = await request(base, '/v1/moderation/0123456789abcdef', {
        method: 'POST',
        admin: 'fixture-admin',
        body: { status: 'approved', note: 'checked' }
    });
    assert.equal(approved.status, 200);
    assert.equal((await request(base, '/v1/moderation/0123456789abcdef', {
        method: 'POST', body: { status: 'approved' }
    })).status, 403);

    const list = await request(base, '/v1/workshop?page=1');
    assert.equal(list.json.items.length, 1);
    assert.equal(list.json.items[0].shareCode, '0123456789abcdef');
    assert.equal(list.json.items[0].name, 'Test drill');
    assert.equal(list.text.includes('discord-1'), false);
    assert.equal(list.text.includes('owner'), false);

    const scene = await request(base, '/v1/scenes/0123456789abcdef');
    assert.equal(scene.status, 200);
    assert.equal(scene.json.scene.authorNickname, 'Fixture Player');
    assert.match(scene.json.scene.authorUid, /^[0-9a-f]{16}$/);
    assert.notEqual(scene.json.scene.authorUid, 'discord-1');
    assert.equal(scene.json.scene.doc.schemaVersion, 2);
    assert.equal(scene.json.item.sceneKey, 'set-0123456789abcdef');
});

test('likes toggle once per account and stay public', async t => {
    const { base } = await start(t);
    const token = await login(base);
    await publish(base, token, { shareCode: 'aaaaaaaaaaaaaaaa' });
    await request(base, '/v1/moderation/aaaaaaaaaaaaaaaa', {
        method: 'POST', admin: 'fixture-admin', body: { status: 'approved' }
    });
    assert.equal((await request(base, '/v1/workshop/aaaaaaaaaaaaaaaa/like', {
        method: 'PUT'
    })).status, 401);
    let like = await request(base, '/v1/workshop/aaaaaaaaaaaaaaaa/like', {
        method: 'PUT', token
    });
    assert.equal(like.json.likes, 1);
    like = await request(base, '/v1/workshop/aaaaaaaaaaaaaaaa/like', { method: 'PUT', token });
    assert.equal(like.json.likes, 1);
    const publicLike = await request(base, '/v1/workshop/aaaaaaaaaaaaaaaa/like');
    assert.deepEqual(publicLike.json, { likes: 1, liked: false });
    like = await request(base, '/v1/workshop/aaaaaaaaaaaaaaaa/like', {
        method: 'DELETE', token
    });
    assert.equal(like.json.likes, 0);
});

test('leaderboards keep the best score and reject invalid values', async t => {
    const { base } = await start(t);
    const token = await login(base);
    await publish(base, token, { shareCode: 'bbbbbbbbbbbbbbbb' });
    await request(base, '/v1/moderation/bbbbbbbbbbbbbbbb', {
        method: 'POST', admin: 'fixture-admin', body: { status: 'approved' }
    });
    const score = {
        score: 100, seconds: 42, accuracy: 0.75, killed: 30, total: 40
    };
    const submit = await request(base, '/v1/workshop/bbbbbbbbbbbbbbbb/scores', {
        method: 'POST', token, body: score
    });
    assert.equal(submit.status, 200);
    assert.equal(submit.json.best.score, 100);
    const worse = await request(base, '/v1/workshop/bbbbbbbbbbbbbbbb/scores', {
        method: 'POST', token, body: { ...score, score: 50, seconds: 10 }
    });
    assert.equal(worse.json.best.score, 100);
    const better = await request(base, '/v1/workshop/bbbbbbbbbbbbbbbb/scores', {
        method: 'POST', token, body: { ...score, score: 200, seconds: 39 }
    });
    assert.equal(better.json.best.score, 200);
    for (const bad of [
        { ...score, score: Number.NaN },
        { ...score, accuracy: 2 },
        { ...score, killed: 41 },
        { ...score, seconds: -1 },
        { ...score, total: 2.5 }
    ]) {
        const result = await request(base, '/v1/workshop/bbbbbbbbbbbbbbbb/scores', {
            method: 'POST', token, body: bad
        });
        assert.equal(result.status, 400);
    }
    const board = await request(base, '/v1/workshop/bbbbbbbbbbbbbbbb/scores', { token });
    assert.equal(board.json.top.length, 1);
    assert.equal(board.json.top[0].score, 200);
    assert.equal(board.json.best.score, 200);
});

test('daily publish quota and logout invalidate access', async t => {
    const { base } = await start(t, { maxCodesPerDay: 2 });
    const token = await login(base);
    assert.equal((await publish(base, token)).status, 201);
    assert.equal((await publish(base, token)).status, 201);
    assert.equal((await publish(base, token)).status, 429);
    await request(base, '/v1/auth/logout', { method: 'POST', token });
    assert.equal((await publish(base, token)).status, 401);
});

test('the authorize URL uses PKCE and the configured redirect', async t => {
    const { base } = await start(t);
    const result = await request(base,
        '/v1/auth/discord/url?state=' + 's'.repeat(20) + '&challenge=' + 'c'.repeat(43));
    assert.equal(result.status, 200);
    const url = new URL(result.json.url);
    assert.equal(url.origin, 'https://discord.com');
    assert.equal(url.searchParams.get('client_id'), 'client');
    assert.equal(url.searchParams.get('code_challenge_method'), 'S256');
    assert.equal(url.searchParams.get('redirect_uri'), 'http://127.0.0.1:7420/callback');
    assert.equal(url.searchParams.get('scope'), 'identify');
});

test('the rate limit uses the nginx client address behind loopback', async t => {
    const { base } = await start(t, { addressRate: 1 });
    const call = address => fetch(`${base}/v1/health`, {
        headers: { 'X-Real-IP': address }
    });
    assert.equal((await call('203.0.113.5')).status, 200);
    assert.equal((await call('203.0.113.5')).status, 429);
    assert.equal((await call('203.0.113.6')).status, 200);
});

test('sessions store only a hash and expire', async t => {
    let clock = new Date('2026-01-01T00:00:00Z');
    const { base, workshop } = await start(t, { now: () => clock });
    const token = await login(base);
    const row = workshop.database.prepare('SELECT token_hash FROM sessions').get();
    assert.equal(row.token_hash, createHash('sha256').update(token).digest('hex'));
    assert.notEqual(row.token_hash, token);
    clock = new Date('2026-02-05T00:00:00Z');
    assert.equal((await publish(base, token)).status, 401);
});

test('a banned account cannot publish, like or score', async t => {
    const { base, workshop } = await start(t);
    const token = await login(base);
    await publish(base, token, { shareCode: 'cccccccccccccccc' });
    await request(base, '/v1/moderation/cccccccccccccccc', {
        method: 'POST', admin: 'fixture-admin', body: { status: 'approved' }
    });
    workshop.database.prepare('UPDATE users SET banned_at = ? WHERE discord_id = ?')
        .run(new Date().toISOString(), 'discord-1');
    assert.equal((await publish(base, token)).status, 403);
    assert.equal((await request(base, '/v1/workshop/cccccccccccccccc/like', {
        method: 'PUT', token
    })).status, 403);
    assert.equal((await request(base, '/v1/workshop/cccccccccccccccc/scores', {
        method: 'POST', token,
        body: { score: 1, seconds: 1, accuracy: 1, killed: 1, total: 1 }
    })).status, 403);
});

test('the publish quota resets after a day', async t => {
    let clock = new Date('2026-01-01T00:00:00Z');
    const { base } = await start(t, { maxCodesPerDay: 1, now: () => clock });
    const token = await login(base);
    assert.equal((await publish(base, token)).status, 201);
    assert.equal((await publish(base, token)).status, 429);
    clock = new Date('2026-01-02T01:00:00Z');
    assert.equal((await publish(base, token)).status, 201);
});
