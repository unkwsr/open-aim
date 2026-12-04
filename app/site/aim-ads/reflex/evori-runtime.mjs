// Evori Dreamwings Vandal's own sight (tools/import-evori-vandal.mjs -> aim-viewmodel/evori-reflex*): the shared folding
// RedDot device (same 7-bone rig and open/close tracks) with the Starpower mesh and pink v2 body maps.
// Routed from gaia-runtime.mjs (marker evori-vandal-v1).
import {createReflex} from './device-runtime.mjs';

const cache = new Map();
const base = '/aim-viewmodel/';
export const evoriVariant = skin => skin === 'evori-vandal-pink' ? 'pink' : null;
export const isEvoriVandal = skin => evoriVariant(skin) !== null;
export function loadEvoriReflex(skin) {
  const variant = evoriVariant(skin);
  if (!variant) return Promise.resolve(null);
  if (!cache.has(variant)) cache.set(variant, (async () => {
    const get = async file => { const r = await fetch(base + file); if (!r.ok) throw Error('Evori sight ' + file + ': ' + r.status); return r; };
    const bitmap = async file => createImageBitmap(await (await get(file)).blob(), {imageOrientation: 'none', premultiplyAlpha: 'none'});
    const [data, bin, color, normal, orm, emissive] = await Promise.all([
      get('evori-reflex.json').then(r => r.json()), get('evori-reflex.mesh.bin').then(r => r.arrayBuffer()),
      ...['color', 'normal', 'orm', 'emissive'].map(map => bitmap('evori-reflex-' + variant + '-' + map + '.png'))]);
    return {data, bin, bitmap: color, normal, orm, emissive, variant};
  })().catch(error => { console.warn('Evori sight unavailable', error); cache.delete(variant); return null; }));
  return cache.get(variant);
}

export function createEvoriReflex(pack, environment, wrap) {
  const device = createReflex(pack, environment, wrap);
  if (!device) return null;
  const mats = device.mesh.material, body = Array.isArray(mats) ? mats[0] : mats, Tex = body.map.constructor;
  const tex = (bitmap, srgb = false) => { const t = new Tex(bitmap); t.flipY = false; t.colorSpace = srgb ? 'srgb' : ''; t.anisotropy = 16; t.needsUpdate = true; return t; };
  const normal = tex(pack.normal), orm = tex(pack.orm), emissive = tex(pack.emissive, true);
  body.map.anisotropy = 16;
  // Keep the pale housing readable in the trainer's darker viewmodel lighting.
  // The full-metal source map otherwise reflects almost black around the familiar.
  Object.assign(body, {normalMap: normal, aoMap: orm, aoMapIntensity: .35, roughnessMap: orm, metalnessMap: orm,
    roughness: 1, metalness: .25, envMapIntensity: 1.4, emissiveMap: body.map});
  body.emissive.setRGB(.28, .24, .22);
  body.name = 'evori-reflex:body'; body.needsUpdate = true;
  device.mesh.name = 'gun:evori-reflex';
  const dispose = device.dispose;
  device.dispose = () => { dispose(); normal.dispose(); orm.dispose(); emissive.dispose(); };
  return device;
}
