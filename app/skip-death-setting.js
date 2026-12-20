// skip-death-anim-v1 (19 Dec 2026): Settings > General > Training "Skip death animation" On/Off row under
// "Auto-restart on bot death". On = no death camera / own body death clip (player-death-cam-v2) in native rounds:
// the round goes straight to results or the auto-restart. Saved as localStorage "aim-skip-death-v1" "on"/"off";
// native-round.js sends localStorage with every round and aimval's host_settings.cpp reads it. Default off.
// Same row look as discord-status-setting.js.
(() => {
  if (window.__aimSkipDeathSetting) return;
  window.__aimSkipDeathSetting = true;
  const KEY = "aim-skip-death-v1";
  const value = () => { try { return localStorage.getItem(KEY) === "on"; } catch { return false; } };

  function sync() {
    const on = value();
    for (const anchor of document.querySelectorAll('[data-setting="autoRestartOnDeath"]')) {
      let row = anchor.parentElement?.querySelector(':scope > [data-setting="skipDeathAnimation"]');
      if (!row) {
        const scope = [...anchor.attributes].filter((a) => a.name.startsWith("data-v-")).map((a) => a.name);
        row = document.createElement("div");
        row.className = "hall-field hall-choice aim-skip-death-row"; row.dataset.setting = "skipDeathAnimation";
        row.innerHTML = '<span class="hall-field-text"><b>Skip death animation</b><small>When you die, go straight to the results or the restart without the death camera</small></span><div class="hall-choice-options" role="radiogroup" aria-label="Skip death animation"></div>';
        for (const [v, label] of [[true, "On"], [false, "Off"]]) {
          const b = document.createElement("button"); b.type = "button"; b.role = "radio"; b.dataset.skipDeath = String(v); b.textContent = label;
          b.onclick = () => { try { localStorage.setItem(KEY, v ? "on" : "off"); } catch {} sync(); };
          row.lastElementChild.append(b);
        }
        for (const el of [row, ...row.querySelectorAll("*")]) for (const a of scope) el.setAttribute(a, "");
        anchor.after(row);
      }
      for (const b of row.querySelectorAll("button")) { const active = b.dataset.skipDeath === String(on); b.classList.toggle("is-active", active); b.setAttribute("aria-checked", String(active)); }
    }
  }
  let queued = false;
  const later = () => { if (queued) return; queued = true; requestAnimationFrame(() => { queued = false; sync(); }); };
  if (window.__aimWatchPage) window.__aimWatchPage(later, { childList: true, subtree: true });
  document.addEventListener("click", () => setTimeout(sync, 30), true);
  sync();
})();
