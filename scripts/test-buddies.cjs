// Ranked reward buddies (buddy-collection.js) against a pretend Leaderboards answer: who gets which buddy on which gun.
const test = require("node:test"), assert = require("node:assert"), fs = require("fs"), path = require("path"), vm = require("vm");
const file = (...p) => fs.readFileSync(path.join(__dirname, "..", ...p), "utf8");
const flush = () => new Promise((r) => setImmediate(r));

function open(saved = {}) {
  const store = new Map(Object.entries(saved)), asked = [], timers = [];
  const part = () => ({ innerHTML: "", textContent: "", dataset: {}, classList: { add() {}, remove() {}, toggle() {} }, getAttribute: () => "", setAttribute() {}, removeAttribute() {} });
  const parts = {}, host = { dataset: {}, isConnected: false, innerHTML: "", querySelector: (s) => (s === ".vcb-stage" ? null : (parts[s] ||= part())) };
  let signedIn;
  const window = {
    __aimCollectionPic: { set() {}, attrs: () => "" }, __aimCollectionArt: () => "",
    __aimDesktop: { workshop: { status: () => new Promise((done) => asked.push(done)), onAuth: (f) => { signedIn = f; } } },
  };
  const context = vm.createContext({ window, localStorage: { getItem: (k) => store.get(k) ?? null, setItem: (k, v) => store.set(k, String(v)) },
    fetch: async () => ({ ok: true, json: async () => [{ id: "radiant", name: "Radiant" }, { id: "immortal", name: "Immortal" }] }),
    setTimeout: (f) => timers.push(f), setInterval() {}, requestAnimationFrame() {}, dispatchEvent() {}, console: { warn() {} },
    CustomEvent: class {} });
  vm.runInContext(file("app", "buddy-collection.js"), context);
  const panel = window.__aimBuddyPanel;
  return { store, asked, host, parts, panel, start: () => timers[0](), signedIn: (m) => signedIn(m), show: () => panel.render(host) };
}
const me = (ids, extra) => ({ user: { buddies: ids.map((id) => ({ id, place: 1, season: 0 })), season: null }, ...extra });

test("a buddy arrives by itself and only an earned one is worn", async () => {
  for (const [ids, worn] of [[[], "none"], [["immortal"], "immortal"], [["immortal", "radiant"], "radiant"]]) {
    const g = open(); g.start(); g.asked[0](me(ids)); await flush();
    for (const gun of ["vandal", "classic", "frenzy"]) assert.equal(g.panel.buddyOf(gun), worn);
  }
  const g = open({ "es-gun-buddy-vandal": "radiant", "es-buddy-unlocks": '["immortal"]' });
  assert.equal(g.panel.buddyOf("vandal"), "immortal");
  g.panel.equip("ghost", "radiant");
  assert.equal(g.store.get("es-gun-buddy-ghost"), undefined);
});

test("'all guns' really is every gun the engine knows", () => {
  const g = open({ "es-buddy-unlocks": '["immortal","radiant"]' });
  g.panel.click({ dataset: { buddyAll: "none" } }, () => {});
  const engine = file("native", "apps", "client", "host_settings.cpp").match(/for \(const std::string_view weapon : \{([^}]*)\}\)/)[1].match(/\w+/g);
  assert.ok(engine.length > 15);
  for (const gun of engine) assert.equal(g.panel.buddyOf(gun), "none", gun);
});

test("opening Buddies while the service is still answering shows the answer when it comes", async () => {
  const g = open(); await flush(); g.start(); g.show();
  assert.match(g.parts[".vcb-info"].innerHTML, /Checking your/);
  g.asked[0](me(["immortal"])); await flush(); await flush();
  assert.doesNotMatch(g.parts[".vcb-info"].innerHTML, /Checking your/);
  assert.match(g.parts[".vcb-head"].innerHTML, /Immortal buddy/);
  assert.equal(g.asked.length, 1);
});

test("signing in asks again at once; offline keeps the earned list", async () => {
  const g = open(); g.start(); g.asked[0]({ user: null }); await flush();
  g.signedIn({ ok: true }); assert.equal(g.asked.length, 2);
  g.asked[1](me(["radiant"])); await flush();
  assert.equal(g.panel.buddyOf("vandal"), "radiant");
  g.signedIn({ ok: true }); g.asked[2](me([], { offline: true })); await flush(); // the user as saved at sign-in
  assert.equal(g.panel.buddyOf("vandal"), "radiant");
});
