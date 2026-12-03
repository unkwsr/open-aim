# M8.3 Chamber: Headhunter and Tour de Force

## Summary

Upstream adds Headhunter on Q and Tour de Force on X as temporary ability weapons for Chamber in rounds with a non-melee weapon.
They preserve and restore the held gun or knife, and keep independent magazines while holstered.
Headhunter is an 8 round sidearm at 4 shots per second; Tour de Force is a 5 round scoped sniper at 0.9 shots per second.
AimVal already has both weapon definitions, viewmodel packs, audio mappings and generic weapon mechanics, but no Chamber activation state or HUD path was found.
The readable kit contract does not specify a kill refill rule. Do not infer one from Blade Storm.

## Upstream sources

| file | line or beautified range | what it proves |
| --- | --- | --- |
| `.upstream/open-aim/app/site/local/chamber-kit.mjs` | 1-18 | Q/X IDs, eligibility, unlimited uses, temporary equip and return contract, primitive state fields, snapshot shape. |
| `.upstream/open-aim/app/site/local/weapon-loadout.mjs` | 1-24 | Chamber suppresses ordinary loadout ammo storing while active; Headhunter is secondary; ordinary slot selection/store. |
| `.upstream/open-aim/app/site/local/chamber-hud.mjs` | 1-18, 30-68 | Two HUD slots, labels/default binds, dynamic bind labels, active highlight and HUD host. |
| `.upstream/open-aim/app/site/aim-ads/headhunter-transition.mjs` | module | Weapon-specific Headhunter ADS transition. |
| `.upstream/open-aim/app/site/aim-ads/reflex/headhunter-sight.mjs` | 1 onward | View-space sight, initially hidden, loaded from sight.json with layered texture/shader render. |
| `.upstream/open-aim/app/site/aim-ads/tour-de-force/scope.json` | JSON | Tour de Force scope configuration. |
| `.upstream/open-aim/app/site/aim-tracers/tour-de-force.mjs` | 1-33 | Player-only Tour tracer, pooled beam, hit point or 100-unit endpoint, data-driven appearance. |
| `.upstream/open-aim/app/site/aim-tracers/tour-de-force-data.mjs` | 1 | Tour tracer parameters and color ramps. |
| `.upstream/open-aim/app/site/local/chamber-icons/headhunter.png` | asset | Headhunter HUD icon. |
| `.upstream/open-aim/app/site/local/chamber-icons/tourdeforce.png` | asset | Tour HUD icon. |
| `.upstream/open-aim/app/site/aim-viewmodel/headhunter.json` | JSON skin/anims | Headhunter model, ADS, equip and reload-as-equip clips. |
| `.upstream/open-aim/app/site/aim-viewmodel/tourdeforce.json` | JSON skin/anims | Tour model, arms, fire, walk, ADS and equip clips. |
| `docs/WEAPONS.md` | 84, 87, 139, 142, 204, 207, 245, 248, 284, 287 | Extracted weapon values and upstream source ranges. |
| `data/rulesets/upstream-weapons.json` | records at 3784 and 5835 | AimVal weapon records with ammo, ADS, model and equip fields. |
| `.upstream/open-aim/app/site/next/js/CnrSARj_.js` | marker `chamber-kit-v1` | Minified sim owns activation/return state machine, as identified by chamber-kit.mjs. |
| `engine/audio/src/bank.cpp` | 48-54, 317-347 | AimVal Headhunter equip/fire and Tour fire audio mapping. |
| `engine/sim/src/weapons.cpp` | 176-314 | AimVal generic equip, zoom, cadence, reload and empty magazine behavior. |
| `engine/sim/src/weapon_rules.cpp` | 200-271 | AimVal weapon parse, penetration and distance-band damage lookup. |
| `docs/parity/parity.json` | 62 | Chamber parity row remains todo, milestone M8.3. |

## Values and formats

### Ability and state contract

