'use strict';
// Reads cooked MaterialInstanceConstant JSON dumps. Named instance overrides are read first; the
// cooked parent's CachedExpressionData values are the fallback when a parameter is not overridden.
const fs = require('node:fs');
const path = require('node:path');
const { findFile, readJson } = require('./cascade.cjs');

function materialFile(work, name) {
  const stem = path.basename(name).replace(/\.json$/i, '') + '.json';
  return findFile(path.join(work, 'json'), stem);
}

function read(work, name) {
  const file = materialFile(work, name);
  if (!file) return null;
  const document = readJson(file);
  const instance = document.find(entry => /MaterialInstance/.test(entry.Type)) ||
    document.find(entry => entry.Type === 'Material');
  if (!instance) return null;
  const scalar = new Map();
  const vector = new Map();
  const texture = new Map();
  for (const item of instance.Properties?.ScalarParameterValues || []) {
    scalar.set(item.ParameterInfo?.Name, item.ParameterValue);
  }
  for (const item of instance.Properties?.VectorParameterValues || []) {
    const value = item.ParameterValue || {};
    vector.set(item.ParameterInfo?.Name, [value.R ?? 0, value.G ?? 0, value.B ?? 0, value.A ?? 0]);
  }
  for (const item of instance.Properties?.TextureParameterValues || []) {
    texture.set(item.ParameterInfo?.Name, item.ParameterValue?.ObjectName || '');
  }
  const cached = instance.CachedExpressionData || {};
  const textureValues = (cached.TextureValues || []).map(value => value?.ObjectName || '');
  const vectorValues = (cached.VectorValues || []).map(value => [
    value?.R ?? 0, value?.G ?? 0, value?.B ?? 0, value?.A ?? 0
  ]);
  return {
    name: instance.Name,
    parent: instance.Properties?.Parent?.ObjectName || '',
    scalar: (key, fallback = 0) => scalar.has(key) ? scalar.get(key) : fallback,
    vector: (key, fallback = [0, 0, 0, 0]) => vector.get(key) || fallback,
    texture: (key, fallback = '') => texture.get(key) || fallback,
    textureNames: () => [...texture.keys()],
    anyTexture: () => [...texture.values()][0] || textureValues[0] || '',
    anyVector: () => [...vector.values()][0] || vectorValues[0] || [0, 0, 0, 0],
    file
  };
}

module.exports = { read, materialFile };
