#!/usr/bin/env node
// Compares two shot directories with SSIM. Plain Node only: the PNG decoder below
// uses node:zlib and the SSIM is a Gaussian-window implementation with the standard
// constants (L = 255, C1 = (0.01 L)^2, C2 = (0.03 L)^2).
//
//   node tools/render/compare-shots.mjs <dirA> <dirB> [--out report.json]
//   node tools/render/compare-shots.mjs --self-test
//
// Matching files are found by relative path, so <dir>/<map>/<pose>.png on both
// sides compare in pose order. A missing counterpart is reported and fails the run.
import { existsSync, mkdirSync, readFileSync, readdirSync, statSync, writeFileSync } from "node:fs";
import path from "node:path";
import { inflateSync, deflateSync } from "node:zlib";
import { parseArgs } from "node:util";

const window = 11;
const sigma = 1.5;

function fail(message) {
  throw Error(message);
}

function paeth(a, b, c) {
  const p = a + b - c;
  const pa = Math.abs(p - a);
  const pb = Math.abs(p - b);
  const pc = Math.abs(p - c);
  if (pa <= pb && pa <= pc) return a;
  return pb <= pc ? b : c;
}

function resample(image, width, height) {
  const { width: sourceWidth, height: sourceHeight, gray } = image;
  const out = new Float32Array(width * height);
  const scaleX = sourceWidth / width;
  const scaleY = sourceHeight / height;
  for (let y = 0; y < height; y += 1) {
    const sy = Math.min(sourceHeight - 1, (y + 0.5) * scaleY - 0.5);
    const y0 = Math.max(0, Math.floor(sy));
    const y1 = Math.min(sourceHeight - 1, y0 + 1);
    const fy = Math.max(0, sy - y0);
    for (let x = 0; x < width; x += 1) {
      const sx = Math.min(sourceWidth - 1, (x + 0.5) * scaleX - 0.5);
      const x0 = Math.max(0, Math.floor(sx));
      const x1 = Math.min(sourceWidth - 1, x0 + 1);
      const fx = Math.max(0, sx - x0);
      const top = gray[y0 * sourceWidth + x0] * (1 - fx) + gray[y0 * sourceWidth + x1] * fx;
      const bottom = gray[y1 * sourceWidth + x0] * (1 - fx) + gray[y1 * sourceWidth + x1] * fx;
      out[y * width + x] = top * (1 - fy) + bottom * fy;
    }
  }
  return { width, height, gray: out };
}

function decodePng(file) {
  const bytes = readFileSync(file);
  if (bytes.length < 8 || bytes.readUInt32BE(0) !== 0x89504e47
      || bytes.readUInt32BE(4) !== 0x0d0a1a0a) {
    fail("Not a PNG: " + file);
  }
  let offset = 8;
  let header = null;
  let palette = null;
  const data = [];
  while (offset + 8 <= bytes.length) {
    const length = bytes.readUInt32BE(offset);
    const type = bytes.toString("ascii", offset + 4, offset + 8);
    const body = bytes.subarray(offset + 8, offset + 8 + length);
    if (body.length !== length) fail("Truncated PNG chunk in " + file);
    if (type === "IHDR") {
      header = {
        width: body.readUInt32BE(0), height: body.readUInt32BE(4),
        depth: body[8], colorType: body[9], compression: body[10],
        filter: body[11], interlace: body[12],
      };
    } else if (type === "PLTE") {
      palette = body;
    } else if (type === "IDAT") {
      data.push(body);
    } else if (type === "IEND") {
      break;
    }
    offset += 12 + length;
  }
  if (!header) fail("PNG has no IHDR: " + file);
  const { width, height, depth, colorType, compression, filter, interlace } = header;
  if (depth !== 8) fail("Only 8-bit PNGs are supported (" + file + ")");
  if (compression !== 0 || filter !== 0) fail("Unsupported PNG compression in " + file);
  if (interlace !== 0) fail("Interlaced PNGs are not supported (" + file + ")");
  const channels = { 0: 1, 2: 3, 3: 1, 4: 2, 6: 4 }[colorType];
  if (!channels) fail("Unsupported PNG color type " + colorType + " in " + file);
  if (colorType === 3 && !palette) fail("Palette PNG has no PLTE: " + file);

  const raw = inflateSync(Buffer.concat(data));
  const stride = width * channels;
  if (raw.length < height * (stride + 1)) fail("PNG pixel data is short: " + file);
  const pixels = Buffer.alloc(height * stride);
  for (let y = 0; y < height; y += 1) {
    const filterType = raw[y * (stride + 1)];
    const source = raw.subarray(y * (stride + 1) + 1, (y + 1) * (stride + 1));
    const row = y * stride;
    const previous = row - stride;
    for (let x = 0; x < stride; x += 1) {
      const left = x >= channels ? pixels[row + x - channels] : 0;
      const up = y > 0 ? pixels[previous + x] : 0;
      const upLeft = y > 0 && x >= channels ? pixels[previous + x - channels] : 0;
      let value = source[x];
      if (filterType === 1) value += left;
      else if (filterType === 2) value += up;
      else if (filterType === 3) value += (left + up) >> 1;
      else if (filterType === 4) value += paeth(left, up, upLeft);
      else if (filterType !== 0) fail("Unknown PNG filter " + filterType + " in " + file);
      pixels[row + x] = value & 0xff;
    }
  }

  const gray = new Float32Array(width * height);
  for (let i = 0; i < width * height; i += 1) {
    let r;
    let g;
    let b;
    if (colorType === 0 || colorType === 4) {
      r = g = b = pixels[i * channels];
    } else if (colorType === 3) {
      const index = pixels[i] * 3;
      r = palette[index];
      g = palette[index + 1];
      b = palette[index + 2];
    } else {
      r = pixels[i * channels];
      g = pixels[i * channels + 1];
      b = pixels[i * channels + 2];
    }
    gray[i] = 0.2126 * r + 0.7152 * g + 0.0722 * b;
  }
  return { width, height, gray };
}

