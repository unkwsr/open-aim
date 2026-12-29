// native-engine-v1 (8 Dec 2026): the native engine (aimval-engine.exe, round-only mode) as the game's own 3D engine.
// The game creates its engine in OkAdunfX.js Jy() (Worker mode: threaded-game-bridge.mjs). With Video > 3D engine =
// Native, that call lands here instead and gets an object with the same methods. So the game's own loading screen
// (prepareScenario -> report), pause menu (onPhaseChange "paused"), results screen, History and leaderboards
// (onRoundComplete) all run unchanged; only the 3D round itself is played by the native window.
// If the native engine cannot load a round, this object switches to the web engine for good (webFactory).
// Main-process side: app/native-round.js. Protocol: native/apps/client/frame_loop.cpp host mode.

// True in the desktop app's page (not in the Worker thread) when Video > 3D engine is Native.
export function nativeEngineWanted() {
  try {
    return typeof window !== "undefined" && !globalThis.__aimWorkerThread && !!window.__aimDesktop?.native
      && localStorage.getItem("aim-3d-engine-v1") === "native";
  } catch { return false; }
}

// pause-freeze-v1: Chromium answers decode() only when it draws the page. Behind another window (a screenshot
// tool, Alt+Tab) that can take forever, and the pause menu waits for it: the round stayed paused with a page that
// took no clicks. The picture gets a short head start, never a veto.
export function pictureReady(image, ms = 400) {
  return new Promise((resolve) => {
    const timer = setTimeout(resolve, ms);
    const done = () => { clearTimeout(timer); resolve(); };
    try { image.decode().then(done, done); } catch { done(); }
  });
}

const storageSnapshot = () => {
  const values = {};
  try { for (let i = 0; i < localStorage.length; i += 1) { const k = localStorage.key(i); if (k) values[k] = localStorage.getItem(k); } } catch {}
  return values;
};
const plainDoc = (doc) => JSON.parse(JSON.stringify(doc));
// round-seed-v1: every start and restart is a new round with a new seed, like the web (OkAdunfX Vr: meta.seed = Xa()),
// so a drill with several player starts (and random spots or timings) does not repeat the same round each restart.
const roundDoc = (doc) => { const d = plainDoc(doc); d.meta = { ...(d.meta || {}), seed: Math.floor(Math.random() * 2147483647) }; return d; };

// pr52-auto-restart-v1: Settings > General > Training "Auto-restart on bot death" (default on).
function autoRestartOnWin() {
  try { return JSON.parse(localStorage.getItem("al-display-settings-v1") || "{}").autoRestartOnWin === true; }
  catch { return false; }
}
function autoRestartOnDeath() {
  try { return JSON.parse(localStorage.getItem("al-display-settings-v1") || "{}").autoRestartOnDeath !== false; }
  catch { return true; }
}

// player-death-cam-v2: marks a results screen that follows a native death camera.
function setNativeDeath(on) {
  const root = globalThis.document?.documentElement;
  if (!root) return;
  if (on) root.dataset.aimNativeDeath = "1"; else delete root.dataset.aimNativeDeath;
}

