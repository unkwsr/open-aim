# Local DXBC cache

The existing stock/custom viewmodel cache now uses the same validated format as selected
expensive in-tree renderer shader families. It does not cache untrusted local skin DXBC,
new shader source from assets, or shader compilation that uses unresolved includes/macros.
The original compiler flags and shader creation path stay unchanged.

## Why these paths

On the i5-10400F Windows machine, one direct D3DCompile call per entry, using the installed
D3DCompiler_47 DLL, embedded HLSL and the production optimization flags, gave these
CPU compile-only results. No game, GPU draw or asset loading was performed in this check.
These are single-run selection measurements, not guaranteed frame or loading times.

| Family | Cold compile sample | Cache policy |
|---|---:|---|
| map_ps, cutout_ps, ssao_ps, sky_ps | 366.5, 329.0, 139.4, 32.1 ms | Cache selected entries |
| Agent world FX mesh/quad/trail PS | 326.5, 158.6, 74.9 ms | Cache PS and mesh VS (26.2 ms) |
| Flash particle family, all 33 entries | 314.5 ms total | Cache this family, not cheap post/trail passes |
| Raze sprite/mesh PS | 44.4, 28.2 ms | Cache these PS only |
| HUD sprite and minimap VS/PS | 2-7 ms each, about 13.5 ms total | Instrument, no new disk writes |

No new startup-wide shader warmup is added. Existing custom skin warmup remains unchanged.

## Integrity and fallback

The v3 key covers the exact expanded source hash and length, loaded compiler DLL fingerprint,
entry, target profile, diagnostic name and both compiler flag sets. The cache writes a
versioned magic, filename tag, payload length and checksum, then atomically replaces the
entry. On reading it checks header and DXBC chunk bounds, required shader chunk, size,
and checksum. Missing, stale, oversized, malformed or unreadable entries compile normally;
the selected renderer shader families also retry compilation once when cached bytes are
rejected by shader creation (including the cached mesh input layouts). Fresh bytecode
is only written by those callers after successful creation. Write failures do not affect
shader compilation. This is corruption detection, not a
signature or a trust boundary. Old v2 entries are ignored, never deleted by the new cache.

`AIMVAL_SHADER_CACHE=0` bypasses disk read/write. For an isolated A/B comparison, set
`AIMVAL_SHADER_CACHE_DIR` to an absolute, empty staging directory, then run the same scene
once cold and again warm. Unset the variable to use `%LOCALAPPDATA%/openVaim/shader-cache`.
With `AIMVAL_ASSET_TRACE=1`, compile and cache-hit messages include the label/entry/profile
and CPU elapsed milliseconds, excluding GPU-device shader creation. Compare the same native
binary and scene, and separate these
numbers from GPU timings and the total time until the scene is controllable.

Focused regression cases in `render_video_tests.cpp` cover key separation, malformed DXBC,
byte-for-byte round trip, corrupt and missing cache recovery, renamed mismatched records,
successful compilation when the destination is unwritable, and recovery from a valid
DXBC envelope rejected by the D3D11 device.
