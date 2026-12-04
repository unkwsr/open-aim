const assert = require('node:assert/strict');
const { once } = require('node:events');
const { request } = require('node:http');
const { test } = require('node:test');

async function fixture(t, settings = {}) {
    const { createLobby } = await import('../lobby.mjs');
    const active = new Set();
    let roomNumber = 0;
    const lobby = createLobby({
        secret: 'test fixture secret used only in this process',
        address: 'game.example.test',
        gamePort: 7000,
        create: async () => {
            const room = (++roomNumber).toString(16).padStart(32, '0');
            active.add(room);
            return room;
        },
        exists: async ({ room }) => active.has(room),
        ...settings
    });
    lobby.listen(0);
    await once(lobby.server, 'listening');
    assert.equal(lobby.server.address().address, '127.0.0.1');
    const base = `http://127.0.0.1:${lobby.server.address().port}/aimval/lobby`;
    t.after(() => new Promise(resolve => lobby.server.close(resolve)));
    return {
        active,
        base,
        async call(route, body, ip) {
            const result = await fetch(base + route, {
                method: body === undefined ? 'GET' : 'POST',
                headers: ip ? { 'X-Real-IP': ip } : {},
                body: body === undefined ? undefined : JSON.stringify(body)
            });
            assert.equal(result.headers.get('cache-control'), 'no-store');
            return [result.status, await result.json()];
        }
    };
}

test('creates codes, issues fresh scoped tokens, and frees closed room slots', async t => {
    const { call, active } = await fixture(t, { maxCodes: 1, sweepMs: 10 });
    const room = { map: 'ascent', mode: 'duel' };
    assert.deepEqual(await call('/health'), [200, { ok: true }]);
    const [created, { code }] = await call('/rooms', room);
    assert.equal(created, 201);
    assert.match(code, /^[2-9A-HJ-NP-Z]{6}$/);
    assert.equal((await call('/rooms', room))[0], 503);
    const [described, metadata] = await call('/join', { code, describe: true });
    assert.equal(described, 200);
    assert.equal(metadata.map, room.map);
    assert.equal(metadata.token, undefined);
    const [joined, result] = await call('/join', { code });
    assert.equal(joined, 200);
    assert.equal(result.address, 'game.example.test');
    assert.equal(result.port, 7000);
    assert.equal(result.map, room.map);
    assert.equal(result.mode, room.mode);
    assert.equal(result.weapon, 'vandal');
    assert.match(result.token, /^[0-9a-f]{112}$/);
    assert.equal(result.token.slice(0, 32), [...active][0]);
    const [, second] = await call('/join', { code: code.toLowerCase() });
    assert.notEqual(second.token, result.token);
    active.clear();
    assert.equal((await call('/join', { code }))[0], 404);
    assert.equal((await call('/rooms', room))[0], 201);
    active.clear();
    await new Promise(resolve => setTimeout(resolve, 80));
    assert.equal((await call('/rooms', room))[0], 201);
});

test('checks request shapes and limits fixed and chunked bodies', async t => {
    const { call, base } = await fixture(t);
    assert.equal((await call('/rooms', { map: '../map', mode: 'duel' }))[0], 400);
    assert.equal((await call('/rooms', { map: 'ascent', mode: 'pvp', weapon: 'ghost' }))[0], 400);
    const [created, { code }] = await call('/rooms', {
        map: 'ascent', mode: 'duels', weapon: 'ghost', bot: 'iron'
    });
    assert.equal(created, 201);
    assert.equal((await call('/join', { code }))[1].weapon, 'ghost');
    assert.equal((await call('/join', { code: '1000OI' }))[0], 400);
    assert.equal((await call('/join', { code: 'ABCDE2' }))[0], 404);
    assert.equal((await call('/rooms', { map: 'a'.repeat(600), mode: 'duel' }))[0], 413);
    const status = await new Promise((resolve, reject) => {
        const post = request(base + '/rooms', { method: 'POST' }, result => {
            result.resume();
            resolve(result.statusCode);
        });
        post.on('error', reject);
        post.write('a'.repeat(300));
        post.end('b'.repeat(300));
    });
    assert.equal(status, 413);
});

