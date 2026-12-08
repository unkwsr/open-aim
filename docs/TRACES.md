# Upstream traces

## Recording

Use the upstream checkout pinned by [upstream.lock.json](../upstream.lock.json).
Set AIMVAL_UPSTREAM if the clone is outside the worktree.

    $env:AIMVAL_UPSTREAM = '<repo>/.upstream/open-aim'
    node tools/trace/record.mjs --check-patches
    node tools/trace/record.mjs --scenario ascent-strafe --out build/tmp/strafe-a.jsonl
    node tools/trace/record.mjs --scenario ascent-strafe --out build/tmp/strafe-b.jsonl
    Get-FileHash build/tmp/strafe-a.jsonl,build/tmp/strafe-b.jsonl
    node tools/trace/verify-movement.mjs

The recorder provisions Electron with npm.cmd ci inside build/upstream-app. Electron 44
can install its binary separately from the npm package, so the recorder invokes the
package's installer when the executable is missing. The scratch app links the upstream
asset trees for reads. The original worker launcher applies its normal bundle transforms
after the trace patch. Each trace starts on port 8123 with a fresh profile under
build/tmp/trace. The window opens inactive on the secondary display with renderer audio
muted. The script supplies input to the worker's virtual document and canvas. Output
defaults to build/tmp/trace/NAME.jsonl. Use --out under build/tmp or traces to save a
separate run. Successful runs remove the disposable profile.

## Format and coordinates

Each UTF-8 JSONL row describes one post-step snapshot. Frame starts at 0 and tick starts
at 1. One recorded frame advances exactly one upstream simulation tick of 0.0078125 s
(128 Hz). The simulation advances at this fixed interval even when display callbacks or
GPU fence retries arrive irregularly. The round seed is 8675309. Scenario definitions,
including initial spawn and timing, are in [scenarios.mjs](../tools/trace/scenarios.mjs).

- input.mouse is the raw scripted count pair [dx, dy] for that tick. Positive dx is right
  and positive dy is down. input.keys uses DOM KeyboardEvent.code, and input.buttons uses
  DOM button numbers (0 primary, 1 middle, 2 secondary). Keys and buttons are held sets.
  input.resolved is the game's input after binding resolution and edge detection.
- The right-handed Studio coordinate system uses meters and +Y up. At yaw 0, forward
  is -Z and right is +X. Positive yaw rotates forward toward -X, and positive pitch
  points up. Angles are radians except fields explicitly named in degrees.
- player.position is at the feet. player.velocity.x and player.velocity.y are the
  horizontal X and Z components in m/s. player.verticalVelocity is the Y component.
- camera is the upstream tick eye pose. Its position uses the standing-to-crouched eye
  height curve. Angles include camera recoil. Display interpolation, step smoothing
  and device presentation timing are outside this snapshot.
- bots is the upstream actor snapshot array. A new bornTick for an existing actor ID
  indicates a new life. spawns contains the engine's explicit spawn events. Bots
  restored in place can have a new bornTick without a new spawn event.
- shots contains player shot events with origin, unit direction, spreadDeg, hitActorId,
  hitPart and hitPoint, plus per-hit damage, zone and prior health. Miss fields use
  null where upstream does. enemyShots contains the engine's separate bot fire events.
  These use the bot shooter model's hit flag, zone and damage.
- Nonfinite upstream state values are encoded as "+Infinity", "-Infinity" and "NaN".
  Consumers can ignore these optional timers when comparing movement.

## Movement fixtures

The Ascent A Main attack easy drill supplies the base scene. Its player spawn is
(-31, 4.00000033841821, -44.7) at yaw π/2. Bots and spawners are removed.
The Vandal is held at sensitivity 0.4, with ADS off.

| Name | Frames | Behavior checked |
| --- | ---: | --- |
| ascent-walk | 454 | Forward route, diagonal, 1,000-count turn, then forward again |
| ascent-strafe | 378 | Both strafe directions with a 12-tick counter-strafe before release |
| ascent-jump | 220 | Running jump, 86 airborne ticks, about 1.15 m of rise, then landing |
| ascent-crouch | 284 | Full crouch, crouched motion and stand while moving |
| ascent-shift | 329 | Shift-walk, run, then shift-walk while already moving |
| ascent-wall | 294 | Start at (-40, 4.00000033841821, -45.5). Strafe into map geometry, then move along the wall with Z pinned near -49.0368 |
| ascent-step | 349 | Use Ascent A retake easy spawn (-95.4, 4.513180953581964, -35.8), yaw -π/6. The uphill route stays grounded and rises 3.71 m after the initial snap |

## Movement source map at f74986c

