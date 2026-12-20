# S21 viewmodel placement investigation

## Implementation

- `port/s21` uses the manifest attachment when no native graph frame is active. Live graph frames keep the override bone, graph pose and IK. Reload, equip and inspect use the fallback attachment.
- The fallback applies movement around the idle override bone and burst punch around the idle manifest attachment. Both transforms are shared by the arms, gun, muzzle and effects. The shot burst uses simulated shot ticks and the same 0.25 s grouping as upstream, including the real shot tick when a burst adds a separate cadence delay.
- Stock Bandit, Ghost and Vandal have camera-relative root checks at idle and 1/30 s after each of two shots. The Vandal reference uses `load('viewmodel')` with the default Vandal selected so the upstream locomotion layer is present. Loading `default-vandal` directly bypasses that layer.
- After sheets for all nine weapons are in `C:/Users/Ryan/.t3/s21-captures/after/comparison-{idle,fire,ads}.png`. The scoped ADS pairs exercise different paths, and the knife samples use the synthetic fire clip. Live ADS camera, reflex and scope alignment, and combo, heavy and inspect melee events still need live-controller comparisons.

## Diagnosis baseline

- The reported Bandit idle displacement did not reproduce against upstream `91eb5be` at 1920x1080 and horizontal viewmodel FOV 70. Its camera-relative gun-root matrix matches to five decimal places, including translation `(0.18127, -0.18021, -0.53343)` meters. The nine idle pairs in `C:/Users/Ryan/.t3/s21-captures/comparison-idle.png` were inspected.
- A synthetic first-shot Bandit fire sample at 1/30 s does diverge: upstream root z is `-0.49811 m`, while AimVal root z is `-0.45882 m`. On the same AimVal sampled pose, computing the root from the manifest's `MasterWeapon` attachment yields `-0.49811 m`. This distinguishes the attachment selection from projection, aspect, field of view and the sampled gun pose for this case.
- `engine/render/viewmodel/viewmodel.cpp` always prefers `WeaponGameOverride`; upstream `app/site/next/js/DXHU7cEs.js` reparents to that bone only with a native graph frame and otherwise uses the manifest attachment. Its non-graph procedural and punch transforms affect the shared rig parent. The first shot has zero burst-scaled punch; a two-shot upstream sample has a nonzero punch. A blanket parent swap would omit motion and is not a complete fix.
- The nine synthetic ADS and first-shot comparisons are in `C:/Users/Ryan/.t3/s21-captures/comparison-ads.png` and `comparison-fire.png`. The temporary harness does not construct the live ADS graph controller, scope presentation or real melee events, so those sheets do not establish in-game parity. The individual captures and temporary harness copies are beside them. Main has the same renderer source; its Ghost fire capture is `C:/Users/Ryan/.t3/s21-captures/main-ghost-fire.png`.
- Baseline Debug configure and build passed. `ctest --preset dev-fast` passed 19 of 23 tests: known `aimval_shot_vandal`, `aimval_shot_phantom` and `aimval_studio_roundtrip` failed, and `aimval_installer_tests` reported that AimVal was running during its repair check.
