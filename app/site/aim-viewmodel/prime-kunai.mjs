// Prime Kunai effects (data: tools/import-prime-kunai.mjs -> prime-kunai-fx.{json,bin}). Marker prime-kunai-v1.
// Sets from the skin's Lv2 FXCs: "idle" (FXC_Melee_Hypebeast3_WhileEquipped_FXC, on Ro_jiont_B, shown while the knife is
// out), "equip", "attack1".."attack4", "heavy", "inspect" (started by the matching melee event / weapon equip). Each part
// appears after its Cascade start delay and fades in and out over its lifetime; trail meshes scroll their texture.
// Parts on Root / Ro_jiont_A / Ro_jiont_B follow the knife; VFX_Camera parts hang off the arms rig's VFX_Camera bone.
// Additive, unlit, static shapes: a reconstruction of the Cascade systems for this renderer.
import {
  AdditiveBlending, NormalBlending, BufferAttribute, BufferGeometry, CanvasTexture, Color, DoubleSide, Group, Mesh, MeshBasicMaterial,
  RepeatWrapping, Sprite, SpriteMaterial, SRGBColorSpace, TextureLoader
} from '/studio/vendor/three.module.js';
import { createReaverFx } from '/aim-viewmodel/reaver-fx-material.mjs';
import { createKogitsuneSim } from '/aim-viewmodel/kogitsune-sim.mjs'; /* kogitsune-v7 */

const packs = new Map();
const loadPack = stem => {
  if (!packs.has(stem)) packs.set(stem, Promise.all([
    fetch('/aim-viewmodel/' + stem + '.json').then(r => { if (!r.ok) throw Error(stem + '.json ' + r.status); return r.json(); }),
    fetch('/aim-viewmodel/' + stem + '.bin').then(r => { if (!r.ok) throw Error(stem + '.bin ' + r.status); return r.arrayBuffer(); })
  ]).catch(error => { console.warn('Prime Kunai VFX unavailable', error); packs.delete(stem); return null; }));
  return packs.get(stem);
};

function radialTexture() {
  const canvas = document.createElement('canvas');
  canvas.width = canvas.height = 64;
  const g = canvas.getContext('2d'), gradient = g.createRadialGradient(32, 32, 0, 32, 32, 32);
  gradient.addColorStop(0, 'rgba(255,255,255,1)');
  gradient.addColorStop(.3, 'rgba(255,255,255,.5)');
  gradient.addColorStop(1, 'rgba(255,255,255,0)');
  g.fillStyle = gradient;
  g.fillRect(0, 0, 64, 64);
  return new CanvasTexture(canvas);
}

// Which set a melee event starts.
// Soft mask for untextured effect meshes: bright along the middle of V, fading to the U/V edges.
function softTexture() {
  const canvas = document.createElement('canvas');
  canvas.width = canvas.height = 64;
  const g = canvas.getContext('2d'), image = g.createImageData(64, 64);
  for (let y = 0; y < 64; y++) for (let x = 0; x < 64; x++) {
    const v = Math.sin(Math.PI * (y + .5) / 64) ** 2 * Math.sin(Math.PI * (x + .5) / 64), i = (y * 64 + x) * 4;
    image.data[i] = image.data[i + 1] = image.data[i + 2] = Math.round(255 * v); image.data[i + 3] = 255;
  }
  g.putImageData(image, 0, 0);
  return new CanvasTexture(canvas);
}

// combo: light attacks per cycle (Prime Kunai 4; Phaseguard Splitter 5 via manifest.primeKunai.combo, phaseguard-splitter-v1)
export function primeKunaiSet(event, combo = 4) {
  if (!event) return null;
  if (event.inspect) return 'inspect';
  if (event.heavy) return 'heavy';
  return 'attack' + ((((event.combo ?? 0) % combo) + combo) % combo + 1);
}

