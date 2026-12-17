// Generates the original map effect textures used by the committed sidecars.
// Usage: node tools/map/gen-map-fx-textures.cjs
const { mkdirSync, readFileSync, writeFileSync } = require("node:fs");
const { dirname, join } = require("node:path");
const { deflateSync } = require("node:zlib");

const root = join(__dirname, "..", "..");
const outputDir = join(root, "data", "overrides", "aim-maps");
const sources = JSON.parse(readFileSync(join(__dirname, "map-fx-sources.json"), "utf8"));

const crcTable = new Uint32Array(256);
for (let n = 0; n < 256; n++) {
    let c = n;
    for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
    crcTable[n] = c >>> 0;
}

function crc32(bytes) {
    let c = 0xffffffff;
    for (const byte of bytes) c = crcTable[(c ^ byte) & 255] ^ (c >>> 8);
    return (c ^ 0xffffffff) >>> 0;
}

function chunk(type, data) {
    const head = Buffer.alloc(8);
    head.writeUInt32BE(data.length, 0);
    head.write(type, 4, "ascii");
    const crc = Buffer.alloc(4);
    crc.writeUInt32BE(crc32(Buffer.concat([head.subarray(4), data])), 0);
    return Buffer.concat([head, data, crc]);
}

function writePng(path, width, height, rgba) {
    const header = Buffer.alloc(13);
    header.writeUInt32BE(width, 0);
    header.writeUInt32BE(height, 4);
    header[8] = 8;
    header[9] = 6;
    header[10] = 0;
    header[11] = 0;
    header[12] = 0;
    const raw = Buffer.alloc((width * 4 + 1) * height);
    for (let y = 0; y < height; y++) {
        raw[y * (width * 4 + 1)] = 0;
        rgba.copy(raw, y * (width * 4 + 1) + 1, y * width * 4, (y + 1) * width * 4);
    }
    const png = Buffer.concat([
        Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]),
        chunk("IHDR", header),
        chunk("IDAT", deflateSync(raw, { level: 9 })),
        chunk("IEND", Buffer.alloc(0)),
    ]);
    mkdirSync(dirname(path), { recursive: true });
    writeFileSync(path, png);
    return png.length;
}

function hash2(x, y, seed) {
    let h = Math.imul(x, 374761393) ^ Math.imul(y, 668265263) ^ Math.imul(seed, 1442695041);
    h = Math.imul(h ^ (h >>> 13), 1274126177);
    h ^= h >>> 16;
    return (h >>> 0) / 4294967296;
}

const smooth = (t) => t * t * (3 - 2 * t);
const wrap = (value, period) => ((value % period) + period) % period;

function noise2(u, v, periodX, periodY, seed) {
    const x = u * periodX;
    const y = v * periodY;
    const x0 = Math.floor(x);
    const y0 = Math.floor(y);
    const fx = smooth(x - x0);
    const fy = smooth(y - y0);
    const xa = wrap(x0, periodX);
    const xb = wrap(x0 + 1, periodX);
    const ya = wrap(y0, periodY);
    const yb = wrap(y0 + 1, periodY);
    const a = hash2(xa, ya, seed);
    const b = hash2(xb, ya, seed);
    const c = hash2(xa, yb, seed);
    const d = hash2(xb, yb, seed);
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}

function fbm(u, v, basePeriod, octaves, seed) {
    let amplitude = 0.5;
    let total = 0;
    let norm = 0;
    let period = basePeriod;
    let value = 0;
    for (let i = 0; i < octaves; i++) {
        value += noise2(u, v, period, period, seed + i * 131) * amplitude;
        norm += amplitude;
        amplitude *= 0.5;
        period *= 2;
    }
    total = value / norm;
    return total;
}

function mix(a, b, t) {
    return a + (b - a) * t;
}

function generateSandPuff(spec) {
    const size = spec.size;
    const pixels = Buffer.alloc(size * size * 4);
    for (let y = 0; y < size; y++) {
        for (let x = 0; x < size; x++) {
            const u = (x + 0.5) / size;
            const v = (y + 0.5) / size;
            let coverage = 0;
            for (const puff of spec.puffs) {
                let dx = u - puff.x;
                let dy = v - puff.y;
                if (dx > 0.5) dx -= 1;
                if (dx < -0.5) dx += 1;
                if (dy > 0.5) dy -= 1;
                if (dy < -0.5) dy += 1;
                const cos = Math.cos(puff.angle);
                const sin = Math.sin(puff.angle);
                const ex = (dx * cos - dy * sin) / puff.rx;
                const ey = (dx * sin + dy * cos) / puff.ry;
                coverage += puff.weight * Math.exp(-2.6 * (ex * ex + ey * ey));
            }
            coverage = Math.min(1, coverage);
            const envelope = 1 - spec.envelope + spec.envelope * fbm(u, v, 3, 3, spec.seed);
            const grain = 0.5 + 0.5 * fbm(u, v, 24, 2, spec.seed + 7);
            let alpha = Math.pow(coverage, 1.35) * spec.maxAlpha * (1 - spec.grain + spec.grain * grain);
            const edge = Math.min(u, 1 - u, v, 1 - v);
            const fade = smooth(Math.max(0, Math.min(1, edge / spec.edge)));
            alpha = Math.max(0, Math.min(1, alpha * envelope * fade));
            const offset = (y * size + x) * 4;
            pixels[offset] = 255;
            pixels[offset + 1] = 255;
            pixels[offset + 2] = 255;
            pixels[offset + 3] = Math.round(alpha * 255);
        }
    }
    return writePng(join(outputDir, spec.file), size, size, pixels);
}

