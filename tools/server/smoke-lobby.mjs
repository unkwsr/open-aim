import assert from 'node:assert/strict';
import { execFile, spawn } from 'node:child_process';
import { randomBytes } from 'node:crypto';
import { once } from 'node:events';
import { copyFile, cp, mkdir, mkdtemp, readdir, rm, writeFile } from 'node:fs/promises';
import { basename, dirname, join, resolve } from 'node:path';
import { setTimeout as delay } from 'node:timers/promises';
import { promisify } from 'node:util';

const root = resolve(process.argv[2] ?? 'build/dev');
const temp = resolve('build/tmp');
const host = '127.0.0.1';
const secret = randomBytes(32).toString('hex');
const run = promisify(execFile);
const options = { windowsHide: true, timeout: 45_000 };
const executable = name => resolve(root, 'apps', name,
    `aimval_${name}${process.platform === 'win32' ? '.exe' : ''}`);

function start(file, args, cwd, env) {
    const child = spawn(file, args, { cwd, env, windowsHide: true });
    const closed = new Promise(resolve => child.once('close', (code, signal) => {
        resolve({ code, signal });
    }));
    let output = '';
    child.stdout.setEncoding('utf8').on('data', chunk => { output += chunk; });
    child.stderr.resume();
    child.stdin.on('error', () => {});
    const ready = pattern => Promise.race([
        (async () => {
            const signal = AbortSignal.timeout(5000);
            for (;;) {
                const match = pattern.exec(output);
                if (match) return Number(match[1]);
                await once(child.stdout, 'data', { signal });
            }
        })(),
        closed.then(({ code }) => { throw new Error(`${basename(file)} exited during startup (${code})`); })
    ]);
    child.on('error', () => {}); // Startup failures also close the process and settle ready().
    return {
        ready,
        output: () => output,
        async stop(graceful = false) {
            if (child.exitCode === null && child.signalCode === null) {
                if (graceful && child.stdin.writable) child.stdin.end('stop\n');
                else child.kill();
            }
            const force = setTimeout(() => child.kill('SIGKILL'), 3000);
            try {
                return await closed;
            } finally {
                clearTimeout(force);
            }
        }
    };
}

async function main() {
    await mkdir(temp, { recursive: true });
    const stage = resolve(await mkdtemp(join(temp, 'lobby-smoke-')));
    assert.equal(dirname(stage), temp);
    let server;
    let lobby;
    try {
        const serverSource = executable('server');
        const serverPath = join(stage, basename(serverSource));
        await copyFile(serverSource, serverPath);
        for (const file of await readdir(dirname(serverSource))) {
            if (file.toLowerCase().endsWith('.dll')) {
                await copyFile(join(dirname(serverSource), file), join(stage, file));
            }
        }
        // PvP rooms load the Duel loadout rules from the working folder.
        await cp('data/rulesets', join(stage, 'data/rulesets'), { recursive: true });
        await writeFile(join(stage, 'secret'), secret + '\r\n', { mode: 0o600 });
        await writeFile(join(stage, 'aimval-server.json'), JSON.stringify({
            adminOnGamePort: true, lobbySecretFile: 'secret'
        }));
        server = start(serverPath, ['--loopback', '--port', '0'], stage, {
            ...process.env, AIMVAL_LOBBY_SECRET: randomBytes(32).toString('hex')
        });
        const gamePort = await server.ready(/AimVal server ready on UDP port (\d+)\r?\n/);
        assert.equal(server.output().includes('room admin ready'), false);
        lobby = start(process.execPath, [resolve('services/lobby/main.mjs')], stage, {
            ...process.env, PORT: '0', AIMVAL_LOBBY_SECRET: secret,
            AIMVAL_GAME_ADDRESS: host, AIMVAL_GAME_PORT: String(gamePort),
            AIMVAL_ADMIN_HOST: host, AIMVAL_ADMIN_PORT: String(gamePort)
        });
        const lobbyPort = await lobby.ready(/AimVal lobby ready on HTTP port (\d+)\r?\n/);
        const request = async (route, body) => {
            const response = await fetch(`http://${host}:${lobbyPort}/aimval/lobby/${route}`, {
                method: body === undefined ? 'GET' : 'POST',
                body: body === undefined ? undefined : JSON.stringify(body),
                headers: { 'Content-Type': 'application/json' },
                signal: AbortSignal.timeout(route === 'rooms' ? 45_000 : 5000)
            });
            return { status: response.status, body: await response.json() };
        };
        const roomCount = async () => {
            const { stdout } = await run(serverPath, ['--query', `${host}:${gamePort}`], options);
            if (stdout.includes(secret)) throw new Error('Status disclosed the lobby secret');
            return JSON.parse(stdout).rooms;
        };
        assert.deepEqual(await request('health'), { status: 200, body: {
            ok: true, lobbyApiVersion: 2, gameUdpVersion: 'AV14', adminProtocolVersion: 'AV3'
        } });
        assert.equal(await roomCount(), 0);
        const created = await request('rooms', { map: 'ascent', mode: 'duel' });
        assert.equal(created.status, 201);
        const { code } = created.body;
        assert.match(code, /^[2-9A-HJ-NP-Z]{6}$/);
        assert.equal(await roomCount(), 1);

        const joined = await Promise.all([request('join', { code }), request('join', { code })]);
        for (const result of joined) {
            assert.equal(result.status, 200);
            assert.equal(result.body.address, host);
            assert.equal(result.body.port, gamePort);
            assert.ok(/^[0-9a-f]{112}$/.test(result.body.token));
        }
        assert.ok(joined[0].body.token !== joined[1].body.token);
        const settled = await Promise.allSettled(joined.map(({ body }, index) =>
            run(executable('netbot'), ['--join', body.address, String(body.port), String(index)], {
                ...options, env: { ...process.env, AIMVAL_ROOM_TOKEN: body.token }
            })));
        const bots = settled.map((result, index) => {
            if (result.status !== 'fulfilled') throw new Error(`Netbot ${index} failed`);
            const text = result.value.stdout;
            const id = /^Joined as (\d+)\r?$/m.exec(text)?.[1];
            const saw = /^Saw peer (\d+)\r?$/m.exec(text)?.[1];
            const snapshots = Number(/Received (\d+) snapshots/.exec(text)?.[1]);
            assert.ok(id && saw && snapshots >= 192);
            return { id, saw, snapshots };
        });
        assert.notEqual(bots[0].id, bots[1].id);
        assert.equal(bots[0].saw, bots[1].id);
        assert.equal(bots[1].saw, bots[0].id);
        assert.equal(await roomCount(), 1);

        const emptyStart = performance.now();
        let status = 200;
        while (status === 200 && performance.now() - emptyStart < 75_000) {
            await delay(3000);
            ({ status } = await request('join', { code }));
        }
        assert.equal(status, 404);
        assert.equal(await roomCount(), 0);
        const emptyWaitSeconds = Math.round((performance.now() - emptyStart) / 1000);
        const stopped = await server.stop(true);
        assert.equal(stopped.code, 0);
        console.log(JSON.stringify({
            gamePort, lobbyPort, adminOnGamePort: true, secretFromFile: true,
            roomCreated: true, bots, emptyWaitSeconds, closedCodeHttpStatus: status
        }, null, 2));
    } finally {
        try {
            await Promise.all([server?.stop(), lobby?.stop()]);
        } finally {
            await rm(stage, { recursive: true, force: true });
        }
    }
}

main().catch(error => {
    console.error(error.message);
    process.exitCode = 1;
});
