// on-demand-content-v1: skins and maps that download when they are picked, for the page (content-store.js does the work).
//   __aimContent.map(id) / .skin(id)      { state, bytes, done, total, error }; state: installed | missing | queued |
//                                         downloading | error. Anything unknown counts as installed.
//   .download(kind, id) .cancel(kind, id) .remove(kind, id)
//   .mapReady(id, report, signal)         resolves once the map is here, downloading it first when needed
//   .label(state) / .size(bytes)          short button texts
// Event on window: "aim-content", detail { kind, id, ids, ...state }.
(() => {
  if (window.__aimContent) return;
  const api = window.__aimDesktop?.content;
  const groups = new Map(), skins = new Map();
  const HERE = Object.freeze({ state: "installed", bytes: 0, done: 0, total: 0, error: "" });
  const keep = (g) => { const key = g.kind + ":" + g.id; groups.set(key, g); if (g.kind === "skin") for (const id of g.ids) skins.set(id, key); };
  const first = api?.initial;
  for (const g of first?.groups || []) keep(g);
  const keyOf = (kind, id) => (kind === "skin" && !groups.has("skin:" + id) && skins.get(id)) || kind + ":" + id;
  const get = (kind, id) => groups.get(keyOf(kind, id)) || HERE;
  const size = (n) => n >= 1e9 ? (n / 1e9).toFixed(1) + " GB" : n >= 1e6 ? Math.round(n / 1e6) + " MB" : Math.max(1, Math.round(n / 1e3)) + " KB";
  const percent = (s) => s.total ? Math.floor(100 * s.done / s.total) : 0;
  const label = (s) => s.state === "downloading" ? `Downloading ${percent(s)}%` : s.state === "queued" ? "Waiting to download"
    : s.state === "error" ? "Try again" : s.state === "missing" ? `Download · ${size(s.bytes)}` : "";
  api?.onState((g) => { keep(g); window.dispatchEvent(new CustomEvent("aim-content", { detail: g })); });
  const download = (kind, id) => api?.download(keyOf(kind, id));
  const cancel = (kind, id) => api?.cancel(keyOf(kind, id));

  function mapReady(id, report = () => {}, signal) {
    if (get("map", id).state === "installed") return Promise.resolve();
    return new Promise((resolve, reject) => {
      const done = (end, value) => { window.removeEventListener("aim-content", check); signal?.removeEventListener("abort", abort); end(value); };
      // Leaving the loading screen does not stop the download: the map is there the next time.
      const abort = () => done(reject, new DOMException("Preparation cancelled", "AbortError"));
      const check = () => {
        const s = get("map", id);
        if (s.state === "installed") return done(resolve);
        if (s.state === "error") return done(reject, new Error(s.error || "The map could not be downloaded."));
        if (s.state === "missing") return done(reject, new Error("The map download was cancelled."));
        report(s.state === "queued" ? "Waiting to download this map" : `Downloading this map · ${size(s.done)}${s.total ? " of " + size(s.total) : ""}`, s.total ? s.done / s.total : 0);
      };
      if (signal?.aborted) return abort();
      signal?.addEventListener("abort", abort, { once: true });
      Promise.resolve(download("map", id)).then(() => {
        window.addEventListener("aim-content", check);
        if (get("map", id).state !== "missing") check(); // "missing" here = the first state is still on its way
      }, (error) => done(reject, error));
    });
  }
  window.__aimContent = {
    enabled: !!first?.enabled, map: (id) => get("map", id), skin: (id) => get("skin", id), list: (kind) => [...groups.values()].filter((g) => g.kind === kind),
    groupOf: (id) => skins.get(id)?.slice(5) || null, download, cancel, remove: (kind, id) => api?.remove(keyOf(kind, id)), skins: () => api?.skins?.(),
    mapReady, label, size, percent,
  };
})();
