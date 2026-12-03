import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { randomBytes } from 'node:crypto';
import { once } from 'node:events';
import { cp, mkdir, mkdtemp, readFile, rm, writeFile } from 'node:fs/promises';
import { dirname, join, resolve } from 'node:path';
import { createLobby } from '../../services/lobby/lobby.mjs';

const root = resolve(process.argv[2] ?? 'build/dev');
const clientOnly = process.argv.includes('--client-only');
const host = '127.0.0.1';
const secret = randomBytes(32).toString('hex');
const children = [];

function start(name, args, cwd, env) {
    const exe = resolve(root, 'apps', name,
        `${name === 'client' ? 'aimval' : 'aimval_' + name}${process.platform === 'win32' ? '.exe' : ''}`);
    const child = spawn(exe, args, { cwd, env: { ...process.env, ...env }, windowsHide: true });
    let output = '';
    let errors = '';
    child.stdout.setEncoding('utf8').on('data', chunk => { output += chunk; });
    child.stderr.setEncoding('utf8').on('data', chunk => { errors += chunk; });
    child.stdin.on('error', () => {});
    const closed = new Promise(resolveExit => {
        child.on('error', error => { errors += error.message; });
        child.once('close', code => resolveExit(code));
    });
    children.push({ child, closed });
    return { child, closed, output: () => output, errors: () => errors };
}

async function waitForPorts(server) {
    const signal = AbortSignal.timeout(5000);
    for (;;) {
        const game = /server ready on UDP port (\d+)/.exec(server.output());
        const admin = /room admin ready on UDP port (\d+)/.exec(server.output());
        if (game && admin) return { game: Number(game[1]), admin: Number(admin[1]) };
        await once(server.child.stdout, 'data', { signal });
    }
}

async function withDeadline(promise) {
    const deadline = AbortSignal.timeout(120_000);
    let abort;
    try {
        return await Promise.race([promise, new Promise((_, reject) => {
            abort = () => reject(new Error('Duel smoke timed out'));
            deadline.addEventListener('abort', abort, { once: true });
            if (deadline.aborted) abort();
        })]);
    } finally {
        deadline.removeEventListener('abort', abort);
    }
}

function results(bot) {
    return bot.output().trim().split(/\r?\n/).filter(Boolean).map(line => JSON.parse(line));
}

