// bot-tracking-blip-v2 (2 Dec 2026): BOT TRACKING on-target tick. While your crosshair is on the bot a short tick
// plays right away and then every 0.14 s; leaving the bot stops the ticks. Sound: track-blip/blip.wav (made by
// tools/make-track-blip.cjs).
// Two sides: the timing runs where the game runs (trackBlipTick, called every scoring tick from OkAdunfX.js av) and
// calls the game sound object's playTrackBlip(); that method runs where the sound runs (the page) and plays the
// buffer (playBlipSound). In Worker mode globalThis.__aimGameAudioRef is the worker's sound stand-in, which forwards
// the call to the page (worker-game-entry.mjs makeAudio); otherwise it is the game's sound object itself.
// v1 was silent in Worker mode: it played from the worker, which has no sound.
const EVERY = 0.14, GAIN = 0.45;

// ---- page side (inside the game sound object) ----
let bytes = null, buffer = null, decoding = null, ctxOf = null;
export function warmBlipSound(context) {
  if (ctxOf !== context) { ctxOf = context; buffer = null; decoding = null; }
  if (buffer) return Promise.resolve();
  bytes ??= fetch('/aim-audio/track-blip/blip.wav?v=2').then((r) => { if (!r.ok) throw Error('blip'); return r.arrayBuffer(); });
  decoding ??= bytes.then((b) => context.decodeAudioData(b.slice(0))).then((d) => { if (ctxOf === context) buffer = d; })
    .catch(() => { bytes = null; decoding = null; });
  return decoding;
}
export function playBlipSound(context, destination) {
  if (context.state === 'closed') return false;
  if (ctxOf !== context || !buffer) { warmBlipSound(context); return false; }
  const source = context.createBufferSource(), gain = context.createGain();
  source.buffer = buffer; gain.gain.value = GAIN;
  source.connect(gain); gain.connect(destination);
  source.onended = () => { try { source.disconnect(); gain.disconnect(); } catch {} };
  source.start();
  return true;
}

// ---- game side (timing) ----
let next = 0, was = false;
export function trackBlipReset() { next = 0; was = false; }
export function trackBlipWarm() { try { globalThis.__aimGameAudioRef?.warmTrackBlip?.(); } catch {} }
export function trackBlipTick(on, seconds) {
  if (!on) { was = false; return; }
  if (was && seconds < next) return;
  was = true; next = seconds + EVERY;
  try { globalThis.__aimGameAudioRef?.playTrackBlip?.(); } catch {}
}
