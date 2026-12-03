<p align="center"><img src="docs/aimval-icon.png" width="128" alt="AimVal icon"></p>

# AimVal

Native rewrite of [openVaim](https://github.com/unkwsr/open-aim), the Valorant aim trainer, with Valorant's input chain (raw input drained once per frame, NVIDIA Reflex, flip-model presentation) and a one-agent upstream sync.

## How it differs from openVaim

openVaim is a Windows aim trainer on real VALORANT maps with drill sharing. AimVal is a ground-up native C++ client for Windows with a different goal: match the input and frame path of Valorant itself.

- Native Win32 client with buffered raw input drained once per frame, NVIDIA Reflex through NVAPI, and D3D11 flip-model presentation.
- A fixed-step simulation (movement, collision, weapons, ADS, drills, bots) kept separate from rendering, with recorded traces checked in tests.
- Content is imported at build time from the user's own upstream and Valorant files into local packs. No Riot assets are committed.
- PvP Duels with a dedicated UDP server (Linux build included), a lobby service, rewind and an approval gate for matches (see Duels below).
- Skins and a VFX system driven by data files.
- Windows setup exe and launcher with Live and Dev channels.
- A one-agent sync process that tracks upstream releases and reports parity per feature.

## Duels

Pick a map and get thrown into one realistic 1v1 after another, in a private room you share with a join code (no ladder).

- Play a friend online, or play solo against a duel bot with a skill level from Iron to Radiant. The bot joins as a real client, sees only what a player would see and shoots back.
- Setups are curated per map (143 drafts so far) and spawn sides swap each round.
- The HUD shows score, damage, time and reaction time, with a results history after the match.
- A 128 Hz authoritative server rewinds hitboxes to what the shooter saw, so hits register the way they do in Valorant.
- Creator has a Duel setups editor for placing and pruning spawn areas.
- Host a room from Online, or open an `aimval://join/<code>` link from the launcher.

Details are in [docs/NETCODE_DUELS.md](docs/NETCODE_DUELS.md).

## Status

In active development. Engine, client, drills, Creator, Duels networking and skins exist; remaining milestones and the current state are in [docs/PLAN.md](docs/PLAN.md) and [docs/HANDOFF.md](docs/HANDOFF.md).

| Doc | Content |
|---|---|
| [docs/SPEC.md](docs/SPEC.md) | Decisions, architecture, content model, verification |
| [docs/PLAN.md](docs/PLAN.md) | Milestones and tasks in build order |
| [docs/INPUT_LATENCY.md](docs/INPUT_LATENCY.md) | Frame loop, raw input, Reflex, sensitivity |
| [docs/UPSTREAM_SYNC.md](docs/UPSTREAM_SYNC.md) | Pulling new upstream releases |
| [docs/CONTENT_FORMATS.md](docs/CONTENT_FORMATS.md) | Upstream file formats |
| [docs/NETCODE_DUELS.md](docs/NETCODE_DUELS.md) | PvP server and Duels |
| [docs/SKINS_VFX.md](docs/SKINS_VFX.md) | Skins and VFX |
| [docs/DISTRIBUTION.md](docs/DISTRIBUTION.md) | Setup exe, launcher, Live and Dev channels |
| [docs/DECISIONS.md](docs/DECISIONS.md) | Reasoning and open questions |
| [docs/parity/INVENTORY.md](docs/parity/INVENTORY.md) | Generated list of everything upstream ships |

Upstream openVaim is MIT licensed. Its maps, models and sounds come from VALORANT and belong to Riot Games; AimVal never commits them. Not affiliated with or endorsed by Riot Games.
