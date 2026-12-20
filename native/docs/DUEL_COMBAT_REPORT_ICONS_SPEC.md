# Duel combat report icons

Ryan's report (8 Dec 2026): in Duels the combat report shows no agent portrait, no weapon icon and no head, body and leg doll. Screenshot: C:/Users/Ryan/.t3/userdata/attachments/07a6d643-1d1e-4372-90cd-fa7bc1bce129-cf17acab-f1a1-404c-b413-486ae4b8a3c1.png (KILLED BY KAY/O, Bot, 80 outgoing, 150 incoming, Vandal, no images).

## What the code does now

- One renderer for both modes: `apps/client/frame_loop.cpp` 619 to 620 calls `menus->draw_combat_report`, which fills game/screens/documents/combat_report.rml through `game/screens/player_screens.cpp` 120 to 175.
- Each image is emitted only when `has_asset(path)` is true: the decal (130), the doll (136 to 138), the agent portrait (`combat_report_agent_texture`, 142) and the weapon (`combat_report_weapon_texture`, 143). Paths are `/ui/hud/combat_report/*.png`.
- The files exist in assets-local/ui/hud/combat_report and in the installed version under data/overrides/ui/hud/combat_report.
- The Duel fills the report in `apps/client/online_session.cpp` 1445 to 1468 with `agent_id = duel_agent_id` ("kayo") and the killer weapon id; drills fill it in `drill_session.cpp` 791 to 823.
- `combat_report_weapon_texture` (game/screens/combat_report.hpp 105) knows only vandal and phantom.

## Likely cause, to confirm first

`has_asset` returns false in Duels, so every image is skipped (the screenshot is missing all of them, including the decal, which does not depend on agent or weapon). Check what `has_asset` resolves against and whether the online session's UI context or file layers differ from the drill's (for example the asset index built only for the drill menu context, or the overrides layer not mounted for the online HUD). Capture the same report in a drill and a Solo Duel with the installed build and log `has_asset` results.

## Change

1. Make the Duel report resolve the same assets as the drill report.
2. Extend `combat_report_weapon_texture` and the shipped icons to every weapon we have (use the buy menu or Collection weapon icons; see docs/WEAPON_SKIN_COVERAGE_SPEC.md) and the agent portrait to every agent we can show.
3. Same report contents and look in drills and Duels.

## Verification

Captures of the report after a death in a drill and in a Solo Duel, both with portrait, weapon and doll, under build/validation/combat-report/. A test that every weapon id in the catalog maps to an existing icon.
