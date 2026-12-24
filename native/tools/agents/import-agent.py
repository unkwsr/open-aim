"""Convert exported ActorX characters into local native packs. Never opens UE bulk data."""

import argparse
import base64
import collections
import json
from pathlib import Path
import re
import subprocess
import tempfile

import numpy as np
from PIL import Image, ImageDraw, ImageFilter
from agent_pack import encode, write, validate

HERE = Path(__file__).resolve().parent
NATIVE = HERE.parents[1]


def load(path):
    return json.loads(path.read_bytes())


def exports(path):
    if not path.is_file():
        return []
    data = load(path)
    return data if isinstance(data, list) else [data]


def props(path):
    return [x.get("Properties", {}) for x in exports(path) if isinstance(x, dict)]


def ref(v):
    return v.get("ObjectPath", "").split(".")[0].removeprefix("/Game/")


def world(s):
    out = []
    for parent, t, q in zip(s["parents"], np.reshape(s["t"], (-1, 3)), np.reshape(s["q"], (-1, 4))):
        x, y, z, w = q / np.linalg.norm(q)
        a, b, c = t
        m = np.array(
            [
                [1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w), a],
                [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w), b],
                [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y), c],
                [0, 0, 0, 1],
            ]
        )
        out.append(m if parent < 0 else out[parent] @ m)
    return np.array(out)


def skeleton(mesh):
    b = mesh["bones"]
    return dict(
        names=[x["name"] for x in b],
        parents=[x["parent"] for x in b],
        t=[n for x in b for n in x["t"]],
        q=[n for x in b for n in x["q"]],
    )


def reference_tables(root):
    # Same literals as Sources::agent(). Do not execute any JS from the bundle.
    src = (root / "app/site/next/js/CnrSARj_.js").read_text(encoding="utf8")

    def table(key):
        literal = src.split("," + key + "=", 1)[1][:150000]
        literal = re.sub(r"__aimB\((\d+),(\d+)\)", r"[\1,\2]", literal)
        return json.JSONDecoder().raw_decode(re.sub(r"([,{])(\w+):", r'\1"\2":', literal))[0]

    stock = dict(
        zip(
            ("names", "bind", "animated", "bases", "tracks", "clips", "phoenix", "bot"),
            map(table, ("Zw", "vw", "PD", "MC", "go", "TQ", "Lg", "Ng")),
        )
    )
    return stock, table("fD")


def checkpoint(root, body, arms, agent):
    stock, catalog = reference_tables(root)
    with tempfile.TemporaryDirectory() as work:
        path = Path(work) / "rig.pack"
        write(
            path,
            {"rig.json": stock, "models.bin": (root / "app/site/next/js/CnrSARj_.models.bin").read_bytes()},
            {},
        )
        ref, _ = validate(path)
        stock = json.loads(bytes(ref["rig.json"]))
    names = stock["names"]
    bind = stock["bind"]
    refmesh = catalog[agent]
    binary = (root / "base/aim-agents" / refmesh["bin"]).read_bytes()
    layout = refmesh["layout"]
    pos = np.frombuffer(binary, "<i2", refmesh["verts"] * 3).reshape(-1, 3) / 10
    old = np.linalg.inv(
        np.frombuffer(binary, "<f", len(names) * 16, layout[6]).reshape(-1, 4, 4).transpose(0, 2, 1)
    )
    s = skeleton(body)
    mirror = np.diag([1, -1, 1, 1])
    matrices = mirror @ world(s) @ mirror
    assert np.isfinite(matrices).all()
    pairs = [(i, names.index(n)) for i, n in enumerate(s["names"]) if n in names]
    angles = []
    corrections = {}
    local_angles = []
    offsets = []
    for i, k in pairs:
        m = matrices[i, :3, :3].T @ old[k, :3, :3]
        angles.append(np.degrees(np.arccos(np.clip((m.trace() - 1) * 0.5, -1, 1))))
        if i == 0:
            continue
        p = s["parents"][i]
        parent = bind["parents"][k]
        assert names[parent] == s["names"][p]
        local = np.linalg.inv(matrices[p]) @ matrices[i]
        shared = np.linalg.inv(old[parent]) @ old[k]
        delta = local[:3, :3] @ shared[:3, :3].T
        angle = np.degrees(np.arccos(np.clip((delta.trace() - 1) * 0.5, -1, 1)))
        offset = local[:3, 3] - shared[:3, 3]
        local_angles.append(angle)
        offsets.append(np.linalg.norm(offset))
        if angle > 0.1 or offsets[-1] > 0.01:
            corrections[s["names"][i]] = dict(offset=offset.tolist(), basis=delta.T.flatten().tolist())
    print(
        "local max degrees / cm",
        round(max(local_angles), 4),
        round(max(offsets), 4),
        "adjusted",
        len(corrections),
    )
    assert max(angles) < 15
    print(
        "3P reference",
        len(pos),
        len(names),
        "bbox",
        pos.min(0),
        pos.max(0),
        "shared",
        len(pairs),
        "world rest max degrees",
        round(max(angles), 3),
    )
    for n in ("Head", "R_WeaponPoint"):
        i, k = s["names"].index(n), names.index(n)
        assert np.max(np.abs(matrices[i] - old[k])) < 0.01
        print(n, i, matrices[i, :3, 3].round(3), "reference", k, old[k, :3, 3].round(3))
    vm = root / "app/site/aim-viewmodel"
    for f in (agent + "-player-arms", agent + "-kit", "bladestorm"):
        if not (vm / (f + ".json")).exists():
            continue
        r = load(vm / (f + ".json"))["arms"]["skeleton"]
        arm = skeleton(arms)
        common = [(i, r["names"].index(n)) for i, n in enumerate(arm["names"]) if n in r["names"]]
        dt = max(
            np.linalg.norm(np.array(arm["t"][3 * i : 3 * i + 3]) - r["t"][3 * j : 3 * j + 3])
            for i, j in common
        )
        print(f, len(r["names"]), "shared", len(common), "max local position delta", round(dt, 5))
    return corrections


