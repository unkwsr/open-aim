// studio-hold-dot-v1 (2 Dec 2026): draws the Studio "Hold dot" like Counter Raze Ult's: a filled dot whose edge is
// exactly the allowed angle, red while you must hold, green for a moment once the drill starts.
// Also tells the round timer to wait (globalThis.__aimHoldDotWait, read in OkAdunfX.js next to timerPaused).
import * as T from '/studio/vendor/three.module.js';

export function createHoldDotDisplay() {
  const mat = new T.MeshBasicMaterial({ transparent: true, opacity: .85, depthTest: false, depthWrite: false, side: T.DoubleSide, toneMapped: false });
  const dot = new T.Mesh(new T.CircleGeometry(1, 64), mat);
  dot.renderOrder = 20; dot.visible = false; dot.name = 'studio-hold-dot';
  const eye = new T.Vector3();
  let parent = null;
  return {
    update(state, scene, snap, camera) {
      globalThis.__aimHoldDotWait = !!(state && state.wait);
      if (!state || !scene || !camera) { dot.visible = false; return; }
      if (parent !== scene) { parent?.remove(dot); scene.add(dot); parent = scene; }
      const free = !state.wait || state.phase === 'lead'; // pairs-v1: green during the lead too
      // v2 green: 'short' = 96 ticks, 'bot' = until a bot is out (at most 10 s), 'always' = until the next hold.
      const since = snap && state.freeTick !== null ? snap.tick - state.freeTick : 0;
      dot.visible = !free || (state.green === 'always' ? true : state.green === 'bot' ? state.seenTick == null && since <= 1280 : since <= 96);
      if (!dot.visible) return;
      dot.position.set(state.x, state.y, state.z);
      camera.getWorldPosition(eye);
      dot.lookAt(eye);
      dot.scale.setScalar(Math.tan((state.deg * Math.PI) / 180) * eye.distanceTo(dot.position));
      mat.color.setHex(free ? 0x39ff88 : 0xff3b30);
    },
    dispose() { parent?.remove(dot); globalThis.__aimHoldDotWait = false; },
  };
}
