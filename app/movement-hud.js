// Optional Movement & Deadzone HUD + Map Color Grade (Settings > Video > Stats).
//
// Off / Stock by default so existing players see zero change until enabled.
// Follows the same low-overhead pattern as shooting-error.js:
//   - hooks window.__aimShot(shot) cleanly without replacing the shooting error graph
//   - zero requestAnimationFrame loops during rounds (pacer uses CSS compositor keyframes)
//   - sleeps while pointer lock is active in a round
(() => {
  if (window.__aimMovementHud) return;
  window.__aimMovementHud = true;

  const HUD_KEY = "es-move-hud";         // "off" | "hud" | "pacer"
  // move-hud-off-v1 (16 Dec 2026, user): the Movement & Deadzone HUD is web-only and not ported to the native
  // engine yet, so it is switched off and its Settings row hidden. The code stays for the port; set true to bring
  // it back. Map color grade below is unaffected.
  const MOVE_HUD_ENABLED = false;
  const GRADE_KEY = "es-color-grade";    // "stock" | "warm" | "highvis"
  const STILL_ERROR_DEG = 0.02;
  const DEADZONE_WINDOW_MS = 150;
  const STRAFE_MIN_MS = 100;
  const STRAFE_MAX_MS = 275;

  const readHudMode = () => {
    if (!MOVE_HUD_ENABLED) return "off";
    try {
      const v = localStorage.getItem(HUD_KEY);
      return v === "hud" || v === "pacer" ? v : "off";
    } catch { return "off"; }
  };
  const setHudMode = (v) => {
    try { localStorage.setItem(HUD_KEY, v); } catch {}
    sync(true);
  };

  const readGrade = () => {
    try {
      const v = localStorage.getItem(GRADE_KEY);
      return v === "warm" || v === "highvis" ? v : "stock";
    } catch { return "stock"; }
  };
  const applyGrade = (v) => {
    if (v === "stock") delete document.documentElement.dataset.esColorGrade;
    else document.documentElement.dataset.esColorGrade = v;
  };
  const setGrade = (v) => {
    try { localStorage.setItem(GRADE_KEY, v); } catch {}
    applyGrade(v);
  };
  applyGrade(readGrade());

  // Live physical key state (tracked via e.code so QWERTY WASD and AZERTY ZQSD both work)
  const down = { KeyW: false, KeyA: false, KeyS: false, KeyD: false, ShiftLeft: false, ControlLeft: false, AltLeft: false, Space: false, LMB: false, RMB: false };
  const pressStart = { KeyA: 0, KeyD: 0, LMB: 0 };
  let isAzerty = false;
  let lastFlipAt = 0;
  let lastReleaseSide = "";
  let lastReleaseAt = 0;
  let lastStrafeMs = 0;
  let inRound = false;
  let root = null;
  let els = {};
  let verdictTimer = null;

  const freshStats = () => ({
    shots: 0,
    cleanShots: 0,
    deadzoneShots: 0,
    movingShots: 0,
    crouchShots: 0,
    overlaps: 0,
    strafeSamples: [],
    burstSamples: [],
  });
  let stats = freshStats();

  function ensureDom() {
    if (root) return;
    root = document.createElement("div");
    root.id = "es-movehud-root";
    root.innerHTML = `
      <div class="es-mh-pacer" id="es-mh-pacer">
        <div class="es-mh-pacer-hdr">
          <span>DEADZONE PACER</span>
          <span>STRAFE · SHOOT CENTER</span>
        </div>
        <div class="es-mh-pacer-track">
          <div class="es-mh-pacer-zone"></div>
          <div class="es-mh-pacer-dot"></div>
        </div>
      </div>
      <div class="es-mh-verdict" id="es-mh-verdict"></div>
      <div class="es-mh-panel" id="es-mh-panel">
        <div class="es-mh-head">
          <span class="es-mh-title">MOVEMENT HUD</span>
          <span class="es-mh-tag" id="es-mh-tag">HUD</span>
        </div>
        <div class="es-mh-row">
          <span class="es-mh-k wide" style="visibility:hidden"></span>
          <span class="es-mh-k" data-k="KeyW" id="es-mh-kw">W</span>
          <span class="es-mh-k" style="visibility:hidden"></span>
          <span class="es-mh-k mouse" data-k="LMB">M1</span>
          <span class="es-mh-k mouse" data-k="RMB">M2</span>
        </div>
        <div class="es-mh-row">
          <span class="es-mh-k wide" data-k="ShiftLeft">SHIFT</span>
          <span class="es-mh-k" data-k="KeyA" id="es-mh-ka">A</span>
          <span class="es-mh-k" data-k="KeyS">S</span>
          <span class="es-mh-k" data-k="KeyD">D</span>
        </div>
        <div class="es-mh-row">
          <span class="es-mh-k wide" data-k="Crouch">CTRL</span>
          <span class="es-mh-k space" data-k="Space">SPACE</span>
        </div>
        <div class="es-mh-metrics">
          <div class="es-mh-bar-hdr">
            <span>STRAFE (100–275ms)</span>
            <b id="es-mh-strafe">— ms</b>
          </div>
          <div class="es-mh-track">
            <div class="es-mh-target"></div>
            <div class="es-mh-fill" id="es-mh-fill"></div>
          </div>
          <div class="es-mh-stats">
            <div class="es-mh-stat"><span>DEADZONE</span><strong id="es-mh-dz">0%</strong></div>
            <div class="es-mh-stat"><span>CLEAN</span><strong id="es-mh-clean">0%</strong></div>
            <div class="es-mh-stat"><span>BURST</span><strong id="es-mh-burst">—</strong></div>
          </div>
        </div>
      </div>
      <div class="es-mh-summary" id="es-mh-summary">
        <div class="es-mh-sum-top">
          <span class="es-mh-title" style="color:#f4f5f7">MOVEMENT SUMMARY</span>
          <button type="button" class="es-mh-sum-close" id="es-mh-close" aria-label="Close">✕</button>
        </div>
        <div class="es-mh-sum-rows" id="es-mh-sum-rows"></div>
      </div>
    `;
    document.body.appendChild(root);
    els = {
      panel: root.querySelector("#es-mh-panel"),
      pacer: root.querySelector("#es-mh-pacer"),
      verdict: root.querySelector("#es-mh-verdict"),
      tag: root.querySelector("#es-mh-tag"),
      kw: root.querySelector("#es-mh-kw"),
      ka: root.querySelector("#es-mh-ka"),
      strafe: root.querySelector("#es-mh-strafe"),
      fill: root.querySelector("#es-mh-fill"),
      dz: root.querySelector("#es-mh-dz"),
      clean: root.querySelector("#es-mh-clean"),
      burst: root.querySelector("#es-mh-burst"),
      summary: root.querySelector("#es-mh-summary"),
      sumRows: root.querySelector("#es-mh-sum-rows"),
      keys: {},
    };
    root.querySelectorAll("[data-k]").forEach((el) => { els.keys[el.dataset.k] = el; });
    root.querySelector("#es-mh-close").addEventListener("click", () => els.summary.classList.remove("is-show"));
  }

  function setKeyClass(name, active, overlap) {
    const el = els.keys && els.keys[name];
    if (!el) return;
    el.classList.toggle("is-on", !!active && !overlap);
    el.classList.toggle("is-overlap", !!active && !!overlap);
  }

  function flashVerdict(text, cls) {
    if (!els.verdict || readHudMode() === "off") return;
    els.verdict.textContent = text;
    els.verdict.className = "es-mh-verdict is-show " + cls;
    if (verdictTimer) clearTimeout(verdictTimer);
    verdictTimer = setTimeout(() => { if (els.verdict) els.verdict.classList.remove("is-show"); }, 850);
  }

  function paintStats() {
    if (!els.dz) return;
    const dzPct = stats.shots ? Math.round((stats.deadzoneShots / stats.shots) * 100) : 0;
    const clPct = stats.shots ? Math.round((stats.cleanShots / stats.shots) * 100) : 0;
    els.dz.textContent = `${dzPct}%`;
    els.clean.textContent = `${clPct}%`;
    if (stats.burstSamples.length) {
      const avgB = Math.round(stats.burstSamples.reduce((a, b) => a + b, 0) / stats.burstSamples.length);
      els.burst.textContent = `${avgB}ms`;
    } else {
      els.burst.textContent = "—";
    }
    if (lastStrafeMs > 0) {
      els.strafe.textContent = `${Math.round(lastStrafeMs)} ms`;
      els.fill.style.width = `${Math.min(100, Math.round((lastStrafeMs / 500) * 100))}%`;
      const inZone = lastStrafeMs >= STRAFE_MIN_MS && lastStrafeMs <= STRAFE_MAX_MS;
      els.fill.style.background = inZone ? "#4ade80" : (lastStrafeMs > 340 ? "#ff4655" : "#f5b941");
    }
  }

  function showSummary() {
    if (!els.summary || readHudMode() === "off" || stats.shots < 3) return;
    const cleanPct = Math.round((stats.cleanShots / stats.shots) * 100);
    const dzPct = Math.round((stats.deadzoneShots / stats.shots) * 100);
    const crouchPct = Math.round((stats.crouchShots / stats.shots) * 100);
    const avgStrafe = stats.strafeSamples.length
      ? Math.round(stats.strafeSamples.reduce((a, b) => a + b, 0) / stats.strafeSamples.length) : 0;
    const avgBurst = stats.burstSamples.length
      ? Math.round(stats.burstSamples.reduce((a, b) => a + b, 0) / stats.burstSamples.length) : 0;

    els.sumRows.innerHTML = `
      <div class="es-mh-sum-row"><span>Clean 0.00° shots</span><b>${cleanPct}% (${stats.cleanShots}/${stats.shots})</b></div>
      <div class="es-mh-sum-row"><span>Deadzone shots (&lt;150ms)</span><b>${dzPct}% (${stats.deadzoneShots})</b></div>
      <div class="es-mh-sum-row"><span>Avg strafe hold</span><b>${avgStrafe ? avgStrafe + " ms" : "—"}</b></div>
      <div class="es-mh-sum-row"><span>Avg burst length</span><b>${avgBurst ? avgBurst + " ms" : "—"}</b></div>
      <div class="es-mh-sum-row"><span>Crouch shots</span><b>${crouchPct}%</b></div>
      <div class="es-mh-sum-row"><span>A↔D key overlaps</span><b>${stats.overlaps}</b></div>
    `;
    els.summary.classList.add("is-show");
  }

  // Chain cleanly onto window.__aimShot (preserves shooting-error.js)
  function hookAimShot() {
    const prev = window.__aimShot;
    if (prev && prev.__esMoveWrapped) return;
    const wrapped = (shot) => {
      if (typeof prev === "function") prev(shot);
      if (!inRound || readHudMode() === "off" || !shot || typeof shot.spreadDeg !== "number") return;

      const totalErr = Math.max(0, shot.spreadDeg);
      const fireErr = Math.min(totalErr, typeof shot.firingDeg === "number" ? Math.max(0, shot.firingDeg) : totalErr);
      const moveErr = Math.max(0, totalErr - fireErr);
      const now = performance.now();

      stats.shots++;
      if (down.ControlLeft || down.AltLeft) stats.crouchShots++;

      const isStill = moveErr <= STILL_ERROR_DEG;
      const isDeadzone = isStill && ((now - lastFlipAt) <= DEADZONE_WINDOW_MS || (now - lastReleaseAt) <= DEADZONE_WINDOW_MS);
      if (isStill) {
        stats.cleanShots++;
        if (isDeadzone) stats.deadzoneShots++;
      } else {
        stats.movingShots++;
      }

      if (!isStill) flashVerdict(`MOVING SHOT +${moveErr.toFixed(2)}°`, "is-moving");
      else if (isDeadzone) flashVerdict("DEADZONE 0.00°", "is-deadzone");
      else if (stats.shots % 2 === 1) flashVerdict("CLEAN STOP 0.00°", "is-clean");
      paintStats();
    };
    wrapped.__esMoveWrapped = true;
    window.__aimShot = wrapped;
  }

  window.addEventListener("keydown", (e) => {
    if (!inRound || e.repeat || readHudMode() === "off") return;
    if (e.code === "KeyW" && e.key.toLowerCase() === "z" && !isAzerty) {
      isAzerty = true;
      if (els.kw) { els.kw.textContent = "Z"; els.ka.textContent = "Q"; }
    }
    const now = performance.now();
    if (e.code in down) {
      down[e.code] = true;
      if (e.code === "ControlLeft" || e.code === "AltLeft") setKeyClass("Crouch", true, false);
      else setKeyClass(e.code, true, false);
    }
    if (e.code === "KeyA" || e.code === "KeyD") {
      pressStart[e.code] = now;
      const opp = e.code === "KeyA" ? "KeyD" : "KeyA";
      if (down[opp]) {
        stats.overlaps++;
        lastFlipAt = now;
        setKeyClass("KeyA", true, true);
        setKeyClass("KeyD", true, true);
      } else if (lastReleaseSide === opp && (now - lastReleaseAt) <= 180) {
        lastFlipAt = now;
      }
    }
  }, true);

  window.addEventListener("keyup", (e) => {
    if (readHudMode() === "off") return;
    const now = performance.now();
    if (e.code in down) {
      down[e.code] = false;
      if (e.code === "ControlLeft" || e.code === "AltLeft") setKeyClass("Crouch", down.ControlLeft || down.AltLeft, false);
      else setKeyClass(e.code, false, false);
    }
    if ((e.code === "KeyA" || e.code === "KeyD") && inRound) {
      setKeyClass("KeyA", down.KeyA, false);
      setKeyClass("KeyD", down.KeyD, false);
      if (pressStart[e.code] > 0) {
        const dur = now - pressStart[e.code];
        pressStart[e.code] = 0;
        if (dur >= 35 && dur <= 1200) {
          lastStrafeMs = dur;
          stats.strafeSamples.push(dur);
          paintStats();
        }
      }
      lastReleaseSide = e.code;
      lastReleaseAt = now;
    }
  }, true);

  window.addEventListener("mousedown", (e) => {
    if (!inRound || readHudMode() === "off") return;
    if (e.button === 0) { down.LMB = true; pressStart.LMB = performance.now(); setKeyClass("LMB", true, false); }
    else if (e.button === 2) { down.RMB = true; setKeyClass("RMB", true, false); }
  }, true);

  window.addEventListener("mouseup", (e) => {
    if (readHudMode() === "off") return;
    if (e.button === 0) {
      down.LMB = false;
      setKeyClass("LMB", false, false);
      if (inRound && pressStart.LMB > 0) {
        const dur = performance.now() - pressStart.LMB;
        pressStart.LMB = 0;
        if (dur >= 15 && dur <= 1500) { stats.burstSamples.push(dur); paintStats(); }
      }
    } else if (e.button === 2) {
      down.RMB = false;
      setKeyClass("RMB", false, false);
    }
  }, true);

  // Settings > Video > Stats: two native rows right beneath Shooting error graph
  function addSettings() {
    const anchor = document.querySelector(".es-shotgraph-setting") || document.querySelector('[data-setting="showPerformance"]');
    if (!anchor) return;
    const parent = anchor.parentElement;

    if (MOVE_HUD_ENABLED && !parent.querySelector(".es-movehud-setting")) {
      const row = document.createElement("div");
      row.className = "hall-field es-shotgraph-setting es-movehud-setting";
      row.innerHTML = '<span class="hall-field-text"><b>Movement &amp; Deadzone HUD</b><small>Live WASD/ZQSD overlay, strafe timing, and deadzone shot feedback in rounds.</small></span><div class="es-shotgraph-seg" role="radiogroup"></div>';
      const seg = row.querySelector(".es-shotgraph-seg");
      const mark = () => {
        const cur = readHudMode();
        for (const b of seg.children) {
          const on = b.dataset.value === cur;
          b.classList.toggle("is-on", on);
          b.setAttribute("aria-checked", String(on));
        }
      };
      for (const [val, label] of [["off", "Off"], ["hud", "HUD"], ["pacer", "HUD + Pacer"]]) {
        const b = document.createElement("button");
        b.type = "button";
        b.textContent = label;
        b.dataset.value = val;
        b.setAttribute("role", "radio");
        b.addEventListener("click", () => { setHudMode(val); mark(); });
        seg.appendChild(b);
      }
      mark();
      anchor.after(row);
    }

    if (!parent.querySelector(".es-colorgrade-setting")) {
      const prevRow = parent.querySelector(".es-movehud-setting") || anchor;
      const row = document.createElement("div");
      row.className = "hall-field es-shotgraph-setting es-colorgrade-setting";
      row.innerHTML = '<span class="hall-field-text"><b>Map color grade</b><small>Adjusts map daylight warmth and contrast to improve target visibility.</small></span><div class="es-shotgraph-seg" role="radiogroup"></div>';
      const seg = row.querySelector(".es-shotgraph-seg");
      const mark = () => {
        const cur = readGrade();
        for (const b of seg.children) {
          const on = b.dataset.value === cur;
          b.classList.toggle("is-on", on);
          b.setAttribute("aria-checked", String(on));
        }
      };
      for (const [val, label] of [["stock", "Stock"], ["warm", "Warm Daylight"], ["highvis", "High Vis"]]) {
        const b = document.createElement("button");
        b.type = "button";
        b.textContent = label;
        b.dataset.value = val;
        b.setAttribute("role", "radio");
        b.addEventListener("click", () => { setGrade(val); mark(); });
        seg.appendChild(b);
      }
      mark();
      prevRow.after(row);
    }
  }

  function sync(force) {
    if (!force && document.pointerLockElement && inRound) return;
    hookAimShot();
    const mode = readHudMode();
    const roundNow = !!document.querySelector(".al-aimlab-root");

    if (mode !== "off" && !root) ensureDom();

    if (roundNow !== inRound) {
      inRound = roundNow;
      if (inRound) {
        stats = freshStats();
        lastStrafeMs = 0;
        if (els.summary) els.summary.classList.remove("is-show");
        paintStats();
      } else {
        showSummary();
      }
    }

    if (root) {
      const showPanel = inRound && mode !== "off";
      els.panel.style.display = showPanel ? "flex" : "none";
      els.tag.textContent = mode === "pacer" ? "PACER" : "HUD";
      els.pacer.classList.toggle("is-active", inRound && mode === "pacer");
    }
    addSettings();
  }

  document.addEventListener("pointerlockchange", () => setTimeout(() => sync(true), 80));
  setInterval(() => sync(false), 600);
  sync(true);
})();
