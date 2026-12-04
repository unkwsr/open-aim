import { randomBytes, randomInt } from 'node:crypto';
import { readFileSync, renameSync, writeFileSync } from 'node:fs';
import { createServer } from 'node:http';
import { isIP } from 'node:net';
import { join } from 'node:path';
import { queryGameStatus } from '../../tools/server/game-status.mjs';
import {
    adminProtocolVersion, createRoom, endRoomSession, issueRoomToken, roomSessionStatus,
    validRoomBot, validRoomScenes, validRoomWeapon
} from '../../tools/server/rooms.mjs';

const loopback = '127.0.0.1';
const alphabet = '23456789ABCDEFGHJKLMNPQRSTUVWXYZ';
const label = /^[a-zA-Z0-9_-]{1,32}$/;
const codeFormat = /^[2-9A-HJ-NP-Z]{6}$/i;
const roomModes = new Set(['pvp', 'duel', 'duels']);
const bodyLimit = 512;
const rateWindowMs = 60_000;
const maxAddresses = 2048;
const maxPending = 32;
const seatLeaseMs = 45_000;
const summaryRetentionMs = 60_000;
const lobbyApiVersion = 1;

class RequestError extends Error {
    constructor(status, message) {
        super(message);
        this.status = status;
    }
}

async function readBody(request) {
    if (Number(request.headers['content-length']) > bodyLimit) {
        throw new RequestError(413, 'Request too large');
    }
    let size = 0;
    const chunks = [];
    for await (const chunk of request.iterator({ destroyOnReturn: false })) {
        size += chunk.length;
        if (size > bodyLimit) throw new RequestError(413, 'Request too large');
        chunks.push(chunk);
    }
    try {
        const body = JSON.parse(Buffer.concat(chunks).toString('utf8'));
        if (body && typeof body === 'object' && !Array.isArray(body)) return body;
    } catch {
        // Use the same response for invalid JSON and non-object bodies.
    }
    throw new RequestError(400, 'Expected a JSON object');
}

function reply(response, status, body) {
    if (response.destroyed) return;
    response.writeHead(status, {
        'Content-Type': 'application/json',
        'Cache-Control': 'no-store',
        'X-Content-Type-Options': 'nosniff',
        ...(status === 413 && { Connection: 'close' })
    }).end(JSON.stringify(body));
}

