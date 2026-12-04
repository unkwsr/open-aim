// Kuronami Naru-Kami runtime (tools/import-kuronami-naru-kami.mjs -> manifest.naruKami). Marker naru-kami-v1.
// Two forms on one rig: the Katana (start form) and the Kunai. Melee events carry the form they were made in
// (tagged by the input layer in OkAdunfX.js); a {transform:true, from, form} event plays the transform montage and
// the visible mesh swaps spec.swap[from] seconds into it. Weapon equip returns to the start form.
// - montage choice: window.__aimNaruPick(set, event) is consulted by the loader before its default pick;
// - idle: the loader's armsIdle clip is wrapped to sample the Kunai idle in Kunai form;
// - mesh: the inactive form's helper bone (Kunai_J / Katana_J) is collapsed, then the skeleton is refreshed.
import { createNaruKamiFx } from './naru-kami-fx.mjs';

export function createNaruKami({ gun, anims, clip, blob, offset, manifest }) {
  const spec = manifest.naruKami;
  const bones = gun?.skeleton?.bones;
  if (!spec || !bones) return null;
  const kunaiBone = bones.find(b => b.name === spec.bones.kunai), katanaBone = bones.find(b => b.name === spec.bones.katana);
  const rootBone = bones.find(b => b.name === 'Root');
  // Katana-form orientation of the whole weapon on the hand (spec.katanaRootFlip, a quaternion applied after the tracks).
  const flip = spec.katanaRootFlip ? rootBone.quaternion.clone().fromArray(spec.katanaRootFlip) : null;
  // the loader may leave Root untouched between frames: remember what was set so the flip is applied once per pose
  const flipState = { base: rootBone.quaternion.clone(), set: rootBone.quaternion.clone(), on: false };
  if (!kunaiBone || !katanaBone) return null;
  const katanaIdle = anims.armsIdle;
  const kunaiIdle = clip(blob, offset('kunaiIdle.anim'), spec.kunaiIdle, 'once');
  const state = { form: spec.start, appliedAt: -Infinity };
  anims.armsIdle = {
    get duration() { return (state.form === 'kunai' ? kunaiIdle : katanaIdle).duration; },
    sample(time, target) { return (state.form === 'kunai' ? kunaiIdle : katanaIdle).sample(time, target); }
  };
  const pick = (set, event) => {
    const named = set?.named;
    if (!named || !event) return undefined;
    if (event.transform) return event.form === 'kunai' ? named.toKunai : named.toKatana;
    if ((event.form ?? state.form) !== 'kunai') return undefined;
    if (event.inspect) return named.kunaiInspect;
    if (event.heavy) return named.kunaiHeavy;
    const attacks = [named.kunaiAttack1, named.kunaiAttack2, named.kunaiAttack3].filter(Boolean);
    return attacks[(((event.combo ?? 0) % attacks.length) + attacks.length) % attacks.length];
  };
  window.__aimNaruPick = pick;
  const fx = spec.fx ? createNaruKamiFx(gun, spec.fx, manifest.skin?.id) : null;

  function formAt(snapshot) {
    const now = snapshot.seconds;
    // Replay rewind: start over from the start form.
    if (now < state.appliedAt) { state.form = spec.start; state.appliedAt = -Infinity; }
    const events = (snapshot.melee ?? []).filter(e => e.transform).sort((a, b) => a.at - b.at);
    for (const e of events) {
      const swapAt = e.at + (spec.swap[e.from] ?? 0);
      if (now >= swapAt && swapAt > state.appliedAt) { state.form = e.form; state.appliedAt = swapAt; }
    }
    const equipAt = snapshot.equipAt;
    if (equipAt != null && now >= equipAt && equipAt > state.appliedAt) { state.form = spec.start; state.appliedAt = equipAt; }
    return state.form;
  }

  return {
    get form() { return state.form; },
    update(snapshot, visible) {
      if (!snapshot) return;
      const form = formAt(snapshot);
      if (flip) {
        const untouched = flipState.on && rootBone.quaternion.equals(flipState.set);
        const base = untouched ? flipState.base : rootBone.quaternion.clone();
        flipState.base.copy(base);
        rootBone.quaternion.copy(base);
        if (form === 'katana') rootBone.quaternion.multiply(flip);
        flipState.set.copy(rootBone.quaternion); flipState.on = true;
        rootBone.updateMatrixWorld(true);
      }
      kunaiBone.scale.setScalar(form === 'kunai' ? 1 : 1e-4);
      katanaBone.scale.setScalar(form === 'kunai' ? 1e-4 : 1);
      kunaiBone.updateMatrixWorld(true);
      katanaBone.updateMatrixWorld(true);
      gun.skeleton.update();
      fx?.update(snapshot, form, visible);
    },
    dispose() {
      anims.armsIdle = katanaIdle;
      if (window.__aimNaruPick === pick) delete window.__aimNaruPick;
      fx?.dispose();
    }
  };
}
