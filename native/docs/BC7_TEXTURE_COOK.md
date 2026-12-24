# Optional BC7 cook for local agent atlases

The local agent packs use full-resolution texture atlases. Cook them once, offline, instead of
recreating the mip chain every time an agent is loaded. The cooked packs live in a separate,
source-bound cache; the original packs remain the source of truth.

This is a lossy texture encoding optimization, not a resampling or lower-detail setting. BC7
preserves the base dimensions, material channels and asset geometry. Measure the error and check
the result in the renderer rather than treating compression as bit-exact or assuming visual
parity from the file size alone.

## Current implementation

| Path (relative to `native/`) | Role |
|---|---|
| `tools/agents/agent_pack.py` | Writes AIMVALPK v1 blob/image packs with one RGBA8 level and checksums |
| `tools/agents/cook-agent-bc7.py` | Encodes the local agent atlases with DirectXTex texconv, validates the full chain and publishes a separate cache |
| `tools/agents/test_agent_bc7.py` | Rejects stale sources, damaged packs, changed texture identity and incomplete mip chains |
| `engine/assets/src/pack.cpp` | Reads and validates the pack payload |
| `engine/render/agents/agent_data.cpp` | Resolves the local agent rig and its texture data |
| `engine/render/agents/agent_renderer.cpp` | Selects the cache and creates the D3D11 textures |
| `engine/core/include/av/core/asset_trace.hpp` | Opt-in asset timing diagnostics |

The cooker reads `assets-local/content/agents/<id>-local.pack` and writes
`assets-local/content/agents/.bcn-cache/<id>-local.pack`. It copies the non-image prefix
(including materials, mesh and animation blobs), preserves the image names and colour-space flags,
and replaces the RGBA8 image data with BC7 subresources down to 1x1. Texconv is called with
`-dx10 -sepalpha -m 0 -f BC7_UNORM[_SRGB]`, with the actual DXGI format chosen from the source
texture's sRGB flag. The DDS header, dimensions, format, mip count and byte counts are checked.

The cooked pack's source key is the source pack checksum, not a file timestamp. The cooker
validates that identity, the unchanged blob prefix and a complete mip chain, then atomically
replaces the cache file. It does not write to the original pack.

At load time the renderer reads the source and cache headers, matches the stored source fingerprint
and attempts to read/upload the cooked pack. Missing, stale, invalid or unsupported caches fall
back to the original RGBA8 path. Keep both files. The cache's own pack checksum is validated by
the pack reader; the fingerprint is an integrity/version check, not an authenticity certificate.

## Texture format and material contract

| Texture use | Source colour flag | Cooked D3D11 format |
|---|---|---|
| Albedo / colour (including the Jett blade colour atlas) | sRGB | `DXGI_FORMAT_BC7_UNORM_SRGB` |
| Normal | Linear | `DXGI_FORMAT_BC7_UNORM` |
| ORM (occlusion, roughness, metalness) | Linear | `DXGI_FORMAT_BC7_UNORM` |

Never force sRGB on normal or ORM data, or reinterpret a colour map as linear to make a
comparison pass. Preserve alpha, channel packing, dimensions and the importer-provided colour flag.
The current cooker uses BC7 for **all** of these maps, not BC5. It does not repack normals or change
their coordinate convention. `-sepalpha` treats alpha separately during filtering; it is not a
guarantee of identical cutout coverage at every mip level.

Do not reduce the resolution just to fit a conventional 4096 limit. The current atlases include
non-power-of-two sizes, e.g. 2052x4364 and 2052x5392. The D3D11 BC7 path requires base dimensions
divisible by four, within the 16384 texture limit, and a complete, correctly sized mip chain.
Each 4x4 block occupies 16 bytes, including the final partial blocks at small mip levels. The
cooker validates the DDS result at the original size instead of truncating the atlas.