class Materials:
    def __init__(self, assets, meta, src):
        self.assets, self.meta = assets, meta
        self.files = {
            p.stem: p for folder in ("Characters/_Core", src) for p in (meta / folder).rglob("*.json")
        }
        self.report = {}

    def texture_refs(self, name):
        path = self.files[name]
        refs = {}
        params = {}
        blend = "Opaque"
        cutoff = 0.333
        visited = set()
        while path.is_file() and path not in visited:
            visited.add(path)
            a = props(path)[0]
            for obj in [a.get("BasePropertyOverrides", {}), a]:
                if "BlendMode" in obj and blend == "Opaque":
                    blend = obj["BlendMode"].split("BLEND_")[-1]
                if "OpacityMaskClipValue" in obj:
                    cutoff = float(obj["OpacityMaskClipValue"])
            for group in ("ScalarParameterValues", "VectorParameterValues"):
                for t in a.get(group, []):
                    params.setdefault(t["ParameterInfo"]["Name"], t["ParameterValue"])
            for t in a.get("TextureParameterValues", []):
                pathref = ref(t.get("ParameterValue") or {})
                if not pathref or ".." in Path(pathref).parts or ":" in pathref:
                    continue
                key = t.get("ParameterInfo", {}).get("Name", "").lower()
                f = self.assets / (pathref + ".png")
                if f.is_file():
                    refs.setdefault(key, f)
            path = self.meta / (ref(a.get("Parent") or {}) + ".json")

        return refs, params, blend, cutoff

    def maps(self, name):
        refs, params, blend, cutoff = self.texture_refs(name)

        def channel(keys, match):
            f = next((refs[k] for k in keys if k in refs), None)
            if not f:
                f = next((v for v in refs.values() if re.search(match, v.stem, re.I)), None)
            return Image.open(f).convert("RGBA") if f else None

        color = channel(["albedo", "diffuse", "base color"], r"_DF(_\d+)?$")
        if color is None and "Glass Color" in params and "Glass Opacity Solo" in params:
            tint = params["Glass Color"]
            rgba = [round(255 * tint[k]) for k in "RGB"] + [round(255 * params["Glass Opacity Solo"])]
            color = Image.new("RGBA", (8, 8), tuple(rgba))
        if color is None:
            raise ValueError(f"No albedo for {name}: {refs}")
        size = color.size

        def fit(im):
            return im.resize(size) if im.size != size else im

        normal = fit(channel(["normal"], r"_NM$") or Image.new("RGBA", size, (128, 128, 255, 255)))
        mrae = channel(["mrae"], r"_MRAE$")
        mrs = channel(["mrs"], r"_MRS$")
        aem = channel(["aem"], r"_AEM$")
        solid = Image.new("L", size, 255)
        none = Image.new("L", size, 0)
        if mrae:
            metal, rough, ao, em = fit(mrae).split()
            # Opaque padding is not an emissive mask.
            if em.getextrema() == (255, 255):
                em = none
        else:
            metal, rough = fit(mrs).split()[:2] if mrs else (none, solid)
            ao, em = fit(aem).split()[:2] if aem else (solid, none)
        if "Masked" in blend:
            color.putalpha(color.getchannel("A").point(lambda x: 255 if x >= 255 * cutoff else 0))
        elif "Translucent" not in blend:
            color.putalpha(solid)
        self.report[name] = dict(
            blend=blend,
            cutoff=cutoff,
            alpha=color.getextrema()[3],
            textures={k: p.stem for k, p in refs.items()},
        )
        return color, Image.merge("RGBA", (ao, rough, metal, em)), normal


def skin(mesh):
    j = np.array(mesh["joints"], dtype="u1")
    w = np.rint(np.array(mesh["weights"]) * 255).astype(int)
    w[:, 0] += 255 - w.sum(1)
    assert w.min() >= 0 and w.max() <= 255 and (w.sum(1) == 255).all()
    return j, w.astype("u1")


def arm_mesh(mesh):
    j, w = skin(mesh)
    return b"".join(
        [np.array(mesh[x], "<f").tobytes() for x in ("position", "normal", "uv")]
        + [j.tobytes(), w.tobytes(), np.array(mesh["indices"], "<u2").tobytes()]
    )


def blade_mesh(mesh, markers):
    # The PSK contains marker bones only. Each marker carries a full static blade.
    s = skeleton(markers)
    bind = world(s)
    size = len(mesh["position"])
    assert size * 5 <= 65536
    v = np.c_[mesh["position"], np.ones(size)]
    n = np.array(mesh["normal"])
    joints = [s["names"].index("Knife" + str(i)) for i in range(1, 6)]
    result = dict(
        position=[], normal=[], uv=mesh["uv"] * 5, indices=[], joints=[], weights=[[1, 0, 0, 0]] * (5 * size)
    )
    groups = []
    for i, j in enumerate(joints):
        result["position"].extend(v @ bind[j, :3].T)
        result["normal"].extend(n @ bind[j, :3, :3].T)
        result["joints"].extend([[j, 0, 0, 0]] * size)
        groups.append(dict(start=len(result["indices"]), count=len(mesh["indices"]), materialIndex=i))
        result["indices"].extend(np.array(mesh["indices"]) + i * size)
    return result, groups


def stage(inputs, folder):
    (folder / "inputs.json").write_bytes(encode([str(p) for p in inputs]))
    subprocess.run(["node", str(HERE / "actorx-stage.cjs"), str(folder)], check=True)
    index = load(folder / "index.json")
    return {f.stem: (item, folder / str(i)) for i, (f, item) in enumerate(zip(inputs, index))}


def anim(entry, s):
    a, path = entry
    src = a["names"]
    mapped = [(i, src.index(n)) for i, n in enumerate(s["names"]) if n in src]
    assert mapped, a["name"]
    data = np.fromfile(path.with_suffix(".bin"), "<f").reshape(a["frames"], len(src), 10)
    return [i for i, _ in mapped], data[:, [j for _, j in mapped]]


def quant(a, mul, dtype):
    values = np.rint(np.asarray(a) * mul)
    assert (
        np.isfinite(values).all()
        and values.min() >= np.iinfo(dtype).min
        and values.max() <= np.iinfo(dtype).max
    )
    return values.astype(dtype).tobytes()


