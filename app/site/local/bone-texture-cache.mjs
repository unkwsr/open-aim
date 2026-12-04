// Equality is checked on final GPU float32 bits, after the original skeleton
// calculation. Changed poses, new arrays and replacement textures still upload.
const previous = new WeakMap();
export function markBoneTexture(skeleton, matrices, texture) {
  if (texture === null) return false;
  if (skeleton.__aimBot && !globalThis.__aimBoneAtlasOff && matrices instanceof Float32Array) return markAtlas(skeleton, matrices, texture);
  // Custom textures may not use the skeleton's matrix array. Keep their native
  // update behavior; equality of an unrelated array cannot prove an upload idle.
  if (!(matrices instanceof Float32Array) || texture.image?.data !== matrices) {
    previous.delete(skeleton);
    texture.needsUpdate = true;
    return true;
  }
  let entry = previous.get(skeleton);
  if (!entry || entry.array !== matrices || entry.texture !== texture || entry.version !== texture.version || entry.source !== texture.source || entry.sourceVersion !== texture.source?.version || entry.words.length !== matrices.length) {
    const words = new Uint32Array(matrices.buffer, matrices.byteOffset, matrices.length);
    entry = { array: matrices, texture, words, last: new Uint32Array(words.length) };
    entry.last.set(words);
    previous.set(skeleton, entry);
    texture.needsUpdate = true;
    entry.version = texture.version;
    entry.source = texture.source;
    entry.sourceVersion = texture.source?.version;
    return true;
  }
  const { words, last } = entry;
  for (let i = 0; i < words.length; i++) {
    if (words[i] !== last[i]) {
      last.set(words);
      texture.needsUpdate = true;
      entry.version = texture.version;
      entry.sourceVersion = texture.source?.version;
      return true;
    }
  }
  return false;
}

/* bone-atlas-v1 (3 Dec 2026): one shared bone texture for all bots (tools/patch-bone-atlas.cjs).
   Row width 1024 texels = 256 matrices; a matrix (4 texels) never crosses a row, and update ranges are split per row
   because three uploads each range as a single row. Same float32 values as each bot's own texture. */
const ATLAS_W = 1024, ROW_FLOATS = ATLAS_W * 4;
let atlas = null;
const forget = typeof FinalizationRegistry === 'function' ? new FinalizationRegistry((slot) => freeSlot(slot)) : null;
function growAtlas(proto, rows) {
  const data = new Float32Array(ROW_FLOATS * rows);
  if (atlas) data.set(atlas.data);
  // same constructor, format and type as Skeleton.computeBoneTexture (DataTexture RGBA float, nearest, no mipmaps)
  const texture = new proto.constructor(data, ATLAS_W, rows, proto.format, proto.type);
  texture.name = 'bot-bone-atlas';
  texture.needsUpdate = true;                       // first upload is always the whole texture
  if (atlas) { atlas.texture.dispose(); atlas.texture = texture; atlas.data = data; atlas.words = new Uint32Array(data.buffer); atlas.rows = rows; }
  else atlas = { texture, data, words: new Uint32Array(data.buffer), rows, used: 0, free: [], fresh: true };
  atlas.fresh = true;
  texture.onUpdate = () => { if (atlas && atlas.texture === texture) atlas.fresh = false; };
}
function allocSlot(skeleton, proto) {
  const count = skeleton.bones.length;
  if (!atlas) growAtlas(proto, Math.max(4, Math.ceil((count * 16 * 16) / ROW_FLOATS)));
  let base = -1;
  const i = atlas.free.findIndex((f) => f.count >= count);
  if (i >= 0) { const f = atlas.free[i]; base = f.base; if (f.count === count) atlas.free.splice(i, 1); else { f.base += count; f.count -= count; } }
  else {
    // keep a skeleton inside whole rows when it fits, so its upload is as few row pieces as possible
    let at = atlas.used; const row = ATLAS_W / 4;
    if (count <= row && Math.floor(at / row) !== Math.floor((at + count - 1) / row)) { atlas.free.push({ base: at, count: row - (at % row) }); at = Math.ceil(at / row) * row; }
    while ((at + count) * 16 > atlas.data.length) growAtlas(proto, atlas.rows * 2);
    base = at; atlas.used = at + count;
  }
  const slot = { base, count, atlas, live: true };
  skeleton.__aimAtlasSlot = slot;
  forget?.register(skeleton, slot, slot);
  return slot;
}
function freeSlot(slot) {
  if (!slot.live || !atlas || slot.atlas !== atlas) return;
  slot.live = false; atlas.free.push({ base: slot.base, count: slot.count });
}
function dirty(slot) {
  if (atlas.fresh) { atlas.texture.needsUpdate = true; return; }
  for (let s = slot.base * 16, end = s + slot.count * 16; s < end;) {
    const e = Math.min(end, (Math.floor(s / ROW_FLOATS) + 1) * ROW_FLOATS);
    atlas.texture.addUpdateRange(s, e - s); s = e;
  }
  atlas.texture.needsUpdate = true;
}
function markAtlas(skeleton, matrices, proto) {
  let slot = skeleton.__aimAtlasSlot, isNew = false;
  if (!slot || !slot.live || slot.atlas !== atlas) { slot = allocSlot(skeleton, proto); isNew = true; }
  const n = slot.count * 16, off = slot.base * 16;
  if (!isNew) {
    let words = slot.words;
    if (!words || slot.src !== matrices) { words = slot.words = new Uint32Array(matrices.buffer, matrices.byteOffset, n); slot.src = matrices; }
    const aw = atlas.words; let same = true;
    for (let k = 0; k < n; k++) if (words[k] !== aw[off + k]) { same = false; break; }
    if (same) return false;
  }
  atlas.data.set(n === matrices.length ? matrices : matrices.subarray(0, n), off);
  dirty(slot);
  return true;
}
// Called by three's renderer for every skinned draw (patched WebGLRenderer setProgram).
export function bindBoneTexture(uniforms, gl, skeleton, textures) {
  const slot = skeleton.__aimAtlasSlot;
  if (slot && slot.live && atlas && slot.atlas === atlas && !globalThis.__aimBoneAtlasOff) {
    uniforms.setValue(gl, 'boneTexture', atlas.texture, textures); uniforms.setValue(gl, 'boneBase', slot.base);
  } else {
    uniforms.setValue(gl, 'boneTexture', skeleton.boneTexture, textures); uniforms.setValue(gl, 'boneBase', 0);
  }
}
export function releaseBoneSlot(skeleton) {
  const slot = skeleton.__aimAtlasSlot; if (!slot) return;
  forget?.unregister(slot); freeSlot(slot); skeleton.__aimAtlasSlot = null;
}
// Test helpers (previews/perf-check): mark a bot's pose as changed; read atlas state.
export function markBoneDirty(skeleton) {
  const slot = skeleton.__aimAtlasSlot;
  if (slot && slot.live && atlas && slot.atlas === atlas && !globalThis.__aimBoneAtlasOff) dirty(slot);
  else if (skeleton.boneTexture) skeleton.boneTexture.needsUpdate = true;
}
export function boneAtlasInfo() { return atlas ? { rows: atlas.rows, used: atlas.used, free: atlas.free.length, fresh: atlas.fresh } : null; }
