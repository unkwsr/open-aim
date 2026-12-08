# Animation cancel spec

Ryan reports that the knife cannot be inspected right after pulling it out. Research only, base 64c6cac. Upstream is openVaim at 91eb5be (`.upstream/open-aim` in the main checkout).

## Root cause

The simulation accepts the inspect, but the viewmodel keeps playing the equip clip to its last frame and only then shows the inspect, already partway through.

1. **The sim allows it (verified).** `engine/sim/src/weapons.cpp:259-292` (commit a2eaaf5, "instant knife inspect after a switch"):

   ```cpp
   const bool melee_ready = state.tick >= state.equipReadyTick && ...;
   const bool melee_equipping = state.tick < state.equipReadyTick;
   if (weapon.id == "melee" && !input.blocked && (melee_ready || melee_equipping)) {
       ...
       } else if (melee_ready && input.fire) {
       ...
       } else if (input.inspect && !(input.kuronamiMelee && melee.inspect)) {
   ```

   An inspect during the equip lock creates a melee inspect event at that tick.

2. **The viewmodel ignores it until the equip clip ends (verified).** `engine/render/viewmodel/viewmodel.cpp:1847-1849`:

   ```cpp
   const bool shot_since_equip = input.fire_seconds >= 0 && input.fire_seconds <= input.equip_seconds;
   const bool equip = input.equip_seconds >= 0 && !shot_since_equip &&
       (equipping(arm_equip) || equipping(gun_equip));
   ```

   Only a shot ends `equip`. The branch order at `viewmodel.cpp:1947-1977` is `reload`, `equip`, `alt_fire && swing`, `melee_inspecting || melee_swinging`, `inspect`. While `equip` is true, the montage branch never runs. `melee_inspecting` itself is true the whole time, because `av::melee::inspect_running` (`engine/core/include/av/core/melee_motion.hpp:107-123`) only rejects an equip *newer* than the inspect.

3. **How long it waits (verified from the pack).** `upstream/app/site/aim-viewmodel/champions-2024-blade.equip.json` (also used by the Jade Sword): `readySeconds 0.6`, arms and gun equip `duration 1.2667`. An inspect pressed 0.1 s after the switch shows at 1.267 s. `inspect_seconds` counts from the press, so the montage then starts 1.17 s in, with its `blend_in` already over. In practice that is a late inspect with its opening cut off.

The online path has the same viewmodel rule. Its inspect start is client side (`apps/client/online_session.cpp:836-851`, `melee_inspect_start_ = gun_.tick * tick_seconds`), and the sim never gets `WeaponInput.inspect` there.

## Upstream rules

Equip age, `app/site/next/js/DXHU7cEs.js:109`:

```js
bb=(bz,bA)=>{const bB=bz['equipAt'];if(!b7||bB==null)return null;const bC=bz['seconds']-bB;if(!(bC>=0x0)||bC>=b7['length']||bA>=bB)return null;const bD=bz['melee'];return bD&&bD['length']>0x0&&bD[bD['length']-0x1]['at']>=bB?null:bC;}
```

Any newest melee event (attack, heavy or inspect) at or after `equipAt` ends the equip clip. A shot after `equipAt` does too (`bA>=bB`).

Interrupt blend, `DXHU7cEs.js:130` (`bG`): for alt fire, Headhunter ADS or Kuronami fire during equip, once `elapsed >= b7.spec.readySeconds`, the current equip pose is snapshotted (`bd(a9.bones,__aimEquipArms)`) and blended out over `adsTransitionSeconds ?? .15`.

Input gate, `app/site/next/js/OkAdunfX.js:948`:

```js
if(!Qs&&!de.abilitiesBlocked?.()&&!gc(Ye()).canFire&&t.phase.current==="running"&&!_(de.tick+1)&&!U(de.tick+1)){const he=Math.round(Sa*Co.lightIntervalSeconds),xa=Math.round(Sa*Co.heavyIntervalSeconds),...,Be=sn-Fn>=he&&sn-Zn>=xa;Ln>0&&Be?(...en.push({at:sn*ve,heavy:!0})):je.fire&&Be?(...en.push({at:sn*ve,heavy:!1,combo:ps})):gs&&Be&&!(window.__aimMeleeSkin==="kuronami"&&en[en.length-1]?.inspect===!0)&&en.push({at:sn*ve,heavy:!1,inspect:!0}),en.length>4&&en.shift()}
```

`U = F => O!==null && F-O < hl(Ye())` with `O = player.equipTick` and `hl` = equip lock in ticks (melee 0.6 s, Vandal 1 s, Phantom 1 s, Classic 0.75 s, Sheriff 1 s, Operator 1.5 s). `gs = se.takeInspectPresses() > 0` drains presses every frame, so upstream drops an inspect pressed during the lock.

