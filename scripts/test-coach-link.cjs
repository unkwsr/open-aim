const test = require("node:test"), assert = require("node:assert"), fs = require("node:fs"), os = require("node:os"), path = require("node:path");
const link = require("../app/coach-link.js"), pkg = require("../app/coach-package.js");
const crypto = require("node:crypto");
const temp = () => fs.mkdtempSync(path.join(os.tmpdir(), "coach-link-"));

// A made-up coach: main.cjs is never run, `coach` below stands in for it.
const DATA = pkg.pack([["main.cjs", Buffer.from("x")], ["node_modules/@duckdb/a/b.node", Buffer.alloc(3e5, 7)]]);
const until = async (f) => { for (let i = 0; i < 400; i++) { if (f()) return; await new Promise((r) => setTimeout(r, 5)); } assert.fail("not in time: " + f); };

function game({ built = true, local = true, env = {}, packaged = true, load, home = env.AIM_PROFILE ? path.join(env.AIM_PROFILE, "VaimCoach") : temp(), fetchImpl, data = DATA } = {}) {
  const dir = temp(), on = {}, events = {}, calls = [], made = [], seen = [];
  if (!env.AIM_PROFILE) env.VAIM_COACH_HOME = home;
  if (built) fs.writeFileSync(path.join(dir, "coach-package.json"), JSON.stringify({ format: 1, file: "openVaim-coach.bin", platform: "win32-x64", size: data.length, sha256: crypto.createHash("sha256").update(data).digest("hex") }));
  if (built && local) fs.writeFileSync(path.join(dir, "openVaim-coach.bin"), data);
  const page = { ok: true, picked: [], answer: { ok: true, message: "Connected to Claude." } };
  let running = false;
  const coach = { running: () => running, start: (connect) => { calls.push(connect ? "connect" : "start"); running = true; if (page.answer) setTimeout(() => made[0].onReady(connect ? page.answer : { ok: true, message: "" }), 5); return true; },
    off: async () => { calls.push("off"); running = false; }, stop: () => calls.push("stop"), importQueued: () => calls.push("import"), fromPage: (m) => calls.push(m) };
  const win = { isDestroyed: () => false, webContents: { send: (_n, s) => seen.push(s.phase), once: (_n, f) => f() } };
  const api = link.setup({ packageDir: dir, env, log() {}, trusted: () => page.ok, web: ["site", "base"], platform: "win32-x64", source: "https://example.test/", startMs: 1, getWindow: () => win, BrowserWindow: { fromWebContents: () => null },
    fetchImpl: fetchImpl || (() => assert.fail("no download expected")),
    ipcMain: { handle: (n, f) => { on[n] = f; }, on: (n, f) => { on[n] = f; } },
    app: { isPackaged: packaged, getPath: () => "C:\\Games\\openVaim.exe", getVersion: () => "1.7.0", on: (n, f) => { events[n] = f; } },
    dialog: { showOpenDialog: async () => ({ canceled: !page.picked.length, filePaths: page.picked }) },
    load: load || (() => ({ createEmbeddedCoach: (o) => (made.push(o), coach) })) });
  const turn = (v) => on["aim:coach:switch"]({}, v), settled = (phase) => until(() => api.state().phase === phase && !api.idle());
  return { api, on, events, calls, made, page, home, env, seen, win, turn, settled };
}

test("picked files and folders become a queue request", () => {
  const home = temp(), dir = temp();
  fs.mkdirSync(path.join(dir, "act", "deep"), { recursive: true });
  for (const f of ["a.vrf", "b.VRF", "notes.txt", "act/c.vrf", "act/deep/d.vrf"]) fs.writeFileSync(path.join(dir, f), "x");
  const files = link.vrfFiles([dir, path.join(dir, "a.vrf"), path.join(dir, "gone.vrf")]);
  assert.deepEqual(files.map((f) => path.basename(f)).sort(), ["a.vrf", "b.VRF", "c.vrf"]);
  const id = link.queueImport(home, files, 5);
  assert.deepEqual(JSON.parse(fs.readFileSync(path.join(home, "import-queue", id + ".json"), "utf8")), { v: 1, id, createdAt: 5, files });
});

test("off by default: nothing is downloaded, started or written", async () => {
  const g = game();
  g.api.startWith(g.win);
  assert.deepEqual([g.api.state().available, g.api.state().on, g.api.state().phase, g.api.state().downloaded], [true, false, "off", false]);
  await g.on["aim:coach:start"]({});
  assert.equal((await g.on["aim:coach:import"]({}, "files")).canceled, true); // the file window was closed again
  assert.deepEqual([g.api.state().on, g.api.state().replays, g.calls, fs.readdirSync(g.home)], [false, false, [], []]);
});

