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
| | `killBanners` | `killBanner` |
| | `headshotEffect` (`flash`/`blood`) | `headshot_effect` |
| | `tracers` | `tracers.enabled` |
| | `enemyHighlightColor` | `enemy_highlight`: `#rrggbb` hue -> Yellow (`#ffec03`, `#ffe04d`, green swatches), Purple (`#ff00e7`, `#a974ff`, pink/cyan/blue swatches), Red (`#ff1b00`, `#ff4655`, orange, neutral/white) |
| | `botPositions` (`off`/`easy`/`hard`/`all`) | `easy_angle_aids`, `angle_aids` (fallback preset when `al-aim-aids-v1` is absent) |
| `es-advanced-tracers-v1` | `mode`, `player`, `enemy`, `skins` | `tracers` (`custom`, shooter colour/brightness/width/length/lifetime/frequency/random/chance, per-skin overrides) |
| `al-audio-settings-v1` | `volume`, `enabled` | `volume` (0 when disabled) |
| `aim-agent` | string | UI prefs `agent` |
| `es-vandal/phantom/sheriff/guardian/operator/ghost/melee-skin` | skin id | UI prefs skin per weapon |
| `al-keybinds-v1` | action -> [code, code] | `binds`: same action names; browser codes -> Windows keys (`KeyW` -> 87, `Mouse0` -> 1, `Mouse1` -> 4, `WheelUp` -> 255) |
| | agent actions | picked agent only: Jett `cloudburst/updraft/tailwind/bladestorm`, Neon `highGear`, Chamber `headhunter/tourdeforce`, Reyna `reynaDevour/reynaDismiss`, Iso `isoDoubleTap`, Raze `razeBlastPack/razeShowstopper` -> `ability1/2/3/ultimate` |
| `al-aim-aids-v1` | `{easy, other}` object or `off/easy/hard/all` | `easy_angle_aids`, `angle_aids` (`headLines`, `killOrder`, `aimLine`, `nextBotXray`) |
| `aim-smooth-aim-v1` | `on` | `smooth_aim` |
| `aim-map-culling-v1` | `off` | `map_culling` |
| `aim-bot-ragdoll-v1` | `off` | `bot_ragdoll` |
| `aim-map-textures-v1` | `flat` | `flat_map_textures` |
| `aim-map-lamps-v1` | `few` | `few_map_lamps` |
| `aim-scope-zoom2-v1` | `key` | `scope_zoom_key_only` |
| `aim-anti-aliasing-v1` | `off/smaa/msaa` | `anti_aliasing` 0 / 1 (FXAA) / 3 (MSAA 4x) |
| `load.rank` | id or index | `rank` (enemy rank for the round) |

## Not mapped yet

| Web key / field | Why |
|---|---|
| `al-display-settings-v1` `invertMouseY` | No native setting (`ViewAngles::apply_look` and `PlayerSettings` have no Y-axis inversion). |
| `al-display-settings-v1` `defaultToWalk` | No native setting (`DrillSession` sets `walk = pressed("walk")` with no walk-by-default toggle). |
| `al-display-settings-v1` `viewModel`, `viewModelFov` | No `PlayerSettings` field (`ViewmodelInput::fov_horizontal` is CLI `--viewmodel-fov` / per-zoom-level only; no hide-viewmodel toggle). |
| `al-display-settings-v1` `enemyHighlightEnabled`, `enemyHighlightWidth`, `enemyHighlightStrength`, `enemyHighlightFarWiden` | No `PlayerSettings` field (`AgentRenderer` draws fixed VALORANT colour-blind outlines 0..3 only). |
| `al-display-settings-v1` `bulletHoles`, `bulletHoleTint`, `bulletHoleScale`, `bulletHoleSeconds` | No native setting (`DrillDraw` draws fixed wall impact decals). |
| `al-display-settings-v1` `hitBursts` | No native setting (`DrillDraw` always draws hit bursts; `headshotEffect` switches flash vs blood). |
| `al-display-settings-v1` `targetPulse`, `ballColor` | No native setting (`DrillDraw` has no ball pulse toggle or custom ball colour in `PlayerSettings`). |
| `al-display-settings-v1` `flashLook`, `flashSoftLuma` | No native setting (`DrillDraw::draw_blind` draws a fixed blind whiteout overlay). |
| `al-display-settings-v1` `startCountdown`, minimap fields (`minimapSize`, `minimapZoom`, `minimapRotates`, `minimapCentered`, `minimapVisionCones`, `minimapRegionNames`) | No native setting yet (`al-aim-aids-v1` `minimapBots` also has no `AngleAidSettings` field). |
| `al-display-settings-v1` `renderScale`, `resolution`, `aspectMethod`, `screenScaling`, `frameMode`, `maxFps`, `lowLatency`, `shadows` | Native has its own video pipeline and frame pacing; web values do not translate 1:1. |
| `al-audio-settings-v1` `fireKit`, `hitSound`, `hitKit`, `killSound`, `killKit` | Web-only sound kits. |
| `al-keybinds-v1` `glide`, `wallSpray`, `restart` | No separate native bind action (`DrillSession` reads `jump` for Jett glide; no `wallSpray` or in-round `restart` action in `default-binds.json`). |
| `aim-sky-background-v1` | Web-only 360° Autumn Field panorama override (`StaticMap` only toggles the map's own sky texture via `skybox`). |
| `al-preaim-assist-v1` | Legacy web key superseded by `al-aim-aids-v1` (forced off in `preload.js` and `OkAdunfX.js`). |
| `al-workshop-tunables-v1` | Per-drill Studio/Workshop tunable overrides; not a `PlayerSettings` field. |
| `aim-ui-lang` | The native round shows no menus. |
