#!/usr/bin/env node
// Generates an original 8x4 (1024x512) RGBA flipbook atlas for the KAY/O 3P visor.
// No external dependencies: uses Node's built-in zlib to encode a standard PNG.

import fs from 'node:fs';
import path from 'node:path';
import zlib from 'node:zlib';

const COLS = 8;
const ROWS = 4;
const CELL = 128;
const WIDTH = COLS * CELL;
const HEIGHT = ROWS * CELL;

const pixels = new Uint8Array(WIDTH * HEIGHT * 4);

function clamp(v, lo, hi) {
    return v < lo ? lo : v > hi ? hi : v;
}

function mix(a, b, t) {
    return a + (b - a) * t;
}

function smoothstep(edge0, edge1, x) {
    const t = clamp((x - edge0) / (edge1 - edge0), 0, 1);
    return t * t * (3 - 2 * t);
}

// Signed distance to a rounded box centered at (0, 0) with half-extents (hx, hy) and radius r.
function sdRoundBox(px, py, hx, hy, r) {
    const qx = Math.abs(px) - hx + r;
    const qy = Math.abs(py) - hy + r;
    const ox = Math.max(qx, 0);
    const oy = Math.max(qy, 0);
    return Math.hypot(ox, oy) + Math.min(Math.max(qx, qy), 0) - r;
}

// Distance to a line segment from (ax, ay) to (bx, by).
function sdSegment(px, py, ax, ay, bx, by) {
    const pax = px - ax;
    const pay = py - ay;
    const bax = bx - ax;
    const bay = by - ay;
    const h = clamp((pax * bax + pay * bay) / (bax * bax + bay * bay || 1), 0, 1);
    return Math.hypot(pax - bax * h, pay - bay * h);
}

function blendPixel(x, y, r, g, b, a) {
    if (x < 0 || x >= WIDTH || y < 0 || y >= HEIGHT || a <= 0) return;
    const idx = (y * WIDTH + x) * 4;
    const srcA = clamp(a, 0, 1);
    const dstA = pixels[idx + 3] / 255;
    const outA = srcA + dstA * (1 - srcA);
    if (outA <= 1e-6) return;
    pixels[idx] = clamp(Math.round((r * srcA + pixels[idx] * dstA * (1 - srcA)) / outA), 0, 255);
    pixels[idx + 1] = clamp(Math.round((g * srcA + pixels[idx + 1] * dstA * (1 - srcA)) / outA), 0, 255);
    pixels[idx + 2] = clamp(Math.round((b * srcA + pixels[idx + 2] * dstA * (1 - srcA)) / outA), 0, 255);
    pixels[idx + 3] = clamp(Math.round(outA * 255), 0, 255);
}

function addGlow(x, y, r, g, b, a) {
    if (x < 0 || x >= WIDTH || y < 0 || y >= HEIGHT || a <= 0) return;
    const idx = (y * WIDTH + x) * 4;
    const srcA = clamp(a, 0, 1);
    pixels[idx] = clamp(Math.round(pixels[idx] + r * srcA), 0, 255);
    pixels[idx + 1] = clamp(Math.round(pixels[idx + 1] + g * srcA), 0, 255);
    pixels[idx + 2] = clamp(Math.round(pixels[idx + 2] + b * srcA), 0, 255);
    pixels[idx + 3] = clamp(Math.round(Math.max(pixels[idx + 3], srcA * 255)), 0, 255);
}

const CYAN = [20, 235, 255];
const MAGENTA = [255, 42, 160];
const DEEP_VISOR = [10, 18, 34];

function drawCell(col, row, drawFn) {
    const ox = col * CELL;
    const oy = row * CELL;
    for (let y = 0; y < CELL; ++y) {
        const ny = (y + 0.5) / CELL * 2 - 1; // -1..1 (top is -1, bottom is +1)
        for (let x = 0; x < CELL; ++x) {
            const nx = (x + 0.5) / CELL * 2 - 1; // -1..1
            drawFn(ox + x, oy + y, nx, ny, x, y);
        }
    }
}

