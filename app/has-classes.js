// has-classes-v1 (21 Nov 2026): plain classes in place of the theme's costly :has() checks.
// A :has() high up the page (body:has(...), .al-result-overlay:has(> .al-pm) x77, ...) made Chromium restyle
// the whole page on every small HUD change during a round. On a slow CPU that took ~25 ms at a time and the
// mouse waited behind it: stable FPS, uneven camera (measured, previews/perf-check/lang-mouse.cjs CPU_SLOW=4).
// This script sets the same facts as classes; theme-esports.css reads the classes, so only the element
// whose class changes is restyled. MutationObserver callbacks run before the next paint, so no frame shows
// the old look. Classes are only written when the fact changes, so this observer does not wake itself.
(() => {
  if (window.__aimHasClasses) return;
  window.__aimHasClasses = true;
  const set = (el, name, on) => { if (el && el.classList.contains(name) !== on) el.classList.toggle(name, on); };
  let shell = null;
  function sync() {
    const body = document.body;
    if (!body) return;
    if (!shell?.isConnected) shell = document.querySelector(".al-trainer-shell");
    const active = !!shell?.classList.contains("al-session-active");
    set(body, "es-session-active", active); // was body:has(.al-trainer-shell.al-session-active)
    set(body, "es-settings-open", !active && !!document.querySelector(".st-view")); // the lobby's Settings page
    set(body, "es-loading-compact", !!document.querySelector(".aim-loading-compact:not([hidden])"));
    const overlay = shell ? shell.querySelector(".al-result-overlay") : document.querySelector(".al-result-overlay");
    set(shell, "es-has-result", !!overlay); // was .al-trainer-shell:has(.al-result-overlay)
    if (overlay) {
      let pm = null, splash = false;
      for (const child of overlay.children) {
        if (child.classList.contains("al-pm")) pm = child;
        else if (child.classList.contains("al-result-verdict-splash")) splash = true;
      }
      set(overlay, "es-has-pm", !!pm); // was .al-result-overlay:has(> .al-pm)
      set(overlay, "es-has-splash", splash); // was :has(> .al-result-verdict-splash)
      const tl = !!overlay.querySelector(".al-tl-bar:not(.is-off)");
      set(overlay, "es-tl-on", tl); // was :has(.al-tl-bar:not(.is-off))
      set(pm, "es-tl-on", !!pm?.querySelector(".al-tl-bar:not(.is-off)"));
    }
    // was :has(> .es-share) > .pw-lock (lobby only; skipped while a round runs)
    if (!active) for (const share of document.querySelectorAll(".es-share")) set(share.parentElement, "es-has-share", true);
  }
  new MutationObserver(sync).observe(document.documentElement, { childList: true, subtree: true, attributes: true, attributeFilter: ["class", "hidden"] });
  sync();
})();