// The web sim's result object (OkAdunfX up() / Dc() read these). round-record-v1: path/jerk/frames, lives,
// kill feed, layout and replay come from native/engine/sim/src/drill_record.hpp.
function webResult(m) {
  const killLog = (m.killLog || []).map((k) => ({
    id: k.id, missesBefore: k.missesBefore ?? 0, ...(k.reactionTicks !== undefined ? { reactionTicks: k.reactionTicks } : {}),
  }));
  return {
    hits: m.hits || 0, shots: m.shots || 0, duration: m.time || 0, configuredDuration: m.configuredDuration || m.time || 0,
    path: m.path || 0, jerk: m.jerk || 0, frames: m.frames || 0, covered: m.covered || 0, coveredHead: m.coveredHead || 0,
    trackingZones: m.trackingZones === true, trackMs: m.trackMs === true, trackPct: m.trackPct === true,
    killLog, expired: m.expired || 0, expiredPenalty: 0,
    humanoidHits: m.humanoidHits || 0, headshots: m.headshots || 0,
    enemyShotsFaced: m.enemyShotsFaced || 0, enemyShotsHit: m.enemyShotsHit || 0, damageTaken: m.damageTaken || 0,
    flashesFaced: m.flashesFaced || 0, flashesBlinded: m.flashesBlinded || 0, flashBlindSeconds: m.flashBlindSeconds || 0,
    native: true,
  };
}
// aim-telemetry-v1 (21 Dec 2026): one window "aim-telemetry" CustomEvent per finished round of the player's,
// for an external coach. ms and degrees, null when not measured; ticks are 128 Hz. Per-target fields come
// from native/engine/sim/src/drill_record.hpp (lives):
//   spawnAngleDeg  crosshair to head center when the target was first seen
//   reactionMs     seen -> first of 2 ticks turning toward the head at >= 30 deg/s (crosshair off the head)
//   firstHitMs     seen -> first hit, killMs seen -> kill
//   stop/stopErrDeg  flick end vs the head along the flick: over/under/on, |stopAlongDeg| = degrees past or
//                  short of the head center where the flick slowed to 20% of its peak speed
//   missErrDeg     median crosshair to head center angle of misses attributed to it (nearest seen within 10 deg)
//   onTarget       tracking drills: ticks held on it with fire down / ticks it was alive and visible
// Round: movingShotRatio = shots with movement error > 0.01 deg (app/shooting-error.js STILL_ERROR_DEG);
// trackingOnTarget = covered / frames (fire-held ticks on any bot, as the web "coverage"), trackingHead =
// coveredHead / frames when the drill scores head zones.
// aim-detail-v2 (21 Dec 2026), thresholds in drill_record.hpp; screen x right, y up; deg/ms 1 decimal:
//   flickDirDeg    direction of the first flick (reaction until speed <= 20% of peak), 0 right, 90 up
//   peakSpeedDps   peak 3-tick view speed in that flick; distanceM eye to head when seen
//   movingWhenSeen head moving > 0.5 m/s when seen
//   onTargetMs     seen -> crosshair first on the head sphere or (humanoids) the feet-to-head body box
//   settleMs       seen -> first of 4 ticks on target with crosshair speed relative to it < 20 deg/s
//   corrections    reversals along / across the flick (> 15 deg/s, within 10 deg) after it stopped
//   missYawDeg/missPitchDeg  mean signed miss offset, + right of / above the head center
//   headHits; rushedShots = attributed shots fired at > 60 deg/s view speed
// Round: trackingLagMs median (+ trails, - leads) offset along the target's motion / its angular speed
// over fire-held ticks, null when it moved < 5 deg/s on most; trackingReacquireMs median time from a
// target direction change back onto it; accuracyHalves hits/shots in each half of the round.
const TICK_MS = 1000 / 128;
const num = (v) => (typeof v === "number" && Number.isFinite(v) ? v : null);
const int = (v) => (Number.isInteger(v) && v >= 0 ? v : 0);
const ratio = (a, b) => (num(a) !== null && num(b) !== null && b > 0 ? Math.min(1, Math.max(0, a / b)) : null);
const sinceSeen = (seen, tick) => (num(seen) !== null && num(tick) !== null && tick >= seen ? (tick - seen) * TICK_MS : null);
const r1 = (v) => (num(v) !== null ? Math.round(v * 10) / 10 : null);
const r2 = (v) => (num(v) !== null ? Math.round(v * 100) / 100 : null);
const bool = (v) => (typeof v === "boolean" ? v : null);
const count = (v) => (Number.isInteger(v) && v >= 0 ? v : null);
export function aimTelemetry(m, doc, now = Date.now()) {
  let shareCode = null;
  try { shareCode = globalThis.__aimSceneBrief?.()?.shareCode ?? null; } catch {}
  if (typeof shareCode !== "string" || !/^[0-9a-f]{16}$/.test(shareCode)) shareCode = null;
  const tracking = doc?.rules?.scoring === "tracking";
  const errors = Array.isArray(m.shootingErrors) ? m.shootingErrors : [];
  const targets = (Array.isArray(m.lives) ? m.lives : []).slice(0, 300).map((l) => {
    const a = l.approach && typeof l.approach === "object" ? l.approach : null;
    const stop = a && ["over", "under", "on"].includes(a.stop) ? a.stop : null;
    return {
      spawnAngleDeg: num(l.spawnAngleDeg),
      reactionMs: sinceSeen(l.seenTick, l.reactionTick),
      firstHitMs: sinceSeen(l.seenTick, l.firstHitTick),
      killMs: sinceSeen(l.seenTick, l.killTick),
      stop,
      stopErrDeg: a && num(a.stopAlongDeg) !== null ? Math.abs(a.stopAlongDeg) : null,
      straightness: a && num(a.straightness) !== null ? Math.min(1, Math.max(0, a.straightness)) : null,
      shots: int(l.shots), hits: int(l.hits),
      missErrDeg: num(l.missErrDeg),
      onTarget: ratio(l.onTargetTicks, l.aliveTicks),
      flickDirDeg: num(l.flickDirDeg) !== null ? r1(((l.flickDirDeg % 360) + 360) % 360) : null,
      distanceM: r1(l.distanceM),
      movingWhenSeen: bool(l.movingWhenSeen),
      peakSpeedDps: r1(l.peakSpeedDps),
      onTargetMs: r1(sinceSeen(l.seenTick, l.onTargetTick)),
      settleMs: r1(sinceSeen(l.seenTick, l.settleTick)),
      corrections: count(l.corrections),
      missYawDeg: r1(l.missYawDeg),
      missPitchDeg: r1(l.missPitchDeg),
      headHits: count(l.headHits),
      rushedShots: count(l.rushedShots),
    };
  });
  return {
    v: 1, shareCode, at: now,
    durationMs: num(m.time) !== null ? m.time * 1000 : null,
    shots: int(m.shots), hits: int(m.hits), headshots: int(m.headshots),
    kills: Number.isInteger(m.kills) && m.kills >= 0 ? m.kills : null,
    movingShotRatio: errors.length ? errors.filter((e) => num(e?.movement) !== null && e.movement > 0.01).length / errors.length : null,
    trackingOnTarget: tracking ? ratio(m.covered, m.frames) : null,
    trackingHead: tracking && m.trackingZones === true ? ratio(m.coveredHead, m.frames) : null,
    trackingLagMs: tracking ? r1(m.trackingLagMs) : null,
    trackingReacquireMs: tracking ? r1(m.trackingReacquireMs) : null,
    accuracyHalves: Array.isArray(m.accuracyHalves) && m.accuracyHalves.length === 2
      ? m.accuracyHalves.map((v) => (num(v) !== null ? r2(Math.min(1, Math.max(0, v))) : null))
      : [null, null],
    targets,
  };
}
function sendAimTelemetry(m, doc) {
  try {
    if (m.watch || typeof window === "undefined") return;
    window.dispatchEvent(new CustomEvent("aim-telemetry", { detail: aimTelemetry(m, doc) }));
  } catch (err) { try { console.warn("[native] aim-telemetry failed:", err?.message); } catch {} }
}
// OkAdunfX.js Fv(): kill feed entries name the bot's template, scene id, name and look.
function botRef(doc, template) {
  const actor = (doc?.actors || []).find((a) => a.id === template);
  const look = actor?.body?.look;
  return { actor: template ?? null, scene: doc?.meta?.id ?? null, name: actor?.name ?? "", ...(look ? { look } : {}) };
}
function webOutcome(m, doc) {
  return {
    endReason: m.playerDied ? "died" : m.endReason || "time",
    targetsKilled: m.kills || 0,
    targetsTotal: Number.isFinite(m.targetsTotal) ? m.targetsTotal : null,
    healthLeft: Number.isFinite(m.healthLeft) ? m.healthLeft : 0,
    kills: (m.killFeed || []).map((k) => ({ at: k.tick / 128, ...botRef(doc, k.template), headshot: !!k.headshot })),
    killedBy: m.killer ? botRef(doc, m.killer.template) : null,
    threat: false,
  };
}
// OkAdunfX.js Dv().layout(): end-of-round positions for the results "Bots" card.
function webLayout(m) {
  if (!m.layout) return undefined;
  return { ...m.layout, downs: (m.killFeed || []).map((k) => ({ x: k.x, z: k.z })) };
}
// local/round-timeline.mjs finish() shape, typed arrays as the web sends them.
function webReplay(r) {
  if (!r || r.version !== 1) return null;
  return { ...r, sampleTick: Uint32Array.from(r.sampleTick), player: Float32Array.from(r.player),
    enemyStart: Uint32Array.from(r.enemyStart), enemies: Float32Array.from(r.enemies),
    kills: Float32Array.from(r.kills), shots: Uint32Array.from(r.shots) };
}

