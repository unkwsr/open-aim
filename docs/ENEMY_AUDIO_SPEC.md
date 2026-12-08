# Enemy audio spec

Ryan reports that enemy audio sounds muffled and not like VALORANT. Research only, base 64c6cac. Upstream is openVaim at 91eb5be (`.upstream/open-aim` in the main checkout).

## Signal path today

| Step | Ours | Upstream |
|---|---|---|
| Trigger, drill | `DrillAudio::step(const DrillRound&)` in `apps/client/drill_audio.cpp:500-577` calls `enemy_fire(weapon, shot.origin, shot.direction, false, true)` | `playEnemyFire(t, n)` in `app/site/next/js/OkAdunfX.js:72` |
| Trigger, Duel | `OnlineSession` event loop, `apps/client/online_session.cpp:1167-1185`, calls `audio->enemy_fire(weapon, point, direction, occluded)` with `drill = false` (default in `apps/client/drill_audio.hpp:32-33`) | Same `playEnemyFire` |
| Gain curve | `Bank::spatial_mix`, `engine/audio/src/bank.cpp` (search `SpatialMix Bank::spatial_mix`). Drill: `1/(1+d/14)`. Duel: linear `1 - d/90` from `data/audio/duel-cues.json` `range_m.enemy` | `jp=e=>Xp/(1+Math.max(0,e)/Yp)` with `Xp=.7`, `Yp=14`, for every mode |
| Clip gain | `.5f * .7f` (`bank.cpp:947`) | `zl(...)` gain node `.5` (`Dc2Dm9E6.js:2`), times `jp` |
| Clip for Vandal | `base_fire` first: `media/vandal.rgT5EY0P.ogg`. `aim-audio/default-weapons/vandal.ogg` only if that fails (`bank.cpp:962-967`) | `aim-audio/default-weapons/vandal.ogg` first, base clip only for other weapons |
| Placement | miniaudio 0.11.23 spatializer: `ma_sound_set_position` plus `ma_sound_set_rolloff(sound, 0)` (`engine/audio/src/mixer.cpp:184-192`) | Not spatialized. Gain node connects straight to `s.master` |
| Voice group | `VoiceGroup::general`, channel gain = effects volume (`mixer.cpp:44-49`) | `master` |

Upstream quote, `OkAdunfX.js:72`:

```js
playEnemyFire(t,n=null){const s=this.ensure();...o.gain.setValueAtTime(jp(t),a),o.connect(s.master),__aimWarmBotWeapon(...),(__aimPlayBotWeapon(s.context,o,n??"vandal",a)||xl(s.context,o,z0(n??"vandal"),a))...}
```

Upstream quote, `Dc2Dm9E6.js:3-11`:

```js
__aimBotVandalUrl='/aim-audio/default-weapons/vandal.ogg';
function __aimPlayBotWeapon(context,destination,weapon,time){
 return weapon==='vandal'?zl(context,destination,__aimBotVandalUrl,time):cb(context,destination,weapon,time);
}
```

`zl` (`Dc2Dm9E6.js:2`): one buffer source, `playbackRate = 1 + (Math.random() - 0.5) * kf`, gain `0.5`, no filter.

Upstream HRTF `PannerNode`s (`panningModel="HRTF"`, `distanceModel="linear"`, `rolloffFactor=0`) exist only for thrown ability sounds (`Kp`) and `playBotSteps`. Enemy gunfire never goes through a panner.

## Findings

