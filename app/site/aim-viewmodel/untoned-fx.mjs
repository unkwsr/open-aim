// Skin effect module (skinFx, see skin-fx.mjs), 2 Dec 2026: no visual effect, only lets a dark skin skip the game's ACES
// tone mapping on maps (it crushed dark bodies to black; the gun checker has none), as Solarstride does.
// spec.match: regex on material names of the skin's own gun / magazine materials.
// spec.meshes (optional, mystbloom-colors-v1): regex on mesh names, default gun / magazine / spare magazine; spec.expect = how
// many meshes to find before it stops looking (default 3; a sight mesh can appear later).
export function createSkinFx(gun, spec = {}) {
  const match = new RegExp(spec.match ?? '.^'), meshes = new RegExp(spec.meshes ?? '^gun:(vandal|magazine|magazineSpare)$'), expect = spec.expect ?? 3;
  let found = 0;
  return {
    update() {
      if (found >= expect) return;
      found = 0;
      (gun.parent ?? gun).traverse(o => {
        if (!o.isMesh || !meshes.test(o.name)) return;
        const list = [].concat(o.material);
        if (!list.some(m => match.test(m?.name || ''))) return;
        found++;
        for (const m of list) if (m && m.toneMapped !== false) { m.toneMapped = false; m.needsUpdate = true; }
      });
    },
    dispose() {},
  };
}
