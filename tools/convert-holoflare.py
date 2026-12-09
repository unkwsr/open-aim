"""Convert the local Holoflare export. Requires Pillow and ffmpeg on PATH."""

import argparse
from array import array
import json
import math
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import wave

from PIL import Image, ImageChops


ROOT = Path(__file__).resolve().parents[1]
FP = "FP_Core_Melee_SeaOfStars_"
EQ = "EQ_Core_Melee_SeaOfStars_Equip_Activate"
ATTACH = "R_WeaponPoint"
TRS = struct.Struct("<10f")


def require(condition, message):
    if not condition:
        raise ValueError(message)


def json_file(path):
    return json.loads(path.read_text(encoding="utf-8"))


def write_json(path, value):
    path.write_text(json.dumps(value, separators=(",", ":"), allow_nan=False) + "\n", encoding="utf-8")


def norm(values):
    length = math.hypot(*values)
    require(length > 0 and math.isfinite(length), "Invalid vector or quaternion")
    return tuple(value / length for value in values)


def rotation(q, v):
    x, y, z, w = q
    a, b, c = v
    u, r, s = 2 * (y*c-z*b), 2 * (z*a-x*c), 2 * (x*b-y*a)
    return (a+w*u+y*s-z*r, b+w*r+z*u-x*s, c+w*s+x*r-y*u)


def compose_rotation(a, b):
    x, y, z, w = a
    i, j, k, l = b
    return (w*i + x*l + y*k - z*j, w*j - x*k + y*l + z*i,
            w*k + x*j - y*i + z*l, w*l - x*i - y*j - z*k)


def flat(rows):
    return [value for row in rows for value in row]


def cstring(raw):
    return raw.split(b"\0", 1)[0].decode("ascii")


class Pack:
    def __init__(self):
        self.data = bytearray()
        self.offsets = {}

    def add(self, name, data):
        require(name not in self.offsets, f"Duplicate block {name}")
        self.data.extend(bytes(-len(self.data) % 4))
        self.offsets[name] = [len(self.data), len(data)]
        self.data.extend(data)

    def save(self, stem, manifest):
        manifest["offsets"] = self.offsets
        Path(f"{stem}.bin").write_bytes(self.data)
        write_json(Path(f"{stem}.json"), manifest)


def load_pack(stem):
    return json_file(Path(f"{stem}.json")), Path(f"{stem}.bin").read_bytes()


def block(manifest, data, name):
    start, size = manifest["offsets"][name]
    require(start >= 0 and size >= 0 and start + size <= len(data), f"Invalid source block {name}")
    return data[start:start + size]


def actorx(path, skeleton):
    raw = path.read_bytes()
    chunks = {}
    offset = 0
    while offset < len(raw):
        require(offset + 32 <= len(raw), f"Truncated PSA header in {path.name}")
        name, _, size, count = struct.unpack_from("<20siii", raw, offset)
        name = cstring(name)
        offset += 32
        require(size >= 0 and count >= 0 and offset + size * count <= len(raw) and name not in chunks,
                f"Invalid PSA chunk {name} in {path.name}")
        chunks[name] = size, count, offset
        offset += size * count
    bone_size, bone_count, bone_offset = chunks["BONENAMES"]
    info_size, info_count, info_offset = chunks["ANIMINFO"]
    require(bone_size == 120 and info_size == 168 and info_count == 1, f"Unexpected ActorX layout in {path.name}")
    name, _, total_bones, _, _, _, _, _, rate, first_bone, first_frame, frames = struct.unpack_from(
        "<64s64s4i3f3i", raw, info_offset)
    key_size, key_count, key_offset = chunks["ANIMKEYS"]
    scale_size, scale_count, scale_offset = chunks["SCALEKEYS"]
    require(total_bones == bone_count and first_bone == first_frame == 0 and frames > 0 and rate > 0
            and key_size == 32 and scale_size == 16 and key_count == scale_count == frames * bone_count,
            f"Invalid ActorX track lengths in {path.name}")
    bone_names = []
    parents = []
    for i in range(bone_count):
        bone, _, _, parent = struct.unpack_from("<64siii", raw, bone_offset + i * bone_size)
        bone_names.append(cstring(bone))
        parents.append(parent)
    require(len(set(bone_names)) == bone_count, f"Duplicate bones in {path.name}")
    mapped = [bone_names.index(bone) for bone in skeleton["names"]]
    for source, parent in zip(mapped, skeleton["parents"]):
        require(parents[source] == (mapped[parent] if parent >= 0 else -1),
                f"Incompatible hierarchy for {bone_names[source]} in {path.name}")

    rows = bytearray()
    for frame in range(frames):
        for source in mapped:
            i = frame * bone_count + source
            x, y, z, qx, qy, qz, qw = struct.unpack_from("<7f", raw, key_offset + i * key_size)
            # ActorX uses the opposite quaternion convention for child bones.
            q = norm((qx, qy, qz, qw if parents[source] < 0 else -qw))
            scale = struct.unpack_from("<3f", raw, scale_offset + i * scale_size)
            require(all(map(math.isfinite, (x, y, z, *scale))), f"Nonfinite ActorX key in {path.name}")
            if source == mapped[0]:
                require(abs(sum(a*b for a, b in zip(q, skeleton["q"][:4]))) > .9999,
                        f"Incompatible ActorX root basis in {path.name}")
            rows.extend(TRS.pack(x, y, z, *q, *scale))
    duration = frames / rate
    return {"source": cstring(name), "frames": frames, "duration": duration,
            "format": "trs32", "bones": list(range(len(mapped))), "hold": []}, bytes(rows)