1. **Wrong Vandal clip (verified).** Ours plays `media/vandal.rgT5EY0P.ogg` for an enemy Vandal because `base_fire` is tried before `vandal_fallback`. Upstream plays `aim-audio/default-weapons/vandal.ogg` for bot Vandals. The files differ. Ogg headers read with a Node script on the installed content `91eb5be.../packs/audio/media/vandal.rgT5EY0P.ogg` and `.../upstream/app/site/aim-audio/default-weapons/vandal.ogg`: both mono 48 kHz, but the base clip is 0.27 s at 110 kbps nominal and the bot clip is 0.60 s at 86 kbps. Our enemy Vandal is the short dry player clip, without the 0.33 s tail that the bot clip has. The Vandal is the default enemy weapon in drills and Duels, so this covers most enemy shots.
2. **Panning that upstream does not do (verified in code, effect on timbre is a hypothesis).** Our enemy shot is a mono clip placed by the miniaudio spatializer. miniaudio 0.11.23 defaults (`miniaudio.h:51988-52001`, `ma_spatializer_config_init`): `minSpatializationChannelGain = 0.2f`, `directionalAttenuationFactor = 1`, `dopplerFactor = 1`. A shot to the side leaves one ear at 20 percent gain. That is plain amplitude panning with no HRTF, so a side or rear source loses level in one ear and has no front or back cue. Upstream plays the same clip centered in both ears. Whether this is what Ryan hears as "muffled" must be checked by ear (A/B below).
3. **Duel distance curve differs (verified).** The Duel path uses the linear 90 m range. At 20 m ours is `.35 * (1 - 20/90) = .272`, upstream `.35 / (1 + 20/14) = .144`. Near the shooter, both are about `.35`. Duel shots at mid range are about 1.9 times louder than upstream relative to close shots. This changes the balance but does not muffle.
4. **No filters anywhere.** No low-pass or occlusion filter runs: `occlusion_enabled` is false in `data/audio/duel-cues.json`, and `Mixer::play` applies none. A filter does not cause the muffling.
5. **Local voice groups are at -6 dB.** `channel_gain` applies `.501187` to `local_player` and `action` (`mixer.cpp:44-49`). Enemy fire is `general` at full gain, so the issue is not that the enemy is quieter than our own gun.

## Fix plan

1. In `Bank::play`, for `cue == Cue::enemy && weapon == "vandal"`, emit `vandal_fallback` first, then fall back to `base_fire`. Mirror `__aimPlayBotWeapon`. Keep gain `.5 * .7` and the `.97` to `1.03` pitch jitter. Also add the bot clip to `refs` if it is missing (`bank.cpp:524-526` already inserts it).
2. Add a `duel-cues.json` flag `enemy_fire_spatial` (default false, to match upstream). When false, call `mixer.play` with no position for `Cue::enemy` (the `MA_SOUND_FLAG_NO_SPATIALIZATION` path in `mixer.cpp:166-168`) and keep the gain from `spatial_mix`. When true, keep today's path but set `ma_sound_set_min_spatialization_channel_gain(sound, .5f)` or higher, so a side shot never drops one ear to 20 percent.
3. Make the Duel use the drill curve: pass `drill = true` from `online_session.cpp:1172`, or rename the flag to `upstream_curve` and set it for both callers. Upstream uses one curve for both.
4. Tests: in `apps/tests`, assert `Bank::play` resolves `aim-audio/default-weapons/vandal.ogg` for `Cue::enemy`, `vandal`, and that `spatial_mix(Cue::enemy, ...)` at 20 m gives `1/(1+20/14)` for both callers. The clip gain `.5 * .7` then matches upstream `.5 * jp(d)`.

## A/B check before the fix

Run each in a drill with `AIMVAL_AUDIO_TRACE=1` (`drill_audio.cpp:25-26`), which logs `enemy-fire weapon=... gain=...` and the `remote enemy` line per shot. Launch with `node tools/game-guard.mjs` first and `--monitor secondary`, and stop the client by exact PID.

1. Swap only the clip (step 1). If Ryan hears the difference, finding 1 is the main cause.
2. Disable only spatialization (step 2). If the side and rear shots stop sounding thin, finding 2 contributes.
3. Record both by loopback in the same spot with the bot at 10 m to the side, and compare the spectra.

## Unknown

- Ryan's ears decide whether "muffled" means the missing tail (finding 1) or the side panning (finding 2). The code checks cannot separate them.
- Remote footsteps, reload and equip go through `positioned` with the same spatializer. Upstream uses HRTF panners for bot steps, which we do not have. This spec does not cover them.
