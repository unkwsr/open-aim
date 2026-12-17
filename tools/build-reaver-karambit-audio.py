"""Reaver Karambit melee sounds from the game's Wwise events (FModel export) -> site/media/melee-reaver-karambit{,-lv1}/.

usage: python tools/build-reaver-karambit-audio.py <FModel Exports/ShooterGame/Content> <vgmstream-cli.exe> <site dir> [<site dir> ...]

One WAV per action (equip, inspect, attack1-3, heavy), as fan-audio.js plays them. Events are placed at the Lv2 montage
notify / FXC times. Inside an event, different media stems are layered and the _01/_02/_03 takes of one stem are
Wwise random picks: attackN uses take N, the rest take 1. Wwise volumes live in .bnk data FModel does not export, so the
mix is unity gain, then one gain for the whole pack matches the loudness of the app's melee-vct-2025 pack.
"""
import json, os, re, subprocess, sys, tempfile
import numpy as np, soundfile as sf

content, vgm, *sites = sys.argv[1:]
assert sites, __doc__
events_dir = os.path.join(content, 'WwiseAudio/Events/SFX/Weapons/Events_Melee')
RATE = 48000

def media(event):
    """{stem: [wem paths by take]} for an event name like Soul2_Slash or Karambit_Attack_1_Return."""
    folder = 'Events_Melee_' + event.split('_')[0]
    meta = json.load(open(os.path.join(events_dir, folder, 'Play_Wp_Melee_' + event + '.json')))[0]
    groups = {}
    for m in meta['EventCookedData']['EventLanguageMap'][0]['Value']['Media']:
        rel = m['DebugName'].replace('\\', '/')
        path = os.path.join(events_dir, folder, os.path.dirname(rel), os.path.splitext(os.path.basename(rel))[0] + ' (SFX).wem')
        assert os.path.exists(path), path
        stem = re.sub(r'[ _]0?\d+$', '', os.path.splitext(os.path.basename(rel))[0])
        groups.setdefault(stem, []).append(path)
    return {k: sorted(v) for k, v in groups.items()}

cache = {}
def decode(path):
    if path not in cache:
        out = os.path.join(tempfile.gettempdir(), 'reaver-' + str(abs(hash(path))) + '.wav')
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

# Lv2: Soul2 FXCs (slash at the attack's start) + montage notifies (FP_Core_Melee_Karambit_Soul2_*_Montage_Lv2).
RETURN = {1: 1.160, 2: 0.965, 3: 0.935}
LV2 = {
    'equip': [(0.001, 'Soul2_Equip_Ele_A')],
    'inspect': [(0.067, 'Soul2_Inspect_Ele_A'), (0.439, 'Soul2_Inspect_Ele_B'), (0.837, 'Soul2_Inspect_Ele_C'),
                (1.156, 'Soul2_Inspect_Ele_D'), (1.567, 'Soul2_Inspect_Ele_E'), (2.030, 'Soul2_Inspect_Whoosh')],
    'heavy': [(0, 'Soul2_Heavy_Slash'), (0.500, 'Soul2_Heavy_Slash_2_1P'), (1.069, 'Karambit_Attack_3_Return'), (1.069, 'Soul2_Attack_Return_Ele_A')],
    **{f'attack{n}': [(0, 'Soul2_Slash'), (t, f'Karambit_Attack_{n}_Return'), (t, 'Soul2_Attack_Return_Ele_A')] for n, t in RETURN.items()},
}
# Lv1: the base karambit set plus the Lv1 heavy (FXC_..._Attack_Alt_Lv1 + Alt montage Lv1).
LV1 = {
    'equip': [(0, 'Karambit_Equip')],
    'inspect': [(0.067, 'Karambit_Inspect_A')],
    'heavy': [(0, 'Soul2_Heavy_Slash_Lv1'), (0.500, 'Soul2_Heavy_Slash_Flip_Lv1'), (1.069, 'Karambit_Attack_3_Return')],
    **{f'attack{n}': [(0, 'Karambit_Slash'), (t, f'Karambit_Attack_{n}_Return')] for n, t in RETURN.items()},
}

rms = lambda a: float(np.sqrt(np.mean(np.square(a)))) if len(a) else 0.0
reference = None
for site in sites:
    ref = os.path.join(site, 'media/melee-vct-2025/attack1.wav')
    if os.path.exists(ref):
        reference = rms(sf.read(ref, always_2d=True)[0])
        break
assert reference, 'melee-vct-2025/attack1.wav not found for loudness matching'

for pack, actions in (('melee-reaver-karambit', LV2), ('melee-reaver-karambit-lv1', LV1)):
    takes = {name: mix(cues, int(name[-1]) - 1 if name.startswith('attack') else 0) for name, cues in actions.items()}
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