test("one switch: downloads, starts, connects, and is remembered", async () => {
  const urls = [], g = game({ local: false, fetchImpl: async (url) => { urls.push(url); return new Response(DATA); } }), file = path.join(temp(), "a.vrf");
  fs.writeFileSync(file, "x");
  g.on["aim:coach:send"]({}, "too early");
  assert.equal(g.turn(true).phase, "downloading");
  g.turn(true); // a second click
  await g.settled("on");
  assert.deepEqual(urls, ["https://example.test/v1.7.0/openVaim-coach.bin"]);
  assert.deepEqual([g.api.state().on, g.api.state().message, g.api.state().downloaded], [true, "Connected to Claude.", true]);
  assert.deepEqual([g.made[0].exe, g.made[0].isolated, g.made[0].mcp], ["C:\\Games\\openVaim.exe", false, true]);
  g.on["aim:coach:send"]({}, "hello");
  assert.equal((await g.on["aim:coach:import"]({}, "files")).canceled, true);
  g.page.picked = [file];
  assert.equal((await g.on["aim:coach:import"]({}, "files")).files, 1);
  assert.equal(fs.readdirSync(path.join(g.home, "import-queue")).length, 1);
  g.events["will-quit"]();
  assert.deepEqual(g.calls, ["connect", "hello", "import", "stop"]);

  const next = game({ home: g.home, local: false }); // the next start: no download, no connecting again
  next.api.startWith(next.win);
  await next.settled("on");
  assert.deepEqual(next.calls, ["start"]);
  next.turn(false);
  await next.settled("off");
  assert.deepEqual([next.calls, next.api.state().on, next.api.state().downloaded], [["start", "off"], false, true]);
  next.turn(true);
  await next.settled("on");
  assert.deepEqual(next.calls, ["start", "off", "connect"]);
});

test("the replays download works without the AI coach, and either one can be off", async () => {
  const saved = (g) => { const { on, replays } = JSON.parse(fs.readFileSync(path.join(g.home, "switch.json"), "utf8")); return [on, replays]; };
  const g = game(), replays = (v) => g.on["aim:coach:replays"]({}, v);
  assert.deepEqual([replays(true).phase, g.api.state().goal], ["downloading", "replays"]);
  await g.settled("on");
  assert.deepEqual([g.calls, saved(g), g.api.state().on], [["start"], [false, true], false]); // no assistant is connected
  g.turn(false); // the AI coach was off: nothing happens
  assert.deepEqual(g.calls, ["start"]);
  g.turn(true); await until(() => g.api.state().on && !g.api.idle());
  assert.deepEqual([g.calls, saved(g)], [["start", "off", "connect"], [true, true]]);
  g.turn(false); await until(() => g.calls.length === 5 && !g.api.idle());
  assert.deepEqual([g.calls.slice(3), saved(g)], [["off", "start"], [false, true]]); // the replays go on
  replays(false); await g.settled("off");
  assert.deepEqual([g.calls.slice(5), saved(g)], [["off"], [false, false]]);

  const next = game({ home: g.home }); next.turn(true); next.on["aim:coach:replays"]({}, true); // the second waits for the first
  await until(() => next.api.state().replays && !next.api.idle());
  assert.deepEqual([next.calls, saved(next)], [["connect"], [true, true]]);
  next.on["aim:coach:replays"]({}, false);
  assert.deepEqual([next.calls, saved(next)], [["connect"], [true, false]]); // the AI coach still needs it
});

test("importing replays gets the reader; a coach switched on before stays as it was", async () => {
  const g = game(), file = path.join(temp(), "a.vrf"); fs.writeFileSync(file, "x"); g.page.picked = [file];
  assert.equal((await g.on["aim:coach:import"]({}, "files")).files, 1);
  await g.settled("on");
  assert.deepEqual([g.calls, g.api.state().on, g.api.state().replays], [["start"], false, true]);
  const home = temp(); fs.writeFileSync(path.join(home, "switch.json"), JSON.stringify({ v: 1, on: true })); // written by the version before
  const old = game({ home }); old.api.startWith(old.win); await old.settled("on");
  assert.deepEqual([old.calls, old.api.state().on, old.api.state().replays], [["start"], true, false]);
});

