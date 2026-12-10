"""Kogitsune (Valorant "Yokai") dual-blade sounds from the game's Wwise events (FModel export) -> site/media/melee-kogitsune/.

usage: python tools/build-kogitsune-audio.py <FModel Exports/ShooterGame/Content> <vgmstream-cli.exe> <site dir> [<site dir> ...]

One WAV per action (equip, inspect, attack1-3, heavy), as fan-audio.js plays them. Cues are the Lv2 FXC slash events
(PlayOnStart, t=0) plus the Lv2 montage Aud notifies (FP_Core_Melee_Yokai_*_Lv2_Montage). Inside an event, different
media stems are layered and the _01/_02/_03 takes of one stem are Wwise random picks: attackN uses take N, the rest
take 1. Wwise volumes live in .bnk data FModel does not export, so the mix is unity gain, then one gain for the whole
pack matches the loudness of the app's melee-vct-2025 pack.
"""
import json, os, re, subprocess, sys, tempfile
import numpy as np, soundfile as sf

content, vgm, *sites = sys.argv[1:]
assert sites, __doc__
events_dir = os.path.join(content, 'WwiseAudio/Events/SFX/Weapons/Events_Melee/Events_Melee_Yokai/Events_Melee_Yokai_Lv1')
RATE = 48000

def media(event):
    """{stem: [wem paths by take]} for an event name like Slash_A_Lv2."""
    meta = json.load(open(os.path.join(events_dir, 'Play_Wp_Melee_Yokai_' + event + '.json')))[0]
    groups = {}
    for m in meta['EventCookedData']['EventLanguageMap'][0]['Value']['Media']:
        rel = m['DebugName'].replace('\\', '/')
        path = os.path.join(events_dir, os.path.dirname(rel), os.path.splitext(os.path.basename(rel))[0] + ' (SFX).wem')
        assert os.path.exists(path), path
        stem = re.sub(r'[ _]0?\d+$', '', os.path.splitext(os.path.basename(rel))[0])
        groups.setdefault(stem, []).append(path)
    return {k: sorted(v) for k, v in groups.items()}

cache = {}
def decode(path):
    if path not in cache:
        out = os.path.join(tempfile.gettempdir(), 'kogitsune-' + str(abs(hash(path))) + '.wav')
        subprocess.run([vgm, '-o', out, path], check=True, capture_output=True)
        data, rate = sf.read(out, always_2d=True)
        assert rate == RATE, (path, rate)
        cache[path] = data if data.shape[1] == 2 else np.repeat(data[:, :1], 2, axis=1)
    return cache[path]

def mix(cues, take=0):
    """cues: [(seconds, event)] -> stereo float array."""
    layers = []
    for at, event in cues:
        for stem, takes in media(event).items():
            layers.append((int(round(at * RATE)), decode(takes[take % len(takes)])))
    out = np.zeros((max(s + len(d) for s, d in layers), 2))
    for s, d in layers:
        out[s:s + len(d)] += d
    return out

ATTACKS = {1: ('A', 0.537, 0.556, 1.149), 2: ('B', 0.520, 0.606, 1.074), 3: ('C', 0.777, 0.824, 1.409)}
LV2 = {
    'equip': [(0.019, 'Equip_Lv1_Mvt'), (0.021, 'Equip_Ele'), (0.021, 'Equip_Ele_Music'), (0.482, 'Equip_Grab')],
    'inspect': [(0.023, 'Inspect_Mvt_B'), (0.052, 'Inspect_Ele_Music'), (0.506, 'Inspect_Mvt_C'),
                (3.100, 'Inspect_Mvt_D'), (3.468, 'Inspect_Grab_A')],
    'heavy': [(0, 'HeavySlash_Lv2'), (0.718, 'HeavySlashReturn_Ele_Music'), (0.806, 'HeavySlash_Return'),
              (1.470, 'HeavySlashReturn_Grab')],
    **{f'attack{n}': [(0, f'Slash_{k}_Lv2'), (music, 'SlashReturn_Ele_Music'), (ret, f'Slash_Return_{k}'),
                      (grab, f'SlashReturn_Grab_{k}')] for n, (k, music, ret, grab) in ATTACKS.items()},
}

rms = lambda a: float(np.sqrt(np.mean(np.square(a)))) if len(a) else 0.0
reference = None
for site in sites:
    ref = os.path.join(site, 'media/melee-vct-2025/attack1.wav')
    if os.path.exists(ref):
        reference = rms(sf.read(ref, always_2d=True)[0])
        break
assert reference, 'melee-vct-2025/attack1.wav not found for loudness matching'

pack = 'melee-kogitsune'
takes = {name: mix(cues, int(name[-1]) - 1 if name.startswith('attack') else 0) for name, cues in LV2.items()}
gain = reference / rms(takes['attack1'])
peak = max(np.abs(a).max() for a in takes.values()) * gain
if peak > 0.98:
    gain *= 0.98 / peak  # no clipping; quieter than the reference rather than distorted
for site in sites:
    out = os.path.join(site, 'media', pack)
    os.makedirs(out, exist_ok=True)
    for name, audio in takes.items():
        sf.write(os.path.join(out, name + '.wav'), audio * gain, RATE, subtype='PCM_16')
    json.dump({'actions': {name: 1 for name in takes}}, open(os.path.join(out, 'actions.json'), 'w'))
print(pack, f'gain {gain:.2f}', {n: f'{len(a) / RATE:.2f}s peak {np.abs(a).max() * gain:.2f}' for n, a in takes.items()})