function drawVisorBase(px, py, nx, ny, yPx, rimColor, rimStrength, scanPhase) {
    // Rounded-rect visor silhouette
    const dVisor = sdRoundBox(nx, ny, 0.86, 0.72, 0.22);
    if (dVisor > 0.06) return false;
    const bgAlpha = 1 - smoothstep(-0.02, 0.03, dVisor);
    if (bgAlpha > 0) {
        const scan = 0.85 + 0.15 * Math.sin((yPx + scanPhase * 16) * 0.45);
        blendPixel(px, py, DEEP_VISOR[0] * scan, DEEP_VISOR[1] * scan, DEEP_VISOR[2] * scan, bgAlpha * 0.86);
    }
    // Thin glowing border around visor
    const border = 1 - smoothstep(0.0, 0.038, Math.abs(dVisor));
    if (border > 0) {
        addGlow(px, py, rimColor[0], rimColor[1], rimColor[2], border * rimStrength);
    }
    return true;
}

function renderIdle(frame) {
    const col = frame % COLS;
    const row = 0;
    const blink = frame === 6 ? 0.18 : 1.0;
    const pulse = 0.82 + 0.18 * Math.sin((frame / 8) * Math.PI * 2);

    drawCell(col, row, (px, py, nx, ny, _x, yPx) => {
        if (!drawVisorBase(px, py, nx, ny, yPx, CYAN, 0.55 * pulse, frame)) return;

        // Two clean pill eyes
        const eyeY = -0.14;
        const eyeH = 0.16 * blink;
        const dLeft = sdRoundBox(nx + 0.32, ny - eyeY, 0.17, eyeH, Math.min(0.06, eyeH));
        const dRight = sdRoundBox(nx - 0.32, ny - eyeY, 0.17, eyeH, Math.min(0.06, eyeH));
        const dEye = Math.min(dLeft, dRight);
        const core = 1 - smoothstep(-0.01, 0.025, dEye);
        const halo = 1 - smoothstep(0.0, 0.14, Math.max(dEye, 0));
        if (halo > 0) addGlow(px, py, CYAN[0], CYAN[1], CYAN[2], halo * 0.45 * pulse);
        if (core > 0) blendPixel(px, py, 190, 255, 255, core);

        // Subtle magenta eyebrow / corner telemetry ticks
        const dTickL = sdSegment(nx, ny, -0.66, -0.46, -0.50, -0.46);
        const dTickR = sdSegment(nx, ny, 0.50, -0.46, 0.66, -0.46);
        const tick = 1 - smoothstep(0.01, 0.035, Math.min(dTickL, dTickR));
        if (tick > 0) addGlow(px, py, MAGENTA[0], MAGENTA[1], MAGENTA[2], tick * 0.85);

        // Neutral mouth equalizer bar with gentle scan pulse
        const mouthW = 0.34 + 0.04 * Math.sin(frame * 0.8);
        const dMouth = sdRoundBox(nx, ny - 0.30, mouthW, 0.045, 0.02);
        const mCore = 1 - smoothstep(-0.005, 0.02, dMouth);
        const mHalo = 1 - smoothstep(0.0, 0.09, Math.max(dMouth, 0));
        if (mHalo > 0) addGlow(px, py, MAGENTA[0], MAGENTA[1], MAGENTA[2], mHalo * 0.4);
        if (mCore > 0) blendPixel(px, py, MAGENTA[0], MAGENTA[1], MAGENTA[2], mCore * 0.95);
    });
}

function renderFire(frame) {
    const col = frame % COLS;
    const row = 1;
    const strobe = (frame % 2 === 0) ? 1.0 : 0.78;

    drawCell(col, row, (px, py, nx, ny, _x, yPx) => {
        if (!drawVisorBase(px, py, nx, ny, yPx, MAGENTA, 0.75 * strobe, frame * 2)) return;

        // Aggressive inward-slanted eyes (> <)
        const dL = sdSegment(nx, ny, -0.52, -0.26, -0.16, -0.08);
        const dR = sdSegment(nx, ny, 0.52, -0.26, 0.16, -0.08);
        const dEye = Math.min(dL, dR) - 0.045;
        const core = 1 - smoothstep(-0.01, 0.025, dEye);
        const halo = 1 - smoothstep(0.0, 0.15, Math.max(dEye, 0));
        if (halo > 0) addGlow(px, py, MAGENTA[0], MAGENTA[1], MAGENTA[2], halo * 0.6 * strobe);
        if (core > 0) blendPixel(px, py, 255, 210, 240, core);

        // Animated 5-bar voice/muzzle equalizer mouth
        let dBars = 1.0;
        for (let b = -2; b <= 2; ++b) {
            const bx = b * 0.14;
            const amp = 0.06 + 0.08 * Math.abs(Math.sin(frame * 1.4 + b * 1.1));
            const db = sdRoundBox(nx - bx, ny - 0.28, 0.04, amp, 0.015);
            dBars = Math.min(dBars, db);
        }
        const mCore = 1 - smoothstep(-0.005, 0.02, dBars);
        const mHalo = 1 - smoothstep(0.0, 0.09, Math.max(dBars, 0));
        if (mHalo > 0) addGlow(px, py, CYAN[0], CYAN[1], CYAN[2], mHalo * 0.55);
        if (mCore > 0) blendPixel(px, py, CYAN[0], CYAN[1], CYAN[2], mCore);
    });
}

