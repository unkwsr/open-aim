# Decisions

## Engine: custom C++20 on D3D11

Chosen over Unreal Engine 5 and a Godot 4 fork on 2026-12-02. Ryan asked for the best option and floated UE.

| Need | Custom C++ / D3D11 | UE5 | Godot 4 fork |
|---|---|---|---|
| Valorant input chain (raw input per frame, Reflex, flip model) | Written exactly as INPUT_LATENCY.md | Same engine family as Valorant, Reflex plugin exists; less control over thread lag | Raw input yes; Reflex and present hooks need engine patches |
| Read upstream maps and drills unchanged | fastgltf + meshopt + basisu, direct | Import and cook each map (Interchange or glTFRuntime), binary assets | Runtime glTF works; basisu and meshopt support needs checking |
| Builds and verifies headless | All text, fast builds, headless tests | Binary `.uasset`, Blueprints, editor-bound tools, 100 GB engine, long builds | Text scenes, good; engine fork adds a build step |
| UI 1:1 with upstream's HTML/CSS | RmlUi ports it closely | UMG or Slate, rebuilt by hand | Control nodes, rebuilt by hand |
| Skin VFX | Own data-driven system (SKINS_VFX.md) | Niagara (best authoring, but in the editor) | GPUParticles, text resources |
| Linux PvP server | Same `av_sim` built for Linux | Source build of UE needed for Linux servers | Headless export |

UE5 is the right call for a team with artists working in an editor. For one developer whose top requirement is input parity, a small custom engine wins. Ryan's earlier VALTRAIN spec chose UE5 when the plan was to rebuild maps from scratch; reading upstream's ready-made maps and drills removes UE's main advantage.


## UI: RmlUi for player screens, ImGui for dev tools

A pure Dear ImGui UI would save weeks. Ryan chose quick menus first, so the first playable build uses ImGui menus (M6a) and the 1:1 RmlUi screens follow (M6b), because upstream's lobby is a full HTML/CSS layout that RmlUi ports closely.

## Track `unkwsr/open-aim`, not `anderpru/open-aim`

`anderpru/open-aim` was 0 commits ahead and 19 behind `unkwsr/open-aim` on 2026-12-02 (GitHub compare API). Syncing from the fork would only add lag.

## Rulesets

Two layers so parity stays provable while feel moves toward the real game: `upstream.json` (ported values, used by golden traces) and `valorant.json` (calibrated values). Players get `valorant` by default (2026-12-04); `upstream` stays selectable for drills and Creator play, and online rooms compile `valorant` for both players.

## Movement step

Riot's netcode post (2020) says Valorant's client and server step movement at a fixed 128 Hz and the client simulates slightly into the future for frame boundaries. AimVal uses that for the Valorant ruleset and PvP, and upstream's own step for parity traces.

## Riot assets

Never committed. Repo stays private. Builds go to Ryan and his friends only; going public later would need a build without Riot files.


## Ryan's answers (questionnaire, 2026-12-02)

| Question | Answer | Where it landed |
|---|---|---|
| Default ruleset | openVaim values now, Valorant values once calibrated. Flipped to Valorant on 2026-12-04 with upstream still selectable offline | SPEC Simulation and rulesets, PLAN F4 |
| Latency | Match Valorant's delay exactly, not lower | INPUT_LATENCY Pipeline modes (`valorant` default, measured `lag`) |
| Menus | Quick working menus first, 1:1 look after | PLAN M6a and M6b |
| Audience | Ryan and friends for now, maybe public later if people like it | SPEC Content model (engine must run with no Riot layer) |
| Duels matching | Private rooms by code, plus a duel bot that plays like a person and shoots back, skill set by rank (Iron to Radiant) | NETCODE_DUELS Duel bot |
| Duel setups | Drafts are generated and Ryan places and reviews them in the Creator | NETCODE_DUELS Authoring setups |
| Next after the core | Duels and PvP | PLAN Order after M6a |
| Workshop | Both: play upstream's Workshop drills, publish to AimVal's own on the VPS | PLAN M9.3, parity row `workshop` |
| Skins | VFX for upstream's 60 skins only | SKINS_VFX Scope |
| Distribution (added after the questionnaire) | Publish it properly: a lightweight setup exe that downloads during install, a launcher with Live and Dev channels that updates without reinstalling | DISTRIBUTION.md, PLAN MD |

## No-utility Duels, KAY/O emissive variants and TDM loadout tiers (2026-12-03)

In PvP Duels and future no-utility modes, enabling the **No utility** match toggle restricts agent selection to KAY/O (`Grenadier`) variants with player-chosen emissive colors (similar to Valorant's Glitch mode reskins, where the emissive panels carry the player or team color). Players pick their desired emissive color (for example lime green) and the shader tints KAY/O's emissive mask at runtime without duplicating meshes or textures.

Duels loadouts are chosen live in the player Duels room setup screen (alongside join code, no-utility toggle, and KAY/O emissive color) using Valorant TDM-style stage loadout tiers in a combobox (for example Early game: Classic/Ghost/Sheriff/Bandit with 25 armor; Mid game: SMG/Bulldog/Guardian; End game: Vandal/Phantom/Operator with full armor), rather than baked per-scene in the Duels Spawn Editor. Each Duel round also randomizes which player starts in Spawn A vs Spawn B on the selected scene so Player 1 does not always spawn on the same side.

## Duels polish (2026-12-03)

Ryan's answers after the first friend test are in [DUELS_POLISH.md](DUELS_POLISH.md) under Decisions. They replace the No utility toggle above (every Duel player is now KAY/O in one of 8 Glitched colors), the first to 7 match length (endless or 50, 100, 200 scenes) and server-side hiding of the opponent (always sent).

## AimVal-wide (2026-12-03)

Ryan, recorded in [OVERNIGHT_2026-12-03.md](OVERNIGHT_2026-12-03.md):

- Duels get their own panel on the main menu: host, solo, join by code, open lobbies with a Refresh button and a 5 s auto refresh, local stats and a leaderboard (M1).
- Network RTT shows next to Client FPS in online sessions (M2).
- AimVal never touches VALORANT, the Riot Client or Vanguard, and stays light when it runs or updates next to the game (V1).
- On death, Valorant's combat report shows on the right, 1:1 from the game's HUD assets (D8).
- Hit registration and server to client behavior follow Riot's published rules (D6, D7).

## Still open

- Whether upstream's Workshop API accepts outside clients (checked in M9.3 before any code).
- Valorant's real render thread lag (measured in the M6a gate).
