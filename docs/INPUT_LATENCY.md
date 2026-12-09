# Input and latency

The goal is that a Valorant player cannot tell AimVal's mouse and click handling apart from Valorant's at the same sensitivity, DPI, FOV and frame rate. That comes down to five things: what the mouse counts turn into, when they are read, what they change, how the frame gets to the screen, and how the movement sim is stepped.

## What is known about Valorant

| Fact | Status | Source |
|---|---|---|
| Valorant runs on Unreal Engine 4 with Direct3D 11 | Verified common knowledge | Riot tech posts and the shipping binary |
| Yaw is 0.07 degrees per mouse count at sensitivity 1 | Verified | Aimlabs converter bundle, KovaaK yaw list |
| Horizontal FOV is fixed at 103 degrees for 16:9 | Verified | Ryan's VALTRAIN spec section 3.1 |
| Valorant reads the mouse once per frame on the game thread, so the frame interval is the mouse sampling interval. The Raw Input Buffer setting only changes which Windows APIs read the queue | Verified on Ryan's PC (once per frame); Riot 3.07 notes (setting) | capture measurements, [patch 3.07](https://playvalorant.com/en-us/news/game-updates/valorant-patch-notes-3-07/) |
| Client and server update movement and physics at a fixed 128 Hz regardless of frame rate | Verified (Riot, 2020) | [Peeking into VALORANT's Netcode](https://www.riotgames.com/en/news/peeking-valorants-netcode): "clients and servers always update movement, physics, and other related systems with a fixed timestep: exactly 128 times per second" |
| At low FPS the client runs several movement ticks per frame and simulates slightly into the future to know the position at frame boundaries | Verified (Riot, 2020) | Same post |
| Rendering adds 0 to 2 frames of GPU and swap chain delay | Verified (Riot, 2020) | Same post |
| Valorant offers NVIDIA Reflex Off, On, On + Boost | Verified (in-game setting) | Valorant video settings |
| When exactly mouse look is applied inside a frame, and whether a render thread trails the game thread by one frame | Unverified | Not in Riot's posts; UE4 defaults suggest look is applied on the game thread before the camera update, and the render thread trails by one frame |

## The frame

Every frame runs this order. In the `lowest` pipeline one thread runs all 16 steps. In the default `valorant` pipeline the game thread runs steps 1 to 10 and hands the frame to a render thread that runs steps 11 to 16, trailing by the calibrated number of frames (see Pipeline modes). Each numbered step is a function in `av_latency` / `av_input` / `game` with the same name, so a trace of a frame reads like this list.

```
 1. latency.sleep(frameId)            Reflex: NvAPI_D3D_Sleep. Fallback: limiter wait.
 2. marker SIMULATION_START
 3. platform.pumpMessages()           PeekMessage loop, leaves WM_INPUT for the buffered drain
 4. input.drain(now)                  GetRawInputBuffer until empty (Raw Input Buffer on) or one
                                      GetRawInputData per WM_INPUT (off); sum mouse counts; key
                                      edges with QPC stamps
 5. marker INPUT_SAMPLE
 6. view.applyLook(counts)            yaw  -= dx * 0.07 * sens * zoomSens   (degrees)
                                      pitch -= dy * 0.07 * sens * zoomSens * invert, clamped to +-89.x
 7. sim.advance(now)                  fixed 128 Hz ticks up to now, plus one future tick for interpolation
                                      (or upstream's per-frame step under the upstream ruleset)
 8. weapons.fire(...)                 shots use the view from step 6 and this frame's sample time
 9. marker TRIGGER_FLASH              only on frames where a shot was fired (Reflex Analyzer flash)
10. marker SIMULATION_END
11. marker RENDERSUBMIT_START
12. render.frame(view, world)         camera position interpolated between the last and future tick,
                                      camera rotation exactly the view from step 6
13. marker RENDERSUBMIT_END
14. marker PRESENT_START
15. swapchain.present()               Present(0, DXGI_PRESENT_ALLOW_TEARING) when VSync is off
16. marker PRESENT_END
```

Rules that keep the feel exact:

- Mouse look never waits for a sim tick and is never smoothed or interpolated. The counts drained in step 4 are in the image presented in step 15.
- Mouse counts are integers summed in a 64-bit accumulator; the conversion to degrees happens once per frame in double precision, and the fractional remainder of yaw and pitch is kept, so no counts are lost at low sensitivity or high DPI.
- No OS acceleration: raw input only, `RIDEV_NOLEGACY` for the mouse while a round is active, the cursor clipped and hidden. Menus use normal cursor messages.
- 8000 Hz mice: draining with `GetRawInputBuffer` in batches keeps the cost per frame flat. The Raw Input Buffer setting mirrors Valorant's and is off by default. Either way `WM_INPUT` is only read inside the drain at step 4, never in the window pump.
- Keys are edges in packet order with a QPC stamp for each drained batch. Raw input records carry no event timestamp. Movement will use these sample stamps to assign edges to simulation ticks. [Microsoft RAWINPUT reference](https://learn.microsoft.com/en-us/windows/win32/api/winuser/ns-winuser-rawinput)
- A click fires on the frame it is drained, with that frame's view. The shot records the sim time of the sample, which the server uses for rewind in PvP.

## Reflex

`av_latency` wraps NVAPI so nothing else touches it.

- Init after the D3D11 device: `NvAPI_Initialize`, then `NvAPI_D3D_SetSleepMode(device, params)` with `bLowLatencyMode`, `bLowLatencyBoost` and `minimumIntervalUs` (the FPS cap: `1e6 / cap`, 0 for none). Re-send the params when the setting or the cap changes.
- Every frame: `NvAPI_D3D_Sleep(device)` at step 1, then `NvAPI_D3D_SetLatencyMarker` with a monotonically increasing `frameID` for each marker in the list above.
- Stats: `NvAPI_D3D_GetLatency` fills 64 frame reports; the dev overlay shows average PC latency (`simStartTime` to `gpuRenderEndTime`) and per-stage times. This is the number to compare against Valorant's own Reflex latency readout at the same FPS.
- Settings mirror Valorant: Off, On, On + Boost. The FPS cap uses Reflex's limiter when Reflex is on, because it paces the sim start rather than the present.
- Not NVIDIA or NVAPI unavailable: the setting is hidden and `latency.sleep` falls back to the limiter below. The frame order stays identical.


## Fallback limiter

When Reflex is off or missing and a cap is set: compute the target start time of the next frame, `CreateWaitableTimerExW` with `CREATE_WAITABLE_TIMER_HIGH_RESOLUTION` to sleep until about 0.5 ms before it, then spin on QPC. Sleep before input sampling (step 1), not after present, so the wait never adds input age.

## Presentation

- Swapchain: `DXGI_SWAP_EFFECT_FLIP_DISCARD`, 2 buffers, `DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING` when supported, `DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT` with `SetMaximumFrameLatency(1)`.
- Display modes: Fullscreen (borderless window covering the monitor, which Windows promotes to independent flip), Windowed, and the Valorant-style stretched 4:3 (render 4:3, present stretched). Exclusive fullscreen is optional and only worth adding if a PresentMon A/B shows a difference.
- Check with PresentMon: the presentation mode must read `Hardware: Independent Flip` in fullscreen. A `Composed Flip` result is a bug.
- Mixed refresh: Ryan runs a 480 Hz primary and a 240 Hz secondary. Run the PresentMon check with the game on the 480 Hz monitor while the secondary shows a moving window, and again with the game on the 240 Hz monitor, so a fallback to composition or a pacing stall caused by the other display is caught (raised by Gemini, unverified on this engine).
- VSync on: `Present(1, 0)` and Reflex still sleeps; G-Sync users get Reflex's own cap.

## Sensitivity and FOV

- Hip: `degreesPerCount = 0.07 * sens`.
- ADS and scopes: Valorant multiplies by the ADS or scoped sensitivity multiplier (default 1) and scales by the zoom so that the same multiplier keeps the same feel. The exact scaling (focal length versus FOV ratio) is a calibration item: upstream's VALORANT settings import already reads these multipliers, so port its math first, then verify against the live game with a measured 360.
- FOV: horizontal 103 degrees at 16:9 for the world; the viewmodel renders with its own projection (upstream's viewmodel FOV setting). For 4:3 stretched, the vertical FOV is kept and the horizontal is derived, matching Valorant.
- `cm/360 = 360 / (0.07 * sens * DPI) * 2.54`. Sens tools and the converter from other games use the yaw figure above.

## Pipeline modes and matching Valorant's delay

Ryan's choice (2026-12-02): AimVal copies Valorant's input delay exactly rather than beating it. Valorant's thread layout is not public, so the delay is matched by measurement, not by guessing.

- `valorant` (default): game thread plus render thread. The render thread works on frame N while the game thread samples input for frame N+lag. `lag` is a setting in `data/latency.json` (start at 1, UE4's default) and is the only knob calibration may turn besides Reflex itself. Reflex markers carry each frame's own `frameID` on whichever thread emits them.
- `lowest`: everything on one thread, lag 0. For A/B tests and dev builds.

Calibration (Ryan runs the Valorant half, since it needs the real game and his hands):

1. In Valorant's Range, with Reflex On, read the PC latency stat (Valorant's performance stats, or the NVIDIA overlay's PC Latency) at FPS caps 144, 240, 480 and uncapped. Note fullscreen mode, resolution and monitor. Hold still and record 30 seconds per cap.
2. In AimVal's range with the same settings, `--latency-report` records the same PC latency figure from `NvAPI_D3D_GetLatency` (`simStartTime` to `gpuRenderEndTime` averaged, plus the present stages).
3. Pick the `lag` whose averages sit closest to Valorant's at every cap. Pass when each cap is within 0.3 ms or 10%, whichever is larger. Record the table and date in `data/latency.json` and here.
4. Feel check: Ryan swaps between the games at his normal cap and reports any difference.

Until calibration runs, `valorant` uses lag 1 and the docs mark the match as unverified.

## M1 smoke measurements

2026-12-02, RTX 5070 driver 617.42, 240 Hz secondary monitor, no capture or activation.
Each run presented 600 frames at a 240 FPS cap with Reflex On and VSync Off. Frame time
is the interval between completed presents. PC latency averages the 64 valid frames from
`NvAPI_D3D_GetLatency` at shutdown.

| Pipeline | Lag | p50 (ms) | p99 (ms) | p99.9 (ms) | PC latency (ms) |
|---|---:|---:|---:|---:|---:|
| valorant | 1 | 4.166 | 4.470 | 8.233 | 4.410 |
| lowest | 0 | 4.167 | 4.539 | 5.758 | 0.231 |

Both runs passed the marker order check per frame and per thread, with zero marker and
sleep errors. The run used a fixed world point and the Debug overlay. Stretched 4:3,
VSync and window resize also passed on the secondary screen with Reflex On + Boost.
PresentMon independent flip, Valorant calibration and live capture remain unverified.

## Mouse input research and audit

Checked 2026-12-09 after Ryan reported that mouse input still does not feel 1:1 with Valorant. Sources marked read were opened in full for the quoted text. Sources marked snippet were only seen as search results and are not evidence by themselves.

### What the sources say

| Question | Answer | Status | Source |
|---|---|---|---|
| Does raw input have pointer acceleration | No. "WM_INPUT has no ballistics applied to its data." The Raw Input page says raw mouse events are "not subject to the effects of the mouse speed set in the Control Panel's Mouse Properties sheet." | Verified | [High-definition mouse movement](https://learn.microsoft.com/en-us/windows/win32/dxtecharts/taking-advantage-of-high-dpi-mouse-movement) (read), [About raw input](https://learn.microsoft.com/en-us/windows/win32/inputdev/about-raw-input) (read) |
| WM_INPUT or GetRawInputBuffer | "Standard method reads one RAWINPUT structure at a time and is adequate for most devices." "Buffered method reads an array of RAWINPUT structures at a time and is useful for high-frequency devices such as mice at 1000Hz, where multiple events may accumulate between message loop iterations." | Verified | [About raw input](https://learn.microsoft.com/en-us/windows/win32/inputdev/about-raw-input) (read) |
| Does GetRawInputBuffer see the current WM_INPUT | No. "GetMessage removes the current WM_INPUT from the raw input queue before returning. As a result, GetRawInputBuffer will not see the current event." Draining removes the matching WM_INPUT messages and clears QS_RAWINPUT once the queue is empty. | Verified | [About raw input](https://learn.microsoft.com/en-us/windows/win32/inputdev/about-raw-input) (read), [GetRawInputBuffer](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-getrawinputbuffer) (read) |
| Does Valorant have a raw input switch | Yes. Patch 3.07 (2021-10-05): "New setting, in Beta, 'Raw Input Buffer' improves performance of input device processing." "Enabling 'Raw Input Buffer' will adjust which APIs are used for processing Raw Input." It "should result in minor performance improvement and identical input latency when used with standard input devices and gaming mice" and a "major performance improvement when used with 8000hz polling rate mice", which "are supported with this feature enabled." | Verified | [VALORANT patch notes 3.07](https://playvalorant.com/en-us/news/game-updates/valorant-patch-notes-3-07/) (read) |
| Is it on or off by default | Not published. The notes say "enabling", which reads as off by default, and every guide found tells players to turn it on. No primary source states it. | Provisional (inferred) | Same notes; [Inven Global guide](https://www.invenglobal.com/articles/19196/what-does-raw-input-buffer-mean-in-valorant) (read, default not stated) |
| Does the setting change counts or latency for a 1000 Hz mouse | Riot says identical input latency for standard mice. Both read paths empty the whole queue once per frame, so the summed counts are the same. | Verified from Riot's claim and from the code path | Same notes |
| Tick rate versus camera | "Regardless of render framerate, clients and servers always update movement, physics, and other related systems with a fixed timestep: exactly 128 times per second." At high frame rates the client "might blend a single simulation update across multiple frames" and it will "simulate slightly into the future" so it knows where the client is at frame boundaries. The post says nothing about how camera or mouse look is applied. | Verified for the sim, unverified for look | [Peeking into VALORANT's Netcode](https://www.riotgames.com/en/news/peeking-valorants-netcode) (read) |
| Frames of delay after input | "This can vary from 0-2 frames depending on a lot of factors, but a 0.5 frame delay is a reasonable estimate" for GPU and swap chain delay. | Verified | Same post |
| Yaw per count | 0.07 degrees per count at sensitivity 1, linear in sensitivity, so Valorant sens = other sens * (other yaw / 0.07) and CS2 (0.022) needs sens / 3.18. Converter sites also claim 3 decimals of sensitivity are enough. | Third party only | [Converter page](https://www.recharge.com/blog/en-gb/valorant-sensitivity-converter-cs2-apex-ow2-fortnite) (snippet), Aimlabs and KovaaK's lists cited above |
| Mouse smoothing | UE4 has optional mouse smoothing in `UPlayerInput::SmoothMouse`; a forum post says it is off by default in `DefaultInput.ini`. Valorant has no smoothing setting and no source says it smooths. | Unverified for Valorant | [SmoothMouse](https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/Engine/UPlayerInput/SmoothMouse) (page text did not load in the fetcher) |
| When UE4 reads input | The Windows message pump runs in `FEngineLoop::Tick`, before the world tick, so mouse input is read once per frame. This is a community guide, not Epic documentation. | Provisional | [UE4 input flow](https://github.com/ikrima/gamedevguide/blob/master/docs/ue4guide/gameplay-programming/master-engine-flow/input-processing-architecture-diagram-flow.md) (read) |
| 8 kHz mice and engines | Godot found per-message WM_INPUT handling too costly at high polling rates and buffers raw reads. A vendor blog claims the raw input buffer can overflow at 8 kHz; no Microsoft source gives a queue limit. | Unverified | [Godot article](https://godotengine.org/article/fixing-high-polling-rate-mice-on-windows/) (snippet) |
| Rounding of fractional counts | No source found. A mouse-sensitivity.com thread on the question refused automated access. AimVal sums integer counts and keeps the fractional yaw, so it cannot lose counts. | No source | (blocked) |
| Pitch limit | UE4's default view pitch range is -89.9 to 89.9, the same as `data/latency.json` and `data/rulesets/upstream.json`. | Provisional (recalled from engine defaults, not opened this session) | (none) |

### openVaim input

openVaim runs in a browser and never sees raw counts. It requests pointer lock with `unadjustedMovement: true` (`app/site/local/threaded-game-bridge.mjs:56`), listens to `pointerrawupdate` (`:111`) and writes each event's `movementX` and `movementY` into a shared ring. The game worker sums that ring once per frame in `drainMouse` (`app/site/local/worker-game-entry.mjs:116`) and the look scale comes from the movement ruleset (`degreesPerCount: 0.07`, `data/rulesets/upstream.json:71`). Its optional Smooth aim (`mouse-retime-v1`) spreads reports over time and is off by default. AimVal reads raw counts natively, so the only openVaim input behavior it keeps is Smooth aim, which Valorant does not have.

### Pipeline audit

Same as Valorant, checked in code:

| Step | Where | Result |
|---|---|---|
| Raw input registration | `engine/input/src/module.cpp:18` | Mouse with `RIDEV_NOLEGACY` while a round is active, so no cursor acceleration and no legacy mouse messages. Removed in menus. |
| Message pump | `engine/platform/src/module.cpp:55-68` | Pumps everything except `WM_INPUT`, which stays queued for the drain. |
| When counts are read | `apps/client/frame_loop.cpp:2081-2093` | After the Reflex sleep and the swap chain wait, once per frame, before sim and render. Matches UE4's pump before the world tick. |
| Accumulation | `engine/input/src/module.cpp:consume` | 64-bit integer sums, absolute pointer reports ignored. |
| Counts to degrees | `engine/input/src/module.cpp:295` | `yaw -= dx * 0.07 * sens * zoom`, double precision with a compensated sum, fractions kept, pitch clamped to 89.9 with no wind-up. |
| Camera | `apps/client/drill_session.cpp:1042`, `apps/client/online_session.cpp:1363` | Camera rotation is the frame's own view plus recoil, never a tick value. No mouse smoothing or interpolation. |
| Double counting | `apps/client/frame_loop.cpp:2313-2318` | One look application per frame. The death camera uses its own view. |
| Focus and capture | `engine/input/src/module.cpp:set_capture` | Counts are discarded without focus. The cursor is hidden and clipped to the client area. |

Differences from Valorant found and fixed:

| Difference | Was | Now |
|---|---|---|
| No Raw Input Buffer switch. AimVal always used `GetRawInputBuffer`. | `engine/input/src/module.cpp:140` | Setting under Controls, off by default (inferred Valorant default). Off reads one `WM_INPUT` per report with `GetRawInputData` (`:162`), on uses `GetRawInputBuffer` (`:140`). Both run only in the drain. |
| Online ADS and scope sensitivity switched on the next 128 Hz tick, so up to 7.8 ms of movement after the aim key used the old scale. The drill session already switched on the key frame. | `apps/client/online_session.cpp:966` | Both sessions use `look_sensitivity` in `engine/sim/src/weapons.cpp`. |
| The cursor clip was applied once and never checked, so a program that lifted it let the cursor leave the window. | `engine/input/src/module.cpp:50` | The clip is compared with Windows' current one each frame and put back when it differs. |

Differences that remain, with the reason:

| Difference | Where | Reason |
|---|---|---|
| Smooth aim exists. It must stay off for parity. | `engine/input/src/module.cpp:183` | openVaim 1.5.0 feature the product keeps, default off. |
| The first frame after a round starts, and frames with a menu open, drop their counts. | `apps/client/frame_loop.cpp:2312` | Counts from loading and menus must not turn the view. |
| Online input sends yaw as 16-bit angle units, 0.0055 degrees per step, to the server. | `apps/client/online_session.cpp:986` | Wire format. The camera uses the unrounded view. It affects the server's aim by under 0.003 degrees. |
| Yaw is not wrapped. The camera converts it to a float. | `apps/client/drill_session.cpp:1042` | At 100 turns (628 rad) the worst float rounding error is 0.0017 degrees, about 8 percent of a count at sens 0.3, and at 10 turns it is 0.0001 degrees. Not worth a wrap that other code does not expect. |
| A `GetRawInputBuffer` error throws. | `engine/input/src/module.cpp:143` | Not seen in practice; unchanged. |
| The `valorant` pipeline trails the game thread by `lag` frames. | `data/latency.json` | Calibration against the real game is still open (Pipeline modes). |

### Measurement

Input-to-camera and input-to-photon latency were not measured for this change. The repo's `--latency-report` reads Reflex PC latency from `NvAPI_D3D_GetLatency`, which needs real mouse input and a Valorant baseline to mean anything. The change does not move the frame order, so it should leave that number alone, but that is not a measurement.

### Setting default

Open the Valorant settings, General, Mouse, and read the Raw Input Buffer switch on a fresh profile. If Valorant ships it on, change `raw_input_buffer` in `game/services/player_settings.hpp` and `engine/input/include/av/input/raw_input.hpp` to true.

## Acceptance

- Unit: 10 000 random mouse batches at sens 0.15 and 1600 DPI give the same total yaw as the analytic sum within 1e-9 degrees.
- Unit: counts to degrees match hand-worked Valorant values, and a 20 second 8 kHz stream played with random frame times and batch sizes loses and repeats no counts in both read modes (`apps/tests/input_tests.cpp`).
- Smoke on the secondary monitor without mouse capture: the frame log shows the 16 steps in order every frame and no `WM_INPUT` processed outside step 4.
- With Reflex on, `NvAPI_D3D_GetLatency` reports nonzero frames and the marker order check passes.
- PresentMon in fullscreen: 100% `Hardware: Independent Flip`.
- Latency calibration table filled in (Pipeline modes above).
- Feel: Ryan plays the range with his Valorant sens, DPI and FPS cap and reports no difference. This is the real gate and only Ryan can pass it.
