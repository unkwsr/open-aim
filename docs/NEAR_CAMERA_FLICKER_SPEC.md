# Near camera flicker spec

Ryan reports blur, flicker and jitter near walls and bots, and map shadows that move and flicker as he walks toward a wall. Research only, base 64c6cac. Upstream is openVaim at 91eb5be (`.upstream/open-aim` in the main checkout). No cause below is confirmed yet. The A/B plan separates them before any fix.

Ryan's video settings (`%APPDATA%/AimVal/settings.json`): MSAA 4x, anisotropic 16, `valorant_lighting` on, `ssao` on, `shadow_cascades` on, `sun_shadows` on, render scale 1, `smooth_aim` off.

## What upstream renders

- One static 4096 sun shadow map, drawn once. `app/site/next/js/BiMsX6Xn.js`:

  ```js
  function UL(n,e,t){n.castShadow=!0,n.shadow.mapSize.set(o0,o0),n.shadow.bias=-5e-4,n.shadow.normalBias=.05;...}
  bindRenderer(E){o=E,E.shadowMap.autoUpdate=!1,E.shadowMap.needsUpdate=!0,...}
  ```

  `o0=4096`. No `shadowMap.type=` assignment, so three.js uses its default PCF.
- No cascades and no SSAO, GTAO or SAO in any bundle.
- Camera `new en(Qh(zh,e.aspectRatio),e.aspectRatio,.1,200)`: near 0.1, far 200, the same as ours (`engine/render/src/static_map.cpp:1336-1345`, `XMMatrixPerspectiveFovRH(..., camera_near, 200)`).

Anything that flickers in AimVal but not upstream must come from what we added: cascades, SSAO, or the Duel camera path.

## Hypotheses

### H1. Duel camera position steps at 128 Hz (verified in code, effect unmeasured)

`apps/client/online_session.cpp:1301-1316`:

```cpp
auto state = client_.predicted().movement;
const auto feet = client_.local_pose();
state.position = {feet.x, feet.y, feet.z};
state.crouchAmount = std::lerp(previous_movement_.crouchAmount, state.crouchAmount, interp);
const auto eye = rules_.interpolate(state, state, 1).eye;
```

The eye is the latest predicted tick plus the correction blend (`engine/net/src/client.cpp:187-192`). Only crouch is interpolated with `previous_movement_`. The position holds still between ticks and then jumps. At 6.75 m/s a tick is 5.3 cm. On a monitor faster than 128 Hz, some frames repeat a position and the next one jumps. Parallax makes that jump largest on near geometry: a wall or bot 0.5 m away moves much further on screen than the far map. That reads as jitter or double images near walls and bots, and as "blur" in motion.

The drill camera interpolates (`apps/client/drill_session.cpp:870-883`): `movement_.interpolate(previous_, round_.player(), interp)`. If Ryan sees the flicker only in Duels, H1 is the cause.

### H2. SSAO samples jump near the camera (code fact, not reproduced)

`engine/render/src/ssao_shader.inc`, `horizon_ssao`: radius 0.6 m, 8 directions by 4 steps, `pixelRadius = radius * extent / (2 * projection.xy * center.z)` with no upper clamp. SSAO runs at half resolution (`static_map.cpp:1466-1472`). At 0.5 m depth and 960 half-res pixels across, the radius is about 458 pixels, so each step skips about 115 pixels of a nearby wall. Small motion changes which depth texels those few samples hit, and the AO term can pop. The depth pre-pass draws only visible opaque map batches (`static_map.cpp:1524-1543`). Bots and agents are not in it, so AO also shows through or around them. The AO multiplies lit color in the map shader (`static_map.cpp`, line 364 of the embedded shader: `visibility = sample_ssao(...) * agent_ground_visibility(...)`). `sample_ssao` upsamples with `smoothstep(.035, .3, diff)` on absolute metres, which is a sharp edge near the camera.

### H3. Cascades refit every frame (code fact, not reproduced)

`engine/render/src/shadow_cascades.hpp`, `fit_shadow_cascade`: 3 cascades of 2048 with splits 8, 24 and 60 m. The AABB of the camera slice in light space gets a margin of 2, its top is extended to the map bounds, and the texel snap uses `(hi.x - lo.x) / cascade_size` from the unsnapped extent. The extent changes as the camera turns, so the snap is stable under translation only. Ortho depth is `1 .. hi.z - lo.z + 1`, and `lo.z` follows the camera. `sun_shadow_shader.inc`, `cascade_shadow` applies its depth bias in NDC (`.00008 + .00006 * slope`), so the world-space bias changes when the depth range changes as you walk. Cascades use normal offset `.03`, and the full map `.05` with bias `-5e-4`, so an edge can move where one cascade blends into the next (`cascade_blend_start`, 10 percent of each split). The far cascade is cached until the eye moves more than 1 m (`max_eye_shift`, `static_map.cpp:1381-1432`), so its shadows can step once per metre.

### H4. Texture shimmer from negative LOD bias (code fact, not reproduced)

With `valorant_lighting`, the map sampler is anisotropic 16 with `MipLODBias = -0.5` (`static_map.cpp:1292-1322`). A negative bias over-samples the texture and shimmers on high-frequency surfaces at grazing angles, which is how a wall looks when you walk along it.

