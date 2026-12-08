# Skin gaps spec

Two gaps in the skin set: the Champions 2024 Jade Sword shows a green bar in Collection, and many skins and default weapons miss action sounds. Research only, base 64c6cac. Upstream is openVaim at 91eb5be (`.upstream/open-aim` in the main checkout; built files under the installed content `content/91eb5be.../upstream/app/site`).

## C. Jade Sword collection icon

### Root cause (verified)

There is no icon file, so Collection draws the swatch fallback card.

- `game/screens/collection_catalog.cpp:41-58` (`add_skin`) looks for `aim-ui/collection/<weapon>--<id>.webp` and then `.png` through `FileLayers` up the directory tree. For the Jade Sword that is `aim-ui/collection/melee--champions-2024-jade-sword.(webp|png)`. Neither exists in the installed upstream content or in `assets-local/aim-ui/collection/`, which holds only the four `vandal--prelude-chaos-vandal-*.png`.
- `game/screens/screen_collection.cpp:131-144`: with an empty `image_asset` the preview becomes `col-fallback-card` with `<div class='col-swatch-bar ...' style='background-color:#318b53'>`. `#318b53` is the Jade swatch in `data/skins/registry.json`. That is the green bar. The tile thumbnail falls back the same way (`screen_collection.cpp:220-221`).

### Why the icon cannot come from VALORANT

The Jade Sword is Ryan's stand-in sword model on the Champions 2024 Blade animations (`docs/CHAMPIONS_2024_JADE_SPEC.md`). VALORANT has no display icon for it. The Prelude icons came from `Vandal_DemonStone_*_SideView_DisplayIcon.png` (`tools/skins/import-demonstone-vandal.cjs:72-88`), but no such file exists for this sword. The icon has to be rendered from the model.

### Sources

- Model and textures: `assets-local/_work/champions-2024-jade/sword.glb`, `.../textures/`, `.../jade.json`.
- Blender work: `C:/Users/Ryan/source/repos/Champions2024-Work/Champions2024_Yoru1P.blend`, with `tools/render_frames.py`, `tools/render_sword_textures.py` and `tools/s6_export_aimval.py`.
- Framing reference: `upstream/app/site/aim-ui/collection/melee--champions-2024-blade.webp` (VP8X WebP with alpha, 1200x520 like the other upstream melee icons; Kuronami is 1000x432).

### Fix plan

1. Add `tools/skins/render-jade-icon.py`, a Blender script run with `blender -b Champions2024_Yoru1P.blend -P tools/skins/render-jade-icon.py -- <out.png>`. Import `sword.glb` alone into an empty scene, apply the jade textures as `render_sword_textures.py` does, use an orthographic camera looking at the blade's side with the tip to the right, fit the blade to the frame with a 4 percent margin, transparent film, Eevee, 1200x520, RGBA PNG. Match the light angle of `melee--champions-2024-blade.webp` by eye.
2. Write the output to `assets-local/aim-ui/collection/melee--champions-2024-jade-sword.png`. It is a local asset like the Prelude icons and is never committed.
3. `tools/release/publish.mjs`:
   - Add `required.push('aim-ui/collection/melee--champions-2024-jade-sword.png')` next to the Jade entries at lines 120-123.
   - Widen the ship rule at line 144 to `/^(vandal--prelude-chaos-vandal-.*|melee--champions-2024-jade-sword)\.png$/`. Without it the publish fails at line 175 ("Every other local asset must be listed here").
4. Optional: add an `icon` step to `tools/skins/import-champions-2024-jade.cjs` that runs step 1 when Blender is on `PATH`, so a reimport rebuilds the icon.
5. Check: open Collection, Melee, Champions 2024 Jade Sword in a client on `--monitor secondary` and capture the tile and preview. Both must show the image, with no swatch bar.

### Unknown

- Which side and angle Ryan wants. The upstream blade icon is the reference, but the sword is a different model.

## D. Missing action sounds

### How sounds are chosen today