- `chamberWeapons = { q: 'headhunter', x: 'tourdeforce' }`.
- `chamberFields = ['chActive', 'chPrevWeapon', 'chPrevKnife', 'chAmmo_headhunter', 'chAmmo_tourdeforce']`.
- `chamberAmmoKey(weapon)` returns `chAmmo_` plus weapon ID.
- `chamberRules(rules)` enables both abilities only when rules exist and `rules.weapon !== 'melee'`; returned abilities have `unlimited: true`.
- `chamberSnapshot(p)` reports `{ active: weapon ID or null }` only when `chActive === 1`.
- Equip temporarily overrides the current gun. Re-pressing the active ability or pressing weapon key 1, 2, or 3 puts the ability away and restores the prior gun. `chPrevWeapon` and `chPrevKnife` encode the return target.
- Ability uses are unlimited. Magazines are independent and persist while unequipped. Ordinary loadout ammo storage is skipped while `chActive === 1`, preventing ability shots overwriting primary/secondary ammo.
- The ordinary loadout helper considers Headhunter a secondary. Chamber activation is its own temporary overlay.
- The readable kit contract does not state automatic ammo refill on kills or round events. Verify bundle behavior or a trace before implementing refill.

### Gun values

| property | Headhunter | Tour de Force | evidence |
| --- | ---: | ---: | --- |
| base run speed | 5.4 m/s | 5.13 m/s | `data/rulesets/upstream-weapons.json`, records 3784 and 5835 |
| magazine / reserve | 8 / 24 in ordinary gun record | 5 / 0 | `docs/WEAPONS.md` 84, 87 |
| ability uses | unlimited | unlimited | `chamber-kit.mjs` 12-15 |
| fire rate | 4/s hip; 3.6/s ADS | 0.9/s hip and ADS | `docs/WEAPONS.md` 84, 87 |
| reload / equip duration field | 1.5 s | 3.7 s | same rows; ability refill remains unverified |
| damage by distance, meters | 0-50: head 159.5, body 55, legs 46.75 | 0-50: head 255, body 150, legs 127.5 | `docs/WEAPONS.md` 204, 207 |
| ADS zoom and FOV | 1.5x at 25 degrees | 2.5x at 5 degrees | `docs/WEAPONS.md` 284, 287 |
| ADS movement ratio | 0.75 | 0.72 | same rows |
| ADS transition / zoom-out | 0.15 / 0.15 s | 0.2 / 0 s | same rows |
| unscope after shot / lock | false / 0 s | true / 1.1111111111111112 s | same rows |

- Base run speed is the standing run value. While ADS, generic weapon movement multiplies speed by the ADS movement ratio; hip movement ratio is 1.
- Damage selects the first band whose `endMeters` exceeds distance, then uses the last band past range. Bands are steps, not interpolated (`docs/WEAPONS.md`, Damage section).
- Penetration is encoded per weapon record, and is not Chamber-specific. Preserve ordinary hitscan surface cost and damage modifiers. No separate Chamber penetration behavior was found.
- Headhunter ADS has a custom reflex sight at view-space distance 0.35. It loads `sight.json` and layered textures; the sight group starts hidden. Weapon data specifies 1.5x and no post-shot unscope.
- Tour uses `aim-ads/tour-de-force/scope.json` and `overlay.png`; it is 2.5x and automatically unscopes after a shot, locking zoom for 1.1111111111111112 seconds.
- The Tour tracer ignores enemy/non-Tour shots, queues player shots, and renders an additive pooled beam. Endpoint is hit point or a 100-unit ray. Lifetime, width, alpha, size, color and tiling come from the data module. It is visual only.
- Headhunter has `equip.wav` plus four rotating player `fire-N.wav` clips; enemy fire uses `fire-1.wav`. Tour uses five rotating `fire-N.wav` clips. `engine/audio/src/bank.cpp` maps Tour to directory `media/tour-de-force`, prefix `fire-`, gain 0.85 and five variants.
- Chamber HUD displays two 64-unit icon tiles near bottom center, default labels Q and X. Active ability gets gold border/glow. Bind labels refresh every 32 ticks. It shows no bullet count.
- Exact upstream active ammo counter placement was not verified from the readable Chamber HUD. AimVal still needs active ability ammo display and normal ammo restoration on weapon return.

## Current AimVal state

