// Iso Double Tap HUD (28 Nov 2026, iso-double-tap-v1): the E slot (charge pip, kills toward the next
// charge), a shield badge while the shield is up, and the live orb count. Driven from snapshot.iso on the main window
// by aim-audio/jett.mjs observe (both launchers), like reyna-hud.mjs. Icon: TX_Sequoia_Barrier from UIData_Sequoia_E.
// DOM writes only when the shown values change (no per-frame CSS filters).
// iso-hud-bar-v1 (30 Nov 2026): the Focus time is VALORANT's own bar under the crosshair, not a number in the slot.
// FXC_Sequoia_E_ActiveHUD -> Widget_Sequoia_Element_Timer_Thin + UniversalChargeBar, in
// Widget_Ability_Element_PrimaryAbilityFeedback (screen centre +1.5, +176 of 1080; box 24 high): bar 250 x 25, 7 px inside
// padding, track white 20 %, text DOUBLE TAP under it. Fill 22FFC5; C1BAFF plus the pattern while the shield is up.
// Intro / OnShieldRefresh: box flash scale 1 -> 1.2 x 2.3 in .5 s, fade .35 s, and a white wipe, gone at .3 s.
// OnDestroy: 4 x 4 flipbook at half opacity, .5 s. OnExpire: fade .217 s. Updated 20 times a second like the game.
// Left out: the background blur (per-frame filter).
const CSS = `
.ih{--u:clamp(.6px,.052vw,1.5px);position:absolute;inset:0;pointer-events:none;font-family:Chakra Petch,Noto Sans SC,sans-serif}
.ih-slots{position:absolute;bottom:calc(22*var(--u));left:50%;display:flex;gap:calc(16*var(--u));transform:translate(-50%)}
.ih-slot{position:relative;display:flex;flex-direction:column;gap:calc(5*var(--u));align-items:center;width:calc(64*var(--u));opacity:.5}
.ih-slot.ready,.ih-slot.active{opacity:1}
.ih-ico{position:relative;display:grid;place-items:center;width:calc(64*var(--u));height:calc(64*var(--u));background:#0d0b2494;box-shadow:inset 0 0 0 max(1px,var(--u)) #b9a8ff40}
.ih-slot.ready .ih-ico{box-shadow:inset 0 0 0 max(1px,var(--u)) #c9b8ffb0}
.ih-slot.active .ih-ico{box-shadow:inset 0 0 0 calc(2*var(--u)) #d6c8ff,0 0 calc(18*var(--u)) #5a3cffbf}
.ih-ico img{width:calc(44*var(--u));height:calc(44*var(--u))}
.ih-num{position:absolute;right:calc(-1*var(--u));bottom:calc(-1*var(--u));min-width:calc(18*var(--u));padding:0 calc(3*var(--u));font-size:calc(14*var(--u));font-weight:700;line-height:calc(18*var(--u));text-align:center;color:#fff;background:#3b2a9e}
.ih-num:empty{display:none}
.ih-pips{display:flex;gap:calc(4*var(--u));height:calc(4*var(--u))}
.ih-pips i{width:calc(12*var(--u));background:#fff}
.ih-pips i.off{background:#ffffff38}
.ih-key{padding:calc(3*var(--u)) calc(7*var(--u));font-size:calc(15*var(--u));font-weight:600;line-height:1;color:#fff;background:#0d0b249e}
.ih-state{position:absolute;left:50%;bottom:calc(128*var(--u));display:flex;flex-direction:column;align-items:center;gap:calc(4*var(--u));transform:translate(-50%);font-size:calc(13*var(--u));font-weight:600;letter-spacing:.08em;color:#d6ccff;text-shadow:0 0 calc(8*var(--u)) #4b2fd0}
.ih-state b{font-size:calc(15*var(--u));color:#fff}
.ih-state span:empty{display:none}
.ih-bar{position:absolute;left:calc(50% + 1.5*var(--u));top:calc(50% + 164*var(--u));width:calc(250*var(--u));margin-left:calc(-125*var(--u));opacity:0}
.ih-box{position:relative;height:calc(25*var(--u));background:#5e5e5e40;box-shadow:inset 0 0 0 1px #ffffff59}
.ih-track{position:absolute;inset:calc(7*var(--u));background:#ffffff33;overflow:hidden}
.ih-fill{position:absolute;inset:0;background:#22ffc5;transform-origin:0 50%}
.ih-bar.shield .ih-fill{background:#c1baff}
.ih-pat{position:absolute;inset:0;overflow:hidden;visibility:hidden}
.ih-pat i{position:absolute;inset:0 -100% 0 0;background:url(/local/iso-hud/shield-bar-pattern.png) 0 40%/calc(190*var(--u)) auto;animation:ih-drift 20s linear infinite;animation-play-state:paused}
.ih-bar.shield .ih-pat{visibility:visible}
.ih-bar.shield .ih-pat i{animation-play-state:running}
@keyframes ih-drift{to{transform:translateX(calc(-190*var(--u)))}}
.ih-flash{position:absolute;inset:0;border:1px solid #fff;opacity:0}
.ih-wipe{position:absolute;left:calc(8*var(--u));right:calc(8*var(--u));top:calc(7*var(--u));height:calc(11*var(--u));background:#fff;opacity:0}
.ih-break{position:absolute;inset:0;background:url(/local/iso-hud/shield-bar-break.png) 0 0/400% 400%;opacity:0}
.ih-name{margin-top:calc(5*var(--u));font-size:calc(10.7*var(--u));font-weight:600;line-height:1.2;text-align:center;color:#fff;text-shadow:0 1px 2px #0009}
`;
const NAMES = { Mouse0: 'M1', Mouse1: 'M3', Mouse2: 'M2', Mouse3: 'M4', Mouse4: 'M5', WheelUp: 'WHL↑', WheelDown: 'WHL↓', Space: 'SPACE', ShiftLeft: 'SHIFT', ShiftRight: 'SHIFT', ControlLeft: 'CTRL', ControlRight: 'CTRL', AltLeft: 'ALT', AltRight: 'ALT', Tab: 'TAB', CapsLock: 'CAPS' };
// Iso's own key since 30 Nov 2026 (isoDoubleTap, agent-keybinds-v2); an old save without it still has Jett's E (tailwind).
function keyLabel() {
  // The save first: globalThis.__aimKeybinds is the map from when the game loaded and misses later rebinds.
  let binds = null;
  try { const saved = JSON.parse(localStorage.getItem('al-keybinds-v1') ?? 'null'); if (saved) binds = Array.isArray(saved.isoDoubleTap) ? saved.isoDoubleTap : Array.isArray(saved.tailwind) ? saved.tailwind : null; } catch {}
  binds ??= globalThis.__aimKeybinds?.isoDoubleTap ?? ['KeyE', null];
  const code = binds.find(k => typeof k === 'string');
  return code ? NAMES[code] ?? code.replace(/^Key|^Digit|^Numpad/, '') : '-';
}