function generateSteamGradient(spec) {
    const size = spec.size;
    const pixels = Buffer.alloc(size * size * 4);
    for (let y = 0; y < size; y++) {
        for (let x = 0; x < size; x++) {
            const u = (x + 0.5) / size;
            const v = (y + 0.5) / size;
            const cloud = fbm(u, v, 4, 4, spec.seed);
            const warp = (fbm(u, v, 3, 2, spec.seed + 17) - 0.5) * 0.35;
            const ribs = fbm(u + warp, v + warp, 2, 4, spec.seed + 31);
            const wisp = Math.pow(1 - Math.abs(2 * ribs - 1), 3);
            const band = 0.55 + 0.45 * Math.sin(2 * Math.PI * (v * spec.bands + 0.17));
            const flow = 0.35 + 0.65 * cloud;
            let alpha = spec.maxAlpha * (0.4 + 0.35 * wisp + 0.25 * flow) * band;
            const edge = Math.min(u, 1 - u, v, 1 - v);
            const fade = smooth(Math.max(0, Math.min(1, edge / spec.edge)));
            alpha = Math.max(0, Math.min(1, alpha * fade));
            const offset = (y * size + x) * 4;
            pixels[offset] = 255;
            pixels[offset + 1] = 255;
            pixels[offset + 2] = 255;
            pixels[offset + 3] = Math.round(alpha * 255);
        }
    }
    return writePng(join(outputDir, spec.file), size, size, pixels);
}

function generateRadianite(spec) {
    const size = spec.size;
    const values = new Float32Array(size * size * 3);
    for (let y = 0; y < size; y++) {
        for (let x = 0; x < size; x++) {
            const u = (x + 0.5) / size;
            const v = (y + 0.5) / size;
            const warp = (fbm(u, v, 4, 3, spec.seed) - 0.5) * 0.22;
            const uu = wrap(u + warp, 1);
            const vv = wrap(v + warp, 1);
            const cloud = fbm(uu, vv, 3, 4, spec.seed + 3);
            const ridged = fbm(uu, vv, 5, 4, spec.seed + 11);
            const vein = Math.pow(1 - Math.abs(2 * ridged - 1), spec.veinPower);
            const glow = Math.min(1, vein * 1.35 + cloud * spec.cloud);
            const offset = (y * size + x) * 3;
            for (let c = 0; c < 3; c++) {
                let value = mix(spec.deep[c], spec.edge[c], glow);
                if (vein > 0.72) {
                    value = mix(value, spec.core[c], (vein - 0.72) / 0.28);
                }
                values[offset + c] = value;
            }
        }
    }
    for (let i = 0; i < spec.sparkles; i++) {
        const sx = hash2(i, 1, spec.seed + 41);
        const sy = hash2(i, 2, spec.seed + 43);
        const bright = 0.55 + 0.45 * hash2(i, 3, spec.seed + 47);
        const radius = 1.2 + 1.6 * hash2(i, 4, spec.seed + 53);
        const reach = Math.ceil(radius * 2.5);
        const cx = Math.floor(sx * size);
        const cy = Math.floor(sy * size);
        for (let oy = -reach; oy <= reach; oy++) {
            for (let ox = -reach; ox <= reach; ox++) {
                const px = wrap(cx + ox, size);
                const py = wrap(cy + oy, size);
                const distance = Math.hypot(ox, oy) / radius;
                if (distance > 2.4) continue;
                const strength = Math.exp(-2.2 * distance * distance) * bright;
                const offset = (py * size + px) * 3;
                for (let c = 0; c < 3; c++) {
                    values[offset + c] = Math.min(255, values[offset + c] + spec.core[c] * strength);
                }
            }
        }
    }
    const pixels = Buffer.alloc(size * size * 4);
    for (let i = 0; i < size * size; i++) {
        pixels[i * 4] = Math.round(Math.max(0, Math.min(255, values[i * 3])));
        pixels[i * 4 + 1] = Math.round(Math.max(0, Math.min(255, values[i * 3 + 1])));
        pixels[i * 4 + 2] = Math.round(Math.max(0, Math.min(255, values[i * 3 + 2])));
        pixels[i * 4 + 3] = 255;
    }
    return writePng(join(outputDir, spec.file), size, size, pixels);
}

const written = [
    [sources.sandPuff.file, generateSandPuff(sources.sandPuff)],
    [sources.steamGradient.file, generateSteamGradient(sources.steamGradient)],
    [sources.radianiteCrystal.file, generateRadianite(sources.radianiteCrystal)],
    [sources.radianiteCrate.file, generateRadianite(sources.radianiteCrate)],
];
for (const [file, bytes] of written) {
    console.log(`${file}: ${bytes} bytes`);
}