function renderAds(frame) {
    const col = frame % COLS;
    const row = 2;
    const lock = 0.85 + 0.15 * Math.sin((frame / 8) * Math.PI * 2);

    drawCell(col, row, (px, py, nx, ny, _x, yPx) => {
        if (!drawVisorBase(px, py, nx, ny, yPx, CYAN, 0.65 * lock, frame * 0.5)) return;

        // Narrowed focused eyes + central targeting reticle
        const dL = sdRoundBox(nx + 0.35, ny + 0.14, 0.18, 0.055, 0.02);
        const dR = sdRoundBox(nx - 0.35, ny + 0.14, 0.18, 0.055, 0.02);
        const dEye = Math.min(dL, dR);
        const core = 1 - smoothstep(-0.01, 0.02, dEye);
        const halo = 1 - smoothstep(0.0, 0.12, Math.max(dEye, 0));
        if (halo > 0) addGlow(px, py, CYAN[0], CYAN[1], CYAN[2], halo * 0.5);
        if (core > 0) blendPixel(px, py, 200, 255, 255, core);

        // Center reticle ring + dot in magenta
        const rCenter = Math.hypot(nx, ny + 0.14);
        const dRing = Math.abs(rCenter - 0.11) - 0.015;
        const dDot = rCenter - 0.03;
        const ret = 1 - smoothstep(-0.005, 0.02, Math.min(dRing, dDot));
        if (ret > 0) addGlow(px, py, MAGENTA[0], MAGENTA[1], MAGENTA[2], ret * 0.95 * lock);

        // Steady thin tactical mouth line
        const dMouth = sdRoundBox(nx, ny - 0.30, 0.28, 0.028, 0.012);
        const mCore = 1 - smoothstep(-0.005, 0.018, dMouth);
        if (mCore > 0) blendPixel(px, py, CYAN[0], CYAN[1], CYAN[2], mCore * 0.9);
    });
}

function renderHitReact(frame) {
    const col = frame; // 0..3
    const row = 3;
    const tear = (frame % 2 === 0 ? 1 : -1) * 0.05;

    drawCell(col, row, (px, py, nx, ny, _x, yPx) => {
        const sx = nx + (Math.abs(ny) < 0.12 ? tear : 0);
        if (!drawVisorBase(px, py, sx, ny, yPx, MAGENTA, 0.95, frame * 4)) return;

        // X eyes in magenta/cyan
        const dLX1 = sdSegment(sx, ny, -0.46, -0.28, -0.18, -0.02);
        const dLX2 = sdSegment(sx, ny, -0.46, -0.02, -0.18, -0.28);
        const dRX1 = sdSegment(sx, ny, 0.18, -0.28, 0.46, -0.02);
        const dRX2 = sdSegment(sx, ny, 0.18, -0.02, 0.46, -0.28);
        const dEye = Math.min(dLX1, dLX2, dRX1, dRX2) - 0.032;
        const core = 1 - smoothstep(-0.01, 0.02, dEye);
        const halo = 1 - smoothstep(0.0, 0.14, Math.max(dEye, 0));
        if (halo > 0) addGlow(px, py, MAGENTA[0], MAGENTA[1], MAGENTA[2], halo * 0.7);
        if (core > 0) blendPixel(px, py, 255, 220, 245, core);

        // Jagged error mouth
        const dM1 = sdSegment(sx, ny, -0.36, 0.26, -0.18, 0.36);
        const dM2 = sdSegment(sx, ny, -0.18, 0.36, 0.0, 0.22);
        const dM3 = sdSegment(sx, ny, 0.0, 0.22, 0.18, 0.36);
        const dM4 = sdSegment(sx, ny, 0.18, 0.36, 0.36, 0.26);
        const dMouth = Math.min(dM1, dM2, dM3, dM4) - 0.025;
        const mCore = 1 - smoothstep(-0.005, 0.02, dMouth);
        if (mCore > 0) blendPixel(px, py, CYAN[0], CYAN[1], CYAN[2], mCore);
    });
}

