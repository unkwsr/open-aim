// Prime Vandal's own sight (tools/import-prime-reflex.mjs -> aim-viewmodel/prime-reflex*): the shared folding
// RedDot device (same 7-bone rig and open/close tracks) with Prime's mesh, per-variant body maps, a tinted glass
// window and the triangle in the variant's inner emissive colour. Routed from gaia-runtime.mjs.
import {createReflex} from './device-runtime.mjs';

const cache = new Map(), base = '/aim-viewmodel/';
export function primeVariant(skin) {
  const m = /^prime-vandal(?:-(orange|blue|yellow))?$/.exec(skin || '');
  return m ? (m[1] || 'standard') : null;
}
export function loadPrimeReflex(skin) {
  const variant = primeVariant(skin);
  if (!variant) return Promise.resolve(null);
  if (!cache.has(variant)) cache.set(variant, (async () => {
    const get = async file => { const r = await fetch(base + file); if (!r.ok) throw Error('Prime sight ' + file + ': ' + r.status); return r; };
    const bitmap = async file => createImageBitmap(await (await get(file)).blob(), {imageOrientation: 'none', premultiplyAlpha: 'none'});
    const stem = 'prime-reflex-' + variant;
    const [data, bin, color, normal, orm, emissive] = await Promise.all([
      get('prime-reflex.json').then(r => r.json()), get('prime-reflex.mesh.bin').then(r => r.arrayBuffer()),
      bitmap(stem + '-color.png'), bitmap(stem + '-normal.png'), bitmap(stem + '-orm.png'), bitmap(stem + '-emissive.png')]);
    return {data, bin, bitmap: color, normal, orm, emissive, variant};
  })().catch(error => { console.warn('Prime sight unavailable', error); cache.delete(variant); return null; }));
  return cache.get(variant);
}

export function createPrimeReflex(pack, environment, wrap) {
  const device = createReflex(pack, environment, wrap);
  if (!device) return null;
  const mats = device.mesh.material, body = mats[0], Std = body.constructor, Tex = body.map.constructor;
  const tex = (bitmap, srgb = false) => { const t = new Tex(bitmap); t.flipY = false; t.colorSpace = srgb ? 'srgb' : ''; t.anisotropy = 16; t.needsUpdate = true; return t; };
  const normal = tex(pack.normal), orm = tex(pack.orm), emissive = tex(pack.emissive, true);
  const v = pack.data.variants[pack.variant];
  body.map.anisotropy = 16;
  // MRS-driven ORM at full metal, no output lift: the sight is dark gunmetal in the reference (the gun body's
  // 0.15 metal + 1.45 lift turned it light grey).
  Object.assign(body, {normalMap: normal, aoMap: orm, roughnessMap: orm, metalnessMap: orm, roughness: 1, metalness: 1, emissiveMap: emissive});
  body.emissive.setRGB(...v.bodyEmissive);
  body.name = 'prime-reflex:body'; body.needsUpdate = true;
  const glass = wrap(new Std({color: 0x000000, roughness: .08, metalness: .1, envMap: environment, transparent: true, opacity: .35, depthWrite: false}));
  glass.color.setRGB(...pack.data.glassTint); glass.name = 'prime-reflex:glass';
  const glow = wrap(new Std({color: 0x0d0d0d, roughness: .1, metalness: 1, envMap: environment}));
  glow.emissive.setRGB(...v.inner.map(c => c * 3)); glow.name = 'prime-reflex:emissive';
  const roles = pack.data.device.groups.map(g => g.role);
  device.mesh.material = mats.map((m, i) => roles[i] === 'glass' ? glass : roles[i] === 'emissive' ? glow : m);
  device.mesh.name = 'gun:prime-reflex';
  const dispose = device.dispose;
  device.dispose = () => { dispose(); glass.dispose(); glow.dispose(); normal.dispose(); orm.dispose(); emissive.dispose(); };
  device.primeStats = () => ({variant: pack.variant, visible: device.mesh.visible});
  return device;
}