D3D11 creates the cooked texture as `D3D11_USAGE_IMMUTABLE` with every mip supplied as initial
subresource data. There is no runtime `GenerateMips` for that texture. The original local RGBA8 path uses
`UpdateSubresource` and `GenerateMips`. Both paths already store decoded pixels or BC7 blocks, not PNG. BC7 is sampled by the
GPU directly; driver allocation and staging overhead are not measured by the pack size.

## Measurements from the current eight-agent set

All 25 input images in these eight packs are RGBA8 with one mip. There are three body maps per
agent and an additional Jett blade map. Re-running `--check --quality` on the existing caches
validated all eight packs and all 25 complete mip chains.

| Agent id (export codename) | Original pack (MiB) | Cooked pack (MiB) |
|---|---:|---:|
| jett (Wushu) | 119.14 | 48.18 |
| neon (Sprinter) | 83.75 | 31.49 |
| chamber (Deadeye) | 81.34 | 28.88 |
| reyna (Vampire) | 130.35 | 45.97 |
| iso (Sequoia) | 106.56 | 38.27 |
| raze (Clay) | 75.82 | 27.50 |
| cypher (Gumshoe) | 51.09 | 18.99 |
| smonk (Smonk) | 81.63 | 29.37 |
| **Total (from exact byte sizes)** | **729.69** | **268.65** |

765,139,128 bytes to 281,695,352 bytes, a **63.2% reduction** (2.72x smaller), even with the
complete cooked mip chains. The original, single-mip texture payload is 691.87 MiB, about 95% of
the original pack set. The non-texture data is unchanged.

The same dimensions with a full RGBA8 chain would occupy approximately 922.45 MiB of raw
texture data; the cooked BC7 chains actually contain 230.82 MiB. This near-4x difference is a
format-level payload calculation, not a measurement of live VRAM or an overall game memory
reduction. Smaller pack reads and precomputed mips also remove work from the hot load path;
measure real load time on the target machine.

The quality checker decodes the top BC7 mip and compares every base pixel with the original:

| Metric | Observed range/result |
|---|---:|
| Albedo RGB PSNR | 48.49-53.83 dB |
| ORM RGB PSNR | 46.14-54.62 dB |
| Normal RGB PSNR | 40.26-45.80 dB |
| Jett blade RGB PSNR | 58.58 dB |
| Alpha PSNR, all 25 images | 55.17-72.98 dB |
| Mean normal angle error, per atlas | 0.379-0.672 degrees |
| Largest reported absolute alpha coverage change (alpha >= 0.5) | 0.0003 percentage points |

PSNR is measured in the stored 8-bit channel values (not linear-light/perceptual PSNR).
Normal error is a mean angular error after mapping RGB into signed vectors. Alpha coverage is
the change in the fraction of base pixels above the stated threshold, not the maximum alpha
error at an individual pixel. These measurements show small encoding errors for this set.
They do not measure lower-mip loss, every possible texture, specular response or visual parity
in a moving scene. Check skin highlights, eyes, hair and silhouette edges in the game.

## Cook and verify

Run from the repository root. Python dependencies are listed in
`native/tools/agents/requirements.txt`; use a compatible Python/Pillow version with BC7 DDS
decode support for the quality check. Obtain Microsoft's DirectXTex `texconv.exe` separately.
The tool needs enough temporary disk space and RAM to encode the large atlases.

```powershell
python -m pip install -r native/tools/agents/requirements.txt

# All eight local agents (set this path to the actual DirectXTex executable).
$texconv = 'C:\tools\DirectXTex\texconv.exe'
python native/tools/agents/cook-agent-bc7.py --texconv $texconv

# Recook only an updated agent (repeat --agent for multiple agents).
python native/tools/agents/cook-agent-bc7.py --texconv $texconv --agent jett

# Read-only structural and top-mip quality checks, no encoder needed.
python native/tools/agents/cook-agent-bc7.py --check --quality
python -B native/tools/agents/test_agent_bc7.py
```

