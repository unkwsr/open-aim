"""Ayakashi Phantom sounds and kill pictures from the game's files (FModel export) -> site/media/ayakashi-phantom/.

usage: python tools/build-ayakashi-phantom-media.py <FModel Exports/ShooterGame/Content> <vgmstream-cli.exe> <site dir> [<site dir> ...]

Writes, as local-customization.js plays them:
  equip.wav reload.wav inspect.wav  Lv3 event cues placed at the FP Lv3 montage notify times (Lv1 movement events where Lv3 has none)
  fire1-5.wav                       Play_Wp_Carbine_Yokai_Fire, first-person layers, take N of each Wwise random set
  finisher.wav                      Play_Wp_Finisher_Yokai's one-shot (its 55-75 s ambience loops are left out)
  kill1-5.wav                       Play_UI_KillBanner_Yokai_1-5 (KillBannerData_Yokai Sound_Kill..Sound_PentaKill)
  kill1-5{,-red,-pink,-blue}.png    the kill banner (frame, chroma emblem, Yokai_KB_Anim_N tails) at its widget layout
and site/aim-ui/collection/phantom--ayakashi-phantom{,-red,-pink,-blue}.webp from the game's side-view display icons,
fitted like the Mystbloom cards (1200x520, 1110 px wide). The icons are only 512 px wide, so the cards are upscaled.
Wwise volumes live in .bnk data FModel does not export, so layers mix at unity gain, then one gain per group matches the
loudness of the installed Mystbloom Phantom pack.
"""
import json, os, re, subprocess, sys, tempfile
import numpy as np, soundfile as sf
from PIL import Image

content, vgm, *sites = sys.argv[1:]
assert sites, __doc__
RATE = 48000
EVENTS = os.path.join(content, 'WwiseAudio/Events/SFX')
RE_DIR = os.path.join(EVENTS, 'Weapons/Events_Guns_RE/Yokai_RE/Yokai_Carbine_RE')
FIRE_DIR = os.path.join(EVENTS, 'Weapons/Events_Guns_Firing/Yokai/Carbine_Yokai')
KILL_DIR = os.path.join(EVENTS, 'UI/Events_UI_KillBanner/UI_KillBanner_Yokai')
FINISHER = os.path.join(EVENTS, 'Weapons/Events_Guns_Finisher/Events_Guns_Yokai_Finisher/Weapons/_Guns_Finisher/Yokai/Wp_Finisher_Yokai_01 (SFX).wem')
BANNER = os.path.join(content, 'UI/InGame/KillBanner/Yokai')

def media(folder, event):
    """[(stem, [wem paths by take])] for one exported AkAudioEvent json."""
    meta = json.load(open(os.path.join(folder, 'Play_' + event + '.json')))[0]
    groups = {}
    for m in meta['EventCookedData']['EventLanguageMap'][0]['Value']['Media']:
        rel = m['DebugName'].replace('\\', '/')
        name = os.path.splitext(os.path.basename(rel))[0]
        path = os.path.join(folder, os.path.dirname(rel), name + ' (SFX).wem')
        assert os.path.exists(path), path
        if '_Rmix_' in name:
            continue  # shortcut: a remix take of another stem in the same event, assumed to be a Wwise alternative, not a layer
        groups.setdefault(re.sub(r'[ _]0?\d+(_\d{4}_\d\d_\d\db?)?$', '', name), []).append(path)
    return {k: sorted(v) for k, v in groups.items()}

def re_event(name):
    for lv in ('Yokai_Carbine_Lv3', 'Yokai_Carbine_Lv1'):
        if os.path.exists(os.path.join(RE_DIR, lv, 'Play_Wp_Carbine_Yokai_' + name + '.json')):
            return media(os.path.join(RE_DIR, lv), 'Wp_Carbine_Yokai_' + name)
    raise FileNotFoundError(name)

cache = {}
def decode(path):
    if path not in cache:
        out = os.path.join(tempfile.gettempdir(), 'ayakashi-' + str(abs(hash(path))) + '.wav')
        subprocess.run([vgm, '-o', out, path], check=True, capture_output=True)
        data, rate = sf.read(out, always_2d=True)
        if rate != RATE:  # a few intro takes are 44.1 kHz; linear resampling is fine for these short effects
            t = np.arange(round(len(data) * RATE / rate)) * rate / RATE
            data = np.stack([np.interp(t, np.arange(len(data)), c) for c in data.T], axis=1)
        cache[path] = data if data.shape[1] == 2 else np.repeat(data[:, :1], 2, axis=1)
    return cache[path]

def mix(layers):
    """layers: [(seconds, wem path)] -> stereo float array."""
    placed = [(int(round(at * RATE)), decode(p)) for at, p in layers]
    out = np.zeros((max(s + len(d) for s, d in placed), 2))
    for s, d in placed:
        out[s:s + len(d)] += d
    return out