def rig_tracks(s, tracks, report, markers=None):
    assert "Head" in s["names"] and "R_WeaponPoint" in s["names"]
    # 3P native stage reflects Y. 1P uses ActorX directly.
    t = np.reshape(s["t"], (-1, 3)) * [1, -1, 1]
    q = np.reshape(s["q"], (-1, 4)) * [-1, 1, -1, 1]
    s.update(t=t.flatten().tolist(), q=q.flatten().tolist())
    bind = world(s)
    inv = np.linalg.inv(bind).astype("<f")
    assert np.max(abs(bind @ inv - np.eye(4))) < 0.0001

    def encoded(a, k):
        return base64.b64encode(quant(a, k, "<i2")).decode()

    rig = dict(
        names=s["names"],
        corrections=report.get("corrections", {}),
        animated=list(range(len(q))),
        bind=dict(parents=s["parents"], t=encoded(t, 1), q=encoded(q, 32767), localT=s["t"], localQ=s["q"]),
        tracks={},
        bases={},
        clips={},
        phoenix={},
        bot={},
    )
    buf = bytearray()

    def push(b):
        off = len(buf)
        buf.extend(b)
        return [off, len(b)]

    rest = dict(t=push(quant(t, 1, "<i2")), q=push(quant(q, 32767, "<i2")))
    rig["bases"]["rest"] = rest
    for name, entry in tracks.items():
        if name.startswith("ABTP_") and markers:
            # Use a separate pose for the prop. Slots 0..4 are Knife1..Knife5,
            # expressed relative to the weapon socket in the 3P mirrored frame.
            ids, a = anim(entry, skeleton(markers))
            names = [markers["bones"][i]["name"] for i in ids]
            assert all(
                markers["bones"][names.index("Knife" + str(i))]["parent"] == names.index("Root")
                for i in range(1, 6)
            )
            a = a[:, [names.index("Knife" + str(i)) for i in range(1, 6)]].astype(float)
            indices = list(range(5))
        elif name.startswith("GN_") and any(n.startswith("gun/") for n in s["names"]):
            # Gun tracks share the body palette but never overwrite a namesake body joint.
            ids = [j for j, n in enumerate(s["names"]) if n.startswith("gun/")]
            mapped, a = anim(entry, {"names": [s["names"][j][4:] for j in ids]})
            indices = [ids[j] for j in mapped]
        elif name.startswith(("TP_", "CS_", "Core_", "Flash_", "Rifle_")):
            indices, a = anim(entry, s)
        else:
            continue
        a = a.astype(float)
        # Sparse montages keep the other layers of the shared locomotion pose.
        a[:, :, :3] *= [1, -1, 1]
        a[:, :, 3:7] *= [-1, 1, -1, 1]
        scale = min(100, max(1, int(32766 / max(1, np.abs(a[:, :, :3]).max()))))
        rig["tracks"][name] = dict(
            moving=indices,
            tScale=scale,
            t=push(quant(a[:, :, :3], scale, "<i2")),
            q=push(quant(a[:, :, 3:7], 32767, "<i2")),
        )
        rig["clips"][name] = dict(
            frames=len(a), duration=entry[0]["seconds"], base="rest", ground=-0.02, track=name
        )
    return rig, buf, bind, inv


def character_surface(mesh, name, maps):
    # Only the main character materials. Hair, glass, overlays, props and weapons
    # have their own response. Keep polished patches and metal at authored roughness.
    if not (re.fullmatch(r"(?:OverlayMaterialInstance_)?[TF]P_[^_]+_S0_(?:Tattoo)?MI", name)
            or name == "1P_SequoiaVFX_MI"):
        return maps
    color, orm, normal = maps
    pixels = np.array(orm)
    rough = pixels[:, :, 1].astype(np.float32)
    matte = np.clip((rough - 72) / 32, 0, 1) * np.clip(1 - pixels[:, :, 2] / 48, 0, 1)
    pixels[:, :, 1] = np.rint(rough + matte * np.maximum(0, 168 - rough) * .85)
    # The eyeball islands share the face texture. Their AO can be entirely
    # black; the separate translucent eye overlay already supplies lid shading.
    eyes = {j for j, b in enumerate(mesh.get("bones", [])) if b["name"].endswith("_Eyeball")}
    if eyes:
        eye = np.isin(np.asarray(mesh["joints"])[:, 0], list(eyes))
        mask = Image.new("L", color.size)
        draw = ImageDraw.Draw(mask)
        uv = np.asarray(mesh["uv"]) * color.size
        for sub in mesh["submeshes"]:
            if mesh["materials"][sub["material"]] != name:
                continue
            tris = np.asarray(mesh["indices"][sub["start"]:sub["start"] + sub["count"]]).reshape(-1, 3)
            for tri in tris[eye[tris].all(axis=1)]:
                draw.polygon([tuple(p) for p in uv[tri]], fill=255)
        island = np.asarray(mask.filter(ImageFilter.MaxFilter(5))) > 0
        pixels[island, 0] = 255
        pixels[island, 1] = np.asarray(orm)[island, 1]
    return color, Image.fromarray(pixels), normal