- Fire and kill: `engine/audio/src/bank.cpp:24-41`, table `skins[]` (port of `app/local-customization.js:31-73,91-157`), plus registry skins with an `audio` block (`add_local_skins`, `bank.cpp:451` onward).
- Equip (`Bank::play`, `bank.cpp:896-911`): registry `audio.actions.equip`, then the melee pack `media/<pack>/equip.wav`, then Headhunter, then the stock fallback `aim-audio/jett/equip-weapon.wav` from `data/audio/duel-cues.json` `fallback` (marked "provisional" there; upstream never plays it).
- Reload (`bank.cpp:912-937`): registry `audio.actions.reload` timeline, Prime Guardian, the Primordium timeline, then the stock fallback `media/prime-guardian/reload.wav`. So every default gun reloads with the Prime Guardian sound.
- Melee attack, heavy and inspect: `Bank::play_melee` (`bank.cpp:720-746`) from sim melee events in `apps/client/drill_audio.cpp:464-490`. Pack choice is `Bank::melee_pack` (`bank.cpp:620-650`), a port of `extPack` in `app/fan-audio.js:19-30`.
- Gun inspect: no cue. `Cue` has no `inspect`, and no session starts a gun inspect (`PRELUDE_INSPECT_SPEC.md`).
- Arcane Sheriff: `bank.cpp:405-421` loads `actions.equip` and `actions.reload` from `aim-audio/arcane/manifest.json`, but the manifest also has `actions.inspect`, which is not loaded.
- Primordium: `bank.cpp:423-435` loads only `reload` from `aim-audio/primordium-vandal/timelines.json`, which also has `equip` and `inspect`.

### Upstream sources not ported

1. **rifle-action-audio-v1**, `app/local-customization.js:196-230`. Each Vandal, Phantom and Operator skin, the defaults included, plays `media/<folder>/equip.wav` on equip and `media/<folder>/reload.wav` on reload at gain `.8`. Folder choice:

   ```js
   function rifleFolder(weapon){
     if(weapon==='phantom'){const s=window.__aimPhantomSkin||'';return s==='blastx-phantom'||s==='oni-phantom'||s==='helix-phantom-purple'?s:s.startsWith('recon-phantom')?'recon-phantom':'default-phantom';}
     if(weapon==='operator')return window.__aimOperatorSkin==='rogue-operator'?'rogue-operator':'default-operator';
     if(weapon!=='vandal')return null;
     const s=window.__aimVandalSkin||'';
     if(/^champions-vandal(?:-mvp)?$/.test(s))return null;
     for(const [prefix,folder] of [['rgx-vandal-','rgx-vandal-yellow'],['gaia-vandal-','gaia-vandal-orange'],['primordium-vandal','primordium-vandal'],['kuronami-vandal-','kuronami-vandal-white'],...])if(s.startsWith(prefix))return folder;
     return ['vct-2025-vandal','singularity-vandal','prelude-vandal'].includes(s)?s:'default-vandal';
   }
   ```

   A reload that ends before `RIFLE_RELOAD_TIME[weapon] * .94` (Vandal and Phantom 2.5 s, Operator 3.7 s) stops its sound. A new equip stops both.
2. **champions-2021-audio**, `app/site/local/champions-2021-audio.mjs`: Champions Vandal `equip.wav`, `reload.wav`, `inspect.wav` and `inspect-music.wav` in `media/champions-vandal/`. Inspect stops on reload, ADS, or an equip younger than 1.65 s.
3. **primordium-audio**, `app/site/local/primordium-audio.mjs:32-38`: inspect from `timelines.json`, stopped by a shot, reload or Jett ability:

   ```js
   if(event?.inspect&&event.at!==inspectAt&&state.reloadSince==null&&(!shot||shot.at<event.at)){
    inspectAt=event.at;const elapsed=state.seconds-event.at;if(elapsed>=0&&elapsed<5)play('inspect',elapsed);
   }
   ```

4. **arcane-sheriff**, `app/site/aim-audio/arcane-sheriff.mjs`: `actions.inspect` rows of the manifest.
5. **Legacy melee packs**, `app/fan-audio.js:4-9,45-70`: Black Market Butterfly (`media/blackmarket-butterfly/`: equip, inspect, attack1, attack1-recovery after attack1 ends, attack2-rightclick for heavy), and the Half-Life Crowbar, which uses the `prime-axe` legacy pack (`choice = __aimMeleeSkin==='half-life-crowbar' ? 'prime-axe' : ...`). Our `melee_pack` returns empty for both, so they are silent.

### Online gap

Duels never set `WeaponInput.inspect` (`apps/client/online_session.cpp:836-851` keeps the knife inspect client side), so `DrillAudio::step` never sees an inspect event. Knife inspect is silent in Duels for every melee skin.

