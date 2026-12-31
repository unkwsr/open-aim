// aim-core-v1 (22 Dec 2026): runs in the web view before the page's own scripts (electron-host.js bridgeScript() fills
// in the three marked places). Gives preload.js the few Electron calls it makes, on top of core-link.js.
(() => {
  if (window.top !== window || !/^(localhost|127\.0\.0\.1)$/.test(location.hostname) || window.__aimDesktop) return;
  (function () { /*CODEC*/ }).call(globalThis);
  const { encode, decode } = globalThis.__aimCodec;
  delete globalThis.__aimCodec;
  const TOKEN = "/*TOKEN*/";
  const waiting = new Map(), listeners = new Map(), queue = [];
  let next = 1, closed = false;

  const ws = new WebSocket(`ws://${location.host}/ipc?token=${TOKEN}`);
  const post = (message) => {
    if (closed) return false;
    const text = JSON.stringify(message);
    if (ws.readyState === 1) ws.send(text); else queue.push(text);
    return true;
  };
  ws.onopen = () => { for (const text of queue.splice(0)) ws.send(text); };
  ws.onclose = () => {
    closed = true;
    for (const { reject } of waiting.values()) reject(new Error("The game's background program stopped."));
    waiting.clear();
  };

  let lastCss = null;
  function addCss(css) {
    const style = document.createElement("style");
    style.className = "aim-injected";
    style.textContent = css;
    // Before the page's own styles, in the order given: that is where Electron's insertCSS sits.
    const head = document.head || document.documentElement;
    if (lastCss?.isConnected) lastCss.after(style); else head.prepend(style);
    lastCss = style;
  }
  async function answer(id, work) {
    try { post({ t: "exec-result", id, v: encode(await work()) }); }
    catch (err) { post({ t: "exec-result", id, error: String(err && err.message || err) }); }
  }
  ws.onmessage = ({ data }) => {
    const m = JSON.parse(data);
    if (m.t === "result") {
      const call = waiting.get(m.id);
      waiting.delete(m.id);
      if (m.error !== undefined) call?.reject(new Error(m.error)); else call?.resolve(decode(m.v));
    } else if (m.t === "event") {
      const args = decode(m.args);
      for (const fn of [...(listeners.get(m.channel) || [])]) try { fn({}, ...args); } catch (err) { console.error(err); }
    } else if (m.t === "exec") answer(m.id, () => (0, eval)(m.code));
    else if (m.t === "css") answer(m.id, () => addCss(m.css));
    else if (m.t === "go") location.assign(m.url);
  };

  const ipcRenderer = {
    invoke(channel, ...args) {
      return new Promise((resolve, reject) => {
        const id = next++, body = { t: "invoke", id, channel, args: encode(args) };
        waiting.set(id, { resolve, reject });
        if (!post(body)) { waiting.delete(id); reject(new Error("The game's background program stopped.")); }
      });
    },
    send(channel, ...args) { post({ t: "send", channel, args: encode(args) }); },
    sendSync(channel, ...args) {
      const request = new XMLHttpRequest();
      request.open("POST", "/ipc/sync", false);
      request.setRequestHeader("x-aim-token", TOKEN);
      request.send(JSON.stringify({ channel, args: encode(args) }));
      if (request.status !== 200) throw new Error(`${channel}: HTTP ${request.status}`);
      const reply = JSON.parse(request.responseText);
      if (reply.error !== undefined) throw new Error(reply.error);
      return decode(reply.v);
    },
    on(channel, fn) { if (!listeners.has(channel)) listeners.set(channel, []); listeners.get(channel).push(fn); return ipcRenderer; },
    removeListener(channel, fn) {
      const list = listeners.get(channel), i = list ? list.indexOf(fn) : -1;
      if (i >= 0) list.splice(i, 1);
      return ipcRenderer;
    },
  };
  const electron = {
    ipcRenderer,
    contextBridge: { exposeInMainWorld(name, api) { Object.defineProperty(window, name, { value: api, enumerable: true }); } },
    webFrame: { executeJavaScript: (code) => Promise.resolve((0, eval)(code)) },
  };

  post({ t: "hello", url: location.href });
  const whenReady = () => post({ t: "dom-ready" });
  if (document.readyState === "loading") document.addEventListener("DOMContentLoaded", whenReady, { once: true }); else whenReady();
  if (document.readyState === "complete") post({ t: "loaded" }); else window.addEventListener("load", () => post({ t: "loaded" }), { once: true });

  // F11 / F12 (before-input-event in main.js), before any page handler.
  window.addEventListener("keydown", (e) => {
    if (e.key !== "F11" && e.key !== "F12") return;
    e.preventDefault(); e.stopImmediatePropagation();
    post({ t: "key", key: e.key, control: e.ctrlKey, shift: e.shiftKey, alt: e.altKey });
  }, true);
  // New windows and links to other sites (setWindowOpenHandler / will-navigate in main.js).
  window.open = (url) => { post({ t: "open", url: new URL(url || "about:blank", location.href).href }); return null; };
  const onLink = (e) => {
    const a = e.composedPath().find((n) => n instanceof HTMLAnchorElement && n.href);
    if (e.defaultPrevented || !a || a.hasAttribute("download") || e.button > 1 || !/^https?:$/.test(a.protocol)) return;
    const apart = e.button === 1 || e.ctrlKey || e.shiftKey || (a.target && !/^_(self|top|parent)$/i.test(a.target));
    if (!apart && a.origin === location.origin) return;
    e.preventDefault();
    post({ t: apart ? "open" : "leave", url: a.href });
  };
  window.addEventListener("click", onLink);
  window.addEventListener("auxclick", onLink);

  const preload = location.pathname === "/__setup" ? function (require) { /*SETUP_PRELOAD*/
  } : function (require) { /*PRELOAD*/
  };
  preload((name) => { if (name === "electron") return electron; throw new Error(`Cannot find module '${name}'`); });
})();
