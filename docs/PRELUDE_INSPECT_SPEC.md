# Prelude to Chaos inspect spec

Ryan reports that the Prelude to Chaos Vandal has no inspect animation. Research only, base 64c6cac. Upstream is openVaim at 91eb5be (`.upstream/open-aim` in the main checkout). Prelude is an AimVal-only skin. Upstream's `prelude-vandal` is a different skin.

## Root cause

No session ever starts a gun inspect, so `WeaponViewInput::inspect_seconds` stays `-1` for every gun. The Prelude pack has the arms clip and the viewmodel would play it.

1. **Sessions start inspect for the knife only (verified).**
   - `apps/client/drill_session.cpp:604-606`:

     ```cpp
     if (weapon().id == "melee" && bound("inspect", edge.key)) {
         inspect_start_ = result().time;
     }
     ```

   - `apps/client/online_session.cpp:782-784`:

     ```cpp
     if (weapon() == "melee" && bound("inspect", edge.key)) {
         inspect_start_ = seconds();
     }
     ```

   Both came in commit 4522564 ("Drive Jade Sword emission from weapon state"). Before it, no inspect path existed. `inspect_start_` feeds `model.inspect_seconds` at `drill_session.cpp:946` and `online_session.cpp:1339`. The sim handles `WeaponInput.inspect` only inside the melee branch (`engine/sim/src/weapons.cpp:241-316`), and `set_viewmodel_fire` (`drill_session.cpp:885` onward) sets `inspect_seconds` only for melee events (`drill_session.cpp:893`).
2. **The viewmodel supports it (verified in code).** `engine/render/viewmodel/viewmodel.cpp:1853-1856`:

   ```cpp
   const auto inspect_clip = clips.find("armsInspect");
   const bool clip_inspect = !equip && !reload && inspect_clip != clips.end() &&
       input.inspect_seconds >= 0 && input.inspect_seconds < inspect_clip->second.duration &&
       !(input.fire_seconds >= 0 && input.fire_seconds <= input.inspect_seconds);
   ```

   `viewmodel.cpp:1975-1977` samples `armsInspect` and `gunInspect`. A missing `gunInspect` is skipped, so the gun would stay in its idle pose in the hands.
3. **The pack has no gun inspect clip (verified).** `tools/skins/import-demonstone-vandal.cjs:325` imports `FP_Core_AK_DemonStone_Inspect` as `armsInspect` (lines 372-386 write `armsInspect.anim`). No `gunInspect` is imported. The gun clip exists in the local extraction: `assets-local/_work/demonstone/actorx/ShooterGame/Content/Equippables/Guns/Rifles/AK/DemonStone/1P/Anims/GN_Core_AK_DemonStone_Inspect_Cosmetic.psa`, same folder as the arms `.psa`.

Upstream starts a gun inspect only for a fixed skin list. Inspect press, `app/site/next/js/OkAdunfX.js:948` ("arcane-inspect"):

```js
if(gs&&!Qs&&!de.abilitiesBlocked?.()&&(Ye()==='sheriff'&&window.__aimSheriffSkin==='arcane-sheriff'||Ye()==='vandal'&&(window.__aimVandalSkin?.startsWith('primordium-vandal')||window.__aimVandalSkin?.startsWith('kuronami-vandal-')&&!je.fire&&at===0))&&t.phase.current==='running'&&!_(de.tick+1)&&!U(de.tick+1)){en.push({at:(de.tick+1)*ve,heavy:false,inspect:true});...}
```

Montage gate, `app/site/next/js/DXHU7cEs.js:25`:

```js
const __aimSingularity=(J.champions2021||J.skin?.id==='singularity-vandal'||...||J.skin?.id==='oni-phantom')&&J.anims.armsInspect&&J.anims.gunInspect?{inspect:fe(K,L('armsInspect.anim'),J.anims.armsInspect,'once'),gunInspect:...}:null
```

Upstream needs both `armsInspect` and `gunInspect`. The play rule is in `DXHU7cEs.js:208-211` and is quoted in `ANIM_CANCEL_SPEC.md`.

## Fix plan

