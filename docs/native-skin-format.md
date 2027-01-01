# Native skin binary formats (research report)

This report comes from the `native/` source and checks against real files in `CustomSkins/`.
All integers and floats are little-endian. `u8/u32/u64/f32` are fixed width, `str` is
`u64 length` + UTF-8 bytes, and `vec<T>` is `u64 count` + elements
(see `native/rust/av_pack/src/pack.rs`, `Reader`/`Writer`).

## Sources in the repo

| What | Where |
| --- | --- |
| AIMVALPK container reader/writer (Rust) | `native/rust/av_pack/src/pack.rs` |
| C++ read path, AIMVALZ1 wrapper, `read_skin_pack()` | `native/engine/assets/src/pack.cpp` |
| Skin viewmodel loader (`mesh()`, clips, `toViewQuat`, camera, attach) | `native/engine/render/viewmodel/viewmodel.cpp` |
| Skeleton and clip readers (`read_rig`, `read_clip`, `Clip::sample`) | `native/engine/render/viewmodel/rig.cpp` |
| AVFX mesh loader (header + arrays) | `native/engine/render/viewmodel/folder_mesh.inc` |
| Loose JS check of the same layout (meshes/clips) | `native/tools/skins/lib/viewmodel-pack.cjs` |

History: `5e9104a4` (2026-12-17) merged the native engine; `9252f1e4` (2026-12-18) added the
native skin loader and Collection installs. The viewmodel code is ported from the game's
`DXHU7cEs.js` (commit `f74986c`), noted in the comments.

## 1. `viewmodel/<id>.pack` (`AIMVALZ1` wrapper, compressed skin pack)

`read_skin_pack()` reads the first 8 bytes. If they are `AIMVALZ1`, the file is:

```
offset  size  field
0       8     magic "AIMVALZ1" (ASCII)
8       4     u32 uncompressedSize   (size of the inner AIMVALPK archive, 76..512 MiB)
12      4     u32 indexSize          (2..65536; file length must be > 16 + indexSize)
16      indexSize  JSON array of blob names, UTF-8, e.g.
                   ["aim-viewmodel/<id>.json","aim-viewmodel/<id>.bin"]
16+indexSize .. EOF  one Zstandard frame (magic 28 B5 2F FD)
```

Reader checks:

- `ZSTD_getFrameContentSize(frame) == uncompressedSize` and
  `ZSTD_findFrameCompressedSize(frame) == frame.size` (exactly one frame, no trailing data).
- The decompressed bytes are parsed as an AIMVALPK archive (section 2).
- The outer index is not used to locate data; it lists the blob names for discovery/validation
  (`app/custom-skins.js` checks it includes `aim-viewmodel/<id>.json` and `.bin`, and that the
  frame starts with the Zstandard magic).

If the magic is not `AIMVALZ1`, the file is read directly as an uncompressed AIMVALPK archive.

## 2. `AIMVALPK` archive (engine asset pack v1)

Header, 36 bytes (`HEADER_SIZE`):

```
offset  size  field
0       8     magic "AIMVALPK"
8       4     u32 version (= 1)
12      8     u64 source_key
20      8     u64 payloadSize   (must equal fileLength - 36)
28      8     u64 checksum      (XXH3-64 of source_key LE bytes followed by the payload bytes)
```

The payload follows immediately at offset 36 and must be consumed exactly (no extra bytes).
`payloadSize` bytes, in this order:

1. **Scene** (serialized by `write_scene`):
   - `vec<Mesh>`: `str name`, `u64 primitiveCount`, primitives = `vec<Vertex>`, `vec<u32> indices`,
     `u32 material`, `u32 mode`; `Vertex` = 18 f32 (position 3, normal 3, tangent 4, uv0 2,
     uv1 2, color 4) = 72 bytes.
   - `vec<Node>`: `str name`, `u32 mesh`, `u32 parent`, `f32[16] local`, `f32[16] world`,
     `str extras`.
   - `vec<Material>`: `str name`, `f32[4] baseColor`, `f32[3] emissive`, f32 `metallic`,
     `roughness`, `normalScale`, `occlusionStrength`, `alphaCutoff`, `u8 alphaMode`
     (0 opaque, 1 mask, 2 blend), `u8 doubleSided` (0/1), five `TextureSlot`
     (`u32 texture`, `u32 uvSet`, `f32[2] offset`, `f32[2] scale`, `f32 rotation`,
     `u32 wrapS`, `wrapT`, `minFilter`, `magFilter`), `str extras`.
   - `vec<Texture>`: `u8 format` (0 RGBA8, 1 BC7, 2 BC5, 3 BC4, 4 BC1, 5 BC3), `u8 srgb` (0/1),
     `u64 mipCount`, mips = `u32 width`, `u32 height`, `vec<u8> bytes`.
   - `vec<u32> roots`.
