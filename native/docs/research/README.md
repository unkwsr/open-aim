# Milestone research

Implementation research for the remaining milestones in `docs/PLAN.md`: M8 agents, M9 services and migration, M10 parity, and F4 Valorant calibration. Each report cites the pinned upstream tree at `f74986c` and the current AimVal code by file and line. Values are evidence, not guesses; open questions are listed in each report instead of being filled in.

## Reports

| file | scope |
|---|---|
| `01-m8-jett.md` | Tailwind, Updraft, Blade Storm, Cloudburst, glide, rules and charges |
| `02-m8-neon.md` | High Gear sprint and slide; upstream ships no Fast Lane or Relay Bolt |
| `03-m8-chamber.md` | Headhunter and Tour de Force as temporary ability weapons |
| `04-m8-ability-architecture.md` | Shared state, tick order, input, HUD, PvP replication, ability traces |
| `05-m9-player-data.md` | Startup backups, export and restore, current writers and their failure modes |
| `06-m9-migration.md` | Upstream profile layout, localStorage keys, mappings and loss |
| `07-m9-workshop.md` | Upstream read-only API, AimVal service design, moderation and leaderboards |
| `08-m9-updates-and-integration.md` | Updates button to launcher notes, M9 order and shared files |
| `09-m10-parity-sweep.md` | All 59 parity rows, sync tool gaps, one-week gate |
| `10-f4-valorant-calibration.md` | `valorant.json` shape, measurement protocol, acceptance gates |

## Cross-milestone findings

- M8 needs one shared ability contract before any kit. Agent selection already exists in the UI but never reaches `DrillRound`; the sim has no ability input, state or event path. Build `abilities` state, input edges and a single tick order first, then Jett, Neon and Chamber. Chamber needs server authority and snapshot work before online play.
- M9 order is M9.1 backups, M9.2 migration, M9.3 Workshop. Creator JSON currently truncates live files without checking writes, so the atomic writer fix belongs in M9.1 before migration or restore can promise safety.
- M9.3 has a hard gate: upstream reads look unauthenticated in source, but live access, CORS, rate limits and terms are unverified. Probe once, then stop and ask Ryan if refused.
- F4 is larger than a data file. Weapon overrides do not exist yet, ruleset selection is not threaded through drill, Duel or server construction, and a PvP room must use one ruleset for both players. The report proposes numeric gates that Ryan has not approved.
- M10 is mostly ledger repair. Most M2 to M6 rows marked todo have implementation evidence, while M7, flash drills, ropes, Target Workshop and round replay have real gaps. The current sync tools classify changed paths but cannot prove behavior.

## Decisions needed before implementation

- Approve or replace the proposed F4 tolerances in `10-f4-valorant-calibration.md`.
- Confirm M8 scope includes Cloudburst and glide, which upstream ships in the Jett kit, and whether bot agents use abilities.
- Decide whether M9.2 imports every historical run or AimVal's best-per-rank record is enough.
- Decide whether M9.1 exports are a folder bundle or a single archive.
- Approve the M9.3 probe and the fallback if upstream refuses outside clients.

## Working rules for implementers

Read the milestone report and the current code before editing. Gameplay numbers go in `data/rulesets/`, never in code. `engine/sim` stays free of Windows, D3D and RmlUi headers. Ported functions cite the upstream path and pinned commit. A milestone row closes only after its gate evidence exists.
