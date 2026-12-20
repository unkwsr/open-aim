// discord-status-v1 (12 Dec 2026): Settings > General "Discord status" On/Off row under Text readability.
// Saved by the desktop shell in shell-settings.json (main.js "aim:discord:set"), applied at once by discord-status.js.
// Same row look as scope-zoom-setting.js.
// stream-window-v1 (18 Dec 2026, user): rounds play in the native engine's own window, so sharing only the menu
// window on Discord showed the menu during rounds. Since capture-mirror-v1 (19 Dec 2026) the engine also shows the
// round inside the menu window, so sharing only openVaim works (user confirmed on Discord).
(() => {
  if (window.__aimDiscordStatusSetting) return;
  window.__aimDiscordStatusSetting = true;
  const api = window.__aimDesktop?.discord;
  if (!api) return;
  let on = true;
  try { on = api.get() !== false; } catch {}

  function sync() {
    for (const anchor of document.querySelectorAll('[data-setting="textReadability"]')) {
      let row = anchor.parentElement?.querySelector(':scope > [data-setting="discordStatus"]');
      if (!row) {
        const scope = [...anchor.attributes].filter((a) => a.name.startsWith("data-v-")).map((a) => a.name);
        row = document.createElement("div");
        row.className = "hall-field hall-choice aim-discord-row"; row.dataset.setting = "discordStatus";
        row.innerHTML = '<span class="hall-field-text"><b>Discord status</b><small>Shows "Aim training" on your Discord profile with Join and Download buttons. Needs the Discord desktop app</small><small class="aim-stream-tip">Streaming on Discord? Share the openVaim window or your whole screen. Clipping in Medal: turn on screen recording. Recording in OBS: use Display Capture</small></span><div class="hall-choice-options" role="radiogroup" aria-label="Discord status"></div>';
        for (const [value, label] of [[true, "On"], [false, "Off"]]) {
          const b = document.createElement("button"); b.type = "button"; b.role = "radio"; b.dataset.discord = String(value); b.textContent = label;
          b.onclick = () => { on = value; try { api.set(value); } catch {} sync(); };
          row.lastElementChild.append(b);
        }
        for (const el of [row, ...row.querySelectorAll("*")]) for (const a of scope) el.setAttribute(a, "");
        anchor.after(row);
      }
      for (const b of row.querySelectorAll("button")) { const active = b.dataset.discord === String(on); b.classList.toggle("is-active", active); b.setAttribute("aria-checked", String(active)); }
    }
  }
  let queued = false;
  const later = () => { if (queued) return; queued = true; requestAnimationFrame(() => { queued = false; sync(); }); };
  if (window.__aimWatchPage) window.__aimWatchPage(later, { childList: true, subtree: true });
  document.addEventListener("click", () => setTimeout(sync, 30), true);
  sync();
})();
