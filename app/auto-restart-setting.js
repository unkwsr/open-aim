// auto-restart-prestart-v1 (GitHub issue #42): shared helper + Settings > General > Training row
// for "Auto-restart on round end" (al-display-settings-v1.autoRestartOnWin).
// Both the Web engine (OkAdunfX.js) and the Native engine (native-game-bridge.mjs) already honor
// autoRestartOnWin (restarting cleared or timed-out rounds automatically while still recording runs).
// Exposing window.__aimAutoRestart lets the Match Lobby and Community Workshop drawer show a
// pre-start toggle before launching a scenario, synced live with Vue's displaySettings via StorageEvent.
(() => {
  if (window.__aimAutoRestart) return;
  const DISPLAY_KEY = "al-display-settings-v1";
  const CHANGE_EVENT = "aim-auto-restart-change";

  function readDisplay() {
    try {
      const parsed = JSON.parse(localStorage.getItem(DISPLAY_KEY) || "{}");
      return parsed && typeof parsed === "object" && !Array.isArray(parsed) ? parsed : {};
    } catch {
      return {};
    }
  }

  function get() {
    return readDisplay().autoRestartOnWin === true;
  }

  function set(next) {
    const enabled = !!next;
    const prev = readDisplay();
    if ((prev.autoRestartOnWin === true) === enabled) return enabled;
    const updated = { ...prev, autoRestartOnWin: enabled };
    const raw = JSON.stringify(updated);
    try { localStorage.setItem(DISPLAY_KEY, raw); } catch {}
    // Notify Vue's displaySettings composable (BiMsX6Xn.js listens to window "storage" for DISPLAY_KEY).
    try {
      if (typeof StorageEvent === "function") {
        window.dispatchEvent(new StorageEvent("storage", { key: DISPLAY_KEY, newValue: raw }));
      }
    } catch {}
    try { window.__aimWorkerStorageEvent?.(DISPLAY_KEY); } catch {}
    try { window.dispatchEvent(new CustomEvent(CHANGE_EVENT, { detail: { enabled } })); } catch {}
    syncSettingsRow();
    return enabled;
  }

  window.__aimAutoRestart = {
    get,
    set,
    toggle() { return set(!get()); },
    EVENT: CHANGE_EVENT,
  };

  function syncSettingsRow() {
    const on = get();
    for (const anchor of document.querySelectorAll('[data-setting="autoRestartOnDeath"]')) {
      let row = anchor.parentElement?.querySelector(':scope > [data-setting="autoRestartOnWin"]');
      if (!row) {
        const scope = [...anchor.attributes].filter((a) => a.name.startsWith("data-v-")).map((a) => a.name);
        row = document.createElement("div");
        row.className = "hall-field hall-choice aim-auto-restart-row";
        row.dataset.setting = "autoRestartOnWin";
        row.innerHTML = '<span class="hall-field-text"><b>Auto-restart on round end</b><small>Immediately start the next round when the drill is cleared or time runs out, without clicking Play again</small></span><div class="hall-choice-options" role="radiogroup" aria-label="Auto-restart on round end"></div>';
        for (const [val, label] of [[true, "On"], [false, "Off"]]) {
          const b = document.createElement("button");
          b.type = "button";
          b.role = "radio";
          b.dataset.autoRestart = String(val);
          b.textContent = label;
          b.onclick = () => set(val);
          row.lastElementChild.append(b);
        }
        for (const el of [row, ...row.querySelectorAll("*")]) for (const a of scope) el.setAttribute(a, "");
        anchor.after(row);
      }
      for (const b of row.querySelectorAll("button")) {
        const active = b.dataset.autoRestart === String(on);
        b.classList.toggle("is-active", active);
        b.setAttribute("aria-checked", String(active));
      }
    }
  }

  let queued = false;
  const later = () => { if (queued) return; queued = true; requestAnimationFrame(() => { queued = false; syncSettingsRow(); }); };
  if (window.__aimWatchPage) window.__aimWatchPage(later, { childList: true, subtree: true });
  window.addEventListener("storage", (e) => { if (!e.key || e.key === DISPLAY_KEY) { syncSettingsRow(); window.dispatchEvent(new CustomEvent(CHANGE_EVENT, { detail: { enabled: get() } })); } });
  document.addEventListener("click", () => setTimeout(syncSettingsRow, 30), true);
  syncSettingsRow();
})();
