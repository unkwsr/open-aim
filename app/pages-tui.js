(() => {
  if (window.__ptReplay) return;
  window.__ptReplay = true;
  let active = null;

  function durationOf(overlay) {
    const t = overlay.querySelector(".al-tl-time")?.textContent || "";
    const m = t.match(/\/\s*(\d+):(\d+(?:\.\d+)?)/);
    return m ? (+m[1]) * 60 + (+m[2]) : 60;
  }

  function seek(range, value) {
    range.value = String(Math.max(0, Math.min(+range.max, value)));
    range.dispatchEvent(new Event("input", { bubbles: true }));
    range.dispatchEvent(new Event("change", { bubbles: true }));
  }

  function setup(overlay) {
    if (active?.overlay === overlay) return;
    teardown();
    const range = overlay.querySelector(".al-tl-range");
    const playBtn = overlay.querySelector('.al-tl-btn[data-act="play"]');
    const bar = overlay.querySelector(".al-tl-bar");
    const head = overlay.querySelector(".al-pm-head");
    if (!range || !playBtn || !bar || !head) return;
    const replayBtn = document.createElement("button");
    replayBtn.type = "button";
    replayBtn.className = "pt-replay-btn";
    replayBtn.textContent = "replay round";
    head.append(replayBtn);
    const loopBtn = document.createElement("button");
    loopBtn.type = "button";
    loopBtn.className = "al-tl-btn pt-loop-btn";
    loopBtn.textContent = "loop";
    loopBtn.setAttribute("aria-pressed", "false");
    const speedBtn = bar.querySelector('.al-tl-btn[data-act="speed"]');
    speedBtn ? speedBtn.before(loopBtn) : bar.append(loopBtn);
    const state = { overlay, range, playBtn, replayBtn, loopBtn, raf: 0, wasPlaying: false, loop: false, keys: null };
    const playing = () => /pause/i.test(playBtn.getAttribute("aria-label") || "");
    const restart = () => { seek(range, 0); if (!playing()) playBtn.click(); };
    replayBtn.addEventListener("click", () => { if (playing()) playBtn.click(); else restart(); });
    loopBtn.addEventListener("click", () => {
      state.loop = !state.loop;
      loopBtn.setAttribute("aria-pressed", String(state.loop));
      loopBtn.classList.toggle("is-on", state.loop);
    });
    overlay.querySelectorAll(".al-tl-tick").forEach((tick) => {
      tick.addEventListener("click", () => {
        const pct = parseFloat(tick.style.left) || 0;
        seek(range, Math.round((pct / 100) * (+range.max || 1000)));
      });
    });
    state.keys = (e) => {
      const tag = (e.target?.tagName || "").toLowerCase();
      if (tag === "input" || tag === "textarea" || tag === "select" || e.ctrlKey || e.metaKey || e.altKey) return;
      const max = +range.max || 1000;
      const total = durationOf(overlay);
      const step = max / Math.max(1, total);
      if (e.code === "Space") { e.preventDefault(); playBtn.click(); }
      else if (e.key === "ArrowLeft") { e.preventDefault(); seek(range, (+range.value || 0) - step); }
      else if (e.key === "ArrowRight") { e.preventDefault(); seek(range, (+range.value || 0) + step); }
      else if (e.key.toLowerCase() === "r") { e.preventDefault(); restart(); }
    };
    window.addEventListener("keydown", state.keys);
    const tick = () => {
      if (!overlay.isConnected) { teardown(); return; }
      const max = +range.max || 1000;
      const v = +range.value || 0;
      range.style.setProperty("--pt-tl-p", ((v / max) * 100).toFixed(2) + "%");
      const p = playing();
      overlay.dataset.ptPlaying = p ? "1" : "0";
      replayBtn.textContent = p ? "pause replay" : "replay round";
      if (state.loop && state.wasPlaying && !p && v >= max - 1) {
        seek(range, 0);
        playBtn.click();
      }
      state.wasPlaying = p;
      state.raf = requestAnimationFrame(tick);
    };
    active = state;
    state.raf = requestAnimationFrame(tick);
  }

  function teardown() {
    if (!active) return;
    cancelAnimationFrame(active.raf);
    window.removeEventListener("keydown", active.keys);
    active = null;
  }

  function scan() {
    const overlay = document.querySelector(".al-result-overlay");
    if (overlay && overlay.querySelector(".al-tl-range")) setup(overlay);
    else teardown();
  }
  try { new MutationObserver(scan).observe(document.body, { childList: true, subtree: true }); } catch {}
  setInterval(scan, 700);
  scan();
})();