def cues(seq, take=0):
    return mix([(at, takes[take % len(takes)]) for at, name in seq for takes in re_event(name).values()])

# FP_Carbine_Yokai_{Equip,Reload,Inspect}_Montage_Lv3 sound notifies; Inspect_Ele_Pad comes from FXC_Yokai_Inspect_Base.
EQUIP = [(0.000, 'Equip_Ele_B'), (0.019, 'Equip_Mvt_A_FP'), (0.025, 'Equip_Ele_A'), (0.455, 'Chg_Hnd_Back_Lv3_FP'),
         (0.713, 'Equip_Mvt_Grab_FP')]
RELOAD = [(0.039, 'Reload_Mvt_A_FP'), (0.138, 'Reload_Ele_D'), (0.198, 'Reload_Ele_A'), (0.200, 'Reload_Mvt_B_Lv3_FP'),
          (0.208, 'Reload_Mvt_B_FP'), (0.694, 'Reload_Grab_Lv3'), (1.116, 'Reload_Ele_B'), (1.210, 'Reload_Ele_E'),
          (1.414, 'Reload_Lock_Lv3'), (1.631, 'Reload_Mvt_C_Lv3_FP'), (1.639, 'Reload_Ele_C'), (2.239, 'Reload_Mvt_Grab_FP')]
INSPECT = [(0.000, 'Inspect_Ele_Pad'), (0.017, 'Inspect_Ele_Intro'), (0.150, 'Inspect_Mvt_A_FP'), (0.657, 'Inspect_Ele_Pre'),
           (0.907, 'Inspect_Mvt_B_Lv3_FP'), (0.972, 'Inspect_Ele_Loop')]

# Inspect_Ele_Pad is a long looping bed (about a minute) that Valorant stops when the inspect ends; the app plays the
# inspect once (intro + one loop, as import-ayakashi-phantom.cjs bakes it), so the bed fades out at its end.
INSPECT_SECONDS = 7.017
def fade_after(audio, seconds, fade=0.4):
    end = int(round(seconds * RATE))
    audio = audio[:end + int(fade * RATE)].copy()
    audio[end:] *= np.linspace(1, 0, len(audio) - end)[:, None]
    return audio

# The fire event also carries third-person / distance layers (Sil_Fire_TP_*, NonPlayer_Far_*) and the stock carbine mech;
# the first-person shot is the Yokai set plus the LFE thump.
FIRST_PERSON = re.compile(r'Wp_Carbine_Yokai_Fire_|Yokai_Musical_Tone|Sil_Fire_LFE')
fire_sets = {k: v for k, v in media(FIRE_DIR, 'Wp_Carbine_Yokai_Fire').items() if FIRST_PERSON.search(k)}
assert len(fire_sets) == 6, sorted(fire_sets)
sounds = {
    'equip': cues(EQUIP), 'reload': cues(RELOAD), 'inspect': fade_after(cues(INSPECT), INSPECT_SECONDS),
    **{f'fire{n}': mix([(0, takes[(n - 1) % len(takes)]) for takes in fire_sets.values()]) for n in range(1, 6)},
    'finisher': mix([(0, FINISHER)]),
    **{f'kill{n}': mix([(0, p) for takes in media(KILL_DIR, f'UI_KillBanner_Yokai_{n}').values() for p in takes]) for n in range(1, 6)},
}

rms = lambda a: float(np.sqrt(np.mean(np.square(a)))) if len(a) else 0.0
ref_dir = next((os.path.join(s, 'media/mystbloom-phantom') for s in sites if os.path.isdir(os.path.join(s, 'media/mystbloom-phantom'))), None)
assert ref_dir, 'media/mystbloom-phantom not found in any site dir, needed for loudness matching'
ref = lambda name: rms(sf.read(os.path.join(ref_dir, name), always_2d=True)[0])
gains = {}
for group, names, reference in (('fire', [f'fire{n}' for n in range(1, 6)], ref('fire1.wav')),
                                ('kill', [f'kill{n}' for n in range(1, 6)], ref('kill1.mp3')),
                                ('finisher', ['finisher'], ref('kill1.mp3')),
                                ('actions', ['equip', 'reload', 'inspect'], ref('reload.wav'))):
    gain = reference / rms(sounds[names[0]])
    peak = max(np.abs(sounds[n]).max() for n in names) * gain
    if peak > 0.98:
        gain *= 0.98 / peak  # no clipping; quieter than the reference rather than distorted
    gains.update({n: gain for n in names})

