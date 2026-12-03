import { createHash, randomBytes, timingSafeEqual } from 'node:crypto';
import { createServer } from 'node:http';
import { isIP } from 'node:net';
import { DatabaseSync } from 'node:sqlite';

const bodyLimit = 128 * 1024;
const docLimit = 100 * 1024;
const pageSize = 50;
const sessionDays = 30;
const publishPerDay = 10;
const rateWindowMs = 60_000;
const ratePerAddress = 120;
const shareFormat = /^[0-9a-f]{16}$/;
const statuses = new Set(['pending', 'approved', 'rejected', 'hidden']);

class RequestError extends Error {
    constructor(status, message) {
        super(message);
        this.status = status;
    }
}

function reply(response, status, body) {
    if (response.destroyed) return;
    response.writeHead(status, {
        'Content-Type': 'application/json; charset=utf-8',
        'Cache-Control': 'no-store',
        'X-Content-Type-Options': 'nosniff',
        ...(status === 413 ? { Connection: 'close' } : {})
    }).end(JSON.stringify(body));
}

function tokenHash(token) {
    return createHash('sha256').update(token).digest('hex');
}

function sameSecret(left, right) {
    const a = Buffer.from(String(left ?? ''));
    const b = Buffer.from(String(right ?? ''));
    return a.length === b.length && a.length > 0 && timingSafeEqual(a, b);
}

function text(value, minimum, maximum, { multiline = false } = {}) {
    if (typeof value !== 'string') return null;
    const trimmed = value.trim();
    if (trimmed.length < minimum || trimmed.length > maximum) return null;
    const control = multiline ? /[\u0000-\u0008\u000b\u000c\u000e-\u001f]/ : /[\u0000-\u001f\u007f]/;
    return control.test(trimmed) ? null : trimmed;
}

function finite(value, minimum, maximum) {
    return typeof value === 'number' && Number.isFinite(value) &&
        value >= minimum && value <= maximum;
}

async function readJson(request) {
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
    if (size === 0) throw new RequestError(400, 'Expected a JSON body');
    try {
        const body = JSON.parse(Buffer.concat(chunks).toString('utf8'));
        if (body && typeof body === 'object' && !Array.isArray(body)) return body;
    } catch {
        // Use the same response for invalid JSON and non-object bodies.
    }
    throw new RequestError(400, 'Expected a JSON object');
}

function iso(now) {
    return now().toISOString();
}

function publicItem(row, likes) {
    return {
        shareCode: row.share_code,
        name: row.title,
        title: row.title,
        description: row.description,
        mapId: row.map_id,
        type: 'aim',
        sceneKey: `set-${row.share_code}`,
        status: row.status,
        likes,
        playCount: 0,
        createTime: row.created_at,
        updateTime: row.updated_at
    };
}

function moderationItem(row) {
    return {
        shareCode: row.share_code,
        title: row.title,
        description: row.description,
        mapId: row.map_id,
        status: row.status,
        createdUtc: row.created_at,
        author: { name: row.author, uid: row.author_public }
    };
}

function leaderboardRow(row) {
    return {
        name: row.name,
        score: row.score,
        seconds: row.seconds,
        accuracy: row.accuracy,
        killed: row.killed,
        total: row.total,
        createdUtc: row.created_at
    };
}

