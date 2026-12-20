// native-round-v1 / native-engine-v1 (8 Dec 2026): with Video > 3D engine = Native, the game's engine slot plays
// rounds in aimval-engine.exe (site/local/native-game-bridge.mjs), so the game's own loading screen, pause menu, results
// screen and History are used unchanged. This page script only starts the native engine early (setup takes
// ~15-25 s), so pressing Play only waits for the map.
(() => {
  if (window.__aimNativeRound) return;
  const api = window.__aimDesktop && window.__aimDesktop.native;
  if (!api) return;
  // native-only-v1 (16 Dec 2026, user test): the web 3D engine is off; every round plays in native.
  try { localStorage.setItem("aim-3d-engine-v1", "native"); } catch {}
  const wantNative = () => { try { return localStorage.getItem("aim-3d-engine-v1") === "native"; } catch { return false; } };
  const warm = () => { if (wantNative()) api.state().then((st) => { if (st && st.available) api.warm(); }).catch(() => {}); };
  warm();
  window.addEventListener("aim-3d-engine-change", warm);
  window.__aimNativeRound = { warm };
})();