test('rate limits proxy addresses independently and shares the fallback bucket', async t => {
    const { call } = await fixture(t, { rateLimit: 2 });
    assert.equal((await call('/health', undefined, '192.0.2.1'))[0], 200);
    assert.equal((await call('/health', undefined, '192.0.2.1'))[0], 200);
    assert.equal((await call('/health', undefined, '192.0.2.1'))[0], 429);
    assert.equal((await call('/health', undefined, '192.0.2.2'))[0], 200);
    assert.equal((await call('/health', undefined, '192.0.2.1, 192.0.2.3'))[0], 200);
    assert.equal((await call('/health'))[0], 200);
    assert.equal((await call('/health'))[0], 429);
});

test('keeps codes on a failed probe and sends a generic error', async t => {
    let available = false;
    const { call } = await fixture(t, {
        exists: async () => {
            if (!available) throw new Error('internal detail');
            return true;
        }
    });
    const [, { code }] = await call('/rooms', { map: 'ascent', mode: 'duel' });
    assert.deepEqual(await call('/join', { code }), [502, { error: 'Game server unavailable' }]);
    available = true;
    assert.equal((await call('/join', { code }))[0], 200);
});

test('stages a discoverable duel and opens the game room only after both seats are ready', async t => {
    const { call, active } = await fixture(t);
    const party = body => call('/party', body);
    const [, host] = await party({ op: 'host', map: 'ascent', weapon: 'ghost', name: 'Host' });
    const { code } = host;
    const from = (seat, op, fields) => party({ op, code, ticket: seat.ticket, ...fields });
    assert.deepEqual(await party({ op: 'list' }), [200, {
        rooms: [{ code, map: 'ascent', weapon: 'ghost', count: 1 }]
    }]);
    assert.equal(active.size, 0);
    assert.equal((await call('/join', { code, ticket: host.ticket }))[0], 409);

    const [, guest] = await party({ op: 'join', code: code.toLowerCase(), name: 'Guest' });
    assert.notEqual(host.ticket, guest.ticket);
    assert.equal((await party({ op: 'join', code, name: 'Third' }))[0], 409);
    assert.deepEqual((await party({ op: 'list' }))[1].rooms, []);
    await from(host, 'update', { name: 'New host', ready: true });
    assert.equal(active.size, 0);
    assert.deepEqual((await from(guest, 'poll'))[1].players, [
        { name: 'New host', ready: true, you: false },
        { name: 'Guest', ready: false, you: true }
    ]);
    await from(guest, 'leave');
    assert.equal((await from(host, 'poll'))[1].players[0].ready, false);
    const [, second] = await party({ op: 'join', code, name: 'Guest' });
    const updates = await Promise.all([
        from(host, 'update', { name: 'New host', ready: true }),
        from(second, 'update', { name: 'Guest', ready: true })
    ]);
    assert.ok(updates.some(([, lobby]) => lobby.started));
    assert.equal(active.size, 1);
    assert.equal((await from(host, 'poll'))[1].started, true);
    assert.equal((await call('/join', { code }))[0], 409);
    assert.equal((await call('/join', { code, ticket: guest.ticket }))[0], 409);
    const [status, game] = await call('/join', { code, ticket: second.ticket });
    assert.equal(status, 200);
    assert.equal(game.weapon, 'ghost');
    const [, renewed] = await call('/join', { code, ticket: second.ticket });
    const [, other] = await call('/join', { code, ticket: host.ticket });
    assert.equal(game.token.slice(32, 64), renewed.token.slice(32, 64));
    assert.notEqual(game.token.slice(32, 64), second.ticket);
    assert.notEqual(game.token.slice(32, 64), other.token.slice(32, 64));
});
