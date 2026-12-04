// Iso Double Tap sounds (28 Nov 2026, iso-double-tap-v1), played from the sim's iso* events through jett.mjs (the one
// audio object the game creates). Files are the game's own samples (exports/auto/iso-e-audio), one per Wwise event:
//   equip            Play_Sequoia_AbilE_GridShot_Equip_Revised (cast)
//   shield-form(-hi) Play_Sequoia_AbilE_GridShot_Orb_Shield_Form (two layers)
//   shield-refresh(-hi) Play_Sequoia_AbilE_GridShot_Orb_Shield_Refresh (two layers)
//   aura             Play_Sequoia_AbilE_GridShot_Orb_Aura (Focus loop bed; first 12.6 s of the 22 s sample, faded)
//   orb-spawn-1/2    Play_Sequoia_AbilE_GridShot_Orb_Spawn (random pick)
//   orb-shot         Play_Sequoia_AbilE_Orb_Shot_Seq (you popped the orb)
//   orb-timeout      Play_Sequoia_AbilE_Orb_Timed_Out
//   shield-break(+lfe) Play_Sequoia_AbilE_Shield_Break (1P layer + LFE hit)
//   shield-timeout   Play_Sequoia_AbilE_Shield_Timeout
//   focus-end        Play_Sequoia_AbilE_GridShot_End
//   ready            Play_Sequoia_AbilE_GridShot_Ready (charge back)
// Gains are trainer choices (Wwise bus levels are not in the export).
const names = ['equip', 'shield-form', 'shield-form-hi', 'shield-refresh', 'shield-refresh-hi', 'aura', 'orb-spawn-1', 'orb-spawn-2',
  'orb-shot', 'orb-timeout', 'shield-break', 'shield-break-lfe', 'shield-timeout', 'focus-end', 'ready'];
const raw = new Map(), decoded = new WeakMap();
function warm(context) {
  let item = decoded.get(context);
  if (!item) {
    item = Promise.all(names.map(async name => {
      if (!raw.has(name)) raw.set(name, fetch(`/aim-audio/iso/${name}.wav`).then(r => {
        if (!r.ok) throw Error(`Iso audio ${name}: ${r.status}`);
        return r.arrayBuffer();
      }));
      return [name, await context.decodeAudioData((await raw.get(name)).slice(0))];
    })).then(Object.fromEntries);
    decoded.set(context, item);
  }
  return item;
}
const LEVEL = { equip: .38, 'shield-form': .4, 'shield-form-hi': .28, 'shield-refresh': .4, 'shield-refresh-hi': .28, aura: .16,
  'orb-spawn-1': .4, 'orb-spawn-2': .4, 'orb-shot': .45, 'orb-timeout': .32, 'shield-break': .5, 'shield-break-lfe': .35,
  'shield-timeout': .34, 'focus-end': .34, ready: .3 };

export function createIsoAudio({ ensure, settings }) {
  let lastTick = -1, spawnPick = 0, held = new Map(), active = new Set(), counts = {};
  const enabled = () => { const s = settings(); return s.enabled !== false && s.volume > 0; };
  function stop(source) { try { source.stop(); } catch {} try { source.disconnect(); } catch {} active.delete(source); }
  function clear() { for (const source of active) stop(source); held.clear(); lastTick = -1; }
  function play(name, key = null) {
    if (!enabled()) return;
    const audio = ensure(); if (!audio || audio.context.state === 'closed') return;
    const clips = decoded.get(audio.context);
    if (!clips) { warm(audio.context).catch(() => {}); return; }
    Promise.resolve(clips).then(buffers => {
      if (!buffers[name] || !enabled()) return;
      if (key && held.has(key)) return;
      const source = audio.context.createBufferSource(), gain = audio.context.createGain();
      source.buffer = buffers[name]; gain.gain.value = LEVEL[name] ?? .4;
      source.connect(gain); gain.connect(audio.master);
      active.add(source); if (key) held.set(key, source);
      source.onended = () => { active.delete(source); if (held.get(key) === source) held.delete(key); source.disconnect(); gain.disconnect(); };
      source.start(); counts[name] = (counts[name] ?? 0) + 1;
    }).catch(() => {});
  }
  function release(key) { const source = held.get(key); if (source) { stop(source); held.delete(key); } }
  return {
    warm() { const audio = ensure(); return audio ? warm(audio.context) : Promise.resolve(); },
    observe(snapshot, events) {
      if (!snapshot.iso || (snapshot.player?.health ?? 100) <= 0) { clear(); return; }
      if (snapshot.tick < lastTick) clear();
      lastTick = snapshot.tick;
      for (const e of events) {
        switch (e.kind) {
          case 'isoFocusStart': play('equip'); play('aura', 'aura'); break;
          case 'isoFocusRefresh': release('aura'); play('aura', 'aura'); break; // 12.6 s clip: start again with the new 12 s
          case 'isoShieldForm': play('shield-form'); play('shield-form-hi'); break;
          case 'isoShieldRefresh': play('shield-refresh'); play('shield-refresh-hi'); break;
          case 'isoOrbSpawn': play(spawnPick++ % 2 ? 'orb-spawn-2' : 'orb-spawn-1'); break;
          case 'isoOrbPop': play('orb-shot'); break;
          case 'isoOrbTimeout': play('orb-timeout'); break;
          case 'isoShieldBreak': play('shield-break'); play('shield-break-lfe'); break;
          case 'isoShieldTimeout': play('shield-timeout'); break;
          case 'isoFocusEnd': release('aura'); play('focus-end'); break;
          case 'isoRecharge': play('ready'); break;
        }
      }
      if (!(snapshot.iso.focusSeconds > 0)) release('aura');
    },
    clear, dispose: clear,
    stats: () => ({ voices: active.size, held: held.size, played: { ...counts } }),
  };
}
