/**
 * Angle conventions, verified by test/signs.test.ts):
 *
 * Unreal is left-handed and Z-up: +X forward, +Y right, +Z up. Yaw is measured
 * from +X towards +Y, so it grows when the player turns RIGHT.
 *
 *   yaw_err   = wrap(target_yaw − view_yaw)     > 0  ⇒ crosshair is LEFT of the target
 *   pitch_err = target_pitch − view_pitch       > 0  ⇒ crosshair is LOW
 *
 * vrfkit pitch is in [0, 360) with values > 180 looking down; `signedPitch`
 * maps it to (−180, 180] with up positive.
 */
import type { Vec3 } from "./ingest/types.js";

const RAD = 180 / Math.PI;

/** Wrap an angle to (−180, 180]. */
export function wrapDeg(a: number): number {
  let r = ((a % 360) + 360) % 360; // [0, 360)
  if (r > 180) r -= 360;
  return r;
}

export function signedPitch(pitch: number): number {
  return wrapDeg(pitch);
}

/** Yaw (deg, [0,360)) and pitch (deg, up positive) of the vector from → to. */
export function lookAngles(from: Vec3, to: Vec3): { yaw: number; pitch: number } {
  const dx = to.x - from.x;
  const dy = to.y - from.y;
  const dz = to.z - from.z;
  const horiz = Math.hypot(dx, dy);
  const yaw = ((Math.atan2(dy, dx) * RAD) % 360 + 360) % 360;
  const pitch = Math.atan2(dz, horiz) * RAD;
  return { yaw, pitch };
}

export interface AimError {
  /** > 0: crosshair LEFT of target */
  yaw: number;
  /** > 0: crosshair LOW */
  pitch: number;
  /** Total angle between view direction and target direction, deg. */
  total: number;
}

export function aimError(eye: Vec3, viewYaw: number, viewPitchRaw: number, target: Vec3): AimError {
  const t = lookAngles(eye, target);
  const vp = signedPitch(viewPitchRaw);
  const yaw = wrapDeg(t.yaw - viewYaw);
  const pitch = t.pitch - vp;
  return { yaw, pitch, total: angleBetween(viewYaw, vp, t.yaw, t.pitch) };
}

/** Great-circle angle between two view directions, deg. */
export function angleBetween(yaw1: number, pitch1: number, yaw2: number, pitch2: number): number {
  const a = dir(yaw1, pitch1);
  const b = dir(yaw2, pitch2);
  const dot = Math.min(1, Math.max(-1, a.x * b.x + a.y * b.y + a.z * b.z));
  return Math.acos(dot) * RAD;
}

function dir(yaw: number, pitch: number): Vec3 {
  const y = yaw / RAD;
  const p = pitch / RAD;
  return { x: Math.cos(p) * Math.cos(y), y: Math.cos(p) * Math.sin(y), z: Math.sin(p) };
}

export function dist(a: Vec3, b: Vec3): number {
  return Math.hypot(a.x - b.x, a.y - b.y, a.z - b.z);
}

/** Interpolate between two angles in degrees along the short way. */
export function lerpAngle(a: number, b: number, f: number): number {
  return a + wrapDeg(b - a) * f;
}
