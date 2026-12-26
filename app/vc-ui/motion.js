/* vc-ui motion: the nav token, skippable panel entrances, and the Settings tab content swap. Look in vc-ui/motion.css.
   - window.__vcNav.token(): bumps on every top-tab click. Async reveals (lobby scene art, Collection art decode) capture it
     and drop a stale reveal: an intro that resolves after the user moved on must not play over the next screen.
   - A click or key while a menu's entrance runs finishes it at once (skippable). Only our vcm-* animations are touched.
   - Settings tab change: .vcm-st-in goes on before Vue swaps the content, so the new rows enter and never flash in static.
   Nothing here runs during a round: listeners return at once on pointer lock / .al-training-active, and no observers. */
(() => {
  if (window.__vcMotion) return;
  window.__vcMotion = true;
  const doc = document, html = doc.documentElement;
  const off = () => !!(window.__vcChoreo?.motionOff?.(doc) || html.dataset.esUi === "performance");
  const locked = () => !!doc.pointerLockElement;

  let token = 0;
  window.__vcNav = { token: () => token };
  doc.addEventListener("click", (e) => {
    const tab = e.target.closest?.(".hall-topnav .hall-tab");
    if (tab) { token++; return; }
    const st = e.target.closest?.(".st-view .st-tab");
    if (st && !st.classList.contains("is-active")) settingsSwap(st.closest(".st-view"));
  }, true);

  // ---- Settings: content swap on a tab change
  let stTimer = 0;
  function settingsSwap(view) {
    if (!view || off() || doc.body.classList.contains("al-training-active")) return;
    const main = view.querySelector(".st-main");
    if (!main) return;
    for (const el of [main, view]) { el.classList.remove("vcm-st-in"); void el.offsetWidth; el.classList.add("vcm-st-in"); }
    clearTimeout(stTimer);
    stTimer = setTimeout(() => { main.classList.remove("vcm-st-in"); view.classList.remove("vcm-st-in"); }, 700);
    // Some tabs (Video, Crosshair) make Vue re-show the whole settings page, which restarted the page fade and the header's
    // glitch intro on a plain tab change. Those page-level intros are settled before the frame paints; only the content swaps.
    const settle = () => {
      for (const a of view.getAnimations({ subtree: true })) {
        const n = a.animationName || "", t = a.effect?.target;
        if (n && !n.startsWith("vcm-") && (t === view || t?.closest?.(".st-head")) && a.playState !== "finished") try { a.finish(); } catch {}
      }
    };
    requestAnimationFrame(() => { settle(); requestAnimationFrame(settle); });
  }

  // ---- skip: finish a running menu entrance on the first click or key
  const PANELS = ".al-buy.vc-buy-on, .al-pause-layer, .aim-agent-pick:not([hidden])";
  function skip(e) {
    if (e.repeat || locked()) return;
    for (const p of doc.querySelectorAll(PANELS)) {
      for (const a of p.getAnimations({ subtree: true })) {
        if (a.playState === "running" && /^(vcm-|ap-)/.test(a.animationName || "")) try { a.finish(); } catch {}
      }
      if (p.classList.contains("aim-agent-pick")) p.classList.remove("is-intro");
    }
  }
  addEventListener("pointerdown", skip, true);
  addEventListener("keydown", (e) => { if (e.key !== "Escape") skip(e); }, true);
})();