def body_pack(mesh, mats, tracks, report, prop=None, markers=None):
    rig, buf, bind, inv = rig_tracks(skeleton(mesh), tracks, report, markers)
    # Atlas with a gutter per material, independent from material slot order.
    names = list(dict.fromkeys(mesh["materials"]))
    maps = [character_surface(mesh, n, mats.maps(n)) for n in names]
    width = max(m[0].width for m in maps) + 4
    height = sum(m[0].height + 4 for m in maps)
    atlas = [Image.new("RGBA", (width, height)) for _ in range(3)]
    y = 0
    uv = np.array(mesh["uv"])
    order = [[], []]
    for name, images in zip(names, maps):
        w, h = images[0].size
        assert w <= width and height <= 16384
        for canvas, image in zip(atlas, images):
            canvas.paste(
                Image.fromarray(np.pad(np.array(image), ((2, 2), (2, 2), (0, 0)), mode="edge")), (0, y)
            )
        for sub in mesh["submeshes"]:
            if mesh["materials"][sub["material"]] != name:
                continue
            ids = mesh["indices"][sub["start"] : sub["start"] + sub["count"]]
            order[int("Translucent" in mats.report[name]["blend"])].extend(ids)
            rows = np.unique(ids)
            uv[rows] = (np.clip(uv[rows], 0, 1) * [w, h] + [2, y + 2]) / [width, height]
        y += h + 4
    positions = np.array(mesh["position"]) * [1, -1, 1]
    normals = np.array(mesh["normal"]) * [1, -1, 1]
    # One swap for the reflection, one in Rig::mesh, so store the ActorX reader's order.
    idx = order[0] + order[1]
    j, w = skin(mesh)
    blocks = [
        quant(positions, 10, "<i2"),
        quant(normals, 127, "i1"),
        quant(uv, 65535, "<u2"),
        j.tobytes(),
        w.tobytes(),
        np.array(idx, "<u2").tobytes(),
        inv.transpose(0, 2, 1).tobytes(),
    ]
    desc = dict(
        verts=len(positions),
        tris=len(idx) // 3,
        layout=np.cumsum([0] + list(map(len, blocks[:-1]))).tolist(),
        blendedIndices=len(order[1]),
        materials=mats.report.copy(),
    )
    report["rig"] = dict(
        bones=len(rig["names"]),
        clips=len(rig["clips"]),
        blendIndices=len(order[1]),
        inverseError=float(np.max(abs(bind @ inv - np.eye(4)))),
    )
    blobs = {"mesh.json": desc, "mesh.bin": b"".join(blocks), "rig.json": rig, "models.bin": buf}
    images = {"albedo": (atlas[0], True), "orm": (atlas[1], False), "normal": (atlas[2], False)}
    if prop:
        fields = [
            quant(np.array(prop["position"]) * [1, -1, 1], 100, "<i2"),
            quant(np.array(prop["normal"]) * [1, -1, 1], 32767, "<i2"),
            quant(prop["uv"], 65535, "<u2"),
            np.asarray(prop["indices"], "<u2").tobytes(),
        ]
        part = dict(zip(("pos", "nrm", "uv", "idx"), np.cumsum([0] + list(map(len, fields[:-1]))).tolist()))
        part.update(
            verts=len(prop["position"]), tris=len(prop["indices"]) // 3, texture="blade", doubleSided=True
        )
        blobs["blade.json"] = dict(attach=dict(q=[0, 0, 0, 1], t=[0, 0, 0]), parts=[part], posScale=100)
        blobs["blade.bin"] = b"".join(fields)
        images["blade"] = (mats.maps(prop["materials"][0])[0], True)
    return blobs, images


def view_pack(config, arms, mesh, markers, mats, tracks, vm):
    kit = config["kit"]
    actor = "aim-viewmodel/"
    blobs, images = {}, {}

    def model(m, s, prefix):
        material = m["materials"][0]
        textures = character_surface(m, material, mats.maps(material))
        names = [prefix + "-" + k + ".png" for k in ("color", "orm", "normal")]
        for i, k in enumerate(names):
            images[actor + k] = (textures[i], i == 0)
        spec = dict(
            verts=len(m["position"]),
            tris=len(m["indices"]) // 3,
            skeleton=s,
            texture=names[0],
            ormTexture=names[1],
            normalTexture=names[2],
            normalScaleY=-1,
        )
        em = textures[1].getchannel("A")
        if em.getbbox():
            spec["emissiveTexture"] = prefix + "-emissive.png"
            images[actor + spec["emissiveTexture"]] = (em.convert("RGBA"), False)
        return spec

    fp = model(arms, skeleton(arms), kit)
    fp.update(roughness=1., metalness=1.)
    if len(arms["materials"]) > 1:
        fp["groups"], fp["overrides"] = [], []
        for i, material in enumerate(arms["materials"]):
            extra = (
                model({"materials": [material], "position": [], "indices": []}, None, kit + "-" + str(i))
                if i
                else fp
            )
            fp["overrides"].append(
                dict(
                    name=material,
                    colorMap=extra["texture"],
                    normalMap=extra["normalTexture"],
                    ormMap=extra["ormTexture"],
                    alphaMode="BLEND" if "Translucent" in mats.report[material]["blend"] else "OPAQUE",
                )
            )
        for sub in arms["submeshes"]:
            fp["groups"].append(dict(start=sub["start"], count=sub["count"], materialIndex=sub["material"]))
        fp["groups"].sort(key=lambda g: fp["overrides"][g["materialIndex"]]["alphaMode"] == "BLEND")

    def build(key, doc, parts, clips, equip=False):
        data = bytearray()
        doc["offsets"] = {}

        def add(k, b):
            data.extend(bytes((-len(data)) % 4))
            doc["offsets"][k] = [len(data), len(b)]
            data.extend(b)

        for k, m in parts.items():
            add(k + ".mesh", arm_mesh(m))
        if not equip:
            doc["anims"] = {}
        for k, spec in clips.items():
            rig = spec.get("rig", "arms" if k.startswith("arms") or key == kit else "gun")
            sk = fp["skeleton"] if rig == "arms" else skeleton(markers)
            a = tracks[spec["source"]]
            ids, values = anim(a, sk)
            if "poseFrame" in spec:
                frame = spec["poseFrame"]
                assert 0 <= frame < len(values)
                values = values[frame : frame + 1]
            clip = dict(
                source=spec["source"],
                frames=len(values),
                duration=0 if "poseFrame" in spec else a[0]["seconds"],
                bones=ids,
                rig=rig,
                format="trs32",
            )
            (doc if equip else doc["anims"])[k] = clip
            add(k + ".anim", values.tobytes())
        blobs[actor + key + ".json"] = doc
        blobs[actor + key + ".bin"] = data

    if "chamber" in config:
        key = config["chamber"]
        doc, equip = chamber_motion(key, vm, tracks, config["anims"])
        doc["arms"] = fp
        gun = model(mesh, skeleton(mesh), key)
        gun["groups"] = [
            dict(start=g["start"], count=g["count"], materialIndex=g["material"]) for g in mesh["submeshes"]
        ]
        doc["gun"] = gun
        materials = doc["skinMaterials"]
        assert len(materials) == len(mesh["materials"]) and "Emissive" in mesh["materials"][1]
        for material in materials:
            material["normalScaleY"] = -1
        if key == "tourdeforce":
            decal = mesh["materials"][2]
            assert "Decal" in decal
            maps = materials[2]["materialMaps"]
            refs, _, _, _ = mats.texture_refs(decal)
            for param, channel in (("decal color mask", "map"), ("normal", "normalMap")):
                tex = refs[param]
                images[actor + maps[channel]] = (Image.open(tex).convert("RGBA"), channel == "map")
            materials[2].update(ormTexture=False, emissiveTexture=False)
        build(key, doc, {"arms": arms, "gun": mesh}, doc["anims"])
        build(key + ".equip", dict(readySeconds=equip["readySeconds"]), {},
              {k: equip[k] for k in ("arms", "gun")}, True)
        return blobs, images

    specs = load(vm / (kit + ".json"))["anims"] if (vm / (kit + ".json")).exists() else {}
    build(kit, dict(arms=fp), {"arms": arms}, dict(specs, **config.get("kitClips", {})))
    if mesh:
        key = config["weapon"]
        # Retain native camera, attachment, montage blend timings and knife visibility groups.
        doc = load(vm / (key + ".json"))
        gun, groups = blade_mesh(mesh, markers)
        gun["materials"] = mesh["materials"]
        doc["gun"] = dict(model(gun, skeleton(markers), key), groups=groups)
        doc["arms"] = fp
        for m in doc["skinMaterials"]:
            m.update(normalScaleY=-1)
        clips = doc["anims"]
        clips.update(
            armsQuickEquip={"source": "FP_Wushu_S0_X_Quick_Equip"},
            gunQuickEquip={"source": "AB_Wushu_S0_X_Quick_Equip"},
            armsInstantEquip={"source": "FP_Wushu_S0_X_Instant_Equip_Montage"},
            gunInstantEquip={"source": "AB_Wushu_S0_X_Instant_Equip_Montage"},
        )
        build(key, doc, {"arms": arms, "gun": gun}, clips)
        equip = load(vm / (key + ".equip.json"))
        build(
            key + ".equip",
            dict(readySeconds=equip["readySeconds"]),
            {},
            {k: equip[k] for k in ("arms", "gun")},
            True,
        )
    return blobs, images