### Ruled out

- Agent and map depth mismatch: `engine/render/agents/agent_renderer.cpp:567-596` uses the same near 0.1, far 200, view and roll as the map.
- Coplanar wall z-fighting: fixed on 2026-12-03 (`docs/HANDOFF_HISTORY.md:821-826`). The lattice shows even when the camera is still, which does not match this report.

## Measurement so far

On 2026-12-08, 160 offscreen frames were rendered with the installed 64c6cac client (`--shot ascent 0 --eye -60 5.0 -49 --yaw 72 --pitch 12 --shot-size 1280x720`), a pose with a wall at arm's length on the left. Each frame came from a fresh process, and nothing touched VALORANT, the Riot Client or Vanguard. Two sequences of 8 frames were rendered: eye steps of 1 cm along x, and yaw steps of 0.1 degree. Each ran with Ryan's video flags (`--aa msaa4 --af 16 --valorant-lighting`) and with `--no-ssao`, `--no-shadow-cascades`, `--no-shadows`, and `--no-ssao --no-shadows`.

| Variant | Move: mean abs luma change per step | Turn: mean abs luma change per step | Frame 0 vs default |
|---|---|---|---|
| default | 0.918 to 0.927 | 1.724 to 1.737 | |
| no SSAO | 0.901 to 0.910 | 1.693 to 1.706 | 1.365 |
| no cascades | 0.918 to 0.926 | 1.723 to 1.737 | 0.003 |
| no shadows | 0.948 to 0.958 | 1.772 to 1.786 | 5.921 |
| no SSAO, no shadows | 0.940 to 0.950 | 1.745 to 1.758 | |

The steps are flat in every variant, with no frame jumping above its neighbours. For a still camera at this pose, SSAO, cascades and shadows do not pop under 1 cm or 0.1 degree steps. Cascades barely change this view (0.003), because the near wall is in shade. This lowers H2 and H3 for shaded walls only. Sunlit walls, a bot near the camera, and real per-frame state (far cache, frame pacing) are untested. H1 cannot show up in offscreen frames.

## A/B plan

Run every live step with `node tools/game-guard.mjs` first, `--monitor secondary`, no real mouse, keyboard or focus, and stop each client by its exact PID.

1. **Scripted walk (new dev aid).** Add `--auto-walk <forward|strafe> <seconds>` to `apps/client/main.cpp`. It feeds a constant move input into both `DrillSession` and `OnlineSession` input building, so no OS input is needed. Add `AIMVAL_CAMERA_TRACE=1`, which logs per frame `frame, render_seconds, alpha, eye.xyz, yaw, pitch` from `camera(fov, a)` in both sessions.
2. **H1 check.** Run `--play-test <drill.json> --auto-walk forward 3` and `--solo-duel ascent --auto-walk forward 3`, both with `--fps-cap 240`. From the trace, compute the per-frame eye step. H1 is confirmed if the Duel steps alternate between 0 and about 5.3 cm while the drill steps are even at about 2.8 cm. Then capture both with `PrintWindow` at the same spot facing a wall and compare by eye.
3. **H2, H3 and H4 live.** Repeat the Duel walk toward a sunlit wall and past a bot, each with one of `--no-ssao`, `--no-shadow-cascades`, `--no-far-shadow-cache` and `--no-shadows`, and once without `--valorant-lighting`. Capture a `PrintWindow` frame sequence at 60 frames per second of walk. For each pair of consecutive frames, compute the mean abs luma change in the wall region (the diff script from the offscreen run, applied to a crop). A variant that removes the spikes owns the flicker.
4. **Offscreen extension.** Repeat the offscreen sequence for a sunlit wall and with an agent placed 1 m from the eye (`--agent-shot <json>`), with 5 cm steps (one Duel tick at full speed). That shows how much cascades and SSAO change between ticks.

## Fix directions, by which check fails

- **H1:** keep the previous predicted position (`previous_movement_.position`, already saved at `online_session.cpp:995` before each step) and lerp the eye with `interp`, as the drill does: `rules_.interpolate(previous_state, state, interp)`. Apply the correction blend to both ends so a reconciliation stays smooth. Test: a unit test that `camera(fov, .5)` lies halfway between two ticks.
- **H2:** clamp `pixelRadius` to about 64 half-res pixels and fade AO to 0 within the first 1 m (`center.z`). Add bots and agents to the AO depth pass, or mask AO under them.
- **H3:** fit cascade 0 and 1 to a bounding sphere of the slice (a fixed size, so the snap is stable under rotation), snap in light space, and fix the ortho depth to the map's light-space extent so the bias stays constant. Match the cascade normal offset and bias to the full map (`.05`, `-5e-4`) so the blend does not move edges. Or drop cascades near walls and use the full map only, as upstream does.
- **H4:** set `MipLODBias` to 0.

## Unknown

- Whether Ryan sees it in drills, Duels or both. That alone confirms or rules out H1.
- Ryan's monitor refresh rate and FPS cap. H1 judder needs a frame rate above 128.
- No live capture yet. The offscreen run covers one shaded pose and cannot see temporal effects.