# Kill pictures. Widget space: the frame is the 100x100 slot at (0,0) (Yokai_KB_Anim_6 lays out frame and emblem itself);
# CanvasPanelSlot offsets are Left/Top/width/height with UE's default 100x30 size; RenderTransform pivots on the centre.
SIZE, SCALE, ORIGIN = 300, 1.8, (60, 60)  # 300px square like the Mystbloom pictures
def slots(widget):
    objs = json.load(open(widget))
    by = {o['Name']: o for o in objs}
    panel = next(o for o in objs if o['Type'] == 'CanvasPanel')
    for ref_slot in panel['Properties']['Slots']:
        slot = by[ref_slot['ObjectName'].split('.')[-1].strip("'")]['Properties']
        image = by[slot['Content']['ObjectName'].split('.')[-1].strip("'")].get('Properties', {})
        texture = image['Brush']['ResourceObject']['ObjectPath'].split('.')[0].replace('/Game/', '')
        off = {'Left': 0, 'Top': 0, 'Right': 100, 'Bottom': 30, **slot['LayoutData'].get('Offsets', {})}
        yield texture, off, image.get('RenderTransform', {})

def place(canvas, texture, off, xf):
    img = Image.open(os.path.join(content, texture + '.png')).convert('RGBA')
    sx, sy = xf.get('Scale', {}).get('X', 1), xf.get('Scale', {}).get('Y', 1)
    w, h = max(1, round(off['Right'] * SCALE * sx)), max(1, round(off['Bottom'] * SCALE * sy))
    img = img.resize((w, h), Image.LANCZOS).rotate(-xf.get('Angle', 0), Image.BICUBIC, expand=True)
    cx = ORIGIN[0] + (off['Left'] + off['Right'] / 2 + xf.get('Translation', {}).get('X', 0)) * SCALE
    cy = ORIGIN[1] + (off['Top'] + off['Bottom'] / 2 + xf.get('Translation', {}).get('Y', 0)) * SCALE
    layer = Image.new('RGBA', canvas.size)
    layer.paste(img, (round(cx - img.width / 2), round(cy - img.height / 2)))
    canvas.alpha_composite(layer)

def banner_data(variant):
    data = json.load(open(os.path.join(BANNER, 'KillBannerData_Yokai' + (f'_{variant}' if variant else '') + '.json')))[1]
    props = data['Properties']['KillBannerData']
    return next(v for k, v in props.items() if k.startswith('Badge_Default'))['ObjectPath'].split('.')[0].replace('/Game/', '')

pictures = {}
for suffix, variant in (('', ''), ('-red', 'v1'), ('-pink', 'v2'), ('-blue', 'v3')):
    emblem = banner_data(variant)
    for n in range(1, 6):
        widget = os.path.join(BANNER, *(['Chroma_Anims', variant, f'{variant}_Yokai_KB_Anim_{n}.json'] if variant else [f'Yokai_KB_Anim_{n}.json']))
        canvas = Image.new('RGBA', (SIZE, SIZE))
        place(canvas, 'UI/InGame/KillBanner/Yokai/Yokai_Frame_BG', {'Left': 0, 'Top': 0, 'Right': 100, 'Bottom': 100}, {})
        place(canvas, emblem, {'Left': 10.158859, 'Top': 10.900432, 'Right': 80, 'Bottom': 80}, {})
        for texture, off, xf in slots(widget):
            place(canvas, texture, off, xf)
        assert canvas.getbbox() and canvas.getbbox()[0] > 0 and canvas.getbbox()[2] < SIZE, ('banner clipped', suffix, n, canvas.getbbox())
        pictures[f'kill{n}{suffix}.png'] = canvas

ICONS = os.path.join(content, 'UI/Screens/OutOfGame/MainMenu/Collection/Assets/Large')
cards = {}
for suffix, icon in (('', 'Lv3-4'), ('-red', 'v1'), ('-pink', 'v2'), ('-blue', 'v3')):
    img = Image.open(os.path.join(ICONS, f'Phantom_Yokai_{icon}_SideView_DisplayIcon.png')).convert('RGBA')
    img = img.crop(img.getbbox())
    img = img.resize((1110, round(img.height * 1110 / img.width)), Image.LANCZOS)
    card = Image.new('RGBA', (1200, 520))
    card.alpha_composite(img, ((1200 - img.width) // 2, (520 - img.height) // 2))
    cards[f'phantom--ayakashi-phantom{suffix}.webp'] = card

for site in sites:
    os.makedirs(os.path.join(site, 'aim-ui/collection'), exist_ok=True)
    for name, card in cards.items():
        card.save(os.path.join(site, 'aim-ui/collection', name), quality=90, method=6)
    out = os.path.join(site, 'media/ayakashi-phantom')
    os.makedirs(out, exist_ok=True)
    for name, audio in sounds.items():
        sf.write(os.path.join(out, name + '.wav'), audio * gains[name], RATE, subtype='PCM_16')
    for name, image in pictures.items():
        image.save(os.path.join(out, name), optimize=True)
print({n: f'{len(a) / RATE:.2f}s gain {gains[n]:.2f} peak {np.abs(a).max() * gains[n]:.2f}' for n, a in sounds.items()})
print(len(pictures), 'kill pictures')
