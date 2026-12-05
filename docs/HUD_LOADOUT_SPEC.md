# HUD loadout, armor icon and kill banner tier

Ryan's request of 2026-12-04, with three reference screenshots from VALORANT. Applies to drills, Creator play, Solo Duels, online Duels and PvP (SPEC.md Features rule), unless a part makes no sense in one mode.

Assets extracted from the game stay in the git-ignored `assets-local/` layer and are never committed (AGENTS.md rule 2). Extraction scripts and code are committed.

## H1 Weapon inventory panel on the right side

VALORANT shows the carried weapons in a vertical column at the right edge of the screen, roughly at mid height:

- One row per carried slot, top to bottom: melee (key 3), secondary (key 2), primary (key 1). Empty slots are left out and the column closes up.
- Each row is a white weapon silhouette, left of a thin vertical line, with the keybind digit beside a small diamond marker at the right.
- The equipped slot is bright and larger; the others are dimmed (about 45 percent opacity). Under the equipped weapon sits its name in bold uppercase (for example SPECTRE) and, when a skin is equipped, the skin name below it in a smaller dim line (for example PRIME).
- A slot change briefly highlights the new row. The column fades to a lower opacity after a few seconds without a weapon change or a scroll, and returns to full opacity on the next change, the same way the game does.
- The digits come from the player's actual weapon binds, not hardcoded 1, 2 and 3.

Source data to read before building it (use `tools/fmodel_inspect.py` and the valorant-assets MCP tools, AGENTS.md):

- `/Game/UI/InGame/HUD/WBP_View_EquippableHUDElement_PC`, `/Game/UI/InGame/HUD/WeaponWheel/WBP_View_EquippableHUDElement_Base`, `VM_EquippableHUDElement` and `EquippableHUDInfo` for layout, sizes, colors, fonts and the fade timing.
- The weapon silhouette icons that the equippable element references (kill feed style icons). Add them to `tools/skins/extract-hud.ps1` (or a sibling script) so they land under `assets-local/ui/hud/weapons/`.

Code:

- Extend `IngameHudData` (`apps/client/ingame_hud.hpp`) with the carried slots: weapon id, display name, skin display name, keybind label, equipped flag, and the time of the last slot change.
- Fill it from `DrillSession` (drills and Creator play) and `OnlineSession` (Duels and PvP). Drills that give only one weapon show that one row.
- Draw it in `IngameHud` in the same sprite plus ImGui pass as the other readouts, scaled with the existing HUD `scale`, and hidden while dead or in menus.
- When a silhouette file is missing, draw the name text only and keep the layout; never crash or show a blank box.

Done when captures at 1920x1080 and 2560x1440 show the column with three weapons, the equipped one highlighted with its name and skin, after a switch from 1 to 2 to 3, and after the idle fade. Check one capture each in a drill and a Solo Duel.

## H2 Armor icon and heavy shield color

Current state: `IngameHud` draws `ui/hud/frames/armor_icon.png`, copied by `tools/skins/extract-hud.ps1` from `UI/Screens/Shared/Icons/Armor/TX_Armor_Icons_ArmorLight`, a menu shop icon, tinted near white for every armor value.

Target, from Ryan's reference: the bottom left armor readout uses the in-game HUD shield, a shield outline with the armor value inside it. Heavy shield (50) is green; light shield (25) uses the light shield look.

- Read `/Game/UI/InGame/HUD/ArmorHUDElement_CharacterHUD` and `ArmorHUDElement_Base` to find the textures, materials (candidates: `TX_UI_HUD_Shield_ChannelPack`, `MI_UI_PoolFillIcon_v2`, `TX_Icon_Armor_Heavy`, `TX_Icon_Armor_Light`) and the color per armor type. Use the colors from those files, not guessed ones.
- The armor type comes from what the player bought or was given (Duels `loadoutArmor`, rooms, drills), not from the current value: heavy shield damaged to 20 stays heavy styled. Add the type to `IngameHudData` next to `armor`.
- Move the number inside the shield the way the reference shows, at the same position at both test resolutions.

Done when captures show heavy (green, 50), heavy damaged, light (25) and no armor.

## H3 Kill banner tier in online modes

Ryan saw the second kill emblem (the red triangle, `demonstone/kill2.png`) on a first kill with Prelude to Chaos in Duels.

Cause (verified in code, 2026-12-04): `OnlineSession` (`apps/client/online_session.cpp`, the `KillEvent` branch) raises `kill_streak_` when the previous kill was less than 3 s ago and never resets it between rounds. A Duel scene has a 1.5 s freeze, so a kill early in the next scene lands inside the window and draws tier 2, and plays the tier 2 kill sound.

