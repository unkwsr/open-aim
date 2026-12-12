// native-video-v1 (9 Dec 2026): Settings > Video "Native engine" rows under Shadows, for rounds played in
// aimval.exe (Video > 3D engine Native). Saved on this PC as localStorage "aim-native-video-v1" (JSON, only the
// rows the player changed); native-round.js sends localStorage with every round and aimval's
// host_settings.cpp applies it over its own settings. Same row look as scope-zoom-setting.js.
(() => {
  if (window.__aimNativeVideoSetting) return;
  window.__aimNativeVideoSetting = true;
  const KEY = "aim-native-video-v1";
  // Defaults = aimval's own (game/services/player_settings.hpp); aa follows the Anti-aliasing row until set here.
  const legacyAa = () => { try { const v = localStorage.getItem("aim-anti-aliasing-v1"); return v === "msaa" ? 3 : v === "smaa" ? 1 : 0; } catch { return 0; } };
  const read = () => { try { const v = JSON.parse(localStorage.getItem(KEY) ?? "{}"); return v && typeof v === "object" ? v : {}; } catch { return {}; } };
  const value = (id) => { const s = read(); if (id in s) return s[id]; return id === "aa" ? legacyAa() : ROWS.find((r) => r.id === id).def; };
  const write = (id, v) => {
    const s = read(); s[id] = v;
    try { localStorage.setItem(KEY, JSON.stringify(s)); } catch {}
    try { window.__aimWorkerStorageEvent ? window.__aimWorkerStorageEvent(KEY) : window.__aimRefreshWorkerPreferences?.(); } catch {}
    sync();
  };
  const onOff = [[true, "On"], [false, "Off"]];
  const ROWS = [
    { id: "aa", label: "Anti-aliasing", hint: "Edge smoothing in the native engine. MSAA 4x is the smoothest and costs the most", def: 0, options: [[0, "None"], [1, "FXAA"], [2, "MSAA 2x"], [3, "MSAA 4x"]] },
    { id: "af", label: "Anisotropic filtering", hint: "Keeps floor and wall textures sharp at a glancing angle", def: 1, options: [[1, "Off"], [2, "2x"], [4, "4x"], [8, "8x"], [16, "16x"]] },
    { id: "sunShadows", label: "Sun shadows", hint: "Map shadows from the sun", def: true, options: onOff },
    { id: "cascades", label: "Cascaded sun shadows", hint: "Sharper sun shadows near you", def: true, options: onOff },
    { id: "ssao", label: "Ambient occlusion", hint: "Soft contact shadows in corners and under objects", def: true, options: onOff },
    { id: "mapVfx", label: "Map effects", hint: "Animated map effects such as water, fans and screens", def: true, options: onOff },
    { id: "agentShadows", label: "Agent shadows", hint: "A soft shadow under each bot", def: 1, options: [[0, "Off"], [1, "Blob"]] },
    { id: "valorantLighting", label: "VALORANT lighting", hint: "VALORANT-style map and gun lighting", def: false, options: onOff },
  ];

  function build(anchor) {
    const scope = [...anchor.attributes].filter((a) => a.name.startsWith("data-v-")).map((a) => a.name);
    const nodes = [];
    const head = document.createElement("h3");
    head.className = "hall-dialog-section aim-native-video";
    head.textContent = "Native engine";
    nodes.push(head);
    for (const r of ROWS) {
      const row = document.createElement("div");
      row.className = "hall-field hall-choice aim-native-video";
      row.dataset.setting = "native-" + r.id;
      row.innerHTML = '<span class="hall-field-text"><b></b><small></small></span><div class="hall-choice-options" role="radiogroup"></div>';
      row.querySelector("b").textContent = r.label;
      row.querySelector("small").textContent = r.hint + ". Native rounds only";
      row.lastElementChild.setAttribute("aria-label", r.label);
      for (const [v, label] of r.options) {
        const b = document.createElement("button");
        b.type = "button"; b.role = "radio"; b.textContent = label; b.dataset.value = JSON.stringify(v);
        b.onclick = () => write(r.id, v);
        row.lastElementChild.append(b);
      }
      nodes.push(row);
    }
    for (const n of nodes) for (const el of [n, ...n.querySelectorAll("*")]) for (const a of scope) el.setAttribute(a, "");
    let at = anchor;
    for (const n of nodes) { at.after(n); at = n; }
  }

  function sync() {
    for (const anchor of document.querySelectorAll('[data-setting="shadows"]')) {
      if (!anchor.parentElement?.querySelector(":scope > .aim-native-video")) build(anchor);
    }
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
  let queued = false;
  const later = () => { if (queued) return; queued = true; requestAnimationFrame(() => { queued = false; sync(); }); };
  if (window.__aimWatchPage) window.__aimWatchPage(later, { childList: true, subtree: true });
  document.addEventListener("click", () => setTimeout(sync, 30), true);
  sync();
})();