function renderDeath(frame) {
    const col = 4 + frame; // 4..7
    const row = 3;
    const power = mix(0.85, 0.25, frame / 3);

    drawCell(col, row, (px, py, nx, ny, _x, yPx) => {
        if (!drawVisorBase(px, py, nx, ny, yPx, MAGENTA, 0.35 * power, frame)) return;

        // Offline X eyes dimming to final frame
        const dLX1 = sdSegment(nx, ny, -0.44, -0.24, -0.20, -0.04);
        const dLX2 = sdSegment(nx, ny, -0.44, -0.04, -0.20, -0.24);
        const dRX1 = sdSegment(nx, ny, 0.20, -0.24, 0.44, -0.04);
        const dRX2 = sdSegment(nx, ny, 0.20, -0.04, 0.44, -0.24);
        const dEye = Math.min(dLX1, dLX2, dRX1, dRX2) - 0.028;
        const core = 1 - smoothstep(-0.01, 0.02, dEye);
        if (core > 0) {
            blendPixel(px, py, MAGENTA[0] * power, MAGENTA[1] * power, MAGENTA[2] * power, core * (0.4 + 0.6 * power));
        }

        // Flat offline mouth line
        const dMouth = sdRoundBox(nx, ny - 0.28, 0.30, 0.025, 0.01);
        const mCore = 1 - smoothstep(-0.005, 0.018, dMouth);
        if (mCore > 0) {
            blendPixel(px, py, CYAN[0] * power, CYAN[1] * power, CYAN[2] * power, mCore * 0.5);
        }
    });
}

for (let i = 0; i < 8; ++i) renderIdle(i);
for (let i = 0; i < 8; ++i) renderFire(i);
for (let i = 0; i < 8; ++i) renderAds(i);
for (let i = 0; i < 4; ++i) renderHitReact(i);
for (let i = 0; i < 4; ++i) renderDeath(i);

// Minimal PNG encoder
function crc32(buf) {
    let c = 0xffffffff;
    for (let i = 0; i < buf.length; ++i) {
        c ^= buf[i];
        for (let k = 0; k < 8; ++k) {
            c = (c >>> 1) ^ (c & 1 ? 0xedb88320 : 0);
        }
    }
    return (c ^ 0xffffffff) >>> 0;
}

function chunk(type, data) {
    const len = Buffer.alloc(4);
    len.writeUInt32BE(data.length, 0);
    const typeBuf = Buffer.from(type, 'ascii');
    const crcInput = Buffer.concat([typeBuf, data]);
    const crcBuf = Buffer.alloc(4);
    crcBuf.writeUInt32BE(crc32(crcInput), 0);
    return Buffer.concat([len, typeBuf, data, crcBuf]);
}

const ihdr = Buffer.alloc(13);
ihdr.writeUInt32BE(WIDTH, 0);
ihdr.writeUInt32BE(HEIGHT, 4);
ihdr[8] = 8; // bit depth
ihdr[9] = 6; // RGBA
ihdr[10] = 0;
ihdr[11] = 0;
ihdr[12] = 0;

const raw = Buffer.alloc((WIDTH * 4 + 1) * HEIGHT);
for (let y = 0; y < HEIGHT; ++y) {
    const rowStart = y * (WIDTH * 4 + 1);
    raw[rowStart] = 0; // filter None
    Buffer.from(pixels.buffer, y * WIDTH * 4, WIDTH * 4).copy(raw, rowStart + 1);
}

const idat = zlib.deflateSync(raw, { level: 9 });
const png = Buffer.concat([
    Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]),
    chunk('IHDR', ihdr),
    chunk('IDAT', idat),
    chunk('IEND', Buffer.alloc(0)),
]);

const outPath = path.resolve('data/render/agents/kayo-face-atlas.png');
fs.mkdirSync(path.dirname(outPath), { recursive: true });
fs.writeFileSync(outPath, png);
console.log(`Generated ${outPath} (${WIDTH}x${HEIGHT}, ${png.length} bytes)`);
