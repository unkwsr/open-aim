import { randomBytes, randomInt } from 'node:crypto';
import { readFileSync, renameSync, writeFileSync } from 'node:fs';
import { createServer } from 'node:http';
import { isIP } from 'node:net';
import { join } from 'node:path';
import { setTimeout as delay } from 'node:timers/promises';
import { queryGameStatus } from '../../tools/server/game-status.mjs';
import {
    adminProtocolVersion, createRoom, endRoomSession, issueRoomToken, roomSessionStatus,
    roomSessionScene, validRoomBot, validRoomScenes, validRoomWeapon
} from '../../tools/server/rooms.mjs';
import { mapInfo, randomMapId, randomWeaponId, weaponInfo } from './catalog.mjs';

const loopback = '127.0.0.1';
const alphabet = '23456789ABCDEFGHJKLMNPQRSTUVWXYZ';
const codeFormat = /^[2-9A-HJ-NP-Z]{6}$/i;
const inviteFormat = /^aimval:\/\/join\/([2-9A-HJ-NP-Z]{6})$/i;
const roomModes = new Set(['pvp', 'duel', 'duels']);
const bodyLimit = 2048;
const rateWindowMs = 60_000;
const maxAddresses = 2048;
const maxPending = 32;
const seatLeaseMs = 45_000;
const summaryRetentionMs = 60_000;
const lobbyApiVersion = 2;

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
    create = createRoom, status = roomSessionStatus, end = endRoomSession,
    scene = roomSessionScene, now = Date.now, launchRetryMs = 250,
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
    const sessions = new Map();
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
        return ++limit.requests <= (route === 'party' ? rateLimit * 12 :
            route === 'health' ? rateLimit * 4 : rateLimit);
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
        let value = body.code;
        if (typeof value === 'string') {
            const invite = inviteFormat.exec(value.trim());
            if (invite) value = invite[1];
        }
        if (typeof value !== 'string' || !codeFormat.test(value)) {
            throw new RequestError(400, 'Invalid room code');
        }
        return value.toUpperCase();
    }

    function retainSummary(code, entry) {
        if (!entry.summary || summaries.has(code)) return;
        if (summaries.size >= maxCodes) summaries.delete(summaries.keys().next().value);
        summaries.set(code, { tickets: entry.summary.tickets,
            report: { mapGeneration: entry.summary.mapGeneration,
                seats: entry.summary.results },
            until: now() + summaryRetentionMs });
    }

    function expireParty(code, entry, time = now()) {
        if (entry.room) return;
        const before = entry.players.size;
        for (const [ticket, player] of entry.players) {
            if (player.until <= time) entry.players.delete(ticket);
        }
        if (entry.players.size === 0) {
            retainSummary(code, entry);
            codes.delete(code);
        }
        if (before !== entry.players.size) {
            if (!entry.players.has(entry.hostTicket)) {
                entry.hostTicket = entry.players.keys().next().value ?? null;
            }
            bumpRevision(entry);
        }
    }

    function validColor(value) {
        if (value === undefined) return 0;
        if (!Number.isInteger(value) || value < 0 || value > 7) {
            throw new RequestError(400, 'Invalid player color');
        }
        return value;
    }

    function validSeconds(value, maximum, name) {
        if (value === undefined || value === null) return null;
        if (typeof value !== 'number' || !Number.isFinite(value) || value < 0 || value > maximum) {
            throw new RequestError(400, `Invalid ${name}`);
        }
        return Math.round(value * 10) / 10;
    }

    function validMap(value) {
        const info = mapInfo(value);
        if (!info) throw new RequestError(400, 'Invalid duel map');
        return info;
    }

    function validWeapon(value) {
        const info = weaponInfo(value);
        if (!info) throw new RequestError(400, 'Invalid duel weapon');
        return info.id;
    }

    function addPlayer(entry, name, color = 0) {
        const ticket = randomBytes(16).toString('hex');
        entry.players.set(ticket, { name, color, ready: false, until: now() + seatLeaseMs });
        return ticket;
    }

    function bumpRevision(entry) {
        entry.revision = (entry.revision ?? 0) + 1;
        for (const player of entry.players.values()) player.ready = false;
    }

    function checkRevision(body, entry) {
        if (!Number.isSafeInteger(body.revision) || body.revision !== entry.revision) {
            throw new RequestError(409, 'Lobby settings changed. Ready again.');
        }
    }

    function partySummary(entry, ticket) {
        if (!entry.summary) return null;
        const seat = entry.summary.tickets.indexOf(ticket);
        if (seat === -1) return null;
        return { mapGeneration: entry.summary.mapGeneration,
            results: entry.summary.results[seat] };
    }

    function partyState(code, entry, ticket) {
        const info = mapInfo(entry.map) ?? { id: entry.map, name: entry.map, image: null };
        const players = [...entry.players].map(([seat, player]) =>
            ({ name: player.name, color: player.color ?? 0, ready: player.ready,
                you: seat === ticket }));
        const summary = partySummary(entry, ticket);
        return { code, ticket, map: info.id, mapName: info.name, mapImage: info.image,
            weapon: entry.weapon, scenes: entry.scenes ?? 0,
            freezeSeconds: entry.freezeSeconds ?? null,
            timeLimitSeconds: entry.timeLimitSeconds ?? null, bot: entry.bot ?? null,
            revision: entry.revision ?? 0, started: !!entry.room,
            host: entry.hostTicket === ticket, players,
            ...(summary ? { summary } : {}) };
    }

    function hostEntry(entry, ticket) {
        if (entry.hostTicket !== ticket) {
            throw new RequestError(403, 'Only the host can change the lobby');
        }
    }

    async function launch(code, entry) {
        const players = [...entry.players];
        const { hostTicket, revision } = entry;
        const soloBot = !!entry.bot && players.length === 1;
        if (!(players.length === 2 || soloBot)
            || !players.every(([, player]) => player.ready)) return false;
        const map = entry.map === 'random' ? randomMapId() : entry.map;
        const weapon = entry.weapon.startsWith('random-')
            ? randomWeaponId(entry.weapon.slice('random-'.length)) : entry.weapon;
        if (!map || !weapon) throw new RequestError(400, 'Invalid duel setup');
        entry.launching = true;
        try {
            const createArgs = { ...admin, map, mode: 'duels', weapon,
                scenes: entry.scenes ?? 0, seats: soloBot
                    ? [players[0][0], null] : players.map(([ticket]) => ticket),
                ...(entry.bot ? { bot: entry.bot } : {}),
                ...(entry.freezeSeconds == null ? {} : { freezeSeconds: entry.freezeSeconds }),
                ...(entry.timeLimitSeconds == null ? {}
                    : { timeLimitSeconds: entry.timeLimitSeconds }) };
            let room;
            try {
                room = await create(createArgs);
            } catch (error) {
                if (error.code === 'NO_PLAYABLE_SCENES' || error.code === 'RULESETS_MISSING') throw error;
                if (launchRetryMs > 0) await delay(launchRetryMs);
                expireParty(code, entry);
                if (codes.get(code) !== entry || entry.hostTicket !== hostTicket ||
                    entry.revision !== revision) {
                    throw new RequestError(409, 'Lobby changed while starting. Ready again.');
                }
                room = await create(createArgs);
            }
            expireParty(code, entry);
            if (codes.get(code) !== entry || entry.hostTicket !== hostTicket ||
                entry.revision !== revision) {
                await end({ ...admin, room });
                throw new RequestError(409, 'Lobby changed while starting. Ready again.');
            }
            entry.room = room;
            sessions.set(room, { code, tickets: players.map(([ticket]) => ticket) });
            entry.roomMap = map;
            entry.roomWeapon = weapon;
            entry.summary = undefined;
            entry.counted = undefined;
        } catch (error) {
            if (error instanceof RequestError) {
                for (const player of entry.players.values()) player.ready = false;
            }
            throw error;
        } finally {
            entry.launching = false;
        }
        return true;
    }

    function closedParty(code, ticket) {
        const summary = summaries.get(code);
        if (!summary || summary.until <= now()) return { closed: true };
        const seat = summary.tickets.indexOf(ticket);
        return seat === -1 ? { closed: true } : { closed: true,
            mapGeneration: summary.report.mapGeneration, results: summary.report.seats[seat] };
    }

    async function sessionAction(body) {
        const code = roomCode(body);
        const session = sessions.get(body.session);
        const seat = session?.tickets.indexOf(body.ticket) ?? -1;
        if (session?.code !== code || seat < 0 || session.until <= now()) {
            return { state: 'expired' };
        }
        const entry = codes.get(code);
        if (entry?.room === body.session) {
            if (body.op === 'finish') {
                const report = await end({ ...admin, room: body.session });
                updateRoom(code, entry, report, body.session);
            } else {
                await checkRoom(code, entry);
            }
        }
        if (body.op === 'finish' && body.leave === true && session.until &&
            entry?.lastRoom === body.session && !entry.room && entry.players.delete(body.ticket)) {
            if (entry.hostTicket === body.ticket)
                entry.hostTicket = entry.players.keys().next().value ?? null;
            bumpRevision(entry);
            expireParty(code, entry);
        }
        const report = session.report;
        const state = session.until ? 'completed' : 'active';
        if (body.op === 'reconnect' && state === 'active') {
            return { state, seat, reservationTicks: report?.reservationTicks ?? null,
                address, port: gamePort,
                token: issueRoomToken({ secret, room: body.session, seat: body.ticket }) };
        }
        const count = report?.sceneCount ?? 0;
        const from = body.from ?? 0;
        if (!Number.isSafeInteger(from) || from < 0 || from > count)
            throw new RequestError(400, 'Invalid result index');
        const indexes = Array.from({ length: Math.min(8, count - from) }, (_, i) => from + i);
        const rows = await Promise.all(indexes.map(index =>
            scene({ ...admin, room: body.session, index })));
        if (rows.some(row => !row)) throw new RequestError(503, 'Duel results unavailable');
        return { state, seat, count, rows, totals: report?.seats?.[seat] };
    }

    async function party(body) {
        const { op } = body;
        if (op === 'finish' || op === 'reconnect' || op === 'results') return sessionAction(body);
        if (op === 'list') {
            const rooms = [];
            for (const [code, entry] of codes) {
                if (!entry.players || entry.room || entry.launching || entry.bot) continue;
                expireParty(code, entry);
                if (entry.players.size === 1) {
                    const info = mapInfo(entry.map) ?? { id: entry.map, name: entry.map,
                        image: null };
                    rooms.push({ code, map: info.id, name: info.name, image: info.image,
                        weapon: entry.weapon, count: 1 });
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
            const map = validMap(body.map);
            const weapon = body.weapon === undefined ? 'vandal' : validWeapon(body.weapon);
            if (!validRoomScenes('duels', body.scenes)) {
                throw new RequestError(400, 'Invalid duel scene count');
            }
            if (body.bot != null && !validRoomBot('duels', body.bot)) {
                throw new RequestError(400, 'Invalid duel bot rank');
            }
            if (codes.size + creating >= maxCodes) {
                throw new RequestError(503, 'Lobby room limit reached');
            }
            code = nextCode();
            entry = { map: map.id, mode: 'duels', weapon, scenes: body.scenes ?? 0,
                freezeSeconds: validSeconds(body.freezeSeconds, 60, 'freeze override'),
                timeLimitSeconds: validSeconds(body.timeLimitSeconds, 600, 'time limit'),
                bot: body.bot ?? null, players: new Map(), revision: 0, hostTicket: null };
            ticket = addPlayer(entry, name, validColor(body.color));
            entry.hostTicket = ticket;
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
                if (entry.bot || entry.players.size >= 2 || entry.room || entry.launching) {
                    throw new RequestError(409, 'Duel lobby is full or has started');
                }
                ticket = addPlayer(entry, name, validColor(body.color));
                bumpRevision(entry);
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
                        const room = entry.room;
                        const report = await end({ ...admin, room });
                        updateRoom(code, entry, report, room);
                        const summary = partySummary(entry, ticket);
                        entry.players.delete(ticket);
                        if (entry.hostTicket === ticket) {
                            entry.hostTicket = entry.players.keys().next().value ?? null;
                        }
                        bumpRevision(entry);
                        expireParty(code, entry);
                        return { ok: true, closed: true,
                            ...(summary ?? closedParty(code, ticket)) };
                    }
                    const summary = partySummary(entry, ticket);
                    entry.players.delete(ticket);
                    if (entry.hostTicket === ticket) {
                        entry.hostTicket = entry.players.keys().next().value ?? null;
                    }
                    bumpRevision(entry);
                    expireParty(code, entry);
                    return summary ? { ok: true, closed: true, ...summary } : { ok: true };
                }
                if (op === 'settings') {
                    hostEntry(entry, ticket);
                    if (entry.room || entry.launching) {
                        throw new RequestError(409, 'Duel is starting or in a session');
                    }
                    checkRevision(body, entry);
                    const changes = {};
                    if (body.map !== undefined) changes.map = validMap(body.map).id;
                    if (body.weapon !== undefined) changes.weapon = validWeapon(body.weapon);
                    if (body.scenes !== undefined) {
                        if (!validRoomScenes('duels', body.scenes)) {
                            throw new RequestError(400, 'Invalid duel scene count');
                        }
                        changes.scenes = body.scenes;
                    }
                    if ('freezeSeconds' in body) {
                        changes.freezeSeconds = validSeconds(body.freezeSeconds, 60,
                            'freeze override');
                    }
                    if ('timeLimitSeconds' in body) {
                        changes.timeLimitSeconds = validSeconds(body.timeLimitSeconds, 600,
                            'time limit');
                    }
                    if ('bot' in body) {
                        if (!validRoomBot('duels', body.bot ?? undefined)) {
                            throw new RequestError(400, 'Invalid duel bot rank');
                        }
                        if (body.bot != null && entry.players.size > 1) {
                            throw new RequestError(400, 'Solo bot rank needs an empty lobby');
                        }
                        changes.bot = body.bot ?? null;
                    }
                    if (Object.entries(changes).some(([key, value]) => entry[key] !== value)) {
                        Object.assign(entry, changes);
                        entry.summary = undefined;
                        bumpRevision(entry);
                    }
                    return partyState(code, entry, ticket);
                }
                if (op === 'kick') {
                    hostEntry(entry, ticket);
                    if (entry.room || entry.launching) {
                        throw new RequestError(409, 'Duel is starting or in a session');
                    }
                    checkRevision(body, entry);
                    const seats = [...entry.players.keys()];
                    let target;
                    if (Number.isInteger(body.seat)) target = seats[body.seat];
                    if (typeof body.target === 'string') {
                        target = [...entry.players].find(([, member]) =>
                            member.name === body.target)?.[0];
                    }
                    if (!target || target === ticket || !entry.players.has(target)) {
                        throw new RequestError(400, 'Invalid kick target');
                    }
                    entry.players.delete(target);
                    entry.summary = undefined;
                    bumpRevision(entry);
                    return partyState(code, entry, ticket);
                }
                if (op !== 'poll' && op !== 'update') {
                    throw new RequestError(400, 'Invalid lobby action');
                }
                if (op === 'update') checkRevision(body, entry);
                if (entry.room) {
                    if (!await checkRoom(code, entry)) return closedParty(code, ticket);
                } else {
                    player.until = now() + seatLeaseMs;
                }
                if (op === 'update' && !entry.launching && !entry.room) {
                    if (typeof body.ready !== 'boolean') {
                        throw new RequestError(400, 'Invalid ready state');
                    }
                    const color = body.color === undefined ? player.color : validColor(body.color);
                    player.name = name;
                    player.color = color;
                    player.ready = body.ready;
                    if (await launch(code, entry)) {
                        return partyState(code, entry, ticket);
                    }
                }
            }
        }
        return partyState(code, entry, ticket);
    }

    function updateRoom(code, entry, report, room) {
        if (codes.get(code) !== entry) return false;
        if (entry.room !== room) return !!entry.room;
        const session = sessions.get(room);
        if (session) {
            session.report = report;
            if (!report.active) session.until = now() + summaryRetentionMs;
        }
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
        if (entry.room && entry.players) {
            // Keep the party entry and its settings so Rematch can ready the same lobby again.
            const final = report.seats ? report : entry.report ?? report;
            entry.summary = { mapGeneration: final.mapGeneration ?? 0,
                tickets: [...entry.players.keys()], results: final.seats ?? [] };
            entry.lastRoom = room;
            entry.room = undefined;
            entry.report = undefined;
            entry.counted = undefined;
            entry.revision = (entry.revision ?? 0) + 1;
            for (const player of entry.players.values()) {
                player.ready = false;
                player.until = now() + seatLeaseMs;
            }
            return entry.players.size > 0;
        }
        if (entry.players) {
            if (summaries.size >= maxCodes) summaries.delete(summaries.keys().next().value);
            summaries.set(code, { tickets: [...entry.players.keys()],
                report: report.mapGeneration ? report : entry.report ?? report,
                until: now() + summaryRetentionMs });
        }
        codes.delete(code);
        return false;
    }

    function checkRoom(code, entry) {
        const { room } = entry;
        if (!lookups.has(room)) {
            const lookup = status({ ...admin, room })
                .then(report => updateRoom(code, entry, report, room))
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
                const map = mapInfo(body.map);
                if (!map || map.id === 'random' || typeof body.mode !== 'string'
                    || !roomModes.has(body.mode)) {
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
                let weapon = body.weapon;
                if (body.mode === 'duels' && typeof weapon === 'string'
                    && weapon.startsWith('random-')) {
                    weapon = randomWeaponId(weapon.slice('random-'.length));
                    if (!weapon) throw new RequestError(400, 'Invalid duel weapon');
                }
                ++creating;
                try {
                    const room = await create({
                        ...admin, map: map.id, mode: body.mode,
                        ...(body.bot === undefined ? {} : { bot: body.bot }),
                        ...(weapon === undefined ? {} : { weapon }),
                        ...(body.scenes === undefined ? {} : { scenes: body.scenes })
                    });
                    const code = nextCode();
                    codes.set(code, { room, map: map.id, mode: body.mode,
                        weapon: weapon ?? 'vandal', bot: body.bot });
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
                if (!entry || !await checkRoom(code, entry) || !entry.room) {
                    throw new RequestError(404, 'Room closed or code unknown');
                }
                const { room, mode, bot } = entry;
                const map = entry.roomMap ?? entry.map;
                const weapon = entry.roomWeapon ?? entry.weapon;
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
            } else if (error.code === 'MAP_BUSY') {
                reply(response, 503, {
                    error: "Another match is using the server's map slots. Try again in a moment."
                });
            } else if (error.code === 'RULESETS_MISSING') {
                reply(response, 503, {
                    error: 'The match server is missing its rules files. Tell the host.'
                });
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
        for (const [id, session] of sessions) {
            if (session.until <= time) sessions.delete(id);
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
