// Generic per-skin viewmodel effects hook (marker skin-fx-hook-v1, 2 Dec 2026; installed by tools/patch-skin-fx-hook.cjs).
// A viewmodel manifest names its effects module: "skinFx": { "module": "soulstrife-fx.mjs", ... }. The module exports
// createSkinFx(gun, spec) -> { update(state, visible), dispose() }. It is imported on demand, so skins without
// skinFx load nothing extra; until the import resolves, update/dispose are no-ops.
export function loadSkinFx(gun, spec) {
  let fx = null, disposed = false;
  if (spec?.module && /^[a-z0-9-]+\.mjs$/.test(spec.module)) {
    import('/aim-viewmodel/' + spec.module)
      .then(m => { if (!disposed) fx = m.createSkinFx?.(gun, spec) ?? null; })
      .catch(error => console.warn('Skin effects unavailable', spec.module, error));
  }
  return {
    update(state, visible) { fx?.update(state, visible); },
    dispose() { disposed = true; fx?.dispose(); fx = null; },
  };
}
