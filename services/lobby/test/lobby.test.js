const assert = require('node:assert/strict');
const { createHmac } = require('node:crypto');
const { createSocket } = require('node:dgram');
const { once } = require('node:events');
const { existsSync, mkdtempSync, readFileSync, readdirSync, rmSync, writeFileSync } = require('node:fs');
const { request } = require('node:http');
const { tmpdir } = require('node:os');
const { join } = require('node:path');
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
        status: async ({ room }) => ({ active: active.has(room), mapGeneration: 1 }),
        ...settings
    });
    lobby.listen(0);
    await once(lobby.server, 'listening');
    assert.equal(lobby.server.address().address, '127.0.0.1');
    const base = `http://127.0.0.1:${lobby.server.address().port}/aimval/lobby`;
    const close = () => new Promise(resolve => lobby.server.close(resolve));
    t.after(close);
    return {
        active,
        base,
        close,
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

test('health reports the running game and shared admin protocols alongside the HTTP version',
    async t => {
        const server = createSocket('udp4');
        t.after(() => new Promise(resolve => server.close(resolve)));
        server.bind(0, '127.0.0.1');
        await once(server, 'listening');
        const statusRequest = Buffer.alloc(1024);
        statusRequest.write('AIMVAL_STATUS v1', 'ascii');
        let status;
        server.on('message', (packet, from) => {
            assert.deepEqual(packet, statusRequest);
            server.send(typeof status === 'string' ? status : JSON.stringify(status),
                from.port, from.address);
        });
        const { call } = await fixture(t, { address: '127.0.0.1', gamePort: server.address().port });
        const room = { map: 'ascent', mode: 'duel' };
        const combinations = [
            [{ version: '0.1.0' }, null, null],
            [{ gameUdpVersion: 'AV12', adminProtocolVersion: 'AV3' }, 'AV12', 'AV3'],
            [{ gameUdpVersion: 'AV4', adminProtocolVersion: 'AV3' }, 'AV4', 'AV3'],
            [{ gameUdpVersion: 'AV12', adminProtocolVersion: 'AV1' }, 'AV12', null]
        ];
        for (const [advertised, gameUdpVersion, adminProtocolVersion] of combinations) {
            status = advertised;
            assert.deepEqual(await call('/health'), [200, {
                ok: true, lobbyApiVersion: 2, gameUdpVersion, adminProtocolVersion
            }]);
            if (advertised.version || (gameUdpVersion === 'AV12' && adminProtocolVersion === 'AV3')) {
                // Old clients use the same unversioned routes with either compatible server.
                const [created, { code }] = await call('/rooms', room);
                assert.equal(created, 201);
                assert.equal((await call('/join', { code }))[0], 200);
            }
        }
        status = 'Invalid status response';
        assert.deepEqual(await call('/health'), [503, {
            ok: false, lobbyApiVersion: 2, gameUdpVersion: null,
            adminProtocolVersion: null, error: 'Game server unavailable'
        }]);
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
    assert.equal((await call('/rooms', { map: 'a'.repeat(2100), mode: 'duel' }))[0], 413);
    const status = await new Promise((resolve, reject) => {
        const post = request(base + '/rooms', { method: 'POST' }, result => {
            result.resume();
            resolve(result.statusCode);
        });
        post.on('error', reject);
        post.write('a'.repeat(1100));
        post.end('b'.repeat(1100));
    });
    assert.equal(status, 413);
});

test('rate limits proxy addresses independently and shares the fallback bucket', async t => {
    const { call } = await fixture(t, { rateLimit: 2 });
    const join = ip => call('/join', { code: 'ABCDE2' }, ip);
    assert.equal((await join('192.0.2.1'))[0], 404);
    assert.equal((await join('192.0.2.1'))[0], 404);
    assert.equal((await join('192.0.2.1'))[0], 429);
    assert.equal((await join('192.0.2.2'))[0], 404);
    assert.equal((await join('192.0.2.1, 192.0.2.3'))[0], 404);
    assert.equal((await join())[0], 404);
    assert.equal((await join())[0], 429);
});

test('keeps codes on a failed probe and sends a generic error', async t => {
    let available = false;
    const { call } = await fixture(t, {
        status: async () => {
            if (!available) throw new Error('internal detail');
            return { active: true, mapGeneration: 1 };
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
        rooms: [{ code, map: 'ascent', name: 'Ascent', image: '/aim-maps/ascent.cover.webp',
            weapon: 'ghost', count: 1 }],
        leaderboard: []
    }]);
    assert.equal(active.size, 0);
    assert.equal((await call('/join', { code, ticket: host.ticket }))[0], 409);

    const [, guest] = await party({ op: 'join', code: code.toLowerCase(), name: 'Guest' });
    assert.notEqual(host.ticket, guest.ticket);
    assert.equal((await party({ op: 'join', code, name: 'Third' }))[0], 409);
    assert.deepEqual((await party({ op: 'list' }))[1].rooms, []);
    await from(host, 'update', { name: 'New host', ready: true, revision: guest.revision });
    assert.equal(active.size, 0);
    assert.deepEqual((await from(guest, 'poll'))[1].players, [
        { name: 'New host', color: 0, ready: true, you: false },
        { name: 'Guest', color: 0, ready: false, you: true }
    ]);
    await from(guest, 'leave');
    assert.equal((await from(host, 'poll'))[1].players[0].ready, false);
    const [, second] = await party({ op: 'join', code, name: 'Guest' });
    const updates = await Promise.all([
        from(host, 'update', { name: 'New host', ready: true, revision: second.revision }),
        from(second, 'update', { name: 'Guest', ready: true, revision: second.revision })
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
    assert.notEqual(game.token.slice(32, 64), renewed.token.slice(32, 64));
    assert.notEqual(game.token.slice(32, 64), second.ticket);
    assert.notEqual(game.token.slice(32, 64), other.token.slice(32, 64));
});

test('lists authoritative leader totals once and restores them after restart', async t => {
    const stateDirectory = mkdtempSync(join(tmpdir(), 'aimval-leaderboard-'));
    t.after(() => rmSync(stateDirectory, { recursive: true, force: true }));
    const seats = [{ wins: 6, losses: 2, draws: 2 }, { wins: 2, losses: 6, draws: 2 }];
    let active = true;
    const report = () => ({ active, mapGeneration: 3, seats });
    const lobby = await fixture(t, { stateDirectory, status: async () => report(),
        end: async () => {
            active = false;
            return report();
        } });
    const party = body => lobby.call('/party', body);
    const [, host] = await party({ op: 'host', map: 'ascent', name: 'Beta' });
    const { code } = host;
    const [, guest] = await party({ op: 'join', code, name: 'Gamma' });
    for (const [seat, name] of [[host, 'Beta'], [guest, 'Gamma']]) {
        assert.equal((await party({ op: 'update', code, ticket: seat.ticket, name, ready: true,
            revision: guest.revision }))[0], 200);
    }
    for (let i = 0; i < 2; i++) {
        assert.equal((await party({ op: 'poll', code, ticket: host.ticket }))[0], 200);
    }
    const expected = [
        { name: 'Beta', wins: 6, losses: 2, winRate: 0.6 },
        { name: 'Gamma', wins: 2, losses: 6, winRate: 0.2 }
    ];
    assert.deepEqual(await party({ op: 'list' }), [200, { rooms: [], leaderboard: expected }]);

    const [, solo] = await lobby.call('/rooms', { map: 'ascent', mode: 'duels', bot: 'iron' });
    assert.equal((await lobby.call('/join', { code: solo.code, describe: true }))[1].bot, 'iron');
    seats[0].wins += 1;
    seats[1].losses += 1;
    assert.equal((await party({ op: 'leave', code, ticket: host.ticket }))[0], 200);
    assert.equal((await party({ op: 'leave', code, ticket: guest.ticket }))[0], 200);
    expected[0] = { ...expected[0], wins: 7, winRate: 7 / 11 };
    expected[1] = { ...expected[1], losses: 7, winRate: 2 / 11 };
    assert.deepEqual(await party({ op: 'list' }), [200, { rooms: [], leaderboard: expected }]);
    await lobby.close();

    const restarted = await fixture(t, { stateDirectory });
    assert.deepEqual(await restarted.call('/party', { op: 'list' }),
        [200, { rooms: [], leaderboard: expected }]);
});

test('quarantines a corrupt leaderboard and lists empty totals at startup', async t => {
    for (const contents of ['{"Broken":', '{"Broken":null}']) {
        const stateDirectory = mkdtempSync(join(tmpdir(), 'aimval-leaderboard-'));
        t.after(() => rmSync(stateDirectory, { recursive: true, force: true }));
        const file = join(stateDirectory, 'leaderboard.json');
        writeFileSync(file, contents);

        const lobby = await fixture(t, { stateDirectory });
        assert.deepEqual(await lobby.call('/party', { op: 'list' }),
            [200, { rooms: [], leaderboard: [] }]);
        assert.equal(existsSync(file), false);
        const backups = readdirSync(stateDirectory);
        assert.equal(backups.length, 1);
        assert.match(backups[0], /^leaderboard\.json\.corrupt\./);
        assert.equal(readFileSync(join(stateDirectory, backups[0]), 'utf8'), contents);
    }
});

test('moves the host role in the lobby and follows server status past 180 seconds', async t => {
    let time = 0;
    let registered;
    let closed = false;
    const room = '1'.padStart(32, '0');
    const seats = [{ wins: 4, losses: 2, draws: 1 }, { wins: 2, losses: 4, draws: 1 }];
    const report = () => ({ active: !closed, mapGeneration: 2, seats });
    const { call } = await fixture(t, {
        now: () => time,
        create: async ({ seats }) => {
            registered = seats;
            return room;
        },
        status: async () => report(),
        end: async () => {
            closed = true;
            return report();
        }
    });
    const [, host] = await call('/party', { op: 'host', map: 'ascent', name: 'Host' });
    const { code } = host;
    const party = (op, fields) => call('/party', { op, code, ...fields });
    const [, guest] = await party('join', { name: 'Guest' });
    assert.equal(host.host, true);
    assert.equal(guest.host, false);
    await party('leave', { ticket: host.ticket });
    assert.equal((await party('poll', { ticket: guest.ticket }))[1].host, true);
    const [, other] = await party('join', { name: 'Other' });
    await party('update', { ticket: guest.ticket, name: 'Guest', ready: true,
        revision: other.revision });
    await party('update', { ticket: other.ticket, name: 'Other', ready: true,
        revision: other.revision });
    assert.deepEqual(registered, [guest.ticket, other.ticket]);

    time += 181_000;
    assert.equal((await party('poll', { ticket: guest.ticket }))[1].host, true);
    assert.equal((await party('poll', { ticket: other.ticket }))[1].host, false);
    assert.equal((await call('/join', { code, ticket: other.ticket }))[0], 200);
    time += 181_000;
    assert.equal((await call('/join', { code, ticket: guest.ticket }))[0], 200);
    assert.equal((await party('join', { name: 'Third' }))[0], 409);
    assert.deepEqual(await party('leave', { ticket: guest.ticket }), [200, {
        ok: true, closed: true, mapGeneration: 2, results: seats[0]
    }]);
    assert.deepEqual(await party('leave', { ticket: other.ticket }), [200, {
        ok: true, closed: true, mapGeneration: 2, results: seats[1]
    }]);
    assert.deepEqual(await party('poll', { ticket: other.ticket }), [200, {
        closed: true, mapGeneration: 2, results: seats[1]
    }]);
    assert.deepEqual(await party('poll', { ticket: host.ticket }), [200, { closed: true }]);
    assert.equal((await call('/join', { code, ticket: other.ticket }))[0], 404);
});

test('AV3 signs session status, end and legacy existence exchanges', async t => {
    const { roomSessionStatus, endRoomSession, roomExists } = await import('../../../tools/server/rooms.mjs');
    const server = createSocket('udp4');
    t.after(() => new Promise(resolve => server.close(resolve)));
    server.bind(0, '127.0.0.1');
    await once(server, 'listening');
    const secret = 'test fixture secret used only in this process';
    const room = Buffer.alloc(16, 1);
    const cookie = Buffer.alloc(16, 2);
    const signature = data => createHmac('sha256', secret).update(data).digest().subarray(0, 16);
    let active = true;
    server.on('message', (request, from) => {
        const kind = request[3];
        const nonce = request.subarray(4, 20);
        const send = (...parts) => server.send(Buffer.concat(parts), from.port, from.address);
        assert.equal(request.subarray(0, 3).toString(), 'AV3');
        if (kind === 8) {
            send(Buffer.from([65, 86, 51, 9]), nonce, cookie);
            return;
        }
        assert.deepEqual(request.subarray(20, 36), cookie);
        assert.deepEqual(request.subarray(36, 52), room);
        assert.deepEqual(request.subarray(52), signature(request.subarray(0, 52)));
        if (kind === 16) active = false;
        assert.ok([12, 14, 16].includes(kind));
        const body = Buffer.alloc(37);
        body[0] = Number(active);
        [3, 10, 2, 1, 2, 10, 1].forEach((count, i) => body.writeUInt32LE(count, 1 + i * 4));
        body.writeUInt32LE(13, 29);
        body.writeUInt32LE(0xffffffff, 33);
        const claims = Buffer.concat([
            Buffer.from([65, 86, 51, kind === 12 ? 13 : 15]), nonce,
            kind === 12 ? (active ? room : Buffer.alloc(16)) : body
        ]);
        send(claims, signature(claims));
    });
    const options = { host: '127.0.0.1', port: server.address().port, secret, room: room.toString('hex') };
    const report = {
        active: true, mapGeneration: 3, sceneCount: 13, reservationTicks: null,
        seats: [{ wins: 10, losses: 2, draws: 1 }, { wins: 2, losses: 10, draws: 1 }]
    };
    assert.equal(await roomExists(options), true);
    assert.deepEqual(await roomSessionStatus(options), report);
    assert.deepEqual(await endRoomSession(options), { ...report, active: false });
    assert.equal(await roomExists(options), false);
});

test('createRoom sends timing ticks and reports unavailable scenes on AV3', async t => {
    const { createRoom } = await import('../../../tools/server/rooms.mjs');
    const server = createSocket('udp4');
    t.after(() => new Promise(resolve => server.close(resolve)));
    server.bind(0, '127.0.0.1');
    await once(server, 'listening');
    const secret = 'test fixture secret used only in this process';
    const cookie = Buffer.alloc(16, 3);
    const signature = data => createHmac('sha256', secret).update(data).digest().subarray(0, 16);
    const roomTimings = [];
    server.on('message', (request, from) => {
        const kind = request[3];
        const nonce = request.subarray(4, 20);
        const send = (...parts) => server.send(Buffer.concat(parts), from.port, from.address);
        if (kind === 8) {
            send(Buffer.from([65, 86, 51, 9]), nonce, cookie);
            return;
        }
        assert.equal(kind, 10);
        const modeOffset = 37 + request[36];
        const timingOffset = modeOffset + 1 + request[modeOffset];
        roomTimings.push([request.readUInt32LE(timingOffset), request.readUInt32LE(timingOffset + 4)]);
        const claims = Buffer.concat([Buffer.from([65, 86, 51, 19]), nonce, Buffer.from([1])]);
        send(claims, signature(claims));
    });
    const admin = { host: '127.0.0.1', port: server.address().port, secret };
    await assert.rejects(() => createRoom({ ...admin, map: 'ascent', mode: 'duels',
        freezeSeconds: 2.5, timeLimitSeconds: 600 }),
        err => err.code === 'NO_PLAYABLE_SCENES' && err.message === 'No playable scenes on this map');

    const { call } = await fixture(t, {
        create: options => createRoom({ ...options, ...admin })
    });
    const [status, body] = await call('/rooms', { map: 'ascent', mode: 'duels' });
    assert.equal(status, 503);
    assert.deepEqual(body, { error: 'No playable scenes on this map' });
    assert.deepEqual(roomTimings, [[320, 76_800], [0xffffffff, 0xffffffff]]);
});

test('duel lobby seat color round-trips through host, join (same color allowed), and update', async t => {
    const { call } = await fixture(t);
    const [hostStatus, hosted] = await call('/party', {
        op: 'host', map: 'ascent', name: 'Host', color: 2
    });
    assert.equal(hostStatus, 200);
    assert.equal(hosted.players[0].color, 2);

    const [badStatus] = await call('/party', {
        op: 'join', code: hosted.code, name: 'Guest', color: 9
    });
    assert.equal(badStatus, 400);

    // Same color allowed on join.
    const [joinStatus, joined] = await call('/party', {
        op: 'join', code: hosted.code, name: 'Guest', color: 2
    });
    assert.equal(joinStatus, 200);
    assert.equal(joined.players.length, 2);
    assert.deepEqual(joined.players.map(p => p.color), [2, 2]);

    const [updateStatus, updated] = await call('/party', {
        op: 'update', code: hosted.code, ticket: joined.ticket, name: 'Guest', color: 5,
        ready: false, revision: joined.revision
    });
    assert.equal(updateStatus, 200);
    assert.deepEqual(updated.players.map(p => p.color), [2, 5]);

    const [pollStatus, polled] = await call('/party', {
        op: 'poll', code: hosted.code, ticket: hosted.ticket
    });
    assert.equal(pollStatus, 200);
    assert.deepEqual(polled.players.map(p => p.color), [2, 5]);
});

test('maps lobby map ids and aliases to display names and cover images', async t => {
    const { call } = await fixture(t);
    const party = body => call('/party', body);
    const [, bind] = await party({ op: 'host', map: 'bind', weapon: 'ghost', name: 'Alex' });
    const [, haven] = await party({ op: 'host', map: 'haven', weapon: 'phantom', name: 'Casey' });
    const [, ascent] = await party({ op: 'host', map: 'ascent', weapon: 'vandal', name: 'Jordan' });
    const [status, listed] = await party({ op: 'list' });
    assert.equal(status, 200);
    assert.deepEqual(listed.rooms.map(({ code, map, name, image }) => ({ code, map, name, image })),
        [
            { code: bind.code, map: 'duality', name: 'Bind',
                image: '/aim-maps/duality.cover.webp' },
            { code: haven.code, map: 'triad', name: 'Haven',
                image: '/aim-maps/triad.cover.webp' },
            { code: ascent.code, map: 'ascent', name: 'Ascent',
                image: '/aim-maps/ascent.cover.webp' }
        ]);
});

test('host settings bump the revision, clear ready and launch with the new settings', async t => {
    const created = [];
    const room = '2'.padStart(32, '0');
    const { call } = await fixture(t, {
        create: async options => { created.push(options); return room; }
    });
    const party = body => call('/party', body);
    const [, host] = await party({ op: 'host', map: 'ascent', weapon: 'ghost',
        scenes: 50, name: 'Host' });
    const { code } = host;
    const from = (seat, op, fields) => party({ op, code, ticket: seat.ticket, ...fields });
    const [, guest] = await party({ op: 'join', code, name: 'Guest' });
    assert.equal(host.revision, 0);
    await from(guest, 'update', { name: 'Guest', ready: true, revision: guest.revision });

    const [changed, lobby] = await from(host, 'settings', {
        revision: guest.revision, map: 'bind', weapon: 'spectre', scenes: 100,
        freezeSeconds: 2.5, timeLimitSeconds: 30, padding: 'x'.repeat(800)
    });
    assert.equal(changed, 200);
    assert.equal(lobby.map, 'duality');
    assert.equal(lobby.mapName, 'Bind');
    assert.equal(lobby.mapImage, '/aim-maps/duality.cover.webp');
    assert.equal(lobby.weapon, 'spectre');
    assert.equal(lobby.scenes, 100);
    assert.equal(lobby.freezeSeconds, 2.5);
    assert.equal(lobby.timeLimitSeconds, 30);
    assert.equal(lobby.revision, guest.revision + 1);
    assert.deepEqual(lobby.players.map(player => player.ready), [false, false]);

    assert.deepEqual(await from(guest, 'update',
        { name: 'Guest', ready: true, revision: guest.revision }),
        [409, { error: 'Lobby settings changed. Ready again.' }]);
    assert.equal((await from(host, 'settings', { revision: lobby.revision, bot: 'iron' }))[0], 400);
    assert.equal((await from(guest, 'settings', { revision: lobby.revision, map: 'triad' }))[0], 403);
    await from(guest, 'update', { name: 'Guest', ready: true, revision: lobby.revision });
    const [, started] = await from(host, 'update', {
        name: 'Host', ready: true, revision: lobby.revision
    });
    assert.equal(started.started, true);
    assert.equal(created.length, 1);
    assert.equal(created[0].map, 'duality');
    assert.equal(created[0].weapon, 'spectre');
    assert.equal(created[0].scenes, 100);
    assert.equal(created[0].freezeSeconds, 2.5);
    assert.equal(created[0].timeLimitSeconds, 30);
    assert.deepEqual(created[0].seats, [host.ticket, guest.ticket]);
});

test('kicks a seat and closes the kicked player poll', async t => {
    const { call } = await fixture(t);
    const party = body => call('/party', body);
    const [, host] = await party({ op: 'host', map: 'ascent', name: 'Host' });
    const { code } = host;
    const [, guest] = await party({ op: 'join', code, name: 'Guest' });
    const [status, kicked] = await party({
        op: 'kick', code, ticket: host.ticket, revision: guest.revision, seat: 1
    });
    assert.equal(status, 200);
    assert.equal(kicked.players.length, 1);
    assert.equal(kicked.players[0].you, true);
    assert.equal(kicked.host, true);
    assert.equal(kicked.revision, guest.revision + 1);
    assert.deepEqual(await party({ op: 'poll', code, ticket: guest.ticket }),
        [200, { closed: true }]);
    assert.equal((await party({
        op: 'kick', code, ticket: host.ticket, revision: kicked.revision, seat: 0
    }))[0], 400);
});

test('joins a lobby from an aimval invite link', async t => {
    const { call } = await fixture(t);
    const [, host] = await call('/party', { op: 'host', map: 'bind', name: 'Host' });
    const [status, joined] = await call('/party', {
        op: 'join', code: `aimval://join/${host.code.toLowerCase()}`, name: 'Guest'
    });
    assert.equal(status, 200);
    assert.equal(joined.map, 'duality');
    assert.equal(joined.mapName, 'Bind');
    assert.equal(joined.players.length, 2);
});

test('keeps the lobby and settings for a rematch', async t => {
    let active = true;
    let roomNumber = 0;
    let time = 0;
    const created = [];
    const seats = [{ wins: 3, losses: 1, draws: 0 }, { wins: 1, losses: 3, draws: 0 }];
    const { call } = await fixture(t, {
        now: () => time,
        create: async options => {
            created.push(options);
            return (++roomNumber).toString(16).padStart(32, '0');
        },
        status: async () => ({ active, mapGeneration: 4, seats })
    });
    const party = body => call('/party', body);
    const [, host] = await party({ op: 'host', map: 'duality', weapon: 'ghost',
        scenes: 50, timeLimitSeconds: 20, name: 'Host' });
    const { code } = host;
    const from = (seat, op, fields) => party({ op, code, ticket: seat.ticket, ...fields });
    const [, guest] = await party({ op: 'join', code, name: 'Guest' });
    await from(guest, 'update', { name: 'Guest', ready: true, revision: guest.revision });
    const [, started] = await from(host, 'update',
        { name: 'Host', ready: true, revision: guest.revision });
    assert.equal(started.started, true);
    assert.equal(created.length, 1);

    const [, live] = await from(host, 'poll');
    assert.equal(live.started, true);
    time += 600_000;
    active = false;
    const [, ended] = await from(host, 'poll');
    assert.equal(ended.started, false);
    assert.equal(ended.map, 'duality');
    assert.equal(ended.weapon, 'ghost');
    assert.equal(ended.scenes, 50);
    assert.equal(ended.timeLimitSeconds, 20);
    assert.equal(ended.revision, guest.revision + 1);
    assert.deepEqual(ended.summary, { mapGeneration: 4, results: seats[0] });

    active = true;
    await from(guest, 'update', { name: 'Guest', ready: true, revision: ended.revision });
    const [, rematch] = await from(host, 'update', {
        name: 'Host', ready: true, revision: ended.revision
    });
    assert.equal(rematch.started, true);
    assert.equal(created.length, 2);
    assert.deepEqual({ ...created[1] }, { ...created[0] });
    assert.notEqual(created[1], created[0]);
    assert.equal(rematch.map, 'duality');
    assert.equal((await call('/join', { code, ticket: guest.ticket }))[0], 200);
});

test('starts a solo bot duel from the host settings', async t => {
    const created = [];
    const room = '4'.padStart(32, '0');
    const { call } = await fixture(t, {
        create: async options => { created.push(options); return room; },
        status: async () => ({ active: true, mapGeneration: 1,
            seats: [{ wins: 0, losses: 0, draws: 0 }, { wins: 0, losses: 0, draws: 0 }] })
    });
    const [, host] = await call('/party', {
        op: 'host', map: 'ascent', weapon: 'vandal', bot: 'iron', name: 'Host'
    });
    const [, started] = await call('/party', {
        op: 'update', code: host.code, ticket: host.ticket, name: 'Host', ready: true,
        revision: 0
    });
    assert.equal(started.started, true);
    assert.equal(created[0].bot, 'iron');
    assert.deepEqual(created[0].seats, [host.ticket, null]);
    const [, joined] = await call('/join', { code: host.code, ticket: host.ticket });
    assert.equal(joined.bot, 'iron');
});

test('ends an unpublished room when the host lease expires mid-create', async t => {
    let time = 0;
    let release;
    let enteredResolve;
    const entered = new Promise(resolve => { enteredResolve = resolve; });
    const room = '3'.padStart(32, '0');
    const endedRooms = [];
    const { call } = await fixture(t, {
        now: () => time,
        create: () => {
            enteredResolve();
            return new Promise(resolve => { release = resolve; });
        },
        end: async ({ room }) => { endedRooms.push(room); },
        status: async () => ({ active: true, mapGeneration: 1,
            seats: [{ wins: 0, losses: 0, draws: 0 }, { wins: 0, losses: 0, draws: 0 }] })
    });
    const party = body => call('/party', body);
    const [, host] = await party({ op: 'host', map: 'ascent', name: 'Host' });
    const { code } = host;
    const from = (seat, op, fields) => party({ op, code, ticket: seat.ticket, ...fields });
    const [, guest] = await party({ op: 'join', code, name: 'Guest' });
    await from(guest, 'update', { name: 'Guest', ready: true, revision: guest.revision });
    const launching = from(host, 'update', { name: 'Host', ready: true, revision: guest.revision });
    await entered;
    time += 44_000;
    const [, polled] = await from(guest, 'poll');
    assert.equal(polled.started, false);
    time += 16_000;
    release(room);
    assert.equal((await launching)[0], 409);
    assert.deepEqual(endedRooms, [room]);
    const [, after] = await from(guest, 'poll');
    assert.equal(after.started, false);
    assert.equal(after.players.length, 1);
    assert.equal(after.host, true);
    assert.equal(after.players[0].ready, false);
});

test('rejects incomplete or invalid edits without changing the party', async t => {
    const { call } = await fixture(t);
    const party = body => call('/party', body);
    const [, host] = await party({ op: 'host', map: 'ascent', name: 'Host' });
    const [, guest] = await party({ op: 'join', code: host.code, name: 'Guest' });
    const from = (seat, op, fields) => party({ op, code: host.code, ticket: seat.ticket, ...fields });
    await from(guest, 'update', { name: 'Guest', ready: true, revision: guest.revision });
    const [, before] = await from(host, 'poll');
    assert.equal((await from(host, 'settings', {
        map: 'duality', timeLimitSeconds: 601, revision: before.revision
    }))[0], 400);
    assert.equal((await from(host, 'settings', { map: 'duality' }))[0], 409);
    assert.equal((await from(host, 'update', { name: 'Host', ready: true }))[0], 409);
    assert.equal((await from(host, 'kick', { seat: 1 }))[0], 409);
    assert.deepEqual((await from(host, 'poll'))[1], before);
    assert.deepEqual((await from(host, 'settings', {
        map: before.map, weapon: before.weapon, scenes: before.scenes,
        freezeSeconds: before.freezeSeconds, timeLimitSeconds: before.timeLimitSeconds,
        bot: before.bot, revision: before.revision
    }))[1], before);
});

test('both seats can recover the same scene records after leave and a rematch', async t => {
    const rooms = new Map();
    const ending = [];
    const rows = Array.from({ length: 9 }, (_, index) => ({ round: index + 1 }));
    const totals = [{ wins: 2, losses: 1, draws: 0 }, { wins: 1, losses: 2, draws: 0 }];
    const report = room => ({ active: rooms.get(room), mapGeneration: 1, seats: totals,
        sceneCount: rows.length, reservationTicks: 320 });
    const { call } = await fixture(t, {
        create: async () => {
            const id = (rooms.size + 1).toString(16).padStart(32, '0');
            rooms.set(id, true);
            return id;
        },
        status: async ({ room }) => report(room),
        end: async ({ room }) => {
            ending.push(room);
            rooms.set(room, false);
            return report(room);
        },
        scene: async ({ index }) => rows[index]
    });
    const party = body => call('/party', body);
    const [, host] = await party({ op: 'host', map: 'ascent', name: 'Host' });
    const { code } = host;
    const [, guest] = await party({ op: 'join', code, name: 'Guest' });
    const from = (seat, op, fields) => party({ op, code, ticket: seat.ticket, ...fields });
    const ready = (seat, revision) => from(seat, 'update', {
        name: seat.players.find(player => player.you).name, ready: true, revision
    });
    await ready(host, guest.revision);
    await ready(guest, guest.revision);
    const [session] = rooms.keys();
    const [, reconnect] = await from(host, 'reconnect', { session });
    assert.equal(reconnect.state, 'active');
    assert.equal(reconnect.reservationTicks, 320);
    assert.ok(reconnect.token);
    const [, closed] = await from(guest, 'finish', { session, leave: true });
    assert.equal(closed.state, 'completed');
    assert.deepEqual(closed.rows, rows.slice(0, 8));
    assert.deepEqual((await from(host, 'results', { session, from: 8 }))[1].rows, rows.slice(8));
    assert.deepEqual((await from(guest, 'finish', { session, leave: true }))[1], closed);
    assert.deepEqual(ending, [session]);
    const [, replacement] = await party({ op: 'join', code, name: 'Replacement' });
    await ready(host, replacement.revision);
    await ready(replacement, replacement.revision);
    const [, next] = rooms.keys();
    assert.notEqual(next, session);
    assert.equal((await from(guest, 'reconnect', { session: next }))[1].state, 'expired');
    assert.deepEqual((await from(guest, 'results', { session }))[1], closed);
});

test('createRoom maps mapBusy on AV3 and failed launch retries once while keeping players ready', async t => {
    const { createRoom } = await import('../../../tools/server/rooms.mjs');
    const server = createSocket('udp4');
    t.after(() => new Promise(resolve => server.close(resolve)));
    server.bind(0, '127.0.0.1');
    await once(server, 'listening');
    const secret = 'test fixture secret used only in this process';
    const cookie = Buffer.alloc(16, 4);
    const signature = data => createHmac('sha256', secret).update(data).digest().subarray(0, 16);
    server.on('message', (request, from) => {
        const kind = request[3];
        const nonce = request.subarray(4, 20);
        const send = (...parts) => server.send(Buffer.concat(parts), from.port, from.address);
        if (kind === 8) {
            send(Buffer.from([65, 86, 51, 9]), nonce, cookie);
            return;
        }
        assert.equal(kind, 10);
        const claims = Buffer.concat([Buffer.from([65, 86, 51, 19]), nonce, Buffer.from([2])]);
        send(claims, signature(claims));
    });
    const admin = { host: '127.0.0.1', port: server.address().port, secret };
    await assert.rejects(() => createRoom({ ...admin, map: 'juliett', mode: 'duels' }),
        err => err.code === 'MAP_BUSY'
            && err.message === "Another match is using the server's map slots. Try again in a moment.");

    let attempts = 0;
    let failLaunch = true;
    const { call } = await fixture(t, {
        launchRetryMs: 10,
        create: async options => {
            ++attempts;
            if (failLaunch) return createRoom({ ...options, ...admin });
            return '4'.padStart(32, '0');
        },
        status: async () => ({ active: true, mapGeneration: 1,
            seats: [{ wins: 0, losses: 0, draws: 0 }, { wins: 0, losses: 0, draws: 0 }] })
    });
    const party = body => call('/party', body);
    const [, host] = await party({ op: 'host', map: 'juliett', name: 'Host' });
    const { code } = host;
    const from = (seat, op, fields) => party({ op, code, ticket: seat.ticket, ...fields });
    const [, guest] = await party({ op: 'join', code, name: 'Guest' });
    await from(guest, 'update', { name: 'Guest', ready: true, revision: guest.revision });
    const [failStatus, failBody] = await from(host, 'update', {
        name: 'Host', ready: true, revision: guest.revision
    });
    assert.equal(failStatus, 503);
    assert.deepEqual(failBody, {
        error: "Another match is using the server's map slots. Try again in a moment."
    });
    assert.equal(attempts, 2);
    const [, afterFail] = await from(guest, 'poll');
    assert.equal(afterFail.started, false);
    assert.deepEqual(afterFail.players.map(player => player.ready), [true, true]);

    failLaunch = false;
    const [okStatus, okBody] = await from(host, 'update', {
        name: 'Host', ready: true, revision: afterFail.revision
    });
    assert.equal(okStatus, 200);
    assert.equal(okBody.started, true);
});

test('RULESETS_MISSING returns HTTP 503 immediately without retry', async t => {
    const { createRoom } = await import('../../../tools/server/rooms.mjs');
    const server = createSocket('udp4');
    await new Promise(resolve => server.bind(0, '127.0.0.1', resolve));
    t.after(() => server.close());
    const secret = 'test fixture secret used only in this process';
    const cookie = Buffer.alloc(16, 3);
    const signature = data => createHmac('sha256', secret).update(data).digest().subarray(0, 16);
    server.on('message', (request, from) => {
        const kind = request[3];
        const nonce = request.subarray(4, 20);
        const send = (...parts) => server.send(Buffer.concat(parts), from.port, from.address);
        if (kind === 8) {
            send(Buffer.from([65, 86, 51, 9]), nonce, cookie);
            return;
        }
        assert.equal(kind, 10);
        const claims = Buffer.concat([Buffer.from([65, 86, 51, 19]), nonce, Buffer.from([3])]);
        send(claims, signature(claims));
    });
    const admin = { host: '127.0.0.1', port: server.address().port, secret };
    await assert.rejects(() => createRoom({ ...admin, map: 'ascent', mode: 'duels' }),
        err => err.code === 'RULESETS_MISSING'
            && err.message === 'The match server is missing its rules files. Tell the host.');

    let attempts = 0;
    const { call } = await fixture(t, {
        launchRetryMs: 1200,
        create: options => {
            ++attempts;
            return createRoom({ ...options, ...admin });
        }
    });
    const started = performance.now();
    const [roomStatus, roomBody] = await call('/rooms', { map: 'ascent', mode: 'duels' });
    assert.equal(roomStatus, 503);
    assert.deepEqual(roomBody, {
        error: 'The match server is missing its rules files. Tell the host.'
    });

    const party = body => call('/party', body);
    const [, host] = await party({ op: 'host', map: 'ascent', name: 'Host' });
    const from = (seat, op, fields) => party({ op, code: host.code, ticket: seat.ticket, ...fields });
    const [, guest] = await party({ op: 'join', code: host.code, name: 'Guest' });
    await from(guest, 'update', { name: 'Guest', ready: true, revision: guest.revision });
    const [failStatus, failBody] = await from(host, 'update', {
        name: 'Host', ready: true, revision: guest.revision
    });
    const elapsedMs = performance.now() - started;
    assert.equal(failStatus, 503);
    assert.deepEqual(failBody, {
        error: 'The match server is missing its rules files. Tell the host.'
    });
    assert.equal(attempts, 2);
    assert.ok(elapsedMs < 1000, `expected < 1000 ms, got ${elapsedMs} ms`);
});
