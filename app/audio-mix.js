// Settings > Audio: one shared native gameplay-effects slider, plus training kill feedback.
// Keep the original al-audio-mix-v1 object so existing gun values survive rollback, but
// never map that own-shot level to the world bus. Native reads world and kill as 0..100.
// The original Web controls are retained for the browser engine and its desktop fallback.
// loudness-trims-v1: /media/loudness-trims.json (same table as native data/audio) evens out every
// skin's gun shot and kill sequence; applied to the decoded sound once, the sliders at play time.
// Web: skin folders only (media/<skin>/...); stock gun files are shared with enemy shots here.
(() => {
  if (window.__aimAudioMix) return;
  window.__aimAudioMix = true;
  const KEY = "al-audio-mix-v1";
  const nativeMode = () => {
    try {
      return !!window.__aimDesktop?.native && localStorage.getItem("aim-3d-engine-v1") === "native" &&
        (!window.__aimDrillPreparation || (window.__aimNativeEngine?.engine === window.__aimDrillPreparation.engine &&
          window.__aimNativeEngine?.state?.() !== "web"));
    } catch { return false; }
  };
  const clamp = (n, d, max = 100) => {
    const v = typeof n === "number" || (typeof n === "string" && n.trim()) ? Number(n) : NaN;
    return Number.isFinite(v) ? Math.max(0, Math.min(max, Math.round(v))) : d;
  };
  const stored = () => {
    try {
      const v = JSON.parse(localStorage.getItem(KEY) || "{}");
      return v && typeof v === "object" && !Array.isArray(v) ? v : {};
    } catch { return {}; }
  };
  const read = () => {
    const v = stored();
    return { world: typeof v.world === "number" ? clamp(v.world, 100) : 100,
             gun: clamp(v.gun, 100, 200),
             kill: typeof v.kill === "number" ? clamp(v.kill, 100, nativeMode() ? 100 : 200) : 100 };
  };
  let mix = read();
  const save = (name, value) => { try { localStorage.setItem(KEY, JSON.stringify({ ...stored(), [name]: value })); } catch {} };
  window.addEventListener("storage", (e) => { if (e.key === KEY) { mix = read(); sync(); } });

  // ---- sound side ----
  let trims = null;
  const trimsReady = fetch("/media/loudness-trims.json").then((r) => (r.ok ? r.json() : null)).then((t) => { trims = t; }).catch(() => {});
  const lookup = (table, path) => {
    if (!table) return null;
    if (path in table) return table[path];
    const dir = path.slice(0, path.lastIndexOf("/") + 1);
    return dir in table ? table[dir] : null;
  };
  const kind = (path) => {
    if (path.split("/").length < 3) return null; // media/<skin>/<file> only
    const name = path.slice(path.lastIndexOf("/") + 1);
    if (/^kill\d\.(mp3|wav|ogg)$/.test(name)) return lookup(trims?.kill, path) != null ? "kill" : null;
    if (/^(fire|tail)[-\d]*\.(mp3|wav|ogg)$/.test(name)) return lookup(trims?.fire, path) != null ? "gun" : null;
    return null;
  };
  const pathOf = new WeakMap(); // ArrayBuffer -> "media/..."
  const kindOf = new WeakMap(); // AudioBuffer -> "gun" | "kill"
  const arrayBuffer = Response.prototype.arrayBuffer;
  Response.prototype.arrayBuffer = function () {
    const url = this.url;
    return arrayBuffer.call(this).then((ab) => {
      try { const p = new URL(url, location.href).pathname; if (p.startsWith("/media/")) pathOf.set(ab, p.slice(1)); } catch {}
      return ab;
    });
  };
  const decode = BaseAudioContext.prototype.decodeAudioData;
  BaseAudioContext.prototype.decodeAudioData = function (ab, ok, fail) {
    const path = ab && pathOf.get(ab);
    let done = decode.call(this, ab);
    if (path) {
      done = done.then(async (buffer) => {
        await trimsReady;
        const k = kind(path);
        if (k) {
          const t = lookup(k === "kill" ? trims.kill : trims.fire, path);
          if (t && t !== 1) for (let c = 0; c < buffer.numberOfChannels; c++) { const d = buffer.getChannelData(c); for (let i = 0; i < d.length; i++) d[i] *= t; }
          kindOf.set(buffer, k);
        }
        return buffer;
      });
    }
    if (ok || fail) done.then(ok, fail);
    return done;
  };
  const connect = AudioNode.prototype.connect;
  AudioNode.prototype.connect = function (dest, ...rest) {
    if (this instanceof AudioBufferSourceNode) {
      let g = this.__aimMixGain;
      if (!g) {
        const k = this.buffer && kindOf.get(this.buffer);
        if (k === "kill" || (k === "gun" && !nativeMode())) {
          g = this.__aimMixGain = this.context.createGain();
          g.gain.value = read()[k] / 100;
          connect.call(this, g);
        }
      }
      if (g) return connect.call(g, dest, ...rest);
    }
    return connect.call(this, dest, ...rest);
  };

  // ---- settings rows (same look as the Master volume NumberField) ----
  const WORLD = ["world", "audioWorldVolume", "Game effects volume", "All native gameplay sounds, including your and enemy shots, footsteps and weapon actions"];
  const GUN = ["gun", "audioGunVolume", "Gun shot volume", "Your own gun shots. Every skin's shot is evened out to the same loudness; this sets them all"];
  const KILL = ["kill", "audioKillVolume", "Kill sound volume", "Kill sequence sounds (the 1st to 5th kill sounds of a skin), evened out to the same loudness"];
  const t = (s) => window.__aimLang?.t?.(s) ?? s;
  function row(key, setting, label, hint, scope, limit, step) {
    const el = document.createElement("div");
    el.className = "al-number-field aim-audio-mix-row";
    el.dataset.setting = setting;
    el.dataset.focus = setting;
    el.innerHTML = `<label><span></span><b></b></label><small></small><div><input type="range" min="0" max="${limit}" step="${step}"><input type="number" min="0" max="${limit}" step="${step}"><small>%</small></div>`;
    el.querySelector("label span").textContent = t(label);
    el.querySelector(":scope > small").textContent = t(hint);
    const [range, num] = el.querySelectorAll("input");
    const set = (v) => {
      const value = clamp(v, read()[key], nativeMode() ? 100 : 200);
      save(key, value);
      mix = { ...read(), [key]: value };
      sync();
    };
    range.oninput = () => set(range.value);
    num.onchange = () => { set(num.value); num.value = String(mix[key]); };
    for (const node of [el, ...el.querySelectorAll("*")]) for (const a of scope) node.setAttribute(a, "");
    return el;
  }
  function sync() {
    const native = nativeMode(), limit = native ? 100 : 200, step = native ? 1 : 5;
    mix = read();
    for (const anchor of document.querySelectorAll('.al-number-field[data-setting="volume"]')) {
      const scope = [...anchor.attributes].filter((a) => a.name.startsWith("data-v-")).map((a) => a.name);
      let last = anchor;
      // An engine may fall back to Web while the settings page remains mounted.
      const hidden = native ? GUN : WORLD;
      anchor.parentElement?.querySelector(`:scope > [data-setting="${hidden[1]}"]`)?.remove();
      for (const [key, setting, label, hint] of [native ? WORLD : GUN, KILL]) {
        let el = anchor.parentElement?.querySelector(`:scope > [data-setting="${setting}"]`);
        if (!el) { el = row(key, setting, label, hint, scope, limit, step); last.after(el); }
        last = el;
        const v = mix[key];
        const [range, num] = el.querySelectorAll("input");
        for (const input of [range, num]) {
          if (input.max !== String(limit)) input.max = String(limit);
          if (input.step !== String(step)) input.step = String(step);
        }
        const text = (node, value) => { if (node.textContent !== value) node.textContent = value; };
        text(el.querySelector("label span"), t(label));
        text(el.querySelector(":scope > small"), t(hint));
        text(el.querySelector("label b"), String(v) + " %");
        if (document.activeElement !== range && range.value !== String(v)) range.value = String(v);
        if (document.activeElement !== num && num.value !== String(v)) num.value = String(v);
        const fill = String(v / limit * 100) + "%";
        if (range.style.getPropertyValue("--fill") !== fill) range.style.setProperty("--fill", fill);
      }
    }
  }
  let queued = false;
  const later = () => { if (queued) return; queued = true; requestAnimationFrame(() => { queued = false; sync(); }); };
  if (window.__aimWatchPage) window.__aimWatchPage(later, { childList: true, subtree: true });
  window.addEventListener("aim-3d-engine-change", sync);
  document.addEventListener("click", () => setTimeout(sync, 30), true);
  sync();
})();
