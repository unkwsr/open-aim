// Rogue Vandal's own sight (tools/import-rogue-vandal.mjs -> aim-viewmodel/rogue-reflex*): the shared folding
// RedDot device (same 7-bone rig and open/close tracks) with the Rogue mesh, body maps and a tinted glass window.
// Routed from gaia-runtime.mjs (marker rogue-vandal-v1).
import {createReflex} from './device-runtime.mjs';

const cache = new Map();
const base = '/aim-viewmodel/';
export const rogueVariant = skin => skin === 'rogue-vandal' ? 'standard' : skin === 'rogue-vandal-white' ? 'white' : null;
export const isRogueVandal = skin => rogueVariant(skin) !== null;
export function loadRogueReflex(skin) {
  const variant = rogueVariant(skin);
  if (!variant) return Promise.resolve(null);
  if (!cache.has(variant)) cache.set(variant, (async () => {
    const get = async file => { const r = await fetch(base + file); if (!r.ok) throw Error('Rogue sight ' + file + ': ' + r.status); return r; };
    const bitmap = async file => createImageBitmap(await (await get(file)).blob(), {imageOrientation: 'none', premultiplyAlpha: 'none'});
    const [data, bin, color, normal, orm, emissive] = await Promise.all([
      get('rogue-reflex.json').then(r => r.json()), get('rogue-reflex.mesh.bin').then(r => r.arrayBuffer()),
      ...['color', 'normal', 'orm', 'emissive'].map(map => bitmap('rogue-reflex-' + variant + '-' + map + '.png'))]);
    return {data, bin, bitmap: color, normal, orm, emissive, variant};
  })().catch(error => { console.warn('Rogue sight unavailable', error); cache.delete(variant); return null; }));
  return cache.get(variant);
}

export function createRogueReflex(pack, environment, wrap) {
  const device = createReflex(pack, environment, wrap);
  if (!device) return null;
  const mats = device.mesh.material, body = mats[0], Std = body.constructor, Tex = body.map.constructor;
  const tex = (bitmap, srgb = false) => { const t = new Tex(bitmap); t.flipY = false; t.colorSpace = srgb ? 'srgb' : ''; t.anisotropy = 16; t.needsUpdate = true; return t; };
  const normal = tex(pack.normal), orm = tex(pack.orm), emissive = tex(pack.emissive, true);
  body.map.anisotropy = 16;
  Object.assign(body, {normalMap: normal, aoMap: orm, roughnessMap: orm, metalnessMap: orm, roughness: 1, metalness: 1, emissiveMap: emissive});
  body.emissive.setRGB(...pack.data.variants[pack.variant].bodyEmissive);
  body.name = 'rogue-reflex:body'; body.needsUpdate = true;
  const glass = wrap(new Std({color: 0x000000, roughness: .08, metalness: .1, envMap: environment, transparent: true, opacity: .35, depthWrite: false}));
  glass.color.setRGB(...pack.data.glassTint); glass.name = 'rogue-reflex:glass';
  const roles = pack.data.device.groups.map(g => g.role);
  device.mesh.material = mats.map((m, i) => roles[i] === 'glass' ? glass : m);
  device.mesh.name = 'gun:rogue-reflex';
  const dispose = device.dispose;
  device.dispose = () => { dispose(); glass.dispose(); normal.dispose(); orm.dispose(); emissive.dispose(); };
  return device;
}
