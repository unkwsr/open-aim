const fs = require('fs'), path = require('path');
const [glbFile, listFile, out, basisDir] = process.argv.slice(2);
const BASIS = require(path.resolve(basisDir, 'basis_transcoder.js'));
BASIS({ wasmBinary: fs.readFileSync(path.join(basisDir, 'basis_transcoder.wasm')) }).then(M => {
  M.initializeBasis();
  const g = fs.readFileSync(glbFile), L = g.readUInt32LE(12), j = JSON.parse(g.subarray(20, 20 + L)), bin = 20 + L + 8;
  const byName = new Map(j.materials.map(m => [m.name, m])), res = {};
  for (const e of JSON.parse(fs.readFileSync(listFile))) {
    const ti = byName.get(e.name).pbrMetallicRoughness.baseColorTexture.index, t = j.textures[ti];
    const s = t.extensions?.KHR_texture_basisu?.source ?? t.source, v = j.bufferViews[j.images[s].bufferView];
    const k = new M.KTX2File(new Uint8Array(g.subarray(bin + (v.byteOffset ?? 0), bin + (v.byteOffset ?? 0) + v.byteLength)));
    if (!k.isValid() || !k.startTranscoding()) { res[e.name] = null; k.close(); k.delete(); continue; }
    let lv = 0; const n = k.getLevels(); for (let i = 0; i < n; i++) { const info = k.getImageLevelInfo(i, 0, 0); if (Math.max(info.origWidth, info.origHeight) >= 32) lv = i; }
    const size = k.getImageTranscodedSizeInBytes(lv, 0, 0, 13), dst = new Uint8Array(size);
    k.transcodeImage(dst, lv, 0, 0, 13, 0, -1, -1);
    let r = 0, gg = 0, b = 0; const px = size / 4; for (let p = 0; p < size; p += 4) { r += dst[p]; gg += dst[p + 1]; b += dst[p + 2]; }
    res[e.name] = [r / px / 255, gg / px / 255, b / px / 255]; k.close(); k.delete();
  }
  fs.writeFileSync(out, JSON.stringify(res)); console.log(Object.keys(res).length);
});