The ranges below are one-based lines in the unpatched files under
app/site/next/js at f74986c5b731826985c9a325efd165d404b0d5b8. To reproduce
them, use Prettier 3.3.3 with parser babel. Use an explicit ignore file since
AimVal's .gitignore excludes the upstream clone.

    $env:npm_config_cache = "$PWD/build/tmp/trace/npm-cache"
    foreach ($name in 'BiMsX6Xn','CnrSARj_','OkAdunfX') {
      npx.cmd --yes prettier@3.3.3 --ignore-path "$env:AIMVAL_UPSTREAM/.editorconfig" --parser babel "$env:AIMVAL_UPSTREAM/app/site/next/js/$name.js" > "build/tmp/trace/$name.js"
    }

Use PowerShell 7 for the redirection. The live recorder serves the versioned
/_assets/r20261021-1/next/js URLs, which resolve the worker's neighboring modules.

| File and lines | Entry points |
| --- | --- |
| OkAdunfX.js 12761-12887, 12893-12952, 13061-13218 | To creates the game with movement mode nl = "game". Shared round setup uses Vr and Gr. Ru saves/restores the prep tick. Wu drains input, calls de.step and reads the snapshot. |
| CnrSARj_.js 1830-1900, 3101-3271, 3700-3710 | Q selects game movement. The round step routes through ropes, abilities or SE (the core movement step). $P computes camera angles from view angles and recoil. |
| BiMsX6Xn.js 2936-2978, 3218-3532 | wc/ii/a5 timing, profile ac, weapon movement speeds and the legacy profile builder Ox. |
| BiMsX6Xn.js 5875-5970, 6236-6340 | nn game movement constants, qa cap, CM ground, yM air, _M takeoff, xM and MM landing slow, df tag slow. |
| BiMsX6Xn.js 6527-6820 | v5/b5 player initialization and reset. C5 builds the eye pose. DM applies mouse counts. _5 handles crouch and dispatches to LM for game movement. im calls the capsule solver and projects away inward wall velocity. |
| BiMsX6Xn.js 3541-3790, 4104-4481 | ff builds the BVH, Al raycasts, sd finds closest point, Jx/Qg find segment-to-triangle distance, Af tests capsule overlap, Gg/ad collect capsule contacts. |
| BiMsX6Xn.js 4482-4691 | da depenetrates, od snaps down, sM probes ahead, aM tries normal displacement, a step-up and snap-down, then ground support. |
| BiMsX6Xn.js 42730-43049 | cU loads GLB, collision/rope/surface sidecars, builds the pawn and projectile collision sets, caches the result. |
| OkAdunfX.js 4674-4927, 13518-13522, 13926-13949 | Rh consumes fixed ticks through a5 and schedules Gu/Wu before rendering. _h is the page's unlimited scheduler. The worker overrides the scheduler using worker-test-main.cjs. |
| app/site/local/worker-game-scheduler.mjs 1-72 | Worker display rAF, MessageChannel and watchdog paths. Callback timestamp drives normal Rh accumulation. |
| OkAdunfX.js 5260-5690 | jh binds raw mouse, keyboard and buttons, normalizes held actions and drains edge-triggered jump/fire. |

### Game movement constants

- Mouse yaw scale e_ = 0.07 degrees per count per unit of sensitivity (line 1482).
  DM subtracts the scaled counts from yaw and pitch, clamping pitch to +/-89.9
  degrees. jh can discard the first post-lock mouse event above 200 total counts
  and can stretch a short fire tap to 7 ticks.
- Player eye 1.75 m standing, 1.35 m crouched. Crouch amount approaches 0 or 1
  at dt / max(0.01, 0.275) per tick. The current input selects the speed mode.
  The capsule radius is 0.42 m, standing center offset is 0.98 m, and half
  length of the internal segment is 0.56 m. Collision size stays fixed in crouch.
- nn.base uses accel 36.75, friction 4.75, minimum friction 9, braking 30 and
  unarmed max speed 6.75 m/s. Excess speed decays at 13 m/s². Weapon movement
  multiplies the base by weapon run speed / 6.75. ADS multiplies by the
  held weapon's ads.movementRatio. Landing and tag curves apply on the ground.
- State multipliers in order (accel, friction, friction minimum, braking, maximum
  speed) are walk (0.55, 0.9, 1.45, 0.55, 0.6), run (1, 1, 1, 1, 1),
  air (4, 0, 0, 0, 1.1), crouch (0.5, 1.55, 1.55, 1, 0.35),
  and rope state 4 (1.75, 2, 2, 2, 0.5). Slots 5 and 6 use all ones.
  CM interpolates walk/run acceleration toward the crouch factor while uncrouching,
  adds braking only with no wish direction, and applies friction before acceleration.
  qa uses the lower of the cap and accel/friction terminal velocity.
