// run-look-v1: the skins saved with a leaderboard run, and how Watch puts them on.
const test = require("node:test"), assert = require("node:assert"), fs = require("fs"), os = require("os"), path = require("path"), Module = require("module");
const look = require("../app/run-look.js");

test("the skins of a round come from its settings, and give the same settings back", () => {
  const mine = { "es-vandal-skin": "prelude-vandal", "es-prelude-chroma": "green", "es-ghost-skin": "smite-ghost", "es-skin-levels": '{"prime":2}', "es-player-model": "jett", "aim-agent": "jett" };
  const saved = look.of(mine);
  assert.deepEqual(saved, { skins: { vandal: "prelude-vandal-green", ghost: "smite-ghost" }, levels: { prime: 2 } });
  const worn = look.wear({ "es-vandal-skin": "prime-vandal", "es-phantom-skin": "recon-phantom" }, { ...saved.skins, sheriff: null }, saved.levels);
  assert.deepEqual(worn, { "es-vandal-skin": "prelude-vandal", "es-prelude-chroma": "green", "es-ghost-skin": "smite-ghost", "es-phantom-skin": "recon-phantom", "es-skin-levels": '{"prime":2}' });
});
test("the guns of a run, in the order they were held", () => {
  const run = { launch: { start: "vandal" }, events: [{ kind: "armor", id: "heavy" }, { kind: "equip", weapon: "melee" }, { kind: "buy", weapon: "operator" }, { kind: "equip", weapon: "vandal" }] };
  assert.deepEqual(look.used(run), { recorded: false, guns: ["vandal", "melee", "operator"].map((weapon) => ({ weapon, skin: null })) });
  assert.deepEqual(look.used({ ...run, events: [], look: { skins: { vandal: "prime-vandal" } } }), { recorded: true, guns: [{ weapon: "vandal", skin: "prime-vandal" }] });
});
test("a run from someone else cannot put anything but skin ids into the settings", () => {
  const bad = look.clean({ skins: { vandal: "../../x", "__proto__x": "a", ghost: "<img>", sheriff: 5, phantom: "ok" }, levels: { "<b>": 1, a: 99, b: 2 } });
  assert.deepEqual(bad, { skins: { phantom: "ok" }, levels: { b: 2 } });
  assert.equal(look.clean("x"), null);
  assert.deepEqual(look.wear({ a: "1" }, { vandal: "../x", "Bad Key": "ok" }), { a: "1" });
  assert.deepEqual(look.used({ look: 1, events: "x" }), { recorded: false, guns: [] });
});

// native-round.js with a stand-in engine on a local socket.
test("Watch keeps the player's skins through pause, and your next round has yours again", { skip: process.platform === "win32" && "uses a unix socket" }, async () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "run-look-")), net = require("net"), cp = require("child_process"), handlers = {}, sent = [];
  const load = Module._load, exists = fs.existsSync, platform = Object.getOwnPropertyDescriptor(process, "platform"), listen = net.Server.prototype.listen, spawn = cp.spawn;
  const wc = { send() {}, executeJavaScript() {}, focus() {} };
  const win = { isDestroyed: () => false, webContents: wc, getNativeWindowHandle: () => Buffer.alloc(8) };
  let sock;
  try {
    Module._load = function (id, ...rest) {
      if (id === "electron") return { app: { isPackaged: false } };
      if (id === "./custom-skins.js") return { current: () => ({ env: {} }) };
      return load.call(this, id, ...rest);
    };
    Object.defineProperty(process, "platform", { value: "win32" });
    net.Server.prototype.listen = function (_name, done) { return listen.call(this, path.join(dir, "pipe"), done); };
    cp.spawn = () => {
      sock = net.connect(path.join(dir, "pipe"), () => sock.write('{"type":"hello"}\n'));
      let buf = "";
      sock.on("data", (d) => { buf += d; for (let i; (i = buf.indexOf("\n")) >= 0; buf = buf.slice(i + 1)) sent.push(JSON.parse(buf.slice(0, i))); });
      return { on() {}, exitCode: 0, kill() {} };
    };
    const native = require("../app/native-round.js");
    fs.existsSync = (p) => p === native.EXE || exists(p);
    const ipcMain = { handle: (n, f) => { handlers[n] = f; }, on: (n, f) => { handlers[n] = f; } }, event = { sender: wc };
    const api = native.register({ app: { getPath: () => dir, on() {} }, ipcMain, getWindow: () => win, itemFor: () => null, appId: "t" });
    const code = "0123456789abcdef", doc = { meta: { name: "D" }, actors: [] }, mine = { "es-vandal-skin": "prime-vandal" };
    const until = async (n) => { for (let i = 0; i < 200 && sent.length < n; i++) await new Promise((r) => setTimeout(r, 10)); assert.equal(sent.length, n); return sent[n - 1]; };
    api.watch({ code, file: "f.json", agent: "jett", name: "Ana", label: "Ana · Reaver Vandal", skins: { vandal: "reaver-vandal" }, levels: {} });
    assert.deepEqual(await handlers["aim:native:load"](event, doc, { shareCode: code }, mine), { ok: true });
    let m = await until(1);
    assert.equal(m.storage["es-vandal-skin"], "reaver-vandal");
    assert.equal(m.watchName, "Ana · Reaver Vandal");
    handlers["aim:native:cmd"](event, "resume", mine);
    assert.equal((await until(2)).storage["es-vandal-skin"], "reaver-vandal");
    await handlers["aim:native:load"](event, doc, { shareCode: code }, mine);
    m = await until(3);
    assert.equal(m.watch, undefined);
    assert.equal(m.storage["es-vandal-skin"], "prime-vandal");
    sock.write(JSON.stringify({ type: "result", runFile: path.join(dir, `run-${code}-1.json`) }) + "\n");
    for (let i = 0; i < 200 && !api.lastRun(code); i++) await new Promise((r) => setTimeout(r, 10));
    assert.deepEqual(api.lastRun(code).look, { skins: { vandal: "prime-vandal" }, levels: {} });
    api.skinsChanged();
  } finally {
    Module._load = load; fs.existsSync = exists; net.Server.prototype.listen = listen; cp.spawn = spawn;
    Object.defineProperty(process, "platform", platform);
    sock?.destroy();
    fs.rmSync(dir, { recursive: true, force: true });
  }
});