Fix: in online modes the tier is the number of kills this player made in the current round, as in VALORANT. Reset the count when the round or scene changes (the snapshot `generation` that `round_audio` already watches). Drills keep their current multikill window. Add a test that two kills in consecutive Duel scenes both use tier 1 and two kills in the same round use tiers 1 and 2. The fix covers every banner family, not only Prelude.

## H4 Top bar layout, team score boxes and portraits

Ryan's capture of 2026-12-04 next to ours (`build/validation/dev-installed-content/local-solo-prelude.png`): our top bar pieces sit at hand-picked offsets that do not line up, the score plates are small grey boxes, and the team colored score bars and portraits are missing.

Target layout, left to right, symmetric around the screen center:

- Center: the timer plate.
- Each side of it: a score box with that team's number. The ally box is green and the enemy box is red, both translucent with the angled ends of the reference.
- Beyond each score box: a team bar in the same color that holds the team's portraits, ally to the left and enemy to the right, nearest the center first, each with a thin status line under it (white when alive). A dead player's portrait greys out and its status line goes dark.
- The thin wing lines and the center ornament connect the timer to the bars the way the reference shows.

Source data: read `/Game/UI/InGame/HUD/GameInfoHUD/GameInfoHUDv2/TeamScoreHUDElement_v2`, `PlayerParticipantPortrait` and `PlayerParticipantPortraitBase`, and the textures they reference (candidates: `TX_charactertopbar_mask`, `TX_HUD_GameInfo_Character_BG_multy`, `UI_ScoreboardBacker2`). Take every position, size, color and opacity from those widgets in one coordinate system scaled by the existing HUD `scale`, replacing the hand-placed offsets in `IngameHud` (`apps/client/ingame_hud.cpp`, the top-center section). Agent portraits are the agents' small display icons, extracted to `assets-local/ui/hud/portraits/<agent>.png`.

Portraits per mode:

- Duels and PvP: the local player's agent on the ally side and each opponent's agent on the enemy side (KAY/O in Duels), with alive and dead state from the snapshot.
- Drills and Creator play: the ally side shows the player. The enemy side shows one bot portrait per alive bot, at most 5. While more than 5 bots are alive it shows 5, so 5 reads as "many". A portrait is removed only once the alive count drops below 5: 5 alive shows 5, 4 alive shows 4, down to none. Drills with no bots or unlimited spawns show 5 while any target remains.
- The score numbers keep today's sources (drill kills and targets, Duel scores).

Done when captures at 1920x1080 and 2560x1440 show the bar in a Solo Duel and in a drill with more than 5 bots, then with 4, 1 and 0 left, laid over the reference to check alignment.

## H5 Survivor keeps moving after a Duel kill

Ryan, 2026-12-04: after a kill in Duels the player who lived freezes until the next scene. They should keep moving until the next round starts.

Cause (verified in code, 2026-12-04): `DuelRoom::step` (`engine/net/src/duels.cpp`, the per-player loop after the phase checks) calls `move_player` only while the phase is `fight`. A kill moves the room to `death` (154 ticks of death presentation) and then `result` (`resultSeconds` 1 in `data/rulesets/duels.json`), so the survivor's position stops updating for about 3.4 s. The client predicts movement in every phase except `freeze` (`OnlineSession::predict`), so the local view also snaps back to the server position.

Fix:

- In `death` and `result`, the living player moves and looks with normal movement rules. The dead player stays dead and still.
- The survivor can still switch weapons, reload and fire for feel, but no damage applies after the kill, as today (`finish_tick` already stops at that point). Shots fired then still play their local effects.
- A timeout (`DuelEnd::timeout`) and a skip keep today's behavior for both players if neither died; this item covers the kill case only. Paused rooms stay frozen.
- Client prediction and server movement agree in every phase, so there is no snap back when the result phase ends.
- The next scene's `freeze` still places both players at the new spawns.

Tests: a `duel_round` case where seat 0 kills seat 1 and keeps holding forward; seat 0's position keeps changing through `death` and `result`, seat 1's does not, and both are at their new spawns in the next `freeze`. Done when a two client loopback capture sequence shows the survivor walking during the death camera of the other seat.

## Order and checks

H3, then H2, then H1. Before each merge: build Debug, run the touched unit tests and `tools/check.ps1`, capture the result and look at every capture. Record evidence in `docs/HANDOFF.md`.