def geometry(source, gun_skeleton):
    path = source / "Holoflare.gltf"
    gltf = json_file(path)
    buffers = [(source / spec["uri"]).read_bytes() for spec in gltf["buffers"]]
    require(all(len(data) == spec["byteLength"] for data, spec in zip(buffers, gltf["buffers"])),
            "glTF buffer size differs from byteLength")

    def read(index):
        spec = gltf["accessors"][index]
        view = gltf["bufferViews"][spec["bufferView"]]
        data = buffers[view["buffer"]]
        fmt = struct.Struct("<" + {5121: "B", 5123: "H", 5125: "I", 5126: "f"}[spec["componentType"]]
                            * {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}[spec["type"]])
        delta = spec.get("byteOffset", 0)
        offset = view.get("byteOffset", 0) + delta
        stride = view.get("byteStride", fmt.size)
        require("sparse" not in spec and stride >= fmt.size
                and delta + stride * (spec["count"] - 1) + fmt.size <= view["byteLength"]
                and offset - delta + view["byteLength"] <= len(data), f"Invalid glTF accessor {index}")
        return [fmt.unpack_from(data, offset + i * stride) for i in range(spec["count"])]

    nodes = gltf["nodes"]
    wrapper, = gltf["scenes"][gltf["scene"]]["nodes"]
    node, = [nodes[i] for i in nodes[wrapper]["children"] if "mesh" in nodes[i]]
    skin = gltf["skins"][node["skin"]]
    names = [nodes[i]["name"] for i in skin["joints"]]
    require(names == gun_skeleton["names"], "Unexpected Holoflare glTF joints")
    inverse_binds = read(skin["inverseBindMatrices"])
    root_bind = inverse_binds[names.index("Root")]
    presentation = norm(nodes[wrapper]["rotation"])
    target_rotation = gun_skeleton["q"][:4]

    def convert(v, point):
        # Undo the model-viewer pose using the exported bind transform. The
        # Blender root's forward axis is +Z, the ActorX root's is +Y.
        world = rotation(presentation, v)
        x, y, z = (sum(root_bind[j*4+i]*world[j] for j in range(3)) +
                   (root_bind[12+i] if point else 0) for i in range(3))
        canonical = rotation(target_rotation, (x, z, -y))
        return tuple(v * 100 for v in canonical) if point else norm(canonical)

    prim, = gltf["meshes"][node["mesh"]]["primitives"]
    require(prim.get("mode", 4) == 4, "Expected triangle list")
    attributes = {key: read(value) for key, value in prim["attributes"].items()}
    # The second mesh is an identical copy in the model-viewer scene.
    for duplicate in gltf["meshes"]:
        other, = duplicate["primitives"]
        require(other["indices"] == prim["indices"] and other["material"] == prim["material"]
                and all(read(other["attributes"][key]) == values for key, values in attributes.items()),
                "Unexpected non-identical mesh in Holoflare export")
    position = [convert(v, True) for v in attributes["POSITION"]]
    normal = [convert(v, False) for v in attributes["NORMAL"]]
    uv = attributes["TEXCOORD_0"]
    joints = attributes["JOINTS_0"]
    weights = []
    for row in attributes["WEIGHTS_0"]:
        total = sum(row)
        require(total > 0 and all(w >= 0 for w in row), "Invalid glTF skin weight")
        quantized = [round(w * 255 / total) for w in row]
        quantized[row.index(max(row))] += 255 - sum(quantized)
        weights.append(quantized)
    indices = flat(read(prim["indices"]))
    count = len(position)
    require(count <= 65536 and len(indices) % 3 == 0 and max(indices) < count, "Invalid 16-bit mesh indices")
    parts = [struct.pack(f"<{count * width}f", *flat(rows))
             for width, rows in ((3, position), (3, normal), (2, uv))]
    parts.extend([bytes(flat(joints)), bytes(flat(weights)), struct.pack(f"<{len(indices)}H", *indices)])
    return {"verts": count, "tris": len(indices) // 3,
            "groups": [{"start": 0, "count": len(indices), "materialIndex": 0}],
            "skeleton": gun_skeleton, "texture": "../aim-ui/collection/holoflare-color.png"}, b"".join(parts)


