// Valorant Cascade effects (FModel export) -> effect packs for aim-viewmodel/kogitsune-sim.mjs, played by prime-kunai.mjs.
// Shared by tools/import-kogitsune-fx.cjs (Kogitsune blades) and tools/import-ayakashi-fx.cjs (Ayakashi Phantom). The callers
// read their own FXCs into entries { system, owner, attach, spawnOffset, spawnRotation } per set; this module converts the
// systems' emitters. Every emitter carries its Cascade data (spawn, lifetime, velocity, drag, orbit, attractor,
// size/colour/alpha over life, mesh rotation, flipbook, dynamic parameters) for the runtime to simulate, and a material
// description: the material's own parameter defaults (CachedExpressionData) with the instance overrides, its textures (with
// Unreal's clamp/wrap and sRGB flags) and which dynamic-parameter channel drives the dissolve and the UV offsets. The
// material graphs themselves are compiled away in the exports, so how those inputs combine is a reconstruction.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const { rotatorQuat } = require('./cascade.cjs');
const { readGlb, accessor } = require('./valorant-melee-assets.cjs');
const { loadSystem, convertEmitter, dist } = require('./flashfx/build-pack.mjs');

const BLANK = /00_Black_DIFF|00_White_DIFF|WhiteSquareTexture|UI_White|flatnormal/;
const MAX_PARTICLES = 40;
const round = v => +(+v).toFixed(4);
const maxOf = d => d ? Math.max(...(d.c ?? d.r?.flat() ?? d.k.flat().concat(d.kHi?.flat() ?? []))) : 0;
const qmul = (a, b) => [a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1], a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
  a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3], a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]];
const qrot = (q, v) => qmul(qmul(q, [...v, 0]), [-q[0], -q[1], -q[2], q[3]]).slice(0, 3);
// FXC entry fields carry "_<n>_<guid>" suffixes
const cleanKeys = raw => Object.fromEntries(Object.entries(raw).map(([k, v]) => [k.replace(/_\d+_[0-9A-F]{32}$/, ''), v]));