Gun inspect, `DXHU7cEs.js:208-211`:

```js
if(__aimSingularity&&!bL&&bG===null&&!bA&&!(bz.adsBlend>0)&&!bz.fpGun?.alt){
   const event=bz.melee?.[bz.melee.length-1],elapsed=event?.inspect?bz.seconds-event.at:-1;
   if(elapsed>=0&&elapsed<(...inspect.duration)&&bC<event.at&&...){
    const weight=Math.min(1,elapsed/.2,(duration-elapsed)/.2);
```

`bL` reload playing, `bG` equip age, `bA` lockdown detain, `bC` last shot time.

## Cancel table

Rows are the action pressed, columns what is playing. "Cancels" means the new action replaces the old one from that frame.

### Melee

| Pressed | During equip (before ready) | During equip (after ready, clip still running) | During idle | During inspect | During attack or heavy |
|---|---|---|---|---|---|
| Inspect, upstream | Dropped | Cancels equip | Plays (needs light and heavy intervals elapsed) | Restarts, except Kuronami toggles off | Allowed once intervals elapsed, cancels swing |
| Inspect, ours today | Sim accepts, view waits for clip end | Sim accepts, view waits for clip end | Plays | Restarts | Allowed, sim checks intervals |
| Inspect, target | Cancels equip | Cancels equip | Plays | Restarts, Kuronami toggles | Same as upstream |
| Attack or heavy, upstream | Dropped | Cancels equip | Plays | Cancels inspect | Next combo after interval |
| Attack or heavy, ours today | Dropped (`melee_ready`) | Plays, `shot_since_equip` ends equip | Plays | Cancels inspect (`inspect_running`) | Next combo after interval |
| Attack or heavy, target | Unchanged | Unchanged | Unchanged | Unchanged | Unchanged |
| Switch weapon | Cancels | Cancels | Cancels | Cancels | Cancels |
| ADS (alt with no heavy) | n/a | n/a | n/a | Cancels inspect | n/a |

Target keeps commit a2eaaf5 (inspect during the lock), which Ryan asked for, and differs from upstream there on purpose.

### Guns

| Pressed | During equip | During idle | During inspect | During reload | During fire |
|---|---|---|---|---|---|
| Inspect, upstream | Dropped until the equip lock ends, then cancels the rest of the clip | Plays (listed skins only) | Restarts | Ignored (`bL`) | Needs the last shot before the press |
| Inspect, ours today | Never started (see `PRELUDE_INSPECT_SPEC.md`) | Never started | n/a | n/a | n/a |
| Inspect, target | Cancels equip once the equip lock ends (match upstream) | Plays | Restarts | Ignored | Plays, and the next shot cancels it |
| Fire | Cancels equip (`shot_since_equip`) | Plays | Cancels inspect | Blocked by sim | n/a |
| Reload | Wins (`reload` is first in the branch order) | Plays | Cancels inspect | n/a | Cancels fire |
| ADS | n/a | n/a | Cancels inspect | n/a | n/a |

## Fix plan

1. `viewmodel.cpp:1847-1849`: add

   ```cpp
   const bool action_since_equip = input.inspect_seconds >= 0 && input.inspect_seconds <= input.equip_seconds;
   ```

   and require `!action_since_equip` in `equip`. That ports `bb`. Melee attacks already end equip through `shot_since_equip`.
2. Blend out of the equip pose. When `equip` would be true without the new term, sample the equip clip at `input.equip_seconds` into `a` and `g` before the montage branch, then let `montage_weight` blend the montage over that pose. Without it, the arms jump from mid equip to idle plus montage on one frame. Upstream snaps there for melee; this goes past upstream on purpose.
3. Guns: the same term covers `clip_inspect` once the sessions start a gun inspect. Gate the gun press on the equip lock in the session, as upstream does (`U`), so a gun inspect during the lock is dropped and not deferred.
4. Online: no change beyond step 1. `melee_inspect_start_` already allows a press during a pending knife switch.
5. Tests in `apps/tests` (doctest): a viewmodel pose test with `equip_seconds = .3`, `inspect_seconds = .2` (pressed 0.1 s after the switch), Champions 2024 Blade pack. Assert the inspect montage weight is above 0 and the pose differs from the equip pose at `.3`. Keep the existing a2eaaf5 sim test.

## Unknown

- Whether Ryan wants the knife inspect to wait for the 0.6 s ready time like upstream. Commit a2eaaf5 says instant, so the target keeps that.
- The equip clip snapshot blend (step 2) needs a visual check in a capture. `--shot ascent 0 --viewmodel champions-2024-jade-sword --state inspect` does not exercise a mid equip cancel, so use a `--sequence` JSON with an equip event at 0 and an inspect at 0.1.
