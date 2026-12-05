// bot-ragdoll-v1 / bot-death-anims-v1 (27 Nov 2026): a killed agent bot plays VALORANT's own death reaction,
// then vanishes 0.5 s after the clip's OnDeadAndSettled mark (the body is down), leaving nothing behind.
// Setting: localStorage 'aim-bot-ragdoll-v1' = 'off' turns it off (Settings > Video > Bot ragdoll); else On.
//
// Game data (VALORANT does not ragdoll its agents; it plays these clips):
//   /Game/Characters/_Core/3P/HitReactions/BaseDeathReactions picks a montage from the hit region (head, body,
//   legs), the side the damage came from (front, rear, left, right) and the damage of the killing hit (Large
//   from 80 on a headshot, 30 on the body; legs only have Large). The 27 TP_Core_Death_*_Montage clips each
//   carry an OnDeadAndSettled notify (~1.0-1.15 s) and hide the gun (NotifyState_HideEquippable).
//   Built by tools/build-bot-death-clips.cjs -> /local/bot-death-clips.json (bot clip format, the converter
//   calibrated on the game's run clip). Loaded on first use.
//
// Used by the actor renderer (CnrSARj_.js `Uf`, patched by tools/patch-bot-ragdoll.cjs). When an actor flips
// from alive to dead (killed by a shot or knife), its model leaves the renderer's live list and plays here; the
// renderer skips that actor until it respawns, then gets the model back through `finish` (it goes to the model
// shelf: nothing is disposed or rebuilt). Not from the game files: a bot killed in the air drops to its last
// ground height with gravity while its clip plays (the game's in-air death blendspaces are not used).

export const RAGDOLL_KEY = 'aim-bot-ragdoll-v1';
export const ragdollEnabled = () => { try { return globalThis.localStorage?.getItem(RAGDOLL_KEY) !== 'off'; } catch { return true; } };

const LINGER = 0.5, MAX_LIFE = 4, GRAVITY = 9.81;
let pack = null, packLoad = null;
function loadPack() {
  if (pack || packLoad) return packLoad;
  packLoad = fetch('/local/bot-death-clips.json').then(r => { if (!r.ok) throw Error('bot-death-clips ' + r.status); return r.json(); })
    .then(p => { pack = p; return p; }).catch(error => { console.warn('Bot death clips:', error); packLoad = null; return null; });
  return packLoad;
}
export const deathPackReady = () => loadPack();

// BaseDeathReactions, Normal category (the other rows are explosions / falls / special cases)
export function pickDeathClip(p, region, dir, damage) {
  const rows = p.rules.filter(r => r.category === 'Normal' && r.region === region && r.dir === dir && p.clips[r.clip]);
  let best = null;
  for (const r of rows) if (damage >= r.minDamage && (!best || r.minDamage >= best.minDamage)) best = r;
  return (best ?? rows[0])?.clip ?? 'BodyN_Small';
}
// side the damage came from, relative to the way the bot faces (model faces +Z turned by yaw)
export function damageSide(yaw, fromX, fromZ) {
  let a = Math.atan2(fromX, fromZ) - yaw;
  a = Math.atan2(Math.sin(a), Math.cos(a));
  const d = Math.abs(a);
  return d <= Math.PI / 4 ? 'Front' : d >= Math.PI * 3 / 4 ? 'Rear' : a > 0 ? 'Left' : 'Right';
}

