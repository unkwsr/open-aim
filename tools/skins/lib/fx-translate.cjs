'use strict';
// Translates a weapon skin's cooked effect data (FXC blueprints, Cascade systems, materials,
// textures and meshes) into an AimVal vfx descriptor plus the texture and mesh files it names.
//
// Events come from the EffectContainerOverrides of the skin's level and chroma blueprints. Each
// chroma folder (Chromas/v1, v2 ...) is one variant; the unsuffixed FXCs are the standard set.
// Emitters become mesh, sprite or beam effects. Material parameters that follow Riot's VFX
// function naming (Opacity, Opacity Layer N, UVScale, UVScroll, UVRotate, UVWave, FloatPower,
// Distortion, LinearGradient, Fresnel, RadialGradientExponential, turbine, IridescenceVFX, LUT)
// map one to one onto descriptor fields; everything else is listed in the report.
const fs = require('node:fs');
const path = require('node:path');
const { emitters, fxcParticles } = require('./cascade.cjs');
const { createAssets } = require('./ue-assets.cjs');
const { readPng } = require('./png.cjs');
const { readGlb } = require('./glb.cjs');

const EVENTS = [
  [/WhileEquipped|_Idle/i, 'idle'],
  [/Equip/i, 'equip'],
  [/Fire/i, 'fire'],
  [/Reload/i, 'reload'],
  [/Inspect/i, 'inspect']
];
// Seconds an effect stays up when Cascade gives it no finite lifetime (loops until the
// component is destroyed with the animation).
const EVENT_SECONDS = { fire: 0.15, equip: 1.2, reload: 2.4, inspect: 4.2 };
const LAYER_NAMES = ['Opacity', 'Opacity Layer 1', 'Opacity Layer 2'];
const IGNORED_PARAMETERS = new Set(['RefractionDepthBias', 'Diffuse Offset', 'Static V Offset',
  'Depth Fade Distance', 'ParticleTime', 'Metallic', 'Roughness']);

function slug(value) {
  return String(value).toLowerCase().replace(/[^a-z0-9]+/g, '-').replace(/^-|-$/g, '');
}

const round = value => Math.round(value * 1e6) / 1e6;
const roundAll = values => values.map(round);
const turns = value => round(value * 360);

function eventOf(baseClassPath) {
  // Test the class name only: every path contains "/Equippables/".
  const baseClass = String(baseClassPath).split('/').pop();
  if (/Tracer/i.test(baseClass)) return null;
  for (const [pattern, event] of EVENTS) if (pattern.test(baseClass)) return event;
  return null;
}

function folderOf(objectPath) {
  return /\/Chromas\/([^/]+)\//.exec(objectPath)?.[1] || '';
}

function tableValues(dist) {
  return dist?.Table?.Values || null;
}

