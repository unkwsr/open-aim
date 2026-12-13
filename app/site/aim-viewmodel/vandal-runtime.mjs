import {Quaternion, Vector3} from '/studio/vendor/three.module.js';

const meridianPattern = /^holo-meridian(-level-2)?(?:-(v[123]))?$/;
export const isImportedVandal = id => id === 'default-vandal' || id === 'black-market-vandal' || meridianPattern.test(id);

export function meridianSkin(id) {
  const match = meridianPattern.exec(id);
  if (!match) return null;
  return {id, level: match[1] ? 2 : 1, chroma: match[2] ?? 'base', manifest: 'holo-meridian' + (match[1] ?? '')};
}

export function applyMeridianChroma(manifest, skin) {
  if (!skin || skin.chroma === 'base') return manifest;
  const stem = 'holo-meridian-' + skin.chroma;
  const body = manifest.skinMaterials[0];
  const orm = stem + '-orm.png';
  return {...manifest, skin: {...manifest.skin, id: skin.id}, gun: {...manifest.gun, texture: stem + '-color.png'},
    skinMaterials: [{...body, materialMaps: {...body.materialMaps, map: stem + '-color.png',
      normalMap: stem + '-normal.png', aoMap: orm, roughnessMap: orm, metalnessMap: orm,
      emissiveMap: stem + '-emissive.png'}}, ...manifest.skinMaterials.slice(1)]};
}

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

export function createVandalMagazineReload(clip, rig, mainMesh, spareMesh) {
  if (!mainMesh || !spareMesh || clip?.frames !== 177 ||
      !['GN_Core_AK_S0_Reload', 'GN_Core_AK_Edge2_Reload'].includes(clip.source)) return null;
  const main = rig.bones[rig.index.get('Magazine_Main')];
  const spare = rig.bones[rig.index.get('Magazine_Extra')];
  if (!main || !spare || main.parent !== spare.parent) return null;
  const seatedPosition = main.position.clone();
  const seatedRotation = main.quaternion.clone();
  const framesPerSecond = (clip.frames - 1) / clip.duration;

  return function update(reloadTime) {
    if (reloadTime === null) {
      mainMesh.visible = true;
      spareMesh.visible = false;
      return;
    }

    // The exported track parks the discarded magazine offscreen, then
    // teleports it back when the replacement finishes entering the socket.
    const frame = reloadTime * framesPerSecond + 1e-8;
    const seated = frame >= 81;
    mainMesh.visible = frame < 56 || seated;
    spareMesh.visible = frame >= 9 && !seated;
    if (frame >= 76 && !seated) {
      const progress = (frame - 76) / 5;
      const weight = progress * progress * (3 - 2 * progress);
      spare.position.lerp(seatedPosition, weight);
      spare.quaternion.slerp(seatedRotation, weight);
    }
    if (seated && frame < 82) {
      main.position.copy(seatedPosition);
      main.quaternion.copy(seatedRotation);
    }
  };
}

export function createMeridianBatterySeat(clip, rig) {
  if (clip?.source !== 'GN_Core_AK_SeaOfStars_Reload_Cosmetic' || clip.frames !== 177) return null;
  const battery = rig.bones[rig.index.get('SOS_Battery')];
  const cover = rig.bones[rig.index.get('SOS_Rear_Panel')];
  if (!battery || !cover || battery.parent !== cover.parent) return null;

  const inverseCover = cover.quaternion.clone().invert();
  const localPosition = battery.position.clone().sub(cover.position).applyQuaternion(inverseCover);
  const localRotation = inverseCover.multiply(battery.quaternion);
  const position = new Vector3(), rotation = new Quaternion();
  const fps = (clip.frames - 1) / clip.duration;
  return function seat(seconds) {
    // The hand guides the replacement to the open cover. Once it engages, keep
    // the battery seated against the cover for the rest of the closing movement.
    const frame = seconds * fps;
    if (frame < 82 || frame > 116) return;
    const t = Math.min(1, (frame - 82) / 5, (116 - frame) / 3);
    const weight = t * t * (3 - 2 * t);
    position.copy(localPosition).applyQuaternion(cover.quaternion).add(cover.position);
    rotation.multiplyQuaternions(cover.quaternion, localRotation);
    battery.position.lerp(position, weight);
    battery.quaternion.slerp(rotation, weight);
  };
}