export function createIsoHud() {
  if (typeof document === 'undefined' || !document.body?.appendChild) return { update() {}, hide() {}, dispose() {} };
  let root = null, els = null, last = '', label = null, labelAt = -Infinity;
  function build() {
    const style = document.createElement('style'); style.textContent = CSS; style.dataset.isoHud = '1'; document.head.appendChild(style);
    root = document.createElement('div'); root.className = 'ih'; root.setAttribute('aria-hidden', 'true'); root.style.display = 'none';
    const st = document.createElement('div'); st.className = 'ih-state';
    const shield = document.createElement('b'), orbs = document.createElement('span'); st.append(shield, orbs);
    const panel = document.createElement('div'); panel.className = 'ih-slots';
    const slot = document.createElement('div'); slot.className = 'ih-slot'; slot.title = 'Double Tap';
    const ico = document.createElement('div'); ico.className = 'ih-ico';
    const img = document.createElement('img'); img.alt = 'Double Tap'; img.src = '/local/iso-icons/double-tap.png';
    const num = document.createElement('b'); num.className = 'ih-num'; ico.append(img, num);
    const pips = document.createElement('div'); pips.className = 'ih-pips'; pips.append(document.createElement('i'));
    const key = document.createElement('div'); key.className = 'ih-key';
    slot.append(ico, pips, key); panel.append(slot);
    const el = (cls, ...kids) => { const e = document.createElement('div'); e.className = cls; e.append(...kids); return e; };
    const fill = el('ih-fill'), flash = el('ih-flash'), wipe = el('ih-wipe'), brk = el('ih-break');
    const name = el('ih-name', 'DOUBLE TAP'), box = el('ih-box', el('ih-track', fill), el('ih-pat', document.createElement('i')), flash, wipe, brk);
    const bar = el('ih-bar', box, name);
    root.append(st, panel, bar);
    els = { shield, orbs, slot, num, pip: pips.firstChild, key, bar, fill, flash, wipe, brk, name };
  }
  // Bar state: shown while Focus runs; the snapshot's shieldAt / breakAt times say which animation to play.
  let shown = false, pct = -1, shieldOn = null, shieldAt = null, breakAt = null, focusAt = null;
  const pulse = () => {
    els.flash.animate([{ opacity: 1, transform: 'scale(1,1)' }, { opacity: 0, transform: 'scale(1.14,1.91)', offset: .7 }, { opacity: 0, transform: 'scale(1.2,2.3)' }], 500);
    els.wipe.animate([{ opacity: 1 }, { opacity: 1, offset: .53 }, { opacity: 0 }], 316);
  };
  const BREAK = Array.from({ length: 16 }, (_, k) => ({ backgroundPosition: `${(k % 4) * 100 / 3}% ${(k >> 2) * 100 / 3}%`, opacity: .5, easing: 'steps(1)', offset: k / 16 }));
  BREAK.push({ ...BREAK[15], offset: 1 });
  function updateBar(s, total) {
    const on = s.focusSeconds > 0;
    if (on) {
      const p = Math.round(Math.min(1, s.focusSeconds / total) * 240) / 240;
      if (p !== pct) { pct = p; els.fill.style.transform = `scaleX(${p})`; }
      if (s.shield !== shieldOn) { shieldOn = s.shield; els.bar.classList.toggle('shield', !!shieldOn); }
      const fresh = !shown || s.focusAt !== focusAt;
      if (!shown) { shown = true; els.bar.getAnimations().forEach(a => a.cancel()); els.bar.style.opacity = '1'; }
      if (fresh) { pulse(); els.name.animate([{ transform: 'translateY(-224%)' }, { transform: 'none' }], 250); }
      else if (s.shield && s.shieldAt !== shieldAt) pulse();
      if (!fresh && s.breakAt !== breakAt && s.breakAt !== null && !s.shield) els.brk.animate(BREAK, 500);
      focusAt = s.focusAt; shieldAt = s.shieldAt; breakAt = s.breakAt;
    } else if (shown) {
      shown = false; els.bar.style.opacity = '0';
      els.bar.animate([{ opacity: 1 }, { opacity: 0 }], 217);
    }
  }
  return {
    // s: snapshot.iso, player: snapshot.player, tick: snapshot.tick.
    update(s, player, tick) {
      if (!s || (player?.health ?? 100) <= 0) { this.hide(); return; }
      if (!root) build();
      if (!root.isConnected || !root.parentElement?.matches('.al-hud')) {
        const host = [...document.querySelectorAll('.al-hud')].find(e => e.isConnected && e.getClientRects().length);
        if (!host) { root.remove(); return; }
        host.appendChild(root); last = '';
      }
      if (label === null || Math.abs(tick - labelAt) >= 32) { label = keyLabel(); labelAt = tick; }
      const focus = s.focusSeconds > 0, orbs = s.orbs?.length ?? 0;
      const state = [focus, s.shield, orbs, s.charges, s.kills, label].join('|');
      root.style.display = '';
      updateBar(s, 12); // isoTuning.focusSeconds
      if (state === last) return; last = state;
      els.slot.classList.toggle('ready', s.charges > 0 && !focus);
      els.slot.classList.toggle('active', !!focus);
      els.num.textContent = s.charges > 0 ? '' : `${s.kills}/${s.killsToRecharge}`;
      els.pip.classList.toggle('off', !(s.charges > 0));
      els.key.textContent = label;
      els.shield.textContent = s.shield ? 'SHIELD UP' : '';
      els.orbs.textContent = orbs ? `${orbs} ORB${orbs === 1 ? '' : 'S'} · SHOOT IT` : '';
    },
    hide() { if (root) { root.style.display = 'none'; shown = false; els.bar.style.opacity = '0'; } last = ''; label = null; labelAt = -Infinity; },
    dispose() { root?.remove(); document.head.querySelector('style[data-iso-hud]')?.remove(); root = null; },
  };
}
