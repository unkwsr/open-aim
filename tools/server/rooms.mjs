import { createHmac, randomBytes, timingSafeEqual } from 'node:crypto';
import { createSocket } from 'node:dgram';

export const adminProtocolVersion = 'AV3';
const prefix = kind => Buffer.from(adminProtocolVersion + String.fromCharCode(kind), 'ascii');
const tag = (secret, message) => createHmac('sha256', secret).update(message).digest().subarray(0, 16);
const emptyId = Buffer.alloc(16);
const ranks = new Set([
    'iron', 'bronze', 'silver', 'gold', 'platinum', 'diamond', 'ascendant', 'immortal', 'radiant'
]);

export function validRoomBot(mode, bot) {
    return bot === undefined || (mode === 'duels' && ranks.has(bot));
}

export function validRoomWeapon(mode, weapon) {
    return weapon === undefined || (mode === 'duels' && typeof weapon === 'string'
        && (/^[a-z0-9]{1,24}$/.test(weapon) || /^random-(early|mid|end)$/.test(weapon)));
}

export function validRoomScenes(mode, scenes) {
    return scenes === undefined || scenes === 0
        || (mode === 'duels' && (scenes === 50 || scenes === 100 || scenes === 200));
}

function validateSecret(secret) {
    if (typeof secret !== 'string' || Buffer.byteLength(secret) < 32
        || Buffer.byteLength(secret) > 1024) {
        throw new Error('AIMVAL_LOBBY_SECRET must contain 32 to 1024 bytes');
    }
}

function roomSeat(secret, ticket) {
    return tag(secret, Buffer.from(`AimVal duel seat v2 ${ticket}`));
}

export function issueRoomToken({ secret, room, lifetimeSeconds = 30, seat }) {
    validateSecret(secret);
    if (!/^[0-9a-f]{32}$/.test(room) || !Number.isInteger(lifetimeSeconds)
        || lifetimeSeconds < 1 || lifetimeSeconds > 60
        || (seat !== undefined && (typeof seat !== 'string' || !/^[0-9a-f]{32}$/.test(seat)))) {
        throw new Error('Invalid room ID or token lifetime');
    }
    const claims = Buffer.alloc(40);
    Buffer.from(room, 'hex').copy(claims);
    const nonce = randomBytes(16);
    if (seat !== undefined) {
        tag(roomSeat(secret, seat), nonce.subarray(0, 8)).copy(nonce, 8, 0, 8);
    }
    nonce.copy(claims, 16);
    claims.writeBigUInt64LE(BigInt(Math.floor(Date.now() / 1000) + lifetimeSeconds), 32);
    const signature = tag(secret, Buffer.concat([Buffer.from('AimVal room token v1'), claims]));
    return Buffer.concat([claims, signature]).toString('hex');
}

export async function createRoom({
    host = '127.0.0.1', port = 7001, secret, map, mode, bot, weapon, scenes, seats,
    freezeSeconds, timeLimitSeconds
}) {
    if (typeof map !== 'string' || typeof mode !== 'string'
        || !/^[a-zA-Z0-9_-]{1,32}$/.test(map) || !/^[a-zA-Z0-9_-]{1,32}$/.test(mode)) {
        throw new Error('Invalid map or mode');
    }
    if (!validRoomBot(mode, bot)) throw new Error('Invalid duel bot rank');
    if (!validRoomWeapon(mode, weapon)) throw new Error('Invalid duel weapon');
    if (!validRoomScenes(mode, scenes)) throw new Error('Invalid duel scene count');
    if (seats !== undefined && (!Array.isArray(seats) || seats.length !== 2
        || !/^[0-9a-f]{32}$/.test(seats[0])
        || (bot === undefined ? !/^[0-9a-f]{32}$/.test(seats[1]) || seats[0] === seats[1]
            : seats[1] !== null))) {
        throw new Error('Invalid room seats');
    }
    const serverMode = mode === 'duels' && scenes
        ? `duels-${weapon ?? 'vandal'}-${scenes}`
        : (weapon && weapon !== 'vandal' ? `duels-${weapon}` : mode);
    function ticks(seconds, max) {
        if (seconds === undefined) return 0xffffffff;
        if (mode !== 'duels' || !Number.isFinite(seconds) || seconds < 0 || seconds > max) {
            throw new Error('Invalid duel timing');
        }
        return Math.round(seconds * 128);
    }
    const timing = Buffer.alloc(8);
    timing.writeUInt32LE(ticks(freezeSeconds, 60), 0);
    timing.writeUInt32LE(ticks(timeLimitSeconds, 600), 4);
    const labels = Buffer.concat([
        Buffer.from([map.length]), Buffer.from(map),
        Buffer.from([serverMode.length]), Buffer.from(serverMode),
        timing,
        ...(bot === undefined ? [] : [Buffer.from([bot.length]), Buffer.from(bot)]),
        ...(seats === undefined ? [] : [Buffer.from([0]), ...seats.map(ticket =>
            ticket === null ? emptyId : roomSeat(secret, ticket))])
    ]);
    const id = await adminRequest(host, port, secret, 10, 11, labels, 240_000);
    if (id && typeof id === 'object') {
        if (id.errorCode === 1) {
            const error = new Error('No playable scenes on this map');
            error.code = 'NO_PLAYABLE_SCENES';
            throw error;
        }
        if (id.errorCode === 2) {
            const error = new Error('Another match is using the server\'s map slots. Try again in a moment.');
            error.code = 'MAP_BUSY';
            throw error;
        }
        if (id.errorCode === 3) {
            const error = new Error('The match server is missing its rules files. Tell the host.');
            error.code = 'RULESETS_MISSING';
            throw error;
        }
        const error = new Error('Room capacity reached or map unavailable');
        error.code = 'ROOM_LIMIT';
        throw error;
    }
    if (id === null) {
        const error = new Error('Room capacity reached or map unavailable');
        error.code = 'ROOM_LIMIT';
        throw error;
    }
    return id;
}

