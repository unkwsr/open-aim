// Stand-in for the Electron host until bridge step 4 exists. Drives aimval.exe in
// round-only mode (--host-pipe) and prints every message.
//   node tools/host-pipe-test.mjs            protocol check: load, ready, quit-round, inline drill, shutdown
//   node tools/host-pipe-test.mjs load <drill.json>   inline drill load check (Studio files work as-is)
//   node tools/host-pipe-test.mjs play [scenario.json]
//                                            plays one round: Escape pauses, the round resumes
//                                            by itself after 2 s (the host's pause menu), result is printed
import net from 'node:net';
import { spawn } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const native = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const original = path.resolve(native, '../original');
const exe = path.join(native, 'build/release/apps/client/aimval.exe');
const scenarios = path.join(original, 'scenarios');
const play = process.argv[2] === 'play';
const loadOnly = process.argv[2] === 'load';  // node tools/host-pipe-test.mjs load <drill.json>: inline load check
const file = (!loadOnly && process.argv[3]) || 'ascent-a-main-attack-pre-aim-easy.json';
const name = `aimval-host-test-${process.pid}`;

const steps = loadOnly
    ? [{ type: 'load', drill: JSON.parse(fs.readFileSync(process.argv[3], 'utf8')) }, { type: 'shutdown' }]
    : play
    ? [{ type: 'load', file }, { type: 'start' }]
    : [
        { type: 'load', file, rank: 'gold', storage: {
            'al-sensitivity-v1': '0.35',
            'al-display-settings-v1': JSON.stringify({ crouchToggle: true, adsSensitivity: 0.9, adsMode: 'hold', killBanners: false }),
            'al-keybinds-v1': JSON.stringify({ crouch: ['KeyC', null], fire: ['Mouse0', null], updraft: ['KeyQ', null] }),
            'aim-agent': 'jett',
            'es-vandal-skin': 'prime-vandal',
            'aim-anti-aliasing-v1': 'fxaa',
        } },
        { type: 'bogus' },
        { type: 'quit-round' },
        { type: 'load', drill: JSON.parse(fs.readFileSync(path.join(scenarios, 'abyss-a-main-pre-aim-easy.json'), 'utf8')) },
        { type: 'shutdown' },
    ];

const t0 = Date.now();
// Also kept in build/release/apps/client/host-pipe-test.log so a run can be read afterwards.
const logFile = path.join(path.dirname(exe), 'host-pipe-test.log');
fs.writeFileSync(logFile, `${new Date().toString()}  ${process.argv.slice(2).join(' ')}${String.fromCharCode(10)}`);
const log = (...a) => {
    const line = [((Date.now() - t0) / 1000).toFixed(2).padStart(7), ...a].join(' ');
    console.log(line);
    fs.appendFileSync(logFile, line + String.fromCharCode(10));
};
const B = String.fromCharCode(92);
const server = net.createServer((sock) => {
    let buf = '';
    const send = (m) => {
        log('->', m.type, m.file ?? (m.drill ? '(inline drill)' : ''));
        sock.write(JSON.stringify(m) + '\n');
    };
    const next = () => {
        const s = steps.shift();
        if (!s) return;
        send(s);
        if (s.type === 'quit-round') next();
    };
    sock.on('data', (d) => {
        buf += d;
        for (let i; (i = buf.indexOf('\n')) >= 0;) {
            const m = JSON.parse(buf.slice(0, i));
            buf = buf.slice(i + 1);
            if (m.type === 'result') {
                const { shootingErrors, killLog, ...rest } = m;
                log('<-', JSON.stringify(rest), `(${shootingErrors.length} shots, ${killLog.length} kills)`);
                log('   (round over: game closes now, that is expected)');
                send({ type: 'shutdown' });
                continue;
            }
            log('<-', JSON.stringify(m));
            if (m.type === 'paused') {
                log('   (game hidden: this is the Electron pause menu; resuming in 2 s)');
                setTimeout(() => send({ type: 'resume' }), 2000);
            }
            else if (m.type === 'hello' || m.type === 'ready' || (m.type === 'error' && !play)) next();
            else if (m.type === 'error') send({ type: 'shutdown' });
        }
    });
    sock.on('close', () => { log('pipe closed'); server.close(); });
});
server.listen(B + B + '.' + B + 'pipe' + B + name, () => {
    const env = {
        ...process.env,
        AIMVAL_PACK_ROOT: path.join(native, 'assets-local/content'),
        AIMVAL_UPSTREAM: original.replaceAll(B, '/'),
        AIMVAL_ASSETS: path.join(native, 'assets-local'),
    };
    log('starting aimval.exe (setup takes ~20 s)');
    spawn(exe, ['--host-pipe', name], { env }).on('exit', (code) => log('exe exit', code));
});