function clamp(value, limit) {
  return Math.max(-limit, Math.min(limit, value));
}

export function createVandalStrap(names, rig) {
  if (!names) return null;
  // The two deform bones are siblings under the swinging anchor. The base/end follows its parent.
  const bones = names.slice(0, 3).map(name => rig.bones[rig.index.get(name)]);
  if (bones.some(bone => !bone)) throw Error('Holo Meridian strap bone is missing');
  const pitchAxis = new Vector3(1, 0, 0), rollAxis = new Vector3(0, 0, 1);
  const pitchQ = new Quaternion(), rollQ = new Quaternion();
  const pose = bones.map(bone => bone.quaternion.clone());
  const angles = new Float32Array(bones.length * 2), speeds = new Float32Array(angles.length);
  const limits = [.115, .135, .038, .046, .05, .06];
  let at, yaw, pitch, forward, right, vertical, shot, equip, reload, applied = false;
  return {
    reset() {
      if (!applied) return;
      for (let i = 0; i < bones.length; i++) bones[i].quaternion.copy(pose[i]);
      applied = false;
    },
    update(frame) {
      const dt = frame.seconds - (at ?? frame.seconds);
      const nextYaw = frame.cameraYaw ?? 0, nextPitch = frame.cameraPitch ?? 0;
      const nextForward = frame.localVelocity?.forward ?? 0, nextRight = frame.localVelocity?.right ?? 0;
      const nextVertical = frame.verticalVelocity ?? 0, nextShot = frame.shots?.at(-1);
      const nextEquip = frame.equipAt, nextReload = frame.reloadSince;
      if (at === undefined || dt < 0 || dt > .12 || frame.hidden) {
        angles.fill(0);
        speeds.fill(0);
      } else if (dt > 0) {
        const steps = Math.ceil(dt * 120), h = dt / steps;
        const yawDelta = Math.atan2(Math.sin(nextYaw - yaw), Math.cos(nextYaw - yaw));
        const targetSwing = clamp(((pitch - nextPitch) * .016 + (forward - nextForward) * .007 +
          (vertical - nextVertical) * .003) / dt, .12);
        const targetTwist = clamp((yawDelta * .02 + (right - nextRight) * .008) / dt, .14);
        if (nextShot !== shot && nextShot != null) speeds[0] -= .76;
        if (nextEquip !== equip && nextEquip != null) speeds[1] += .22;
        if (nextReload != null && (reload == null || nextReload < reload)) speeds[0] += .26;
        for (let step = 0; step < steps; step++) {
          for (let i = 0; i < angles.length; i++) {
            const target = i < 2 ? (i === 0 ? targetSwing : targetTwist) : -angles[i % 2] * (i < 4 ? .33 : .42);
            speeds[i] += ((i < 2 ? 140 : 100) * (target - angles[i]) - (i < 2 ? 15 : 12) * speeds[i]) * h;
            const angle = angles[i] + speeds[i] * h;
            angles[i] = clamp(angle, limits[i]);
            if (Math.abs(angle) > limits[i]) speeds[i] = 0;
          }
        }
      }
      at = frame.seconds;
      yaw = nextYaw;
      pitch = nextPitch;
      forward = nextForward;
      right = nextRight;
      vertical = nextVertical;
      shot = nextShot;
      equip = nextEquip;
      reload = nextReload;
      for (let i = 0; i < bones.length; i++) {
        pose[i].copy(bones[i].quaternion);
        pitchQ.setFromAxisAngle(pitchAxis, angles[i * 2]);
        rollQ.setFromAxisAngle(rollAxis, angles[i * 2 + 1]);
        bones[i].quaternion.premultiply(rollQ.multiply(pitchQ));
      }
      applied = true;
    },
  };
}