2. **Blobs**: `u64 count`, each `str name` + `vec<u8> bytes`.
3. **Images**: `u64 count`, each `str name` + `Texture` (same layout as above).

### Skin packs in practice

Custom viewmodel packs use an **empty scene** (all five counts zero = 40 zero bytes at offsets
36..75, which `app/custom-skins.js` checks) and put the viewmodel in the blobs; some also embed
textures in the images list. Verified on
`CustomSkins/l4-soulstealer-vandal/viewmodel/l4-soulstealer-vandal.pack`: outer `AIMVALZ1` with
raw size 70,936,500, index length 86, zstd frame 28 B5 2F FD; inner `AIMVALPK` version 1 with
`payloadSize = fileLength - 36`, empty scene, 2 blobs (`aim-viewmodel/<id>.json` 12,775 bytes and
`aim-viewmodel/<id>.bin` 2,765,456 bytes), then 5 images (`aim-viewmodel/map-<sha256>-color.png`
and `-data.png`, `-orm.png`; format 0 RGBA8, 2048x2048 and 512x512, no extra bytes at the end).

## 3. Viewmodel JSON manifest and `.bin` payload (for a Blender/FModel converter)

Inside the blob pair `aim-viewmodel/<id>.json` and `aim-viewmodel/<id>.bin`:

- `manifest.offsets` maps a section key (`arms.mesh`, `gun.mesh`, `magazine.mesh`,
  `magazineSpare.mesh`, `redDot.mesh`, `scope.mesh`, `silencer.mesh`, `bullets.mesh`,
  `scopeGlass.mesh`, `<clip>.anim`, `gun.tangents`, ...) to `[start, size]` byte ranges in the
  `.bin`.
- `manifest.arms.skeleton` and `manifest.gun.skeleton` (also used by `magazine*`/other gun parts):
  `names: string[]` (1..256 bones), `parents: int[]` (index < own index, -1 for root),
  `t: f32[]` (3 per bone, bind translation), `q: f32[]` (4 per bone, quaternion `x,y,z,w`;
  `rig.cpp` constructs `glm::quat{w, x, y, z}`), `verts`, `tris`, optional `texture`/`groups`.
- **Mesh section** (`mesh()` in `viewmodel.cpp`), exactly `verts*40 + tris*6` bytes (a larger
  section is allowed):
  - `verts` x position `f32[3]` (32-bit xyz)
  - `verts` x normal `f32[3]`
  - `verts` x uv `f32[2]`
  - `verts` x joints `u8[4]` (bone index per weight slot)
  - `verts` x weights `u8[4]` (0 means the slot is ignored; weight 0 clears its joint)
  - `tris*3` x `u16` indices (must all be < verts)
  - optional `manifest.gun.tangentOffset`: `gun.verts` x `f32[4]` tangents elsewhere in the `.bin`.
- **Clip section** (`<key>.anim` in `offsets`): `frames * bones.length * stride` floats.
  - `stride = 7` by default: per bone `t.xyz` (3 f32) then quaternion as `x,y,z,w`
    (indices 3,4,5,6; `rig.cpp` reads `q = {x[6], x[3], x[4], x[5]}`).
  - `stride = 10` when `format == "trs32"`: `t.xyz` (3), `q xyzw` (4), `scale.xyz` (3),
    sampled with slerp for the rotation.
  - `spec.bones` lists bone indices or bone names; `spec.rig` is `"arms"` or `"gun"`
    (default: key starting with `arms` -> arms, else gun); `frames`, `duration`,
    optional `sampleDuration`, `loopStart`, `timeMap`, `block` (alternate section key).
  - Built-in montage clips may use packed `int16` data (`read_montage_clip` in `rig.cpp`), not
    used for standard custom clips (`trs32` or 7-float f32).