def chamber_motion(key, vm, tracks, anims):
    # Keep the calibrated native camera, sight alignment and draw readiness.
    doc = load(vm / (key + ".json"))
    equip = load(vm / (key + ".equip.json"))
    clips = doc["anims"]
    prefix = clips["armsFire"]["source"].removesuffix("Fire")
    prop = clips["gunFire"]["source"].removesuffix("Fire")
    clips["armsWalk"] = dict(source=prefix + "Walk")
    clips["gunIdle"] = dict(source=prop + ("Idle_Base" if key == "headhunter" else "Idle"))
    clips["armsInspect"] = dict(source=prefix + "Inspect")
    clips["gunInspect"] = dict(source=prop + "Inspect")
    fp, ab = [props(anims / (s + "Inspect_Montage.json"))[0] for s in (prefix, prop)]
    end = next((s["LinkValue"] for s in ab["CompositeSections"] if s["SectionName"] == "Loop"),
               ab["SequenceLength"])
    assert abs(fp["SequenceLength"] - end) < .001
    for k in ("armsInspect", "gunInspect"):
        assert abs(tracks[clips[k]["source"]][0]["seconds"] -
                   (fp if k == "armsInspect" else ab)["SequenceLength"]) < .001
    doc["inspectMotion"] = dict(animateInspectObjects=True,
                                inspectBlendIn=fp.get("BlendIn", {}).get("BlendTime", .12),
                                inspectBlendOut=fp.get("BlendOut", {}).get("BlendTime", .12))
    # Tour de Force uses a settled ADS pose, not the first (hip) frame of ADS_In.
    if key == "tourdeforce":
        ads = clips["armsAds"]
        clips["armsAdsIn"] = dict(source=ads["source"])
        clips["armsAdsOut"] = dict(source=prefix + "ADS_Out")
        ids, frames = anim(tracks[ads["source"]], doc["arms"]["skeleton"])
        off, size = doc["offsets"]["armsAds.anim"]
        reference = np.frombuffer((vm / (key + ".bin")).read_bytes(), "<f", size // 4, off).reshape(-1, 7)
        assert ids == ads["bones"]
        error = np.max(np.abs(frames[:, :, :3] - reference[:, :3]), axis=(1, 2))
        idx = int(error.argmin())
        assert error[idx] < .001 and np.min(abs((frames[idx, :, 3:7] * reference[:, 3:7]).sum(1))) > .9999
        ads["poseFrame"] = idx
    doc["skin"] = {k: v for k, v in doc["skin"].items() if k in ("id", "name", "viewEnvironment")}
    doc.pop("note", None)
    return doc, equip


def metadata(files, meta, src, entries, src_agent):
    audio = set()
    report = {"slots": {}, "clips": {}, "projectiles": {}, "fx": {}}

    def inspect(path):
        ex = exports(path)
        matches = set(re.findall(r"AkAudioEvent'([\w.-]+)'", json.dumps(ex)))
        audio.update(matches)
        return ex

    for f in files:
        name = f.stem
        entry = entries[name][0]
        meta_file = meta / f.relative_to(src).with_suffix(".json")
        objects = inspect(meta_file)
        seq = next((x.get("Properties", {}) for x in objects if x.get("Type") == "AnimSequence"), {})
        raw = entry["frames"] / entry["rate"]
        duration = seq.get("SequenceLength", raw)
        entry["seconds"] = duration
        notifies = []
        for x in objects:
            p = x.get("Properties", {})
            for notify in p.get("Notifies", []):
                notifies.append(
                    {
                        k: notify[k]
                        for k in ("NotifyName", "LinkValue", "Duration", "TriggerTimeOffset", "Time")
                        if k in notify
                    }
                )
        report["clips"][name] = dict(
            frames=entry["frames"],
            seconds=duration,
            actorSeconds=raw,
            hasMetadata=bool(objects),
            notifies=notifies,
        )
    root = meta / src_agent
    for f in root.rglob("*.json"):
        if "CharSelect" in f.parts or "OLD" in f.parts:
            continue
        if "DaggerProjectiles" in f.parts:
            report["projectiles"][f.stem] = [
                x.get("Properties", {})
                for x in inspect(f)
                if x.get("Type") in ("TracerProjectileEffectComponent", "DamageProjectileEffectComponent")
            ]
        elif "FXC_" in f.name or "VFX" in f.parts or "Anims" in f.parts:
            objects = inspect(f)
            if "FXC_" in f.name or "VFX" in f.parts:
                links = sorted(
                    set(
                        re.findall(
                            r"(?:Texture2D|StaticMesh|ParticleSystem|MaterialInstanceConstant)'([\w.-]+)'",
                            json.dumps(objects),
                        )
                    )
                )
                if links:
                    report["fx"][f.stem] = links
    for k in ("4", "Q", "E", "X"):
        report["slots"][k] = dict(
            collections.Counter(f.stem.split("_")[0] for f in files if "Ability_" + k in f.parts)
        )
    report["audio"] = sorted(audio)
    report["durationOverrides"] = [
        k for k, v in report["clips"].items() if abs(v["seconds"] - v["actorSeconds"]) > 0.002
    ]
    paired = []
    for key, clip in report["clips"].items():
        if not key.startswith(("FP_", "TP_")):
            continue
        other = "AB_" + key[3:] if key.startswith("FP_") else "ABTP_" + key[3:].removesuffix("_UB")
        if other not in report["clips"]:
            continue
        prop = report["clips"][other]
        paired.append(
            dict(
                body=key,
                prop=other,
                seconds=[clip["seconds"], prop["seconds"]],
                notifyCount=[len(clip["notifies"]), len(prop["notifies"])],
            )
        )
    report["pairs"] = paired
    return report


def effects(config, entries, root, markers, prop, tracks, mats, report):
    desc = {"meshes": {}, "slots": config["effects"], "sequences": {}, "projectiles": report["projectiles"]}
    buf = bytearray()

    def add(data):
        at = len(buf)
        buf.extend(data)
        return [at, len(data)]

    for name in sum(config["effects"].values(), []) + (["blade"] if prop else []):
        m = prop if name == "blade" else load(entries[name][1].with_suffix(".json"))
        vertices = np.c_[m["position"], m["uv"]].astype("<f")
        idx = np.array(m["indices"], "<u2")
        assert idx.max() < len(vertices)
        desc["meshes"][name] = dict(
            vertices=add(vertices.tobytes()), indices=add(idx.tobytes()), bbox=m["stats"]["bbox"]
        )
    if markers:
        s = skeleton(markers)
        desc["markers"] = s
        for n, e in tracks.items():
            if n.startswith("ABTP_"):
                ids, a = anim(e, s)
                assert len(ids) == len(s["names"])
                desc["sequences"][n] = dict(data=add(a.tobytes()), frames=len(a), duration=e[0]["seconds"])
    textures = {p.stem: (Image.open(p).convert("RGBA"), False) for p in (root / "VFX/Textures").glob("*.png")}
    if prop:
        textures["blade"] = (mats.maps(prop["materials"][0])[0], True)
    desc["references"] = report["fx"]
    return {"effects.json": desc, "effects.bin": buf}, textures


ROSTER = dict(
    jett="Wushu",
    neon="Sprinter",
    chamber="Deadeye",
    reyna="Vampire",
    iso="Sequoia",
    raze="Clay",
    cypher="Gumshoe",
    smonk="Smonk",
)


def read_sequences(files, args, folder):
    assert len({p.stem for p in files}) == len(files)
    tracks = stage(files, folder)
    for p in files:
        desc, path = tracks[p.stem]
        meta = args.metadata / p.relative_to(args.assets).with_suffix(".json")
        seq = next((x.get("Properties", {}) for x in exports(meta) if x.get("Type") == "AnimSequence"), {})
        desc["seconds"] = seq.get("SequenceLength") or (max(1, desc["frames"] - 1) / desc["rate"])
        desc["reference"] = Path(ref(seq.get("RefPoseSeq") or {})).name
        desc["baseFrame"] = max(0, seq.get("RefFrameIndex", 0))
        data = np.fromfile(path.with_suffix(".bin"), "<f").reshape(desc["frames"], len(desc["names"]), 10)
        assert np.isfinite(data).all() and np.allclose(
            np.linalg.norm(data[:, :, 3:7], axis=2), 1, atol=0.0002
        ), p
    return tracks


def shared_motion(args, stock, tracks):
    doc = load(NATIVE / "data/agents/bot-locomotion.json")
    root = args.metadata / "Characters/_Core/3P"
    slots = [stock["names"][j] for j in stock["animated"]]
    for layer, spaces in (
        ("legs", ("Nav_LB_Blendspace_2", "CrouchWalk_LB_Blendspace")),
        ("upper", ("NavAdd_UB_Blendspace_2", "CrouchWalkAdd_UB_Blendspace")),
    ):
        part = doc[layer]
        bones = [slots[i] for i in part["slots"]]

        def keys(name):
            ids, data = anim(tracks[name], dict(names=bones))
            assert len(ids) == len(bones), name
            return data.astype(float)

        for posture, space in zip(("stand", "crouch"), spaces):
            group = part["sets"][posture]
            meta = props(next(root.rglob("TP_Core_" + space + ".json")))[0]
            samples = []
            for sample in meta["SampleData"]:
                name = Path(ref(sample.get("Animation") or {})).name
                if name not in tracks and name not in part["clips"]:
                    continue
                point = sample["SampleValue"]
                samples.append(dict(clip=name, x=point["X"], y=point["Y"], rate=sample.get("RateScale", 1)))
            assert samples and {s["clip"] for s in group["samples"]} <= {s["clip"] for s in samples}
            group["samples"] = samples
            group["weightSpeed"] = meta.get("TargetWeightInterpolationSpeedPerSec", 0)
            for i, suffix in enumerate(("", "[1]")):
                axis = meta.get("InterpolationParam" + suffix, {})
                if axis:
                    group["smoothing"][i] = dict(
                        time=axis.get("InterpolationTime", 0),
                        type=axis.get("InterpolationType", "BSIT_Linear").split("::")[-1],
                    )
        part["tScale"] = 100
        for name in sorted({s["clip"] for group in part["sets"].values() for s in group["samples"]}):
            if name == "TP_Core_nullAddLocal":
                continue
            data = keys(name)
            desc = tracks[name][0]
            t = data[:, :, :3]
            q = data[:, :, 3:7]
            if layer == "upper":
                # NavAdd uses translations of Splitter and MasterWeaponAim relative to RefPoseSeq.
                refdata = keys(desc["reference"])[desc["baseFrame"]]
                t = t - refdata[:, :3]
                q = np.broadcast_to([0, 0, 0, 1], q.shape)
            assert len(data) >= 2 and desc["seconds"] > 0
            part["clips"][name] = dict(
                frames=len(data),
                length=desc["seconds"],
                t=base64.b64encode(quant(t * [1, -1, 1], 100, "<i2")).decode(),
                q=base64.b64encode(quant(q * [-1, 1, -1, 1], 32767, "<i2")).decode(),
            )
        assert all(
            row["clip"] in part["clips"] for group in part["sets"].values() for row in group["samples"]
        )
    doc["source"] = "Characters/_Core/3P/Anims"
    return doc


def shared_skeleton(stock):
    # Keep the stock bone order for pre-existing gun poses and bot hitboxes.
    bind = stock["bind"]
    t = np.frombuffer(base64.b64decode(bind["t"]), "<i2").reshape(-1, 3) * [1, -1, 1]
    q = np.frombuffer(base64.b64decode(bind["q"]), "<i2").reshape(-1, 4) * [-1, 1, -1, 1]
    q = q / np.linalg.norm(q, axis=1)[:, None]
    return dict(names=stock["names"], parents=bind["parents"], t=t.flatten().tolist(), q=q.flatten().tolist())


def shared_pack(args, stock, tracks):
    rig, buf, _, _ = rig_tracks(shared_skeleton(stock), tracks, {})
    loco = shared_motion(args, stock, tracks)
    assert len(rig["clips"]) == len(tracks)
    return {"rig.json": rig, "models.bin": buf, "locomotion.json": loco}, {}


def compare_bind(stock, old, body, arms, reference_arms):
    s = skeleton(body)
    mirror = np.diag([1, -1, 1, 1])
    target = mirror @ world(s) @ mirror
    corrections = {}
    skipped = []
    names = stock["names"]
    for i, name in enumerate(s["names"]):
        if name not in names:
            continue
        j = names.index(name)
        if name in ("Head", "R_WeaponPoint"):
            assert np.max(np.abs(old[j] - target[i])) < 0.01, (name, old[j], target[i])
        if i == 0:
            continue
        parent = s["parents"][i]
        other = stock["bind"]["parents"][j]
        if s["names"][parent] != names[other]:
            skipped.append(name)
            continue
        a = np.linalg.inv(target[parent]) @ target[i]
        b = np.linalg.inv(old[other]) @ old[j]
        rot = a[:3, :3] @ b[:3, :3].T
        delta = a[:3, 3] - b[:3, 3]
        if np.linalg.norm(delta) > 0.01 or np.trace(rot) < 2.999997:
            corrections[name] = dict(offset=delta.tolist(), basis=rot.T.flatten().tolist())
            assert np.allclose(rot @ b[:3, :3], a[:3, :3], atol=0.0001)
    fp = skeleton(arms)
    src = reference_arms
    pairs = [(i, src["names"].index(n)) for i, n in enumerate(fp["names"]) if n in src["names"]]

    def pose(b):
        return np.reshape(b["t"], (-1, 3)), np.reshape(b["q"], (-1, 4))

    t, q = pose(fp)
    rt, rq = pose(src)
    mindot = min(abs(q[i] @ rq[j]) for i, j in pairs)
    maxdist = max(np.linalg.norm(t[i] - rt[j]) for i, j in pairs)
    assert mindot > 0.9999 and {"R_WeaponPoint", "R_Hand", "L_Hand"} <= set(fp["names"])
    assert np.isfinite(world(fp)).all()
    return dict(
        corrections=corrections,
        keepBind=skipped,
        commonArms=len(pairs),
        maxArmDelta=float(maxdist),
        minArmDot=float(mindot),
        sockets={k: target[s["names"].index(k), :3, 3].tolist() for k in ("Head", "R_WeaponPoint")},
    )


def convert(args):
    stock, catalog = reference_tables(args.reference)
    m = catalog["jett"]
    binary = (args.reference / "base/aim-agents" / m["bin"]).read_bytes()
    old = np.linalg.inv(
        np.frombuffer(binary, "<f", len(stock["names"]) * 16, m["layout"][6])
        .reshape(-1, 4, 4)
        .transpose(0, 2, 1)
    )
    arms_ref = load(args.reference / "app/site/aim-viewmodel/jett-kit.json")["arms"]["skeleton"]
    reports = {}
    with tempfile.TemporaryDirectory() as tmp:
        scratch = Path(tmp)
        dest = scratch if args.dry_run else args.out
        core = read_sequences(sorted((args.assets / "Characters/_Core/3P").rglob("*.psa")), args, scratch)
        count = len(core)
        with tempfile.TemporaryDirectory() as csdir:
            core.update(
                read_sequences(
                    sorted((args.assets / "Characters/Wushu/S0/CharSelect").rglob("CS_*.psa")),
                    args,
                    Path(csdir),
                )
            )
            data, images = shared_pack(args, stock, core)
        reports["motion"] = {l: len(data["locomotion.json"][l]["clips"]) for l in ("legs", "upper")}
        reports["motion"]["total"] = count
        print("Shared", reports["motion"], flush=True)
        write(dest / "agents/core-motion.pack", data, images)
        del data, core
        for key, source in ROSTER.items():
            src = "Characters/" + source + "/S0"
            root = args.assets / src
            paths = [
                root / (str(v) + "P/Models/" + p + "P_" + source + "_S0_Skelmesh.psk")
                for v, p in ((3, "T"), (1, "F"))
            ]
            entries = stage(paths, scratch)
            body, arms = [load(entries[p.stem][1].with_suffix(".json")) for p in paths]
            for mesh in (body, arms):
                assert (
                    np.allclose(np.linalg.norm(mesh["normal"], axis=1), 1, atol=0.001)
                    and mesh["stats"]["reverse"]
                )
                assert all(
                    isinstance(v, int) and 0 <= v < len(mesh["bones"]) for row in mesh["joints"] for v in row
                )
            report = compare_bind(stock, old, body, arms, arms_ref)
            report.update(body=body["stats"], arms=arms["stats"])
            reports[key] = report
            print(key, report["commonArms"], report["maxArmDelta"], report["keepBind"], flush=True)
            files = sorted((root / "3P/Anims").rglob("TP_*.psa")) + sorted(
                (root / "CharSelect").rglob("CS_*.psa")
            )
            report["sequences"] = [p.stem for p in files]
            if key == "jett":
                # Preserve the installed Wushu body, skills and arms.
                continue
            tp = read_sequences(files, args, scratch)
            mats = Materials(args.assets, args.metadata, src)
            data, images = body_pack(body, mats, tp, report)
            write(dest / ("agents/" + key + "-local.pack"), data, images)
            del data, images
            armkey = key + "-player-arms"
            fp = read_sequences(sorted((root / "1P/Anims").rglob("FP_*.psa")), args, scratch)
            report["armSequences"] = list(fp)
            clips = {k: dict(source=k, rig="arms") for k in fp}
            data, images = view_pack(dict(kit=armkey, kitClips=clips), arms, None, None, mats, fp, scratch)
            write(dest / ("aim-viewmodel/" + armkey + ".pack"), data, images)
            report["materials"] = mats.report
            del data, images
        if not args.dry_run:
            (dest / "agents/roster-report.json").write_bytes(encode(reports))


def convert_chamber(args):
    src = "Characters/Deadeye/S0"
    root = args.assets / src
    vm = args.reference / "app/site/aim-viewmodel"
    mats = Materials(args.assets, args.metadata, src)
    with tempfile.TemporaryDirectory() as tmp:
        scratch = Path(tmp)
        dest = scratch if args.dry_run else args.out
        for slot, key, name in (("Q", "headhunter", "AB_Deadeye_S0_Q_Skelmesh"),
                                ("X", "tourdeforce", "AB_Deadeye_S0_X_Sniper_Skelmesh")):
            folder = root / ("Ability_" + slot) / "1P"
            files = [root / "1P/Models/FP_Deadeye_S0_Skelmesh.psk", folder / "Models" / (name + ".psk")]
            entries = stage(files, scratch)
            arms, gun = [load(entries[f.stem][1].with_suffix(".json")) for f in files]
            assert all(m["stats"]["reverse"] and len(m["position"]) <= 65536 for m in (arms, gun))
            assert {"Muzzle", "MuzzlePoint", "Reflex"} <= set(skeleton(gun)["names"])
            assert "MasterWeapon" in skeleton(arms)["names"]
            tracks = read_sequences(sorted(p for p in (folder / "Anims").glob("*.psa")
                                           if "Montage" not in p.stem), args, scratch)
            config = dict(kit="chamber-player-arms", chamber=key,
                          anims=args.metadata / folder.relative_to(args.assets) / "Anims")
            blobs, images = view_pack(config, arms, gun, gun, mats, tracks, vm)
            write(dest / "aim-viewmodel" / (key + ".pack"), blobs, images)
            print(key, gun["stats"], len(blobs["aim-viewmodel/" + key + ".json"]["anims"]), "clips")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("assets", type=Path)
    parser.add_argument("metadata", type=Path)
    parser.add_argument("--config", type=Path, default=HERE / "wushu.json")
    parser.add_argument("--out", type=Path, default=NATIVE / "assets-local/content")
    parser.add_argument("--reference", type=Path, default=NATIVE.parent)
    parser.add_argument("--dry-run", action="store_true")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--chamber", action="store_true", help="Headhunter and Tour de Force viewmodels")
    mode.add_argument(
        "--roster", action="store_true", help="Shared movement and seven additional characters"
    )
    args = parser.parse_args()
    if args.chamber:
        return convert_chamber(args)
    if args.roster:
        return convert(args)
    cfg = load(args.config)
    agent = cfg["agent"]
    root = args.assets / cfg["source"]
    effect_files = list((root / "VFX/Meshes").glob("*.pskx"))
    models = {k: root / cfg[k] for k in ("arms", "body", "markers", "thirdMarkers", "prop") if k in cfg}
    core = args.assets / "Characters/_Core/3P/Anims"
    clips = [core / ("TP_Core_" + k + "_LB.psa") for k in cfg["core"]]
    clips += sorted((root / "3P/Anims").glob("*.psa"))
    clips += sorted(root.glob("Ability_*/?P/Anims/**/*.psa"))
    files = list(models.values()) + effect_files + clips
    assert len({p.stem for p in files}) == len(files), "Duplicate asset name"
    assert all(f.is_file() for f in files), [str(f) for f in files if not f.is_file()]
    with tempfile.TemporaryDirectory() as work:
        entries = stage(files, Path(work))
        meshes = {k: load(entries[f.stem][1].with_suffix(".json")) for k, f in models.items()}
        for k, m in meshes.items():
            print(k, m["stats"])
        corrections = (
            checkpoint(args.reference, meshes["body"], meshes["arms"], agent) if agent == "jett" else {}
        )
        tracks = {p.stem: entries[p.stem] for p in clips}
        report = metadata(clips, args.metadata, args.assets, entries, cfg["source"])
        report["corrections"] = corrections
        print("slots", report["slots"], "audio", len(report["audio"]))
        mats = Materials(args.assets, args.metadata, cfg["source"])
        packs = {
            "agents/"
            + agent
            + "-local": body_pack(
                meshes["body"], mats, tracks, report, meshes.get("prop"), meshes.get("thirdMarkers")
            ),
            "aim-viewmodel/"
            + cfg["kit"]: view_pack(
                cfg,
                meshes["arms"],
                meshes.get("prop"),
                meshes.get("markers"),
                mats,
                tracks,
                args.reference / "app/site/aim-viewmodel",
            ),
            "agents/"
            + agent
            + "-effects": effects(
                cfg, entries, root, meshes.get("thirdMarkers"), meshes.get("prop"), tracks, mats, report
            ),
        }
        report["materials"] = mats.report
        report["meshes"] = {f.stem: entries[f.stem][0] for f in [*models.values(), *effect_files]}
        print("rig", report["rig"])
        for key, (blobs, images) in packs.items():
            path = (Path(work) if args.dry_run else args.out) / (key + ".pack")
            write(path, blobs, images)
            print("validated", key, len(blobs), len(images), path.stat().st_size)
        if not args.dry_run:
            dest = args.out / "agents"
            (dest / (agent + "-report.json")).write_text(
                json.dumps(report, indent=2, allow_nan=False), encoding="utf8"
            )
            # Native cue filenames are aliases. No claim of audio equivalence without media.
            bank = (NATIVE / "engine/audio/include/av/audio/ability_cues.hpp").read_text(encoding="utf8")
            missing = [name for name in report["audio"] if name not in bank]
            (dest / (agent + "-audio.txt")).write_text("\n".join(missing) + "\n", encoding="utf8")


if __name__ == "__main__":
    main()
