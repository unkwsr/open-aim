// Reyna ability HUD (26 Nov 2026): Devour (Q) / Dismiss (E) slots (Empress removed), health with overheal, soul orbs.
// Driven from the sim snapshot's `reyna` state on the main window (called by aim-audio/jett.mjs observe, which runs
// there in both launchers, like neon-hud / chamber-hud). The old in-engine DOM HUD (reyna-display.mjs) was built
// inside the game worker's fake DOM in Worker mode, so it never showed; the worker side now draws only 3D VFX.
// Styled like the Neon/Jett slots; icons /local/reyna-icons/*.png from the UIData exports. Writes to the DOM only when
// the shown values change (no per-frame CSS filters, see memory no-per-frame-css-filters).
const CSS = `
.rh{--u:clamp(.6px,.052vw,1.5px);position:absolute;inset:0;pointer-events:none;font-family:Chakra Petch,Noto Sans SC,sans-serif}
.rh-slots{position:absolute;bottom:calc(22*var(--u));left:50%;display:flex;gap:calc(16*var(--u));transform:translate(-50%)}
.rh-slot{position:relative;display:flex;flex-direction:column;gap:calc(5*var(--u));align-items:center;width:calc(64*var(--u));opacity:.5}
.rh-slot.ready,.rh-slot.active{opacity:1}
.rh-ico{position:relative;display:grid;place-items:center;width:calc(64*var(--u));height:calc(64*var(--u));background:#140b1c94;box-shadow:inset 0 0 0 max(1px,var(--u)) #e3b8ff40}
.rh-slot.ready .rh-ico{box-shadow:inset 0 0 0 max(1px,var(--u)) #e3b8ffb0}
.rh-slot.active .rh-ico{box-shadow:inset 0 0 0 calc(2*var(--u)) #f0c4ff,0 0 calc(18*var(--u)) #a43fd8bf}
.rh-ico img{width:calc(44*var(--u));height:calc(44*var(--u))}
.rh-num{position:absolute;right:calc(-1*var(--u));bottom:calc(-1*var(--u));min-width:calc(18*var(--u));padding:0 calc(3*var(--u));font-size:calc(14*var(--u));font-weight:700;line-height:calc(18*var(--u));text-align:center;color:#fff;background:#6d2a94}
.rh-num:empty{display:none}
.rh-pips{display:flex;gap:calc(4*var(--u));height:calc(4*var(--u))}
.rh-pips i{width:calc(12*var(--u));background:#fff}
.rh-pips i.off{background:#ffffff38}
.rh-key{padding:calc(3*var(--u)) calc(7*var(--u));font-size:calc(15*var(--u));font-weight:600;line-height:1;color:#fff;background:#140b1c9e}
.rh-vitals{position:absolute;left:50%;bottom:calc(128*var(--u));display:flex;flex-direction:column;align-items:center;gap:calc(4*var(--u));transform:translate(-50%)}
.rh-hp{font-size:calc(26*var(--u));font-weight:700;line-height:1;color:#fff;text-shadow:0 0 calc(6*var(--u)) #000a}
.rh-hp b{color:#f0b8ff;text-shadow:0 0 calc(8*var(--u)) #a43fd8}
.rh-hp small{margin-left:calc(5*var(--u));font-size:calc(12*var(--u));font-weight:600;letter-spacing:.1em;color:#ffffffb0}
.rh-bar{position:relative;width:calc(200*var(--u));height:calc(5*var(--u));background:#ffffff26}
.rh-bar i{position:absolute;left:0;top:0;bottom:0;background:#fff}
.rh-bar em{position:absolute;top:0;bottom:0;background:linear-gradient(90deg,#b45ce0,#f2c2ff);box-shadow:0 0 calc(8*var(--u)) #a43fd8}
.rh-orbs{font-size:calc(13*var(--u));font-weight:600;letter-spacing:.08em;color:#ecc4ff;text-shadow:0 0 calc(8*var(--u)) #8d34c6}
.rh-orbs:empty{display:none}
`;
const SLOTS = [
  { name: 'Devour', icon: 'devour', bind: 'reynaDevour', fallback: 'KeyQ', old: 'updraft' },
  { name: 'Dismiss', icon: 'dismiss', bind: 'reynaDismiss', fallback: 'KeyE', old: 'tailwind' },
];
const NAMES = { Mouse0: 'M1', Mouse1: 'M3', Mouse2: 'M2', Mouse3: 'M4', Mouse4: 'M5', WheelUp: 'WHL↑', WheelDown: 'WHL↓', Space: 'SPACE', ShiftLeft: 'SHIFT', ShiftRight: 'SHIFT', ControlLeft: 'CTRL', ControlRight: 'CTRL', AltLeft: 'ALT', AltRight: 'ALT', Tab: 'TAB', CapsLock: 'CAPS' };
// Reyna's own keys since 30 Nov 2026 (agent-keybinds-v2); an old save without them still has her Jett keys (old).
function keyLabel(bind, fallback, old) {
  // The save first: globalThis.__aimKeybinds is the map from when the game loaded and misses later rebinds.
  let binds = null;
  try { const saved = JSON.parse(localStorage.getItem('al-keybinds-v1') ?? 'null'); if (saved) binds = Array.isArray(saved[bind]) ? saved[bind] : Array.isArray(saved[old]) ? saved[old] : null; } catch {}
  binds ??= globalThis.__aimKeybinds?.[bind] ?? [fallback, null];
  const code = binds.find(k => typeof k === 'string');
  return code ? NAMES[code] ?? code.replace(/^Key|^Digit|^Numpad/, '') : '-';
}