For a separate workspace, add `--content <path-to-content>` to the cooker or validator.
That path is the directory containing `agents/`, not the `agents/` or `.bcn-cache/`
directory itself. The cooker only knows the eight ids listed above; extending it to a new
agent requires adding the id and validating the new pack and texture contract. Do not copy
another agent's cooked pack over it.

After any change to a source pack, even one that only changes animation or metadata, rerun
the cook for that source. The old cache should fail the source-key check until replaced.
Use `--check` for structural validation alone and add `--quality` for the base-mip comparison.
Both flags are read-only when used together.

### A/B in the running client

Start a fresh application/engine process for each configuration. Cached D3D objects and the
trace flag are process-local; changing an environment variable after the process has started
does not invalidate them.

```powershell
# Cooked (default) path
Remove-Item Env:AIMVAL_AGENT_BCN -ErrorAction SilentlyContinue
$env:AIMVAL_ASSET_TRACE = '1'
# Launch the native client from this shell with the normal content setup.

# Original RGBA8 comparison (exit the client before this run)
$env:AIMVAL_AGENT_BCN = '0'
# Launch the same client and repeat the same scene.
```

`AIMVAL_AGENT_BCN=0` is a diagnostic switch. Unset it for normal use; any value other than
`0` permits a valid cache. Remove `Env:AIMVAL_ASSET_TRACE` after measuring.

Compare the same model, pose, skin, lighting and settings, including near and far shots
of the face, hair, cloth, highlights, alpha cutouts, and motion at different mip levels.
Repeat cold and warm runs with the same set of visible agents. Compare
`asset pack.read-checksum-parse`, `asset pack.materialize`, the cooked path's
`asset texture.agent-bc7-create-cpu`, the available presentation timings and
`asset memory.bytes` (process and DXGI counters). CPU-side texture creation time is not GPU
execution time; use GPU measurements if needed. Missing cache events can indicate a fallback,
so check warnings and the expected source fingerprint before drawing conclusions.

### Checklist

- Keep the original RGBA8 pack and correct material flags. Verify the cooked pack belongs to
  the new source, not a different revision or agent.
- Validate the non-texture prefix, texture names, dimensions, colour flags and full mip sizes.
- Compare decoded quality against the source, then inspect the A/B game render across distances.
  If a new texture fails, fix the cook or keep the original for that asset; do not lower resolution
  or silently change its format just to pass the check.
- Measure load times and memory with the same scene. Do not quote the pack ratio as a measured
  frame-rate or VRAM improvement.
- Keep this pipeline enabled for valid caches. Do not delete the cooker or permanently disable
  BC7 to work around an unrelated rig/material problem. The original RGBA8 pack is the fallback,
  and a stale or absent cache is a signal to validate/recook it.
- Both originals and cooked files are generated assets in the ignored local content layer.
  Distribute them separately when authorized, not in Git. See [Adding a skin](SKINS_ADDING.md).

## Extending the cook

The current implementation is scoped to the eight local body packs. The local
`content/aim-viewmodel/` set contains about 2083 MiB; `content/equipment/` contains about
379 MiB for the 20 stock weapons and melee, or 399 MiB including the Tour de Force pack.
These are sizes of the current original local pack sets, not estimates of compressed sizes.

The same offline idea could reduce texture payloads and cold-load work there, but do not
run the agent cooker on arbitrary weapon/equipment packs. Inventory their actual image formats,
shared textures, material flags, transparency, dimensions and existing mip chains first.
They may already contain compressed data or use texture paths with different semantics. Add a
format-aware, source-bound cooker and loader for those types, validate shared texture identity,
then measure separate 1P/3P render parity, mip behaviour, texture creation, memory and load times.

A release or external resource archive under 2 GB is a useful target to measure, not a promise.
The eight-agent cache ratio cannot be extrapolated to all weapons, meshes, animations and audio.
Measure the final archive (including required originals and other resources) before changing
distribution; keep the backward-compatible source and fallback path until the new format is
verified.
