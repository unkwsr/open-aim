# Duel scene start: no lock after scene 1, ADS reticle at scene start

Ryan's report (8 Dec 2026): at the start of a scene there is a locked movement state of about 2 s, and pressing ADS in it glitches and shows no reticle for about a second (maybe only the first ADS in a scene). He wants the lock only in the first scene at 0-0 (the one with the announcer line), and every later scene playable at once.

## What the code does now

- `engine/net/src/duels.cpp` `begin_round()` around line 593: `state_.deadline = now_ + (state_.round == 1 || anyLoadout_ ? freeze : {})`. So later scenes have no freeze, except in Any weapon rooms (`anyLoadout_`), where every scene freezes because the buy menu only opens during freeze (`DuelControl::buyWeapon` is accepted only when `phase == freeze`, line 466).
- Between scenes the server holds `death` then `result` for `sceneTransition = 256` ticks (2 s at 128 Hz, line 36) before the next `begin_round`.
- During `freeze` the server and the client only turn the view (`duels.cpp` around 175, `online_session.cpp` around 673). `prepare_weapon` runs `loadout.select` and `loadout.aim` each tick, and `select` plays an equip foley when the slot changes.
- Client prediction (`engine/net/src/client.cpp` 147 to 151 and 368 to 371) covers freeze, fight, death and result, but not `loading` or `waiting`.
- The reticle is drawn only when `pose.sight_open` (`engine/render/viewmodel/viewmodel.cpp` 2389), driven by `sight_open.update(ads, seconds)` at 2112. Sights load with the weapon (`load_sight` at 1505), not on first ADS.

## Likely causes, to confirm before fixing

1. Ryan played an Any weapon room, so every scene froze. Check the room mode in his session (lobby room record or server log) and reproduce with a Solo Duel in an Any room and in a fixed weapon room.
2. The scene start re-equips or rebuilds the weapon (new `prepare_weapon` slot, a skin or loadout rebase via `rebaseWeapon_`, or the viewmodel reloading its pack), which restarts the equip animation. ADS is refused while equipping, and `sight_open` resets, so the reticle appears late. Log `pose.ads`, `sight_open.open`, the equip state and any viewmodel reload around each `begin_round`.
3. The `ads` value the viewmodel gets at scene start comes from the server weapon state (`weapon.ads`, interpolated in `client.cpp` 288) rather than the predicted local loadout, so it lags by the network delay. Compare with drills, where `ads` comes straight from input.

## Change

1. Keep the freeze only for `state_.round == 1`. Remove `anyLoadout_` from the freeze condition once the buy menu works outside freeze (docs/DUEL_BUY_MENU_SPEC.md). Until that lands, keep the Any room freeze and say so in the commit.
2. Fix whichever cause the logs confirm so that ADS pressed at any moment of a scene start shows the reticle on the same frame it would in a drill: drive the viewmodel `ads` from the locally predicted loadout in Duels, and do not restart the equip animation when the weapon does not change between scenes.
3. Drills and Duels must match: if a drill round start has an equip, the Duel scene start has the same one, and no more.

## Tests and verification

- duel_round tests: later scenes start in `fight` with zero freeze in a fixed weapon room; the first scene freezes.
- A viewmodel or session test that ADS during the first ticks of a scene reports `sight_open` within the normal open time.
- Real client, Solo Duel on `--monitor secondary`, scripted ADS held from the first tick of scenes 1 to 3 (use the client's scripted input path, never the real mouse or keyboard). Capture frames at 0, 100, 250 and 500 ms after scene start under build/validation/duel-scene-start/ and confirm the reticle.
