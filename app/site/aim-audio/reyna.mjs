const names = ['devour-start','devour-loop','devour-end','dismiss-start','dismiss-loop','dismiss-end'];
const raw = new Map(), decoded = new WeakMap();
async function warm(context) {
  let item = decoded.get(context);
  if (!item) {
    item = Promise.all(names.map(async name => {
      if (!raw.has(name)) raw.set(name, fetch(`/aim-audio/reyna/${name}.wav`).then(r => {
        if (!r.ok) throw Error(`Reyna audio ${name}: ${r.status}`);
        return r.arrayBuffer();
      }));
      return [name, await context.decodeAudioData((await raw.get(name)).slice(0))];
    })).then(Object.fromEntries);
    decoded.set(context, item);
  }
  return item;
}
export function createReynaAudio({ ensure, settings }) {
  let lastTick = -1, loops = new Map(), active = new Set(), counts = {};
  const enabled = () => { const s = settings(); return s.enabled !== false && s.volume > 0; };
  function stop(source) { try { source.stop(); } catch {} try { source.disconnect(); } catch {} active.delete(source); }
  function clear() { for (const source of active) stop(source); loops.clear(); lastTick = -1; }
  function play(name, loop = false) {
    if (!enabled()) return;
    const audio = ensure(); if (!audio || audio.context.state === 'closed') return;
    const clips = decoded.get(audio.context);
    if (!clips) { warm(audio.context).catch(() => {}); return; }
    Promise.resolve(clips).then(buffers => {
      if (!buffers[name] || !enabled()) return;
      if (loop && loops.has(name)) return;
      const source = audio.context.createBufferSource(), gain = audio.context.createGain();
      source.buffer = buffers[name]; source.loop = loop; gain.gain.value = loop ? .18 : .42;
      source.connect(gain); gain.connect(audio.master);
      active.add(source); if (loop) loops.set(name, source);
      source.onended = () => { active.delete(source); if (loops.get(name) === source) loops.delete(name); source.disconnect(); gain.disconnect(); };
      source.start(); counts[name] = (counts[name] ?? 0) + 1;
    }).catch(() => {});
  }
  function stopLoop(name) { const source = loops.get(name); if (source) { stop(source); loops.delete(name); } }
  return {
    warm() { const audio = ensure(); return audio ? warm(audio.context) : Promise.resolve(); },
    observe(snapshot, events) {
      if (!snapshot.reyna || (snapshot.player.health ?? 100) <= 0) { clear(); return; }
      if (snapshot.tick < lastTick) clear(); lastTick = snapshot.tick;
      for (const event of events) {
        if (event.kind === 'devourStart') play('devour-start');
        if (event.kind === 'devourEnd') { stopLoop('devour-loop'); play('devour-end'); }
        if (event.kind === 'dismissStart') play('dismiss-start');
        if (event.kind === 'dismissEnd') { stopLoop('dismiss-loop'); play('dismiss-end'); }
      }
      if (snapshot.reyna.devour) play('devour-loop', true); else stopLoop('devour-loop');
      if (snapshot.reyna.dismiss) play('dismiss-loop', true); else stopLoop('dismiss-loop');
    },
    clear, dispose: clear,
    stats: () => ({ voices: active.size, loops: loops.size, played: { ...counts } }),
  };
}
