// audio-mix-v1 (13 Dec 2026): Settings > Audio "Gun shot volume" and "Kill sound volume" under
// Master volume, saved in localStorage al-audio-mix-v1 {gun, kill} (percent, 0-200, default 100).
// The native engine reads the same key from the round's storage (host_settings.cpp).
// loudness-trims-v1: /media/loudness-trims.json (same table as native data/audio) evens out every
// skin's gun shot and kill sequence; applied to the decoded sound once, the sliders at play time.
// Web: skin folders only (media/<skin>/...); stock gun files are shared with enemy shots here.
(() => {
  if (window.__aimAudioMix) return;
  window.__aimAudioMix = true;
  const KEY = "al-audio-mix-v1";
  const clamp = (n, d) => { const v = Number(n); return Number.isFinite(v) ? Math.max(0, Math.min(200, Math.round(v))) : d; };
  const read = () => {
    try { const v = JSON.parse(localStorage.getItem(KEY) || "{}") || {}; return { gun: clamp(v.gun, 100), kill: clamp(v.kill, 100) }; }
    catch { return { gun: 100, kill: 100 }; }
  };
  let mix = read();
  const save = () => { try { localStorage.setItem(KEY, JSON.stringify(mix)); } catch {} };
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
        if (k) {
          g = this.__aimMixGain = this.context.createGain();
          g.gain.value = (k === "kill" ? mix.kill : mix.gun) / 100;
          connect.call(this, g);
        }
      }
      if (g) return connect.call(g, dest, ...rest);
    }
    return connect.call(this, dest, ...rest);
  };

  // ---- settings rows (same look as the Master volume NumberField) ----
  const ROWS = [
    ["gun", "audioGunVolume", "Gun shot volume", "Your own gun shots. Every skin's shot is evened out to the same loudness; this sets them all"],
    ["kill", "audioKillVolume", "Kill sound volume", "Kill sequence sounds (the 1st to 5th kill sounds of a skin), evened out to the same loudness"],
  ];
  const t = (s) => window.__aimLang?.t?.(s) ?? s;
  function row(key, setting, label, hint, scope) {
    const el = document.createElement("div");
    el.className = "al-number-field aim-audio-mix-row";
    el.dataset.setting = setting;
    el.dataset.focus = setting;
    el.innerHTML = `<label><span></span><b></b></label><small></small><div><input type="range" min="0" max="200" step="5"><input type="number" min="0" max="200" step="5"><small>%</small></div>`;
    el.querySelector("label span").textContent = t(label);
    el.querySelector(":scope > small").textContent = t(hint);
    const [range, num] = el.querySelectorAll("input");
    const set = (v) => { mix = { ...mix, [key]: clamp(v, mix[key]) }; save(); sync(); };
    range.oninput = () => set(range.value);
    num.onchange = () => set(num.value);
    for (const node of [el, ...el.querySelectorAll("*")]) for (const a of scope) node.setAttribute(a, "");
    return el;
  }
  function sync() {
    for (const anchor of document.querySelectorAll('.al-number-field[data-setting="volume"]')) {
      const scope = [...anchor.attributes].filter((a) => a.name.startsWith("data-v-")).map((a) => a.name);
      let last = anchor;
      for (const [key, setting, label, hint] of ROWS) {
        let el = anchor.parentElement?.querySelector(`:scope > [data-setting="${setting}"]`);
        if (!el) { el = row(key, setting, label, hint, scope); last.after(el); }
        last = el;
        const v = mix[key];
        const [range, num] = el.querySelectorAll("input");
        el.querySelector("label b").textContent = `${v} %`;
        if (document.activeElement !== range) range.value = String(v);
        if (document.activeElement !== num) num.value = String(v);
        range.style.setProperty("--fill", `${v / 2}%`);
      }
    }
  }
  let queued = false;
  const later = () => { if (queued) return; queued = true; requestAnimationFrame(() => { queued = false; sync(); }); };
  if (window.__aimWatchPage) window.__aimWatchPage(later, { childList: true, subtree: true });
  document.addEventListener("click", () => setTimeout(sync, 30), true);
  sync();
})();