def equip(out, name, arms, gun=None, fast=None, alien=None):
    pack = Pack()
    manifest = {"readySeconds": .7}
    for rig, clip in (("arms", arms), ("gun", gun)):
        if clip is None:
            continue
        spec, data = clip
        pack.add(rig + ".anim", data)
        manifest[rig] = dict(spec, rig=rig, rate=1, blendOut=.12)
    if fast:
        manifest["fastPack"] = fast
    if alien:
        manifest["alienPack"] = alien
    pack.save(out / name, manifest)


def retarget_additives(manifest, data, pack, pivot):
    result = {}
    for name, spec in manifest["additives"].items():
        chunk = block(manifest, data, name + ".anim")
        bones = spec["bones"]
        slots = [bones.index(b) for b in ("R_Hand", "L_Clavicle", "R_Clavicle")]
        samples = []
        for frame in range(spec["frames"]):
            hand, left, right = [struct.unpack_from("<7h", chunk, 14*(frame*len(bones)+i)) for i in slots]
            translation = tuple((left[i] + right[i]) / 2 / manifest["tScale"] for i in range(3))
            samples.append((*translation, *norm(hand[3:])))

        # Remove endpoint drift and filter across the loop boundary. Kn
        # interpolates to the last frame before wrapping to the first.
        period = len(samples) - 1
        drift = [end - start for start, end in zip(samples[0], samples[-1])]
        cycle = [tuple(value - delta * i / period for value, delta in zip(sample, drift))
                 for i, sample in enumerate(samples[:-1])]
        smooth = [
            tuple((before + 2 * middle + after) / 4 for before, middle, after in
                  zip(cycle[i - 1], cycle[i], cycle[(i + 1) % period]))
            for i in range(period)
        ]
        mean = tuple(sum(channel) / period for channel in zip(*smooth))
        x, y, z, w = norm(mean[3:])
        inverse_mean_rotation = (-x, -y, -z, w)
        rows = bytearray()
        for sample in [*smooth, smooth[0]]:
            delta = norm(compose_rotation(norm(sample[3:]), inverse_mean_rotation))
            # Keep the sway near the camera and move both grips together.
            translation = (value - center + at - rotated for value, center, at, rotated in
                           zip(sample[:3], mean[:3], pivot, rotation(delta, pivot)))
            rows.extend(struct.pack("<7h", *(round(v * manifest["tScale"]) for v in translation),
                                    *(round(v * manifest["qScale"]) for v in delta)))
        pack.add(name + ".anim", rows)
        pack.add(name + ".hold", b"")
        result[name] = dict(spec, bones=["Skeleton"], hold=[])
    return result


