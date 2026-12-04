// ISO ULT HUD + session (28 Nov 2026, iso-duel-v1). Main window, from aim-audio/jett.mjs observe (both launchers).
// Reads snapshot.isoDuel (CnrSARj_ rules.isoDuel): before the covers drop it counts down to the drop, then the duel's
// 13 s clock. When the sim reports a result (win / loss / timeout) it shows it and adds it to this session's record;
// the card runs duels as waves (iso-duel-v2), so the next duel starts 1.5 s later without a round restart.
// Session: wins, losses, timeouts, streak, best streak (kept in localStorage), average time from the drop to your kill.
// DOM writes only when the shown text changes (no per-frame CSS filters).
const CSS = `
.idh{--u:clamp(.6px,.052vw,1.5px);position:absolute;inset:0;pointer-events:none;font-family:Chakra Petch,Noto Sans SC,sans-serif;color:#fff}
/* iso-duel-hud-v2 (29 Nov 2026): under the score / time / hit-rate chip row (it ends ~88 px), where the wave chip
   would be; the wave chip is hidden on this card (each duel is a "wave", so WAVE 1/1 · ROUND n meant nothing) */
.al-hud[data-iso-duel]>.wh{display:none}
.idh-top{position:absolute;top:100px;left:50%;transform:translate(-50%);display:flex;flex-direction:column;align-items:center;gap:calc(4*var(--u))}
.idh-clock{font-size:calc(34*var(--u));font-weight:700;line-height:1;letter-spacing:.04em;text-shadow:0 0 calc(10*var(--u)) #3b2fd0}
.idh-label{font-size:calc(12*var(--u));font-weight:600;letter-spacing:.18em;color:#cfc4ff}
.idh-score{font-size:calc(13*var(--u));font-weight:600;letter-spacing:.08em;color:#e6e0ff;background:#0d0b2499;padding:calc(3*var(--u)) calc(10*var(--u))}
.idh-banner{position:absolute;top:38%;left:50%;transform:translate(-50%,-50%);font-size:calc(40*var(--u));font-weight:700;letter-spacing:.12em;text-shadow:0 0 calc(14*var(--u)) #000}
.idh-banner.win{color:#a6ffcf}.idh-banner.loss{color:#ff8a94}.idh-banner.timeout{color:#ffd77a}
.idh-rec{font-size:calc(12*var(--u));font-weight:600;letter-spacing:.12em;color:#ff8a94}.idh-rec:empty{display:none}
.idh-banner small{display:block;text-align:center;font-size:calc(14*var(--u));letter-spacing:.1em;color:#fff;opacity:.85}
`;
import { createIsoRunRecorder } from './iso-run-recorder.mjs'; // iso-record-v1
const BEST_KEY = 'iso-ult-best-streak';

