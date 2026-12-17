'use strict';
// Builds the KAY/O (Grenadier) 1P arms viewmodel files (aim-viewmodel/kayo-player-arms.json,
// .bin, and textures) from the headless CUE4Parse extraction in build/tmp/kayo-arms (or --work).
//
// Usage: node tools/agents/import-kayo-arms.cjs [--work dir] [--out dir]
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const { readPskBones } = require('../skins/lib/actorx.cjs');
const { readGlb, emptyMesh, addGlb, packMesh } = require('../skins/lib/glb.cjs');
const { readPng, encodePng } = require('../skins/lib/png.cjs');

const repo = path.resolve(__dirname, '../..');

function option(name, fallback) {
  const at = process.argv.indexOf('--' + name);
  return at >= 0 ? process.argv[at + 1] : fallback;
}

const work = path.resolve(option('work', path.join(repo, 'build/tmp/kayo-arms')));
const out = path.resolve(option('out', path.join(repo, 'content-src/assets')));
const outModels = path.join(out, 'aim-viewmodel');

function resample(png, width, height) {
  if (png.width === width && png.height === height) return png;
  const rgba = Buffer.alloc(width * height * 4);
  for (let y = 0; y < height; y++) {
    const sy = Math.min(png.height - 1, Math.floor((y + 0.5) * png.height / height));
    for (let x = 0; x < width; x++) {
      const sx = Math.min(png.width - 1, Math.floor((x + 0.5) * png.width / width));
      png.rgba.copy(rgba, (y * width + x) * 4, (sy * png.width + sx) * 4, (sy * png.width + sx) * 4 + 4);
    }
  }
  return { width, height, rgba };
}

function buildTextures(actorxRoot) {
  const texDir = path.join(actorxRoot, 'ShooterGame/Content/Characters/Grenadier/S0/1P/Materials/TeamColors');
  const df = readPng(path.join(texDir, 'FP_Grenadier_S0_Team01_P1_DF.png'));
  const fit = png => resample(png, df.width, df.height);
  const nm = fit(readPng(path.join(texDir, 'FP_Grenadier_S0_Team01_P1_NM.png')));
  const mrae = fit(readPng(path.join(texDir, 'FP_Grenadier_S0_Team01_P1_MRAE.png')));
  const teamMask = fit(readPng(path.join(texDir, 'FP_Grenadier_S0_Team_Mask.png')));

  const pixels = df.width * df.height * 4;
  const color = Buffer.from(df.rgba);
  const orm = Buffer.alloc(pixels);
  const mask = Buffer.alloc(pixels);

  for (let i = 0; i < pixels; i += 4) {
    color[i + 3] = 255;
    // UE4 MRAE: R=Metallic, G=Roughness, B=AO. AimVal ORM: R=AO, G=Roughness, B=Metalness.
    orm[i] = mrae.rgba[i + 2];
    orm[i + 1] = mrae.rgba[i + 1];
    orm[i + 2] = mrae.rgba[i];
    orm[i + 3] = 255;
    // Rendered UV0 shows inverse alpha isolating the emissive panels within the RGB regions.
    const emit = 255 - teamMask.rgba[i + 3];
    mask[i] = emit;
    mask[i + 1] = emit;
    mask[i + 2] = emit;
    mask[i + 3] = 255;
  }

  const dims = { width: df.width, height: df.height };
  return {
    'kayo-player-arms.png': encodePng({ ...dims, rgba: color }),
    'kayo-player-arms-normal.png': encodePng({ ...dims, rgba: nm.rgba }),
    'kayo-player-arms-orm.png': encodePng({ ...dims, rgba: orm }),
    'kayo-player-arms-mask.png': encodePng({ ...dims, rgba: mask })
  };
}

function main() {
  const actorxRoot = path.join(work, 'actorx');
  const pskPath = path.join(actorxRoot, 'ShooterGame/Content/Characters/Grenadier/S0/1P/Models/FP_Grenadier_S0_Skelmesh.psk');
  const glbPath = path.join(work, 'gltf/ShooterGame/Content/Characters/Grenadier/S0/1P/Models/FP_Grenadier_S0_Skelmesh.glb');
  assert(fs.existsSync(pskPath), 'Missing PSK: ' + pskPath);
  assert(fs.existsSync(glbPath), 'Missing GLB: ' + glbPath);

  const pskBones = readPskBones(pskPath);
  const skeleton = {
    names: pskBones.map(b => b.name),
    parents: pskBones.map(b => b.parent),
    t: pskBones.flatMap(b => b.t),
    q: pskBones.flatMap(b => b.q)
  };

  const mesh = emptyMesh();
  const glb = readGlb(glbPath);
  addGlb(mesh, glb, skeleton.names, () => 0);
  const packed = packMesh(mesh, skeleton.names.length);

  const manifest = {
    note: 'KAY/O (Grenadier) first-person arms on the 128-bone rig.',
    arms: {
      verts: packed.meta.verts,
      tris: packed.meta.tris,
      skeleton,
      texture: 'kayo-player-arms.png',
      normalTexture: 'kayo-player-arms-normal.png',
      ormTexture: 'kayo-player-arms-orm.png',
      teamMask: 'kayo-player-arms-mask.png',
      teamMaskChannel: 0,
      normalScaleY: -1,
      roughness: 1.0,
      metalness: 1.0,
      emissiveFactor: [20.0, 20.0, 20.0]
    },
    offsets: {
      'arms.mesh': [0, packed.blob.length]
    }
  };

  fs.mkdirSync(outModels, { recursive: true });
  fs.writeFileSync(path.join(outModels, 'kayo-player-arms.json'), JSON.stringify(manifest));
  fs.writeFileSync(path.join(outModels, 'kayo-player-arms.bin'), packed.blob);

  const textures = buildTextures(actorxRoot);
  for (const [name, buf] of Object.entries(textures)) {
    fs.writeFileSync(path.join(outModels, name), buf);
  }

  console.log(`Wrote kayo-player-arms (${mesh.position.length} verts, ${mesh.indices.length / 3} tris, ${skeleton.names.length} bones) to ${outModels}`);
}

main();