def export_model(source, out, donor_dir):
    donor, donor_data = load_pack(donor_dir / "xenohunter-knife")
    motion, motion_data = load_pack(donor_dir / "xenohunter-knife.motions")
    arms = donor["arms"]["skeleton"]
    require(ATTACH in arms["names"], "Donor is missing the weapon attachment")
    gun = {"names": ["Skeleton", "Root", "trigger"], "parents": [-1, 0, 1],
           "q": [-.5, -.5, -.5, -.5, 0, 0, 0, 1, 0, 0, 0, 1]}
    convert = lambda name, rig=arms: actorx(source / "anims" / (name + ".psa"), rig)
    regular_equip = convert(FP + "Equip_Activate")
    alien_equip = convert(FP + "Equip_Activate_Alien")
    regular_gun = convert(EQ + "_Cosmetic", gun)
    alien_gun = convert(EQ + "_Alien_Cosmetic", gun)
    gun_idle_data = regular_gun[1][:len(gun["names"]) * TRS.size]
    gun_rows = list(TRS.iter_unpack(gun_idle_data))
    gun["t"] = flat(row[:3] for row in gun_rows)
    gun["q"] = flat(row[3:7] for row in gun_rows)
    for row in gun_rows:
        require(all(abs(v - 1) < 1e-5 for v in row[7:]), "Non-unit scale in gun bind pose")

    equip(out, "holoflare.equip", regular_equip, regular_gun, "holoflare.equipfast", "holoflare.equipalien")
    equip(out, "holoflare.equipalien", alien_equip, alien_gun)
    equip(out, "holoflare.equipfast", convert(FP + "EquipFast"))
    clips = {f"attack{i}": convert(FP + f"Attack{i}") for i in range(1, 4)}
    clips.update({f"alienAttack{i}": convert(FP + f"Attack{suffix}_Alien")
                  for i, suffix in enumerate(("1", "2", "03"), 1)})
    # Heavy file names identify their destination grip. The source grip of
    # each heavy montage determines which selector entry plays it.
    clips.update(heavy=convert(FP + "Attack_Alt_Alien"), alienHeavy=convert(FP + "Tactical_Attack_Alt"),
                 inspect=convert(FP + "Inspect"), alienInspect=convert(FP + "Inspect_Alien"))

    model = Pack()
    metadata, mesh = geometry(source, gun)
    model.add("gun.mesh", mesh)
    model.add("arms.mesh", block(donor, donor_data, "arms.mesh"))
    anims = {}
    for name, (spec, data) in {
        "armsIdle": convert(FP + "IdlePose"),
        "armsIdleMotion": convert(FP + "Idle"),
        "armsFire": clips["attack1"],
        "gunIdle": (dict(regular_gun[0], frames=1, duration=1), gun_idle_data),
    }.items():
        model.add(name + ".anim", data)
        # The ability rig copies poses from clips explicitly targeting arms.
        anims[name] = dict(spec, rig="gun" if name == "gunIdle" else "arms")
    spec, data = alien_equip
    model.add("armsAlienIdle.anim", data[-len(arms["names"]) * TRS.size:])
    anims["armsAlienIdle"] = dict(spec, frames=1, duration=1, rig="arms")
    # The loader requires its legacy walk slot during equip. A fixed pose
    # also avoids substituting the donor's absolute walking grip there.
    anims["armsWalk"] = anims["armsIdle"]
    model.offsets["armsWalk.anim"] = model.offsets["armsIdle.anim"]

    material = donor["skinMaterials"][0]
    maps = {key: file.replace("xenohunter-knife", "../aim-ui/collection/holoflare")
            for key, file in material["materialMaps"].items()}
    maps["emissiveMap"] = "../aim-ui/collection/holoflare-emissive.png"
    model.save(out / "holoflare", {
        "toViewQuat": donor["toViewQuat"], "camera": donor["camera"],
        "attach": donor["attach"], "arms": donor["arms"], "gun": metadata, "anims": anims,
        "skin": {"id": "holoflare", "name": "Holoflare", "viewEnvironment": "studio-steel-v1"},
        "skinMaterials": [dict(material, materialMaps=maps, emissiveFactor=[.6, .6, .6])],
    })
    pack = Pack()
    montages = {}
    for name, (spec, data) in clips.items():
        pack.add(name + ".anim", data)
        montages[name] = dict(spec, length=spec["duration"], rate=1, blendIn=.075, blendOut=.14,
                              additiveDisable=[[0, 1, "Linear", 0, 0]])
    pack.save(out / "holoflare.motions", {
        "additives": retarget_additives(motion, motion_data, pack, donor["camera"]),
        "attachBone": ATTACH, "tScale": motion["tScale"], "qScale": motion["qScale"],
        "timing": dict(motion["timing"], comboNumber=3), "montages": montages,
    })