// Blueprints that carry EffectContainerOverrides under the skin root, levels first (by level
// number) then chromas, which is the order Riot applies them in.
function overrideBlueprints(work, root) {
  const base = path.join(work, 'json', 'ShooterGame/Content', root.replace(/^\/Game\//, ''));
  const found = [];
  const walk = dir => {
    if (!fs.existsSync(dir)) return;
    for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
      const full = path.join(dir, entry.name);
      if (entry.isDirectory()) walk(full);
      else if (entry.name.endsWith('.json') &&
        fs.readFileSync(full, 'utf8').includes('"EffectContainerOverrides"')) found.push(full);
    }
  };
  walk(base);
  const rank = file => {
    const level = /_Lv(\d+)_Skin\.json$/i.exec(file);
    return level ? Number(level[1]) : 100;
  };
  return found.sort((a, b) => rank(a) - rank(b) || (a < b ? -1 : 1));
}

// variant folder -> event -> FXC package path
function eventSets(work, root) {
  const overrides = [];
  for (const file of overrideBlueprints(work, root)) {
    for (const entry of JSON.parse(fs.readFileSync(file, 'utf8'))) {
      for (const item of entry.Properties?.EffectContainerOverrides || []) {
        const event = eventOf(item.Key);
        const target = item.Value?.ObjectPath;
        if (event && target) overrides.push({ event, target, source: path.basename(file, '.json') });
      }
    }
  }
  const folders = [...new Set(overrides.map(o => folderOf(o.target)))].sort();
  const sets = {};
  for (const folder of folders.includes('') ? folders : ['', ...folders]) {
    const set = {};
    for (const o of overrides) if (folderOf(o.target) === folder) set[o.event] = o.target;
    sets[folder] = set;
  }
  // A variant without its own FXC for an event uses the standard one.
  for (const [folder, set] of Object.entries(sets)) {
    if (!folder) continue;
    for (const [event, target] of Object.entries(sets[''])) if (!set[event]) set[event] = target;
  }
  return sets;
}

function createTranslator({ work, prefix, codename, report }) {
  const assets = createAssets(work);
  const textures = {};
  const textureKeys = new Map();
  const meshes = {};
  const meshColor = new Map();
  const pngStats = new Map();

  function stats(file) {
    if (!pngStats.has(file)) {
      const png = readPng(file);
      const range = [[255, 0], [255, 0], [255, 0], [255, 0]];
      for (let i = 0; i < png.rgba.length; i += 4) {
        for (let c = 0; c < 4; c++) {
          const v = png.rgba[i + c];
          if (v < range[c][0]) range[c][0] = v;
          if (v > range[c][1]) range[c][1] = v;
        }
      }
      pngStats.set(file, range.map(([lo, hi]) => hi - lo));
    }
    return pngStats.get(file);
  }

  // Registers a texture for packing and returns its descriptor name. Masks end in "-orm" so the
  // importer keeps them linear; the layer's srgb flag linearizes in the shader like Unreal does.
  function texture(objectPath, use) {
    const info = assets.textureInfo(objectPath);
    if (!info.png) {
      report.missing.push('texture ' + objectPath);
      return null;
    }
    let channel = use;
    if (use === 'mask') {
      const [r, , , a] = stats(info.png);
      channel = a > 8 && r <= 8 ? 'a' : 'r';
    }
    const key = info.png + '|' + channel;
    if (textureKeys.has(key)) return { name: textureKeys.get(key), info };
    const stem = slug(assets.stem(objectPath));
    const color = channel === 'rgb';
    let name = prefix + stem + (channel === 'a' ? '-a' : channel === 'ar' ? '-ar' : '') +
      (color ? '' : '-orm') + '.png';
    for (let n = 2; textures[name]; n++) {
      name = prefix + stem + '-' + n + (color ? '' : '-orm') + '.png';
    }
    textures[name] = { file: info.png, channel };
    textureKeys.set(key, name);
    return { name, info };
  }

  function mesh(objectPath) {
    const file = assets.file('gltf', objectPath, '.glb');
    if (!file) {
      report.missing.push('mesh ' + objectPath);
      return null;
    }
    const name = slug(assets.stem(objectPath));
    if (!meshes[name]) {
      meshes[name] = { file };
      const glb = readGlb(file);
      const attributes = glb.json?.meshes?.flatMap(m => m.primitives.map(p => Object.keys(p.attributes))).flat() || [];
      meshColor.set(name, attributes.some(a => /COLOR/.test(a)));
    }
    return name;
  }

  // Material -> layers, shading features and the color spec for one variant.
  function material(objectPath, ctx) {
    const m = assets.material(objectPath);
    const used = new Set();
    const s = (name, fallback) => {
      if (m.scalar.has(name)) {
        used.add(name);
        return m.scalar.get(name);
      }
      return fallback;
    };
    const sw = name => {
      if (m.switch.has(name)) used.add(name);
      return m.switch.get(name);
    };
    const tex = name => {
      if (!m.texture.has(name)) return '';
      used.add(name);
      const value = assets.texturePath(m.texture.get(name));
      return /TEMPLATE|00_Debug_TEX|00_White_DIFF/i.test(value) ? '' : value;
    };
    // Normal maps and color ramps (LUTs, iridescence gradients) never act as opacity masks.
    const colorRamps = new Set([...m.texture.keys()].filter(n => /LUT|Iridescence/i.test(n))
      .map(n => assets.texturePath(m.texture.get(n))));
    const maskable = value => value && !colorRamps.has(value) && !/LUT|Iridescence/i.test(value) &&
      !/Normalmap/i.test(assets.textureInfo(value).compression || '') && !/_NM(_|$)|Normal/i.test(assets.stem(value));
    const vec = name => {
      if (!m.vector.has(name)) return null;
      used.add(name);
      const v = m.vector.get(name);
      return [v.R, v.G, v.B, v.A];
    };
    const out = { notes: [] };
    const fn = m.functions;

    if (m.scalar.has('Blade Power')) {
      out.turbine = {
        bladePower: s('Blade Power', 1), bladeAdd: s('Blade add', 0), bladeMult: s('Blade Mult', 1),
        additivePower: s('Additive Power', 10), additiveMult: s('Additive Mult', 5),
        gradientPower: s('Gradient Power', 1), gradientMult: s('Gradient Mult', 2), add: s('Add', 0),
        subPower: s('Sub Power', 50), subMult: s('Sub Mult', 1),
        // Only the base turbine material squares the blade term; the chroma copies (iridescence or
        // LUT colored) multiply it by the particle alpha instead.
        square: !fn.has('IridescenceVFX') && !tex('LUT') && !tex('Color LUT')
      };
      out.vertexColor = true;
    } else if (fn.has('RadialGradientExponential') && m.scalar.has('Radius')) {
      out.radial = {
        radius: s('Radius', 0), density: s('Density', 1), noiseRadius: s('Noise_Radius', 0),
        noiseDensity: s('Noise_Density', 1), mult: s('Fresnel Mult', 1), power: s('Fresnel Power', 1)
      };
      out.vertexColor = true;
    }

    // Opacity layers.
    const layers = [];
    const hasRotateParam = LAYER_NAMES.some(n => m.scalar.has(n + ' UVRotate Rotate'));
    for (const layerName of LAYER_NAMES) {
      const texturePath = tex(layerName);
      if (!texturePath) continue;
      const registered = texture(texturePath, ctx.emission ? 'ar' : 'mask');
      if (!registered) continue;
      const layer = { texture: registered.name };
      const p = layerName + ' ';
      const scale = [s(p + 'UVScale Scale U', 1), s(p + 'UVScale Scale V', 1)];
      const offset = [s(p + 'UVScale Offset U', 0), s(p + 'UVScale Offset V', 0)];
      const scroll = [s(p + 'UVScroll Scroll U', 0), s(p + 'UVScroll Scroll V', 0)];
      const hasScale = m.scalar.has(p + 'UVScale Scale U');
      if (layers.length && !out.radial) {
        const gradient = /AlphaGradient|Gradient/i.test(texturePath);
        layer.op = gradient ? 'multiply' : 'add';
      }
      if (fn.has('UVPolar') && hasScale && !out.radial && !out.turbine) layer.polar = true;
      if (m.switch.has(p + 'UVScale Scale Center')) layer.center = !!sw(p + 'UVScale Scale Center');
      if (scale[0] !== 1 || scale[1] !== 1) layer.scale = roundAll(scale);
      if (offset[0] || offset[1]) layer.offset = roundAll(offset);
      if (scroll[0] || scroll[1]) layer.scroll = roundAll(scroll);
      const rotate = m.scalar.has(p + 'UVRotate Rotate') ? s(p + 'UVRotate Rotate', 0) : null;
      if (rotate !== null) {
        const r = ((1 - rotate) % 1 + 1) % 1;
        if (r) layer.rotate = round(r);
      } else if (fn.has('UVRotate90') && !hasRotateParam && !layers.length) {
        layer.rotate = 0.25;
      }
      const power = s(p + 'FloatPower Exp', 1);
      if (power !== 1) layer.power = power;
      if (registered.info.clamp) layer.clamp = true;
      layer.srgb = registered.info.srgb;
      const waveAmp = [s(p + 'UVWave U Amp', 0), s(p + 'UVWave V Amp', 0)];
      if (!layers.length && (waveAmp[0] || waveAmp[1])) {
        layer.waveX = [s(p + 'UVWave U Period', 1), s(p + 'UVWave U Speed', 0), waveAmp[0]];
        layer.waveY = [s(p + 'UVWave V Period', 1), s(p + 'UVWave V Speed', 0), waveAmp[1]];
      }
      layers.push(layer);
    }
    // Materials outside the Opacity naming: a single texture parameter or the base material's
    // own referenced texture.
    if (!layers.length && !out.turbine && !out.radial) {
      const fallbackName = ['Emissive Color', 'Texture', 'Alpha_Base', 'Opacity Mask', 'Mask']
        .find(n => maskable(tex(n)));
      const fallback = fallbackName ? tex(fallbackName)
        : (m.referenced || []).map(r => assets.texturePath(r) || r)
          .find(r => typeof r === 'string' && !/TEMPLATE|00_Debug|DebugNumber|00_White|DefaultDiffuse/i.test(r) && maskable(r));
      if (fallback) {
        const registered = texture(fallback, ctx.emission ? 'ar' : 'mask');
        if (registered) {
          const layer = { texture: registered.name };
          if (registered.info.clamp) layer.clamp = true;
          layer.srgb = registered.info.srgb;
          layers.push(layer);
          out.notes.push('layer from ' + (fallbackName || 'referenced texture') + ' ' + assets.stem(fallback));
        }
      }
    }
    if (out.radial && layers.length) {
      // The radial shader reads only the first layer's transform (polar fire noise).
      layers.splice(1);
      delete layers[0].polar;
    }
    out.layers = layers;

    const distortPath = tex('DistortUV_Base') || tex('Distortion');
    if (distortPath && m.scalar.has('DistortUV_Base_Multiply')) {
      const registered = texture(distortPath, 'rg');
      if (registered) {
        out.distort = {
          texture: registered.name,
          scale: [1, 1],
          scroll: roundAll([s('Distortion UVScroll Scroll U', 0), s('Distortion UVScroll Scroll V', 0)]),
          // Unreal remaps the distortion sample to -1..1 before the multiply.
          strength: round(s('DistortUV_Base_Multiply', 0) * 2),
          srgb: registered.info.srgb
        };
        for (const layer of layers) layer.clip = true;
      }
    }
    if (!out.turbine && !out.radial && fn.has('LinearGradient')) {
      out.gradient = [s('Gradient Mult', 1), s('Gradient Power', 1)];
    }
    if (!layers.length && !out.turbine && !out.radial && m.scalar.has('Fresnel Mult')) {
      out.fresnel = [s('Fresnel Mult', 1), s('Fresnel Power', 1)];
      out.fresnelSchlick = true;
    }

    // Color.
    const colorA = vec('ColorA');
    const colorB = vec('ColorB');
    const textureMult = s('Texture Mult', 1);
    const iridescence = tex('Iridescence Gradient');
    const lut = tex('Color LUT') || tex('LUT');
    if (colorA && colorB) {
      out.color = { rgb: roundAll(colorB.slice(0, 3)), lowRgb: roundAll(colorA.slice(0, 3)) };
      out.textureEmission = true;
    } else if (iridescence && fn.has('IridescenceVFX') && sw('Iridescence') !== false) {
      const registered = texture(iridescence, 'rgb');
      const alpha = Math.max(ctx.alpha * textureMult, 1e-3);
      out.color = {
        rgb: roundAll(ctx.rgb),
        gradient: registered?.name,
        gradientScale: s('Camera View Scale', 1),
        gradientOffset: s('Static U Offset', 0),
        gradientV: round(s('Opacity Offset', 0.5) / alpha),
        glowIntensity: round(Math.max(0, s('Iridescence Glow Intensity', 1) - 1) / alpha)
      };
      const exponent = s('Iridescence Power', 1);
      if (exponent !== 1) out.color.exponent = exponent;
      const saturation = s('Saturation', 0);
      if (saturation) {
        out.color.saturation = saturation;
        out.color.saturationMultiplier = s('Saturation Multiplier', 1);
      }
    } else if (lut) {
      const registered = texture(lut, 'rgb');
      out.color = {
        rgb: roundAll(ctx.rgb), lut: registered?.name,
        exponent: s('LUT Exponent', s('Exponent', 1)),
        saturation: s('Saturation', 0), saturationMultiplier: s('Saturation Multiplier', 1),
        rampFloor: false
      };
    } else {
      out.color = roundAll(ctx.rgb);
    }
    out.alphaScale = textureMult;

    for (const kind of ['scalar', 'vector', 'texture']) {
      for (const name of m[kind].keys()) {
        if (!used.has(name) && !IGNORED_PARAMETERS.has(name)) {
          report.unmapped[m.name] ??= new Set();
          report.unmapped[m.name].add(name);
        }
      }
    }
    report.functions[m.name] = [...fn].sort().join(',');
    out.blend = m.blend;
    out.twoSided = m.twoSided;
    out.chain = m.chain;
    return out;
  }

  function sizeScale(e) {
    const values = tableValues(e.props.SizeScale?.SizeScale);
    return values ? [values[0], values[1] ?? values[0], values[2] ?? values[0]] : [1, 1, 1];
  }

  // One emitter -> one effect (or null with a reason in the report).
  function emitter(e, system, event, variant) {
    const where = `${variant || 'standard'} ${event} ${system.system}/${e.emitter}`;
    if (!e.enabled) return null;
    if (!e.materialPath) {
      report.skipped.push(where + ': no material');
      return null;
    }
    if (e.props.TypeDataBeam2 || e.props.TypeDataRibbon || e.props.TypeDataAnimTrail) {
      report.skipped.push(where + ': beam or ribbon type data');
      return null;
    }
    const scale = sizeScale(e);
    const size = e.size.map((v, i) => v * scale[i]);
    if (Math.max(...size.map(Math.abs)) <= 0) {
      report.skipped.push(where + ': zero size');
      return null;
    }
    const colorScale = tableValues(e.props.ColorScaleOverLife?.ColorScaleOverLife) || [1, 1, 1];
    const rgb = e.color.map((v, i) => v * (colorScale[i] ?? 1));
    const origin = e.props.Required?.EmitterOrigin;
    const location = e.location.map((v, i) => v + (system.offset[i] || 0) +
      (origin ? [origin.X, origin.Y, origin.Z][i] : 0));
    const emission = /MFlash_Main/i.test(e.material) ||
      !!assets.material(e.materialPath).vector.has('ColorA');
    const mat = material(e.materialPath, { rgb, alpha: e.alpha, emission });
    if (!mat.layers.length && !mat.turbine && !mat.radial && !mat.fresnel) {
      report.skipped.push(where + ': material ' + e.material + ' has no mapped texture or shading');
      return null;
    }
    // FXCs attach muzzle effects to the MuzzlePoint socket; the viewmodel rig names the animated
    // bone Muzzle and resolves it to MuzzlePoint where only that exists.
    const effect = { bone: system.attach === 'MuzzlePoint' ? 'Muzzle' : system.attach || 'Root' };
    const lock = String(e.props.OrientationAxisLock?.LockAxisFlags || '').replace(/^.*EPAL_/, '');
    if (e.kind === 'mesh') {
      const name = mesh(e.meshPath);
      if (!name) return null;
      effect.type = 'mesh';
      effect.mesh = name;
      if (location.some(Boolean)) effect.location = roundAll(location);
      // TypeDataMesh carries a fixed roll, pitch, yaw in degrees on top of MeshRotation (turns).
      const fixed = tableValues(e.props.TypeDataMesh?.RollPitchYawRange) || [0, 0, 0];
      const rotation = e.rotation.map((v, i) => round(turns(v) + (fixed[i] || 0)));
      if (rotation.some(Boolean)) effect.rotation = rotation;
      if (size.some(v => Math.abs(v - 1) > 1e-6)) effect.size = roundAll(size);
      if (!mat.twoSided) effect.cull = 'back';
      if (meshColor.get(name) && mat.vertexColor) effect.vertexColor = true;
    } else {
      // Spawn size: SizeMultiplyLife's first key scales the particle at birth.
      const born = tableValues(e.props.SizeMultiplyLife?.LifeMultiplier);
      if (born) for (let i = 0; i < 2; i++) size[i] *= born[i] ?? 1;
      if (!size[1]) size[1] = size[0];
      const spinValues = tableValues(e.props.Rotation?.StartRotation) || [0];
      const spin = spinValues.reduce((a, b) => a + b, 0) / spinValues.length;
      const quarter = Math.abs((Math.abs(spin) % 0.5) - 0.25) < 0.05;
      // Only ROTATE_ locks keep the sprite on an axis. Facing locks (X, NEGATIVE_X) face down the
      // barrel, which is toward the first person camera, so they become camera facing sprites.
      const axis = lock.startsWith('ROTATE_') ? lock.slice('ROTATE_'.length).toLowerCase() : '';
      // The lock axis lies along sprite X for an X lock and sprite Y for a Z lock. Rotating the
      // sprite's local X and Y by the start rotation and projecting them onto that axis tells
      // which side runs along the axis and which way PivotOffset pushes it (+ is forward).
      const angle = spin * 2 * Math.PI;
      // The Z lock frame turns the other way round (checked against the idle arc, which rises).
      const onAxis = axis === 'z'
        ? [-Math.sin(angle), Math.cos(angle)]
        : [Math.cos(angle), -Math.sin(angle)];
      const alongY = Math.abs(onAxis[1]) > Math.abs(onAxis[0]);
      const length = alongY ? size[1] : size[0];
      const width = alongY ? size[0] : size[1];
      const forward = (alongY ? e.pivot[1] : e.pivot[0]) * Math.sign(alongY ? onAxis[1] : onAxis[0]);
      effect.type = axis && Math.abs(forward) >= 0.45 ? 'beam' : 'sprite';
      if (location.some(Boolean)) effect.location = roundAll(location);
      if (axis) effect.axis = axis;
      effect.extent = roundAll(axis ? [width, length] : quarter ? [size[1], size[0]] : [size[0], size[1]]);
      // Beams run from t = 0 at the pivot; sprites shift by pivot * length.
      if (effect.type === 'beam') effect.pivot = round(0.5 - forward);
      else if (axis && forward) effect.pivot = round(forward);
      const [columns, rows] = e.subUv;
      if ((e.props.SubUV || e.props.SubUVMovie) && columns * rows > 1) effect.flipbook = [columns, rows];
    }
    effect.alpha = round(e.alpha * mat.alphaScale);
    if (mat.layers.length) effect.layers = mat.layers;
    for (const key of ['distort', 'gradient', 'fresnel', 'fresnelSchlick', 'radial', 'turbine', 'textureEmission']) {
      if (mat[key] !== undefined) effect[key] = mat[key];
    }
    effect.color = mat.color;
    effect.on = [event];
    if (event !== 'idle') {
      const duration = e.duration > 0 ? e.duration : 0;
      const continuous = (e.rate?.[0] || 0) > 0;
      let life = e.lifetime > 0 ? e.lifetime : duration || EVENT_SECONDS[event];
      if (continuous && duration) life = duration + (e.lifetime > 0 ? e.lifetime : 0);
      if (continuous && !duration) life = EVENT_SECONDS[event];
      effect.lifetime = round(Math.min(life, EVENT_SECONDS[event] * 2));
      if (e.delay > 0) effect.delay = round(e.delay);
    }
    effect.source = `${system.system}/${e.emitter} (${mat.chain.join(' < ')})`;
    if (mat.notes.length) effect.notes = mat.notes;
    return effect;
  }

  // All effects for one variant: { key: effect }.
  function variantEffects(set, variant, options) {
    const effects = {};
    for (const [event, fxcPath] of Object.entries(set)) {
      const fxc = assets.load(fxcPath);
      if (!fxc) {
        report.missing.push('fxc ' + fxcPath);
        continue;
      }
      for (const system of fxcParticles(fxc)) {
        if (codename && !system.systemPath.toLowerCase().includes(codename.toLowerCase()) &&
          !options.includeGeneric) {
          report.skipped.push(`${variant || 'standard'} ${event} ${system.system}: generic weapon effect`);
          continue;
        }
        const document = assets.load(system.systemPath);
        if (!document) {
          report.missing.push('system ' + system.systemPath);
          continue;
        }
        const seen = new Map();
        for (const e of emitters(document)) {
          // Later LOD levels repeat the emitter; keep LOD 0.
          const lodKey = e.emitter + '|' + e.materialPath + '|' + e.meshPath;
          if (seen.has(lodKey)) continue;
          seen.set(lodKey, true);
          const effect = emitter(e, system, event, variant);
          if (!effect) continue;
          let key = slug(`${event}-${e.emitter || 'emitter'}`);
          for (let n = 2; effects[key]; n++) key = slug(`${event}-${e.emitter || 'emitter'}-${n}`);
          effects[key] = effect;
        }
      }
    }
    return effects;
  }

  return { variantEffects, textures, meshes, assets };
}

const SKIP_COMPARE = new Set(['color', 'source', 'notes']);

// Folds per-variant effect maps into one descriptor: the first variant is the base, others become
// "chroma" overrides of the fields that differ, and colors become per-chroma color specs.
function merge(perVariant, order) {
  const effects = {};
  const keys = [];
  for (const id of order) for (const key of Object.keys(perVariant[id])) if (!keys.includes(key)) keys.push(key);
  for (const key of keys) {
    const baseId = order.find(id => perVariant[id][key]);
    const base = perVariant[baseId][key];
    const effect = { ...base, color: {} };
    delete effect.source;
    delete effect.notes;
    const chroma = {};
    for (const id of order) {
      const variant = perVariant[id][key];
      if (!variant) {
        chroma[id] = { alpha: 0 };
        effect.color[id] = [0, 0, 0];
        continue;
      }
      effect.color[id] = variant.color;
      if (id === baseId) continue;
      const override = {};
      for (const field of new Set([...Object.keys(base), ...Object.keys(variant)])) {
        if (SKIP_COMPARE.has(field)) continue;
        if (JSON.stringify(base[field]) !== JSON.stringify(variant[field])) {
          override[field] = variant[field] ?? (field === 'layers' ? [] : null);
        }
      }
      for (const field of Object.keys(override)) if (override[field] === null) delete override[field];
      if (Object.keys(override).length) chroma[id] = override;
    }
    if (Object.keys(chroma).length) effect.chroma = chroma;
    effects[key] = effect;
  }
  return effects;
}

// Bones that idle effects attach to (other than the root and the muzzle) loop in the cosmetic
// idle clip and must keep that motion during other clips.
function idleBones(effects) {
  const bones = new Set();
  for (const effect of Object.values(effects)) {
    if (effect.on.includes('idle') && !/^(Root|MuzzlePoint|Muzzle)$/.test(effect.bone)) bones.add(effect.bone);
  }
  return [...bones].sort();
}

// work: extracted folder; root: the skin's /Game root; codename: filters out generic weapon
// systems; variants: [{ id, folder }] with folder '' for the standard set.
function translate({ work, family, prefix, root, codename, variants, includeGeneric = false }) {
  const report = { missing: [], skipped: [], unmapped: {}, functions: {}, sets: {} };
  const sets = eventSets(work, root);
  const list = variants || Object.keys(sets).map(folder => ({ id: folder || 'standard', folder }));
  const translator = createTranslator({ work, prefix: prefix || family + '-vfx-', codename, report });
  const perVariant = {};
  for (const { id, folder } of list) {
    const set = sets[folder] || sets[''];
    report.sets[id] = set;
    perVariant[id] = translator.variantEffects(set, folder, { includeGeneric });
  }
  const order = list.map(v => v.id);
  const effects = merge(perVariant, order);
  for (const id of Object.keys(report.unmapped)) report.unmapped[id] = [...report.unmapped[id]].sort();
  const descriptor = {
    skin: family,
    idleBones: idleBones(effects),
    bloom: { threshold: 1, strength: 0.4, smoothness: 0.1, size: 0.4 },
    levels: { base: [], vfx: Object.keys(effects), finisher: [] },
    effects
  };
  return { descriptor, textures: translator.textures, meshes: translator.meshes, report, perVariant };
}

module.exports = { translate, eventSets, merge, slug };