### Audio table

Cells: **Up** means upstream plays it, **Ours** means we play it, **Stock** means our provisional fallback plays instead, **None** means silent. The source is the upstream file to port, or the extraction for AimVal-only skins.

#### Guns

| Weapon, skin | Equip | Reload | Inspect | Fire | Kill | Source to port |
|---|---|---|---|---|---|---|
| Vandal, default | Up, Ours Stock | Up, Ours Stock | None | Up, Ours | Up, Ours | `media/default-vandal/equip.wav`, `reload.wav` |
| Vandal, Champions 2021 | Up, Ours Stock | Up, Ours Stock | Up (plus music), Ours None | Up, Ours | Up, Ours | `media/champions-vandal/` via `champions-2021-audio.mjs` |
| Vandal, RGX 11z Pro (2 variants) | Up, Ours Stock | Up, Ours Stock | None | Up, Ours | Up, Ours | `media/rgx-vandal-yellow/` |
| Vandal, Gaia's Vengeance (3) | Up, Ours Stock | Up, Ours Stock | None | Up, Ours | Up, Ours | `media/gaia-vandal-orange/` |
| Vandal, Primordium (2) | Up, Ours Stock | Up, Ours | Up, Ours None | Up, Ours | Up, Ours | equip `media/primordium-vandal/equip.wav`; inspect `aim-audio/primordium-vandal/timelines.json` `inspect` |
| Vandal, Kuronami (4) | Up, Ours Stock | Up, Ours Stock | None (upstream plays a gun inspect animation, no sound) | Up, Ours | Up, Ours | `media/kuronami-vandal-white/` |
| Vandal, Prelude to Chaos (4, AimVal only) | Ours (registry) | Ours (registry timeline) | None | Ours | Ours | inspect: `FP_Core_AK_DemonStone_Inspect_Montage` notifies, see `PRELUDE_INSPECT_SPEC.md` |
| Phantom, default | Up, Ours Stock | Up, Ours Stock | None | Up, Ours | Up, Ours | `media/default-phantom/` |
| Phantom, BlastX | Up, Ours Stock | Up, Ours Stock | None | Up, Ours | Up, Ours | `media/blastx-phantom/` |
| Phantom, Recon (2) | Up, Ours Stock | Up, Ours Stock | None | Up, Ours (base fire) | Up, Ours | `media/recon-phantom/` |
| Phantom, Helix purple | Up, Ours Stock | Up, Ours Stock | None | Up, Ours | Up, Ours | `media/helix-phantom-purple/` |
| Sheriff, default | Stock both | Stock both | None | Up, Ours | Up, Ours | none upstream |
| Sheriff, Singularity | Stock both | Stock both | None | Up, Ours | Up, Ours | none upstream |
| Sheriff, Arcane | Up, Ours | Up, Ours | Up, Ours None | Up, Ours | Up, Ours | `aim-audio/arcane/manifest.json` `actions.inspect` |
| Guardian, default | Stock both | Stock both | None | Up, Ours | Up, Ours | none upstream |
| Guardian, Prime | Stock both | Up, Ours | None | Up, Ours | Up, Ours | done |
| Operator, default | Up, Ours Stock | Up, Ours Stock | None | Up, Ours | Up, Ours | `media/default-operator/` |
| Operator, Rogue | Up, Ours Stock | Up, Ours Stock | None | Up, Ours | Up, Ours | `media/rogue-operator/` |
| Ghost, default | Stock both | Stock both | None | Up, Ours | Up, Ours | none upstream |
| Ghost, Smite | Stock both | Stock both | None | Up, Ours (base fire) | Up, Ours (default kills) | none upstream |

"Stock both" means upstream has no clip and we play the provisional Jett equip or Prime Guardian reload. Upstream is silent there, so the honest port is to play nothing, or to extract the real stock sounds. `duel-cues.json` already marks the fallback as provisional.

#### Melee

Every pack below has `equip.wav`, `attack1..N.wav` and `heavy.wav` in `media/<pack>/`. Inspect is listed per pack.