- Jump derives launch 2 * 1.15 / (0.675 / 2) and gravity
  2 * 1.15 / (0.675 / 2)². Full crouch applies a 0.975 launch ratio.
  Vertical displacement integrates average previous/current vertical velocity.
  Air acceleration projects onto desired horizontal motion and is capped at
  0.75 m/s along that direction. Air control is 0.45, doubled under
  0.25 m/s (capped at 1). A turn of at least 150 degrees halves acceleration.
  Diagonal inputs (both axes above 0.15) can remove the parallel component
  above 0.75 m/s at angles between 45 and 90 degrees. Ground and air velocity
  normalization use a 1e-12 squared-speed epsilon. Diagonal perpendicular
  normalization uses 1e-8 squared length.
- Landing slow needs more than 0.05 m of fall. Intensity is a linear 0 to 1
  curve over 0 to 1 m, scaled by clamped fall/rise. Duration is 0.5 s. The
  normalized multiplier curve keys are (0, 1), (0.03, 1), (0.1, 0.5),
  (0.5, 0.5), (1, 1). Keys are cubic except the key at 0.1, which is
  linear. Nonzero tangents are leave -1.6143227 at 0.03 and arrive 2.1377 at 1.
- Tag modules heavy, shotgunFar and wallPen have durations 0.75, 0.5, 0.35 s,
  respectively, and air drag 0.85, 0.85, 0.15. Far shotgun distance is 10 m.
  Each curve is cubic from its opening multiplier (0.275, 0.7, 0.75) to 1.
  The first key's leave tangent is 0, 0.05695083, 0. The last key's arrive
  tangent is 1.439593, 0.772504, 0.63453996. The first key's arrive tangents
  are 0, 0.056950837, 0. The last key's leave tangents are 1.439592,
  0.77250844, 0.63453925.
- Jett glide is outside these tapes. Its tuning lives in
  app/site/local/jett-glide.mjs lines 10-27. Gravity ratio 0.06, run-speed ratio
  0.8, base speed 5.2 m/s, downward limit -2.1 m/s, acceleration limit 5.5 m/s²,
  response 30, floor distance 0.35 m, wall disable 0.1 s. The force runs inside the
  movement step after gravity and air acceleration is skipped while gliding. The pawn
  floor test starts 0.01 m above feet, extends 0.36 m, uses minimum normal Y 0.5 and
  returns `max(0, hit - 0.01)`; no hit is unlimited distance. Both ray values live in
  `abilities.jett.glide` in `data/rulesets/upstream.json`.

| Base run speed (m/s) | Weapons |
| ---: | --- |
| 6.75 | Melee |
| 6.5 | Bladestorm |
| 5.7375 | Classic, Spectre, Stinger, Frenzy, Ghost |
| 5.4 | Vandal, Phantom, Bulldog, Headhunter, Sheriff, Guardian, Marshal, Outlaw, Shorty |
| 5.13 | Tour De Force, Operator, Ares, Odin |
| 5.0625 | Bucky, Judge |

Legacy _5 profile uses accel 18, friction 3.3, minimum friction 11, braking 21.5,
excess-speed decay 13, and jump launch 7.5 with gravity 24.456521739130434.
Walk accel, braking and cap multipliers are all 0.55. Air accel/cap are
4/1.05, takeoff adds a 0.75 m/s acceleration allowance, and the 150-degree
counter-steer multiplier is 0.5. Crouch accel/friction/minimum-friction/cap
multipliers are 0.4/0.8/0.85/0.3. It shares eye, capsule and crouch transition
values with game movement. It uses 1e-9 denominator floors and 1e-6 minimum
speed for the air steering cosine.

### Collision and scheduler constants

- BVH leaf limit 4 triangles and stack limit 128. Capsule contact budget 32.
  Capsule solver does 4 deepest-contact iterations with 1e-4 m separation.
  A ground face must meet cos(44.765 degrees), be at the foot to within 1e-6 m
  and face up. A qualifying slope within 0.75 capsule radii depenetrates
  vertically. Contact and summed wall normal normalization use 1e-9 m cutoffs.
- The step limit and snap distance are 0.45 m, with 10 binary-search iterations.
  The forward floor probe samples at radius + 0.05 m with reach step + 0.02 m.
  It uses 1e-12 m minimum motion and a 1e-4 m minimum rise. A wall normal Y
  greater than 0.05 can also trigger the step attempt. The lifted position
  must clear the wall and the snapped result must be grounded and progress
  further along the requested displacement. The final support probe adds
  0.01 m to the radius. Upward motion clears grounded.
- Geometry tolerances in the helpers include 1e-12 determinant / parallel test
  (Al/Jx), 1e-7 minimum ray t, 1e-18 squared face normal cutoff, 1e-14
  segment/plane denominator (Qg), 1e-6 plane padding and 1e-24 squared normal
  cutoff (Hg). The solver combines authored block and map terrain collision
  sets at load time.