function gaussianKernel() {
  const kernel = new Float64Array(window);
  let total = 0;
  const half = (window - 1) / 2;
  for (let i = 0; i < window; i += 1) {
    const x = i - half;
    kernel[i] = Math.exp(-(x * x) / (2 * sigma * sigma));
    total += kernel[i];
  }
  for (let i = 0; i < window; i += 1) kernel[i] /= total;
  return kernel;
}

const kernel = gaussianKernel();
const half = (window - 1) / 2;

function blur(plane, width, height) {
  const horizontal = new Float32Array(width * height);
  for (let y = 0; y < height; y += 1) {
    const row = y * width;
    for (let x = 0; x < width; x += 1) {
      let sum = 0;
      if (x >= half && x + half < width) {
        for (let k = 0; k < window; k += 1) sum += plane[row + x - half + k] * kernel[k];
      } else {
        const low = Math.max(0, x - half);
        const high = Math.min(width - 1, x + half);
        let weight = 0;
        for (let s = low; s <= high; s += 1) {
          const w = kernel[s - x + half];
          sum += plane[row + s] * w;
          weight += w;
        }
        sum /= weight || 1;
      }
      horizontal[row + x] = sum;
    }
  }
  const vertical = new Float32Array(width * height);
  for (let y = 0; y < height; y += 1) {
    for (let x = 0; x < width; x += 1) {
      let sum = 0;
      if (y >= half && y + half < height) {
        for (let k = 0; k < window; k += 1) sum += horizontal[(y - half + k) * width + x] * kernel[k];
      } else {
        const low = Math.max(0, y - half);
        const high = Math.min(height - 1, y + half);
        let weight = 0;
        for (let s = low; s <= high; s += 1) {
          const w = kernel[s - y + half];
          sum += horizontal[s * width + x] * w;
          weight += w;
        }
        sum /= weight || 1;
      }
      vertical[y * width + x] = sum;
    }
  }
  return vertical;
}

export function ssim(a, b) {
  const { width, height } = a;
  if (width !== b.width || height !== b.height) {
    fail("Image size mismatch: " + width + "x" + height + " vs " + b.width + "x" + b.height);
  }
  if (width < window || height < window) fail("Image is smaller than the SSIM window");
  const n = width * height;
  const x = a.gray;
  const y = b.gray;
  const xx = new Float32Array(n);
  const yy = new Float32Array(n);
  const xy = new Float32Array(n);
  for (let i = 0; i < n; i += 1) {
    xx[i] = x[i] * x[i];
    yy[i] = y[i] * y[i];
    xy[i] = x[i] * y[i];
  }
  const mx = blur(x, width, height);
  const my = blur(y, width, height);
  const mxx = blur(xx, width, height);
  const myy = blur(yy, width, height);
  const mxy = blur(xy, width, height);
  const c1 = (0.01 * 255) ** 2;
  const c2 = (0.03 * 255) ** 2;
  let total = 0;
  let count = 0;
  for (let row = half; row < height - half; row += 1) {
    for (let column = half; column < width - half; column += 1) {
      const index = row * width + column;
      const ux = mx[index];
      const uy = my[index];
      const vx = mxx[index] - ux * ux;
      const vy = myy[index] - uy * uy;
      const vxy = mxy[index] - ux * uy;
      const numerator = (2 * ux * uy + c1) * (2 * vxy + c2);
      const denominator = (ux * ux + uy * uy + c1) * (vx + vy + c2);
      total += numerator / denominator;
      count += 1;
    }
  }
  return total / count;
}