// content: <FModel Exports/ShooterGame/Content>; out: output dir; prefix: file stem prefix (packs "<prefix><suffix>",
// textures "<prefix>-tex-*.png").
// cut(set, text): drop a drawn emitter (text = material root, family and shape names); shrink: {test, scale} for mesh parts
// scaled about their own centre. cutEmitter(name): drop an emitter outright. tune(mat, set, emitter, sim): adjust a drawn part's shading (and simulation) record in place.
function createPacker({ content, out, prefix, cut = () => false, cutEmitter = () => false, shrink = null, tune = null }) {
  // "/Game/a/b/Name.Name" or "/Game/a/b/Name.0" -> <content>/a/b/Name
  const resolve = objectPath => path.join(content, objectPath.replace(/^\/Game\//, '').replace(/\.[^./]*$/, ''));

  // Material parameters: the root Material's defaults (CachedExpressionData: scalars = RuntimeEntries, vectors = [1],
  // textures = [3]), then each instance's overrides on the way down (child wins).
  const materials = new Map();
  function material(objectPath) {
    if (materials.has(objectPath)) return materials.get(objectPath);
    const file = resolve(objectPath) + '.json';
    let info = { textures: {}, vectors: {}, scalars: {}, dynNames: [], blend: 'BLEND_Translucent', root: path.basename(file, '.json'), found: fs.existsSync(file) };
    if (info.found) {
      const m = [].concat(JSON.parse(fs.readFileSync(file))).find(e => /Material/.test(e.Type)), p = m.Properties ?? {};
      const parent = p.Parent?.ObjectPath ? material(p.Parent.ObjectPath) : null;
      if (parent) info = { ...parent, found: true, textures: { ...parent.textures }, vectors: { ...parent.vectors }, scalars: { ...parent.scalars } };
      // shortcut: a parent outside the export (Ayakashi's muzzle flash borrows Cyberknight's MFlash_Glow_MAT) leaves only the
      // instance's own params; its "Emissive Color" glow sheets are drawn additive. Export the parent to read the real blend.
      if (parent && !parent.found) info.blend = 'BLEND_Additive';
      if (m.Type === 'Material') {
        const c = m.CachedExpressionData ?? {}, names = i => (c[i ? `RuntimeEntries[${i}]` : 'RuntimeEntries']?.ParameterInfoSet ?? []).map(x => x.Name);
        names(0).forEach((n, i) => { info.scalars[n] = c.ScalarValues[i]; });
        names(1).forEach((n, i) => { const v = c.VectorValues[i]; info.vectors[n] = [v.R, v.G, v.B, v.A]; });
        names(3).forEach((n, i) => { info.textures[n] = c.TextureValues[i]?.AssetPathName; });
        info.dynNames = c.DynamicParameterNames ?? [];
        info.blend = (p.BlendMode ?? 'BLEND_Opaque').split('::').pop();
        info.root = m.Name;
      }
      for (const v of p.ScalarParameterValues ?? []) info.scalars[v.ParameterInfo.Name] = v.ParameterValue;
      for (const v of p.TextureParameterValues ?? []) if (v.ParameterValue?.ObjectPath) info.textures[v.ParameterInfo.Name] = v.ParameterValue.ObjectPath;
      for (const v of p.VectorParameterValues ?? []) info.vectors[v.ParameterInfo.Name] = [v.ParameterValue.R, v.ParameterValue.G, v.ParameterValue.B, v.ParameterValue.A];
    } else console.warn('missing material', objectPath);
    materials.set(objectPath, info);
    return info;
  }

  // texture file name -> [clamp U, clamp V, sRGB] (Unreal's AddressX/Y and SRGB; defaults Wrap and sRGB)
  const textures = new Map(), textureInfo = {};
  function texture(objectPath) {
    if (!objectPath || BLANK.test(objectPath)) return null;
    if (textures.has(objectPath)) return textures.get(objectPath);
    const src = resolve(objectPath) + '.png', name = prefix + '-tex-' + path.basename(src, '.png').toLowerCase().replace(/[^a-z0-9]+/g, '-').replace(/-$/, '') + '.png';
    if (!fs.existsSync(src)) { console.warn('missing texture', objectPath); textures.set(objectPath, null); return null; }
    fs.copyFileSync(src, path.join(out, name));
    const meta = resolve(objectPath) + '.json', p = fs.existsSync(meta) ? [].concat(JSON.parse(fs.readFileSync(meta))).find(o => /Texture/.test(o.Type))?.Properties ?? {} : {};
    textureInfo[name] = [/Clamp/.test(p.AddressX ?? ''), /Clamp/.test(p.AddressY ?? ''), p.SRGB !== false];
    textures.set(objectPath, name);
    return name;
  }

  // Which texture plays which role. Fire_MAT1-style graphs have no DissolveTex: their MainTex is the cellular dissolve noise
  // and MaskTex the shape.
  function shading(m, k, dynCount) {
    const s = m.scalars, v = m.vectors, t = m.textures;
    const tex = key => texture(t[key]), has = key => !!(t[key] && !BLANK.test(t[key]) && fs.existsSync(resolve(t[key]) + '.png'));
    const mainIsNoise = !has('DissolveTex') && has('MainTex') && has('MaskTex');
    const shapeKey = ['Param', mainIsNoise ? null : 'MainTex', 'TexMain', 'Mask', 'MaskTex', 'AlphaMask', 'Emissive Color'].find(key => key && has(key));
    const shape2Key = ['Param_1', 'Tex'].find(key => has(key) && key !== shapeKey);
    const maskKey = has('AlphaMask') && shapeKey !== 'AlphaMask' ? 'AlphaMask' : null;
    const noiseKey = mainIsNoise ? 'MainTex' : ['DissolveTex', 'TexNoise', 'ErosionTex'].find(has);
    const lutPath = t.AddColorMask && /LUT_/.test(t.AddColorMask) ? t.AddColorMask : null;
    const channel = names => { const i = m.dynNames.findIndex(n => names.includes(n)); return i >= 0 && i < dynCount ? i : -1; };
    const num = (key, def) => round(s[key] ?? def), pair = (key, def) => (v[key] ?? def).slice(0, 2).map(round);
    return {
      family: m.root, mode: /Additive/.test(m.blend) || /Swipes|Glow_01|OnceGlow|BladeSweep/.test(m.root) ? 'add' : 'translucent',
      shape: tex(shapeKey), shape2: tex(shape2Key), mask: tex(maskKey), noise: tex(noiseKey), distort: tex('DistortTex'), lut: texture(lutPath), lutRow: k,
      // dynamic parameter channels (-1 = none): dissolve threshold, U and V offsets of the shape, glow multiplier
      dyn: [channel(['Dissolve']), channel(['U Offset', 'U_Offset', 'TextureScroll', 'RandomUV', 'ManualPan']), channel(['V_Offset']), channel(['Glowing Intensity'])],
      soft: num('DissSoft', num('Dissolve_EdgeSoft', 0.2)), edge: num('DissEdgeScale', 1), alpha: num('AlphaIntensity', 1), maskPower: num('AlphaMaskPower', 1),
      gradPower: num('ColorGradientPower', 1), distortion: num('DistortIntensity', 0), colorPower: num('ColorPower', 1),
      // Main_* offsets move the alpha shape; EmissionTex_* offsets move the emission gradient (Param_1)
      offset: [round(s.Main_U_Offset ?? s.U_Offset ?? 0), round(s.Main_V_Offset ?? 0)], offset2: [round(s.EmissionTex_U_Offset ?? 0), round(s.EmissionTex_V_Offset ?? 0)],
      tile: [num('Main_U_Tiling', 1), num('Main_V_Tiling', 1)], fresnel: s.FresnelPower != null && !shapeKey ? [num('FresnelPower', 2), num('FresnelInt', 1)] : null, shape2Pan: pair('EmissionTex2UV', [0, 0]), distortPan: pair('DistortUv', [0, 0])
    };
  }

  // Cascade emitter -> simulation record (Unreal cm and axes; the runtime mirrors Y like the packed meshes).
  function simOf(sys, e, k) {
    for (const m of e.modules) m.type = m.type.replace(/_Seeded$/, '');
    const o = convertEmitter(e, 0, { mat: '' }, sys), mod = type => e.modules.find(m => m.on && m.type === type)?.props;
    const sim = {
      delay: o.delay, dur: o.duration || 1, loops: o.loops, rate: o.spawnRate, align: o.align, origin: o.origin ?? [0, 0, 0],
      bursts: (e.spawn.BurstList ?? []).map(b => [b.Count ?? 0, b.CountLow ?? -1, b.Time ?? 0]),
      rpy: dist(e.typeData?.props?.RollPitchYawRange, sys)?.c ?? [0, 0, 0],
      sub: o.subUV.some(n => n > 1) ? o.subUV : null, subRandom: o.subInterp === 'PSUVIM_Random',
      cameraOffset: o.cameraOffset ?? 0, drag: o.drag ?? 0
    };
    for (const key of ['life', 'size', 'sizeLife', 'sizeScale', 'loc', 'vel', 'accel', 'meshRot', 'rot', 'rotRate', 'color', 'alpha', 'colorLife', 'alphaLife', 'colorOver', 'alphaOver', 'subIndex', 'orbit'])
      if (o[key]) sim[key] = o[key];
    if (o.dyn) sim.dyn = o.dyn.map(([, d]) => d);
    const spin = mod('MeshRotationRate');
    if (spin) sim.meshRotRate = dist(spin.StartRotationRate, sys);
    const from = mod('LocationEmitter');
    if (from) sim.from = { name: from.EmitterName, inherit: from.InheritSourceVelocity ? from.InheritSourceVelocityScale ?? 1 : 0 };
    const pull = mod('AttractorPoint');
    if (pull) sim.attractor = { pos: dist(pull.Position, sys), range: dist(pull.Range, sys), strength: dist(pull.Strength, sys), byDistance: pull.StrengthByDistance !== false };
    // Valorant's per-chroma particle colour: a literal colour when the base entry has alpha; zero-alpha rows select channels in
    // a material graph we don't have, so those keep a white particle colour.
    const vc = mod('AresParticleModuleVariantColor') ?? e.modules.find(m => /VariantColor/.test(m.type))?.props;
    if (vc) {
      const row = [vc.BaseColor, vc.Variant1Color, vc.Variant2Color, vc.Variant3Color][k];
      sim.color = vc.BaseColor?.A > 0 && row ? { c: [row.R, row.G, row.B] } : { c: [1, 1, 1] };
      // a colour-over-life curve replaces the start colour; the variant colour is a material input, so it still multiplies in
      if (sim.colorOver && vc.BaseColor?.A > 0 && row) sim.variant = [row.R, row.G, row.B].map(round);
    }
    const life = maxOf(sim.life) || sim.dur, spawned = sim.bursts.reduce((n, b) => n + b[0], 0) + Math.ceil(sim.rate * Math.min(sim.dur, life)) + 1;
    sim.max = Math.min(MAX_PARTICLES, spawned * (sim.loops === 0 ? Math.ceil(life / sim.dur) + 1 : 1));
    return sim;
  }

  // entriesBySet: { set: [FXC entry] }; k: chroma row (0 base, 1..3 variants). Writes <prefix><suffix>.{json,bin}.
  function buildPack(suffix, k, entriesBySet, note) {
    const chunks = [], meshes = new Map();
    let size = 0;
    const mesh = objectPath => {
      if (meshes.has(objectPath)) return meshes.get(objectPath);
      const file = resolve(objectPath) + '.glb';
      if (!fs.existsSync(file)) { console.warn('missing mesh', objectPath); meshes.set(objectPath, null); return null; }
      const glb = readGlb(file), pos = [], uv = [], idx = [];
      for (const prim of glb.json.meshes[0].primitives) {
        const base = pos.length;
        for (const p of accessor(glb, prim.attributes.POSITION)) pos.push([100 * p[0], -100 * p[2], 100 * p[1]]);
        for (const t of accessor(glb, prim.attributes.TEXCOORD_0)) uv.push(t);
        for (const [i] of accessor(glb, prim.indices)) idx.push(base + i);
      }
      assert.ok(pos.length < 65536, objectPath + ' needs 32-bit indices');
      const bytes = Buffer.alloc(pos.length * 20 + Math.ceil(idx.length / 2) * 4);
      pos.flat().forEach((v, i) => bytes.writeFloatLE(v, i * 4));
      uv.flat().forEach((v, i) => bytes.writeFloatLE(v, pos.length * 12 + i * 4));
      idx.forEach((v, i) => bytes.writeUInt16LE(v, pos.length * 20 + i * 2));
      const lo = [0, 1, 2].map(k => Math.min(...pos.map(p => p[k]))), hi = [0, 1, 2].map(k => Math.max(...pos.map(p => p[k])));
      const entry = { offset: size, verts: pos.length, indices: idx.length, center: lo.map((v, k) => (v + hi[k]) / 2) };
      chunks.push(bytes); size += bytes.length;
      meshes.set(objectPath, entry);
      return entry;
    };
    const sets = {};
    for (const [set, entries] of Object.entries(entriesBySet)) {
      sets[set] = [];
      for (const [group, entry] of entries.entries()) {
        const sys = loadSystem(resolve(entry.system) + '.json');
        const raw = JSON.parse(fs.readFileSync(sys.file));
        const lodOn = e => sys.get(raw.find(o => o.Name === e.object)?.Properties?.LODLevels?.[0])?.Properties?.bEnabled !== false;
        const groupParts = [];
        for (const e of sys.emitters) {
          if (!lodOn(e) || cutEmitter(e.name)) continue;
          groupParts.push({ e, sim: simOf(sys, e, k) });
        }
        // Hidden emitters (no material drawn, e.g. "Source" with DefaultParticle) only stay as spawn sources for LocationEmitter.
        const sources = new Set(groupParts.map(p => p.sim.from?.name).filter(Boolean));
        for (const { e, sim } of groupParts) {
          const matPath = e.req.Material?.ObjectPath;
          // a missing material, or a shape texture that lives outside the export, would draw as a flat card or disc: skip it
          const m = matPath && !/DefaultParticle/.test(matPath) ? material(matPath) : null, mat = m && shading(m, k, sim.dyn?.length ?? 0);
          const lost = m && (!m.found || (!mat.shape && !mat.fresnel && Object.values(m.textures).some(t => t && !BLANK.test(t) && !fs.existsSync(resolve(t) + '.png'))));
          const drawn = e.enabled && m && !lost && !cut(set, [m?.root, mat?.family, mat?.shape].join(' '));
          if (!drawn && !sources.has(e.name)) continue;
          const kind = e.typeData?.type === 'ParticleModuleTypeDataMesh' ? 'mesh' : 'sprite';
          const part = {
            system: sys.name, emitter: e.name, owner: entry.owner, attach: entry.attach, group,
            spawnOffset: entry.spawnOffset, spawnRotation: entry.spawnRotation, kind, hidden: !drawn, ...(entry.portal != null && { portal: entry.portal }),
            delay: round(sim.delay + (sim.bursts[0]?.[2] ?? 0) * sim.dur), life: round(maxOf(sim.life) || sim.dur),
            material: matPath?.split('/').pop().split('.')[0] ?? null, color: { standard: [1, 1, 1] }, sim
          };
          if (drawn) {
            part.mat = mat;
            tune?.(mat, set, e.name, sim);
            if (!part.mat.shape && kind === 'sprite') part.mat.shape = null; // runtime falls back to a radial glow
          }
          if (kind === 'mesh') {
            const g = mesh(e.typeData.props.Mesh.ObjectPath);
            if (!g) continue;
            Object.assign(part, { mesh: e.typeData.mesh, offset: g.offset, verts: g.verts, indices: g.indices });
            if (shrink?.test.test(part.mesh)) { // scale the emitter about the mesh's own centre, so it stays put
              const turn = sim.meshRot?.c ?? [0, 0, 0], q = rotatorQuat(sim.rpy[0] + 360 * turn[0], sim.rpy[1] + 360 * turn[1], sim.rpy[2] + 360 * turn[2]);
              const s = sim.size?.c ?? [1, 1, 1], at = sim.origin.map((v, i) => (v + (sim.loc?.c?.[i] ?? 0)) * (i === 1 ? -1 : 1));
              const center = at.map((v, i) => v + qrot(q, g.center.map((c, j) => c * (s[j] ?? s[0])))[i]);
              part.shrink = [shrink.scale, ...center.map(round)];
            }
          }
          sets[set].push(part);
        }
        // LocationEmitter links -> index of the source part in this set (same FXC entry)
        for (const part of sets[set]) if (part.group === group && part.sim.from) {
          const i = sets[set].findIndex(p => p.group === group && p.emitter === part.sim.from.name);
          assert.ok(i >= 0, `${set} ${part.system}/${part.emitter}: source ${part.sim.from.name} missing`);
          part.sim.from.index = i;
        }
      }
    }
    const stem = prefix + suffix;
    fs.writeFileSync(path.join(out, stem + '.bin'), Buffer.concat(chunks));
    fs.writeFileSync(path.join(out, stem + '.json'), JSON.stringify({ note, textures: textureInfo, sets }));
    return { stem, sets, bytes: size };
  }

  return { resolve, buildPack, texture, textureCount: () => [...textures.values()].filter(Boolean).length };
}

module.exports = { createPacker, cleanKeys, qmul, qrot };
