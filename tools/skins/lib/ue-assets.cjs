'use strict';
// Resolves cooked package paths in an extracted work folder (json, actorx, gltf) and reads
// material parameters along the full parent chain. Lookups go by exact package path because
// chroma folders reuse asset names (a stem lookup can return another chroma's material).
const fs = require('node:fs');
const path = require('node:path');

function createAssets(work) {
  const cache = new Map();

  // '/Game/A/B.B' or "Material'/Game/A/B.B'" -> 'ShooterGame/Content/A/B'
  function relative(objectPath) {
    let text = String(objectPath || '');
    const quoted = /'([^']+)'/.exec(text);
    if (quoted) text = quoted[1];
    text = text.replace(/\.\d+$/, '').replace(/\.[^/.]+$/, '');
    if (text.startsWith('/Game/')) return 'ShooterGame/Content/' + text.slice(6);
    if (text.startsWith('/Engine/')) return 'Engine/Content/' + text.slice(8);
    return null;
  }

  function file(kind, objectPath, ext) {
    const rel = relative(objectPath);
    if (!rel) return null;
    const full = path.join(work, kind, rel + ext);
    return fs.existsSync(full) ? full : null;
  }

  function load(objectPath) {
    const full = file('json', objectPath, '.json');
    if (!full) return null;
    if (!cache.has(full)) cache.set(full, JSON.parse(fs.readFileSync(full, 'utf8')));
    return cache.get(full);
  }

  function stem(objectPath) {
    const rel = relative(objectPath);
    return rel ? rel.split('/').pop() : String(objectPath || '').split(/[/.']/).filter(Boolean).pop();
  }

  // Parameter values from CachedExpressionData. CUE4Parse writes one RuntimeEntries block per
  // parameter type: 0 scalar, 1 vector, 3 texture, 7 static switch.
  function cachedParameters(entry, into) {
    const cached = entry.CachedExpressionData || {};
    const slots = [[0, 'scalar', 'ScalarValues'], [1, 'vector', 'VectorValues'],
      [3, 'texture', 'TextureValues'], [7, 'switch', 'StaticSwitchValues']];
    for (const [index, kind, key] of slots) {
      const block = cached[index ? `RuntimeEntries[${index}]` : 'RuntimeEntries'] || {};
      const values = cached[key] || [];
      (block.ParameterInfoSet || []).forEach((info, i) => {
        if (i < values.length) into[kind].set(info.Name, values[i]);
      });
    }
    for (const info of cached.FunctionInfos || []) {
      const name = stem(info.Function?.ObjectPath || info.Function?.ObjectName);
      if (name) into.functions.add(name);
    }
    for (const name of cached.DynamicParameterNames || []) into.dynamic.push(name);
  }

  const materials = new Map();
  function material(objectPath) {
    const key = relative(objectPath);
    if (!key) return null;
    if (materials.has(key)) return materials.get(key);
    const result = {
      path: key, name: key.split('/').pop(), chain: [], scalar: new Map(), vector: new Map(),
      texture: new Map(), switch: new Map(), functions: new Set(), dynamic: [], blend: '',
      twoSided: false, missing: false
    };
    materials.set(key, result);
    const walk = (pathName, depth) => {
      const document = load(pathName);
      const entry = document?.find(e => e.Type === 'Material' || /MaterialInstance/.test(e.Type));
      if (!entry) {
        result.chain.push('(missing ' + stem(pathName) + ')');
        result.missing = true;
        return;
      }
      const properties = entry.Properties || {};
      if (properties.Parent && depth < 8) walk(properties.Parent.ObjectPath || properties.Parent.ObjectName, depth + 1);
      result.chain.unshift(stem(pathName));
      cachedParameters(entry, result);
      for (const item of properties.ScalarParameterValues || []) {
        result.scalar.set(item.ParameterInfo?.Name, item.ParameterValue);
      }
      for (const item of properties.VectorParameterValues || []) {
        result.vector.set(item.ParameterInfo?.Name, item.ParameterValue);
      }
      for (const item of properties.TextureParameterValues || []) {
        result.texture.set(item.ParameterInfo?.Name, item.ParameterValue);
      }
      for (const item of properties.StaticParameters?.StaticSwitchParameters || []) {
        result.switch.set(item.ParameterInfo?.Name, item.Value);
      }
      if (properties.BlendMode) result.blend = properties.BlendMode;
      if (properties.BasePropertyOverrides?.BlendMode) result.blend = properties.BasePropertyOverrides.BlendMode;
      if (properties.TwoSided !== undefined) result.twoSided = !!properties.TwoSided;
      // A base material's own texture references, for materials with no texture parameters.
      if (entry.Type === 'Material') {
        result.referenced = (entry.CachedExpressionData?.ReferencedTextures ||
          entry.ReferencedTextures || [])
          .map(ref => ref?.ObjectPath || ref?.ObjectName).filter(Boolean);
      }
    };
    walk(objectPath, 0);
    return result;
  }

  // Texture asset flags: Unreal stores SRGB only when false, and clamp per axis.
  function textureInfo(objectPath) {
    const document = load(objectPath);
    const entry = document?.find(e => /^Texture/.test(e.Type));
    const properties = entry?.Properties || {};
    return {
      found: !!entry,
      srgb: properties.SRGB !== false,
      clamp: properties.AddressX === 'TA_Clamp' || properties.AddressY === 'TA_Clamp',
      compression: properties.CompressionSettings || 'TC_Default',
      png: file('actorx', objectPath, '.png')
    };
  }

  // A texture parameter value is an object reference ({ObjectPath}) or a soft path
  // ({AssetPathName}); both resolve to a package path.
  function texturePath(value) {
    if (!value) return '';
    if (typeof value === 'string') return value;
    return value.AssetPathName || value.ObjectPath || value.ObjectName || '';
  }

  return { relative, file, load, stem, material, textureInfo, texturePath };
}

module.exports = { createAssets };