const temp = resolve('build/tmp');
await mkdir(temp, { recursive: true });
const cwd = resolve(await mkdtemp(join(temp, 'duel-smoke-')));
assert.equal(dirname(cwd), temp);
let lobby;
try {
    await cp('data/rulesets', join(cwd, 'data/rulesets'), { recursive: true });
    await mkdir(join(cwd, 'data/duels'));
    for (const file of ['ascent.draft.json', 'bot-ranks.json']) {
        await cp(join('data/duels', file), join(cwd, 'data/duels', file));
    }
    const ruleset = join(cwd, 'data/rulesets/duels.json');
    const rules = JSON.parse(await readFile(ruleset, 'utf8'));
    await writeFile(ruleset, JSON.stringify({ ...rules, targetScore: 2 }));

    const server = start('server', ['--loopback', '--port', '0', '--dev-duel-drafts',
        '--profile-room-ticks'], cwd, {
        AIMVAL_LOBBY_SECRET: secret, AIMVAL_ADMIN_BIND: host, AIMVAL_ADMIN_PORT: '0'
    });
    const { game, admin } = await Promise.race([waitForPorts(server), server.closed.then(code => {
        throw new Error(`Server exited during startup (${code}): ${server.errors()}`);
    })]);
    lobby = createLobby({ secret, address: host, gamePort: game, adminHost: host, adminPort: admin });
    lobby.listen(0);
    await once(lobby.server, 'listening');
    const base = `http://${host}:${lobby.server.address().port}/aimval/lobby`;
    async function create(bot, mode = 'duels', weapon) {
        const response = await fetch(`${base}/rooms`, {
            method: 'POST', signal: AbortSignal.timeout(120_000),
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({ map: 'ascent', mode, bot, weapon })
        });
        assert.equal(response.status, 201, await response.clone().text());
        return (await response.json()).code;
    }
    const launchBot = (code, rank, seed) => start('bot', [
        '--join', code, '--rank', rank, '--seed', String(seed)
    ], cwd, { AIMVAL_LOBBY_URL: base });
    const runMatch = async (bots, label) => {
        try {
            const exits = await withDeadline(Promise.all(bots.map(bot => bot.closed)));
            for (let i = 0; i < exits.length; ++i) {
                assert.equal(exits[i], 0, bots[i].errors());
            }
            const rounds = results(bots[0]);
            assert.ok(rounds.length >= 2, JSON.stringify(rounds));
            assert.ok(rounds.at(-1).score.includes(2), JSON.stringify(rounds));
            assert.ok(rounds.filter(round => round.winner).every(round =>
                round.damageHundredths[round.winner - 1] > 0));
            for (const bot of bots.slice(1)) assert.deepEqual(results(bot), rounds);
            for (const round of rounds) console.log(label, JSON.stringify(round));
        } catch (error) {
            for (const bot of bots) console.error(bot.output().trim(), bot.errors().trim());
            console.error(server.output().trim(), server.errors().trim());
            throw error;
        }
    };

    if (clientOnly) {
        assert.equal(process.platform, 'win32');
        for (const [mode, bot, weapon] of [['pvp'], ['duels', 'iron', 'ghost']]) {
            const code = await create(bot, mode, weapon);
            const reportPath = join(cwd, `${mode}.json`);
            const client = start('client', ['--join', code, '--smoke', '--monitor', '2',
                '--no-capture', '--reflex', 'off', '--fps-cap', '120', '--frames', '720',
                '--out', reportPath], cwd, { AIMVAL_LOBBY_URL: base });
            assert.equal(await withDeadline(client.closed), 0, client.errors());
            const report = JSON.parse(await readFile(reportPath, 'utf8'));
            assert.equal(report.online.code, code);
            assert.equal(report.online.mode, mode);
            assert.equal(report.online.weapon, weapon ?? 'vandal');
            assert.equal(report.marker_order_ok, true);
            assert.ok(report.online.snapshots >= 128, JSON.stringify(report.online));
            if (bot) assert.ok(report.online.round >= 1, JSON.stringify(report.online));
            console.log('Client', JSON.stringify(report.online));
        }
        const preview = JSON.parse(await readFile(join(cwd, 'data/duels/ascent.draft.json'), 'utf8'));
        preview.setups = preview.setups.slice(0, 1);
        const fixture = join(cwd, 'preview.json');
        await writeFile(fixture, JSON.stringify(preview));
        const reportPath = join(cwd, 'preview-report.json');
        const client = start('client', ['--duel-preview', fixture, '--smoke', '--monitor', '2',
            '--no-capture', '--reflex', 'off', '--fps-cap', '120', '--frames', '720',
            '--out', reportPath], cwd, {});
        assert.equal(await withDeadline(client.closed), 0, client.errors());
        const { online } = JSON.parse(await readFile(reportPath, 'utf8'));
        assert.equal(online.preview, true);
        assert.ok(online.round >= 1 && online.snapshots >= 128, JSON.stringify(online));
        console.log('Client', JSON.stringify(online));
    }

    if (!clientOnly) {
        const code = await create(undefined);
        await runMatch([launchBot(code, 'iron', 471), launchBot(code, 'radiant', 919)], 'PvP');
        const soloCode = await create('iron');
        await runMatch([launchBot(soloCode, 'radiant', 919)], 'Solo');
    }
    server.child.stdin.end('stop\n');
    assert.equal(await withDeadline(server.closed), 0, server.errors());
    if (!clientOnly) {
        const history = (await readFile(join(cwd, 'duel-history.jsonl'), 'utf8'))
            .trim().split(/\r?\n/).map(line => JSON.parse(line));
        assert.ok(new Set(history.map(entry => entry.room)).size >= 2);
        assert.ok(history.length >= 4 && history.every(entry =>
            entry.map === 'ascent' && typeof entry.setup === 'string'));
    }
    console.log(server.output().trim());
} finally {
    if (lobby) {
        lobby.server.closeAllConnections();
        await new Promise(resolveClose => lobby.server.close(resolveClose));
    }
    for (const { child } of children) {
        if (child.exitCode === null && child.signalCode === null) child.kill('SIGKILL');
    }
    await Promise.all(children.map(({ closed }) => closed));
    // Files are staged under build/tmp in a unique smoke directory.
    await rm(cwd, { recursive: true, force: true });
}
