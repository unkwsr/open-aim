// Player tools opened from the top bar (buttons added by lobby-bar.js):
// - Backups: list the automatic and manual backups of your data, back up now,
//   restore one, export to a folder, import from a folder (backups.js does the work).
// - Sens tools: eDPI and cm/360 for your VALORANT sensitivity, and a converter
//   between VALORANT and other games (same DPI), with a button to use the result here.
(() => {
  if (window.__aimTools) return;

  // ---------- shared panel ----------
  let currentPanel = null;

  function closePanel() {
    currentPanel?.querySelector("dialog[open]")?.close();
    currentPanel?.remove();
    currentPanel = null;
  }

  function showPanel(title, subtitle) {
    closePanel();
    const shade = document.createElement("div");
    shade.className = "es-tool-shade";
    shade.innerHTML = `<section class="es-tool" role="dialog" aria-label="${title}">
      <header class="es-tool-head"><div><h2>${title}</h2><p>${subtitle}</p></div>
      <button type="button" class="es-tool-x" aria-label="Close">✕</button></header>
      <div class="es-tool-body"></div></section>`;
    shade.addEventListener("mousedown", (event) => { if (event.target === shade) closePanel(); });
    shade.querySelector(".es-tool-x").addEventListener("click", closePanel);
    // Keys typed here belong to the panel, not the game's shortcuts.
    for (const type of ["keydown", "keyup", "keypress"]) {
      shade.addEventListener(type, (event) => {
        if (type === "keydown" && event.key === "Escape" && !shade.querySelector("dialog[open]")) closePanel();
        event.stopPropagation();
      });
    }
    document.body.appendChild(shade);
    currentPanel = shade;
    return shade.querySelector(".es-tool-body");
  }

  // In-panel confirmation (instead of the browser's confirm popup).
  function confirmInPanel(body, text, confirmLabel) {
    return new Promise((resolve) => {
      body.querySelector(".es-tool-ask")?.remove();
      const confirmBar = document.createElement("div");
      confirmBar.className = "es-tool-ask";
      confirmBar.innerHTML = `<p>${escapeHtml(text).replace(/\n/g, "<br>")}</p><div><button type="button" class="es-tool-primary" data-ask="yes">${escapeHtml(confirmLabel)}</button><button type="button" data-ask="no">Cancel</button></div>`;
      confirmBar.addEventListener("click", (event) => {
        const choice = event.target.closest("[data-ask]");
        if (!choice) return;
        event.stopPropagation();
        confirmBar.remove();
        resolve(choice.dataset.ask === "yes");
      });
      body.prepend(confirmBar);
    });
  }

  const escapeHtml = (value) => String(value).replace(/[&<>"]/g, (character) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" })[character]);

  // ---------- backups ----------
  const backupsApi = () => window.__aimDesktop && window.__aimDesktop.backups;
  const BACKUP_REASON_LABELS = { launch: "Automatic (app start)", manual: "Saved by you", export: "Exported", imported: "Imported", "before restore": "Before a restore" };

  function formatBackupTime(ms) {
    const date = new Date(ms);
    const today = new Date();
    const time = date.toLocaleTimeString([], { hour: "2-digit", minute: "2-digit" });
    if (date.toDateString() === today.toDateString()) return `Today ${time}`;
    return `${date.toLocaleDateString([], { day: "numeric", month: "short", year: "numeric" })} ${time}`;
  }

  async function openBackups() {
    const body = showPanel("Backups", "Your training history, personal bests, settings and studio scenes. A backup is made every time the app starts (the last 10 are kept).");
    if (!backupsApi()) {
      body.innerHTML = `<p class="es-tool-note">Backups are only available in the desktop app.</p>`;
      return;
    }
    body.innerHTML = `<div class="es-tool-actions">
        <button type="button" class="es-tool-primary" data-act="create">Back up now</button>
        <button type="button" data-act="export">Export to folder…</button>
        <button type="button" data-act="import">Import from folder…</button>
        <button type="button" data-act="folder">Open backups folder</button>
      </div>
      <p class="es-tool-status" role="status"></p>
      <div class="es-tool-list"></div>`;
    const status = body.querySelector(".es-tool-status");
    const backupList = body.querySelector(".es-tool-list");
    const showStatus = (text, isError) => { status.textContent = text; status.classList.toggle("is-bad", !!isError); };

    async function refreshBackupList() {
      const backups = await backupsApi().list();
      if (!backups.length) {
        backupList.innerHTML = `<p class="es-tool-note">No backups yet.</p>`;
        return;
      }
      backupList.innerHTML = backups.map((backup) => `<div class="es-tool-row">
          <div><b>${escapeHtml(formatBackupTime(backup.created))}</b><span>${escapeHtml(BACKUP_REASON_LABELS[backup.reason] || backup.reason)} · ${(backup.size / 1048576).toFixed(1)} MB</span></div>
          <button type="button" data-act="restore" data-id="${escapeHtml(backup.id)}">Restore</button>
          <button type="button" data-act="export-one" data-id="${escapeHtml(backup.id)}" title="Save a copy of this backup to a folder">Export</button>
        </div>`).join("");
    }

    body.addEventListener("click", async (event) => {
      const button = event.target.closest("button[data-act]");
      if (!button) return;
      const { act, id } = button.dataset;
      try {
        if (act === "create") {
          await backupsApi().create();
          showStatus("Backup saved.");
          await refreshBackupList();
        } else if (act === "folder") {
          await backupsApi().openFolder();
        } else if (act === "export" || act === "export-one") {
          const exportFolder = await backupsApi().exportTo(act === "export-one" ? id : undefined);
          if (exportFolder) showStatus(`Exported to ${exportFolder}`);
          await refreshBackupList();
        } else if (act === "import") {
          if (!(await confirmInPanel(body, "Import a backup folder?\nYour current data is backed up first, then the app restarts with the imported data.", "Choose folder"))) return;
          const imported = await backupsApi().importFrom();
          if (imported) showStatus("Imported. Restarting…");
        } else if (act === "restore") {
          const backupTime = button.closest(".es-tool-row").querySelector("b").textContent;
          if (!(await confirmInPanel(body, `Restore the backup from ${backupTime}?\nYour current data is backed up first, then the app restarts with this backup.`, "Restore and restart"))) return;
          await backupsApi().restore(id);
          showStatus("Restoring. Restarting…");
        }
      } catch (error) {
        showStatus(String((error && error.message) || error).replace(/^Error invoking remote method '[^']+': (Error: )?/, ""), true);
      }
    });
    await refreshBackupList();
  }

  // ---------- sensitivity ----------
  // Yaw = degrees turned per mouse count at sensitivity 1.
  const GAMES = [
    { id: "valorant", name: "VALORANT", yaw: 0.07 },
    { id: "cs2", name: "Counter-Strike 2 / CS:GO", yaw: 0.022 },
    { id: "apex", name: "Apex Legends", yaw: 0.022 },
    { id: "ow2", name: "Overwatch 2", yaw: 0.0066 },
    { id: "cod", name: "Call of Duty (MW / Warzone)", yaw: 0.0066 },
    { id: "destiny2", name: "Destiny 2", yaw: 0.0066 },
  ];
  const DPI_KEY = "es-mouse-dpi";

  function trainerSensInput() {
    return document.querySelector(".hall-sens input");
  }

  function currentTrainerSens() {
    const typedSens = parseFloat(trainerSensInput()?.value);
    if (typedSens > 0) return typedSens;
    try { const savedSens = parseFloat(localStorage.getItem("al-sensitivity-v1")); if (savedSens > 0) return savedSens; } catch {}
    return 0.4;
  }

  function setTrainerSens(value) {
    const input = trainerSensInput();
    if (!input) return false;
    const setter = Object.getOwnPropertyDescriptor(HTMLInputElement.prototype, "value").set;
    setter.call(input, String(value));
    input.dispatchEvent(new Event("input", { bubbles: true }));
    input.dispatchEvent(new Event("change", { bubbles: true }));
    input.dispatchEvent(new KeyboardEvent("keydown", { key: "Enter", bubbles: true }));
    input.blur();
    return true;
  }

  const formatNumber = (value, digits = 3) => (Number.isFinite(value) ? String(+value.toFixed(digits)) : "–");

  function comparisonValues(base) {
    if (!Number.isFinite(base) || base < 0.01 || base > 20) return [];
    const step = Math.round(base * 150);
    const start = Math.max(10, Math.min(20000 - step * 2, Math.round(base * 1000) - step));
    const values = [0, 1, 2].map(i => (start + step * i) / 1000);
    if (!values.includes(base)) values[base < 1 ? 0 : 2] = base;
    for (let i = 2; i > 0; i--) {
      const j = Math.floor(Math.random() * (i + 1));
      [values[i], values[j]] = [values[j], values[i]];
    }
    return values;
  }

  function comparisonScore(hits, shots, elapsed) {
    const ms = elapsed / hits;
    return { ms: Math.round(ms), accuracy: Math.round(100 * hits / shots), score: hits / shots / Math.max(ms, 1) };
  }

  const thresholds = { tracking: [0.4, 0.6, 0.8], switching: [0.001, 0.002, 0.003] };
  function trackingCredit(duration, dx, dy) {
    if (duration > 500) return null;
    return Math.hypot(dx, dy) <= 15 ? duration : 0;
  }

  function skillRank(mode, score) {
    return ["Practice", "Bronze", "Silver", "Gold"][thresholds[mode].filter(t => score >= t).length];
  }

  function duelResult(mode, rounds) {
    const tracking = mode === "tracking";
    const scores = rounds.map(({ score }) => tracking ? (score * 100).toFixed(1) + "%" : (score * 1000).toFixed(2));
    const [a, b] = scores.map(parseFloat);
    return { scores, outcome: a === b ? "Draw" : a > b ? "Player 1 wins" : "Player 2 wins" };
  }

  function compareSensitivity(body, field, updateResults, duel = false) {
    const base = Number(field.value);
    const values = duel ? [base, base] : comparisonValues(base);
    if (!field.reportValidity() || !values.length || !base) {
      field.focus();
      return;
    }
    const dialog = document.createElement("dialog");
    dialog.className = "es-compare";
    dialog.innerHTML = `<h3>${duel ? "Local duel · Two players" : "Sensitivity comparison"}</h3>
      <label>Discipline <select><option value="switching">Target switching</option><option value="tracking">Tracking</option></select></label>
      <small></small>
      <p role="status"></p><canvas width="560" height="300" aria-label="Mouse aiming exercise"></canvas>
      <div class="es-results"></div>
      <button type="button" class="es-tool-primary">Start round</button>
      <button type="button">Cancel</button>`;
    body.append(dialog);
    const [start, cancel] = dialog.querySelectorAll("button");
    const canvas = dialog.querySelector("canvas");
    const ctx = canvas.getContext("2d");
    const note = dialog.querySelector("p");
    const results = dialog.querySelector(".es-results");
    const targets = [[130,90],[415,180],[240,240],[355,55],[85,190],[445,95],[180,155],[375,220]];
    let rounds = [];
    const turn = () => duel ? `Player ${rounds.length + 1}` : `Round ${rounds.length + 1}/3`;
    let x, y, hits, shots, began;
    const mode = dialog.querySelector("select");
    const tracking = () => mode.value === "tracking";
    let frame, last, onTarget, target;
    function showRecord(score) {
      const key = "openvaim-practice-v1-" + mode.value;
      let best = 0;
      let saved = true;
      try {
        best = Number(localStorage.getItem(key)) || 0;
        if (score > best) localStorage.setItem(key, String(score));
      } catch { saved = false; }
      best = Math.max(best, score || 0);
      const format = n => tracking() ? (n * 100).toFixed(1) + "%" : (n * 1000).toFixed(2);
      const limits = thresholds[mode.value].map(format).join(" / ");
      const metric = tracking() ? "time on target" : "targets/s × accuracy";
      const record = best ? skillRank(mode.value, best) + " · " + format(best) : "—";
      dialog.querySelector("small").textContent =
        `${saved ? "Local best" : "Unsaved"}: ${record} · Bronze / Silver / Gold: ${limits} (${metric})`;
    }
    mode.onchange = ready;
    function ready() {
      cancelAnimationFrame(frame);
      mode.disabled = rounds.length > 0;
      if (duel) {
        const metric = tracking() ? "Time on target" : "Targets/s × accuracy";
        dialog.querySelector("small").textContent =
          `Take turns on this PC. No network or saved scores. Same mouse and DPI for both players. ${metric} · Higher wins.`;
        start.textContent = `Start · ${turn()}`;
      } else showRecord();
      began = null;
      canvas.hidden = true;
      start.disabled = false;
      const task = tracking() ? "Follow the target for 10 seconds without clicking" : "Click 8 targets";
      note.textContent = `${turn()} · ${task}. Esc releases the mouse.` +
        (duel ? "" : " Relative mouse preview only, not a game calibration.");
      start.focus();
    }
    function draw() {
      ctx.fillStyle = "#101925";
      ctx.fillRect(0, 0, 560, 300);
      ctx.fillStyle = "#ff5260";
      ctx.beginPath();
      ctx.arc(...(tracking() ? target : targets[hits]), 15, 0, Math.PI * 2);
      ctx.fill();
      ctx.fillStyle = "white";
      ctx.fillRect(x - 9, y - 1, 18, 2);
      ctx.fillRect(x - 1, y - 9, 2, 18);
    }
    function finish() {
      if (duel) {
        const { scores, outcome } = duelResult(mode.value, rounds);
        note.textContent = outcome;
        scores.forEach((score, i) => {
          const entry = document.createElement("div");
          entry.textContent = `Player ${i + 1} · ${score}`;
          entry.className = "es-duel-score";
          results.append(entry);
        });
        start.textContent = "Rematch";
        start.disabled = false;
        start.focus();
        return;
      }
      const best = rounds.reduce((a,b) => a.score >= b.score ? a : b);
      showRecord(best.score);
      note.textContent = "Choose a result to preview it. Use the trainer button to save your sensitivity.";
      for (const row of rounds) {
        const button = document.createElement("button");
        button.type = "button";
        const detail = tracking() ? `${(row.score * 100).toFixed(1)}% on target` : `${row.accuracy}% · ${row.ms} ms/target`;
        button.textContent = `${row.value} · ${detail} · ${skillRank(mode.value, row.score)}${row === best ? " · Best" : ""}`;
        button.onclick = () => {
          field.value = row.value;
          updateResults();
          dialog.close();
          field.focus();
        };
        results.append(button);
      }
      start.textContent = "Repeat test";
      start.disabled = false;
      results.firstChild.focus();
    }
    function track(now) {
      if (began == null || document.pointerLockElement !== canvas) return;
      const elapsed = Math.max(last, Math.min(10000, now - began));
      const credit = trackingCredit(elapsed - last, target[0] - x, target[1] - y);
      if (credit === null) {
        document.exitPointerLock();
        ready();
        note.textContent = "Round interrupted by a long pause. Restart this round.";
        return;
      }
      onTarget += credit;
      last = elapsed;
      if (elapsed >= 10000) return completeRound({ score: onTarget / 10000 });
      target = [280 + 195 * Math.sin(elapsed / 780), 150 + 90 * Math.sin(elapsed / 490)];
      note.textContent = `${turn()} · ${Math.ceil((10000 - elapsed) / 1000)} s`;
      draw();
      frame = requestAnimationFrame(track);
    }
    function lockChanged() {
      if (document.pointerLockElement === canvas) {
        x = 280; y = 150; hits = shots = 0;
        began = performance.now();
        if (tracking()) {
          target = [x, y];
          last = onTarget = 0;
          track(began);
          return;
        }
        note.textContent = `${turn()} · 0/8`;
        draw();
      } else if (began != null) ready();
    }
    document.addEventListener("pointerlockchange", lockChanged);
    dialog.onclose = () => {
      cancelAnimationFrame(frame);
      document.removeEventListener("pointerlockchange", lockChanged);
      if (document.pointerLockElement === canvas) document.exitPointerLock();
      dialog.remove();
    };
    cancel.onclick = () => dialog.close();
    start.onclick = async () => {
      if (rounds.length === values.length) {
        rounds = [];
        results.replaceChildren();
        start.textContent = "Start round";
        ready();
        return;
      }
      canvas.hidden = false;
      mode.disabled = true;
      start.disabled = true;
      try { await canvas.requestPointerLock(); }
      catch { ready(); note.textContent = "Mouse capture unavailable. Click Start round to retry."; }
    };
    canvas.onmousemove = event => {
      if (began == null) return;
      const gain = values[rounds.length] / base;
      x = Math.max(0, Math.min(560, x + event.movementX * gain));
      y = Math.max(0, Math.min(300, y + event.movementY * gain));
      draw();
    };
    canvas.onmousedown = event => {
      if (tracking() || event.button !== 0 || began == null) return;
      shots++;
      const [tx, ty] = targets[hits];
      if (Math.hypot(tx - x, ty - y) > 15) return;
      hits++;
      if (hits < targets.length) {
        note.textContent = `${turn()} · ${hits}/8`;
        draw();
        return;
      }
      completeRound(comparisonScore(hits, shots, performance.now() - began));
    };
    function completeRound(result) {
      rounds.push({ value: values[rounds.length], ...result });
      began = null;
      document.exitPointerLock();
      canvas.hidden = true;
      if (rounds.length === values.length) finish();
      else ready();
    };
    dialog.showModal();
    ready();
  }

  function openSens() {
    const body = showPanel("Sensitivity tools", "Work out eDPI and cm/360, and convert your sensitivity from or to other games (same mouse DPI).");
    let dpi = 800;
    try { dpi = parseInt(localStorage.getItem(DPI_KEY), 10) || 800; } catch {}
    body.innerHTML = `<div class="es-sens-grid">
        <label>Mouse DPI<input type="number" min="50" max="32000" step="50" data-f="dpi" value="${dpi}"></label>
        <label>VALORANT sensitivity<input type="number" min="0.01" max="20" step="0.001" data-f="val" value="${currentTrainerSens()}"></label>
      </div>
      <div class="es-sens-stats">
        <div><span>eDPI</span><b data-o="edpi">–</b></div>
        <div><span>cm / 360°</span><b data-o="cm">–</b></div>
        <div><span>inches / 360°</span><b data-o="in">–</b></div>
      </div>
      <button type="button" class="es-tool-primary es-compare-open">Compare sensitivities</button>
      <button type="button" class="es-duel-open">Local duel · 2 players</button>
      <h3>Convert from another game</h3>
      <div class="es-sens-grid">
        <label>Game<select data-f="game">${GAMES.filter((game) => game.id !== "valorant").map((game) => `<option value="${game.id}">${game.name}</option>`).join("")}</select></label>
        <label>Sensitivity in that game<input type="number" min="0.001" max="100" step="0.001" data-f="other" placeholder="e.g. 1.2"></label>
      </div>
      <div class="es-sens-convert"><span>VALORANT equivalent</span><b data-o="conv">–</b><button type="button" class="es-tool-primary" data-act="use-conv">Use in trainer</button></div>
      <h3>Your VALORANT sensitivity in other games</h3>
      <div class="es-tool-list es-sens-table"></div>
      <div class="es-tool-actions"><button type="button" class="es-tool-primary" data-act="use-val">Use this sensitivity in the trainer</button></div>
      <p class="es-tool-status" role="status"></p>`;
    const field = (name) => body.querySelector(`[data-f="${name}"]`);
    const output = (name) => body.querySelector(`[data-o="${name}"]`);
    const status = body.querySelector(".es-tool-status");

    function updateResults() {
      const mouseDpi = parseFloat(field("dpi").value);
      const valorantSens = parseFloat(field("val").value);
      try { if (mouseDpi > 0) localStorage.setItem(DPI_KEY, String(Math.round(mouseDpi))); } catch {}
      const counts360 = 360 / (valorantSens * 0.07); // mouse counts for a full turn
      const inches = counts360 / mouseDpi;
      output("edpi").textContent = mouseDpi > 0 && valorantSens > 0 ? formatNumber(mouseDpi * valorantSens, 1) : "–";
      output("cm").textContent = mouseDpi > 0 && valorantSens > 0 ? formatNumber(inches * 2.54, 1) : "–";
      output("in").textContent = mouseDpi > 0 && valorantSens > 0 ? formatNumber(inches, 2) : "–";
      const selectedGame = GAMES.find((game) => game.id === field("game").value);
      const otherSens = parseFloat(field("other").value);
      output("conv").textContent = otherSens > 0 ? formatNumber((otherSens * selectedGame.yaw) / 0.07) : "–";
      body.querySelector(".es-sens-table").innerHTML = GAMES.filter((game) => game.id !== "valorant")
        .map((game) => `<div class="es-tool-row"><div><b>${game.name}</b></div><b class="es-sens-num">${valorantSens > 0 ? formatNumber((valorantSens * 0.07) / game.yaw) : "–"}</b></div>`)
        .join("");
    }

    body.querySelector(".es-compare-open").onclick = () => compareSensitivity(body, field("val"), updateResults);
    body.querySelector(".es-duel-open").onclick = () => compareSensitivity(body, field("val"), updateResults, true);
    body.addEventListener("input", updateResults);
    body.addEventListener("change", updateResults);
    body.addEventListener("click", (event) => {
      const button = event.target.closest("button[data-act]");
      if (!button) return;
      const value = button.dataset.act === "use-conv" ? parseFloat(output("conv").textContent) : parseFloat(field("val").value);
      if (!(value > 0)) { status.textContent = "Enter a sensitivity first."; status.classList.add("is-bad"); return; }
      const rounded = +value.toFixed(3);
      if (setTrainerSens(rounded)) {
        status.textContent = `Trainer sensitivity set to ${rounded}.`;
        status.classList.remove("is-bad");
        field("val").value = rounded;
        updateResults();
      } else {
        status.textContent = "Open the lobby to change the trainer's sensitivity.";
        status.classList.add("is-bad");
      }
    });
    updateResults();
  }

  window.__aimTools = { open: showPanel, openBackups, openSens, close: closePanel, comparisonValues, comparisonScore, skillRank, trackingCredit, duelResult };
})();