- Weapon data exists for both IDs, including run speed, magazine, reserve, reload, fire rate, ADS, damage, penetration, model and `viewmodelEquip`: `data/rulesets/upstream-weapons.json` records at 3784 and 5835. `docs/WEAPONS.md` summarizes cadence, damage and ADS.
- Generic parsing and damage lookup exist in `engine/sim/src/weapon_rules.cpp:200-271`. Generic equip, zoom, reload and firing exist in `engine/sim/src/weapons.cpp:176-314`.
- Imported packs exist: `content/viewmodels/headhunter.pack`, `content/viewmodels/tourdeforce.pack`, `content/viewmodels/chamber-player-arms.pack`, and `content/agents/chamber.pack`.
- Audio bank support exists in `engine/audio/src/bank.cpp`; this does not imply the ability equip/return state is wired.
- No readable `chActive`, `chAmmo_*`, `chamber-kit-v1`, or Chamber input handling was found under AimVal `engine/sim`. No Chamber state snapshot or HUD was found. Parity row is todo.
- Missing beyond weapon numbers: temporary alternate weapon selection; separate ammo and persistence; give-back; configured Q/X ability binds; Chamber HUD and active highlight; active ability ammo count; verified refill behavior.

## Implementation plan for a smaller model

1. Add primitive deterministic sim state for active ability weapon, return slot or knife, and two magazines. Follow existing player snapshot/serialization conventions; no use counters are needed.
2. Reuse ability and weapon selection input where possible. Enable abilities only for Chamber rounds whose weapon rule is not melee. Add configured `headhunter` and `tourdeforce` actions defaulting to Q and X.
3. In tick weapon selection, define precedence for ability toggles and ordinary weapon/knife selections. Save the return target only on transition into an ability. Toggling it or selecting a normal weapon restores the saved target. Direct Headhunter/Tour switching preserves the same return target and both mags.
4. Route selected ability through existing `WeaponDefinition` for fire, ADS, movement, hitscan, damage and penetration. Keep its magazine separate from regular slots. Copy `WeaponState.magazine` back after every shot.
5. Confirm empty-mag/reload/refill behavior from the bundle or trace before coding it. Do not treat ordinary reserve 24/0 as ability reserve without evidence.
6. Expose `{active, headhunterAmmo, tourdeforceAmmo}` in the render snapshot. Add two HUD icon slots with bind labels and active styling; show ammo for the active ability and preserve normal ammo UI on return.
7. Select existing viewmodel/audio entries for ability equip and shot cues.
8. Add trace fields for active ID, return target, magazine before/after, ADS, hit zone and damage.

## Tests and evidence

- Add a deterministic fixture for Chamber with primary and secondary guns. Assert Q-equivalent equips Headhunter and X-equivalent equips Tour, magazines initialize to rule sizes, and regular ammo remains unchanged.
- Assert toggle-off and ordinary weapon/knife selection restore original held item. Switch directly between abilities and back; prove both magazines persist.
- Assert shot decrements one round and cadence follows existing rules. Headhunter ADS is 1.5x and does not force unscope; Tour ADS is 2.5x, unscope occurs after shot, and zoom stays locked for configured duration.
- Fixed targets at 10 m and 40 m assert Headhunter damage 159.5/55/46.75 and Tour 255/150/127.5 for head/body/legs. Add wall fixture for each weapon's ordinary penetration record.
- Test empty magazine/refill only after upstream behavior is established by bundle audit or trace. Acceptance: no underflow and same refill event as upstream.
- HUD capture fixture checks both slots, configured keys, highlight, active ammo and hide behavior outside eligible rounds. Audio/viewmodel fixtures verify ability IDs resolve to existing content.
- Implementer checks: `cmake --build --preset dev`, `ctest --preset dev`, `powershell -NoProfile -ExecutionPolicy Bypass -File tools\check.ps1`. This research task ran none.

## Risks and open questions

- Activation and return live in minified `CnrSARj_.js` at marker `chamber-kit-v1`; readable comments summarize but do not establish every edge-case ordering.
- Ability refill rules remain unresolved. Ordinary reserve values do not establish ability refill behavior.
- `chamber-hud.mjs` renders icons, labels and active state only. Exact upstream bullet-counter display needs trace/source confirmation.
- No Headhunter-specific tracer module was found, so generic tracer use is likely but should be verified.
- No readable evidence found for Rendezvous or Trademark in this pinned feature scope. Keep M8.3 to Headhunter and Tour de Force unless pinned bundle or inventory confirms more.
- Scope/sight assets refer to imported content; do not commit Riot-derived exports.

## Parity rows to update

- `docs/parity/parity.json:62`, `id: chamber`, M8.3. Keep todo until equip/return, ammo/refill, ADS, damage, audio, HUD and trace evidence pass; then mark done and list the actual owner paths.
- No separate Chamber ammo or HUD parity row was found. Add none unless inventory review establishes independently tracked upstream features.
