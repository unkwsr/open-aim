// dash-bp-v1 / updraft-bp-v1 (16 Nov 2026): Dash and Updraft follow the decompiled Blueprints; old wiki gains gone.
// dash-short-v1 (17 Nov 2026): dashGain = Dash speed multiplier (like the Blueprint's DashVelocityMultiplier), user asked
// for Updraft -> Dash about 11 % shorter after an in-game comparison (sim: 18.09 -> 16.08 m), then +5 % (17 Nov):
// dashGain .945, sim 16.91 m. updraftGain is unused.
// match-valorant-v1 (2 Dec 2026): dashGain back to 1 = AbilityTuning_Wushu_E_Dash DashVelocityMultiplier 1.0 (user: "just match valorant").
// Recovery times = State_Dashing .45 s, Updraft .35 + .25 s.
export const jettMovementTuning={dashGain:1,updraftGain:1,updraftRecovery:.6,dashRecovery:.45};