// web-target-workshop-v1 (8 Dec, user decision): Target Workshop target tasks (workshop type "ball")
// stay on the web engine, with the page's own start countdown.
// loading-spawn-v1: last spawn view per drill (data URLs, newest 8), kept for the app session.
const spawnViews = new Map();
const spawnKey = (d) => { try { return String(d?.meta?.id ?? "") + "|" + String(d?.environment?.map ?? ""); } catch { return ""; } };
function rememberSpawn(d, url) {
  const key = spawnKey(d);
  if (!key || key === "|") return;
  spawnViews.delete(key);
  spawnViews.set(key, url);
  while (spawnViews.size > 8) spawnViews.delete(spawnViews.keys().next().value);
}

const NATIVE_SPAWNERS = new Set(["fixed", "area"]);
const webOnlySpawners = (d) => { try { return Array.isArray(d?.spawners) && d.spawners.some(sp => sp && !NATIVE_SPAWNERS.has(sp.kind ?? "fixed")); } catch { return false; } };
const targetTask = () => { try { return globalThis.__aimSceneBrief?.()?.workshop?.type === "ball"; } catch { return false; } };

export function createNativeGame(host, settings, callbacks, options, webFactory) {
  const api = window.__aimDesktop?.native;
  if (!api || targetTask()) return webFactory();
  // The stage still gets a canvas so the page's layout code finds one; the round itself is in the native window.
  const canvas = document.createElement("canvas");
  canvas.className = "al-stage-canvas";
  Object.assign(canvas.style, { display: "block", width: "100%", height: "100%", background: "radial-gradient(ellipse at center, #151a21, #07090c)" }); // loading-spawn-v1: dark, not blue
  host.appendChild(canvas);

  let web = null; // { engine, dispose } once switched to the web engine
  let doc = null, loadedDoc = null, prepared = false, disposed = false;
  // load-queue-v1: one native load at a time. An agent pick restarts the round while the page also prepares it;
  // two overlapping loads made the late "ready" flip a running round back to "ready", so T (restart) was ignored.
  let inflight = null, loadingDoc = null;
  let heldWeapon = null; // old hosts report the gun at purchase time only
  let pausedWeapon; // new hosts report the current skin key, or null for a weapon without skins
  let state = "idle"; // idle | loading | ready | playing | paused
  let waiter = null; // { resolve, reject, report }
  let restartPending = false, restartHeld = false, restartWaiter = null; // restart-inplace-v1
  let replayDoc = null; // replay-inplace-v1: the round that just finished, still built in native
  const roundKey = (d) => { try { const p = plainDoc(d); p.meta = { ...(p.meta || {}), seed: 0 }; return JSON.stringify(p); } catch { return null; } };
  const sameRound = (a, b) => !!a && !!b && (a === b || (a.meta?.id === b.meta?.id && roundKey(a) === roundKey(b)));
  let lastReplay = null;
  const log = (...a) => console.info("[native engine]", ...a);
  // pause-timer-native-v1: the pause menu "Pause timer" switch (OkAdunfX.js timerPaused, not in localStorage)
  // rides along with each resume; the engine stops counting round time while it is on.
  const resumeSnapshot = () => ({ ...storageSnapshot(), __aimTimerPaused: settings.timerPaused?.current ? "1" : "0" });

  const freezeImg = document.createElement("img");
  Object.assign(freezeImg.style, {
    position: "absolute", inset: "0", width: "100%", height: "100%", objectFit: "cover",
    filter: "blur(6px) saturate(70%)", transform: "scale(1.02)", pointerEvents: "none", display: "none",
  });
  const freezeDim = document.createElement("div");
  Object.assign(freezeDim.style, {
    position: "absolute", inset: "0", pointerEvents: "none", display: "none",
    background: "radial-gradient(ellipse at center, rgba(8, 12, 18, 0.35), rgba(8, 12, 18, 0.72))",
  });
  host.appendChild(freezeImg);
  host.appendChild(freezeDim);

  function clearPauseFrame() {
    freezeImg.style.display = "none";
    freezeDim.style.display = "none";
    freezeImg.removeAttribute("src");
  }

  async function showPauseFrame(url) {
    if (!url) return;
    freezeImg.src = url;
    await pictureReady(freezeImg);
    if (disposed || web || state !== "paused") return;
    freezeImg.style.filter = "blur(6px) saturate(70%)";
    freezeImg.style.transform = "scale(1.02)";
    freezeImg.style.display = "block";
    freezeDim.style.display = "block";
  }

  // loading-spawn-v1 (user: hated the map thumbnail): while native loads, the drill's last real spawn view
  // (kept from its previous "ready", this session only) shows blurred and dimmed behind the page's loading screen.
  // A drill loaded for the first time gets the plain dark stage.
  function showLoadingSpawn(d) {
    const url = spawnViews.get(spawnKey(d));
    if (!url) return;
    freezeImg.src = url;
    freezeImg.style.filter = "blur(6px) saturate(70%)";
    freezeImg.style.transform = "scale(1.02)";
    freezeImg.style.display = "block";
    freezeDim.style.display = "block";
  }

  // start-preview-v1: the native "ready" message carries a frozen frame of the spawn view (world
  // and gun, no native HUD). The start screen ("Click anywhere to start") sits over the live map
  // on the web with no dimming, so the picture is shown sharp and undimmed behind it.
  async function showStartFrame(url) {
    if (!url) return;
    rememberSpawn(loadedDoc, url);
    freezeImg.src = url;
    await pictureReady(freezeImg);
    if (disposed || web || state !== "ready") return;
    freezeImg.style.filter = "none";
    freezeImg.style.transform = "none";
    freezeImg.style.display = "block";
    freezeDim.style.display = "none";
  }

  const phase = (p) => { if (settings.phase) settings.phase.current = p; callbacks.onPhaseChange?.(p); };

  function toWeb(reason) {
    if (web) return web;
    log("switching to the web engine:", reason);
    canvas.remove();
    web = webFactory();
    if (doc) web.engine.loadScene(doc);
    return web;
  }

  // agent-picker-host-v1: N in the native round pauses it with reason "agent"; open the game's own
  // agent picker (agent-picker.js, which listens for N while the pause screen is up). A pick restarts the
  // round through engine.restart() (aim-agent is re-read from localStorage at load); closing it without
  // a new pick resumes, as N / Esc do in the web round.
  function openAgentPicker(tries = 10) {
    setTimeout(() => {
      if (disposed || web || state !== "paused") return;
      // drill-locks-v1: the drill's maker locked the agent: say so (agent-picker.js) and play on.
      if (globalThis.__aimDrillLock?.agent) {
        window.__aimOpenAgentPicker?.();
        clearPauseFrame();
        state = "playing"; phase("running"); api.resume(resumeSnapshot());
        return;
      }
      // The picker only opens once the pause screen is in the page; retry while it renders.
      if (!document.querySelector('[class*="al-pause"]')) { if (tries > 0) openAgentPicker(tries - 1); return; }
      if (window.__aimOpenAgentPicker) window.__aimOpenAgentPicker(); else window.dispatchEvent(new KeyboardEvent("keydown", { code: "KeyN", key: "n", bubbles: true })); // agent-key-v1: any bound key
      const root = document.querySelector(".aim-agent-pick");
      if (!root || root.hidden) { log("agent picker did not open"); return; }
      const watch = new MutationObserver(() => {
        if (!root.hidden) return;
        watch.disconnect();
        // A pick calls engine.restart() a microtask later (state leaves "paused"); a plain close does not.
        setTimeout(() => {
          if (disposed || web || state !== "paused") return;
          clearPauseFrame();
          state = "playing"; phase("running"); api.resume(resumeSnapshot());
        }, 0);
      });
      watch.observe(root, { attributes: true, attributeFilter: ["hidden"] });
    }, tries === 10 ? 0 : 50);
  }

  function saveHostLoadout(m) {
    try {
      const code = globalThis.__aimSceneBrief?.()?.shareCode;
      if (!code || !doc?.rules?.weapon || doc.rules.weapon === "melee" || doc.rules.buyMenu === false) return;
      const PISTOLS = new Set(["classic", "shorty", "frenzy", "ghost", "bandit", "sheriff", "headhunter"]);
      const drillW = doc.rules.weapon;
      const ownMain = PISTOLS.has(drillW) ? null : drillW;
      const ownSide = PISTOLS.has(drillW) ? drillW : "classic";
      const main = m.primary || ownMain;
      const side = m.secondary || ownSide;
      const raw = localStorage.getItem("al-workshop-loadout-v1");
      const store = raw ? JSON.parse(raw) : null;
      const data = store && store.v === 1 && store.projects && typeof store.projects === "object"
        ? store : { v: 1, projects: {} };
      const prev = data.projects[code] || {};
      const e = {};
      const newMain = !!(main && main !== ownMain);
      const newSide = side !== ownSide;
      if (newMain) {
        e.gun = main;
        if (newSide) e.other = side;
        if (m.active === 1) e.hold = "secondary";
      } else if (newSide) {
        e.gun = side;
        if (ownMain && m.active !== 1) e.hold = "primary";
      }
      if (prev.armor) e.armor = prev.armor;
      if (e.gun || e.armor) data.projects[code] = { ...e, at: Date.now() };
      else delete data.projects[code];
      localStorage.setItem("al-workshop-loadout-v1", JSON.stringify(data));
    } catch {}
  }

  const off = api.onEvent((m) => {
    if (disposed || web) return;
    // studio-take-native-v1: Studio copycat recording. Native records the take; keep the same
    // window.__aimStudioTake studio-launch.js reads when you leave (as threaded-game-bridge.mjs does).
    if (m.type === "studio-take") {
      const scene = (loadedDoc ?? doc)?.meta?.id ?? null;
      let t = window.__aimStudioTake;
      if (m.reset || !t || t.scene !== scene) t = window.__aimStudioTake = { scene, dt: m.dt, ticks: [], smokes: {}, last: 0 };
      for (let i = 0; i + 1 < m.rows.length; i += 2) t.ticks[m.rows[i]] = m.rows[i + 1];
      for (let i = 0; i + 1 < (m.smokes?.length ?? 0); i += 2) { if (m.smokes[i + 1]) t.smokes[m.smokes[i]] = m.smokes[i + 1]; else delete t.smokes[m.smokes[i]]; }
      t.last = m.last;
      return;
    }
    if (m.type === "loading" && waiter) waiter.report?.("Loading map, bots and effects", Math.max(0, Math.min(1, m.progress || 0)));
    else if (m.type === "ready") { setNativeDeath(false); heldWeapon = null; if (state === "loading") state = "ready"; loadedDoc = loadingDoc ?? doc; waiter?.resolve(); waiter = null; showStartFrame(m.frame); }
    else if (m.type === "paused") {
      pausedWeapon = m.skinWeapon === null || typeof m.skinWeapon === "string" ? m.skinWeapon : undefined;
      if (pausedWeapon === null) heldWeapon = null;
      // restart-key-v1: the restart bind in the native round = web ga(): the page's restart handler
      // (playlists may replace it), else engine.restart(). The native window stays up meanwhile.
      if (state === "playing" && m.reason === "restart") {
        // restart-inplace-v1: engine.restart() below asks native to rebuild the round in place when
        // the same drill restarts (playlists or Studio that load another scene still reload).
        restartHeld = true;
        state = "paused";
        if (callbacks.onRestartRequested) callbacks.onRestartRequested(); else engine.restart();
      } else if (state === "playing") {
        restartHeld = false;
        state = "paused";
        showPauseFrame(m.frame).finally(() => {
          if (disposed || web || state !== "paused") return;
          phase("paused");
          if (m.reason === "agent") openAgentPicker();
        });
      }
    }
    else if (m.type === "restarted") {
      restartPending = false;
      log("restarted in place", m.loadMs != null ? `${Math.round(m.loadMs)} ms` : "");
      if (restartWaiter) { restartWaiter.resolve(); restartWaiter = null; }
      else { phase("idle"); callbacks.onLastResult?.(null); callbacks.onSessionActive?.(true); phase("running"); }
    }
    else if (m.type === "loadout") {
      heldWeapon = m.active === 0 ? m.primary : m.active === 1 ? m.secondary : m.active === 2 ? "melee" : heldWeapon;
      saveHostLoadout(m);
    }
    else if (m.type === "result") {
      // watch-no-history-v1 (18 Dec 2026, user report): a watched leaderboard replay is someone else's round.
      // Its score must not go into your history or best ("My best", "vs last run"); Hwnlm6zD.js skips the saves.
      globalThis.__aimWatchedRound = !!m.watch;
      // player-death-cam-v2: the native round already showed VALORANT's death camera, so the
      // results skip the ELIMINATED splash (theme-esports.css html[data-aim-native-death]).
      setNativeDeath(!!m.playerDied);
      const playedDoc = loadedDoc || doc;
      state = "idle"; loadedDoc = null;
      replayDoc = playedDoc;
      clearPauseFrame();
      sendAimTelemetry(m, playedDoc); // aim-telemetry-v1: both the auto-restart and the results path
      // pr52-auto-restart-v1 (open-aim PR 52, OkAdunfX.js autoRestartOnDeath): killed by a bot
      // with the setting on (default) skips the results and plays the same drill again, after
      // the native death camera. Rebuilt in place, so the window does not go back to the menu.
      // auto-restart-win-v1: Settings "Auto-restart on round end" (default off) for cleared/timed-out rounds.
      if ((m.playerDied ? autoRestartOnDeath() : autoRestartOnWin()) && api.replay && playedDoc === doc) {
        setNativeDeath(false);
        // auto-restart-score-v1: a finished round still goes into history and the leaderboard.
        // death-score-v1 (16 Dec 2026, user): so does a round that ended with a bot killing you, as with
        // auto-restart off - the kills made before the death count.
        try {
          callbacks.onRoundRecord?.(webResult(m), webOutcome(m, playedDoc), webLayout(m),
            m.preaim && typeof m.preaim === "object" ? m.preaim : undefined,
            Array.isArray(m.lives) ? { lives: m.lives } : undefined);
        } catch (err) { log("auto-restart record failed:", err?.message); }
        log(m.playerDied ? "auto-restart after death" : "auto-restart after round end");
        reloadRestart();
        return;
      }
      const replay = webReplay(m.replay);
      lastReplay = replay;
      if (replay) try { globalThis.__aimTimelineSink?.(replay); } catch (err) { log("replay sink failed:", err?.message); }
      // preaim-native-v1: m.preaim = web mv().result(); the page keeps it only for pre-aim drill types.
      callbacks.onRoundComplete?.(webResult(m), webOutcome(m, playedDoc), webLayout(m),
        m.preaim && typeof m.preaim === "object" ? m.preaim : undefined,
        Array.isArray(m.lives) ? { lives: m.lives } : undefined);
      // handback-paint-v1: the native window keeps its last frame up until the results screen has
      // painted (two frames after Vue renders it), so the empty stage never flashes in between.
      requestAnimationFrame(() => requestAnimationFrame(() => setTimeout(() => api.handback?.(), 30)));
    } else if (m.type === "error" && m.for === "restart" && restartPending) {
      // restart-inplace-v1: this engine cannot restart in place: quit and reload as before.
      restartPending = false;
      if (restartWaiter) { restartWaiter.reject(new Error(m.msg || "restart refused")); restartWaiter = null; }
      else if (state === "playing") { state = "paused"; reloadRestart(); }
    } else if (m.type === "error" || m.type === "closed") {
      restartPending = false;
      const why = m.msg || m.type;
      if (waiter) { waiter.reject(new Error(why)); waiter = null; }
      if (state === "playing" || state === "paused") { phase("idle"); callbacks.onSessionActive?.(false); }
      state = "idle"; loadedDoc = null;
    }
  });

  async function prepareNative(report = () => {}, signal) {
    if (!doc) throw new Error("No scene loaded");
    while (inflight) { try { await inflight; } catch {} }
    // restart-inplace-v1: the page's restart (OkAdunfX Gr -> prepareScenario) for the same drill right
    // after the restart bind: native rebuilds the round itself, no quit and reload. start() is then a no-op.
    if (restartHeld && api.restart && state === "paused" && loadedDoc === doc) {
      restartHeld = false;
      clearPauseFrame();
      const restarted = new Promise((resolve, reject) => { restartWaiter = { resolve, reject }; });
      restartPending = true;
      api.restart();
      try { await restarted; state = "playing"; return; } catch { /* old engine: reload below */ }
    }
    // replay-inplace-v1: Play again on the finished drill: native rebuilds it in place and answers "ready".
    const replayOf = replayDoc; replayDoc = null;
    if (replayOf && api.replay && state === "idle" && sameRound(replayOf, doc)) {
      state = "loading";
      showLoadingSpawn(doc);
      report("Loading map, bots and effects", 0);
      const done = new Promise((resolve, reject) => { waiter = { resolve, reject, report }; });
      loadingDoc = doc;
      inflight = done;
      done.then(() => {}, () => {}).finally(() => { if (inflight === done) inflight = null; });
      api.replay(storageSnapshot());
      try { await done; return; } catch { state = "idle"; /* old engine or refused: full load below */ }
    }
    if ((state === "ready" || state === "playing") && loadedDoc === doc) return;
    if (state === "ready" || state === "paused") api.quit();
    state = "loading";
    showLoadingSpawn(doc);
    report("Loading map, bots and effects", 0);
    const done = new Promise((resolve, reject) => { waiter = { resolve, reject, report }; });
    loadingDoc = doc;
    inflight = done;
    done.then(() => {}, () => {}).finally(() => { if (inflight === done) inflight = null; });
    const abort = () => { if (waiter) { waiter.reject(new DOMException("Preparation cancelled", "AbortError")); waiter = null; } };
    signal?.addEventListener("abort", abort, { once: true });
    try {
      // aim-aids-native-v1: the page's own Easy test for pre-aim aids (OkAdunfX.js tg = difficultyPrefix level 1).
      let brief = globalThis.__aimSceneBrief?.() ?? null;
      if (brief) {
        try { const { difficultyPrefix } = await import("/aim-ui/data-labels.mjs"); brief = { ...brief, easyAids: difficultyPrefix(brief.name)?.level === 1 }; } catch {}
      }
      // drill-locks-v1: the agent picker stays shut while a drill with a locked agent is loaded.
      globalThis.__aimDrillLock = doc?.rules?.lockAgent ? { agent: doc.rules.lockAgent } : null;
      const r = await api.load(roundDoc(doc), brief, storageSnapshot());
      if (!r || !r.ok) throw new Error(r?.msg || "native load failed");
      await done;
    } finally { signal?.removeEventListener("abort", abort); }
  }

  async function prepare(report, signal) {
    // on-demand-content-v1: every way into a round passes here, so a drill on a map that is not downloaded gets it first.
    const map = doc?.environment?.map;
    if (typeof map === "string") await window.__aimContent?.mapReady(map, report, signal);
    if (!web && targetTask()) toWeb("Target Workshop plays on the web engine");
    // web-spawners-v1 (18 Dec 2026): the native engine reads only "fixed" and "area" spawners; grid/slots drills
    // (Grid shooting, 3x3 gridshot, 5x5 grid, Three-ball grid, Long-range micro-adjustments, Peek practice)
    // failed with "Preparation failed". They play on the web engine, like Target Workshop.
    if (!web && webOnlySpawners(doc)) toWeb("spawner kind the native engine does not read");
    if (web) return web.engine.prepareScenario(report, signal);
    try {
      await prepareNative(report, signal);
      prepared = true;
    } catch (err) {
      if (err?.name === "AbortError") throw err;
      state = "idle";
      log("native load failed:", err?.message);
      // native-only-v1 (16 Dec 2026, user test): no switch to the web engine; the load error shows instead.
      throw err;
    }
  }

  // Restart by quitting and loading the round again (before restart-inplace-v1, and its fallback).
  async function reloadRestart() {
    clearPauseFrame();
    phase("idle"); callbacks.onLastResult?.(null);
    if (state === "paused" || state === "ready") { api.quit(); state = "idle"; loadedDoc = null; }
    try { await prepare(() => {}, undefined); } catch { return; }
    if (web) { callbacks.onSessionActive?.(true); phase("running"); return web.engine.start(); }
    callbacks.onSessionActive?.(true); phase("running");
    clearPauseFrame();
    state = "playing"; api.start();
  }

  const engine = {
    prepareScenario: (report, signal) => prepare(report, signal),
    async prepareResume(report, signal) {
      if (web) return web.engine.prepareResume ? web.engine.prepareResume(report, signal) : web.engine.prepareScenario(report, signal);
      if (state === "paused" || (state === "ready" && loadedDoc === doc)) return;
      return prepare(report, signal);
    },
    consumePreparedScene() { if (web) return web.engine.consumePreparedScene?.() ?? false; const r = prepared; prepared = false; return r; },
    rebuildScene() { if (web) return web.engine.rebuildScene?.(); },
    loadScene(next) {
      if (web) return web.engine.loadScene(next);
      clearPauseFrame();
      doc = next; prepared = false; restartHeld = false;
      if (state === "ready" || state === "paused") { api.quit(); state = "idle"; loadedDoc = null; }
      callbacks.onSessionActive?.(false); callbacks.onLastResult?.(null); phase("idle");
    },
    async start() {
      if (web) return web.engine.start();
      clearPauseFrame();
      window.__aimDesktop?.fullscreen?.();
      if (state === "ready") { state = "playing"; api.start(); }
      else if (state === "paused") { state = "playing"; api.resume(resumeSnapshot()); }
    },
    async restart() {
      if (web) return web.engine.restart();
      const held = restartHeld; restartHeld = false;
      if (held && api.restart && state === "paused" && loadedDoc === doc) {
        clearPauseFrame();
        phase("idle"); callbacks.onLastResult?.(null);
        state = "playing"; restartPending = true;
        api.restart();
        return;
      }
      return reloadRestart();
    },
    quit() {
      if (web) return web.engine.quit?.();
      clearPauseFrame();
      if (state === "ready" || state === "paused") { api.quit(); state = "idle"; loadedDoc = null; }
    },
    buy(weapon) { return web ? web.engine.buy(weapon) : false; },
    // Prepare the selected skin during pause. Resume still carries the full saved settings.
    // Hosts without the optional API retain the previous apply-on-resume behavior.
    async skinWeapon() {
      if (web) return web.engine.skinWeapon?.() ?? null;
      return state === "paused" ? (pausedWeapon !== undefined ? pausedWeapon : heldWeapon || doc?.rules?.weapon || "vandal") : null;
    },
    async refreshSkin(weapon) {
      if (web) return web.engine.refreshSkin?.(weapon) ?? false;
      if (state !== "paused") return false;
      if (!api.prepareSkin || pausedWeapon === undefined) return true;
      const key = "es-" + weapon + "-skin";
      const skin = localStorage.getItem(key);
      const storage = { [key]: skin };
      if (weapon === "vandal" && skin === "prelude-vandal") {
        storage["es-prelude-chroma"] = localStorage.getItem("es-prelude-chroma") || "standard";
      }
      const levels = localStorage.getItem("es-skin-levels");
      if (levels) storage["es-skin-levels"] = levels;
      const ok = await api.prepareSkin(weapon, storage);
      return ok === true && state === "paused";
    },
    finishReplay() { return web ? web.engine.finishReplay?.() ?? null : lastReplay; },
    releaseCursorWhenIdle() { if (web) return web.engine.releaseCursorWhenIdle?.(); },
  };
  // Settings setters: the native round reads every setting from localStorage at load; web gets them if it takes over.
  for (const method of ["setRenderScale", "setRenderResolution", "setAspectRatio", "setLowLatencyMode", "setShadowsMode",
    "setViewModelEnabled", "setViewModelFov", "setViewModelGun", "setTracersEnabled", "setFlashLook", "setAdsMode",
    "setKeybinds", "setDefaultToWalk", "setCrouchToggle", "setInvertMouseY", "setViewModelHand"]) {
    engine[method] = (...args) => web?.engine[method]?.(...args);
  }
  globalThis.__aimDrillPreparation = { engine, async prepare(report, signal) { await engine.prepareScenario(report, signal); prepared = true; } };
  window.__aimNativeEngine = { state: () => (web ? "web" : state), engine };

  return {
    engine,
    dispose() {
      if (disposed) return;
      disposed = true;
      globalThis.__aimDrillLock = null; // drill-locks-v1: out of the drill, the agent picker works again
      off?.();
      if (!web && (state === "ready" || state === "paused")) api.quit();
      if (globalThis.__aimDrillPreparation?.engine === engine) delete globalThis.__aimDrillPreparation;
      if (window.__aimNativeEngine?.engine === engine) delete window.__aimNativeEngine;
      canvas.remove();
      freezeImg.remove();
      freezeDim.remove();
      web?.dispose();
    },
  };
}
