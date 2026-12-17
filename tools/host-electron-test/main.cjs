// Tiny Electron host for bridge step 3: a real owner window for aimval-engine.exe in round-only mode.
// Checks one taskbar button, focus hand-over, Escape -> pause menu here -> Resume, and the result.
// Start: "Start Electron Host Test.cmd" in this folder. Log: host-electron-test.log beside aimval-engine.exe.
const { app, BrowserWindow, ipcMain } = require('electron');
const net = require('node:net');
const path = require('node:path');
const fs = require('node:fs');
const { spawn } = require('node:child_process');

const native = path.resolve(__dirname, '../..');
const original = path.resolve(native, '../original');
const exe = path.join(native, 'build/release/apps/client/aimval-engine.exe');
const APP_ID = 'local.aimtrainer.offline'; // openVaim's appId (original/app/package.json)
const logFile = path.join(path.dirname(exe), 'host-electron-test.log');
fs.writeFileSync(logFile, `${new Date().toString()}${String.fromCharCode(10)}`);
const t0 = Date.now();
const log = (line) => {
    const text = `${((Date.now() - t0) / 1000).toFixed(2).padStart(7)} ${line}`;
    console.log(text);
    fs.appendFileSync(logFile, text + String.fromCharCode(10));
};

app.setAppUserModelId(APP_ID);
let win, sock, child;
const B = String.fromCharCode(92);
const pipeName = `openvaim-round-${process.pid}`;

function send(message) {
    if (!sock) return;
    log(`-> ${message.type}${message.file ? ' ' + message.file : ''}`);
    sock.write(JSON.stringify(message) + String.fromCharCode(10));
}

function startEngine() {
    const server = net.createServer((s) => {
        sock = s;
        let buf = '';
        s.on('data', (d) => {
            buf += d;
            for (let i; (i = buf.indexOf(String.fromCharCode(10))) >= 0;) {
                const m = JSON.parse(buf.slice(0, i));
                buf = buf.slice(i + 1);
                const { shootingErrors, killLog, ...short } = m;
                log(`<- ${JSON.stringify(short)}`);
                if (m.type === 'ready') send({ type: 'start' });
                if (m.type === 'paused' || m.type === 'result') win.show(), win.focus();
                win.webContents.send('engine', m);
            }
        });
        s.on('close', () => { log('pipe closed'); sock = null; win.webContents.send('engine', { type: 'closed' }); });
    });
    server.listen(B + B + '.' + B + 'pipe' + B + pipeName, () => {
        const hwnd = win.getNativeWindowHandle().readBigUInt64LE(0).toString();
        const args = ['--host-pipe', pipeName, '--owner-hwnd', hwnd, '--app-id', APP_ID];
        log(`spawn aimval-engine.exe ${args.join(' ')}`);
        child = spawn(exe, args, {
            env: {
                ...process.env,
                AIMVAL_PACK_ROOT: path.join(native, 'assets-local/content'),
                AIMVAL_UPSTREAM: original.replaceAll(B, '/'),
                AIMVAL_ASSETS: path.join(native, 'assets-local'),
            },
        });
        child.on('exit', (code) => log(`aimval-engine.exe exit ${code}`));
    });
}

ipcMain.on('cmd', (_e, message) => send(message));

app.whenReady().then(() => {
    win = new BrowserWindow({
        width: 1100, height: 700, title: 'openVaim (host test)', backgroundColor: '#11151b',
        icon: path.join(original, 'app/build/icon.ico'),
        webPreferences: { nodeIntegration: true, contextIsolation: false },
    });
    win.loadFile(path.join(__dirname, 'index.html'));
    win.webContents.once('did-finish-load', startEngine);
});
app.on('window-all-closed', () => {
    send({ type: 'shutdown' });
    setTimeout(() => app.quit(), 300);
});