def textures(source, out):
    def read(suffix):
        return Image.open(source / f"Melee_SeaOfStars_{suffix}.png")

    shutil.copyfile(source / "Melee_SeaOfStars_DF.png", out / "holoflare-color.png")
    shutil.copyfile(source / "Melee_SeaOfStars_NM.png", out / "holoflare-normal.png")
    with read("MRS") as mrs, read("AEM") as aem:
        Image.merge("RGB", (aem.getchannel("R"), mrs.getchannel("G"), mrs.getchannel("R"))).save(out / "holoflare-orm.png")
        glow = ImageChops.lighter(aem.getchannel("G"), aem.getchannel("B"))
        Image.merge("RGB", (glow, glow.point(lambda p: round(p*.38)), glow.point(lambda p: round(p*.16)))).save(
            out / "holoflare-emissive.png")
    with Image.open(source / "images" / "holoflare-displayicon.png") as icon:
        icon.save(out / "melee--holoflare.webp", lossless=True, method=6)


def export_audio(source, out, ffmpeg):
    rate = 48000
    effects = source / "sfx"
    prefix = "holoflare-wp-melee-seaofstars-"
    basic = "holoflare-ares-wp-melee-knife-"
    decoded = {}
    peaks = {}
    actions = {}

    def decode(layer):
        if layer not in decoded:
            file = effects / (layer + ".wav")
            pcm = subprocess.run([ffmpeg, "-v", "error", "-i", str(file), "-f", "f32le",
                                  "-ac", "1", "-ar", str(rate), "pipe:1"],
                                 check=True, stdout=subprocess.PIPE).stdout
            samples = array("f")
            samples.frombytes(pcm)
            decoded[layer] = samples
        return decoded[layer]

    def cue(layer, frame, gain):
        # Match the layer's strongest 10 ms window to an authored pose at 60 fps.
        if layer not in peaks:
            samples = decode(layer)
            window = rate // 100
            peak = max(range(0, len(samples), window),
                       key=lambda at: sum(value * value for value in samples[at:at + window]))
            peaks[layer] = (peak + window / 2) / rate
        return layer, max(0, frame / 60 - peaks[layer]), gain

    def mix(name, *layers):
        samples = array("f")
        for layer, at, gain in layers:
            audio = decode(layer)
            offset = round(at * rate)
            need = offset + len(audio)
            if len(samples) < need:
                samples.extend(array("f", [0]) * (need - len(samples)))
            for i, value in enumerate(audio, offset):
                samples[i] += value * gain
        correction = min(1, .95 / max(abs(v) for v in samples))
        pcm = array("h", (round(value * correction * 32767) for value in samples))
        with wave.open(str(out / (name + ".wav")), "wb") as target:
            target.setparams((1, 2, rate, 0, "NONE", "not compressed"))
            target.writeframes(pcm.tobytes())
        actions[name] = 1

    # Keyframes for the blade sweep, the return spin and the new grip closing.
    light_frames = {
        False: ((13, 44, 56), (11, 55, 67), (14, 59, 84)),
        True: ((13, 44, 60), (14, 45, 58), (13, 38, 49)),
    }
    heavy_frames = {False: (13, 83, 91), True: (13, 82, 93)}
    grab_frames = {
        False: (12, 36, 62, 144, 211, 222),
        True: (6, 26, 42, 59, 161, 255),
    }
    inspect_layers = {
        False: (("elem-a", 20), ("elem-b", 62), ("elem-c", 145), ("elem-twirl", 207), ("mvt", 216)),
        True: (("elem-a", 13), ("elem-b", 46), ("elem-c", 99), ("elem-d", 163), ("elem-twirl", 52), ("mvt", 251)),
    }
    for alien in (False, True):
        label = "alien" if alien else ""
        action = lambda name: label + name[:1].upper() + name[1:] if alien else name
        grip, return_grip = (2, 1) if alien else (1, 2)
        mix(action("equip"),
            ("holoflare-wp-knife-alien-equip-shingwhoosh-01" if alien else basic + "equip-shing-01", .02, .72),
            (prefix + "equip-lv2-button-01", .23, .62),
            (prefix + f"equipgrip{grip}-mvt-01", .24, .8),
            (prefix + f"equip-lv2-grip{grip}-elem-01", .28, .76))
        inspect = [cue(prefix + f"inspect-grab-{i:02}", frame, .65)
                   for i, frame in enumerate(grab_frames[alien], 1)]
        inspect += [cue(prefix + f"inspect-grip{grip}-{layer}-01", frame, .68)
                    for layer, frame in inspect_layers[alien]]
        mix(action("inspect"), *inspect)
        for index, (swing, spin, catch) in enumerate(light_frames[alien], 1):
            take = (index % 2 + 2) if alien else index
            recovery = (2 if index == 1 else index) if return_grip == 1 else index
            return_sound = prefix + f"lv2-grip{return_grip}-slashreturn{recovery}"
            mix(action(f"attack{index}"),
                cue(basic + f"slash-whoosh-{index:02}", swing - 2, .48),
                cue(prefix + f"lv2-slash-elem-{take:02}", swing + 1, .76),
                cue(prefix + f"lv2-slash-mvt-{take:02}", swing, .78),
                cue(return_sound + "-elem-01", spin, .67),
                cue(return_sound + "-mvt-01", catch, .73),
                cue(prefix + f"inspect-grab-{index + 2:02}", catch, .38))
        swing, spin, catch = heavy_frames[alien]
        mix(action("heavy"),
            cue(prefix + f"lv2-altslash-whoosh-{grip:02}", swing, .82),
            cue(prefix + f"lv2-altslash-elem-{grip:02}", swing + 2, .72),
            cue(basic + f"heavy-catch-{grip:02}", catch, .63),
            cue(prefix + f"lv2-grip{return_grip}-altslashreturn-elem-01", spin, .71),
            cue(prefix + f"lv2-grip{return_grip}-altslashreturn-mvt-01", catch, .75))
    write_json(out / "actions.json", {"actions": actions})