export function createReynaHud() {
  if (typeof document === 'undefined' || !document.body?.appendChild) return { update() {}, hide() {}, dispose() {} };
  let root = null, els = null, last = '', labels = null, labelAt = -Infinity;
  function build() {
    const style = document.createElement('style'); style.textContent = CSS; style.dataset.reynaHud = '1'; document.head.appendChild(style);
    root = document.createElement('div'); root.className = 'rh'; root.setAttribute('aria-hidden', 'true'); root.style.display = 'none';
    const vit = document.createElement('div'); vit.className = 'rh-vitals';
    const hp = document.createElement('div'); hp.className = 'rh-hp';
    const bar = document.createElement('div'); bar.className = 'rh-bar'; const hpFill = document.createElement('i'), ohFill = document.createElement('em'); bar.append(hpFill, ohFill);
    const orbs = document.createElement('div'); orbs.className = 'rh-orbs';
    vit.append(orbs, hp, bar);
    const panel = document.createElement('div'); panel.className = 'rh-slots';
    const slots = SLOTS.map(s => {
      const el = document.createElement('div'); el.className = 'rh-slot'; el.title = s.name;
      const ico = document.createElement('div'); ico.className = 'rh-ico';
      const img = document.createElement('img'); img.alt = s.name; img.src = `/local/reyna-icons/${s.icon}.png`;
      const num = document.createElement('b'); num.className = 'rh-num'; ico.append(img, num);
      const pips = document.createElement('div'); pips.className = 'rh-pips';
      const key = document.createElement('div'); key.className = 'rh-key';
      el.append(ico, pips, key); panel.appendChild(el);
      return { el, num, pips, key };
    });
    root.append(vit, panel);
    els = { hp, hpFill, ohFill, orbs, slots };
  }
  return {
    // r: snapshot.reyna, player: snapshot.player, tick: snapshot.tick.
    update(r, player, tick) {
      if (!r || (player?.health ?? 100) <= 0) { this.hide(); return; }
      if (!root) build();
      // Inside the game's HUD layer (.al-hud), like Neon's / Jett's slots.
      if (!root.isConnected || !root.parentElement?.matches('.al-hud')) {
        const host = [...document.querySelectorAll('.al-hud')].find(e => e.isConnected && e.getClientRects().length);
        if (!host) { root.remove(); return; }
        host.appendChild(root); last = '';
      }
      if (labels === null || Math.abs(tick - labelAt) >= 32) { labels = SLOTS.map(s => keyLabel(s.bind, s.fallback, s.old)); labelAt = tick; }
      const hp = Math.max(0, Math.round(r.health ?? player?.health ?? 100)), oh = Math.max(0, Math.round(r.overheal ?? 0));
      const orbs = r.orbs?.length ?? 0, soonest = orbs ? Math.min(...r.orbs.map(o => o.seconds)) : 0;
      const dismiss = r.dismiss ? r.dismiss.seconds.toFixed(1) : '';
      const state = [hp, oh, orbs, soonest.toFixed(1), r.charges, !!r.devour, dismiss, labels.join(',')].join('|');
      root.style.display = '';
      if (state === last) return; last = state;
      els.hp.innerHTML = oh > 0 ? `${hp - oh}<b>+${oh}</b><small>HP</small>` : `${hp}<small>HP</small>`;
      els.hpFill.style.width = `${Math.min(100, hp) * .6667}%`;
      els.ohFill.style.left = '66.67%'; els.ohFill.style.width = `${Math.min(50, oh) * .6667}%`;
      els.orbs.textContent = orbs ? `${orbs} SOUL ORB${orbs === 1 ? '' : 'S'} · ${soonest.toFixed(1)}s` : '';
      const ready = [r.charges > 0 && orbs > 0, orbs > 0 && !r.dismiss];
      const active = [!!r.devour, !!r.dismiss];
      els.slots.forEach((s, i) => {
        s.el.classList.toggle('ready', ready[i]); s.el.classList.toggle('active', active[i]);
        s.num.textContent = i === 0 ? '' : dismiss;
        const pips = i === 0 ? [r.charges >= 1, r.charges >= 2] : [];
        if (s.pips.childElementCount !== pips.length) s.pips.replaceChildren(...pips.map(() => document.createElement('i')));
        pips.forEach((on, k) => s.pips.children[k].classList.toggle('off', !on));
        s.key.textContent = labels[i];
      });
    },
    hide() { if (root) root.style.display = 'none'; last = ''; labels = null; labelAt = -Infinity; },
    dispose() { root?.remove(); document.head.querySelector('style[data-reyna-hud]')?.remove(); root = null; },
  };
}