export function createIsoDuelHud() {
  if (typeof document === 'undefined' || !document.body?.appendChild) return { update() {}, hide() {}, dispose() {} };
  let root = null, els = null, last = '', restartTimer = 0, seenResult = null;
  const recorder = createIsoRunRecorder();
  const session = { w: 0, l: 0, t: 0, streak: 0, best: Number(localStorage.getItem(BEST_KEY) || 0) || 0, kills: [] };
  function build() {
    const style = document.createElement('style'); style.textContent = CSS; style.dataset.isoDuelHud = '1'; document.head.appendChild(style);
    root = document.createElement('div'); root.className = 'idh'; root.setAttribute('aria-hidden', 'true'); root.style.display = 'none';
    const top = document.createElement('div'); top.className = 'idh-top';
    const label = document.createElement('div'); label.className = 'idh-label';
    const clock = document.createElement('div'); clock.className = 'idh-clock';
    const score = document.createElement('div'); score.className = 'idh-score';
    const rec = document.createElement('div'); rec.className = 'idh-rec';
    top.append(label, clock, score, rec);
    const banner = document.createElement('div'); banner.className = 'idh-banner';
    root.append(top, banner);
    els = { label, clock, score, banner, rec };
  }
  function restart() {
    const engine = globalThis.__aimDrillPreparation?.engine;
    if (engine && typeof engine.restart === 'function') Promise.resolve().then(() => engine.restart()).catch(() => {});
  }
  function record(kind, d) {
    if (kind === 'win') { session.w++; session.streak++; const k = (d.resultAt ?? d.t) - d.dropAt; if (k >= 0) session.kills.push(k); }
    else { if (kind === 'loss') session.l++; else session.t++; session.streak = 0; }
    if (session.streak > session.best) { session.best = session.streak; try { localStorage.setItem(BEST_KEY, String(session.best)); } catch {} }
  }
  return {
    // d: snapshot.isoDuel, events: this tick's sim events.
    update(d, events = [], player = null) {
      try { recorder.observe(d, events, player); } catch (e) { console.warn('ISO ULT recorder:', e); }
      if (!d) { this.hide(); return; }
      if (!root) build();
      if (!root.isConnected || !root.parentElement?.matches('.al-hud')) {
        const host = [...document.querySelectorAll('.al-hud')].find(e => e.isConnected && e.getClientRects().length);
        if (!host) { root.remove(); return; }
        host.appendChild(root); last = '';
      }
      root.style.display = '';
      if (root.parentElement && !root.parentElement.dataset.isoDuel) root.parentElement.dataset.isoDuel = '1';
      // a new round (clock back near 0): the previous result is done
      if (d.t < .3 && !d.result) seenResult = null;
      const ended = d.result && seenResult !== `${d.result}@${d.resultAt}`;
      if (ended) {
        seenResult = `${d.result}@${d.resultAt}`;
        record(d.result, d);
        // iso-duel-v2: no restart: the card runs duels as waves; the next one comes 1.5 s later on its own
      }
      const pre = d.t < d.dropAt;
      const label = d.result ? '' : pre ? 'COVERS DROP' : 'DUEL';
      const secs = d.result ? '' : pre ? (d.dropAt - d.t).toFixed(1) : Math.max(0, d.timeout - d.t).toFixed(1);
      const avg = session.kills.length ? (session.kills.reduce((a, b) => a + b, 0) / session.kills.length).toFixed(2) + ' s' : '–';
      const score = `W ${session.w} · L ${session.l}${session.t ? ` · T ${session.t}` : ''} · STREAK ${session.streak} · BEST ${session.best} · AVG KILL ${avg}`;
      const banner = d.result === 'win' ? ['win', 'WIN', `${Math.max(0, (d.resultAt ?? d.t) - d.dropAt).toFixed(2)} s after the drop · next duel…`]
        : d.result === 'loss' ? ['loss', 'DEAD', 'next duel…'] : d.result === 'timeout' ? ['timeout', 'TIME', 'both die at 13 s · next duel…'] : null;
      const rs = recorder.stats(), rec = d.record ? `● REC · ${rs.saved} run${rs.saved === 1 ? '' : 's'} saved${rs.failed ? ` · ${rs.failed} failed` : ''}${d.youShield ? ' · SHIELD UP' : ''}` : '';
      const state = [label, secs, score, rec, banner?.join('|')].join('#');
      if (state === last) return; last = state;
      els.label.textContent = label; els.clock.textContent = secs; els.score.textContent = score; els.rec.textContent = rec;
      els.banner.className = 'idh-banner' + (banner ? ' ' + banner[0] : '');
      els.banner.innerHTML = banner ? `${banner[1]}<small>${banner[2]}</small>` : '';
    },
    hide() { if (root) { root.style.display = 'none'; if (root.parentElement) delete root.parentElement.dataset.isoDuel; } last = ''; },
    dispose() { clearTimeout(restartTimer); root?.remove(); document.head.querySelector('style[data-iso-duel-hud]')?.remove(); root = null; },
  };
}