- **Camera/attachment**: `manifest.camera` = `f32[3]` point, `manifest.toViewQuat` = `[x,y,z,w]`
  quaternion (`camera = quat * scale(0.01) * translate(-point)`), `manifest.attach` =
  `{bone, q:[x,y,z,w]}`.
- `manifest.anims` holds clip specs (`armsIdle`, `armsFire`, `gunFire`, `armsReload`, `gunReload`,
  `armsInspect`, `armsWalk`, `armsAds`, ...). `manifest.offsets` covers every section the loader
  reads; `native/tools/skins/lib/viewmodel-pack.cjs` is a good validator for bone bounds.

## 4. AVFX v1 mesh (`effects/<key>.bin`)

AVFX is not inside the `.pack`; it is a loose skin-folder asset loaded by `FolderMesh`
(`native/engine/render/viewmodel/folder_mesh.inc`):

- `effects/meshes.json`: `{"version":1,"meshes":["<key>", ...]}` (up to 16 keys; each key
  `[a-z0-9_-]{1,48}`).
- Per key: `effects/<key>.json` (settings: `version` 1, `bone` in the gun rig, `event` one of
  `always|idle|equip|inspect|reload|fire|ads`, `duration` 0..600, optional `delay`, `clip`,
  `fade`, `loop`, `blend` `"add"` or other, `color` RGBA), optional `effects/<key>.tint.json`
  (`{"color":[...]}`), `effects/<key>.hlsl` (HLSL with `vs_main`/`ps_main`), and
  `effects/<key>.bin`.
- **`<key>.bin` layout** (header read as six `u32`):

```
offset  size  field
0       4     u32 magic   = 0x58465641 ("AVFX" little-endian bytes 41 56 46 58)
4       4     u32 version = 1
8       4     u32 nv      vertices  (1..500000)
12      4     u32 ni      indices   (1..1500000, must be a multiple of 3)
16      4     u32 np      parts     (1..128)
20      4     u32 frames  transform samples (1..3601)
24      nv*32              vertices: f32 p[3], f32 n[3], f32 uv[2]  (all finite)
24+nv*32                  ni * u32 indices (each < nv)
                          np * { u32 first, u32 count }  (count > 0, count % 3 == 0,
                                                           first < ni, first+count <= ni)
                          frames*np * 64 bytes: f32[16] 4x4 matrices (finite), row-major glm::mat4
```

The file size must be exactly
`24 + 32*nv + 4*ni + 8*np + 64*frames*np` and `>= 24`, `<= 32 MiB`. In the header arrays, parts
index into the index buffer and each sample is the bone-local matrix for the attachment bone.

Checked on real files:
`CustomSkins/l2-oni-melee/effects/rim.bin` (0x58465641, v1, nv 448, ni 1320, np 1, frames 1,
size 19712 = formula), `spirit.bin` (396 / 1152 / 1 / 1 = 17376), and
`CustomSkins/l2-syndra-melee/effects/light1.bin` (4 / 6 / 1 / 1 = 248).

## 5. Converter notes (Blender/FModel to `.pack`)

- Write the `.json` manifest first (skeleton, sections, offsets) and the `.bin` payload at the
  offsets it lists; mesh sections are `verts*40 + tris*6` bytes and clips are f32 arrays as above.
- Place both as blobs `aim-viewmodel/<id>.json` and `aim-viewmodel/<id>.bin` in an AIMVALPK file:
  36-byte header (version 1, `source_key`, payload size, XXH3-64 checksum), five zero scene
  counts (empty scene), then blobs count, blobs, images count (0 if no textures), images.
- For custom skins wrap that archive in AIMVALZ1: magic, uncompressed size, index JSON
  (`["aim-viewmodel/<id>.json","aim-viewmodel/<id>.bin"]`), then one zstd frame whose content size
  equals the uncompressed size.
- Keep every joint < skeleton bone count and every clip bone inside its rig (the engine fails with
  "Viewmodel mesh bone outside rig" otherwise). Validate with
  `native/tools/skins/lib/viewmodel-pack.cjs` (`validatePair`/`validateEquip`).
- AVFX meshes are separate loose files (`effects/<key>.bin` + `.json` + `.hlsl` + `meshes.json`),
  not part of `.pack`, and are data-only in local `.ovskin` imports (no `.hlsl` allowed there).
