# AimVal Agent Router

Custom C++20 / D3D11 Valorant aim trainer and duel client (`dev` active branch).

## Build, Test, and Run

```powershell
# Configure and build (Debug / Release)
cmake --preset dev
cmake --build --preset dev
cmake --build --preset release

# Fast check (skips bootstrap and slow map/net tests)
powershell -NoProfile -ExecutionPolicy Bypass -File tools/check.ps1 -Fast

# Focused unit tests
ctest --preset dev-fast
build/dev/apps/tests/aimval_tests.exe -tc="*vfx*,*registry*,*skin*,*Kuronami*,*Prelude ADS*"

# Build and launch client (sets AIMVAL_PACK_ROOT, AIMVAL_UPSTREAM, AIMVAL_ASSETS)
powershell -NoProfile -ExecutionPolicy Bypass -File tools/launch-aimval.ps1 -Preset release
```

## Context Routing (Read Only What Matches Your Task)

NEVER read `docs/HANDOFF.md` in full (100+ KB); search it with line ranges only when resuming an active handoff.

| Task Area | Read First |
|---|---|
| Skin importing, textures, materials | `docs/SKINS_ADDING.md`, `.agents/skills/valorant-ue-vfx/SKILL.md` |
| Skin VFX descriptors and shader math | `docs/SKINS_VFX.md`, `engine/render/vfx/descriptor.hpp` |
| Upstream drill, map, viewmodel formats | `docs/CONTENT_FORMATS.md` |
| Weapon stats, recoil, spread, ADS | `docs/WEAPONS.md` |
| Architecture and product decisions | `docs/DECISIONS.md` |
| Visual parity targets | `docs/VISUAL_PARITY_SPEC.md` (relevant section only) |

## Mandatory Valorant Asset Rule

Before importing or debugging any Valorant weapon, knife, skin, animation, or UE VFX, ALWAYS read `.agents/skills/valorant-ue-vfx/SKILL.md` and run `python tools/fmodel_inspect.py <path>` on FModel JSON exports instead of reading raw JSONs.

## Anti-Hallucination & Self-Improvement Rules

1. Never guess C++ struct fields, file paths, or shader uniforms: search or read the real header first and compile to verify.
2. Never commit Riot assets (`assets-local/`) or introduce em dashes (`U+2014`) or en dashes (`U+2013`) in `docs/`, `engine/`, `apps/`, `game/`, `tools/`, or `data/` (`tools/check.ps1` enforces both).
3. Whenever a non-obvious skin/VFX bug or UE node quirk is solved (e.g., ribbon arcs, spinning orbs, custom anim notifies), append a concise 2 to 3 line rule to `.agents/skills/valorant-ue-vfx/SKILL.md`.