export function createWorkshop({
    dbPath = ':memory:',
    maps = [],
    discord = {},
    adminToken = '',
    exchange = null,
    fetchImpl = fetch,
    now = () => new Date(),
    maxCodesPerDay = publishPerDay,
    addressRate = ratePerAddress,
    newShareCode = () => randomBytes(8).toString('hex')
} = {}) {
    const database = new DatabaseSync(dbPath);
    database.exec(`
        PRAGMA journal_mode = WAL;
        PRAGMA foreign_keys = ON;
        CREATE TABLE IF NOT EXISTS users (
            discord_id TEXT PRIMARY KEY,
            public_id TEXT NOT NULL UNIQUE,
            name TEXT NOT NULL,
            created_at TEXT NOT NULL,
            banned_at TEXT
        );
        CREATE TABLE IF NOT EXISTS sessions (
            token_hash TEXT PRIMARY KEY,
            user_id TEXT NOT NULL REFERENCES users(discord_id),
            created_at TEXT NOT NULL,
            expires_at TEXT NOT NULL
        );
        CREATE TABLE IF NOT EXISTS drills (
            id INTEGER PRIMARY KEY,
            share_code TEXT NOT NULL UNIQUE,
            owner_id TEXT NOT NULL REFERENCES users(discord_id),
            title TEXT NOT NULL,
            description TEXT NOT NULL,
            map_id TEXT,
            doc_json TEXT NOT NULL,
            doc_sha256 TEXT NOT NULL,
            status TEXT NOT NULL,
            created_at TEXT NOT NULL,
            updated_at TEXT NOT NULL,
            moderator_id TEXT,
            moderation_note TEXT
        );
        CREATE INDEX IF NOT EXISTS drills_public ON drills(status, updated_at DESC);
        CREATE INDEX IF NOT EXISTS drills_owner ON drills(owner_id, created_at);
        CREATE TABLE IF NOT EXISTS likes (
            user_id TEXT NOT NULL REFERENCES users(discord_id),
            drill_id INTEGER NOT NULL REFERENCES drills(id),
            created_at TEXT NOT NULL,
            PRIMARY KEY (user_id, drill_id)
        );
        CREATE INDEX IF NOT EXISTS likes_drill ON likes(drill_id);
        CREATE TABLE IF NOT EXISTS scores (
            id INTEGER PRIMARY KEY,
            drill_id INTEGER NOT NULL REFERENCES drills(id),
            user_id TEXT NOT NULL REFERENCES users(discord_id),
            score REAL NOT NULL,
            seconds REAL NOT NULL,
            accuracy REAL NOT NULL,
            killed INTEGER NOT NULL,
            total INTEGER NOT NULL,
            created_at TEXT NOT NULL,
            UNIQUE (drill_id, user_id)
        );
        CREATE INDEX IF NOT EXISTS scores_board ON scores(drill_id, score DESC, seconds ASC);
    `);

    const allowedMaps = new Set(maps);
    const addresses = new Map();

    const statements = {
        user: database.prepare(
            'SELECT discord_id, public_id, name, banned_at FROM users WHERE discord_id = ?'),
        addUser: database.prepare(
            'INSERT INTO users(discord_id, public_id, name, created_at) VALUES(?, ?, ?, ?) ' +
            'ON CONFLICT(discord_id) DO UPDATE SET name = excluded.name'),
        session: database.prepare(
            'SELECT s.user_id, s.expires_at, u.name, u.public_id, u.banned_at FROM sessions s ' +
            'JOIN users u ON u.discord_id = s.user_id WHERE s.token_hash = ?'),
        addSession: database.prepare(
            'INSERT INTO sessions(token_hash, user_id, created_at, expires_at) VALUES(?, ?, ?, ?)'),
        dropSession: database.prepare('DELETE FROM sessions WHERE token_hash = ?'),
        cleanSessions: database.prepare('DELETE FROM sessions WHERE expires_at < ?'),
        recentUploads: database.prepare(
            'SELECT COUNT(*) AS count FROM drills WHERE owner_id = ? AND created_at >= ?'),
        codeTaken: database.prepare('SELECT 1 FROM drills WHERE share_code = ?'),
        insertDrill: database.prepare(
            'INSERT INTO drills(share_code, owner_id, title, description, map_id, doc_json, ' +
            'doc_sha256, status, created_at, updated_at) VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?)'),
        drillByCode: database.prepare(
            'SELECT d.*, u.name AS author, u.public_id AS author_public FROM drills d ' +
            'JOIN users u ON u.discord_id = d.owner_id WHERE d.share_code = ?'),
        approvedCount: database.prepare("SELECT COUNT(*) AS count FROM drills WHERE status = 'approved'"),
        approvedPage: database.prepare(
            "SELECT d.* FROM drills d WHERE d.status = 'approved' " +
            'ORDER BY d.updated_at DESC, d.id DESC LIMIT ? OFFSET ?'),
        pendingCount: database.prepare(
            "SELECT COUNT(*) AS count FROM drills WHERE status = 'pending'"),
        pendingPage: database.prepare(
            "SELECT d.*, u.name AS author, u.public_id AS author_public FROM drills d " +
            "JOIN users u ON u.discord_id = d.owner_id WHERE d.status = 'pending' " +
            "ORDER BY d.created_at ASC, d.id ASC LIMIT ? OFFSET ?"),
        userByPublic: database.prepare(
            'SELECT discord_id, public_id, name, banned_at FROM users WHERE public_id = ?'),
        setBan: database.prepare('UPDATE users SET banned_at = ? WHERE public_id = ?'),
        likeCount: database.prepare('SELECT COUNT(*) AS count FROM likes WHERE drill_id = ?'),
        liked: database.prepare('SELECT 1 FROM likes WHERE drill_id = ? AND user_id = ?'),
        addLike: database.prepare('INSERT OR IGNORE INTO likes(user_id, drill_id, created_at) VALUES(?, ?, ?)'),
        dropLike: database.prepare('DELETE FROM likes WHERE user_id = ? AND drill_id = ?'),
        moderate: database.prepare(
            'UPDATE drills SET status = ?, moderator_id = ?, moderation_note = ?, updated_at = ? ' +
            'WHERE share_code = ?'),
        scoreUpsert: database.prepare(
            'INSERT INTO scores(drill_id, user_id, score, seconds, accuracy, killed, total, created_at) ' +
            'VALUES(?, ?, ?, ?, ?, ?, ?, ?) ON CONFLICT(drill_id, user_id) DO UPDATE SET ' +
            'score = excluded.score, seconds = excluded.seconds, accuracy = excluded.accuracy, ' +
            'killed = excluded.killed, total = excluded.total, created_at = excluded.created_at ' +
            'WHERE excluded.score > scores.score OR (excluded.score = scores.score AND ' +
            'excluded.seconds < scores.seconds)'),
        top: database.prepare(
            'SELECT s.score, s.seconds, s.accuracy, s.killed, s.total, s.created_at, u.name ' +
            'FROM scores s JOIN users u ON u.discord_id = s.user_id WHERE s.drill_id = ? ' +
            'ORDER BY s.score DESC, s.seconds ASC, s.created_at ASC LIMIT 5'),
        best: database.prepare(
            'SELECT s.score, s.seconds, s.accuracy, s.killed, s.total, s.created_at, u.name ' +
            'FROM scores s JOIN users u ON u.discord_id = s.user_id ' +
            'WHERE s.drill_id = ? AND s.user_id = ?')
    };

    function user(request) {
        const header = request.headers.authorization;
        if (typeof header !== 'string' || !header.startsWith('Bearer ')) return null;
        const token = header.slice(7).trim();
        if (token.length < 32 || token.length > 256) return null;
        const row = statements.session.get(tokenHash(token));
        if (!row) return null;
        if (new Date(row.expires_at).getTime() <= now().getTime()) return null;
        return { id: row.user_id, name: row.name, publicId: row.public_id,
            banned: Boolean(row.banned_at) };
    }

    function issue(userId, name) {
        const token = randomBytes(32).toString('hex');
        const createdAt = iso(now);
        const expires = new Date(now().getTime() + sessionDays * 86_400_000).toISOString();
        statements.addSession.run(tokenHash(token), userId, createdAt, expires);
        return { token, user: { id: userId, name }, expiresUtc: expires };
    }

    function admin(request) {
        return adminToken.length > 0 &&
            sameSecret(request.headers['x-workshop-admin'], adminToken);
    }

    function clientAddress(request) {
        const socket = request.socket.remoteAddress;
        const loopback = socket === '127.0.0.1' || socket === '::1' ||
            socket === '::ffff:127.0.0.1';
        if (loopback) {
            const real = request.headers['x-real-ip'];
            if (typeof real === 'string' && isIP(real)) return real;
            const forwarded = request.headers['x-forwarded-for'];
            if (typeof forwarded === 'string') {
                const first = forwarded.split(',')[0].trim();
                if (isIP(first)) return first;
            }
        }
        return socket ?? 'local';
    }

    function limited(request) {
        const key = clientAddress(request);
        const stamp = now().getTime();
        const window = addresses.get(key);
        if (!window || stamp - window.start >= rateWindowMs) {
            if (addresses.size > 4096) {
                for (const [address, entry] of addresses) {
                    if (stamp - entry.start >= rateWindowMs) addresses.delete(address);
                }
                if (addresses.size > 4096) addresses.clear();
            }
            addresses.set(key, { start: stamp, count: 1 });
            return false;
        }
        window.count += 1;
        return window.count > addressRate;
    }

    function countLikes(drillId) {
        return statements.likeCount.get(drillId).count;
    }

    function visible(code, includePending = false) {
        const row = statements.drillByCode.get(code);
        if (!row) return null;
        if (!includePending && row.status !== 'approved') return null;
        return row;
    }

    function validateDoc(doc) {
        if (!doc || typeof doc !== 'object' || Array.isArray(doc)) {
            throw new RequestError(400, 'Drill document must be an object');
        }
        if (doc.schemaVersion !== 2) {
            throw new RequestError(400, 'Drill document must use schemaVersion 2');
        }
        const encoded = JSON.stringify(doc);
        if (Buffer.byteLength(encoded) > docLimit) {
            throw new RequestError(413, 'Drill document is too large');
        }
        if (doc.environment?.map !== undefined && doc.environment.map !== null &&
            !allowedMaps.has(String(doc.environment.map))) {
            throw new RequestError(400, 'Unknown map in the drill document');
        }
        return { encoded, hash: createHash('sha256').update(encoded).digest('hex') };
    }

    async function api(request, response, url) {
        const segments = url.pathname.split('/').filter(Boolean);
        if (request.method === 'GET' && url.pathname === '/v1/health') {
            return reply(response, 200, {
                ok: true, service: 'aimval-workshop', formatVersion: 1,
                discordConfigured: Boolean(discord.clientId && discord.clientSecret)
            });
        }
        if (request.method === 'GET' && url.pathname === '/v1/auth/discord/url') {
            if (!discord.clientId || !discord.redirectUri) {
                throw new RequestError(503, 'Discord sign in is not configured');
            }
            const state = text(url.searchParams.get('state'), 16, 128);
            const challenge = text(url.searchParams.get('challenge'), 43, 128);
            if (!state || !challenge) throw new RequestError(400, 'Invalid sign in request');
            const parameters = new URLSearchParams({
                client_id: discord.clientId,
                redirect_uri: discord.redirectUri,
                response_type: 'code',
                scope: 'identify',
                state,
                code_challenge: challenge,
                code_challenge_method: 'S256'
            });
            return reply(response, 200, {
                url: `https://discord.com/oauth2/authorize?${parameters}`
            });
        }
        if (request.method === 'POST' && url.pathname === '/v1/auth/discord/exchange') {
            if (!exchange) throw new RequestError(503, 'Discord sign in is not configured');
            const body = await readJson(request);
            const code = text(body.code, 4, 512);
            const verifier = text(body.verifier, 43, 128);
            if (!code || !verifier) throw new RequestError(400, 'Invalid sign in code');
            const account = await exchange({ code, verifier, redirectUri: discord.redirectUri });
            if (!account || typeof account.id !== 'string' ||
                typeof account.name !== 'string' || !text(account.name, 1, 80)) {
                throw new RequestError(502, 'Discord sign in failed');
            }
            statements.addUser.run(account.id, randomBytes(8).toString('hex'),
                String(account.name).slice(0, 80), iso(now));
            const row = statements.user.get(account.id);
            if (row?.banned_at) throw new RequestError(403, 'This account is banned');
            return reply(response, 200, issue(account.id, row.name));
        }
        if (request.method === 'POST' && url.pathname === '/v1/auth/logout') {
            const header = request.headers.authorization;
            if (typeof header === 'string' && header.startsWith('Bearer ')) {
                statements.dropSession.run(tokenHash(header.slice(7).trim()));
            }
            return reply(response, 200, { ok: true });
        }
        if (request.method === 'GET' && url.pathname === '/v1/workshop') {
            const page = Math.max(1, Math.min(1000, Number(url.searchParams.get('page') ?? '1') || 1));
            const total = statements.approvedCount.get().count;
            const rows = statements.approvedPage.all(pageSize, (page - 1) * pageSize);
            return reply(response, 200, {
                page,
                pageSize,
                total,
                items: rows.map(row => publicItem(row, countLikes(row.id)))
            });
        }
        if (segments[0] === 'v1' && segments[1] === 'scenes' && segments.length === 3 &&
            request.method === 'GET') {
            const row = visible(segments[2]);
            if (!row) throw new RequestError(404, 'Drill not found');
            return reply(response, 200, {
                item: publicItem(row, countLikes(row.id)),
                scene: {
                    authorNickname: row.author,
                    authorUid: row.author_public,
                    blockCount: Array.isArray(JSON.parse(row.doc_json).blocks)
                        ? JSON.parse(row.doc_json).blocks.length : 0,
                    doc: JSON.parse(row.doc_json)
                }
            });
        }
        if (request.method === 'POST' && url.pathname === '/v1/workshop') {
            const account = user(request);
            if (!account) throw new RequestError(401, 'Sign in with Discord to publish');
            if (account.banned) throw new RequestError(403, 'This account is banned');
            const body = await readJson(request);
            const title = text(body.title, 1, 80);
            const description = text(body.description ?? '', 0, 500, { multiline: true });
            const mapId = body.mapId === null || body.mapId === undefined
                ? null : text(String(body.mapId), 1, 32);
            if (!title || description === null || (mapId !== null && !allowedMaps.has(mapId))) {
                throw new RequestError(400, 'Invalid drill details');
            }
            const { encoded, hash } = validateDoc(body.doc);
            const docMap = typeof body.doc.environment?.map === 'string'
                ? body.doc.environment.map : null;
            if (mapId !== docMap) {
                throw new RequestError(400, 'mapId must match the drill document map');
            }
            if (body.shareCode !== undefined) {
                throw new RequestError(400, 'Share codes are assigned by the server');
            }
            const day = new Date(now().getTime() - 86_400_000).toISOString();
            if (statements.recentUploads.get(account.id, day).count >= maxCodesPerDay) {
                throw new RequestError(429, 'Daily publish limit reached');
            }
            let code = '';
            // Draw a fresh server-side code until an unused one is found. A repeated random
            // value or a stale call cannot squat an existing or upstream code.
            for (let attempt = 0; attempt < 32 && !code; ++attempt) {
                const candidate = String(newShareCode());
                if (shareFormat.test(candidate) && !statements.codeTaken.get(candidate)) {
                    code = candidate;
                }
            }
            if (!code) throw new RequestError(503, 'Could not assign a share code');
            const stamp = iso(now);
            statements.insertDrill.run(code, account.id, title, description, mapId, encoded, hash,
                'pending', stamp, stamp);
            return reply(response, 201, { shareCode: code, status: 'pending' });
        }
        if (segments[0] === 'v1' && segments[1] === 'workshop' && segments.length === 4 &&
            segments[3] === 'like') {
            const row = visible(segments[2]);
            if (!row) throw new RequestError(404, 'Drill not found');
            if (request.method === 'GET') {
                const account = user(request);
                return reply(response, 200, {
                    likes: countLikes(row.id),
                    liked: account ? Boolean(statements.liked.get(row.id, account.id)) : false
                });
            }
            const account = user(request);
            if (!account) throw new RequestError(401, 'Sign in with Discord to like a drill');
            if (account.banned) throw new RequestError(403, 'This account is banned');
            if (request.method === 'PUT') {
                statements.addLike.run(account.id, row.id, iso(now));
            } else if (request.method === 'DELETE') {
                statements.dropLike.run(account.id, row.id);
            } else {
                throw new RequestError(405, 'Use PUT or DELETE');
            }
            return reply(response, 200, {
                likes: countLikes(row.id),
                liked: request.method === 'PUT'
            });
        }
        if (segments[0] === 'v1' && segments[1] === 'workshop' && segments.length === 4 &&
            segments[3] === 'scores') {
            const row = visible(segments[2]);
            if (!row) throw new RequestError(404, 'Drill not found');
            if (request.method === 'GET') {
                const account = user(request);
                const best = account ? statements.best.get(row.id, account.id) : undefined;
                return reply(response, 200, {
                    top: statements.top.all(row.id).map(leaderboardRow),
                    best: best ? leaderboardRow(best) : null
                });
            }
            if (request.method !== 'POST') throw new RequestError(405, 'Use GET or POST');
            const account = user(request);
            if (!account) throw new RequestError(401, 'Sign in with Discord to submit a score');
            if (account.banned) throw new RequestError(403, 'This account is banned');
            const body = await readJson(request);
            const score = body.score;
            const seconds = body.seconds;
            const accuracy = body.accuracy;
            const killed = body.killed;
            const total = body.total;
            if (!finite(score, 0, 1e9) || !finite(seconds, 0, 86_400) ||
                !finite(accuracy, 0, 1) || !Number.isInteger(killed) || killed < 0 ||
                killed > 1e6 || !Number.isInteger(total) || total < killed || total > 1e6) {
                throw new RequestError(400, 'Invalid score');
            }
            statements.scoreUpsert.run(row.id, account.id, score, seconds, accuracy, killed,
                total, iso(now));
            return reply(response, 200, {
                best: leaderboardRow(statements.best.get(row.id, account.id)),
                top: statements.top.all(row.id).map(leaderboardRow)
            });
        }
        if (request.method === 'GET' && segments[0] === 'v1' &&
            segments[1] === 'moderation' && segments[2] === 'pending' &&
            segments.length === 3) {
            if (!admin(request)) throw new RequestError(403, 'Moderator token required');
            const page = Math.max(1, Math.min(1000,
                Number(url.searchParams.get('page') ?? '1') || 1));
            const total = statements.pendingCount.get().count;
            const rows = statements.pendingPage.all(pageSize, (page - 1) * pageSize);
            return reply(response, 200, {
                page,
                pageSize,
                total,
                items: rows.map(moderationItem)
            });
        }
        if (segments[0] === 'v1' && segments[1] === 'moderation' &&
            segments[2] === 'users' && segments.length === 5) {
            if (!admin(request)) throw new RequestError(403, 'Moderator token required');
            if (request.method !== 'POST') throw new RequestError(405, 'Use POST');
            const action = segments[4];
            if (action !== 'ban' && action !== 'unban') {
                throw new RequestError(404, 'Not found');
            }
            const row = statements.userByPublic.get(segments[3]);
            if (!row) throw new RequestError(404, 'Account not found');
            const banned = action === 'ban';
            statements.setBan.run(banned ? iso(now) : null, row.public_id);
            return reply(response, 200, { publicId: row.public_id, banned });
        }
        if (request.method === 'POST' && segments[0] === 'v1' && segments[1] === 'moderation' &&
            segments.length === 3) {
            if (!admin(request)) throw new RequestError(403, 'Moderator token required');
            const body = await readJson(request);
            if (!statuses.has(body.status) || body.status === 'pending') {
                throw new RequestError(400, 'Invalid moderation status');
            }
            const note = text(body.note ?? '', 0, 200, { multiline: false });
            if (note === null) throw new RequestError(400, 'Invalid moderation note');
            const result = statements.moderate.run(body.status, 'moderator', note, iso(now),
                segments[2]);
            if (result.changes === 0) throw new RequestError(404, 'Drill not found');
            return reply(response, 200, { shareCode: segments[2], status: body.status });
        }
        throw new RequestError(404, 'Not found');
    }

    const server = createServer(async (request, response) => {
        try {
            if (limited(request)) throw new RequestError(429, 'Too many requests');
            await api(request, response, new URL(request.url, 'http://localhost'));
        } catch (problem) {
            const status = problem instanceof RequestError ? problem.status : 500;
            reply(response, status, {
                error: status === 500 ? 'Workshop error' : problem.message
            });
        }
    });

    return {
        server,
        database,
        listen(port, host = '127.0.0.1', callback) {
            if (host !== '127.0.0.1') throw new Error('The workshop binds loopback only');
            statements.cleanSessions.run(iso(now));
            return server.listen(port, host, callback);
        },
        close() {
            return new Promise(resolve => server.close(() => {
                database.close();
                resolve();
            }));
        }
    };
}
