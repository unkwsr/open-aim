"""Prime//2.0 Karambit melee sounds from the game's Wwise events (FModel export) -> site/media/melee-prime-karambit{,-lv1}/.

usage: python tools/build-prime-karambit-audio.py <FModel Exports/ShooterGame/Content> <vgmstream-cli.exe> <site dir> [<site dir> ...]

Same method as tools/build-reaver-karambit-audio.py. Cues: FXC Comp_FXC_AudioBasic events fire at the action's start
(slash, heavy, equip); the rest are the HypeBeast2 montage notifies (Lv2 equip Ele A at 0.439 s, inspect Mvt/Ele).
Different stems in one event are layered; _01/_02/_03 takes are random picks, attackN uses take N.
"""
import json, os, re, subprocess, sys, tempfile
import numpy as np, soundfile as sf

content, vgm, *sites = sys.argv[1:]
assert sites, __doc__
folder = os.path.join(content, 'WwiseAudio/Events/SFX/Weapons/Events_Melee/Events_Melee_HypeBeast2')
RATE = 48000

def media(event):
    """{stem: [wem paths by take]} for an event suffix like Slash or Lv1_Equip_1P."""
    meta = json.load(open(os.path.join(folder, 'Play_Wp_Knife_HypeBeast2_' + event + '.json')))[0]
    groups = {}
    for m in meta['EventCookedData']['EventLanguageMap'][0]['Value']['Media']:
        rel = m['DebugName'].replace('\\', '/')
        path = os.path.join(folder, os.path.dirname(rel), os.path.splitext(os.path.basename(rel))[0] + ' (SFX).wem')
        assert os.path.exists(path), path
        stem = re.sub(r'[ _]0?\d+$', '', os.path.splitext(os.path.basename(rel))[0])
        groups.setdefault(stem, []).append(path)
    return {k: sorted(v) for k, v in groups.items()}

cache = {}
def decode(path):
    if path not in cache:
        out = os.path.join(tempfile.gettempdir(), 'prime-karambit-' + str(abs(hash(path))) + '.wav')
        subprocess.run([vgm, '-o', out, path], check=True, capture_output=True)
        data, rate = sf.read(out, always_2d=True)
        assert rate == RATE, (path, rate)
        cache[path] = data if data.shape[1] == 2 else np.repeat(data[:, :1], 2, axis=1)
    return cache[path]

def mix(cues, take=0):
    layers = [(int(round(at * RATE)), decode(takes[take % len(takes)]))
              for at, event in cues for takes in media(event).values()]
    out = np.zeros((max(s + len(d) for s, d in layers), 2))
    for s, d in layers:
        out[s:s + len(d)] += d
    return out

INSPECT_MVT = [(0.028, 'Inspect_Mvt_A_1P'), (0.866, 'Inspect_Mvt_B_1P'), (1.704, 'Inspect_Mvt_C_1P'), (2.982, 'Inspect_Mvt_D_1P')]
LV2 = {
    'equip': [(0, 'Equip_1P'), (0.439, 'Inspect_Ele_A_1P')],
    'inspect': sorted(INSPECT_MVT + [(0.035, 'Inspect_Ele_A_1P'), (1.711, 'Inspect_Ele_B_1P'), (2.968, 'Inspect_Ele_C_1P')]),
    'heavy': [(0, 'Heavy_Slash')],
    **{f'attack{n}': [(0, 'Slash')] for n in (1, 2, 3)},
}
LV1 = {
    'equip': [(0, 'Lv1_Equip_1P')],
    'inspect': INSPECT_MVT,
    'heavy': [(0, 'Lv1_Heavy_Slash')],
    **{f'attack{n}': [(0, 'Lv1_Slash')] for n in (1, 2, 3)},
}

rms = lambda a: float(np.sqrt(np.mean(np.square(a)))) if len(a) else 0.0
reference = None
for site in sites:
    ref = os.path.join(site, 'media/melee-vct-2025/attack1.wav')
    if os.path.exists(ref):
        reference = rms(sf.read(ref, always_2d=True)[0])
        break
assert reference, 'melee-vct-2025/attack1.wav not found for loudness matching'

for pack, actions in (('melee-prime-karambit', LV2), ('melee-prime-karambit-lv1', LV1)):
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
