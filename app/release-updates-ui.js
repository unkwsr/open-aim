(() => {
  const api = window.__aimDesktop?.updates;
  if (!api || window.__aimReleaseUpdates) return;
  let state = null, panel = null, toast = null, dismissed = false;
  const button = (text, action) => {
    const el = document.createElement("button"); el.type = "button"; el.textContent = text; el.onclick = action; return el;
  };
  // kofi-support-v1: the project's Ko-fi page (README); window.open goes to the browser via setWindowOpenHandler (main.js).
  const KOFI = "https://ko-fi.com/openvaim";
  const KOFI_ICON = '<svg viewBox="0 0 24 24" aria-hidden="true" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M3 6.5h14v6a5 5 0 0 1-5 5H8a5 5 0 0 1-5-5z"/><path d="M17 8.5h1.5a2.5 2.5 0 0 1 0 5H17"/><path fill="currentColor" stroke="none" d="M10 14.7s-3.2-1.9-3.2-4.1a1.6 1.6 0 0 1 3.2-.9 1.6 1.6 0 0 1 3.2.9c0 2.2-3.2 4.1-3.2 4.1z"/></svg>';
  const escapeText = s => String(s).replace(/[&<>"']/g, c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]));
  const inline = s => escapeText(s).replace(/\*\*(.+?)\*\*/g, "<strong>$1</strong>").replace(/`([^`]+)`/g, "<code>$1</code>");
  // Minimal, safe Markdown: everything is escaped first, then only known tags are added.
  function renderNotes(md) {
    const out = []; let inList = false;
    const close = () => { if (inList) { out.push("</ul>"); inList = false; } };
    for (const raw of md.split(/\r?\n/)) {
      const line = raw.trim(); let m;
      if (!line) { close(); }
      else if (m = line.match(/^#{1,6}\s+(.*)/)) { close(); out.push("<h4>" + inline(m[1]) + "</h4>"); }
      else if (m = line.match(/^[-*]\s+(.*)/)) { if (!inList) { out.push("<ul>"); inList = true; } out.push("<li>" + inline(m[1]) + "</li>"); }
      else { close(); out.push("<p>" + inline(line) + "</p>"); }
    }
    close();
    return out.join("");
  }
  async function run(action) {
    try { const next = await action(); if (next?.status) receive(next); return true; }
    catch (error) { if (!panel) open(); const status = panel.querySelector("[role=status]"); status.setAttribute("data-error", ""); status.textContent = error.message; return false; }
  }
  const megabytes = n => n >= 1048576 ? (n / 1048576).toFixed(n >= 104857600 ? 0 : 1) + " MB" : Math.max(1, Math.round(n / 1024)) + " KB";
  function close() {
    if (!panel) return;
    const previous = panel.previousFocus; panel.remove(); panel = null;
    if (previous?.isConnected) previous.focus();
  }
  function open() {
    toast?.remove(); toast = null; dismissed = true;
    if (panel) return;
    panel = document.createElement("div"); panel.className = "aim-update-shade";
    panel.previousFocus = document.activeElement;
    panel.innerHTML = `<section role="dialog" aria-modal="true" aria-labelledby="aim-update-title" class="aim-update-panel">
      <header><h2 id="aim-update-title">openVaim updates</h2><button type="button" data-close aria-label="Close">×</button></header>
      <p data-version></p><p data-description></p>
      <div class="aim-update-notes" data-notes hidden></div>
      <div data-folder><label>Installation folder</label><div class="aim-update-folder"><output></output><button type="button" data-browse>Change folder…</button></div>
      <p>Your current installation is selected by default. Updating replaces the app and keeps your settings and training data.</p></div>
      <progress max="100" value="0" aria-label="Installer download progress" hidden></progress>
      <p role="status" aria-live="polite"></p><div class="aim-update-actions"></div>
    </section>`;
    panel.querySelector("[data-close]").onclick = close;
    panel.querySelector("[data-browse]").onclick = () => run(api.directory);
    panel.addEventListener("keydown", event => {
      event.stopPropagation();
      if (event.key === "Escape") { event.preventDefault(); close(); }
      if (event.key === "Tab") {
        const targets = [...panel.querySelectorAll("button:not(:disabled)")].filter(el => el.getClientRects().length);
        const first = targets[0], last = targets[targets.length - 1];
        if (event.shiftKey && document.activeElement === first) { event.preventDefault(); last.focus(); }
        else if (!event.shiftKey && document.activeElement === last) { event.preventDefault(); first.focus(); }
      }
    });
    for (const type of ["keyup", "keypress", "pointerdown"]) panel.addEventListener(type, e => e.stopPropagation());
    document.body.appendChild(panel); render(); panel.querySelector("[data-close]").focus();
    if (!state || ["idle", "latest", "error"].includes(state.status)) run(api.check);
  }
  function render() {
    if (!panel || !state) return;
    const busy = ["downloading", "installing", "checking", "checking-files"].includes(state.status);
    panel.querySelector("[data-version]").textContent = `Installed version: ${state.currentVersion}${state.release ? ` · Available: ${state.release.version}` : ""}`;
    panel.querySelector("[data-description]").textContent = state.supported
      ? "Updates come from published releases on the official open-aim GitHub repository. Installing closes the app and opens the new version."
      : "Portable and development builds can check for updates here. Download their replacement from the official releases page. In-app installation is available in the installed Windows app.";
    const notes = panel.querySelector("[data-notes]");
    const body = state.release && state.release.notes;
    notes.hidden = !body;
    if (body && notes.dataset.for !== state.release.version) { notes.dataset.for = state.release.version; notes.innerHTML = `<h3>What's new in ${escapeText(state.release.name || state.release.version)}</h3>` + renderNotes(body); }
    panel.querySelector("[data-folder]").hidden = !state.supported || !state.release;
    panel.querySelector("output").textContent = state.directory;
    panel.querySelector("[data-browse]").disabled = busy;
    const progress = panel.querySelector("progress"); progress.hidden = state.status !== "downloading" && state.status !== "checking-files"; progress.value = state.progress;
    panel.querySelector("[role=status]").toggleAttribute("data-error", !!state.error);
    panel.querySelector("[role=status]").textContent = state.error || ({ checking: "Checking GitHub…", latest: "No newer release is available.", "checking-files": `Checking installed files… ${state.progress}%`,
      // patch-updater-v1: quick updates only download the changed files
      downloading: state.updateKind === "patch" ? `Downloading changed files (${megabytes(state.downloadBytes)})… ${state.progress}%` : `Downloading and verifying installer… ${state.progress}%`,
      installing: state.updateKind === "patch" ? "Applying the update. openVaim will restart in a moment." : "Opening the installer. openVaim will close to finish updating." }[state.status] || "");
    const actions = panel.querySelector(".aim-update-actions");
    // Leave focused action buttons intact when download progress changes.
    const mode = `${state.status}:${!!state.release}:${state.supported}`;
    if (actions.dataset.mode === mode) return;
    actions.dataset.mode = mode; actions.replaceChildren();
    if (state.status === "downloading" || state.status === "checking-files") actions.append(button("Cancel download", () => run(api.cancel)));
    else if (!busy) {
      if (state.release) {
        if (state.supported) {
          const install = button("Update and restart now", () => run(api.install)); install.className = "aim-update-primary"; actions.append(install);
        }
        actions.append(button("Cancel", close)); // update-prompt-v1: no remind / skip; it asks again next launch
      }
      const support = button("Donate", () => window.open(KOFI, "_blank"));
      support.className = "aim-update-kofi"; support.title = "Support openVaim on Ko-fi"; support.insertAdjacentHTML("afterbegin", KOFI_ICON);
      actions.append(button("Check for updates", () => run(api.check)), button("View GitHub releases", () => run(api.releases)), support);
    }
  }
  function mount() {
    if (toast && !toast.isConnected) toast = null;
    // update-badge-v1: the Updates button in the lobby bar (lobby-bar.js) shows a red "!" while a newer version
    // is waiting, also after "Remind me in 7 days" (state.pendingVersion, kept by release-updates.js).
    const waiting = state?.status === "available" ? state.release?.version : state?.pendingVersion;
    document.documentElement.toggleAttribute("data-aim-update-available", !!waiting);
    const updatesButton = document.querySelector(".es-bar-updates");
    const title = waiting ? `openVaim ${waiting} is available` : "Check for updates";
    if (updatesButton && updatesButton.title !== title) updatesButton.title = title;
    if (state?.status !== "available" || dismissed || panel) { toast?.remove(); toast = null; return; }
    const lobby = document.querySelector(".hall-root");
    if (!lobby || !lobby.getClientRects().length || document.pointerLockElement ||
        document.querySelector('[role="dialog"], .hall-dialog, .es-tool-shade, .es-startup, .al-wkload, .aim-loading-compact, .al-aimlab-root')) { toast?.remove(); toast = null; return; }
    if (toast) return;
    toast = document.createElement("aside"); toast.className = "aim-update-toast"; toast.setAttribute("aria-label", "Update available");
    const text = document.createElement("p"); text.textContent = `openVaim ${state.release.version} is available.`;
    // update-prompt-v1: asked on every launch. "Update now" starts the download + install right away in the
    // installed app (the panel shows progress); portable / dev builds get the panel with the GitHub link.
    // "Cancel" hides it until the next launch; the "!" on the Updates button stays.
    const updateNow = button("Update now", () => { open(); if (state?.supported) run(api.install); });
    updateNow.className = "aim-update-primary";
    toast.append(text, updateNow, button("Cancel", () => { dismissed = true; toast?.remove(); toast = null; }));
    lobby.appendChild(toast);
  }
  function receive(next) {
    if (next.release?.version !== state?.release?.version) dismissed = false;
    state = next; render(); mount();
  }
  let scheduled = false;
  new MutationObserver(records => {
    const relevant = records.some(record => [...record.addedNodes, ...record.removedNodes].some(node => node.nodeType === 1 &&
      (node.matches('.hall-root, .sd-searchrow, .st-searchrow, [role="dialog"], .hall-dialog, .es-tool-shade, .es-startup, .al-wkload, .aim-loading-compact, .al-aimlab-root') || node.querySelector('.hall-root, .sd-searchrow, .st-searchrow'))));
    if (!relevant || scheduled) return;
    scheduled = true; setTimeout(() => { scheduled = false; mount(); }, 100);
  }).observe(document.body, { childList: true, subtree: true });
  api.onState(receive); run(api.state); mount();
  window.__aimReleaseUpdates = { open };
})();
