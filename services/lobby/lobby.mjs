import { randomInt } from 'node:crypto';
import { createServer } from 'node:http';
import { isIP } from 'node:net';
import {
    createRoom, issueRoomToken, roomExists, validRoomBot, validRoomWeapon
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
    create = createRoom, exists = roomExists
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
    const addresses = new Map();
    const lookups = new Map();
    let pending = 0;
    let creating = 0;
    let cursor = codes.entries();

    function rateAllowed(request) {
        const peer = request.socket.remoteAddress;
        const real = request.headers['x-real-ip'];
        const ip = peer === loopback && typeof real === 'string' && isIP(real) ? real : peer;
        const now = Date.now();
        let limit = addresses.get(ip);
        if (!limit || limit.until <= now) {
            if (addresses.size >= maxAddresses && !addresses.has(ip)) return false;
            limit = { until: now + rateWindowMs, requests: 0 };
            addresses.set(ip, limit);
        }
        return ++limit.requests <= rateLimit;
    }

    function checkRoom(code, entry) {
        const { room } = entry;
        if (!lookups.has(room)) {
            const lookup = exists({ ...admin, room }).then(active => {
                if (!active && codes.get(code) === entry) codes.delete(code);
                return active;
            }).finally(() => lookups.delete(room));
            lookups.set(room, lookup);
        }
        return lookups.get(room);
    }

    const server = createServer({
        maxHeaderSize: 4096, requestTimeout: 5000, headersTimeout: 5000,
        connectionsCheckingInterval: 1000
    }, async (request, response) => {
        if (!rateAllowed(request)) return reply(response, 429, { error: 'Too many requests' });
        if (request.method === 'GET' && request.url === '/aimval/lobby/health') {
            return reply(response, 200, { ok: true });
        }
        const createRoute = request.url === '/aimval/lobby/rooms';
        if (request.method !== 'POST' || (!createRoute && request.url !== '/aimval/lobby/join')) {
            return reply(response, 404, { error: 'Route not found' });
        }
        if (pending >= maxPending) return reply(response, 503, { error: 'Lobby busy' });
        ++pending;
        try {
            const body = await readBody(request);
            if (createRoute) {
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
                ++creating;
                try {
                    const room = await create({
                        ...admin, map: body.map, mode: body.mode,
                        ...(body.bot === undefined ? {} : { bot: body.bot }),
                        ...(body.weapon === undefined ? {} : { weapon: body.weapon })
                    });
                    let code;
                    do {
                        code = Array.from({ length: 6 },
                            () => alphabet[randomInt(alphabet.length)]).join('');
                    } while (codes.has(code));
                    codes.set(code, { room, map: body.map, mode: body.mode,
                        weapon: body.weapon ?? 'vandal' });
                    reply(response, 201, { code });
                } finally {
                    --creating;
                }
            } else {
                if (typeof body.code !== 'string' || !codeFormat.test(body.code)) {
                    throw new RequestError(400, 'Invalid room code');
                }
                const code = body.code.toUpperCase();
                const entry = codes.get(code);
                if (!entry || !await checkRoom(code, entry)) {
                    throw new RequestError(404, 'Room closed or code unknown');
                }
                const { room, map, mode, weapon } = entry;
                reply(response, 200, { address, port: gamePort, map, mode, weapon,
                    ...(body.describe === true ? {} : { token: issueRoomToken({ secret, room }) })
                });
            }
        } catch (error) {
            if (error instanceof RequestError) {
                reply(response, error.status, { error: error.message });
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
        const now = Date.now();
        for (const [ip, limit] of addresses) {
            if (limit.until <= now) addresses.delete(ip);
        }
        for (let i = 0; i < 8 && lookups.size < maxPending; ++i) {
            const entry = cursor.next();
            if (entry.done) {
                cursor = codes.entries();
                break;
            }
            // A failed probe is inconclusive. The next pass checks it again.
            checkRoom(...entry.value).catch(() => {});
        }
    }, sweepMs).unref();
    server.once('close', () => clearInterval(sweep));
    return {
        server,
        listen(port) { return server.listen(port, loopback); }
    };
}
