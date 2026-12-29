# Host settings map (round-only mode)

The Electron game sends its whole `localStorage` (key -> string) as `storage` in every `load`
message, plus `rank` (`iron`..`radiant` or 0..8). This is the same snapshot the web game's
Worker mode copies, so no settings are read in a second way. `apps/client/host_settings.cpp`
applies the keys below over the settings aimval.exe started with; nothing is saved.
The `ready` message lists `settingsApplied` and `settingsInvalid` keys.

## Mapped

| Web key | Field | Native setting |
|---|---|---|
| `al-crosshair-v1` | VALORANT code (`0;P;...`) | `crosshair` (decoded in `host_settings_crosshair.cpp`: primary, ADS, sniper center dot, outlines, inner/outer lines, vertical separate, movement/firing error scales, fade, shotgun rule, palette & custom `#rrggbb`) |
| `al-sensitivity-v1` | number | `sensitivity` (VALORANT sens, both sides) |
| `es-mouse-dpi` | number | `dpi` (display only; turning uses sens) |
| `al-display-settings-v1` | `adsSensitivity` | `ads` |
| | `scopedSensitivity` | `scope` |
| | `crouchToggle` | `crouch_toggle` |
| | `adsMode` (`toggle`/`hold`) | `ads_toggle` |
| | `viewModelHand` | `left_handed` |
| | `viewModel`, `viewModelFov` | `viewmodel_visible`, `viewmodel_fov` (applied in `DrillSession::apply_input`) |
| | `invertMouseY`, `defaultToWalk` | `invert_mouse_y`, `default_to_walk` (applied in `DrillSession::apply_input`) |
| | `bulletHoles`, `bulletHoleTint`, `bulletHoleScale`, `bulletHoleSeconds` | `bullet_holes` (`off`/`game`/`tinted`), `bullet_hole_tint`, `bullet_hole_scale`, `bullet_hole_seconds` (`DrillShotEffects` + `DrillDraw`) |
| | `hitBursts` | `hit_bursts` (`DrillShotEffects::confirm_hit`) |
| | `targetPulse`, `ballColor`, `flashLook`, `flashSoftLuma` | `target_pulse`, `ball_color`, `flash_look`, `flash_soft_luma` (parsed into `PlayerSettings`; `DrillDraw` accepts them; `frame_loop.cpp` forwarding requested) |
| | `killBanners` | `killBanner` |
| | `headshotEffect` (`flash`/`blood`) | `headshot_effect` |
| | `tracers` | `tracers.enabled` |
| | `enemyHighlightColor`, `enemyHighlightEnabled`, `enemyHighlightWidth`, `enemyHighlightStrength`, `enemyHighlightFarWiden` | `enemy_highlight` + `enemy_highlight_hex` + `enemy_highlight_enabled`/`width`/`strength`/`far_widen` (`AgentRenderer` + `agent_shader.inc` support; `frame_loop.cpp` forwarding requested) |
| | `minimapSize`, `minimapZoom`, `minimapRotates`, `minimapCentered`, `minimapVisionCones`, `minimapRegionNames` | `minimap_size`, `minimap_zoom`, `minimap_rotates`, `minimap_centered`, `minimap_vision_cones`, `minimap_region_names` (`IngameHud::draw_web` draws vision cones; `frame_loop.cpp` forwarding requested) |
| | `botPositions` (`off`/`easy`/`hard`/`all`) | `easy_angle_aids`, `angle_aids` (fallback preset when `al-aim-aids-v1` is absent) |
| `es-advanced-tracers-v1` | `mode`, `player`, `enemy`, `skins` | `tracers` (`custom`, shooter colour/brightness/width/length/lifetime/frequency/random/chance, per-skin overrides) |
| `al-audio-settings-v1` | `volume`, `enabled`, `hitSound`, `killSound` | `volume` (0 when disabled), `hit_sound`, `kill_sound` (`DrillAudio::set_feedback_sounds`; `frame_loop.cpp` forwarding requested) |
| `aim-agent` | string | UI prefs `agent` |
| `es-vandal/phantom/sheriff/guardian/operator/ghost/melee-skin` | skin id | UI prefs skin per weapon |
| `al-keybinds-v1` | action -> [code, code] | `binds`: same action names (including `glide`, `wallSpray`, `restart`); browser codes -> Windows keys (`KeyW` -> 87, `Mouse0` -> 1, `Mouse1` -> 4, `WheelUp` -> 255) |
| | agent actions | picked agent only: Jett `cloudburst/updraft/tailwind/bladestorm`, Neon `highGear`, Chamber `headhunter/tourdeforce`, Reyna `reynaDevour/reynaDismiss`, Iso `isoDoubleTap`, Raze `razeBlastPack/razeShowstopper` -> `ability1/2/3/ultimate` |
| `al-aim-aids-v1` | `{easy, other}` object or `off/easy/hard/all` | `easy_angle_aids`, `angle_aids` (`headLines`, `killOrder`, `aimLine`, `nextBotXray`, `minimapBots`) |
| `aim-smooth-aim-v1` | `on` | `smooth_aim` |
| `aim-map-culling-v1` | `off` | `map_culling` |
| `aim-bot-ragdoll-v1` | `off` | `bot_ragdoll` |
| `aim-map-textures-v1` | `flat` | `flat_map_textures` |
| `aim-map-lamps-v1` | `few` | `few_map_lamps` |
| `aim-scope-zoom2-v1` | `key` | `scope_zoom_key_only` |
| `aim-anti-aliasing-v1` | `off/smaa/msaa` | `anti_aliasing` 0 / 1 (FXAA) / 3 (MSAA 4x) |
| `aim-sky-background-v1` | `original` / `autumn` | `skybox` (`original` -> false, else true) |
| `aim-native-video-v1` | `aa`, `af`, `display`, `ssao`, `mapVfx`, `valorantLighting`, `glow` | `anti_aliasing`, `anisotropic_filtering`, `display_mode`, `ssao`, `map_vfx`, `valorant_lighting`, `weapon_glow` (0 off .. 3 high, viewmodel bloom, see SKINS_VFX.md "Weapon glow") |
| `load.rank` | id or index | `rank` (enemy rank for the round) |

## Not mapped yet

| Web key / field | Why |
|---|---|
| `al-display-settings-v1` `startCountdown` | No native countdown setting. |
| `al-display-settings-v1` `resolution`, `aspectMethod`, `screenScaling`, `frameMode`, `maxFps`, `lowLatency` (`renderScale` and `shadows` map to `render_scale` and `sun_shadows` since graphics-preset-v1) | Native has its own video pipeline and frame pacing; web values do not translate 1:1. |
| `al-audio-settings-v1` `fireKit`, `hitKit`, `killKit` | Procedural WebAudio filter/oscillator synths (`Dc2Dm9E6.js`), not WAV files on disk; `av::audio::Bank` cannot load them without a synth port. |
| `al-keybinds-v1` `wallSpray`, `restart` | Parsed into `binds` and `default-binds.json`, but native has no wall-spray decal or in-round `restart` trigger yet (`frame_loop.cpp` request logged). |
| `al-preaim-assist-v1` | Legacy web key superseded by `al-aim-aids-v1` (forced off in `preload.js` and `OkAdunfX.js`). |
| `al-workshop-tunables-v1` | Per-drill Studio/Workshop tunable overrides; not a `PlayerSettings` field. |
| `aim-ui-lang` | The native round shows no menus. |
