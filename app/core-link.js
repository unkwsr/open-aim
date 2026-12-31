// aim-core-v1 (22 Dec 2026): the page <-> aim-core connection that replaces Electron's IPC. A WebSocket on the game's
// own local server carries everything in order; POST /ipc/sync answers ipcRenderer.sendSync. Both need the token made
// at this launch (only the engine's own web view gets it) and the game's own origin, so no website or browser tab
// can reach the player's files through it.
const crypto = require("crypto");
const { EventEmitter } = require("events");
const { encode, decode } = require("./desktop-codec");

const PATH = "/ipc", SYNC_PATH = "/ipc/sync";
const MAX_MESSAGE = 256 * 1024 * 1024; // performance packets and run files are the big ones

class Socket extends EventEmitter {
  constructor(raw, head) {
    super();
    this.raw = raw; this.open = true;
    this.chunks = []; this.size = 0; this.parts = []; this.partsSize = 0;
    raw.setNoDelay(true);
    raw.setTimeout(0);
    raw.on("data", (d) => this.take(d));
    raw.on("error", () => this.drop());
    raw.on("close", () => this.drop());
    if (head && head.length) setImmediate(() => this.take(head));
  }
  drop() {
    if (!this.open) return;
    this.open = false;
    this.raw.destroy();
    this.emit("close");
  }
  take(data) {
    if (!this.open) return;
    this.chunks.push(data); this.size += data.length;
    try { while (this.open && this.frame()); } catch (err) { console.log(`IPC: ${err.message}`); this.drop(); }
  }
  // The first n bytes in one buffer. Joining only when needed keeps big messages linear.
  peek(n) {
    if (this.size < n) return null;
    if (this.chunks[0].length < n) this.chunks = [Buffer.concat(this.chunks)];
    return this.chunks[0];
  }
  frame() {
    let b = this.peek(2);
    if (!b) return false;
    const fin = b[0] & 0x80, op = b[0] & 0x0f;
    if (b[0] & 0x70 || !(b[1] & 0x80)) throw new Error("bad WebSocket frame");
    let length = b[1] & 0x7f, at = 2;
    if (length === 126) { if (!(b = this.peek(4))) return false; length = b.readUInt16BE(2); at = 4; }
    else if (length === 127) { if (!(b = this.peek(10))) return false; length = Number(b.readBigUInt64BE(2)); at = 10; }
    if (length + this.partsSize > MAX_MESSAGE) throw new Error("message too large");
    if (op >= 8 && (length > 125 || !fin)) throw new Error("bad control frame");
    if (!(b = this.peek(at + 4 + length))) return false;
    const mask = b.subarray(at, at + 4), body = Buffer.from(b.subarray(at + 4, at + 4 + length));
    for (let i = 0; i < length; i++) body[i] ^= mask[i & 3];
    this.chunks[0] = b.subarray(at + 4 + length); this.size -= at + 4 + length;
    if (op === 8) { this.write(8, body.subarray(0, 2)); this.drop(); }
    else if (op === 9) this.write(10, body);
    else if (op === 1 || op === 0) {
      if ((op === 0) !== (this.parts.length > 0)) throw new Error("bad fragment");
      this.parts.push(body); this.partsSize += length;
      if (fin) {
        const text = Buffer.concat(this.parts).toString("utf8");
        this.parts = []; this.partsSize = 0;
        this.emit("message", text);
      }
    } else if (op !== 10) throw new Error("unexpected frame type");
    return true;
  }
  write(op, body) {
    if (!this.open) return;
    const n = body.length;
    const head = Buffer.alloc(n < 126 ? 2 : n < 65536 ? 4 : 10);
    head[0] = 0x80 | op;
    if (n < 126) head[1] = n;
    else if (n < 65536) { head[1] = 126; head.writeUInt16BE(n, 2); }
    else { head[1] = 127; head.writeBigUInt64BE(BigInt(n), 2); }
    this.raw.write(Buffer.concat([head, body]));
  }
  send(message) { this.write(1, Buffer.from(JSON.stringify(message), "utf8")); }
}

// onSync(channel, args) -> value; events: "page" (socket) for every page that connects.
function createLink({ onSync }) {
  const link = new EventEmitter();
  const token = crypto.randomBytes(32).toString("hex");
  let port = 0;
  const tokenOk = (given) => {
    const a = Buffer.from(String(given || "")), b = Buffer.from(token);
    return a.length === b.length && crypto.timingSafeEqual(a, b);
  };
  const allowed = (req, given) => {
    const hosts = [`localhost:${port}`, `127.0.0.1:${port}`];
    return hosts.includes(String(req.headers.host || "").toLowerCase()) &&
      hosts.some((h) => req.headers.origin === `http://${h}`) && tokenOk(given);
  };

  // Everything that is not on this PC's own game server stays blocked (Electron: webRequest.onBeforeRequest in main.js).
  const policy = () => {
    const own = `'self' http://localhost:${port} http://127.0.0.1:${port} ws://localhost:${port} ws://127.0.0.1:${port}`;
    return `default-src ${own} data: blob: 'unsafe-inline' 'unsafe-eval'`;
  };

  function sync(req, res) {
    if (req.method !== "POST" || !allowed(req, req.headers["x-aim-token"])) { res.writeHead(403).end(); return; }
    const parts = [];
    let size = 0;
    req.on("data", (d) => { size += d.length; if (size > 1024 * 1024) req.destroy(); else parts.push(d); });
    req.on("end", () => {
      let answer;
      try {
        const { channel, args } = JSON.parse(Buffer.concat(parts).toString("utf8"));
        answer = { v: encode(onSync(String(channel), decode(args))) };
      } catch (err) { answer = { error: String(err && err.message || err) }; }
      res.writeHead(200, { "Content-Type": "application/json", "Cache-Control": "no-store" }).end(JSON.stringify(answer));
    });
  }

  link.token = token;
  link.setupPage = ""; // one-window-setup-v1: the first-start download page (game-files.js), shown before the game
  link.listener = (handle) => (req, res) => {
    port = req.socket.localPort;
    const path = String(req.url).split("?")[0];
    if (path === SYNC_PATH) return sync(req, res);
    res.setHeader("Content-Security-Policy", policy());
    if (path === link.SETUP_PATH && link.setupPage) {
      res.writeHead(200, { "Content-Type": "text/html; charset=utf-8", "Cache-Control": "no-store" }).end(link.setupPage);
      return;
    }
    return handle(req, res);
  };
  link.SETUP_PATH = "/__setup";
  link.origin = () => `http://localhost:${port}`;
  link.attach = (server) => {
    server.on("listening", () => { port = server.address().port; });
    server.on("upgrade", (req, raw, head) => {
      let url;
      try { url = new URL(req.url, "http://localhost"); } catch { raw.destroy(); return; }
      const key = req.headers["sec-websocket-key"];
      if (url.pathname !== PATH || !key || !allowed(req, url.searchParams.get("token"))) {
        raw.end("HTTP/1.1 403 Forbidden\r\nConnection: close\r\n\r\n");
        return;
      }
      const accept = crypto.createHash("sha1").update(key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").digest("base64");
      raw.write(`HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: ${accept}\r\n\r\n`);
      link.emit("page", new Socket(raw, head));
    });
  };
  return link;
}

module.exports = { createLink };
