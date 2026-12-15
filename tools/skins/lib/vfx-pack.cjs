'use strict';
// Packs a skin's effect textures and static mesh particles into the per-chroma files the
// viewmodel loader reads. `textures` maps pack names to { file, channel } where channel is
// 'r' (red mask), 'a' (alpha mask), 'ar' (alpha and emission detail), 'rg' (distortion) or 'rgb'
// (color).
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const { readPng, encodePng } = require('./png.cjs');
const { readGlb, emptyMesh, addGlb, pack } = require('./glb.cjs');

function packStatic(mesh) {
  const vertices = mesh.position.length;
  assert(vertices < 65536, 'VFX mesh has too many vertices');
  const parts = [];
  for (const [key, width] of [['position', 3], ['normal', 3], ['uv', 2]]) {
    const buffer = Buffer.alloc(vertices * width * 4);
    mesh[key].forEach((row, i) => row.forEach((value, j) => {
      buffer.writeFloatLE(value, (i * width + j) * 4);
    }));
    parts.push(buffer);
  }
  const meta = { verts: vertices, tris: mesh.indices.length / 3 };
  if (mesh.hasColor) {
    const buffer = Buffer.alloc(vertices * 4);
    mesh.color.forEach((row, i) => row.forEach((value, j) => {
      buffer[i * 4 + j] = value;
    }));
    parts.push(buffer);
    meta.color = true;
  }
  if (mesh.hasUv1) {
    const buffer = Buffer.alloc(vertices * 8);
    mesh.uv1.forEach((row, i) => row.forEach((value, j) => {
      buffer.writeFloatLE(value, (i * 2 + j) * 4);
    }));
    parts.push(buffer);
    meta.uv1 = true;
  }
  const indices = Buffer.alloc(mesh.indices.length * 2);
  mesh.indices.forEach((value, i) => indices.writeUInt16LE(value, i * 2));
  parts.push(indices);
  return { blob: Buffer.concat(parts), meta };
}

function convert(file, channel) {
  const png = readPng(file);
  if (channel === 'rgb') return fs.readFileSync(file);
  const rgba = Buffer.alloc(png.rgba.length);
  for (let i = 0; i < rgba.length; i += 4) {
    if (channel === 'ar') {
      rgba.set([png.rgba[i + 3], png.rgba[i], 0, 255], i);
    } else if (channel === 'rg') {
      rgba.set([png.rgba[i], png.rgba[i + 1], 0, 255], i);
    } else if (channel === 'a') {
      const alpha = png.rgba[i + 3];
      rgba.set([alpha, alpha, alpha, 255], i);
    } else {
      const red = png.rgba[i];
      rgba.set([red, red, red, 255], i);
    }
  }
  return encodePng({ width: png.width, height: png.height, rgba });
}

function build({ out, ids, textures = {}, meshes = {} }) {
  const dir = path.join(out, 'aim-viewmodel');
  fs.mkdirSync(dir, { recursive: true });
  const packedTextures = [];
  for (const [name, source] of Object.entries(textures)) {
    assert(source.pixels || (source.file && fs.existsSync(source.file)),
      'Missing effect texture ' + source.file);
    const bytes = source.pixels ? encodePng(source.pixels) : convert(source.file, source.channel || 'r');
    fs.writeFileSync(path.join(dir, name), bytes);
    packedTextures.push(name);
  }
  const entries = [];
  const table = {};
  for (const [name, source] of Object.entries(meshes)) {
    assert(source.mesh || (source.file && fs.existsSync(source.file)), 'Missing effect mesh ' + source.file);
    const mesh = source.mesh || emptyMesh();
    if (!source.mesh) addGlb(mesh, readGlb(source.file), source.bones || ['Root'], () => 0);
    const packed = packStatic(mesh);
    table[name] = packed.meta;
    entries.push([name + '.mesh', packed.blob]);
  }
  const binary = pack(entries);
  for (const id of ids) {
    fs.writeFileSync(path.join(dir, id + '.vfx.json'), JSON.stringify({
      meshes: table, offsets: binary.offsets, textures: packedTextures
    }));
    fs.writeFileSync(path.join(dir, id + '.vfx.bin'), binary.bytes);
  }
  return { textures: packedTextures, meshes: Object.keys(table) };
}

module.exports = { build, packStatic, convert };
