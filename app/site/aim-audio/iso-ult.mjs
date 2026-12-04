// ISO ULT arena sounds (28 Nov 2026, iso-arena-v2), played from snapshot.isoDuel through jett.mjs (main window).
// Files: the game's own Kill Contract samples (exports/auto/iso-x-audio*, one per Wwise event):
//   ambience      Play_Sequoia_AbilX_Arena_Ambience (FXC_Sequoia_X_WhileInArena; 60 s loop, stored at half rate)
//   enter         Play_Sequoia_AbilX_Enter_Arena (FXC_Sequoia_X_ArenaIntro)
//   intro-a / -b  Play_Sequoia_AbilX_Arena_Intro (FXC_Sequoia_X_TeleportToArena)
//   match-start   Play_Sequoia_AbilX_Match_Start (FXC_Sequoia_X_MatchFoundAudio)
//   wall-form     Play_Sequoia_AbilX_Wall_Form (FXC_Sequoia_X_ArenaWallVFX)
//   near-break(-os) Play_Sequoia_AbilX_Wall_Near_Break(_OS) (FXC_Sequoia_4_WindDown_Arena_Only, 1 s before the drop)
//   wall-break    Play_Sequoia_AbilQ_Wall_Break (FXC_Sequoia_X_CoverDestroy_Arena_Only)
//   winner / loser Play_Sequoia_AbilX_Arena_Ally_Winner / _Loser (FXC_Sequoia_X_Fanfare)
//   bot-shield-form / -break (iso-bot-shield-v1): the duel bot's Double Tap shield, the game's own E samples from
//     aim-audio/iso/ (Play_Sequoia_AbilE_GridShot_Orb_Shield_Form via FXC_Sequoia_E_ShieldForming at duel start;
//     Play_Sequoia_AbilE_Shield_Break via FXC_Sequoia_E_BreakFeedbackHitter when your bullet pops it)
// Gains are trainer choices (the Wwise bus levels are not in the export).
const NAMES = ['ambience', 'enter', 'intro-a', 'intro-b', 'match-start', 'wall-form', 'near-break', 'near-break-os', 'wall-break', 'winner', 'loser', 'bot-shield-form', 'bot-shield-break', 'bot-shield-break-lfe'];
const FILE = { 'bot-shield-form': 'iso/shield-form', 'bot-shield-break': 'iso/shield-break', 'bot-shield-break-lfe': 'iso/shield-break-lfe' };
const LEVEL = { ambience: .224, /* 29 Nov: -20% (user) */ enter: .45, 'intro-a': .4, 'intro-b': .4, 'match-start': .38, 'wall-form': .35, 'near-break': .3, 'near-break-os': .4, 'wall-break': .5, winner: .45, loser: .45, 'bot-shield-form': .3, 'bot-shield-break': .55, 'bot-shield-break-lfe': .35 };
const raw = new Map(), decoded = new WeakMap();
function warm(context) {
  let item = decoded.get(context);
  if (!item) {
    item = Promise.all(NAMES.map(async (name) => {
      if (!raw.has(name)) raw.set(name, fetch(`/aim-audio/${FILE[name] ?? 'iso-ult/' + name}.wav`).then((r) => { if (!r.ok) throw Error(`ISO ULT audio ${name}: ${r.status}`); return r.arrayBuffer(); }));
      return [name, await context.decodeAudioData((await raw.get(name)).slice(0))];
    })).then(Object.fromEntries);
    decoded.set(context, item);
  }
  return item;
}

export function createIsoUltAudio({ ensure, settings }) {
  let lastT = -1, lastResult = null, lastShield = false, held = new Map(), active = new Set();
  const enabled = () => { const s = settings(); return s.enabled !== false && s.volume > 0; };
  function stop(src) { try { src.stop(); } catch {} try { src.disconnect(); } catch {} active.delete(src); }
  function release(key) { const s = held.get(key); if (s) { stop(s); held.delete(key); } }
  function clear() { for (const s of active) stop(s); held.clear(); lastT = -1; lastResult = null; lastShield = false; }
  function play(name, { key = null, loop = false, delay = 0 } = {}) {
    if (!enabled()) return;
    const audio = ensure(); if (!audio || audio.context.state === 'closed') return;
    const clips = decoded.get(audio.context);
    if (!clips) { warm(audio.context).catch(() => {}); return; }
    Promise.resolve(clips).then((b) => {
      if (!b[name] || !enabled() || (key && held.has(key))) return;
      const src = audio.context.createBufferSource(), gain = audio.context.createGain();
      src.buffer = b[name]; src.loop = loop; gain.gain.value = LEVEL[name] ?? .4;
      src.connect(gain); gain.connect(audio.master);
      active.add(src); if (key) held.set(key, src);
      src.onended = () => { active.delete(src); if (held.get(key) === src) held.delete(key); src.disconnect(); gain.disconnect(); };
      src.start(audio.context.currentTime + delay);
    }).catch(() => {});
  }
  return {
    warm() { const a = ensure(); return a ? warm(a.context) : Promise.resolve(); },
    // d: snapshot.isoDuel
    observe(d) {
      if (!d) { if (held.size || active.size) clear(); return; }
      play('ambience', { key: 'amb', loop: true });
      const t = d.t, drop = d.dropAt;
      if (lastT < 0 || t < lastT - .5) { // a new duel
        release('near'); lastResult = null;
        play('enter'); play('intro-a', { delay: .05 }); play('wall-form', { delay: .1 }); play('match-start', { delay: .35 });
        lastShield = false;
      }
      const shield = !!d.botShield;
      if (shield && !lastShield && t < 1) play('bot-shield-form', { delay: .2 });
      if (!shield && lastShield && d.live && !d.result) { play('bot-shield-break'); play('bot-shield-break-lfe'); }
      lastShield = shield;
      if (lastT < drop - 1 && t >= drop - 1) { play('near-break-os'); play('near-break', { key: 'near' }); }
      if (lastT < drop && t >= drop) { release('near'); play('wall-break'); }
      if (d.result && d.result !== lastResult) { lastResult = d.result; release('near'); play(d.result === 'win' ? 'winner' : 'loser'); }
      lastT = t;
    },
    clear, dispose: clear,
  };
}
