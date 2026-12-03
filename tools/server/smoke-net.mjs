import assert from 'node:assert/strict';
import { execFile, spawn } from 'node:child_process';
import { randomBytes } from 'node:crypto';
import { once } from 'node:events';
import { resolve } from 'node:path';
import { promisify } from 'node:util';
import { createRoom, issueRoomToken } from './rooms.mjs';

const run = promisify(execFile);
const root = resolve(process.argv[2] ?? 'build/dev');
const exe = name => resolve(root, 'apps', name, `aimval_${name}${process.platform === 'win32' ? '.exe' : ''}`);
const secret = randomBytes(32).toString('hex');
const server = spawn(exe('server'), ['--loopback', '--port', '0', '--profile-room-ticks'], {
    windowsHide: true,
    env: {
        ...process.env,
        AIMVAL_LOBBY_SECRET: secret,
        AIMVAL_ADMIN_BIND: '127.0.0.1',
        AIMVAL_ADMIN_PORT: '0'
    }
});
const exited = once(server, 'close');
const host = '127.0.0.1';
const options = { timeout: 45_000, windowsHide: true };
let output = '';
let errors = '';
server.stdout.setEncoding('utf8').on('data', chunk => { output += chunk; });
server.stderr.setEncoding('utf8').on('data', chunk => { errors += chunk; });

async function waitForPorts() {
    const deadline = AbortSignal.timeout(5000);
    while (true) {
        const game = /AimVal server ready on UDP port (\d+)\r?\n/.exec(output);
        const admin = /AimVal room admin ready on UDP port (\d+)\r?\n/.exec(output);
        if (game && admin) return { game: Number(game[1]), admin: Number(admin[1]) };
        await once(server.stdout, 'data', { signal: deadline });
    }
}

try {
    const ports = await Promise.race([
        waitForPorts(),
        exited.then(([code]) => { throw new Error(`Server exited with code ${code}: ${errors}`); })
    ]);
    const target = `${host}:${ports.game}`;
    const before = await run(process.execPath, ['tools/server/status.mjs', target], options);
    assert.equal(JSON.parse(before.stdout).rooms, 0);
    const room = await createRoom({ host, port: ports.admin, secret, map: 'ascent', mode: 'duel' });
    await createRoom({ host, port: ports.admin, secret, map: 'ascent', mode: 'duel' });
    const after = await run(exe('server'), ['--query', target], options);
    assert.equal(JSON.parse(after.stdout).rooms, 2);
    assert.equal(JSON.parse(after.stdout).tickRate, 128);
    assert.equal(output.match(/^Loaded collision for ascent in /gm)?.length, 1, output);

    const bots = await Promise.allSettled([0, 1].map(script => run(exe('netbot'), [
        '--join', host, String(ports.game), String(script)
    ], {
        ...options,
        env: { ...process.env, AIMVAL_ROOM_TOKEN: issueRoomToken({ secret, room }) }
    })));
    const ids = new Set();
    for (let i = 0; i < bots.length; ++i) {
        if (bots[i].status === 'rejected') throw bots[i].reason;
        const { stdout } = bots[i].value;
        const id = /^Joined as (\d+)$/m.exec(stdout)?.[1];
        const count = Number(/Received (\d+) snapshots/.exec(stdout)?.[1]);
        assert.ok(id && count >= 192, stdout);
        const lines = stdout.split(/\r?\n/);
        const vector = prefix => {
            const values = lines.find(line => line.startsWith(prefix))
                ?.slice(prefix.length).split(' ').map(Number);
            assert.ok(values?.length === 3 && values.every(Number.isFinite), stdout);
            return values;
        };
        const spawn = vector('Spawned at ');
        const expected = vector('Expected final ');
        const actual = vector(`${id} `);
        const distance = (a, b) => Math.hypot(...a.map((coordinate, i) => coordinate - b[i]));
        assert.ok(distance(spawn, actual) > 0.5, stdout);
        assert.ok(distance(actual, expected) < 1e-6, stdout);
        ids.add(id);
        console.log(stdout.trim());
    }
    assert.equal(ids.size, 2);
    server.stdin.end('stop\n');
    const stopDeadline = setTimeout(() => server.kill(), 3000);
    try {
        const [code] = await exited;
        assert.equal(code, 0, errors);
    } finally {
        clearTimeout(stopDeadline);
    }
    console.log(output.trim());
    console.log('Loopback passed for status queries, shared Ascent collision and both routes.');
} finally {
    if (server.exitCode === null) server.kill();
    await exited;
}