1. **Importer.** In `tools/skins/import-demonstone-vandal.cjs`, after line 325 add `const inspectGun = clip('GN_Core_AK_DemonStone_Inspect_Cosmetic');`, assert its duration matches `inspectArms` within 0.002 s like the equip and reload asserts at lines 327-328, add `gunInspect: { ...inspectGun.spec, rig: 'gun' }` to `anims`, and add `['gunInspect.anim', inspectGun.bytes]` to the `pack([...])` list. Re-run the importer for all four variants. Write to the same pack names only if no other agent holds them; the pack lives in `assets-local` and is never committed.
2. **Sessions.** Replace the melee-only guards with a helper `bool gun_inspect_allowed()` in both sessions that is true when the current weapon is a gun and the selected viewmodel has `armsInspect`. On the inspect press, set `inspect_start_` when it holds, no reload or ADS is active, and the equip lock is over. Upstream drops presses during the lock (`!U(de.tick+1)`), and `ANIM_CANCEL_SPEC.md` keeps that for guns. Clear `inspect_start_` on fire, reload, ADS and switch so a stale start cannot replay.
3. **Cancel rules.** Use the gun rows of `ANIM_CANCEL_SPEC.md`. `clip_inspect` already stops on a shot after the press. Reload wins by branch order. Add `input.ads <= 0` to `clip_inspect` to match upstream `!(bz.adsBlend>0)`.
4. **Blend.** Upstream weights the gun montage `min(1, elapsed/.2, (duration-elapsed)/.2)`. Ours samples the clip at full weight (`viewmodel.cpp:1975-1977`). Sample into a copy and `blend_pose` with that weight, as the melee branch does at `viewmodel.cpp:1960-1974`.
5. **VFX.** `data/skins/registry.json` and `docs/SKINS_VFX.md` support `on: "inspect"` triggers. The extraction has inspect particle systems under `DemonStone/Chromas/v1..v4/VFX/PS_Inspect/` (`DStone_InspectMain_ChromaV1_VFX` and the idle orb, rune and turbine inspect variants). Port them as a follow-up once the animation plays. Read `.agents/skills/valorant-ue-vfx/SKILL.md` first.
6. **Audio.** `FP_Core_AK_DemonStone_Inspect_Montage` (length 4.167 s) carries this timeline, read from the FModel JSON at `PreludeChaos-Work/extract/json/.../DemonStone/1P/Anims/`:

   | Time (s) | Wwise event | Decoded wav in `assets-local/_work/demonstone/wav/` |
   |---|---|---|
   | 0.039 | `Play_Wp_AK47_Inspect_Mvt_A_FP` | `Wp_AK47_Inspect_Mvt_A_1.wav` |
   | 0.164 | `Play_Wp_AK47_DStone_Inspect_Mvt_A` | `Wp_AK47_DStone_Inspect_Mvt_A.wav` |
   | 0.473 | `Play_Wp_AK47_Grab_FP` | not decoded |
   | 0.504 | `Play_Wp_AK47_DStone_Inspect_Elem_A` | `Wp_AK47_DStone_Inspect_Elem_A.wav` |
   | 1.552 | `Play_Wp_Vector_DStone_Inspect_Ele_B` | not decoded |
   | 1.636 | `Play_Wp_AK47_Inspect_Mvt_B_FP` | not decoded |
   | 2.994 | `Play_Wp_AK47_DStone_Inspect_Mvt_B` | `Wp_AK47_DStone_Inspect_Mvt_B.wav` |
   | 3.199 | `Play_Wp_AK47_Inspect_Mvt_C_FP` | not decoded |
   | 3.239 | `Play_Wp_AK47_DStone_Inspect_Elem_B` | `Wp_AK47_DStone_Inspect_Elem_B.wav` |
   | 3.488 | `Play_Wp_AK47_Inspect_Mvt_D_FP` | not decoded |

   Several notifies set `ForceStopOnMontageInterrupted: true`, so a cancel must stop the inspect voices. Extend `tools/skins/lib/demonstone-sounds.cjs` with an `inspect` timeline like the reload one, add `audio.actions.inspect` rows to the Prelude registry entry, and add `Cue::inspect` as described in `SKIN_GAPS_SPEC.md`.
7. **Tests.** A doctest that loads the Prelude pack and asserts `clips.contains("armsInspect") && clips.contains("gunInspect")`, and a session-level test that an inspect press with a Vandal in hand sets a non-negative `inspect_seconds` after the equip lock.
8. **Capture.** `aimval.exe --shot ascent 0 --viewmodel prelude-chaos-vandal-green --state inspect --out <png>` at several `--view-seconds` values, then once in a drill through `--monitor secondary`.

## Unknown

- Whether the montage notify times are in montage seconds or need `RateScale`. The JSON has no `RateScale`, so 1.0 is assumed. Check against the imported clip duration.
- The five undecoded stock AK47 inspect events need the same vgmstream pass as the existing layers. Their `.wem` files were not searched for here.
- Whether the arms inspect clip is authored for the stock Vandal arm pose. If the hands leave the gun, the gun clip from step 1 is what keeps them together.