def verify(view, collection, media):
    source_names = set()
    for name in ("holoflare", "holoflare.equip", "holoflare.equipalien", "holoflare.equipfast", "holoflare.motions"):
        manifest, data = load_pack(view / name)
        expected = {}

        def verify_trs(key, spec, bone_count):
            require(spec["format"] == "trs32" and spec["frames"] > 0 and spec["duration"] > 0
                    and spec["bones"] == list(range(bone_count)), f"Invalid TRS metadata for {key}")
            expected[key] = spec["frames"] * bone_count * TRS.size
            source_names.add(spec["source"])
            for row in TRS.iter_unpack(block(manifest, data, key)):
                require(all(map(math.isfinite, row)) and abs(math.hypot(*row[3:7]) - 1) < 1e-5,
                        f"Invalid TRS transform in {key}")

        if "anims" in manifest:
            for rig in ("arms", "gun"):
                spec = manifest[rig]
                count, tris = spec["verts"], spec["tris"]
                expected[rig + ".mesh"] = 40*count + 6*tris
                mesh = block(manifest, data, rig + ".mesh")
                weights = mesh[36*count:40*count]
                joints = mesh[32*count:36*count]
                require(max(joints) < len(spec["skeleton"]["names"])
                        and all(sum(weights[i:i+4]) == 255 for i in range(0, len(weights), 4))
                        and max(i for i, in struct.iter_unpack("<H", mesh[40*count:])) < count,
                        f"Invalid mesh indices or weights in {rig}")
                if "groups" in spec:
                    require(sum(g["count"] for g in spec["groups"]) == 3*tris, f"Invalid mesh groups for {rig}")
            for key, spec in manifest["anims"].items():
                rig = "gun" if key.startswith("gun") else "arms"
                require(spec.get("rig") == rig, f"{key} must target the {rig} rig")
                verify_trs(key + ".anim", spec, len(manifest[rig]["skeleton"]["names"]))
        elif "montages" in manifest:
            for key, spec in manifest["montages"].items():
                verify_trs(key + ".anim", spec, 104)
            for key, spec in manifest["additives"].items():
                expected[key + ".anim"] = spec["frames"] * len(spec["bones"]) * 14
                expected[key + ".hold"] = len(spec["hold"]) * 28
                cycle = block(manifest, data, key + ".anim")
                stride = len(spec["bones"]) * 14
                require(cycle[:stride] == cycle[-stride:], f"Open locomotion loop in {key}")
        else:
            for rig in ("arms", "gun"):
                if rig in manifest:
                    verify_trs(rig + ".anim", manifest[rig], 104 if rig == "arms" else 3)
        require(expected.keys() == manifest["offsets"].keys(), f"Unexpected blocks in {name}")
        for key, length in expected.items():
            offset, actual = manifest["offsets"][key]
            require(offset % 4 == 0 and length == actual, f"Invalid block offset or size in {name}/{key}")
        cursor = 0
        for offset, length in sorted(set(map(tuple, manifest["offsets"].values()))):
            require(offset == cursor + (-cursor % 4) and not any(data[cursor:offset]),
                    f"Unexpected padding or overlap in {name} at {offset}")
            cursor = offset + length
        require(cursor == len(data), f"Incorrect end offset in {name}")
        print(f"{name}.bin  {len(data):,} bytes  {len(expected)} blocks")
    require(len(source_names) == 17 and all("lvl1" not in name.lower() for name in source_names),
            "Expected exactly the 17 requested PSA sources")
    for channel in ("color", "normal", "orm", "emissive"):
        with Image.open(collection / f"holoflare-{channel}.png") as texture:
            require(texture.format == "PNG" and texture.size == (2048, 2048), f"Invalid {channel} texture")
            texture.verify()
    with Image.open(collection / "melee--holoflare.webp") as icon:
        require(icon.format == "WEBP" and "A" in icon.getbands(), "Invalid Holoflare collection icon")
        icon.load()
    actions = json_file(media / "actions.json")["actions"]
    require(len(actions) == 12, "Expected six audio actions per stance")
    for name in actions:
        with wave.open(str(media / (name + ".wav")), "rb") as audio:
            require((audio.getnchannels(), audio.getsampwidth(), audio.getframerate()) == (1, 2, 48000),
                    f"Invalid WAV format for {name}")
            require(len(audio.readframes(audio.getnframes())) == 2*audio.getnframes() > 0, f"Truncated WAV {name}")
    print(f"{len(source_names)} PSA sources, {len(actions)} WAV mixes")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, default=Path.home() / "Desktop/ValorantModels/Holoflare")
    parser.add_argument("--site", type=Path, default=ROOT / "app/site")
    parser.add_argument("--ffmpeg", default="ffmpeg")
    parser.add_argument("--verify-only", action="store_true")
    args = parser.parse_args()
    view = args.site / "aim-viewmodel"
    collection = args.site / "aim-ui/collection"
    media = args.site / "media/melee-holoflare"
    if args.verify_only:
        verify(view, collection, media)
        return
    with tempfile.TemporaryDirectory(prefix="holoflare-") as directory:
        staging = Path(directory)
        targets = {staging / folder: target for folder, target in
                   (("view", view), ("collection", collection), ("media", media))}
        for folder in targets:
            folder.mkdir()
        export_model(args.source, staging / "view", view)
        textures(args.source, staging / "collection")
        export_audio(args.source, staging / "media", args.ffmpeg)
        verify(staging / "view", staging / "collection", staging / "media")
        for folder, target in targets.items():
            target.mkdir(parents=True, exist_ok=True)
            for file in folder.iterdir():
                shutil.copyfile(file, target / file.name)


if __name__ == "__main__":
    main()
