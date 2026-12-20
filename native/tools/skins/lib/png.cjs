'use strict';
// Small PNG codec for the skin importers: decodes 8 and 16 bit gray, gray+alpha, RGB, RGBA and
// palette images (no interlace) to RGBA8, and encodes RGBA8 with a fixed filter and zlib level.
// Output is deterministic so the importer reruns to identical files.
const fs = require('node:fs');
const zlib = require('node:zlib');
const assert = require('node:assert/strict');

const SIGNATURE = Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]);

function crcTable() {
  const table = new Uint32Array(256);
  for (let n = 0; n < 256; n++) {
    let c = n;
    for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
    table[n] = c >>> 0;
  }
  return table;
}
const TABLE = crcTable();

function crc32(bytes) {
  let c = 0xffffffff;
  for (const byte of bytes) c = TABLE[(c ^ byte) & 0xff] ^ (c >>> 8);
  return (c ^ 0xffffffff) >>> 0;
}

function paeth(a, b, c) {
  const p = a + b - c;
  const pa = Math.abs(p - a);
  const pb = Math.abs(p - b);
  const pc = Math.abs(p - c);
  return pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
}

function decodePng(bytes) {
  assert(bytes.subarray(0, 8).equals(SIGNATURE), 'Not a PNG');
  let width = 0;
  let height = 0;
  let depth = 0;
  let colorType = 0;
  let palette = null;
  let transparency = null;
  const data = [];
  for (let at = 8; at < bytes.length;) {
    const size = bytes.readUInt32BE(at);
    const type = bytes.toString('latin1', at + 4, at + 8);
    const body = bytes.subarray(at + 8, at + 8 + size);
    if (type === 'IHDR') {
      width = body.readUInt32BE(0);
      height = body.readUInt32BE(4);
      depth = body[8];
      colorType = body[9];
      assert.equal(body[12], 0, 'Interlaced PNG is not supported');
    } else if (type === 'PLTE') palette = body;
    else if (type === 'tRNS') transparency = body;
    else if (type === 'IDAT') data.push(body);
    at += 12 + size;
  }
  const channels = { 0: 1, 2: 3, 3: 1, 4: 2, 6: 4 }[colorType];
  assert(channels && (depth === 8 || depth === 16 || (colorType === 3 && depth <= 8)), 'Unsupported PNG');
  const bitsPerPixel = channels * depth;
  const stride = Math.ceil(width * bitsPerPixel / 8);
  const step = Math.max(1, bitsPerPixel >> 3);
  const raw = zlib.inflateSync(Buffer.concat(data));
  assert.equal(raw.length, (stride + 1) * height, 'PNG data size');
  const lines = Buffer.alloc(stride * height);
  for (let y = 0; y < height; y++) {
    const filter = raw[y * (stride + 1)];
    const src = y * (stride + 1) + 1;
    const dst = y * stride;
    for (let x = 0; x < stride; x++) {
      const a = x >= step ? lines[dst + x - step] : 0;
      const b = y > 0 ? lines[dst - stride + x] : 0;
      const c = x >= step && y > 0 ? lines[dst - stride + x - step] : 0;
      const value = raw[src + x];
      lines[dst + x] = (value + (filter === 0 ? 0 : filter === 1 ? a : filter === 2 ? b
        : filter === 3 ? (a + b) >> 1 : paeth(a, b, c))) & 255;
    }
  }
  const rgba = Buffer.alloc(width * height * 4);
  const sample = (row, index) => {
    if (depth === 16) return lines[row + index * 2];
    if (depth === 8) return lines[row + index];
    const perByte = 8 / depth;
    const byte = lines[row + Math.floor(index / perByte)];
    return (byte >> (8 - depth * (1 + index % perByte))) & ((1 << depth) - 1);
  };
  for (let y = 0; y < height; y++) {
    const row = y * stride;
    for (let x = 0; x < width; x++) {
      const out = (y * width + x) * 4;
      if (colorType === 0) {
        const v = depth < 8 ? sample(row, x) * 255 / ((1 << depth) - 1) : sample(row, x);
        rgba.set([v, v, v, 255], out);
      } else if (colorType === 2) {
        rgba.set([sample(row, x * 3), sample(row, x * 3 + 1), sample(row, x * 3 + 2), 255], out);
      } else if (colorType === 3) {
        const i = sample(row, x);
        rgba.set([palette[i * 3], palette[i * 3 + 1], palette[i * 3 + 2],
          transparency && i < transparency.length ? transparency[i] : 255], out);
      } else if (colorType === 4) {
        const v = sample(row, x * 2);
        rgba.set([v, v, v, sample(row, x * 2 + 1)], out);
      } else {
        rgba.set([sample(row, x * 4), sample(row, x * 4 + 1), sample(row, x * 4 + 2), sample(row, x * 4 + 3)], out);
      }
    }
  }
  return { width, height, rgba };
}

function chunk(type, body) {
  const head = Buffer.alloc(8);
  head.writeUInt32BE(body.length, 0);
  head.write(type, 4, 'latin1');
  const tail = Buffer.alloc(4);
  tail.writeUInt32BE(crc32(Buffer.concat([head.subarray(4), body])), 0);
  return Buffer.concat([head, body, tail]);
}

function encodePng({ width, height, rgba }) {
  assert.equal(rgba.length, width * height * 4);
  const lines = Buffer.alloc((width * 4 + 1) * height);
  for (let y = 0; y < height; y++) {
    lines[y * (width * 4 + 1)] = 0;
    rgba.copy(lines, y * (width * 4 + 1) + 1, y * width * 4, (y + 1) * width * 4);
  }
  const header = Buffer.alloc(13);
  header.writeUInt32BE(width, 0);
  header.writeUInt32BE(height, 4);
  header.set([8, 6, 0, 0, 0], 8);
  return Buffer.concat([SIGNATURE, chunk('IHDR', header),
    chunk('IDAT', zlib.deflateSync(lines, { level: 6 })), chunk('IEND', Buffer.alloc(0))]);
}

const readPng = file => decodePng(fs.readFileSync(file));

module.exports = { decodePng, encodePng, readPng };
