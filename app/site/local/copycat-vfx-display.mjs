// CM-B (2 Dec 2026): the 3P ability effects other players see, on Studio copycat bots, from the replayed movement state
// (behavior.replay.ms, previews/copycat-motion/STATE.md): 1 Neon High Gear (backpack arcs), 2 Neon slide (burst + foot
// lightning), 3 Jett dash (streaks + take-off puff), 4 Jett Updraft (pop-up twister), 5 drift (Jett glide twirl),
// 6 Raze satchel launch (boost + trail). Systems: copycat-vfx.mjs (VALORANT's own particle data, materials reconstructed).
// Display only: nothing here touches the simulation. Bots without replay.ms cost one property check per frame.
import {createCopycatVfx} from './copycat-vfx.mjs';
import * as T from '/studio/vendor/three.module.js';
import { createCopycatRazeDisplay } from './copycat-raze-display.mjs'; // copycat-raze-arms-v1: launcher, Blast Packs, rockets
// copycat-reyna-iso-v1: Reyna's Dismiss (state 8) as enemies see it. 3P_Vampire_E_FX_Inst (Characters/Vampire/S0/VFX/
// Ability_E): BaseColor .003/0/.052, BaseHighlight .62/0/1.5, BaseHighlightB 2/0/1.36 (power 5), Fresnel_Alpha x.75,
// Emissive birth flash 50/2.5/39 fading in. The material graph is not in the files: this is a fresnel reconstruction from
// those values, drawn on the bot's own skinned meshes (their materials are swapped while the state lasts).
const GHOST_V = `#include <common>
#include <skinning_pars_vertex>
varying vec3 vN;varying vec3 vV;
void main(){
#include <skinbase_vertex>
#include <beginnormal_vertex>
#include <skinnormal_vertex>
#include <begin_vertex>
#include <skinning_vertex>
vec4 mv=modelViewMatrix*vec4(transformed,1.);vN=normalize(normalMatrix*objectNormal);vV=normalize(-mv.xyz);gl_Position=projectionMatrix*mv;}`;
const GHOST_F = `uniform float birth;uniform float fade;varying vec3 vN;varying vec3 vV;
void main(){float f=1.-abs(dot(normalize(vN),vV));
vec3 c=vec3(.003,0.,.052)+vec3(.62,0.,1.5)*f*.6+vec3(2.,0.,1.36)*pow(f,5.)*.5+vec3(1.,.05,.78)*birth;
c=1.-exp(-c*1.2);c=pow(clamp(c,0.,1.),vec3(1./2.2));
gl_FragColor=vec4(c,clamp((.6+.75*f)*fade,0.,1.));}`;
// copycat-reyna-iso-v4: the game's actor renderer sets part.material.color / .emissive (setHex) on every bot every frame;
// a ShaderMaterial has neither, which threw and froze the frame loop (played 2 Dec). They are kept as unused fields.
function ghostMaterial() { const m = new T.ShaderMaterial({ vertexShader: GHOST_V, fragmentShader: GHOST_F, uniforms: { birth: { value: 0 }, fade: { value: 1 } }, transparent: true, depthWrite: true }); m.color = new T.Color(); m.emissive = new T.Color(); return m; }
const _w = new T.Vector3();
// The bot's drawn skinned meshes: the one nearest the bot + every mesh on the same skeleton.
function botMeshes(scene, pos) {
  let best = 1.2, m = null;
  scene.traverse((o) => { if (!o.isSkinnedMesh || !o.visible || o.userData.__ccGhost) return; o.updateWorldMatrix(true, false); _w.setFromMatrixPosition(o.matrixWorld); const d = Math.hypot(_w.x - pos.x, _w.z - pos.z); if (d < best) { best = d; m = o; } });
  if (!m) return [];
  const out = []; scene.traverse((o) => { if (o.isSkinnedMesh && o.skeleton === m.skeleton) out.push(o); });
  return out;
}
const SYSTEMS = { 1: ['neonSprint'], 2: ['neonSlide', 'neonFootL', 'neonFootR'], 3: ['jettDash', 'jettDashOrigin'], 4: ['jettUpdraft'], 5: ['jettDrift'], 6: ['razeBoost', 'razeTrail'] };
// Where each system sits on the body (m): up, back (behind the facing), side (right +). Effects with a fixed spot stay where
// the state started (take-off puff, pop-up ring, satchel boost).
const ANCHOR = { neonSprint: [1.3, .18, 0], neonSlide: [.25, 0, 0], neonFootL: [.12, -.35, -.14], neonFootR: [.12, -.35, .14], jettDash: [1, 0, 0], jettDashOrigin: [1, 0, 0, 1], jettUpdraft: [0, 0, 0, 1], jettDrift: [.9, 0, 0], razeBoost: [.2, 0, 0, 1], razeTrail: [1, 0, 0] };
export function createCopycatVfxDisplay() {
  const vfx = createCopycatVfx(), bots = new Map(), raze = createCopycatRazeDisplay(); let parent = null, any = false;
  const stopAll = st => { st.token++; };
  // Dismiss ghosts: per bot the swapped meshes and their own materials, put back when the state ends.
  const ghostOff = (st) => { for (const [o, mat] of st.ghost ?? []) { o.material = mat; delete o.userData.__ccGhost; } st.ghost = null; st.gmat?.dispose(); st.gmat = null; };
  const ghostOn = (st, scene, ms, mst) => {
    if (ms !== 8) { if (st.ghost) ghostOff(st); return; }
    if (!st.ghost?.length || [...st.ghost.keys()].some((o) => !o.parent)) { if (st.ghost) ghostOff(st); st.gmat = ghostMaterial(); st.ghost = new Map(); for (const o of botMeshes(scene, st.pos)) { st.ghost.set(o, o.material); o.userData.__ccGhost = true; } }
    for (const o of st.ghost.keys()) if (o.material !== st.gmat) o.material = st.gmat;
    st.gmat.uniforms.birth.value = Math.max(0, 1 - mst / .35);
  };
  return {
    vfx,
    update(snap, scene, prev, alpha, camera) {
      raze.update(snap, scene, prev, alpha, camera); // copycat-raze-arms-v1
      if (!snap || !scene) { if (any) { vfx.clear(); for (const st of bots.values()) ghostOff(st); bots.clear(); any = false; } return; }
      let seen = 0; const k = Math.max(0, Math.min(1, alpha ?? 1)), now = (snap.tick - 1 + k) / 128;
      for (const a of snap.actors) {
        const r = a.behavior?.replay; if (!r || r.ms === undefined) continue; seen++;
        if (!any) { any = true; vfx.preload(); }
        if (parent !== scene) { parent?.remove(vfx.group); scene.add(vfx.group); parent = scene; }
        let st = bots.get(a.id);
        if (!st || st.born !== a.bornTick) { if (st) { stopAll(st); ghostOff(st); } st = { born: a.bornTick, ms: 0, mst: 0, token: 0, pos: { x: 0, y: 0, z: 0 }, yaw: 0, alive: true, seen: 0 }; bots.set(a.id, st); }
        const p = prev?.actors?.find(x => x.id === a.id && x.bornTick === a.bornTick), px = (o) => (o.position.x + (o.offset?.x || 0)), pz = (o) => (o.position.z + (o.offset?.z || 0));
        st.pos.x = p ? px(p) + (px(a) - px(p)) * k : px(a); st.pos.y = p ? p.position.y + (a.position.y - p.position.y) * k : a.position.y; st.pos.z = p ? pz(p) + (pz(a) - pz(p)) * k : pz(a);
        st.yaw = a.facingYaw ?? a.yaw ?? 0; st.seen = snap.tick;
        const ms = a.alive && a.visible !== false ? r.ms | 0 : 0, mst = +r.mst || 0;
        const restart = ms === st.ms && ms !== 0 && mst < st.mst - .02;
        if (ms !== st.ms || restart) {
          stopAll(st); st.ms = ms;
          for (const name of SYSTEMS[ms] || []) {
            const [up, back, side, fixed] = ANCHOR[name], token = st.token, spot = { x: 0, y: 0, z: 0 };
            const place = (o) => { const sn = Math.sin(st.yaw), cs = Math.cos(st.yaw); o.x = st.pos.x - sn * back + cs * side; o.y = st.pos.y + up; o.z = st.pos.z - cs * back - sn * side; return o; };
            const follow = fixed ? null : () => (st.token === token ? place(spot) : null);
            vfx.play(name, { pos: place({ x: 0, y: 0, z: 0 }), t0: now, enemy: true, follow });
          }
        }
        ghostOn(st, scene, ms, mst);/* copycat-reyna-iso-v1 */
        st.mst = mst;
      }
      for (const [id, st] of bots) if (st.seen !== snap.tick) { stopAll(st); ghostOff(st); bots.delete(id); }
      if (any) vfx.update(now, camera);
      if (!seen && !bots.size && !vfx.stats.effects) any = false;
    },
  };
}