test("a download that fails or is damaged leaves the switch off, with a reason", async () => {
  const gone = game({ local: false, fetchImpl: async () => new Response("", { status: 404 }) });
  gone.turn(true); await gone.settled("error");
  assert.match(gone.api.state().message, /isn't online yet/);
  assert.deepEqual([gone.api.state().on, gone.calls, fs.existsSync(path.join(gone.home, "switch.json"))], [false, [], false]);
  const info = { id: "a".repeat(16), size: DATA.length, sha256: "a".repeat(64) }, dir = temp();
  let tries = 0;
  await assert.rejects(pkg.install({ dir, info, url: "https://x", wait: 1, fetchImpl: async () => (tries++, new Response(DATA)) }), /damaged/);
  assert.deepEqual([tries, fs.readdirSync(dir)], [3, []]);
  const evil = pkg.pack([["../out.txt", Buffer.from("x")]]);
  await assert.rejects(pkg.unpack(evil, path.join(dir, "in")), /damaged/);
  assert.deepEqual(fs.readdirSync(dir), []);
});

test("switched off while it downloads", async () => {
  const g = game({ local: false, fetchImpl: (_url, { signal }) => new Promise((_r, no) => signal.addEventListener("abort", () => no(signal.reason))) });
  g.turn(true); g.turn(false);
  await g.settled("off");
  assert.deepEqual([g.api.state().on, g.calls], [false, []]);
});

test("switched off while it starts: it ends and stays off", async () => {
  const g = game(); g.page.answer = null;
  g.turn(true); await until(() => g.calls.length);
  g.turn(false); await g.settled("off");
  assert.deepEqual([g.api.state().on, g.calls], [false, ["connect", "off"]]);
  assert.equal(JSON.parse(fs.readFileSync(path.join(g.home, "switch.json"), "utf8")).on, false);
});

test("a new version replaces the old one", async () => {
  const g = game(); g.turn(true); await g.settled("on");
  const next = game({ home: g.home, data: pkg.pack([["main.cjs", Buffer.from("new")]]) });
  next.api.startWith(next.win); await next.settled("on");
  const dir = path.join(g.home, "app"), before = fs.readdirSync(dir);
  assert.equal(before.length, 2);
  const id = before.find((n) => fs.readFileSync(path.join(dir, n, "main.cjs"), "utf8") === "new");
  await pkg.tidy(dir, { id });
  assert.deepEqual(fs.readdirSync(dir), [id]);
});

test("other pages can't use it", async () => {
  const g = game();
  g.turn(true); await g.settled("on"); g.page.ok = false;
  for (const n of ["state", "switch", "start"]) assert.throws(() => g.on["aim:coach:" + n]({}, true), /Not allowed/);
  g.on["aim:coach:send"]({}, "x");
  assert.deepEqual(g.calls, ["connect"]);
});

test("a test profile keeps its own data, a portable copy is not given to Claude", async () => {
  const profile = temp(), t = game({ env: { AIM_PROFILE: profile } });
  t.turn(true); await t.settled("on");
  assert.equal(t.made[0].isolated, true);
  assert.deepEqual([t.env.VAIM_COACH_HOME, t.env.VAIM_DEMOS_DIR], [path.join(profile, "VaimCoach"), path.join(profile, "Demos")]);
  const p = game({ env: { PORTABLE_EXECUTABLE_FILE: "x" } });
  p.turn(true); await p.settled("on");
  assert.equal(p.made[0].mcp, false);
});

test("a game from source is a test, until it is somebody's own game", async () => {
  const profile = temp(), t = game({ packaged: false, env: { AIM_PROFILE: profile } });
  t.turn(true); await t.settled("on");
  assert.deepEqual([t.made[0].isolated, t.made[0].source, t.made[0].game], [true, true, ["site", "base"]]);
  fs.writeFileSync(path.join(profile, link.OWN_GAME), "{}");
  const home = temp(), own = game({ packaged: false, env: { AIM_PROFILE: profile, VAIM_COACH_HOME: home }, home });
  own.turn(true); await own.settled("on");
  assert.deepEqual([own.made[0].isolated, own.made[0].mcp, own.env.VAIM_COACH_HOME, own.env.VAIM_DEMOS_DIR], [false, true, home, undefined]);
});

test("a build without the coach, for another system, or one that can't load, still runs", async () => {
  const none = game({ built: false });
  none.turn(true);
  assert.deepEqual([none.api.state().available, none.api.state().phase], [false, "off"]);
  const g = game({ load: () => { throw new Error("broken"); } });
  g.turn(true); await g.settled("error");
  assert.equal(g.api.state().on, false);
  g.events["will-quit"]();
});