export function createPrimeKunai({ gun, manifest }) {
  const spec = manifest.primeKunai;
  const bones = gun?.skeleton?.bones;
  if (!spec || !bones) return null;
  const chroma = spec.chroma ?? 'standard';
  const byName = n => bones.find(b => b.name === n);
  const knifeBones = { Root: byName('Root'), Ro_jiont_A: byName('Ro_jiont_A'), Ro_jiont_B: byName('Ro_jiont_B'), Blade_Rotate: byName('Blade_Rotate'), MasterWeapon: byName('Skeleton')?.parent ?? byName('Root') }; /* prime-karambit-v1 */
  const armBone = name => {
    let top = null;
    for (let o = gun.parent; o; o = o.parent) if (o.isBone) top = o;
    return top?.getObjectByName(name) ?? top;
  };
  const loader = new TextureLoader(), radial = radialTexture(), soft = softTexture(), textures = new Map(), geometries = new Map(), reaverFx = createReaverFx(soft), kogitsuneSim = createKogitsuneSim();
  const sets = {};
  let data = null, bin = null, disposed = false, active = null, idleOn = false, fading = [];

  const texture = file => {
    if (!file) return radial;
    if (!textures.has(file)) {
      const t = loader.load('/aim-viewmodel/' + file);
      t.colorSpace = SRGBColorSpace;
      t.wrapS = t.wrapT = RepeatWrapping;
      textures.set(file, t);
    }
    return textures.get(file);
  };
  const geometry = part => {
    if (!geometries.has(part.offset)) {
      const g = new BufferGeometry();
      g.setAttribute('position', new BufferAttribute(new Float32Array(bin, part.offset, part.verts * 3), 3));
      g.setAttribute('uv', new BufferAttribute(new Float32Array(bin, part.offset + part.verts * 12, part.verts * 2), 2));
      g.setIndex(new BufferAttribute(new Uint16Array(bin, part.offset + part.verts * 20, part.indices), 1));
      geometries.set(part.offset, g);
    }
    return geometries.get(part.offset);
  };
  const build = name => {
    if (sets[name] || !data?.sets[name]) return sets[name];
    sets[name] = data.sets[name].map((part, index, all) => {
      if (part.sim) {
        const pivot = new Group();
        pivot.position.fromArray(part.spawnOffset);
        pivot.quaternion.fromArray(part.spawnRotation);
        (part.owner === 'weapon' ? knifeBones[part.attach] ?? byName(part.attach) ?? knifeBones.Root : armBone(part.attach))?.add(pivot);
        const sim = kogitsuneSim.emitter(part, all, pivot, part.kind === 'mesh' ? geometry(part) : null, data.textures, gun);
        return { object: sim.root, pivot, part, sim, material: { opacity: 0, dispose() {} }, map: null };
      }

      const color = new Color().setRGB(...(part.color[chroma] ?? part.color.standard));
      let object, material, map = null;
      if (part.fx && part.kind === 'mesh') { material = reaverFx.material(part); object = new Mesh(geometry(part), material); }
      else if (part.kind === 'mesh') {
        map = part.texture ? texture(part.texture).clone() : part.soft ? soft : null;
        if (map && map !== soft) { map.needsUpdate = true; map.wrapS = map.wrapT = RepeatWrapping; }
        // alphaMap = the same texture (green channel): shapes stored as grey in RGB with no alpha stay shapes, not slabs
        material = new MeshBasicMaterial({ color, map, alphaMap: map, transparent: true, opacity: 0, depthWrite: false,
          blending: part.dark ? NormalBlending : AdditiveBlending, side: DoubleSide, toneMapped: false });
        object = new Mesh(geometry(part), material);
      } else {
        if (part.subUV && part.texture) { map = texture(part.texture).clone(); map.needsUpdate = true; map.repeat.set(1 / part.subUV[0], 1 / part.subUV[1]); }
        material = new SpriteMaterial({ map: map ?? texture(part.texture), alphaMap: map ?? texture(part.texture), color, transparent: true, opacity: 0, depthWrite: false,
          blending: AdditiveBlending, toneMapped: false });
        object = new Sprite(material);
        object.scale.set(part.size[0], part.size[1], 1);
      }
      object.name = (spec.object ?? 'prime-kunai-fx') + ':' + part.system + ':' + part.emitter;
      object.position.fromArray(part.position);
      if (part.scale) object.scale.fromArray(part.scale); // phaseguard-splitter-v1: Cascade start size / mesh rotation
      if (part.quat) object.quaternion.fromArray(part.quat);
      object.frustumCulled = false;
      object.visible = false;
      const pivot = new Group();
      pivot.position.fromArray(part.spawnOffset);
      pivot.quaternion.fromArray(part.spawnRotation);
      pivot.add(object);
      (part.owner === 'weapon' ? knifeBones[part.attach] ?? byName(part.attach) ?? knifeBones.Root : armBone(part.attach))?.add(pivot);
      return { object, pivot, part, material, map };
    });
    return sets[name];
  };
  loadPack(spec.fx).then(pack => { if (pack && !disposed) { [data, bin] = pack; for (const name of Object.keys(data.sets)) build(name); } });

  const hide = list => { for (const e of list ?? []) { e.object.visible = false; e.material.opacity = 0; } };
  // Plays one set at time t since its start; returns whether any part is still to come or showing.
  const play = (list, t, loop = false) => {
    let pending = false;
    for (const e of list ?? []) {
      if (e.sim) { if (e.sim.update(t, loop || e.part.loop)) pending = true; continue; }
      const life = Math.max(.001, e.part.life);
      let local = t - e.part.delay;
      if ((loop || e.part.loop) && local > life) local %= life;
      const on = local >= 0 && local <= life;
      e.object.visible = on;
      if (local < 0) pending = true;
      if (!on) continue;
      pending = true;
      const u = local / life;
      if (e.part.fx) { reaverFx.update(e.material, e.part, u, local); continue; }
      e.material.opacity = loop || e.part.loop ? .55 : Math.min(1, u / .12) * Math.min(1, (1 - u) / .35);
      if (e.part.soft) e.material.opacity *= .5; if (e.part.opacity != null) e.material.opacity *= e.part.opacity; /* reaver-karambit-v3 */
      if (e.map && e.map !== soft && e.part.trail) e.map.offset.set(0, -u);
    }
    return pending;
  };

  return {
    get active() { return active?.set ?? null; },
    update(snapshot, visible) {
      if (!data || !snapshot) return;
      const now = snapshot.seconds, events = snapshot.melee ?? [], last = events[events.length - 1];
      // while equipped: the ring glow
      if (visible) { play(sets.idle, now, true); idleOn = true; } else if (idleOn) { hide(sets.idle); idleOn = false; }
      // newest of (equip, last melee event) decides
      let start = null;
      if (snapshot.equipAt != null && now >= snapshot.equipAt) start = { at: snapshot.equipAt, set: 'equip' };
      if (last && now >= last.at && (!start || last.at >= start.at)) start = { at: last.at, set: primeKunaiSet(last, spec.combo ?? 4) };
      const shot = snapshot.shots?.[snapshot.shots.length - 1]; /* ayakashi-phantom-v1 */
      if (sets.fire && shot != null && now >= shot && (!start || shot >= start.at)) start = { at: shot, set: 'fire' };
      // reload start rounded: seconds - reloadSince is recomputed every frame and must not restart the set
      const reloadAt = snapshot.reloadSince != null && snapshot.reloadSince >= 0 ? Math.round((now - snapshot.reloadSince) * 100) / 100 : null;
      if (sets.reload && reloadAt != null && (!start || reloadAt >= start.at)) start = { at: reloadAt, set: 'reload' };
      if (!visible || !start) { for (const f of fading) hide(sets[f.set]); fading = []; if (active) { hide(sets[active.set]); active = null; } return; }
      if (active?.at !== start.at || active?.set !== start.set) { if (active) { if (active.set !== start.set && sets[active.set]?.every(e => e.sim)) fading.push(active); else hide(sets[active.set]); } fading = fading.filter(f => f.set !== start.set); active = start; }
      fading = fading.filter(f => play(sets[f.set], now - f.at) || (hide(sets[f.set]), false)); // earlier swings play out instead of vanishing
      if (!play(sets[active.set], now - active.at)) hide(sets[active.set]);
    },
    dispose() {
      disposed = true;
      for (const list of Object.values(sets)) for (const e of list ?? []) { e.pivot.removeFromParent(); e.material.dispose(); if (e.map !== soft) e.map?.dispose(); }
      for (const g of geometries.values()) g.dispose();
      for (const t of textures.values()) t.dispose();
      radial.dispose(); soft.dispose(); reaverFx.dispose(); kogitsuneSim.dispose();
    }
  };
}