export function createBotRagdolls({ finish, dispose, register, pose, now = () => performance.now() / 1000 } = {}) {
  const corpses = new Map(); // actor id -> corpse
  globalThis.__aimRagdollCorpses = corpses; // read by previews/bot-ragdoll/air-probe.mjs (Node checks)
  const ground = new Map(); // actor id -> last grounded feet y
  const registered = new Set();
  const stats = globalThis.__aimRagdollStats ?? (globalThis.__aimRagdollStats = { started: 0, finished: 0, active: 0, last: null });
  if (ragdollEnabled()) loadPack();

  function clipKey(id) {
    const key = 'death' + id;
    if (!registered.has(key)) { register?.(key, pack.clips[id]); registered.add(key); }
    return key;
  }

  function start(entry, actor, snapshot, events, tickSeconds) {
    const skin = entry?.mesh?.skin;
    if (!skin || !pose || !ragdollEnabled() || actor.killedTick === undefined || !entry.wasShown || corpses.has(actor.id)) return false;
    if (snapshot.tick - actor.killedTick > 4) return false;
    if (!pack) { loadPack(); return false; } // first kill before the clips arrived: old behaviour once
    const root = entry.mesh.root, pos = entry.current ?? actor.position;
    let shot = null;
    for (const e of events ?? []) if ((e.kind === 'shot' || e.kind === 'melee') && e.hitActorId === actor.id) shot = e;
    const hits = shot ? (shot.pellets?.length ? shot.pellets.filter(p => p.hitActorId === undefined || p.hitActorId === actor.id) : [shot]) : [];
    const part = hits.some(h => h.hitPart === 'head') ? 'head' : hits.some(h => /leg|foot|knee/i.test(h.hitPart ?? '')) ? 'leg' : 'body';
    const region = part === 'head' ? 'Headshot' : part === 'leg' ? 'Legshot' : 'Normal';
    const player = snapshot.player?.position ?? { x: pos.x, z: pos.z + 1 };
    const dir = damageSide(root.rotation.y, player.x - pos.x, player.z - pos.z);
    const damage = shot && Number.isFinite(shot.damage) ? shot.damage : 999; // rifles reach the Large rows
    const id = pickDeathClip(pack, region, dir, damage), clip = pack.clips[id];
    const key = clipKey(id);
    entry.culled = false; root.visible = true;
    const guns = [];
    for (const b of [29, 55]) for (const child of skin.bones[b]?.children ?? []) if (!child.isBone && child.visible) { guns.push(child); child.visible = false; }
    const air = !!actor.behavior?.airAnim?.phase, floor = air ? (actor.razeGround ?? ground.get(actor.id) ?? pos.y) : pos.y;
    const c = { entry, actorId: actor.id, bornTick: actor.bornTick, skin, key, clip, id, t0: now(), y: pos.y, vy: 0, floor, guns,
      hold: Math.max(0, (clip.frames - 1) / clip.frames * clip.duration - 1e-4), settle: clip.settle ?? clip.duration };
    corpses.set(actor.id, c);
    stats.started++; stats.active = corpses.size; stats.last = { id: actor.id, clip: id, region, dir, damage, air };
    draw(c, 0);
    return true;
  }

  function draw(c, t) {
    const root = c.entry.mesh.root;
    if (c.y > c.floor) { // killed in the air: fall to the last ground height
      const dt = Math.min(.05, Math.max(0, t - (c.lastT ?? 0)));
      c.vy -= GRAVITY * dt; c.y = Math.max(c.floor, c.y + c.vy * dt);
      root.position.y = c.y; root.updateMatrix();
    }
    c.lastT = t;
    pose(c.entry.mesh, Math.min(t, c.hold), c.key);
  }

  function end(c, how) {
    corpses.delete(c.actorId);
    for (const g of c.guns) g.visible = true;
    const f = c.skin.__aimFade; if (f) { f.has = false; f.start = -1; } // a reused model must not fade out of the dead pose
    c.skin.posed = null;
    c.entry.mesh.root.visible = false;
    (how === 'dispose' ? dispose : finish)?.(c.entry);
    stats.finished++; stats.active = corpses.size;
  }

  return {
    // called for every snapshot actor before the renderer looks it up: true = this actor's body is dying here (skip it)
    seen(actor) {
      if (actor.alive && !actor.behavior?.airAnim?.phase) ground.set(actor.id, actor.position?.y ?? 0);
      const c = corpses.size ? corpses.get(actor.id) : undefined;
      return !!c && c.bornTick === actor.bornTick && !actor.alive;
    },
    start,
    update() {
      if (!corpses.size) return;
      const t = now();
      for (const c of [...corpses.values()]) {
        const age = t - c.t0;
        if ((age >= c.settle + LINGER && c.y <= c.floor) || age >= MAX_LIFE) { end(c, 'finish'); continue; }
        draw(c, age);
      }
    },
    clear() { for (const c of [...corpses.values()]) end(c, 'dispose'); ground.clear(); },
    get size() { return corpses.size; },
  };
}
