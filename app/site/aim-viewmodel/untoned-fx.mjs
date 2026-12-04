// Skin effect module (skinFx, see skin-fx.mjs), 2 Dec 2026: no visual effect, only lets a dark skin skip the game's ACES
// tone mapping on maps (it crushed dark bodies to black; the gun checker has none), as Solarstride does.
// spec.match: regex on material names of the skin's own gun / magazine materials.
export function createSkinFx(gun, spec = {}) {
  const match = new RegExp(spec.match ?? '.^');
  let found = 0;
  return {
    update() {
      if (found >= 3) return;
      found = 0;
      (gun.parent ?? gun).traverse(o => {
        if (!o.isMesh || !/^gun:(vandal|magazine|magazineSpare)$/.test(o.name)) return;
        const list = [].concat(o.material);
        if (!list.some(m => match.test(m?.name || ''))) return;
        found++;
        for (const m of list) if (m && m.toneMapped !== false) { m.toneMapped = false; m.needsUpdate = true; }
      });
    },
    dispose() {},
  };
}