export async function roomExists({ host = '127.0.0.1', port = 7001, secret, room }) {
    if (typeof room !== 'string' || !/^[0-9a-f]{32}$/.test(room)) {
        throw new Error('Invalid room ID');
    }
    return await adminRequest(host, port, secret, 12, 13, Buffer.from(room, 'hex')) === room;
}

export async function loadRoomMap({ host = '127.0.0.1', port = 7001, secret, room, map }) {
    if (!/^[0-9a-f]{32}$/.test(room) || !/^[a-z0-9-]{1,32}$/.test(map)) {
        throw new Error('Invalid room ID or map');
    }
    const data = Buffer.concat([Buffer.from(room, 'hex'), Buffer.from([map.length]), Buffer.from(map)]);
    return await adminRequest(host, port, secret, 17, 13, data) === room;
}

export async function refreshDuelScenes({ host = '127.0.0.1', port = 7001, secret, map }) {
    if (!/^[a-z0-9-]{1,32}$/.test(map)) throw new Error('Invalid map');
    const data = Buffer.concat([Buffer.from([map.length]), Buffer.from(map)]);
    return (await adminRequest(host, port, secret, 18, 13, data)) !== null;
}

export function roomSessionStatus(options) {
    return sessionRequest(options, 14);
}

export function endRoomSession(options) {
    return sessionRequest(options, 16);
}

async function sessionRequest({ host = '127.0.0.1', port = 7001, secret, room }, kind) {
    if (typeof room !== 'string' || !/^[0-9a-f]{32}$/.test(room)) {
        throw new Error('Invalid room ID');
    }
    const data = await adminRequest(host, port, secret, kind, 15, Buffer.from(room, 'hex'));
    const seats = [5, 17].map(offset => ({
        wins: data.readUInt32LE(offset),
        losses: data.readUInt32LE(offset + 4),
        draws: data.readUInt32LE(offset + 8)
    }));
    const deadline = data.readUInt32LE(33);
    return { active: data[0] === 1, mapGeneration: data.readUInt32LE(1), seats,
        sceneCount: data.readUInt32LE(29), reservationTicks: deadline === 0xffffffff ? null : deadline };
}

export async function roomSessionScene({ host = '127.0.0.1', port = 7001, secret, room, index }) {
    if (typeof room !== 'string' || !/^[0-9a-f]{32}$/.test(room) ||
        !Number.isInteger(index) || index < 0 || index > 0xffffffff) {
        throw new Error('Invalid Duel result request');
    }
    const data = Buffer.alloc(20);
    Buffer.from(room, 'hex').copy(data);
    data.writeUInt32LE(index, 16);
    const reply = await adminRequest(host, port, secret, 20, 21, data);
    return JSON.parse(reply.toString('utf8'));
}

async function adminRequest(host, port, secret, kind, replyKind, data, timeout = 3000) {
    validateSecret(secret);
    if (!Number.isInteger(port) || port < 1 || port > 65535) {
        throw new Error('Invalid admin port');
    }
    const nonce = randomBytes(16);
    const replySize = replyKind === 15 ? 73 : 52;
    const validLength = length => replyKind === 21 ? length > 36 && length <= 1024
        : length === replySize;
    const hello = Buffer.concat([prefix(8), nonce, Buffer.alloc(16)]);
    let request = hello;
    const socket = createSocket('udp4');
    try {
        return await new Promise((resolve, reject) => {
            let retry;
            let settled = false;
            const deadline = setTimeout(() => finish(new Error('AimVal room admin timed out')), timeout);
            function finish(error, room) {
                if (settled) return;
                settled = true;
                clearTimeout(deadline);
                clearInterval(retry);
                if (error) reject(error);
                else resolve(room);
            }
            const send = (packet = request) => socket.send(packet, error => {
                if (error && error.code !== 'ECONNREFUSED') finish(error);
            });
            socket.on('error', error => {
                if (error.code !== 'ECONNREFUSED') finish(error);
            });
            socket.on('message', packet => {
                if (!packet.subarray(4, 20).equals(nonce)) return;
                if (packet.length === 36
                    && packet.subarray(0, 4).equals(prefix(9))) {
                    const claims = Buffer.concat([prefix(kind), nonce, packet.subarray(20, 36), data]);
                    const signed = Buffer.concat([claims, tag(secret, claims)]);
                    if (!signed.equals(request)) {
                        request = signed;
                        send();
                    }
                } else if (request[3] === kind && validLength(packet.length)
                    && packet.subarray(0, 4).equals(prefix(replyKind))
                    && timingSafeEqual(tag(secret, packet.subarray(0, -16)), packet.subarray(-16))) {
                    const body = packet.subarray(20, -16);
                    finish(null, replyKind === 15 || replyKind === 21 ? body
                        : body.equals(emptyId) ? null : body.toString('hex'));
                } else if (request[3] === kind && kind === 10 && packet.length === 37
                    && packet.subarray(0, 4).equals(prefix(19))
                    && timingSafeEqual(tag(secret, packet.subarray(0, -16)), packet.subarray(-16))) {
                    finish(null, { errorCode: packet[20] });
                }
            });
            socket.connect(port, host, () => {
                if (settled) return;
                send();
                let attempts = 0;
                retry = setInterval(() => send(++attempts % 10 === 0 ? hello : request), 150);
            });
        });
    } finally {
        socket.close();
    }
}
