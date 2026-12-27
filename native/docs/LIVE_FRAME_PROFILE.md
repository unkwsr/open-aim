# Live frame profile

The optional live capture extends the existing map benchmark's D3D11 timestamp/disjoint
queries to normal gameplay. Leave `AIMVAL_FRAME_PROFILE` unset for ordinary play.
It does not change rendering, frame pacing, or the asset selection.

## Capture

From the PowerShell session that launches the game or native client:

```powershell
$env:AIMVAL_FRAME_PROFILE = '600'
$env:AIMVAL_FRAME_PROFILE_WARMUP = '120'
$env:AIMVAL_ASSET_TRACE = '1'
# Launch using the normal resource setup, with the same Release binary and settings each time.
```

`AIMVAL_FRAME_PROFILE` is the maximum number of live, non-preview draw attempts (1 to 3000).
`AIMVAL_FRAME_PROFILE_WARMUP` optionally skips that many draws first (0 to 3000).
Both are strict integers; absent or invalid capture count means disabled. The profile spans
one native client process and excludes the frozen start-preview shot. For load measurements,
use `AIMVAL_ASSET_TRACE=1` from process start, including the menu and first controllable present.

Exit the client normally after the capture and a few extra frames. Its normal `aimval.log`
(`AIMVAL_LOG_DIR` if configured) contains one `frame_profile` JSON summary. Existing reports
written by `--smoke`, `--latency-report` or `--play-test` also contain the JSON object. The
capture never flushes the GPU or waits for query data; eight query slots are recycled only
after their timestamps are ready, and 16 post-capture draws poll older frames. An early exit
or slow GPU may leave `gpu_pending` samples; they are not extrapolated. `gpu_skipped` counts
attempts rejected by a busy ring, `gpu_disjoint` counts invalid timestamps, and
`gpu_query_error` indicates an unavailable/failed query path. CPU frame-span samples still
work if GPU queries cannot be created. No query calls, timers, or memory polling are added
when disabled.

Each distribution reports sample count, p50, p95, p99 and max in milliseconds. The CPU submit
span excludes frame waits and Present, and GPU span is timestamp duration between first and
last submitted frame commands. Both may include CPU/GPU queue gaps, and neither is photon
latency. `present_interval` measures consecutive successful Present returns during capture,
not the monitor refresh rate. Per-pass CPU submission and GPU execution times are paired only
for successfully harvested frames. Missing passes have zero samples rather than fabricated
zero duration. Do not sum separate p99 values.

Passes separate map depth/AO/draw/resolve, arena geometry (including any arena SSAO), agent
rendering, 1P preparation/draw, map/drill/world/flash/screen VFX, finish, HUD/compositing,
overlay and capture copies. Render time outside these scopes remains in the frame span.
VRAM usage is sampled through DXGI at the first, every 60th and final capture attempt; the
reported maximum is sampled usage, not a continuous VRAM peak. Process peak commit and
working set use Windows counters sampled at the same checkpoints.

## Compare fairly

Use the same Release binary configuration, map, spawn/seed, camera, selected agents/skins,
settings and resolution. Compare original vs cooked resources in separate runs, at least
three repetitions each, with the first-use load and warmed steady-state results reported
separately. Do not infer frame-rate gains from texture bytes or WARP test timings. Keep
other GPU workloads stable. Preserve both the source and compatible cache until verified.

After capturing, unset the environment settings before normal launches:

```powershell
Remove-Item Env:AIMVAL_FRAME_PROFILE, Env:AIMVAL_FRAME_PROFILE_WARMUP, Env:AIMVAL_ASSET_TRACE -ErrorAction SilentlyContinue
```