- a5 defaults to at most 8 ticks per callback, dropping whole excess ticks
  and retaining the fractional remainder. Rh uses seconds and computes alpha
  from the remainder. The normal page's unlimited scheduler defers 250 ms
  while hidden. Rh has a 1 ms retry minimum, 3 ms initial GPU retry window,
  1 ms cap guard, 8 ms timer error cutoff and 0.98 error decay per render.
- The worker starts its display estimate at 1000/60 ms. It accepts intervals
  from 2 to 50 ms, caps each estimate input at 1.25 times the previous
  estimate and smooths by 0.2. It resets the estimate after 3 recoveries.
  The watchdog is max(8 ms, 2 frame intervals + 1 ms), with at least 1 ms
  delay on retries. A late display callback within max(1 ms, 0.5 intervals)
  after recovery is deferred. Optional perf gap logging uses 16 ms or
  2.5 frame intervals, whichever is larger, and a 1000 ms log cooldown.

## Weapon and drill fixtures

Run `node tools/trace/verify-combat.mjs` against the committed weapon and drill traces.
The four shot scenarios use a flat test arena derived from the Ascent A Main easy
drill, with a stationary 500 HP target 8 m in front of the player. Each tape records
a headshot followed by a deliberate miss after a 1,200-count turn. The Operator
tape waits for ADS before the headshot and cycles the weapon before the miss.
The second shot has hip-fire spread after scope release.

| Name | Frames | Upstream result |
| --- | ---: | --- |
| shot-vandal | 96 | 160 damage, 0.25 degree first-shot spread |
| shot-phantom | 96 | 156 damage, 0.2 degree first-shot spread |
| shot-sheriff | 96 | 159.5 damage, 0.25 degree first-shot spread |
| shot-operator | 359 | 255 damage, zero scoped spread, 5 degree miss spread |
| drill-respawn | 193 | Fixed spawner in the test arena with 1 HP. The target dies on tick 33 and returns with the same ID at tick 144. |
| drill-shooter | 320 | Shooter from Ascent A Main easy in the test arena, recorded on 1.5.0 (faster reaction). 18 enemy shots with hits and misses. |
| drill-cross | 480 | Ascent dock hold vs flashes hard. Two dispatches and movement along the crossing routes. |
| drill-strafe | 300 | The strafing template and its spawner from Ascent B retake from CT hard. |
| drill-replay | 300 | The first replay template and its spawner from Creator Ascent mid hold snipers. |

The replay fixture logs missing Tour De Force model files in upstream. The replay
actor still spawns and moves through its recorded poses.

## Ability fixtures (M8)

`aimval_tests --ability-trace` replays every `traces/ability-*.jsonl` through
`DrillRound` with the scenario's own agent, scene and input stream. A row is compared after
each tick: position, velocity, grounded, yaw, pitch and crouch use the movement tolerances
(1e-3 m, 1e-3 m/s, 1e-4 rad, 1e-8); tick, agent, ability phase, charges, ready ticks, active
weapon, magazine, kill count, ordered events and hit records are exact. Missing or extra
events fail even when the final pose matches. `ctest --preset dev -R ability` runs it.

| Name | Ticks | Behavior checked |
| --- | ---: | --- |
| ability-jett-updraft | 220 | One Updraft press, charge event, 0.1 s delay, upward velocity and the 0.6 s recovery |
| ability-jett-glide | 260 | Updraft launch, glide force inside movement after gravity, 0.36 m pawn floor ray, no air acceleration while gliding |
| ability-jett-dash-wall | 240 | Prime, 7.5 s window, second press dash, forced movement at 25.515 m/s cruise, wall stop angle, 0.45 s state end |
| ability-jett-bladestorm | 340 | Equip lock, 21 tick cadence, unlimited five-knife refill after every throw, remaining-knife burst |
| ability-neon-sprint-slide | 260 | High Gear equip delay, forward sprint, alt-fire slide at 12 m/s and its end |
| ability-neon-fire-holster | 140 | Fire puts High Gear away, 0.2 s holster blocks fire, weapon returns |
| ability-chamber-swap | 360 | Headhunter equip, shot ammo, return, Tour de Force equip at ADS, return and Headhunter re-equip |
| ability-scene-disabled | 60 | `rules.abilities: false` keeps ordinary movement and emits no ability event |

These are self-check drift fixtures generated by `aimval_tests --ability-record`. The
upstream recorder at `tools/trace/record.mjs` captures movement, weapon and drill state but
does not yet capture ability state or ability inputs, so they are not upstream golden traces.
Regenerate them only after a reviewed behavior change, and review the diff as behavior. The
jett, neon and chamber parity rows stay provisional until a real upstream ability capture
replaces these fixtures.
