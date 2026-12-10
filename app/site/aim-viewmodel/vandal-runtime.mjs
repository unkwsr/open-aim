import {Quaternion, Vector3} from '/studio/vendor/three.module.js';

const newVandalSkins = new Set(['default-vandal', 'black-market-vandal', 'holo-meridian', 'holo-meridian-level-2']);
export const isImportedVandal = id => newVandalSkins.has(id);

let standardMotion;
export function loadStandardVandalMotion() {
  standardMotion ??= Promise.all(['json', 'bin'].map(async extension => {
    const response = await fetch('/aim-viewmodel/vandal-s0.motions.' + extension);
    if (!response.ok) throw Error('Vandal standard motion: HTTP ' + response.status);
    return extension === 'json' ? response.json() : response.arrayBuffer();
  })).then(([manifest, blob]) => ({manifest, blob})).catch(error => {
    standardMotion = null;
    console.warn('Vandal standard motion unavailable', error);
    return null;
  });
  return standardMotion;
}

export function standardVandalClip(pack, key, original) {
  const clip = pack?.manifest.anims[key];
  if (!clip || !original) return null;
  if (clip.source !== original.source && !(key === 'armsWalk' && original.source === 'FP_Core_Burst_S0_WalkAdd')) return null;
  return {blob: pack.blob, offset: pack.manifest.offsets[key + '.anim'][0], clip};
}

function clamp(value, limit) {
  return Math.max(-limit, Math.min(limit, value));
}

export function createVandalStrap(names, rig) {
  if (!names) return null;
  const bones = names.map(name => rig.bones[rig.index.get(name)]);
  if (bones.some(bone => !bone)) throw Error('Holo Meridian strap bone is missing');
  const pitchAxis = new Vector3(1, 0, 0);
  const rollAxis = new Vector3(0, 0, 1);
  const pitchQ = new Quaternion(), rollQ = new Quaternion();
  let at, yaw, pitch, forward, right, vertical, shot;
  let swing = 0, twist = 0, swingSpeed = 0, twistSpeed = 0;
  return { update(frame) {
    const dt = frame.seconds - (at ?? frame.seconds);
    const nextYaw = frame.cameraYaw ?? 0, nextPitch = frame.cameraPitch ?? 0;
    const nextForward = frame.localVelocity?.forward ?? 0, nextRight = frame.localVelocity?.right ?? 0;
    const nextVertical = frame.verticalVelocity ?? 0, nextShot = frame.shots?.at(-1);
    if (at === undefined || dt < 0 || dt > .12) swing = twist = swingSpeed = twistSpeed = 0;
    else if (dt > 0) {
      const steps = Math.ceil(dt * 120), h = dt / steps;
      const yawDelta = Math.atan2(Math.sin(nextYaw - yaw), Math.cos(nextYaw - yaw));
      const targetSwing = clamp((pitch - nextPitch) * .016 / dt + (forward - nextForward) * .006 / dt +
        (vertical - nextVertical) * .002 / dt, .095);
      const targetTwist = clamp(yawDelta * .016 / dt + (right - nextRight) * .006 / dt, .12);
      if (nextShot !== shot && nextShot != null) swingSpeed -= .64;
      for (let i = 0; i < steps; i++) {
        swingSpeed += (140 * (targetSwing - swing) - 13 * swingSpeed) * h;
        twistSpeed += (128 * (targetTwist - twist) - 12 * twistSpeed) * h;
        swing = clamp(swing + swingSpeed * h, .09);
        twist = clamp(twist + twistSpeed * h, .12);
      }
    }
    at = frame.seconds;
    yaw = nextYaw;
    pitch = nextPitch;
    forward = nextForward;
    right = nextRight;
    vertical = nextVertical;
    shot = nextShot;
    // The local axes here belong to the anchor parent (weapon Root). Small
    // child rotations add flex without translating the endpoints off the mount.
    for (let i = 0; i < bones.length; i++) {
      const weight = i === 0 ? 1 : .16;
      pitchQ.setFromAxisAngle(pitchAxis, swing * weight);
      rollQ.setFromAxisAngle(rollAxis, twist * weight);
      bones[i].quaternion.premultiply(rollQ.multiply(pitchQ));
    }
  }};
}
