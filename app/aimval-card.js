// aimval-card-v1: AIMVAL card in the lobby's top right corner. It reuses the Discord dock's look and slide
// (theme-esports.css) and the player-tools.js panel. The gameplay clips come from bambooz.dev, the one address
// main.js lets the page load; offline, the card shows without video.
(() => {
  if (window.__aimvalCard) return;
  window.__aimvalCard = true;
  const SITE = "https://bambooz.dev/aimval/";
  const LOGO = '<span class="aimval-logo"><img src="/aimval/logo.svg" alt=""><img src="/aimval/wordmark.svg" alt="AIMVAL"></span>';
  const load = (key) => { try { return localStorage.getItem(key); } catch { return null; } };
  const save = (key, on) => { try { localStorage.setItem(key, on ? "1" : "0"); } catch {} };

  function openInfo() {
    const body = window.__aimTools.open("AIMVAL", ""), panel = body.closest(".es-tool");
    panel.querySelector("h2").innerHTML = LOGO;
    panel.querySelector(".es-tool-x").focus(); // Escape closes the panel only when focus is inside it
    body.innerHTML = `<div class="es-tool-list">${[
      ["Play a friend", "Host a private Duel and send the room code or invite link. No port forwarding."],
      ["Arena", "Get matched with the next player waiting for a 1v1."],
      ["Community servers", "Join a public server from the list, or run your own on Windows, Linux, Docker or a game panel. Servers use UDP port 7000."],
      ["Solo Duels", "Fight a bot that shoots back, ranked from Iron to Radiant."],
    ].map(([title, text]) => `<div class="es-tool-row"><div><b>${title}</b><span>${text}</span></div></div>`).join("")}</div>
      <p class="es-tool-note">AIMVAL is a separate free app for Windows 10 and 11. AIMVAL can share matching game files with openVaim so they are not downloaded or stored twice.</p>
      <div class="es-tool-actions"><button type="button" class="es-tool-primary">Get AIMVAL</button><button type="button" data-page="hosting/">Hosting guide</button></div>`;
    for (const button of body.querySelectorAll("[data-page]")) button.addEventListener("click", () => window.open(SITE + button.dataset.page)); // opens in the browser
    // aimval-install-v1: on Windows the desktop app downloads and opens the setup; otherwise the website.
    const get = body.querySelector(".es-tool-primary");
    let install = window.__aimDesktop?.aimval?.install;
    if (install) get.textContent = "Install AIMVAL";
    get.addEventListener("click", async () => {
      if (!install) return void window.open(SITE);
      get.disabled = true;
      get.textContent = "Downloading...";
      panel.querySelector(".es-tool-x").focus(); // a disabled button drops focus, and Escape needs it
      try {
        await install();
        get.textContent = "Setup opened";
      } catch {
        install = null;
        get.disabled = false;
        get.textContent = "Get AIMVAL";
        get.parentElement.insertAdjacentHTML("beforebegin", '<p class="es-tool-status is-bad" role="alert">AIMVAL could not be installed from here, so get it from the website.</p>');
      }
    });
  }

  async function startClips(dock) {
    const video = dock.querySelector("video"), toggle = dock.querySelector(".aimval-pause");
    let clips = [], current = 0, onScreen = false, paused = load("aimval-clip-paused") === "1";
    const sync = () => {
      toggle.classList.toggle("is-paused", paused);
      toggle.title = paused ? "Play clip" : "Pause clip";
      toggle.setAttribute("aria-label", toggle.title);
      // Nothing decodes in a round, while the card is tucked away or behind another window.
      if (!paused && onScreen && document.hasFocus()) video.play().catch(() => {}); else video.pause();
    };
    const show = () => { video.src = `${SITE}clips/${clips[current]}.mp4`; };
    video.addEventListener("ended", () => {
      if (clips.length > 1) { current = (current + 1) % clips.length; show(); }
      sync();
    });
    video.addEventListener("loadeddata", () => dock.classList.add("has-clip"), { once: true });
    toggle.addEventListener("click", () => { paused = !paused; save("aimval-clip-paused", paused); sync(); });
    new IntersectionObserver(([entry]) => { onScreen = entry.intersectionRatio >= 0.5; sync(); }, { threshold: 0.5 }).observe(dock.querySelector(".aimval-card"));
    addEventListener("focus", sync);
    addEventListener("blur", sync);
    try { clips = (await (await fetch(SITE + "clips.json")).json()).clips.filter((id) => /^[a-f0-9]{64}$/.test(id)); } catch {}
    if (clips.length) { show(); sync(); }
  }

  // The other tabs have controls in this corner, so there the card starts tucked away.
  const inLobby = () => !!document.querySelector(".hall-tabs .hall-tab")?.classList.contains("is-active");
  let followTab = null;

  function mount() {
    if (followTab) return followTab();
    if (!document.querySelector(".hall-bottombar")) return;
    const dock = document.createElement("div");
    dock.className = "es-discord-dock aimval-dock";
    dock.innerHTML = `<button type="button" class="es-discord-toggle"><img class="es-discord-toggle-icon" src="/aimval/logo.svg" alt=""><svg class="es-discord-toggle-arrow" viewBox="0 0 12 12" aria-hidden="true"><path d="M4.5 2l4 4-4 4" fill="none" stroke="currentColor" stroke-width="2"/></svg></button>
      <div class="aimval-card"><a class="es-discord-panel" href="${SITE}" aria-haspopup="dialog"><span class="aimval-clip"><video muted playsinline aria-hidden="true"></video></span>${LOGO}<strong>1v1 Duels and multiplayer support</strong><span class="es-discord-panel-action">MORE INFO <span aria-hidden="true">→</span></span></a>
      <button type="button" class="aimval-pause"><svg viewBox="0 0 24 24" aria-hidden="true" fill="currentColor"><path class="is-pause" d="M7 5h3v14H7zM14 5h3v14h-3z"/><path class="is-play" d="M8 5v14l11-7z"/></svg></button></div>`;
    const tab = dock.querySelector(".es-discord-toggle"), card = dock.querySelector(".aimval-card");
    const setCollapsed = (collapsed) => {
      dock.classList.toggle("is-collapsed", collapsed);
      card.inert = collapsed;
      tab.title = collapsed ? "Show AIMVAL" : "Hide";
      tab.setAttribute("aria-label", collapsed ? "Show AIMVAL" : "Hide AIMVAL");
      tab.setAttribute("aria-expanded", String(!collapsed));
    };
    let lobby;
    followTab = () => {
      if (lobby === inLobby()) return;
      lobby = inLobby();
      setCollapsed(!lobby || load("aimval-collapsed") === "1");
    };
    followTab();
    tab.addEventListener("click", () => {
      const collapsed = !dock.classList.contains("is-collapsed");
      setCollapsed(collapsed);
      if (lobby) save("aimval-collapsed", collapsed);
    });
    card.querySelector(".es-discord-panel").addEventListener("click", (event) => { event.preventDefault(); openInfo(); });
    document.body.appendChild(dock);
    startClips(dock);
  }
  window.__aimWatchPage(mount, { childList: true, subtree: true });
  mount();
})();
