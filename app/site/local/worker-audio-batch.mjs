// Preserve notification order while sharing one cross-thread delivery per task.
// audio-volley-merge-v1 (27 Nov 2026, user: hitch when 4 bots shoot at once): bot gunshots of the same gun that land
// in the same batch (= same game frame: e.g. 4 Mirror bots answering your shot on one tick) become one call at the
// nearest bot's distance, and several "you were hit" sounds in one batch become one. Before, each bot shot was its own
// message + its own audio chain on the page, and 4 identical gunshots starting on the same instant stacked to ~4x
// volume. Backup: backups/audio-volley-merge-2026-11-27.
const MERGE = new Set(['playEnemyFire', 'playHurt']);
export function createAudioBatch(deliver, enqueue = queueMicrotask) {
 let pending = [], scheduled = false;
 function flush() {
  if (!pending.length) return;
  const calls = pending;
  pending = [];
  deliver({type:'audio-batch', calls});
 }
 return {
  push(call) {
   if (call.domain === 'audio' && MERGE.has(call.method)) {
    const args = call.args ?? [];
    const same = pending.find(c => c.domain === 'audio' && c.method === call.method && (call.method === 'playHurt' || (c.args?.[1] ?? null) === (args[1] ?? null)));
    if (same) { if (call.method === 'playEnemyFire' && typeof args[0] === 'number' && !(same.args[0] <= args[0])) same.args[0] = args[0]; return; }
   }
   pending.push(call);
   if (scheduled) return;
   scheduled = true;
   enqueue(() => {scheduled = false; flush()});
  },
  flush,
 };
}