function findPngs(directory) {
  const found = [];
  const walk = relative => {
    const current = path.join(directory, relative);
    for (const item of readdirSync(current, { withFileTypes: true })) {
      const next = path.join(relative, item.name);
      if (item.isDirectory()) walk(next);
      else if (item.isFile() && item.name.toLowerCase().endsWith(".png")) found.push(next);
    }
  };
  walk("");
  found.sort();
  return found;
}

function encodePng(gray, width, height) {
  const stride = width * 3;
  const raw = Buffer.alloc(height * (stride + 1));
  for (let y = 0; y < height; y += 1) {
    raw[y * (stride + 1)] = 0;
    for (let x = 0; x < width; x += 1) {
      const value = Math.max(0, Math.min(255, Math.round(gray[y * width + x])));
      const at = y * (stride + 1) + 1 + x * 3;
      raw[at] = value;
      raw[at + 1] = value;
      raw[at + 2] = value;
    }
  }
  const chunk = (type, body) => {
    const out = Buffer.alloc(body.length + 12);
    out.writeUInt32BE(body.length, 0);
    out.write(type, 4, "ascii");
    body.copy(out, 8);
    // CRC32 is not required by the decoder under test; write zeroes only in scratch tests.
    return out;
  };
  const header = Buffer.alloc(13);
  header.writeUInt32BE(width, 0);
  header.writeUInt32BE(height, 4);
  header[8] = 8;
  header[9] = 2;
  return Buffer.concat([
    Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]),
    chunk("IHDR", header),
    chunk("IDAT", deflateSync(raw)),
    chunk("IEND", Buffer.alloc(0)),
  ]);
}

function synthetic(width, height) {
  const gray = new Float32Array(width * height);
  for (let y = 0; y < height; y += 1) {
    for (let x = 0; x < width; x += 1) {
      gray[y * width + x] = 120
        + 60 * Math.sin(x / 11) * Math.cos(y / 17)
        + 40 * ((x * 7 + y * 13) % 97) / 97;
    }
  }
  return gray;
}

function shift(gray, width, height, dx, dy) {
  const out = new Float32Array(gray.length);
  for (let y = 0; y < height; y += 1) {
    for (let x = 0; x < width; x += 1) {
      const sx = Math.min(width - 1, Math.max(0, x - dx));
      const sy = Math.min(height - 1, Math.max(0, y - dy));
      out[y * width + x] = gray[sy * width + sx];
    }
  }
  return out;
}

function boxBlur(gray, width, height) {
  const out = new Float32Array(gray.length);
  for (let y = 2; y < height - 2; y += 1) {
    for (let x = 2; x < width - 2; x += 1) {
      let sum = 0;
      for (let dy = -2; dy <= 2; dy += 1) {
        for (let dx = -2; dx <= 2; dx += 1) sum += gray[(y + dy) * width + x + dx];
      }
      out[y * width + x] = sum / 25;
    }
  }
  return out;
}

function selfTest() {
  const width = 192;
  const height = 128;
  const base = synthetic(width, height);
  const image = data => ({ width, height, gray: data });
  const png = encodePng(base, width, height);
  const scratch = path.join(process.cwd(), "build/tmp/compare-shots-selftest.png");
  mkdirSync(path.dirname(scratch), { recursive: true });
  writeFileSync(scratch, png);
  const decoded = decodePng(scratch);
  const checks = [
    { name: "identical", value: ssim(image(base), image(base)), min: 0.9999 },
    { name: "png round trip", value: ssim(image(base), decoded), min: 0.999 },
    { name: "shift 1 px", value: ssim(image(base), image(shift(base, width, height, 1, 0))), max: 0.98 },
    { name: "shift 6 px", value: ssim(image(base), image(shift(base, width, height, 6, 3))), max: 0.8 },
    { name: "blur 5x5", value: ssim(image(base), image(boxBlur(base, width, height))), max: 0.95 },
  ];
  let ok = true;
  for (const check of checks) {
    const pass = check.min !== undefined ? check.value >= check.min
      : check.value <= check.max;
    ok &&= pass;
    console.log((pass ? "PASS " : "FAIL ") + check.name + ": " + check.value.toFixed(5));
  }
  mkdirSync(path.join(process.cwd(), "build/validation"), { recursive: true });
  writeFileSync(path.join(process.cwd(), "build/validation/m2-compare-selftest.json"),
    JSON.stringify({ checks }, null, 2) + "\n", "utf8");
  if (!ok) fail("compare-shots self-test failed");
  console.log("compare-shots self-test passed");
}

