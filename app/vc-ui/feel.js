// vc-feel-r24 (22 Dec 2026): every control answers at once, and a change is a movement, never a cut.
// Most screens draw their controls anew after
// a click, so no CSS transition can ever run on them. Two helpers for all of them:
//   window.__vcMorph(host, html)  updates what is there instead of replacing it: nodes stay, transitions and images live on
//   the listeners below           press on pointerdown (seen for at least a moment), then the new state lights up and settles
// Nothing runs between clicks, and nothing at all while the mouse is captured by a round.
(() => {
  "use strict";
  if (window.__vcMorph) return;
  const still = () => document.documentElement.getAttribute("data-vc-motion") === "off" || matchMedia("(prefers-reduced-motion: reduce)").matches;

  // ---------- morph ----------
  const idOf = n => n.nodeType !== 1 ? "#" + n.nodeType : n.localName + "|" + (n.dataset.k || n.dataset.skin || n.dataset.level || n.dataset.library || n.dataset.setPick || n.dataset.quick || n.getAttribute("src") || n.classList[0] || "");
  function same(a, b) {
    if (a.nodeType === 3) { if (a.data !== b.data) a.data = b.data; return; }
    if (a.nodeType !== 1 || a.isEqualNode(b)) return;
    for (const { name } of [...a.attributes]) if (!b.hasAttribute(name)) a.removeAttribute(name);
    for (const { name, value } of b.attributes) if (a.getAttribute(name) !== value) a.setAttribute(name, value);
    kids(a, b);
  }
  function kids(host, next) {
    const left = [...host.childNodes];
    let at = host.firstChild;
    for (const b of [...next.childNodes]) {
      const id = idOf(b), i = left.findIndex(n => idOf(n) === id);
      if (i < 0) { host.insertBefore(b, at); continue; }
      const a = left.splice(i, 1)[0];
      if (a === at) at = at.nextSibling; else host.insertBefore(a, at);
      same(a, b);
    }
    for (const n of left) n.remove();
  }
  window.__vcMorph = (host, html) => {
    if (!host.firstElementChild) { host.innerHTML = html; return; }
    const t = document.createElement("template");
    t.innerHTML = html;
    kids(host, t.content);
  };

  // ---------- press ----------
  const CONTROL = "button,[role=button],[role=tab],[role=radio],[role=switch],[role=option],a[href],summary,.vc-check";
  const EASE = "cubic-bezier(.2,.9,.25,1)";
  const live = e => e && !e.disabled && !e.closest("[data-no-feel],canvas,.monaco-editor") && !document.pointerLockElement && !still();
  // the plate goes in by the same few pixels whatever its size, so a wide card does not jump
  const depth = e => 1 - Math.min(.06, 9 / Math.max(e.offsetWidth, e.offsetHeight, 1));
  let held = null;
  function release(e, to) {
    if (!held || held.gone) return;
    const h = held, wait = Math.max(0, 70 - (performance.now() - h.at));
    h.gone = true;
    setTimeout(() => {
      const t = to?.() || h.el;
      h.anim.cancel();
      if (held === h) held = null;
      if (t.isConnected) t.animate([{ scale: h.k }, { scale: 1 + (1 - h.k) * .45, offset: .55 }, { scale: 1 }], { duration: 230, easing: EASE });
    }, wait);
  }
  addEventListener("pointerdown", e => {
    const el = e.button === 0 && e.target.closest?.(CONTROL);
    if (!live(el)) return;
    held?.anim.cancel();
    const k = depth(el);
    held = { el, k, at: performance.now(), anim: el.animate([{ scale: 1 }, { scale: k }], { duration: 55, easing: "ease-out", fill: "forwards" }) };
  }, true);
  addEventListener("pointerup", () => held && requestAnimationFrame(() => release(null, held.now)), true);
  addEventListener("pointercancel", () => release(), true);
  addEventListener("dragend", () => release(), true);
  addEventListener("blur", () => release());

  // ---------- change ----------
  const baseOf = e => e.localName + "." + [...e.classList].filter(c => !/^(is-|has-)/.test(c)).join(".");
  const isOn = e => /(^|\s)(is-on|is-active|is-cur|is-equipped|is-set|on|active)(\s|$)/.test(e.className?.baseVal ?? e.className) || ["aria-selected", "aria-checked", "aria-pressed", "aria-current"].some(a => /^(true|page)$/.test(e.getAttribute(a) || ""));
  const look = e => { const s = getComputedStyle(e), r = e.getBoundingClientRect(); return { e, base: baseOf(e), on: isOn(e), text: e.textContent, bg: s.backgroundColor, color: s.color, x: r.x + r.width / 2, y: r.y + r.height / 2, w: r.width }; };
  const STAR = ".vcw-star:not(.vcw-hpl),.twh-fav:not(.twh-pl),.es-ml-tool[data-val=fav],.es-ml-fact[data-val=fav]";
  // the control that stands where the old one stood
  function heir(o) {
    if (o.e.isConnected) return o.e;
    const c = document.elementFromPoint(o.x, o.y)?.closest(CONTROL);
    return c && baseOf(c) === o.base && Math.abs(c.getBoundingClientRect().width - o.w) < Math.max(40, o.w * .5) ? c : null;
  }
  addEventListener("click", e => {
    const el = e.target.closest?.(CONTROL);
    if (!live(el) || !e.detail && !e.isTrusted) return;
    const base = baseOf(el), group = [...(el.parentElement?.children || [])].filter(c => c !== el && baseOf(c) === base).slice(0, 24);
    const before = [look(el), ...group.map(look)], pressed = held;
    let next = null;
    if (pressed) pressed.now = () => next;
    requestAnimationFrame(() => {
      next = heir(before[0]);
      for (const o of before) {
        const n = o === before[0] ? next : heir(o);
        if (!n) continue;
        const on = isOn(n), swapped = o === before[0] && n.textContent !== o.text;
        if (on === o.on && !swapped) continue;
        const s = getComputedStyle(n), flat = s.backgroundImage === "none", from = { color: o.color }, to = { color: s.color };
        if (flat) { from.backgroundColor = o.bg; to.backgroundColor = s.backgroundColor; }
        n.animate([from, to], { duration: 220, easing: "ease-out" });
        if (n.matches(".vcc-equip,.vcc-star")) continue; // the Collection's own buttons have more to show (collection.css)
        if (on && n.matches(STAR)) star(n);
        else if (on || swapped) n.animate([{ filter: "brightness(1.75)" }, { filter: "brightness(1)" }], { duration: 380, easing: "ease-out" });
        else n.animate([{ filter: "brightness(1.3)" }, { filter: "brightness(1)" }], { duration: 200, easing: "ease-out" });
      }
    });
  }, true);
  // saving a drill answers like the favorite star of the Collection: the mark jumps, gold runs over the plate
  function star(n) {
    n.classList.add("vc-saved"); setTimeout(() => n.classList.remove("vc-saved"), 760);
    n.querySelector("svg")?.animate([{ transform: "scale(.5) rotate(-24deg)" }, { transform: "scale(1.4) rotate(6deg)", offset: .5 }, { transform: "none" }], { duration: 520, easing: "cubic-bezier(.2,1.5,.4,1)" });
  }
})();
