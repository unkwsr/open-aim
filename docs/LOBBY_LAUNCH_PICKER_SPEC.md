# Lobby opens on the map picker at launch

Ryan's report (8 Dec 2026): openVaim starts on the "Pick a map" screen (slanted map strips on the left, All maps highlighted, the All maps cover art filling the stage, "ALL MAPS" and the drill count bottom left). AimVal starts on the drill list with the last picked drill's flat map on the right.

## Cause

Upstream `app/match-lobby.js` at 91eb5be, `sync()` near line 960:

- `lobby-launch-maps-v1`: on the first lobby paint of each game run, it clears `S.map`, `S.type`, `S.only` (All maps) and sets `menu = "map"`, which opens the picker. sessionStorage `es-ml-launched` makes this once per process, so returning from a round keeps the map you were on and the picker stays closed.
- First ever run (no saved picks): `menu = "map"`.
- `creator-back-picker-v1`: the Creator's Lobby button opens the lobby on the picker (sessionStorage `es-ml-picker`).

AimVal has the picker (`lobby_menu_ == "map"` in `game/screens/screen_lobby.cpp`, art in `lobby_art.cpp`), but `lobby_menu_` starts empty and nothing opens it at launch. `PlayerScreens::lobby_load_state()` (screen_lobby.cpp around line 300) only opens it for the `lobby-picker` capture view.

## Change

1. In the one-time block of `lobby_load_state()`, when no capture view is set: clear `lobby_picks_.map`, `.type`, `.only`, set `lobby_menu_ = "map"`, clear `lobby_hovered_map_`, and save picks the way the map action does. This runs once per process, so coming back from a drill or Duel keeps the current map and does not reopen the picker. Keep `sel` and `at` as they are.
2. The Creator's back to lobby path opens the lobby with `lobby_menu_ = "map"` (match upstream creator-back-picker-v1). Find the Creator's back or lobby action and set a flag the lobby reads on its next show.
3. Do not change the AimVal top bar, the picker art, strip order or anything else on the screen. The top nav differs from upstream on purpose.
4. Capture views (`--menu-screen lobby`, `lobby-stats`, `playlists`, `playlist-edit`) keep their current state, so existing captures do not change. `--menu-screen lobby-picker` still opens the picker with Ascent hovered.

## Tests

Add a test (apps/tests, the lobby tests) for the launch rule if the state logic can be reached without RmlUi; otherwise move the launch decision into a small pure function in `engine/sim` lobby code (inputs: first load, capture view; output: open picker, clear filters) and test that.

## Verification

Build the Dev preset, run the lobby tests with AIMVAL_PACK_ROOT and AIMVAL_UPSTREAM set. Then launch the real client to the lobby normally on the secondary monitor (no `--menu-screen`), capture it, and confirm it shows the picker with All maps highlighted and the All maps cover, like upstream. Start a drill, leave it, and confirm the lobby comes back on that map's drill list without the picker. Never use the real mouse, keyboard or focus.