export function createLobby({
    secret, address, gamePort, adminHost = address, adminPort = gamePort,
    maxCodes = 128, rateLimit = 30, sweepMs = 1000,
    create = createRoom, status = roomSessionStatus, end = endRoomSession, now = Date.now,
    stateDirectory = process.env.STATE_DIRECTORY
}) {
    if (typeof secret !== 'string' || Buffer.byteLength(secret) < 32
        || Buffer.byteLength(secret) > 1024) {
        throw new Error('AIMVAL_LOBBY_SECRET must contain 32 to 1024 bytes');
    }
    for (const port of [gamePort, adminPort]) {
        if (!Number.isInteger(port) || port < 1 || port > 65535) {
            throw new Error('Invalid game or admin port');
        }
    }
    if (!address || !adminHost) throw new Error('Missing game or admin address');

    const admin = { secret, host: adminHost, port: adminPort };
    const codes = new Map();
    const summaries = new Map();
    const addresses = new Map();
    const lookups = new Map();
    const leaderboardFile = stateDirectory && join(stateDirectory, 'leaderboard.json');
    let totals = new Map();
    if (leaderboardFile) {
        try {
            const stored = JSON.parse(readFileSync(leaderboardFile, 'utf8'));
            if (!stored || typeof stored !== 'object' || Array.isArray(stored)) {
                throw new SyntaxError('Expected leaderboard totals by name');
            }
            const entries = Object.entries(stored);
            if (entries.some(([, total]) => !total || ['wins', 'losses', 'draws'].some(key =>
                !Number.isSafeInteger(total[key]) || total[key] < 0))) {
                throw new SyntaxError('Invalid leaderboard counters');
            }
            totals = new Map(entries);
        } catch (error) {
            if (error instanceof SyntaxError) {
                const backup = `${leaderboardFile}.corrupt.${randomBytes(8).toString('hex')}`;
                renameSync(leaderboardFile, backup);
                console.error(`Corrupt leaderboard moved to ${backup}: ${error.message}`);
            } else if (error.code !== 'ENOENT') throw error;
        }
    }
    let statusRequest;
    let pending = 0;
    let creating = 0;
    let cursor = codes.entries();

    function rateAllowed(request, route) {
        const peer = request.socket.remoteAddress;
        const real = request.headers['x-real-ip'];
        const address = peer === loopback && typeof real === 'string' && isIP(real) ? real : peer;
        const ip = `${route}:${address}`;
        const time = now();
        let limit = addresses.get(ip);
        if (!limit || limit.until <= time) {
            if (addresses.size >= maxAddresses && !addresses.has(ip)) return false;
            limit = { until: time + rateWindowMs, requests: 0 };
            addresses.set(ip, limit);
        }
        return ++limit.requests <= (route === 'room' ? rateLimit : rateLimit * 4);
    }

    function nextCode() {
        let code;
        do {
            code = Array.from({ length: 6 },
                () => alphabet[randomInt(alphabet.length)]).join('');
        } while (codes.has(code) || summaries.has(code));
        return code;
    }

    function roomCode(body) {
        if (typeof body.code !== 'string' || !codeFormat.test(body.code)) {
            throw new RequestError(400, 'Invalid room code');
        }
        return body.code.toUpperCase();
    }

    function expireParty(code, entry, time = now()) {
        if (entry.launching || entry.room) return;
        const before = entry.players.size;
        for (const [ticket, player] of entry.players) {
            if (player.until <= time) entry.players.delete(ticket);
        }
        if (entry.players.size === 0) codes.delete(code);
        if (before !== entry.players.size) {
            for (const player of entry.players.values()) player.ready = false;
        }
    }

    function validColor(value) {
        if (value === undefined) return 0;
        if (!Number.isInteger(value) || value < 0 || value > 7) {
            throw new RequestError(400, 'Invalid player color');
        }
        return value;
    }

    function addPlayer(entry, name, color = 0) {
        const ticket = randomBytes(16).toString('hex');
        entry.players.set(ticket, { name, color, ready: false, until: now() + seatLeaseMs });
        return ticket;
    }

    function closedParty(code, ticket) {
        const summary = summaries.get(code);
        if (!summary || summary.until <= now()) return { closed: true };
        const seat = summary.tickets.indexOf(ticket);
        return seat === -1 ? { closed: true } : { closed: true,
            mapGeneration: summary.report.mapGeneration, results: summary.report.seats[seat] };
    }

    async function party(body) {
        const { op } = body;
        if (op === 'list') {
            const rooms = [];
            for (const [code, entry] of codes) {
                if (!entry.players || entry.room || entry.launching) continue;
                expireParty(code, entry);
                if (entry.players.size === 1) {
                    rooms.push({ code, map: entry.map, weapon: entry.weapon, count: 1 });
                }
                if (rooms.length === 32) break;
            }
            const leaderboard = [...totals].sort(([a, left], [b, right]) =>
                right.wins - left.wins || left.losses - right.losses || a.localeCompare(b))
                .slice(0, 10).map(([name, { wins, losses, draws }]) => ({
                    name, wins, losses, winRate: wins / (wins + losses + draws)
                }));
            return { rooms, leaderboard };
        }

        const name = typeof body.name === 'string' ? body.name.trim() : '';
        if ((op === 'host' || op === 'join' || op === 'update')
            && (!name || Array.from(name).length > 24 || /[\p{C}\u2028\u2029]/u.test(name))) {
            throw new RequestError(400, 'Enter a display name of 1 to 24 characters');
        }
        let code, entry, ticket;
        if (op === 'host') {
            if (typeof body.map !== 'string' || !label.test(body.map)
                || !validRoomWeapon('duels', body.weapon)
                || !validRoomScenes('duels', body.scenes)) {
                throw new RequestError(400, 'Invalid duel map or loadout');
            }
            if (codes.size + creating >= maxCodes) {
                throw new RequestError(503, 'Lobby room limit reached');
            }
            code = nextCode();
            entry = { map: body.map, mode: 'duels', weapon: body.weapon ?? 'vandal',
                scenes: body.scenes ?? 0, players: new Map() };
            ticket = addPlayer(entry, name, validColor(body.color));
            codes.set(code, entry);
        } else {
            code = roomCode(body);
            entry = codes.get(code);
            if (entry?.players) expireParty(code, entry);
            if (!codes.has(code)) {
                if (op === 'poll') return closedParty(code, body.ticket);
                if (op === 'leave') {
                    const summary = closedParty(code, body.ticket);
                    if ('results' in summary) return { ok: true, ...summary };
                }
                throw new RequestError(404, 'Room closed or code unknown');
            }
            if (!entry.players && op === 'join') return { legacy: true, code };
            if (op === 'join') {
                if (entry.players.size >= 2 || entry.room || entry.launching) {
                    throw new RequestError(409, 'Duel lobby is full or has started');
                }
                ticket = addPlayer(entry, name, validColor(body.color));
            } else {
                ticket = body.ticket;
                const player = entry.players?.get(ticket);
                if (!player) {
                    if (op === 'poll') return { closed: true };
                    throw new RequestError(404, 'Duel lobby seat expired');
                }
                if (op === 'leave') {
                    if (entry.launching) throw new RequestError(409, 'Duel is starting');
                    if (entry.room) {
                        const report = await end({ ...admin, room: entry.room });
                        updateRoom(code, entry, report);
                        return { ok: true, ...closedParty(code, ticket) };
                    } else {
                        entry.players.delete(ticket);
                        for (const remaining of entry.players.values()) remaining.ready = false;
                        expireParty(code, entry);
                    }
                    return { ok: true };
                }
                if (op !== 'poll' && op !== 'update') {
                    throw new RequestError(400, 'Invalid lobby action');
                }
                if (entry.room) {
                    if (!await checkRoom(code, entry)) return closedParty(code, ticket);
                } else {
                    player.until = now() + seatLeaseMs;
                }
                if (op === 'update' && !entry.launching && !entry.room) {
                    if (typeof body.ready !== 'boolean') {
                        throw new RequestError(400, 'Invalid ready state');
                    }
                    player.name = name;
                    if (body.color !== undefined) {
                        player.color = validColor(body.color);
                    }
                    player.ready = body.ready;
                    if (entry.players.size === 2 && [...entry.players.values()].every(p => p.ready)) {
                        const { map, mode, weapon, scenes } = entry;
                        entry.launching = true;
                        try {
                            entry.room = await create({ ...admin, map, mode, weapon, scenes,
                                seats: [...entry.players.keys()] });
                        } catch (error) {
                            for (const member of entry.players.values()) member.ready = false;
                            throw error;
                        } finally {
                            entry.launching = false;
                        }
                    }
                }
            }
        }
        return { code, ticket, map: entry.map, weapon: entry.weapon, scenes: entry.scenes ?? 0,
            started: !!entry.room,
            host: entry.players.keys().next().value === ticket,
            players: [...entry.players].map(([seat, p]) =>
                ({ name: p.name, color: p.color ?? 0, ready: p.ready, you: seat === ticket })) };
    }

    function updateRoom(code, entry, report) {
        if (codes.get(code) !== entry) return false;
        if (entry.players && report.mapGeneration && report.seats?.length === 2) {
            // Seats are assigned in insertion order when the room starts.
            const next = new Map(totals);
            const counted = [...entry.players.values()].map(({ name }, index) => {
                const previous = entry.counted?.[index] ?? {};
                const total = { ...(next.get(name) ?? { wins: 0, losses: 0, draws: 0 }) };
                const seat = {};
                for (const key of ['wins', 'losses', 'draws']) {
                    seat[key] = Math.max(previous[key] ?? 0, report.seats[index][key]);
                    total[key] += seat[key] - (previous[key] ?? 0);
                }
                if (total.wins + total.losses + total.draws) next.set(name, total);
                return seat;
            });
            if (counted.some((seat, i) => Object.keys(seat).some(key =>
                seat[key] !== (entry.counted?.[i]?.[key] ?? 0)))) {
                if (leaderboardFile) {
                    const temp = `${leaderboardFile}.tmp`;
                    writeFileSync(temp, JSON.stringify(Object.fromEntries(next)), { mode: 0o600 });
                    renameSync(temp, leaderboardFile);
                }
                totals = next;
                entry.counted = counted;
            }
        }
        if (report.active) {
            entry.report = report;
            return true;
        }
        codes.delete(code);
        if (entry.players) {
            if (summaries.size >= maxCodes) summaries.delete(summaries.keys().next().value);
            summaries.set(code, { tickets: [...entry.players.keys()],
                report: report.mapGeneration ? report : entry.report ?? report,
                until: now() + summaryRetentionMs });
        }
        return false;
    }

    function checkRoom(code, entry) {
        const { room } = entry;
        if (!lookups.has(room)) {
            const lookup = status({ ...admin, room })
                .then(report => updateRoom(code, entry, report))
                .finally(() => lookups.delete(room));
            lookups.set(room, lookup);
        }
        return lookups.get(room);
    }

    const server = createServer({
        maxHeaderSize: 4096, requestTimeout: 5000, headersTimeout: 5000,
        connectionsCheckingInterval: 1000
    }, async (request, response) => {
        const partyRoute = request.url === '/aimval/lobby/party';
        const healthRoute = request.method === 'GET' && request.url === '/aimval/lobby/health';
        if (!rateAllowed(request, healthRoute ? 'health' : partyRoute ? 'party' : 'room')) {
            return reply(response, 429, { error: 'Too many requests' });
        }
        if (healthRoute) {
            statusRequest ??= queryGameStatus(address, gamePort).then(JSON.parse)
                .finally(() => { statusRequest = undefined; });
            try {
                const status = await statusRequest;
                return reply(response, 200, {
                    ok: true, lobbyApiVersion,
                    gameUdpVersion: typeof status?.gameUdpVersion === 'string'
                        ? status.gameUdpVersion : null,
                    adminProtocolVersion: status?.adminProtocolVersion === adminProtocolVersion
                        ? adminProtocolVersion : null
                });
            } catch {
                return reply(response, 503, { ok: false, lobbyApiVersion, gameUdpVersion: null,
                    adminProtocolVersion: null, error: 'Game server unavailable' });
            }
        }
        const createRoute = request.url === '/aimval/lobby/rooms';
        if (request.method !== 'POST'
            || (!createRoute && !partyRoute && request.url !== '/aimval/lobby/join')) {
            return reply(response, 404, { error: 'Route not found' });
        }
        if (pending >= maxPending) return reply(response, 503, { error: 'Lobby busy' });
        ++pending;
        try {
            const body = await readBody(request);
            if (partyRoute) {
                reply(response, 200, await party(body));
            } else if (createRoute) {
                if (typeof body.map !== 'string' || typeof body.mode !== 'string'
                    || !label.test(body.map) || !roomModes.has(body.mode)) {
                    throw new RequestError(400, 'Invalid map or mode');
                }
                if (codes.size + creating >= maxCodes) {
                    throw new RequestError(503, 'Lobby room limit reached');
                }
                if (!validRoomBot(body.mode, body.bot)) {
                    throw new RequestError(400, 'Invalid duel bot rank');
                }
                if (!validRoomWeapon(body.mode, body.weapon)) {
                    throw new RequestError(400, 'Invalid duel weapon');
                }
                if (!validRoomScenes(body.mode, body.scenes)) {
                    throw new RequestError(400, 'Invalid duel scene count');
                }
                ++creating;
                try {
                    const room = await create({
                        ...admin, map: body.map, mode: body.mode,
                        ...(body.bot === undefined ? {} : { bot: body.bot }),
                        ...(body.weapon === undefined ? {} : { weapon: body.weapon }),
                        ...(body.scenes === undefined ? {} : { scenes: body.scenes })
                    });
                    const code = nextCode();
                    codes.set(code, { room, map: body.map, mode: body.mode,
                        weapon: body.weapon ?? 'vandal', bot: body.bot });
                    reply(response, 201, { code });
                } finally {
                    --creating;
                }
            } else {
                const code = roomCode(body);
                const entry = codes.get(code);
                if (entry?.players && (!entry.players.has(body.ticket) || !entry.room)) {
                    throw new RequestError(409, 'Join the duel lobby and ready up first');
                }
                if (!entry || !await checkRoom(code, entry)) {
                    throw new RequestError(404, 'Room closed or code unknown');
                }
                const { room, map, mode, weapon, bot } = entry;
                reply(response, 200, { address, port: gamePort, map, mode, weapon,
                    ...(bot && { bot }),
                    ...(body.describe === true ? {} : {
                        token: issueRoomToken({ secret, room,
                            ...(entry.players && { seat: body.ticket }) })
                    })
                });
            }
        } catch (error) {
            if (error instanceof RequestError) {
                reply(response, error.status, { error: error.message });
            } else if (error.code === 'NO_PLAYABLE_SCENES') {
                reply(response, 503, { error: 'No playable scenes on this map' });
            } else {
                const full = error.code === 'ROOM_LIMIT';
                reply(response, full ? 503 : 502, {
                    error: full ? 'Room unavailable. Check map, loadout and room capacity.'
                        : 'Game server unavailable'
                });
            }
        } finally {
            --pending;
        }
    });
    server.maxConnections = 128;
    const sweep = setInterval(() => {
        const time = now();
        for (const [ip, limit] of addresses) {
            if (limit.until <= time) addresses.delete(ip);
        }
        for (const [code, summary] of summaries) {
            if (summary.until <= time) summaries.delete(code);
        }
        for (let i = 0; i < 8 && lookups.size < maxPending; ++i) {
            const entry = cursor.next();
            if (entry.done) {
                cursor = codes.entries();
                break;
            }
            // A failed probe is inconclusive. The next pass checks it again.
            const [code, room] = entry.value;
            if (room.players) expireParty(code, room, time);
            if (codes.has(code) && room.room) checkRoom(code, room).catch(() => {});
        }
    }, sweepMs).unref();
    server.once('close', () => clearInterval(sweep));
    return {
        server,
        listen(port) { return server.listen(port, loopback); }
    };
}