async function compare(directoryA, directoryB) {
  if (!existsSync(directoryA)) fail("Missing directory " + directoryA);
  if (!existsSync(directoryB)) fail("Missing directory " + directoryB);
  const files = findPngs(directoryA);
  if (!files.length) fail("No PNGs under " + directoryA);
  const rows = [];
  let total = 0;
  let minimum = 1;
  let failures = 0;
  for (const relative of files) {
    const fileB = path.join(directoryB, relative);
    if (!existsSync(fileB)) {
      rows.push({ path: relative, ssim: null, status: "missing in B" });
      failures += 1;
      continue;
    }
    const a = decodePng(path.join(directoryA, relative));
    const b = decodePng(fileB);
    let pairA = a;
    let pairB = b;
    let scaled = null;
    if (a.width !== b.width || a.height !== b.height) {
      const sameShape = Math.abs(a.width / a.height - b.width / b.height) < 0.001;
      if (!sameShape || values["no-resize"]) {
        rows.push({ path: relative, ssim: null, status: "size " + a.width + "x" + a.height
          + " vs " + b.width + "x" + b.height });
        failures += 1;
        continue;
      }
      // Bilinear resample the larger image down to the smaller one (same framing).
      if (a.width * a.height > b.width * b.height) {
        pairA = resample(a, b.width, b.height);
        scaled = a.width + "x" + a.height + " -> " + b.width + "x" + b.height;
      } else {
        pairB = resample(b, a.width, a.height);
        scaled = b.width + "x" + b.height + " -> " + a.width + "x" + a.height;
      }
    }
    const score = ssim(pairA, pairB);
    total += score;
    minimum = Math.min(minimum, score);
    rows.push({ path: relative, width: pairA.width, height: pairA.height, ssim: score,
      scaled, status: "ok" });
  }
  const extra = findPngs(directoryB).filter(relative => !files.includes(relative));
  for (const relative of extra) {
    rows.push({ path: relative, ssim: null, status: "only in B" });
    failures += 1;
  }
  const scored = rows.filter(row => row.ssim !== null);
  const mean = scored.length ? total / scored.length : 0;

  console.log("pair                 size          ssim    status");
  for (const row of rows) {
    const size = row.width ? row.width + "x" + row.height : "-";
    const score = row.ssim === null ? "-" : row.ssim.toFixed(4);
    console.log(row.path.padEnd(20) + " " + size.padEnd(13) + " " + score.padEnd(7)
      + " " + row.status + (row.scaled ? " (scaled " + row.scaled + ")" : ""));
  }
  console.log("poses: " + scored.length + "  mean: " + mean.toFixed(4)
    + "  min: " + (scored.length ? minimum.toFixed(4) : "-") + "  failures: " + failures);
  return { a: path.resolve(directoryA), b: path.resolve(directoryB), poses: scored.length,
    mean, min: minimum, failures, rows };
}

const { values, positionals } = parseArgs({ allowPositionals: true, options: {
  out: { type: "string" },
  "self-test": { type: "boolean" },
  "no-resize": { type: "boolean" },
} });
try {
  if (values["self-test"]) {
    selfTest();
  } else {
    if (positionals.length !== 2) {
      fail("Usage: node tools/render/compare-shots.mjs <dirA> <dirB> [--out report.json]");
    }
    const report = await compare(positionals[0], positionals[1]);
    const out = path.resolve(values.out ?? path.join(process.cwd(),
      "build/validation/m2-compare-shots.json"));
    mkdirSync(path.dirname(out), { recursive: true });
    writeFileSync(out, JSON.stringify(report, null, 2) + "\n", "utf8");
    console.log("report: " + out);
    if (report.failures) process.exitCode = 1;
  }
} catch (error) {
  console.error(error.message ?? error);
  process.exitCode = 1;
}
