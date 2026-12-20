// discord-status-v1 (12 Dec 2026): Discord "Playing openVaim" status with Join/Download buttons.
// Talks to the Discord desktop app over its local pipe (\\?\pipe\discord-ipc-N) directly, no npm library.
// On/off is Settings > General > Discord status (discord-status-setting.js), saved in shell-settings.json.
// Discord not running = nothing happens; it retries every 30 s while the setting is on.
const net = require("net");

const CLIENT_ID = "1579873327684653249";
const ACTIVITY = {
  details: "Aim training",
  buttons: [
    { label: "Join OpenVaim", url: "https://discord.gg/epuUNRYgTF" },
    { label: "Download OpenVaim", url: "https://github.com/unkwsr/open-aim/releases" },
  ],
};
const RETRY_MS = 30000;

let enabled = false;
let socket = null;
let ready = false;
let retryTimer = null;
let started = Math.floor(Date.now() / 1000);
let nonce = 0;

function pipePath(n) {
  if (process.platform === "win32") return `\\\\?\\pipe\\discord-ipc-${n}`;
  const dir = process.env.XDG_RUNTIME_DIR || process.env.TMPDIR || process.env.TMP || process.env.TEMP || "/tmp";
  return `${dir.replace(/\/$/, "")}/discord-ipc-${n}`;
}

function send(op, data) {
  if (!socket) return;
  const body = Buffer.from(JSON.stringify(data));
  const head = Buffer.alloc(8);
  head.writeInt32LE(op, 0);
  head.writeInt32LE(body.length, 4);
  try { socket.write(Buffer.concat([head, body])); } catch {}
}

function setActivity(activity) {
  send(1, { cmd: "SET_ACTIVITY", args: { pid: process.pid, activity }, nonce: String(++nonce) });
}

function scheduleRetry() {
  clearTimeout(retryTimer);
  if (enabled) retryTimer = setTimeout(connect, RETRY_MS);
}

function drop() {
  ready = false;
  if (socket) { try { socket.destroy(); } catch {} socket = null; }
}

// Tries pipes 0..9 (Discord, PTB and Canary each take the next free one).
function connect(n = 0) {
  clearTimeout(retryTimer);
  if (!enabled || socket) return;
  if (n > 9) { scheduleRetry(); return; }
  const s = net.createConnection(pipePath(n));
  let opened = false;
  let buffer = Buffer.alloc(0);
  s.once("connect", () => {
    opened = true;
    socket = s;
    send(0, { v: 1, client_id: CLIENT_ID });
  });
  s.on("data", (chunk) => {
    buffer = Buffer.concat([buffer, chunk]);
    while (buffer.length >= 8) {
      const op = buffer.readInt32LE(0), len = buffer.readInt32LE(4);
      if (buffer.length < 8 + len) break;
      let msg = null;
      try { msg = JSON.parse(buffer.subarray(8, 8 + len).toString()); } catch {}
      buffer = buffer.subarray(8 + len);
      if (op === 1 && msg?.evt === "READY") {
        ready = true;
        if (enabled) setActivity({ ...ACTIVITY, timestamps: { start: started } });
      } else if (op === 1 && msg?.evt === "ERROR") {
        console.log(`DISCORD STATUS: ${msg.data?.message || "error"}`);
      } else if (op === 2) { // Discord closed the connection (e.g. bad app id)
        console.log(`DISCORD STATUS: closed ${msg?.message || ""}`);
      } else if (op === 3) {
        send(4, msg); // ping -> pong
      }
    }
  });
  s.on("error", () => {
    if (!opened) { s.destroy(); connect(n + 1); }
  });
  s.on("close", () => {
    if (!opened) return;
    if (socket === s) drop();
    scheduleRetry();
  });
}

function setEnabled(on) {
  on = on === true;
  if (on === enabled) return;
  enabled = on;
  if (on) {
    started = Math.floor(Date.now() / 1000);
    connect();
  } else {
    clearTimeout(retryTimer);
    if (ready) setActivity(null);
    const s = socket;
    // Let the clear reach Discord before closing.
    setTimeout(() => { if (!enabled && socket === s) drop(); }, 300);
  }
}

module.exports = { setEnabled };
