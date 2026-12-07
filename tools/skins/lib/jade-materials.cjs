'use strict';

const assert = require('node:assert/strict');

// Blender multiplies linear base color by the blue AO channel before shading.
function materialMaps(base, mrao) {
  assert(base.width > 0 && base.height > 0 && mrao.width > 0 && mrao.height > 0);
  assert.equal(base.rgba.length, base.width * base.height * 4);
  assert.equal(mrao.rgba.length, mrao.width * mrao.height * 4);
  const color = Buffer.from(base.rgba);
  const orm = Buffer.alloc(color.length);
  const linear = v => v <= 0.04045 ? v / 12.92 : ((v + 0.055) / 1.055) ** 2.4;
  const srgb = v => v <= 0.0031308 ? v * 12.92 : 1.055 * v ** (1 / 2.4) - 0.055;
  for (let y = 0; y < base.height; y++) {
    for (let x = 0; x < base.width; x++) {
      const at = (y * base.width + x) * 4;
      const sx = Math.min(mrao.width - 1, Math.floor((x + 0.5) * mrao.width / base.width));
      const sy = Math.min(mrao.height - 1, Math.floor((y + 0.5) * mrao.height / base.height));
      const source = (sy * mrao.width + sx) * 4;
      const ao = mrao.rgba[source + 2] / 255;
      for (let channel = 0; channel < 3; channel++) {
        color[at + channel] = Math.round(255 * srgb(linear(color[at + channel] / 255) * ao));
      }
      // AO is baked into color above, so the runtime AO channel must stay white.
      orm[at] = 255;
      orm[at + 1] = mrao.rgba[source + 1];
      orm[at + 2] = mrao.rgba[source];
      orm[at + 3] = 255;
    }
  }
  return { color: { width: base.width, height: base.height, rgba: color },
    orm: { width: base.width, height: base.height, rgba: orm } };
}

module.exports = { materialMaps };
