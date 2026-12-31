// native-video-v1 (9 Dec 2026): Settings > Video "Native engine" rows under NVIDIA Reflex (was Shadows until video-rows-v1), for rounds played in
// aimval-engine.exe (Video > 3D engine Native). Saved on this PC as localStorage "aim-native-video-v1" (JSON, only the
// rows the player changed); native-round.js sends localStorage with every round and aimval's
// host_settings.cpp applies it over its own settings. Same row look as scope-zoom-setting.js.
(() => {
  if (window.__aimNativeVideoSetting) return;
  window.__aimNativeVideoSetting = true;
  const KEY = "aim-native-video-v1";
  // shadows-removed-v1 (15 Dec 2026): Sun shadows, Cascaded sun shadows and Agent shadows rows removed with
  // their native code; old saved keys are ignored.
  // Defaults = aimval's own (game/services/player_settings.hpp).
  const read = () => { try { const v = JSON.parse(localStorage.getItem(KEY) ?? "{}"); return v && typeof v === "object" ? v : {}; } catch { return {}; } };
  const value = (id) => { const s = read(); if (id in s) return s[id]; return ROWS.find((r) => r.id === id).def; };
  const write = (id, v) => {
    const s = read(); s[id] = v;
    if (id === "display") { try { window.__aimDesktop?.display?.set(v); } catch {} }
    try { localStorage.setItem(KEY, JSON.stringify(s)); } catch {}
    try { window.__aimWorkerStorageEvent ? window.__aimWorkerStorageEvent(KEY) : window.__aimRefreshWorkerPreferences?.(); } catch {}
    sync();
  };
  // video-rows-v1 (15 Dec 2026): the web Anti-aliasing row (aim-anti-aliasing-v1) is gone. Its choice moves here
  // once (MSAA -> MSAA 4x, SMAA -> FXAA, Off -> None) unless this row was already set, then the old key is deleted.
  try {
    const old = localStorage.getItem("aim-anti-aliasing-v1");
    if (old !== null) {
      const s = read();
      if (!("aa" in s)) { s.aa = old === "msaa" ? 3 : old === "smaa" ? 1 : 0; localStorage.setItem(KEY, JSON.stringify(s)); }
      localStorage.removeItem("aim-anti-aliasing-v1");
    }
  } catch {}
  const onOff = [[true, "On"], [false, "Off"]];
  const ROWS = [
    // display-mode-v1 (15 Dec 2026): 0 Fullscreen (exclusive in native rounds), 1 Windowed fullscreen (borderless), 2 Windowed.
    // Also sent to the desktop shell (main.js aim:display:set) so the menu window follows it.
    { id: "display", top: true, label: "Display mode", hint: "Fullscreen takes the screen over during rounds (fastest, slower Alt+Tab). Windowed fullscreen is a borderless window. Windowed is a normal window", def: 1, whole: true, options: [[0, "Fullscreen"], [1, "Windowed fullscreen"], [2, "Windowed"]] },
    { id: "aa", label: "Anti-aliasing", hint: "Edge smoothing in the native engine. MSAA 4x is the smoothest and costs the most", def: 0, options: [[0, "None"], [1, "FXAA"], [2, "MSAA 2x"], [3, "MSAA 4x"]] },
    { id: "af", label: "Anisotropic filtering", hint: "Keeps floor and wall textures sharp at a glancing angle", def: 1, options: [[1, "Off"], [2, "2x"], [4, "4x"], [8, "8x"], [16, "16x"]] },
    { id: "ssao", label: "Ambient occlusion", hint: "Soft contact shadows in corners and under objects", def: true, options: onOff },
    { id: "mapVfx", label: "Map effects", hint: "Animated map effects such as water, fans and screens", def: true, options: onOff },
    { id: "firstPersonLegs", label: "First-person legs", hint: "See your agent’s legs when looking down", def: true, options: onOff },
    { id: "legsFov", label: "Leg field of view", hint: "Match the world camera or set a separate horizontal FOV", def: 0, options: [[0, "Match camera FOV"], ...[80, 90, 100, 110, 120].map(v => [v, v + "°"])] },
    { id: "legsOffset", label: "Leg position", hint: "Distance from the camera back to your hips", def: 22, options: [8, 12, 16, 20, 22, 24].map(v => [v, v + " cm"]) },
    { id: "valorantLighting", label: "VALORANT lighting", hint: "VALORANT-style map and gun lighting", def: false, options: onOff },
  ];

  const scopeOf = (anchor) => [...anchor.attributes].filter((a) => a.name.startsWith("data-v-")).map((a) => a.name);
  const makeRow = (r, scope) => {
    const row = document.createElement("div");
    row.className = "hall-field hall-choice aim-native-video";
    row.dataset.setting = "native-" + r.id;
    row.innerHTML = '<span class="hall-field-text"><b></b><small></small></span><div class="hall-choice-options" role="radiogroup"></div>';
    row.querySelector("b").textContent = r.label;
    // A hint of several sentences is translated here: the language file has it as one line.
    const strings = window.__aimLangPack?.strings ?? {}, whole = r.hint.includes(". ") && strings[r.hint];
    const stop = /^(ja|zh)/.test(window.__aimLangPack?.code ?? "") ? "\u3002" : ". ";
    row.querySelector("small").textContent = r.whole ? r.hint : whole ? whole + stop + (strings["Native rounds only"] ?? "Native rounds only") : r.hint + ". Native rounds only";
    row.lastElementChild.setAttribute("aria-label", r.label);
    for (const [v, label] of r.options) {
      const b = document.createElement("button");
      b.type = "button"; b.role = "radio"; b.textContent = label; b.dataset.value = JSON.stringify(v);
      b.onclick = () => write(r.id, v);
      row.lastElementChild.append(b);
    }
    for (const el of [row, ...row.querySelectorAll("*")]) for (const a of scope) el.setAttribute(a, "");
    return row;
  };

  function build(anchor) {
    const scope = scopeOf(anchor);
    const head = document.createElement("h3");
    head.className = "hall-dialog-section aim-native-video";
    head.textContent = "Native engine";
    for (const a of scope) head.setAttribute(a, "");
    const nodes = [head, ...ROWS.filter((r) => !r.top).map((r) => makeRow(r, scope))];
    let at = anchor;
    for (const n of nodes) { at.after(n); at = n; }
  }

  // video-order-v1 (16 Dec 2026): Display mode is the first row of Video > Display, above Resolution.
  function placeTop(resolution) {
    const prev = resolution.previousElementSibling;
    if (prev?.dataset?.setting === "native-display") return;
    const row = resolution.parentElement.querySelector(':scope > [data-setting="native-display"]') ||
      makeRow(ROWS.find((r) => r.id === "display"), scopeOf(resolution));
    resolution.before(row);
  }

  // gpu-card-v1 (30 Dec 2026): under NVIDIA Reflex stands which card the rounds run on. Where Reflex cannot work (AMD, Intel, old
  // NVIDIA cards) its choices are hidden and the engine keeps it off. The saved choice is not changed: it counts again on a card that has Reflex.
  let gpu = null;
  const css = document.createElement("style");
  css.textContent = '.hall-field[data-reflex="none"] .hall-choice-options,.hall-field[data-reflex="none"] .hall-field-text>small:not(.aim-gpu-note){display:none!important}.aim-gpu-note{display:block}.aim-gpu-note:empty{display:none}';
  document.head.append(css);
  const noteReflex = (row) => {
    const text = row.querySelector(".hall-field-text");
    if (!gpu || !text) return;
    const lines = [gpu.reflex ? "" : gpu.vendor === 0x10de ? "This card or its driver has no Reflex, so it stays off" : "Works on NVIDIA cards only, so it stays off here",
      gpu.name ? "Graphics card found: " + gpu.name : ""];
    let notes = [...text.querySelectorAll(":scope > .aim-gpu-note")];
    if (!notes.length) notes = lines.map(() => {
      const note = document.createElement("small");
      note.className = "aim-gpu-note";
      for (const a of scopeOf(row)) note.setAttribute(a, "");
      text.append(note);
      return note;
    });
    lines.forEach((line, i) => { if (notes[i].dataset.line !== line) { notes[i].dataset.line = line; notes[i].textContent = line; } });
    if (gpu.reflex) row.removeAttribute("data-reflex"); else row.dataset.reflex = "none";
  };
  const askGpu = () => window.__aimDesktop?.native?.state?.().then((s) => { if (s?.gpu) { gpu = s.gpu; sync(); } }).catch(() => {});
  askGpu();
  try { window.__aimDesktop?.native?.onEvent?.((m) => { if (m?.type === "hello" || m?.type === "gpu") askGpu(); }); } catch {}

  function sync() {
    for (const anchor of document.querySelectorAll('[data-setting="nvidiaReflex"]')) {
      if (!anchor.parentElement?.querySelector(":scope > h3.aim-native-video")) build(anchor);
      noteReflex(anchor);
    }
    for (const res of document.querySelectorAll('.hall-field[data-setting="resolution"]')) placeTop(res);
    for (const row of document.querySelectorAll(".hall-field.aim-native-video")) {
      const id = row.dataset.setting.slice("native-".length);
      const cur = JSON.stringify(value(id));
      for (const b of row.querySelectorAll("button")) {
        const on = b.dataset.value === cur;
        b.classList.toggle("is-active", on);
        b.setAttribute("aria-checked", String(on));
      }
    }
  }
  // display-mode-v1: the shell keeps its own copy; send ours once so both agree after an update.
  try { window.__aimDesktop?.display?.set(value("display")); } catch {}
  let queued = false;
  const later = () => { if (queued) return; queued = true; requestAnimationFrame(() => { queued = false; sync(); }); };
  if (window.__aimWatchPage) window.__aimWatchPage(later, { childList: true, subtree: true });
  document.addEventListener("click", () => setTimeout(sync, 30), true);
  sync();
})();
