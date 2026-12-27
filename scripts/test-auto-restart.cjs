const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const vm = require("node:vm");

const SCRIPT = fs.readFileSync(path.join(__dirname, "../app/auto-restart-setting.js"), "utf8");

function createHarness(initialStorage = {}) {
  const store = new Map(Object.entries(initialStorage));
  const dispatched = [];
  const workerNotified = [];
  const listeners = new Map();

  class FakeStorageEvent {
    constructor(type, init = {}) {
      this.type = type;
      this.key = init.key ?? null;
      this.newValue = init.newValue ?? null;
    }
  }
  class FakeCustomEvent {
    constructor(type, init = {}) {
      this.type = type;
      this.detail = init.detail;
    }
  }

  const localStorage = {
    getItem(k) { return store.has(k) ? store.get(k) : null; },
    setItem(k, v) { store.set(k, String(v)); },
    removeItem(k) { store.delete(k); },
  };

  const window = {
    localStorage,
    StorageEvent: FakeStorageEvent,
    CustomEvent: FakeCustomEvent,
    __aimWorkerStorageEvent(key) { workerNotified.push(key); },
    addEventListener(type, fn) {
      if (!listeners.has(type)) listeners.set(type, []);
      listeners.get(type).push(fn);
    },
    dispatchEvent(ev) {
      dispatched.push(ev);
      for (const fn of listeners.get(ev.type) || []) fn(ev);
      return true;
    },
  };

  const document = {
    querySelectorAll() { return []; },
    addEventListener() {},
  };

  const context = {
    window,
    document,
    localStorage,
    StorageEvent: FakeStorageEvent,
    CustomEvent: FakeCustomEvent,
    requestAnimationFrame(fn) { fn(); },
    setTimeout() {},
  };
  vm.runInNewContext(SCRIPT, context, { filename: "auto-restart-setting.js" });
  return { window, store, dispatched, workerNotified };
}

test("auto-restart-setting defaults to false, preserves sibling display settings, and notifies Vue + worker", () => {
  const initial = JSON.stringify({ autoRestartOnDeath: true, viewModelHand: "left", frameMode: "refresh" });
  const h = createHarness({ "al-display-settings-v1": initial });

  assert.equal(h.window.__aimAutoRestart.get(), false);

  assert.equal(h.window.__aimAutoRestart.toggle(), true);
  assert.equal(h.window.__aimAutoRestart.get(), true);

  const saved = JSON.parse(h.store.get("al-display-settings-v1"));
  assert.equal(saved.autoRestartOnWin, true);
  assert.equal(saved.autoRestartOnDeath, true);
  assert.equal(saved.viewModelHand, "left");
  assert.equal(saved.frameMode, "refresh");

  // Dispatches StorageEvent so Vue's displaySettings composable updates immediately.
  const storageEv = h.dispatched.find((e) => e.type === "storage");
  assert.ok(storageEv, "should dispatch storage event for Vue sync");
  assert.equal(storageEv.key, "al-display-settings-v1");
  assert.equal(JSON.parse(storageEv.newValue).autoRestartOnWin, true);

  // Notifies worker bridge and custom change listeners.
  assert.deepEqual(h.workerNotified, ["al-display-settings-v1"]);
  const changeEv = h.dispatched.find((e) => e.type === "aim-auto-restart-change");
  assert.ok(changeEv);
  assert.equal(changeEv.detail.enabled, true);

  // Toggling back off persists false.
  assert.equal(h.window.__aimAutoRestart.toggle(), false);
  assert.equal(JSON.parse(h.store.get("al-display-settings-v1")).autoRestartOnWin, false);
});

test("auto-restart-setting survives malformed JSON in localStorage", () => {
  const h = createHarness({ "al-display-settings-v1": "{not valid json" });
  assert.equal(h.window.__aimAutoRestart.get(), false);
  assert.equal(h.window.__aimAutoRestart.set(true), true);
  assert.deepEqual(JSON.parse(h.store.get("al-display-settings-v1")), { autoRestartOnWin: true });
});

test("Match Lobby, Community Workshop, and main.js wire pre-start auto-restart toggle cleanly", () => {
  const mainSrc = fs.readFileSync(path.join(__dirname, "../app/main.js"), "utf8");
  const lobbySrc = fs.readFileSync(path.join(__dirname, "../app/match-lobby.js"), "utf8");
  const cwSrc = fs.readFileSync(path.join(__dirname, "../app/community-workshop.js"), "utf8");

  assert.match(mainSrc, /AUTO_RESTART_SETTING_JS/);
  assert.ok(mainSrc.indexOf('["AUTO RESTART SETTING"') < mainSrc.indexOf('["MATCH LOBBY"'),
    "AUTO RESTART SETTING must run before MATCH LOBBY so window.__aimAutoRestart exists");

  assert.doesNotThrow(() => new vm.Script(lobbySrc, { filename: "match-lobby.js" }));
  assert.match(lobbySrc, /es-ml-autorestart/);
  assert.match(lobbySrc, /a === "autorestart"/);
  assert.match(lobbySrc, /aim-auto-restart-change/);

  assert.match(cwSrc, /syncWorkshopAutoRestart\(drawer\)/);
  assert.match(cwSrc, /es-pw-autorestart/);
});
