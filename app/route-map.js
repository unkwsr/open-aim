// Two switches in Settings > Video > Smoothness, both On by default. They are read
// in OkAdunfX.js once, when a map loads: changing them mid-map does nothing until
// the next load.
//  Run analysis: Off skips crosshair analysis and the results map for the run.
//  Route on results map: Off keeps the analysis but leaves out your walked path.
// smoother fps when moving and looking around the map
(() => {
  if (window.__aimRouteMap) return;
  window.__aimRouteMap = true;

  const SWITCHES = [
    { key: "aim-run-analysis", id: "aimRunAnalysis", name: "Run analysis",
      help: "Crosshair analysis and results map. Locked in when a map loads" },
    { key: "aim-route-map", id: "aimRouteMap", name: "Route on results map",
      help: "Your walked path on results. Locked in when a map loads" },
  ];
  const current = (key) => {
    try { return localStorage.getItem(key) === "off" ? "off" : "on"; } catch { return "on"; }
  };

  function mark(row, mode) {
    for (const b of row.querySelectorAll("button")) {
      const on = b.dataset.mode === mode;
      b.classList.toggle("is-active", on);
      b.setAttribute("aria-checked", String(on));
    }
  }

  function addRow() {
    const frameMode = document.querySelector('[data-setting="frameMode"]');
    const list = frameMode ? frameMode.parentElement : null;
    if (!list) return;
    const scoped = [...frameMode.attributes].filter((a) => a.name.startsWith("data-v-")).map((a) => a.name);
    for (const { key, id, name, help } of SWITCHES) {
      if (list.querySelector(`[data-setting="${id}"]`)) continue;
      const row = document.createElement("div");
      row.className = "hall-field hall-choice";
      row.dataset.setting = id;
      for (const a of scoped) row.setAttribute(a, "");
      row.innerHTML =
        `<span class="hall-field-text"><span class="hall-field-head"><b>${name}</b>` +
        '<em class="hall-field-local" title="Saved on this PC only">This PC only</em></span>' +
        `<small>${help}</small></span>` +
        `<div class="hall-choice-options" role="radiogroup" aria-label="${name}"></div>`;
      const options = row.querySelector(".hall-choice-options");
      for (const [mode, label] of [["off", "Off"], ["on", "On"]]) {
        const b = document.createElement("button");
        b.type = "button";
        b.setAttribute("role", "radio");
        b.dataset.mode = mode;
        b.textContent = label;
        b.addEventListener("click", () => {
          try { localStorage.setItem(key, mode); } catch {}
          mark(row, mode);
        });
        options.appendChild(b);
      }
      mark(row, current(key));
      frameMode.before(row);
    }
  }

  let queued = false;
  window.__aimWatchPage(() => {
    if (queued) return;
    queued = true;
    requestAnimationFrame(() => {
      queued = false;
      addRow();
    });
  }, { childList: true, subtree: true });
  addRow();
})();
