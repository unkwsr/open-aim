// Settings > Video > Stats. Only the native renderer draws the in-round overlay.
(() => {
  if (window.__aimMovementHud) return;
  window.__aimMovementHud = true;

  const KEY = "aim-training-hud-v1";
  const HISTORY_KEY = "aim-training-history-v1";
  const GRADE_KEY = "es-color-grade";
  const blocks = {
    keyboard: ["Keyboard", "W  A  S  D"],
    mouse: ["Mouse", "M1   M2"],
    actions: ["Actions", "SHIFT  CTRL  SPACE"],
    speed: ["Speed", "Speed     5.4 m/s"],
    accuracy: ["Accuracy", "Accuracy     0.02°"],
    bhop: ["Bunny hop", "Hop     +15.6 ms"],
    counterstrafe: ["Counter-strafe", "Stop     39 ms"],
    history: ["Recent keys", "Keys    A D W SPACE"],
    fps: ["FPS", "240 FPS"]
  };
  const presets = [
    { id: "minimal", name: "Minimal", blocks: ["keyboard", "mouse"] },
    { id: "aim", name: "Aim Training", blocks: ["keyboard", "mouse", "actions", "accuracy", "counterstrafe", "fps"] },
    { id: "movement", name: "Movement", blocks: ["keyboard", "mouse", "actions", "speed", "accuracy", "bhop", "counterstrafe"] },
    { id: "full", name: "Full", blocks: Object.keys(blocks) }
  ];
  const positions = ["bottom-left", "bottom-right", "top-left", "top-right"];
  const ticks = [6, 3, 2, 1];
  const within = (value, min, max, fallback) =>
    Number.isFinite(value) && value >= min && value <= max ? value : fallback;
  const cleanName = name => typeof name === "string" ? name.trim().slice(0, 32) : "";

  function profile(base, saved) {
    return {
      id: base.id, name: base.name,
      blocks: Array.isArray(saved?.blocks)
        ? Object.keys(blocks).filter(key => saved.blocks.includes(key)) : [...base.blocks],
      scale: within(saved?.scale, .65, 1.5, 1),
      opacity: within(saved?.opacity, .2, 1, 1),
      position: positions.includes(saved?.position) ? saved.position : positions[0]
    };
  }

  function load() {
    let saved;
    try { saved = JSON.parse(localStorage.getItem(KEY)); } catch {}
    const list = Array.isArray(saved?.profiles) ? saved.profiles : [];
    const profiles = presets.map(p => profile(p, list.find(item => item?.id === p.id)));
    for (const item of list) {
      const name = cleanName(item?.name);
      if (!name || typeof item.id !== "string" || !/^custom-[a-z0-9-]{1,40}$/.test(item.id)) continue;
      if (profiles.some(p => p.id === item.id || p.name.toLowerCase() === name.toLowerCase())) continue;
      profiles.push(profile({ id: item.id, name, blocks: [] }, item));
    }
    return {
      enabled: saved?.enabled !== false, auto: saved?.auto !== false, locked: saved?.locked === true,
      active: profiles.some(p => p.id === saved?.active) ? saved.active : "full", profiles,
      tolerance: Math.round(within(saved?.tolerance, 0, 30, 3)), dedicated: saved?.dedicated === true
    };
  }
  const state = load();
  const current = () => state.profiles.find(p => p.id === state.active);
  window.__aimTrainingSettings = () => JSON.parse(JSON.stringify(state));

  const tickRange = value => value === 0 ? "0" : `0 to +${value}`;
  function recentSessions(raw) {
    let list;
    try { list = JSON.parse(raw); } catch { return []; }
    if (!Array.isArray(list)) return [];
    return list.filter(s => s && typeof s.date === "string" && Number.isFinite(Date.parse(s.date))
      && [s.attempts, s.success, s.perfect, s.best, s.tolerance].every(n => Number.isSafeInteger(n) && n >= 0)
      && s.attempts > 0 && s.success <= s.attempts && s.perfect <= s.success && s.best <= s.success
      && s.tolerance <= 30 && Number.isFinite(s.meanMs) && Number.isFinite(s.sdMs) && s.sdMs >= 0)
      .sort((a, b) => Date.parse(b.date) - Date.parse(a.date)).slice(0, 10);
  }

  // A completed round can update storage in this same window while Settings stays open.
  let lastHistory;
  function updateSessions(panel) {
    let raw = null;
    try { raw = localStorage.getItem(HISTORY_KEY); } catch {}
    if (lastHistory === raw) return;
    lastHistory = raw;
    const sessions = recentSessions(raw);
    panel.querySelector("[data-empty]").hidden = sessions.length > 0;
    panel.querySelector(".mh-history").hidden = !sessions.length;
    const body = panel.querySelector("tbody");
    body.replaceChildren();
    for (const s of sessions) {
      const tr = body.insertRow();
      const date = new Date(s.date).toLocaleString(undefined, { dateStyle: "short", timeStyle: "short" });
      for (const value of [date, s.attempts, s.success, s.perfect, s.best,
        s.meanMs.toFixed(1), s.sdMs.toFixed(1), tickRange(s.tolerance)]) {
        tr.insertCell().textContent = value;
      }
    }
  }

  function editor() {
    const row = document.createElement("section");
    row.className = "es-movehud-setting";
    row.innerHTML = `
      <div class="mh-line">
        <label><input type="checkbox" name="enabled"> Training HUD</label>
        <label>Switching <select name="auto"><option value="true">Auto</option><option value="false">Manual</option></select></label>
        <label><input type="checkbox" name="locked"> Lock profile</label>
      </div>
      <p data-hint></p>
      <div class="mh-line">
        <label>Profile <select name="active"></select></label>
        <button type="button" data-edit="New">New</button>
        <button type="button" data-edit="Duplicate">Duplicate</button>
        <button type="button" data-edit="Rename">Rename</button>
        <button type="button" data-edit="Delete">Delete</button>
        <button type="button" data-edit="Reset">Reset</button>
      </div>
      <div class="mh-line mh-edit" hidden>
        <label><span></span> <input type="text" name="title" maxlength="32" autocomplete="off"></label>
        <button type="button" data-ok>Confirm</button>
        <button type="button" data-cancel>Cancel</button>
        <strong role="alert"></strong>
      </div>
      <div class="mh-layout">
        <div>
          <div class="mh-blocks">${Object.entries(blocks).map(([id, [label]]) =>
            `<label><input type="checkbox" data-block="${id}"> ${label}</label>`).join("")}</div>
          <div class="mh-appearance">
            <label>Size <input type="range" min="65" max="150" step="5" name="scale"><output></output></label>
            <label>Opacity <input type="range" min="20" max="100" step="5" name="opacity"><output></output></label>
            <label>Position <select name="position">${positions.map(pos =>
              `<option value="${pos}">${pos[0].toUpperCase() + pos.slice(1).replace("-", " ")}</option>`).join("")}</select></label>
          </div>
        </div>
        <div>
          <p>Profile preview · sample values</p>
          <div class="mh-preview"><div></div></div>
        </div>
      </div>
      <div class="mh-line">
        <label>Movement analysis <select name="dedicated"><option value="false">Auto</option><option value="true">Dedicated</option></select></label>
        <label>Hop tolerance <select name="tolerance">${ticks.map(n =>
          `<option value="${n}">${tickRange(n)} tick${n === 1 ? "" : "s"}</option>`).join("")}<option value="custom">Custom</option></select></label>
        <label hidden><input type="number" min="0" max="30" name="ticks"> ticks</label>
      </div>
      <p data-time></p><p role="status"></p>
      <b>Jump history · Last 10 sessions</b>
      <p data-empty>No jump sessions yet.</p>
      <div class="mh-history" role="region" aria-label="Recent jump sessions" tabindex="0" hidden>
        <table aria-label="Jump history">
          <thead><tr>
            <th scope="col">Local time</th><th scope="col">Attempts</th><th scope="col">Successes</th>
            <th scope="col">Perfect</th><th scope="col">Best streak</th><th scope="col">Mean (ms)</th>
            <th scope="col">Std. dev. (ms)</th><th scope="col">Tolerance (ticks)</th>
          </tr></thead>
          <tbody></tbody>
        </table>
      </div>`;
    const find = selector => row.querySelector(selector);
    const field = name => find(`[name="${name}"]`);
    const edit = find(".mh-edit");
    const title = field("title");
    let action;

    function preview() {
      const p = current();
      const pane = find(".mh-preview");
      const sample = pane.firstElementChild;
      pane.style.justifyContent = p.position.endsWith("left") ? "start" : "end";
      pane.style.alignItems = p.position.startsWith("top") ? "start" : "end";
      sample.style.opacity = p.opacity;
      sample.style.fontSize = p.scale * 10 + "px";
      sample.textContent = p.blocks.map(key => blocks[key][1]).join("\n") || "No blocks selected";
      for (const key of ["scale", "opacity"]) {
        field(key).nextElementSibling.value = Math.round(p[key] * 100) + "%";
      }
      find("[data-time]").textContent = state.tolerance === 0 ? "Perfect tick only · 128 Hz"
        : `${tickRange(state.tolerance)} tick${state.tolerance === 1 ? "" : "s"} at 128 Hz · 0 to +${(state.tolerance * 1000 / 128).toFixed(1)} ms`;
      find("[data-hint]").textContent = !state.enabled ? "HUD hidden in rounds. You can still edit and preview profiles."
        : state.locked || !state.auto ? "Every round uses the selected profile."
        : state.dedicated ? "Auto uses Movement for dedicated analysis. Choosing a profile switches to Manual."
        : "Auto uses Movement for Jump & Land and Strafe & Stop, and Aim Training for all other drills. Choosing a profile switches to Manual.";
    }

    function render() {
      const p = current();
      field("active").replaceChildren(...state.profiles.map(item => new Option(item.name, item.id)));
      for (const key of ["auto", "active", "dedicated"]) field(key).value = String(state[key]);
      for (const key of ["enabled", "locked"]) field(key).checked = state[key];
      field("auto").disabled = state.locked;
      for (const node of row.querySelectorAll("[data-block]")) node.checked = p.blocks.includes(node.dataset.block);
      for (const key of ["scale", "opacity"]) field(key).value = Math.round(p[key] * 100);
      field("position").value = p.position;
      field("tolerance").value = ticks.includes(state.tolerance) ? state.tolerance : "custom";
      field("ticks").value = state.tolerance;
      field("ticks").parentElement.hidden = ticks.includes(state.tolerance);
      for (const button of row.querySelectorAll('[data-edit="Delete"],[data-edit="Rename"]')) {
        button.disabled = !p.id.startsWith("custom-");
      }
      preview();
    }

    function save() {
      try {
        localStorage.setItem(KEY, JSON.stringify(state));
        find('[role="status"]').textContent = "";
      } catch {
        find('[role="status"]').textContent = "Storage unavailable. Changes apply to this session only.";
      }
      preview();
    }

    function closeEdit() {
      edit.hidden = true;
      action?.focus();
      action = null;
    }
    for (const button of row.querySelectorAll("[data-edit]")) {
      button.onclick = () => {
        action = button;
        const mode = button.dataset.edit;
        edit.hidden = false;
        title.hidden = mode === "Delete" || mode === "Reset";
        title.value = mode === "Rename" ? current().name : "";
        edit.querySelector("span").textContent = title.hidden ? `${mode} “${current().name}”?` : `${mode} profile name`;
        find("[role=alert]").textContent = "";
        if (title.hidden) find("[data-cancel]").focus();
        else { title.focus(); title.select(); }
      };
    }
    find("[data-cancel]").onclick = closeEdit;
    find("[data-ok]").onclick = () => {
      const mode = action.dataset.edit;
      const p = current();
      const name = cleanName(title.value);
      if (!title.hidden && (!name || state.profiles.some(item =>
        (mode !== "Rename" || item !== p) && item.name.toLowerCase() === name.toLowerCase()))) {
        find("[role=alert]").textContent = "Enter a unique profile name.";
        title.focus();
        return;
      }
      if (mode === "Delete") {
        state.profiles = state.profiles.filter(item => item !== p);
        state.active = "full";
      } else if (mode === "Reset") {
        const base = presets.find(item => item.id === p.id) || { ...p, blocks: [] };
        Object.assign(p, profile(base));
      } else if (mode === "Rename") {
        p.name = name;
      } else {
        const id = "custom-" + Date.now().toString(36);
        state.profiles.push(profile({ id, name, blocks: [] }, mode === "Duplicate" ? p : null));
        state.active = id;
        state.auto = false;
      }
      closeEdit();
      save();
      render();
      field("active").focus();
    };

    row.addEventListener("input", ({ target }) => {
      if (target.type !== "range") return;
      current()[target.name] = Number(target.value) / 100;
      save();
    });
    row.addEventListener("change", ({ target }) => {
      const key = target.name;
      if (target.dataset.block) {
        current().blocks = [...row.querySelectorAll("[data-block]:checked")].map(node => node.dataset.block);
      } else if (key === "active") {
        edit.hidden = true;
        action = null;
        state.active = target.value;
        if (!state.locked) state.auto = false;
        render();
      } else if (key === "enabled" || key === "locked") {
        state[key] = target.checked;
        field("auto").disabled = state.locked;
      } else if (key === "auto" || key === "dedicated") state[key] = target.value === "true";
      else if (key === "position") current().position = target.value;
      else if (key === "tolerance") {
        const custom = target.value === "custom";
        field("ticks").parentElement.hidden = !custom;
        if (custom) { field("ticks").focus(); field("ticks").select(); return; }
        state.tolerance = Number(target.value);
        field("ticks").value = state.tolerance;
      } else if (key === "ticks") {
        if (target.value && target.validity.valid) state.tolerance = target.valueAsNumber;
        target.value = state.tolerance;
      } else return;
      save();
    });

    render();
    return row;
  }

  // The host suppresses Tab and blurs buttons on Shift at document capture.
  window.addEventListener("keydown", event => {
    const panel = event.target.closest?.(".es-movehud-setting");
    if (!panel) return;
    if (event.key === "Tab" || event.key === "Shift") event.stopPropagation();
    if (event.key === "Escape" && !panel.querySelector(".mh-edit").hidden) {
      event.preventDefault();
      event.stopPropagation();
      panel.querySelector("[data-cancel]").click();
    }
    if (event.key === "Enter" && event.target.name === "title") {
      event.preventDefault();
      event.stopPropagation();
      panel.querySelector("[data-ok]").click();
    }
  }, true);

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

  function addSettings() {
    const anchor = document.querySelector(".es-shotgraph-setting") ||
      document.querySelector('[data-setting="showPerformance"]');
    if (!anchor) return;
    const parent = anchor.parentElement;
    let panel = parent.querySelector(".es-movehud-setting");
    if (!panel) {
      panel = editor();
      anchor.after(panel);
      lastHistory = undefined;
    }
    updateSessions(panel);

    if (!parent.querySelector(".es-colorgrade-setting")) {
      const prevRow = parent.querySelector(".es-movehud-setting") || anchor;
      const row = document.createElement("div");
      row.className = "hall-field es-colorgrade-setting";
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

  setInterval(() => { if (!document.pointerLockElement) addSettings(); }, 600);
  addSettings();
})();
