// Settings › General › Mouse: separate "Aim down sights" (rifles/SMGs/LMGs/Guardian) and
// "Sniper rifle aim" (Operator/Marshal/Outlaw/Tour de Force) hold/toggle controls, plus
// "2x zoom (toggle scope)" when Sniper rifle aim is set to Toggle.
// Saved on this PC as:
//   al-display-settings-v1.adsMode  ("toggle" | "hold")  Rifle/non-sniper ADS mode (existing row)
//   aim-sniper-ads-mode-v1          ("toggle" | "hold")  Sniper rifle aim mode (defaults to adsMode)
//   aim-scope-zoom2-v1              ("click" | "key")    2x zoom behavior in sniper toggle mode
(() => {
  if (window.__aimScopeZoomSetting) return;
  window.__aimScopeZoomSetting = true;
  const ZOOM2_KEY = "aim-scope-zoom2-v1";
  const SNIPER_KEY = "aim-sniper-ads-mode-v1";
  const readZoom2 = () => { try { return localStorage.getItem(ZOOM2_KEY) === "key" ? "key" : "click"; } catch { return "click"; } };
  const readStoredSniper = () => {
    try {
      const v = localStorage.getItem(SNIPER_KEY);
      return v === "hold" || v === "toggle" ? v : null;
    } catch { return null; }
  };
  const zoomKeyBound = () => {
    try { const s = JSON.parse(localStorage.getItem("al-keybinds-v1") ?? "null"); if (s && Array.isArray(s.adsZoom2)) return s.adsZoom2.some((k) => k !== null); } catch {}
    return Array.isArray(window.__aimKeybinds?.adsZoom2) && window.__aimKeybinds.adsZoom2.some((k) => k !== null);
  };
  // Rifle ADS mode from the game's own row: the active option's text.
  const anchorMode = (anchor) => {
    const active = anchor.querySelector(".is-active, [aria-checked=true]");
    return /hold/i.test(window.__aimLang?.sourceText?.(active) ?? active?.textContent ?? "toggle") ? "hold" : "toggle";
  };
  const readSniperMode = (anchor) => readStoredSniper() ?? anchorMode(anchor);
  const notifyWorker = (key) => {
    try { window.__aimWorkerStorageEvent ? window.__aimWorkerStorageEvent(key) : window.__aimRefreshWorkerPreferences?.(); } catch {}
  };
  const applyScopeAttrs = (root, scope) => {
    for (const el of [root, ...root.querySelectorAll("*")]) for (const a of scope) el.setAttribute(a, "");
  };

  function sync() {
    for (const anchor of document.querySelectorAll('[data-setting="adsMode"]')) {
      const scope = [...anchor.attributes].filter((a) => a.name.startsWith("data-v-")).map((a) => a.name);

      // Relabel the existing adsMode row to clarify it controls non-sniper Aim down sights.
      const titleEl = anchor.querySelector(".hall-field-text > b, .hall-field-head > b, b");
      if (titleEl && !anchor.dataset.aimSplitAds) {
        titleEl.textContent = "Aim down sights";
        const hintEl = anchor.querySelector(".hall-field-text > small, small");
        if (hintEl) hintEl.textContent = "Hold right-click to ADS on rifles, SMGs, machine guns and the Guardian, or press to toggle. Personal preference; doesn't affect shots or scores";
        for (const b of anchor.querySelectorAll("button")) {
          const src = window.__aimLang?.sourceText?.(b) ?? b.textContent ?? "";
          if (/hold/i.test(src)) b.textContent = "Hold";
          else if (/toggle/i.test(src)) b.textContent = "Toggle";
        }
        anchor.dataset.aimSplitAds = "1";
      }

      // Insert "Sniper rifle aim" right after "Aim down sights".
      let sniperRow = anchor.nextElementSibling?.matches?.(".aim-sniper-ads-row") ? anchor.nextElementSibling : null;
      if (!sniperRow) {
        sniperRow = document.createElement("div");
        sniperRow.className = "hall-field hall-choice aim-sniper-ads-row";
        sniperRow.dataset.setting = "sniperAdsMode";
        sniperRow.innerHTML = '<span class="hall-field-text"><b>Sniper rifle aim</b><small>Hold right-click to scope on the Operator, Marshal, Outlaw and Tour de Force, or press to toggle. Personal preference; doesn\'t affect shots or scores</small></span><div class="hall-choice-options" role="radiogroup" aria-label="Sniper rifle aim"></div>';
        for (const [value, label] of [["toggle", "Toggle"], ["hold", "Hold"]]) {
          const b = document.createElement("button");
          b.type = "button"; b.role = "radio"; b.dataset.sniperAds = value; b.textContent = label;
          b.onclick = () => {
            try { localStorage.setItem(SNIPER_KEY, value); } catch {}
            notifyWorker(SNIPER_KEY);
            sync();
          };
          sniperRow.lastElementChild.append(b);
        }
        applyScopeAttrs(sniperRow, scope);
        anchor.after(sniperRow);
      }
      const sniperMode = readSniperMode(anchor);
      for (const b of sniperRow.querySelectorAll("button")) {
        const on = b.dataset.sniperAds === sniperMode;
        b.classList.toggle("is-active", on);
        b.setAttribute("aria-checked", String(on));
      }

      // Keep "2x zoom (toggle scope)" directly after "Sniper rifle aim" and gated on sniper toggle mode.
      let row = sniperRow.nextElementSibling?.matches?.(".aim-zoom2-row") ? sniperRow.nextElementSibling : null;
      if (!row) {
        row = document.createElement("div");
        row.className = "hall-field hall-choice aim-zoom2-row"; row.dataset.setting = "scopeZoom2";
        row.innerHTML = '<span class="hall-field-text"><b>2x zoom (toggle scope)</b><small></small></span><div class="hall-choice-options" role="radiogroup" aria-label="2x zoom"></div>';
        for (const [value, label] of [["click", "Second click"], ["key", "2x key only"]]) {
          const b = document.createElement("button"); b.type = "button"; b.role = "radio"; b.dataset.zoom2 = value; b.textContent = label;
          b.onclick = () => {
            try { localStorage.setItem(ZOOM2_KEY, value); } catch {}
            notifyWorker(ZOOM2_KEY);
            sync();
          };
          row.lastElementChild.append(b);
        }
        applyScopeAttrs(row, scope);
        sniperRow.after(row);
      }
      row.hidden = sniperMode !== "toggle";
      const mode = readZoom2();
      for (const b of row.querySelectorAll("button")) { const on = b.dataset.zoom2 === mode; b.classList.toggle("is-active", on); b.setAttribute("aria-checked", String(on)); }
      row.querySelector("small").textContent = mode === "key"
        ? (zoomKeyBound() ? "Right-click toggles 1x on and off; 2x only with your Scope 2x zoom key (press again to leave 2x)."
                          : "Bind Scope 2x zoom in Controls first. Until then a second click still goes to 2x.")
        : "A second right-click goes to 2x (Operator), a third unscopes. The Scope 2x zoom key works too.";
    }
  }
  let queued = false;
  const later = () => { if (queued) return; queued = true; requestAnimationFrame(() => { queued = false; sync(); }); };
  if (window.__aimWatchPage) window.__aimWatchPage(later, { childList: true, subtree: true });
  document.addEventListener("click", () => setTimeout(sync, 30), true);
  sync();
})();
