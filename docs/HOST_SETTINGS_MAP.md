# Host settings map (round-only mode)

The Electron game sends its whole `localStorage` (key -> string) as `storage` in every `load`
message, plus `rank` (`iron`..`radiant` or 0..8). This is the same snapshot the web game's
Worker mode copies, so no settings are read in a second way. `apps/client/host_settings.cpp`
applies the keys below over the settings aimval.exe started with; nothing is saved.
The `ready` message lists `settingsApplied` and `settingsInvalid` keys.

## Mapped

| Web key | Field | Native setting |
|---|---|---|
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
| | `enemyHighlightColor` | `enemy_highlight`: purple -> Purple, yellow -> Yellow, every other colour -> Red |
| `al-audio-settings-v1` | `volume`, `enabled` | `volume` (0 when disabled) |
| `aim-agent` | string | UI prefs `agent` |
| `es-vandal/phantom/sheriff/guardian/operator/ghost/melee-skin` | skin id | UI prefs skin per weapon |
| `al-keybinds-v1` | action -> [code, code] | `binds`: same action names; browser codes -> Windows keys (`KeyW` -> 87, `Mouse0` -> 1, `Mouse1` -> 4, `WheelUp` -> 255) |
| | agent actions | picked agent only: Jett `cloudburst/updraft/tailwind/bladestorm`, Neon `highGear`, Chamber `headhunter/tourdeforce`, Reyna `reynaDevour/reynaDismiss`, Iso `isoDoubleTap`, Raze `razeBlastPack/razeShowstopper` -> `ability1/2/3/ultimate` |
| `al-aim-aids-v1` | `off/easy/hard/all` | `easy_angle_aids`, `angle_aids` |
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
| `al-crosshair-v1` | VALORANT crosshair code string (`0;P;c;5;...`). Native uses the decoded object (same field names). Next: decode in the bridge (JS, mirror of the game's own decoder) and send `crosshair` as an object. |
| `al-display-settings-v1` `invertMouseY`, `defaultToWalk`, `flashLook`, `bulletHoles*`, `hitBursts`, `targetPulse`, `startCountdown`, `viewModelFov`, `enemyHighlightWidth/Strength`, minimap fields | No native setting yet. |
| `al-display-settings-v1` `renderScale`, `resolution`, `frameMode`, `maxFps`, `lowLatency`, `shadows` | Native has its own video pipeline and frame pacing; web values do not translate 1:1. |
| `al-audio-settings-v1` hit/kill sound kits | Web-only sound kits. |
| `al-keybinds-v1` `glide`, `wallSpray`, `restart` | No native action. |
| `aim-ui-lang` | The native round shows no menus. |
| `al-preaim-assist-v1`, `al-workshop-tunables-v1`, `es-advanced-tracers-v1`, `aim-sky-background-v1` | Not checked yet. |
