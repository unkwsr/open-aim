# Optional material texture cache

The existing AIMVALPK files remain the source of truth. The local cooker exports an immutable
thin pack (geometry, materials, animation and other unchanged data) and individually shared
texture objects. Equal texture data is shared only when the original format, color-space flag,
dimensions and complete mip payload also match. Nothing is replaced in the source installation.

## Build and validate

Python needs `xxhash` (or `AIMVAL_XXHASH_DLL` pointing at the built client DLL); BC7 mode also
needs Pillow, NumPy and Microsoft's DirectXTex `texconv` from a verified release. Use a separate
writable directory with adequate free space. Existing sources must be complete valid packs.

```powershell
$source = 'D:\game\resources\native\assets-local\content'
$cache = 'D:\openvaim-material-cache'
$texconv = 'D:\tools\texconv.exe'
python -B native/tools/textures/material_cache.py --cache $cache --mode bc7 --policy viewmodel --texconv $texconv "$source\aim-viewmodel\default-vandal.pack"
python -B native/tools/textures/material_cache.py --cache $cache --mode bc7 --policy equipment --texconv $texconv "$source\equipment\weapon-vandal.pack"
python -B native/tools/textures/material_cache.py --cache $cache --verify --policy viewmodel "$source\aim-viewmodel\default-vandal.pack"
```

Pass several explicit pack paths in one call or use a PowerShell list of pack paths. The viewmodel
policy covers stock aim-viewmodel, installed player-arm/kit and skin viewmodel packs; equipment covers third-person
weapon models. Do not mix recipes in one cache directory. `--mode dedup` needs no encoder and
shares exact original data (including formats/mips that are already compressed).

BC7 is lossy. Only known color, normal and scalar material maps with one RGBA8 level are candidates;
unknown effects, ambiguous data, dimensions not compatible with BC7, and the legacy Gaia/Damascus physical-flip paths are preserved.
The cooker preserves gameShader textures from both the main manifest and the packed
.vfx.json, including point-sampled palette tables and VFX masks. The BC7 recipe uses
material policy 3. Malformed bindings keep the whole viewmodel raw.
Use a fresh cache directory for previously cooked shader packs. Existing manifests are immutable.
The original resolution and color-space flag stay unchanged. Current cooking uses explicit sRGB or
linear UNORM formats, separate alpha filtering, BOX for power-of-two and LINEAR for NPOT mip chains.
At each level, decompressed BC7 is compared against an uncompressed reference generated with the
same filter. RGB and individual-channel PSNR, alpha PSNR and coverage, and normal-vector angular
error must pass the thresholds in `comparison`. A failure retains the original RGBA8 block, not a
lower-resolution substitute. Encoding results and metrics are kept locally in `encodes`. The cooker also examines the primary viewmodel manifest.
Legacy effects with a different color-space contract keep incompatible channels raw; Prime Kunai
variants that may inspect raw alpha stay byte-exact. Unknown primary manifests use dedup only.

For runtime A/B, use the same binary and assets with:

```powershell
$env:AIMVAL_TEXTURE_CACHE_ROOT = $cache
$env:AIMVAL_ASSET_TRACE = '1'
# Launch with normal resource configuration.
```

Remove the environment variable to use the original loader; no rollback copy is needed.

## Integrity, fallback and scope

The cooker verifies the full original XXH3 checksum, binds the manifest to the pack header identity
(version, key, declared checksum, length) and validates the derived thin pack and texture objects.
On cache hits the runtime checks that source identity, hashes the manifest and thin pack, runs the
normal thin-pack parser, and hashes each texture object during bounded reading. It does not reread
and rehash the full source body on the hit path. Use `--verify` to perform the full source check
again. SHA256 addresses include format, color-space flag, mip geometry and bytes. The manifest is
published last via atomic replacement; incomplete or malformed records never replace the original.
These checks detect accidentally corrupt cache records and are not an authentication mechanism.

Missing, stale, malformed or incompatible cache data falls back to original pack loading. If BC7
is unsupported, color-space differs, a physical flip is required or texture creation fails, use the
original image. The lazy original-pack read checks the expected source key and checksum against
the same opened archive it validates and parses, so atomic replacement cannot mix source versions.
The source must remain immutable during the read; concurrent in-place writes are not supported.
The legacy base-mip view and enhanced full-mip view share the same GPU resource. Legacy skin effect
uploads validate the byte format before using the base view; CPU alpha calculations use original
RGBA8 data. This prevents a compressed buffer from being read as a larger raw image.
Custom local skins, unpacked resources and the experimental external shader packages are unchanged.

No new pack downloads, asset redistribution, or automatic deletion are part of this feature. Keeping
both source and cache uses additional local disk space; the size of the derived set is not disk space
freed until a future distribution format can use it directly. No archive-size or FPS gain is implied.
Measure cold/warm first-use load and steady-state performance separately. A/B screenshots at the same
pose and settings remain useful for checking renderer-level appearance beyond the texture metrics.
