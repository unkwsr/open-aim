# Match load and spawn audio

Found in the VALORANT 13.09 paks through the repo extractor and FModel's Wwise data.
The extractor reads `FModel/AppSettings.json`, mounts the game paks, and writes each event's WEM media. The clips below were converted with `vgmstream-cli` from `FModel/Output/.data`.

## Loading into a match

`Set_State_Music_Map_Load` is the loading-screen state event. It has no media of its own; the music bank `SB_Music_Arc1.bnk` supplies the track.

| Media id | Length | Role |
| --- | --- | --- |
| 814578534 | 42.947 s | Loading music bed |
| 535762357 | 8.842 s | Loading transition |
| 868516563 | 10.826 s | Shared transition, also used by the spawn state |

`UI_Transition_Screen` is a separate out-of-game screen transition and runs 8.054 s.

## First spawn

`Set_State_Music_Spawn_Into_Map` is the spawn state event. The 30.000 s clip starts at its loudest point and decays to near silence by 10 s, so its opening seconds are the best candidate for the sci-fi noise. The 10.826 s clip is the shared transition between the load and spawn states and is the second clip to audition.

| Media id | Length | Role |
| --- | --- | --- |
| 468014303 | 30.000 s | Spawn sound with an opening transient |
| 868516563 | 10.826 s | Shared load-to-spawn transition |

`Play_UI_hud_appear` runs 1.484 s as extracted, the event reports 2.734 s, and `Play_Rad_Barrier_Dissolve` runs 1.893 s. `Play_UI_CharacterSelect_LockIn` runs 2.529 s and `Play_UI_MatchFound_Sweetener` runs 4.125 s.

## Event paths

- `/Game/WwiseAudio/Events/Music/Music_Arc1_Events/Events_States/Set_State_Music_Map_Load`
- `/Game/WwiseAudio/Events/Music/Music_Arc1_Events/Events_States/Set_State_Music_Spawn_Into_Map`
- `/Game/WwiseAudio/Events/SFX/UI/Events_UI_OutofGame/MainMenu/UI_Transition_Screen`
- `/Game/WwiseAudio/Events/SFX/UI/Events_UI_InGame/InGame/Play_UI_hud_appear`
- `/Game/WwiseAudio/Events/SFX/Maps/Events_Map_Spawn_Barrier/Play_Rad_Barrier_Dissolve`
- `/Game/WwiseAudio/Events/SFX/UI/Events_UI_CharacterSelect/CharacterSelect/Play_UI_CharacterSelect_LockIn`
- `/Game/WwiseAudio/Events/SFX/UI/Events_UI_OutofGame/PlayScreen/Play_UI_MatchFound_Sweetener`

## Extracted clips

The converted WAVs are in `assets-local/media/audio/match-flow/`:

- `music-map-load-43s.wav`
- `music-map-load-8s.wav`
- `music-map-load-to-spawn-11s.wav`
- `music-spawn-into-map-30s.wav`
- `ui-transition-screen.wav`
- `ui-hud-appear.wav`
- `ui-spawn-barrier-dissolve.wav`
- `ui-character-lock-in.wav`

Re-extract with the repo extractor from `build/tmp/skin-extract/bin/Release/net10.0`:

```powershell
$env:AIMVAL_FMODEL = Join-Path (Get-Location) 'FModel'
.\Extract.exe sounds 'WwiseAudio/Events/(Music/Music_Arc1_Events/Events_States/(Set_State_Music_Map_Load|Set_State_Music_Spawn_Into_Map)|SFX/UI/Events_UI_OutofGame/MainMenu/UI_Transition_Screen|SFX/UI/Events_UI_InGame/InGame/Play_UI_hud_appear|SFX/Maps/Events_Map_Spawn_Barrier/Play_Rad_Barrier_Dissolve|SFX/UI/Events_UI_CharacterSelect/CharacterSelect/Play_UI_CharacterSelect_LockIn)\.uasset' <outdir>
```