| Skin | Pack | Equip | Attacks | Heavy | Inspect, drill | Inspect, Duel |
|---|---|---|---|---|---|---|
| Tactical Knife (default) | `melee-tactical` | Both | Both | Both | No clip in pack | No clip in pack |
| Black Market Butterfly | legacy `blackmarket-butterfly` | Up, Ours None | Up, Ours None | Up, Ours None | Up, Ours None | Up, Ours None |
| Prime Axe | `melee-prime-axe` | Both | Both | Both | No clip in pack | No clip in pack |
| Soulstrife Scythe | `melee-soulstrife` | Both | Both | Both | Both | Up, Ours None |
| Kuronami no Yaiba | `melee-kuronami` | Both | Both | Both | Both | Up, Ours None |
| Xenohunter Knife | `melee-xenohunter` | Both | Both | Both | Both | Up, Ours None |
| Champions 2024 Blade | `melee-champions-2024` | Both | Both | Both | Both | Up, Ours None |
| Champions 2024 Jade Sword (AimVal only) | `melee-champions-2024` | Ours | Ours | Ours | Ours | None |
| Half-Life Crowbar | legacy `prime-axe` | Up, Ours None | Up, Ours None | Up, Ours None | No clip | No clip |
| Champions 2021 Karambit (2) | `melee-champions-2021` | Both | Both | Both | Both | Up, Ours None |
| VCT 2026 Sigil (10) | `melee-vct-2026` | Both | Both (5) | Both | Both | Up, Ours None |
| Kuronami Naru-Kami (4) | `melee-naru-kami` | Both | Both, plus kunai | Both | Both, plus kunai and transforms | Up, Ours None |

### Fix plan

1. **Rifle actions.** Port `rifleFolder` as `Bank::rifle_folder(weapon, skin)` and add an equip and reload step before the stock fallback in `Bank::play` (`bank.cpp:896-937`): `media/<folder>/equip.wav` and `reload.wav` at gain `.8`, the reload skipped for `primordium-vandal`. Stop the reload voice when a reload ends before 94 percent of the weapon's reload time. Registry actions (Prelude) keep priority. Add the paths to `refs` near `bank.cpp:524-526` so preload and pack checks see them.
2. **Inspect cue.** Add `Cue::inspect`. Sessions emit it when a gun inspect starts (`PRELUDE_INSPECT_SPEC.md` step 2). `Bank::play` routes it to Champions 2021 (`media/champions-vandal/inspect.wav`, plus `inspect-music.wav`), Primordium (timeline `inspect`), Arcane (manifest `actions.inspect`) and registry `audio.actions.inspect`. Stop it with the cancel rules in `ANIM_CANCEL_SPEC.md` (shot, reload, ADS, switch).
3. **Champions 2021 Vandal equip and reload.** `media/champions-vandal/equip.wav` and `reload.wav`, as in `champions-2021-audio.mjs`.
4. **Legacy melee packs.** Map `blackmarket-butterfly` and `orange-butterfly` to the legacy Butterfly pack and `half-life-crowbar` to `prime-axe` in `Bank::melee_pack` or a sibling `legacy_melee_pack`. Port the Butterfly recovery cue: `attack1-recovery.wav` starts when `attack1.wav` ends (fallback `.58` s).
5. **Duel knife inspect sound.** Call `audio->bank().play_melee(..., inspect = true, ...)` from `OnlineSession` at the frame `melee_inspect_start_` is set (`online_session.cpp:849`), or route the online inspect through the sim so `DrillAudio::step` sees it.
6. **Stock fallback.** Ryan decides between upstream silence for Sheriff, Guardian and Ghost and real extracted stock sounds. Until then, keep the provisional clips but drop them for weapons that gain a real clip in step 1.
7. **Tests.** For each row marked "Up, Ours Stock" or "Up, Ours None", a doctest that `Bank::play` (with `preload = true` and a resolver over the installed content) resolves the upstream path from the Source column.

### Unknown

- Whether upstream content ships `media/<folder>/equip.wav` for every Recon, RGX and Gaia variant or only the folders listed. The table follows `rifleFolder`, which maps all variants to one folder.
- Upstream inspect sound for Kuronami Vandal: the press code in `OkAdunfX.js:948` starts the animation, and `rifle-action-audio-v1` has no inspect. Kuronami Vandal inspect stays silent upstream too, as far as these files show.
- Gains in our Bank versus upstream for melee: `play_melee` uses `.8` on `VoiceGroup::action`, which `Mixer::channel_gain` drops a further 6 dB (`mixer.cpp:44-49`). Upstream connects melee actions at `.8` to its own output without that cut. Check by ear before changing it.
