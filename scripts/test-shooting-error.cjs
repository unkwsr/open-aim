const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const vm = require("node:vm");

const SCRIPT = fs.readFileSync(path.join(__dirname, "../app/shooting-error.js"), "utf8");

function createShootingErrorHarness(mode = "graph") {
  const domState = {
    hasRoot: false,
    sessionActive: false,
    loadingVisible: false,
    wkLoadVisible: false,
    resultOverlay: false,
  };
  let canvas = null;
  let paintCount = 0;
  let watcher = null;
  let intervalFn = null;

  const fakeCtx = {
    setTransform() {},
    clearRect() { paintCount++; },
    fillRect() {},
    strokeRect() {},
    fillText() {},
    font: "",
    textAlign: "",
    fillStyle: "",
    strokeStyle: "",
    lineWidth: 1,
  };

  const document = {
    body: {
      appendChild(el) { canvas = el; },
    },
    createElement(tag) {
      if (tag === "canvas") {
        return {
          tagName: "CANVAS",
          className: "",
          width: 0,
          height: 0,
          style: { display: "", width: "", height: "" },
          getContext() { return fakeCtx; },
        };
      }
      return { tagName: tag.toUpperCase(), style: {}, children: [], appendChild() {} };
    },
    querySelector(sel) {
      if (sel === ".al-aimlab-root") return domState.hasRoot ? {} : null;
      if (sel === ".al-trainer-shell.al-session-active") return domState.sessionActive ? {} : null;
      if (sel.includes(".aim-loading-compact") || sel.includes(".al-result-overlay")) {
        return (domState.loadingVisible || domState.wkLoadVisible || domState.resultOverlay) ? {} : null;
      }
      return null;
    },
  };

  const localStorage = {
    getItem(k) { return k === "es-shot-graph" ? mode : null; },
    setItem() {},
  };

  const window = {
    devicePixelRatio: 1,
    __aimWatchPage(fn) { watcher = fn; },
  };

  vm.runInNewContext(SCRIPT, {
    window,
    document,
    localStorage,
    Float32Array,
    setInterval(fn) { intervalFn = fn; return 1; },
    setTimeout(fn) { fn(); return 1; },
  }, { filename: "shooting-error.js" });

  const tick = () => { if (watcher) watcher(); else if (intervalFn) intervalFn(); };
  return { domState, getCanvas: () => canvas, getPaintCount: () => paintCount, tick, window };
}

test("Shooting error graph stays hidden during loading and pre-start map preview, appears only when session is active", () => {
  const h = createShootingErrorHarness("graph");

  // 1. Lobby: hidden (canvas not even created yet).
  assert.equal(h.getCanvas(), null);

  // 2. Loading into a scenario: .al-aimlab-root mounted, map preview shown, session NOT active yet.
  h.domState.hasRoot = true;
  h.domState.loadingVisible = true;
  h.domState.sessionActive = false;
  h.tick();
  assert.equal(h.getCanvas(), null, "must stay hidden while loading screen / map preview is up");

  // 3. Loading overlay gone, still at pre-start briefing before clicking start (.al-session-active still false).
  h.domState.loadingVisible = false;
  h.tick();
  assert.equal(h.getCanvas(), null, "must stay hidden until session is active");

  // 4. Everything loaded, map moves to left minimap, .al-session-active becomes true -> graph appears!
  h.domState.sessionActive = true;
  h.tick();
  assert.ok(h.getCanvas(), "canvas should be created once inside active round");
  assert.equal(h.getCanvas().style.display, "", "graph must be visible inside active round");
  const paintsBeforeShot = h.getPaintCount();
  h.window.__aimShot({ spreadDeg: 1.5, firingDeg: 0.4 });
  assert.ok(h.getPaintCount() > paintsBeforeShot, "shots during active round repaint graph");

  // 5. Round ends and results overlay appears -> graph hides cleanly.
  h.domState.resultOverlay = true;
  h.tick();
  assert.equal(h.getCanvas().style.display, "none", "graph must hide on results overlay");

  // 6. Next round loads again -> stays hidden during loading, then reappears fresh once active.
  h.domState.resultOverlay = false;
  h.domState.loadingVisible = true;
  h.tick();
  assert.equal(h.getCanvas().style.display, "none", "graph stays hidden during next round loading");

  h.domState.loadingVisible = false;
  h.tick();
  assert.equal(h.getCanvas().style.display, "", "graph reappears when next round is active");
});

test("Shooting error graph stays hidden when user setting is off even during active round", () => {
  const h = createShootingErrorHarness("off");
  h.domState.hasRoot = true;
  h.domState.sessionActive = true;
  h.tick();
  assert.equal(h.getCanvas(), null);
});
