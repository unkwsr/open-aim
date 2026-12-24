"""Regression checks for self-body projection, materials, magazine windows, reload timings, and motion matching math."""
import importlib
import json
import math
import pathlib
import struct
import sys

import numpy as np

ROOT = pathlib.Path(__file__).resolve().parents[3]
NATIVE = ROOT / "native"
REFERENCE = ROOT
CONTENT = NATIVE / "assets-local/content"
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from agent_pack import validate


def read_blobs(path):
    return {k: bytes(v) for k, v in validate(path)[0].items()}


def quintic_decay(x0, v0, t, duration):
    x = abs(x0)
    v = min(0, v0 if x0 > 0 else -v0)
    if v < 0:
        duration = min(duration, -5 * x / v)
    if not x or t >= duration:
        return 0.
    u = t / duration
    vt = v * duration
    acc = max(0, -8 * vt - 20 * x)
    return math.copysign((1-u)**3 * (x + u*(3*x + vt + u*(6*x + 3*vt + acc/2))), x0)


def surfaces(pk, mesh, names, uv, joints):
    stem = pk.stem.split("-")[0]
    arms = "jett-kit" if stem == "jett" else stem + "-player-arms"
    fp = pk.parent.parent / "aim-viewmodel" / (arms + ".pack")
    for path, prefix, suffix in ((fp, "aim-viewmodel/" + arms + "-", ".png"), (pk, "", "")):
        maps = {}
        blobs, _ = validate(path, textures=maps)
        if prefix:
            spec = json.loads(bytes(blobs["aim-viewmodel/" + arms + ".json"]))["arms"]
            assert (spec["roughness"], spec["metalness"], spec["normalScaleY"]) == (1, 1, -1)
        key = prefix + "orm" + suffix
        srgb, orm = maps[key]
        assert not srgb and not maps[prefix + "normal" + suffix][0]
        srgb, color = maps[prefix + ("color.png" if prefix else "albedo")]
        assert srgb
        backup = path.with_suffix(".pack.bak")
        old = None
        if backup.exists():
            prior = {}
            validate(backup, textures=prior)
            old = prior[key][1]
        if old is not None:
            assert np.array_equal(old[:, :, 2:], orm[:, :, 2:])
            metal = old[:, :, 2] >= 48
            assert np.array_equal(old[:, :, 1][metal], orm[:, :, 1][metal])
    eye = mesh["materials"].get("TP_Core_Eye_MI")
    if not eye:
        assert stem == "cypher"
        return "mask"
    assert eye["alpha"] == [0, 255] and "Translucent" in eye["blend"]
    assert eye["textures"]["overlaytexture"] == "TP_Core_Eye_DF"
    ids = np.array([n.endswith("_Eyeball") for n in names])[joints[:, 0]]
    x, y = np.minimum((uv[ids] * orm.shape[1::-1]).astype(int), np.array(orm.shape[1::-1])-1).T
    ao = orm[y, x, 0]
    assert len(ao) and color[y, x, :3].mean() > 10
    before = round(old[y, x, 0].mean(), 1) if old is not None else "?"
    assert ao.mean() > 200, (pk.name, ao.mean())
    return f"{len(ao)} eyes AO {before}->{ao.mean():.1f}"


def source_stats(root):
    from PIL import Image
    for name in ("Wushu", "Smonk", "Sprinter", "Clay"):
        path = root / "Characters" / name / "S0/3P/Materials" / f"TP_{name}_S0_MRAE.png"
        pixels = np.asarray(Image.open(path).convert("RGB")).reshape(-1, 3)
        print(name, "MRAE min/mean/max", pixels.min(0), pixels.mean(0).round(2), pixels.max(0))


def decode(buf, ch, k, frame, count):
    width = 3 if k == "t" else 4
    off, size = ch[k]
    values = np.frombuffer(buf, "<i2", size // 2, off).reshape(-1, count, width)[frame]
    return values / (ch.get("tScale", 1) if k == "t" else 32767)


def lower_bones(rig):
    mask = np.zeros(len(rig["names"]), bool)
    for j, (name, parent) in enumerate(zip(rig["names"], rig["bind"]["parents"])):
        mask[j] = name in ("Pelvis", "L_Hip", "R_Hip") or (parent >= 0 and mask[parent] and name != "Spine1")
    return mask


def upper_overlay(local, rig, buf, key, phase, lower):
    clip = rig["clips"][key]
    track = rig["tracks"][clip["track"]]
    ids = np.asarray(rig["animated"])[track["moving"]]
    frame = round(phase * (clip["frames"] - 1))
    take = np.array([j < len(local) and not lower[j] and
                     rig["names"][j] not in ("Root", "Skeleton", "Splitter") for j in ids])
    keys = {k: decode(buf, track, k, frame, len(ids))[take] for k in ("t", "q")}
    keys["parents"] = [-1] * int(take.sum())
    local[ids[take]] = importlib.import_module("import-agent").world(keys)


def pitched(world, rig, pitch):
    # Same component-space rotations as Rig::apply_pitch, including inherited rotations.
    result = world.copy()
    parents = rig["bind"]["parents"]
    weights = dict(Spine1=.12, Spine2=.14, Spine3=.17, Spine4=.17, Neck=.2, Head=.2,
                   L_Clavicle=.4, R_Clavicle=.4)
    for j, name in enumerate(rig["names"]):
        if name not in weights:
            continue
        angle = -np.clip(pitch, -1.35, 1.35)*weights[name]
        c, s = np.cos(angle), np.sin(angle)
        rot = np.eye(4)
        rot[:3, :3] = [[c, 0, s], [0, 1, 0], [-s, 0, c]]
        pivot = result[j, :3, 3]
        rot[:3, 3] = pivot - rot[:3, :3] @ pivot
        chain = [j]
        for k in range(j+1, len(parents)):
            if parents[k] in chain:
                chain.append(k)
        result[chain] = rot @ result[chain]
    return result


def check_splitter(names, parents):
    parent = lambda n: names[parents[names.index(n)]]
    assert (parent("Splitter"), parent("Pelvis"), parent("Spine1"), parent("Spine2")) == (
        "Root", "Splitter", "Splitter", "Spine1")
    assert parent("L_Hip") == "Pelvis" and parent("R_Hip") == "Pelvis"


def test_bot_rigs():
    stock, catalog = importlib.import_module("import-agent").reference_tables(REFERENCE)
    check_splitter(stock["names"], stock["bind"]["parents"])
    checked = []
    for name, row in catalog.items():
        path = REFERENCE / "base/aim-agents" / row["bin"]
        if not path.is_file():
            continue
        data = path.read_bytes()
        count = len(stock["names"])
        start = row["layout"][6]
        assert len(data) >= start + 64 * count
        matrices = np.frombuffer(data, "<f4", count * 16, start).reshape(-1, 4, 4)
        assert np.isfinite(matrices).all() and np.min(np.abs(np.linalg.det(matrices))) > .01, name
        checked.append(name)
    assert "sova" in checked
    print(f"PASS: {len(checked)} stock bot palettes, including Sova, share {count} ordered bone slots")


def add_landing(local, rig, buf, which, reference, phase):
    ax = importlib.import_module("import-agent")
    lower = lower_bones(rig)
    lower[rig["names"].index("Splitter")] = True
    def track(name, u):
        clip = rig["clips"][name]
        t = rig["tracks"][clip["track"]]
        ids = np.asarray(rig["animated"])[t["moving"]]
        take = lower[ids]
        frame = round((clip["frames"]-1)*u)
        vals = {k: decode(buf,t,k,frame,len(ids))[take] for k in ("t","q")}
        return ids[take], vals
    ids, b = track(reference, 0)
    sel, a = track(which, phase)
    assert np.array_equal(ids, sel)
    # Runtime local-space delta: normalized identity->delta, then pre-multiply.
    qa = a["q"] / np.linalg.norm(a["q"], axis=1, keepdims=True)
    qb = b["q"] / np.linalg.norm(b["q"], axis=1, keepdims=True)
    qb[:, :3] *= -1
    xyz = qa[:, 3:] * qb[:, :3] + qb[:, 3:] * qa[:, :3] + np.cross(qa[:, :3], qb[:, :3])
    w = qa[:, 3] * qb[:, 3] - np.sum(qa[:, :3] * qb[:, :3], axis=1)
    delta = np.column_stack((xyz, w))
    delta[w < 0] *= -1
    blended = .65 * delta + np.array([0, 0, 0, .35])
    rotation = ax.world(dict(parents=[-1]*len(ids), t=np.zeros((len(ids), 3)), q=blended))[:, :3, :3]
    local[ids, :3, :3] = rotation @ local[ids, :3, :3]
    local[ids, :3, 3] += .65 * (a["t"] - b["t"])


def samples():
    # Decode the stock animated slots and the local core LB tracks in their respective orders.
    ax = importlib.import_module("import-agent")
    stock = ax.reference_tables(REFERENCE)[0]
    data = (REFERENCE / "app/site/next/js/CnrSARj_.models.bin").read_bytes()
    blobs = read_blobs(CONTENT / "agents/core-motion.pack")
    rig = json.loads(blobs["rig.json"])
    assert rig["names"] == stock["names"]
    heights = json.loads((NATIVE / "data/rulesets/upstream.json").read_bytes())["eye"]
    gun = read_blobs(CONTENT / "equipment/weapon-vandal.pack")
    weapon = json.loads(gun["rig.json"])
    assert weapon["names"][:len(rig["names"])] == rig["names"]
    lower_mask = lower_bones(rig)
    blendspace_bones = np.asarray(stock["animated"])[json.loads(blobs["locomotion.json"])["legs"]["slots"]]
    for action, clip in (("stand", "Idle"), ("walk", "WalkN_260"), ("run", "RunN"),
                         ("strafe-left", "RunW"), ("strafe-right", "RunE"),
                         ("crouch", "CrouchIdle"), ("jump", "Jump"), ("turn", "TurnE45"),
                         ("crouch-turn", "CrouchTurnW90"), ("land", "JumpLand"),
                         ("crouch-land", "CrouchPose")):
        crouch = action.startswith("crouch")
        base = stock["clips"]["crouch" if crouch else "stand" if action in ("turn", "land") else "run" if action.startswith("strafe") else action]
        key = f"TP_Core_{clip}_LB"
        track = rig["tracks"][key]
        for phase in (0., .25, .5, .75):
            frame = round(phase * (rig["clips"][key]["frames"] - 1))
            if action == "jump":
                # First-person takeoff samples from .05 s until falling at air_time .32.
                frame = round((.05 + .4 * phase) * (rig["clips"][key]["frames"]-1) / rig["clips"][key]["duration"])
            pose = dict(parents=[-1] * len(rig["names"]))
            for k, width in (("t", 3), ("q", 4)):
                values = np.array(rig["bind"]["local" + k.upper()], float).reshape(-1, width)
                values[stock["animated"]] = decode(data, stock["bases"][base["base"]], k, 0, len(stock["animated"]))
                moving = track["moving"]
                ids = np.asarray(rig["animated"])[moving]
                take = (np.isin(ids, blendspace_bones) if action in ("walk", "run") or action.startswith("strafe")
                        else lower_mask[ids] | (ids == rig["names"].index("Splitter")))
                values[ids[take]] = decode(blobs["models.bin"], track, k, frame, len(moving))[take]
                pose[k] = values
            shared = np.array(ax.world(pose))
            if action.endswith("land"):
                add_landing(shared, rig, blobs["models.bin"], "TP_Core_Crouch_JumpLandAdd" if crouch else "TP_Core_JumpLandAdd_LB",
                            "TP_Core_CrouchPose" if crouch else "TP_Core_IdlePose_LB", phase)
            clip_name = "TP_crouch" if crouch and "TP_crouch" in weapon["clips"] else "TP_idle"
            upper_overlay(shared, weapon, gun["models.bin"], clip_name, phase, lower_mask)
            yield action, heights["crouch" if crouch else "stand"] + base["ground"], rig, shared, phase


def project(rig, pos, full, keep, wgt, jnt, inv, poses, jett, waist_profile=False):
    import re
    config = (NATIVE / "engine/core/include/av/core/self_body.hpp").read_text()
    distance = float(re.search(r"distance_cm = ([\d.]+)", config)[1]) / 100
    radius = float(re.search(r"eye_clip_radius = ([\d.]+)", config)[1])
    ids = np.unique(full[keep])
    # Edges of the self-body cut adjacent to rejected triangles, including UV splits.
    local_ids = np.full(len(pos), -1)
    local_ids[ids] = np.arange(len(ids))
    rejected = local_ids[full[~keep]]
    cut = rejected[(rejected >= 0).sum(axis=1) == 2]
    cut = cut[cut >= 0].reshape(-1, 2)
    rim = np.unique(cut[pos[ids[cut], 2].min(axis=1) > 140])
    assert len(rim)
    p = np.column_stack((pos[ids], np.ones(len(ids))))
    names, parents = rig["names"], rig["bind"]["parents"]
    local = np.array(importlib.import_module("import-agent").world(dict(
        parents=[-1]*len(names), t=rig["bind"]["localT"], q=rig["bind"]["localQ"])))
    counts = []
    by_stance = {}
    min_dist = 10
    margin = 10
    samples = list(poses)
    if jett:
        for clip in ("Idle", "Equip", "QuickEquip", "Attack01", "Attack02", "RightClickAttack"):
            samples.extend((clip + "/" + a, h, c, m, t) for a, h, c, m, t in poses)
    lower = lower_bones(rig)
    # Exercise the grounded aim twist at both limits as well as a centered camera.
    for action, eye, core, pose, phase, yaw in (
        (*sample, yaw) for sample in samples
        for yaw in ((-np.pi/4, 0., np.pi/4) if sample[0].endswith(("stand", "crouch")) else (0.,))
    ):
        world = local.copy()
        for j, (name, parent) in enumerate(zip(names, parents)):
            if name in core["names"]:
                src = core["names"].index(name)
                b = core["bind"]["parents"][src]
                if (parent < 0 and b < 0) or (parent >= 0 and b >= 0 and names[parent] == core["names"][b]):
                    world[j] = pose[src]
            delta = rig["corrections"].get(name)
            if delta:
                world[j, :3, 3] += delta["offset"]
                world[j, :3, :3] = np.reshape(delta["basis"], (3, 3)).T @ world[j, :3, :3]
        if "/" in action:
            clip = action.split("/")[0]
            planted = lower.copy()
            planted[names.index("Splitter")] = True
            before = world[planted]
            upper_overlay(world, rig, jett, "TP_Wushu_S0_X_" + clip + "_UB", phase, lower)
            assert np.array_equal(before, world[planted]), action
        for j, parent in enumerate(parents):
            if parent >= 0:
                world[j] = world[parent] @ world[j]
        if yaw:
            cs, sn = math.cos(yaw), math.sin(yaw)
            turn = np.array([[cs, -sn, 0], [sn, cs, 0], [0, 0, 1]])
            pivot = world[names.index("Spine1"), :3, 3].copy()
            world[lower, :3] = turn @ world[lower, :3]
            world[~lower, :3, 3] += turn @ pivot - pivot
        row = []
        for pitch in np.radians([-45, -70, -89]):
            skin = pitched(world, rig, pitch) @ inv.transpose(0, 2, 1)
            f, x, y = np.einsum("nk,nkij,nj->ni", wgt[ids], skin[jnt[ids], :3], p).T * .01
            y -= eye
            dist = np.sqrt(f*f+x*x+y*y)
            assert np.isfinite(dist).all()
            min_dist = min(min_dist, dist.min())
            u = np.clip((-y-.11)/.72, 0, 1)
            f -= .61 * (1-u*u*(3-2*u))
            if waist_profile:
                h = np.clip((p[:, 2]-70)/75, 0, 1)
                down = np.clip((-np.degrees(pitch)-45)/35, 0, 1)
                f -= .09 * h*h*(3-2*h) * down*down*(3-2*down)
            depth = f*np.cos(pitch) + y*np.sin(pitch)
            z = np.maximum(.1, depth)
            scale = z / (z + distance)
            up = (y*np.cos(pitch) - f*np.sin(pitch)) * scale
            half = depth * np.tan(np.radians(103/2))
            v = np.clip((p[:, 2]-110)/41, 0, 1)
            up -= v*v*(3-2*v)*np.maximum(0, up + 1.4*half*9/16)
            visible = (depth > .1) & (dist >= radius) & (abs(x)*scale < half) & (abs(up) < half * 9/16)
            if pitch < -1.5:
                assert visible[p[:, 2] > 110].any() and visible[p[:, 2] < 35].any(), (action, phase)
                for sign in (-1, 1):
                    assert visible[(p[:, 2] < 30) & (sign*p[:, 1] > 0)].any(), (action, phase, sign)
                front = rim[depth[rim] > .1]
                if len(front):
                    margin = min(margin, (-up[front] / (half[front]*9/16) - 1).min())
            row.append(int(visible.sum()))
        counts.append(row)
        name = action.rsplit("/", 1)[-1]
        group = "move" if name in ("run", "walk", "strafe-left", "strafe-right") else name
        by_stance.setdefault(group, []).append(row)
    summary = {k: np.min(by_stance[k], axis=0).tolist() for k in ("stand", "move", "crouch")}
    assert margin > 0 and np.min(counts, axis=0)[1] > 0, (min_dist, margin)
    return np.min(counts, axis=0), np.max(counts, axis=0), min_dist, margin, summary


def test_agent_body_and_skinning():
    packs = sorted((CONTENT / "agents").glob("*-local.pack"))
    assert len(packs) == 8, len(packs)
    poses = list(samples())
    for pk in packs:
        blobs = read_blobs(pk)
        rig = json.loads(blobs["rig.json"])
        mesh = json.loads(blobs["mesh.json"])
        mb = blobs["mesh.bin"]
        names, parents = rig["names"], rig["bind"]["parents"]
        check_splitter(names, parents)
        at, nv, nt = mesh["layout"], mesh["verts"], mesh["tris"]
        pos = np.frombuffer(mb, "<i2", nv * 3, at[0]).reshape(nv, 3) / 10.0
        nrm = np.frombuffer(mb, "<i1", nv * 3, at[1]).reshape(nv, 3) / 127.0
        jnt = np.frombuffer(mb, "<u1", nv * 4, at[3]).reshape(nv, 4)
        wgt = np.frombuffer(mb, "<u1", nv * 4, at[4]).reshape(nv, 4) / 255.0
        idx = np.frombuffer(mb, "<u2", nt * 3, at[5]).reshape(nt, 3)
        inv_bind = np.frombuffer(mb, "<f4", len(names) * 16, at[6]).reshape(len(names), 4, 4)

        assert np.isfinite(pos).all() and np.isfinite(nrm).all() and np.isfinite(inv_bind).all()
        assert np.allclose(wgt.sum(axis=1), 1.0, atol=0.02), pk.name

        t = np.array(rig["bind"]["localT"]).reshape(-1, 3)
        q = np.array(rig["bind"]["localQ"]).reshape(-1, 4)
        W = np.zeros((len(names), 4, 4))
        for i in range(len(names)):
            x, y, z, w = q[i]
            R = np.array([
                [1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)],
            ])
            M = np.eye(4); M[:3, :3] = R; M[:3, 3] = t[i]
            W[i] = W[parents[i]] @ M if parents[i] >= 0 else M
        ib_err = np.abs(W @ np.transpose(inv_bind, (0, 2, 1)) - np.eye(4)).max()
        assert ib_err < 1e-4, (pk.name, ib_err)

        hidden = np.zeros(len(names), bool)
        for j, name in enumerate(names):
            hidden[j] = ((parents[j] >= 0 and hidden[parents[j]]) or
                         name in ("Neck", "Head", "Collar", "RocketLauncher") or
                         name.endswith(("_Clavicle", "_Shoulder", "_Armpit", "_UpperArm",
                                        "_Forearm", "_Hand", "_ShoulderPad")) or "Shoulder_Twst" in name)
        assert jnt.max() < len(names) <= 256 and idx.max() < nv
        cut = (hidden[jnt]*wgt).sum(1)
        waist = pk.stem in ("chamber-local", "cypher-local", "iso-local", "jett-local",
                            "neon-local", "raze-local", "reyna-local", "smonk-local")
        assert waist, f"Unverified local self-body profile: {pk.stem}"
        allowed = ((np.rint(cut*255) < 100) if waist else (cut <= .15)) & (pos[:, 2] <= 163)
        edges = pos[idx] - pos[np.roll(idx, 1, axis=1)]
        keep = allowed[idx].all(1) & ((edges**2).sum(2) <= 625).all(1)
        legacy = ((cut <= .15) & (pos[:, 2] <= 163))[idx].all(1) & ((edges**2).sum(2) <= 625).all(1)
        assert np.all(~legacy | keep), (pk.name, "lost a legacy triangle")
        assert 1500 <= keep.sum() < nt and pos[idx[keep], 2].max() > 135
        uv = np.frombuffer(mb, "<u2", nv * 2, at[2]).reshape(-1, 2) / 65535
        eyes = surfaces(pk, mesh, names, uv, jnt)
        counts, peak, distance, margin, summary = project(
            rig, pos, idx, keep, wgt, jnt, inv_bind, poses, blobs["models.bin"] if pk.stem == "jett-local" else None, waist)
        print(pk.stem, f"{keep.sum()}/{nt}", counts, peak, f"nearest {distance:.3f}m rim {margin:.3f}", eyes)
        print("PROJECTION", pk.stem, json.dumps(summary, separators=(",", ":")))


def check_insert_frames(stem, doc, buf):
    import re
    # Compare the game schedule with the decoded GN tracks, independent of render FPS.
    header = (NATIVE / "engine/core/include/av/core/reload_timing.hpp").read_text()
    row = next(line for line in header.splitlines() if f'id == "{stem}"' in line and "{" in line.split("return")[-1])
    cues = re.findall(r"\{([0-9, ]+)\}", row)
    assert len(cues) == (2 if stem == "outlaw" else 1)
    names = doc["gun"]["skeleton"]["names"]
    if stem in ("outlaw", "marshal"):
        off, size = doc["offsets"]["reloadRound.mesh"]
        nv = doc["reloadRound"]["verts"]
        ids = np.frombuffer(buf, "u1", nv*4, off+32*nv).reshape(nv, 4)
        assert nv and size > 40*nv and np.all(ids[:, 0] == names.index("Bullet3" if stem == "outlaw" else "Bullet"))
    if stem == "bucky":
        # The in-hand prop is a single Shorty shell. Bullet2..4 are not ammo counters.
        assert doc.get("reloadRoundWindow") == [15 / 130, 30 / 130], "missing Bucky shell window"
        part = doc["reloadRound"]
        nv, nt = part["verts"], part["tris"]
        off, size = doc["offsets"]["reloadRound.mesh"]
        assert (nv, nt) == (38, 72) and size == nv * 40 + nt * 6
        joints = np.frombuffer(buf, "u1", nv * 4, off + nv * 32).reshape(nv, 4)
        weights = np.frombuffer(buf, "u1", nv * 4, off + nv * 36).reshape(nv, 4)
        assert np.all(joints[:, 0] == names.index("Bullet")) and np.all(weights == [255, 0, 0, 0])
        indices = np.frombuffer(buf, "<u2", nt * 3, off + nv * 40)
        assert len(np.unique(indices)) == nv and indices.max() < nv
        group, = part["groups"]
        assert group["start"] == 0 and group["count"] == len(indices)
        assert 0 <= group["materialIndex"] < len(doc["skinMaterials"])
        # Preserve the measured grip offset in socket space, not a screen-space nudge.
        bind = importlib.import_module("import-agent").world(doc["gun"]["skeleton"])[names.index("Bullet")]
        pos = np.frombuffer(buf, "<f4", nv * 3, off).reshape(-1, 3)
        local = (pos - bind[:3, 3]) @ bind[:3, :3]
        np.testing.assert_allclose((local.min(0) + local.max(0)) / 2, [-1.25, 0, 0], atol=.03)
    if stem == "shorty":
        assert doc["reloadRoundWindow"] == [37 / 160, 60 / 160]
        start, size = doc["offsets"]["reloadRound.mesh"]
        nv = doc["reloadRound"]["verts"]
        ix = np.frombuffer(buf, "u1", nv*4, start+32*nv).reshape(nv, 4)
        assert set(ix[:, 0]) == {names.index("Bullet"), names.index("Bullet2")}
        assert size == nv*40 + doc["reloadRound"]["tris"]*6
    for spec in cues:
        seat, active, last, *second = map(int, spec.split(","))
        key = "gunReloadEmpty" if second else "gunReload"
        clip = doc["anims"][key]
        assert 0 < seat <= active <= last == clip["frames"]-1, stem
        off, size = doc["offsets"][key + ".anim"]
        raw = np.frombuffer(buf, "<f4", size//4, off).reshape(last+1, len(clip["bones"]), 10)
        assert np.isfinite(raw).all()
        def settled(track):
            change = ((np.linalg.norm(track[:, :, :3]-track[-1, :, :3], axis=2) > .15)
                      | (np.abs((track[:, :, 3:7]*track[-1, :, 3:7]).sum(axis=2)) < np.cos(np.radians(.5)/2))
                      | (np.abs(track[:, :, 7:]-track[-1, :, 7:]).max(axis=2) > .005))
            frames = np.flatnonzero(change.any(axis=1))
            return (int(frames[-1])+1)/(len(track)-1) if len(frames) else 0.
        arms_key = "armsReloadEmpty" if second else "armsReload"
        arms = doc["anims"][arms_key]
        ao, az = doc["offsets"][arms_key + ".anim"]
        other = np.frombuffer(buf, "<f4", az//4, ao).reshape(arms["frames"], len(arms["bones"]), 10)
        boundary = int(np.ceil(max(settled(raw), settled(other))*last - 1e-8))
        # Marshal and empty Outlaw retain their authored terminal cues.
        tolerance = 2 if stem in ("marshal", "outlaw") else 0
        assert abs(boundary-active) <= tolerance, (stem, boundary, active)
        if stem == "bandit":
            # This is the authored seat pose, not wall time on the first-person display clock.
            # Confirm that only thumb-pad deformation outlives the visible grip motion.
            arm_names = doc["arms"]["skeleton"]["names"]
            grip = [arm_names[i] not in ("L_Thumb_Pad", "R_Thumb_Pad") for i in arms["bones"]]
            assert (seat, active, last) == (48, 146, 152) and arms["frames"] == 153
            assert round(settled(other[:, grip]) * last) == 104
            assert round(settled(raw) * last) == 90

        def bone(name):
            return raw[:, clip["bones"].index(names.index(name))]

        if stem == "outlaw":
            if not second:
                assert np.array_equal(bone("Bullet")[-2], bone("Bullet")[-1])
            # The live chamber is open when the rounds enter. It closes much later.
            for name, f in ([("Bullet2", seat), ("Bullet", second[0])] if second else [("Bullet3", seat)]):
                v = bone(name)[:, :3]
                assert np.linalg.norm(v[f-1]-v[f]) > .5 and np.linalg.norm(v[f+1]-v[f]) < .02
        elif stem in ("bucky", "marshal", "shorty", "sheriff", "odin"):
            v = bone("Bullet2" if stem == "shorty" else "Bullet")[:, :3]
            assert np.linalg.norm(v[seat]-v[seat-1]) > np.linalg.norm(v[seat+1]-v[seat]), stem
        else:
            v = bone("Magazine_Extra" if stem == "warden" else "Magazine_Main")
            distance = np.linalg.norm(v[:, :3]-v[-1, :3], axis=1)
            alignment = abs(v[:, 3:7] @ v[-1, 3:7])
            assert np.where((distance > .25) | (alignment < .999))[0][-1]+1 == seat, stem
            if stem == "warden":
                release = round(doc["spareWindow"][1]*last)
                assert doc["magazineWindow"] == [seat/last, release/last]
                assert np.array_equal(v[release-1:], bone("Magazine_Main")[release-1:])


def check_judge_grip(doc, buf, equip, equip_buf):
    ax = importlib.import_module("import-agent")
    arm, gun = (doc[k]["skeleton"] for k in ("arms", "gun"))
    mount = ax.world(dict(parents=[-1], t=[0, 0, 0], q=doc["attach"]["q"]))[0]

    def pose(rig, desc, data, key, frame):
        t = np.reshape(rig["t"], (-1, 3)).copy()
        q = np.reshape(rig["q"], (-1, 4)).copy()
        c = desc.get("anims", desc).get(key)
        if c:
            off, length = desc["offsets"][key + ".anim"]
            v = np.frombuffer(data, "<f4", length // 4, off).reshape(c["frames"], len(c["bones"]), 10)[frame]
            t[c["bones"]], q[c["bones"]] = v[:, :3], v[:, 3:7]
        # Named player arms retain bind scale when remapped by the renderer.
        return ax.world(dict(t=t, q=q, parents=rig["parents"]))

    def verts(part):
        n = doc[part]["verts"]
        o = doc["offsets"][part + ".mesh"][0]
        return (np.frombuffer(buf, "<f4", n*3, o).reshape(n, 3),
                np.frombuffer(buf, "u1", n*4, o+32*n).reshape(n, 4),
                np.frombuffer(buf, "u1", n*4, o+36*n).reshape(n, 4) / 255.)

    geom, gj, gwt = verts("gun")
    hands, aj, awt = verts("arms")
    _, mj, mwt = verts("magazine")
    weighted = np.unique(np.r_[gj[gwt > 0], mj[mwt > 0]])
    idle = pose(gun, doc, buf, "gunIdle", 0)
    drawn = pose(gun, equip, equip_buf, "gun", -1)
    assert np.allclose(idle[weighted], drawn[weighted], atol=.05), "Judge parts jump after equip"

    # Check the mesh surface, not the distance between two unrelated bone pivots.
    handle = gun["names"].index("Charging_Handle")
    primary = aj[np.arange(len(aj)), awt.argmax(1)]
    skin = np.array([n.startswith(("L_Index", "L_Middle", "L_Ring", "L_Thumb", "L_Pinky", "L_Hand"))
                     for n in arm["names"]])[primary]
    hj, hw = aj[skin], awt[skin]
    glove = np.c_[hands[skin], np.ones(skin.sum())]
    rail = geom[gj[np.arange(len(gj)), gwt.argmax(1)] == handle]
    assert len(glove) and len(rail)
    ai, gi = np.linalg.inv(ax.world(arm)), np.linalg.inv(ax.world(gun))
    a = pose(arm, doc, buf, "armsIdle", 0)
    attach = a[arm["names"].index(doc["attach"]["bone"])] @ mount
    posed = np.einsum("vbij,vj,vb->vi", (np.linalg.inv(attach) @ a @ ai)[hj][:, :, :3], glove, hw)
    for finger in ("Index", "Middle", "Ring", "Pinky"):
        tip = posed[primary[skin] == arm["names"].index("L_" + finger + "3")]
        nearby = geom[np.all(np.abs(geom - tip.mean(0)) < [8., 6., 6.], axis=1)]
        assert len(tip) and len(nearby)
        assert np.min(np.linalg.norm(tip[:, None] - nearby, axis=2)) < .8, finger
        # A fingertip hovering over the top can still be near a corner. The
        # holding pose wraps around the side wall, below its upper silhouette.
        side = geom[(abs(geom[:, 0] - tip[:, 0].mean()) < 4.) & (abs(geom[:, 1]) < 4.)]
        assert len(side) and np.quantile(tip[:, 2], .9) < side[:, 2].max() - 1., finger
    tab = rail[rail[:, 2] > 13.]  # exposed moving tab, not the long rail underneath
    for f in range(91, 110):
        a = pose(arm, doc, buf, "armsReload", f)
        g = pose(gun, doc, buf, "gunReload", f)
        pal = a[arm["names"].index(doc["attach"]["bone"])] @ mount @ g[handle] @ gi[handle]
        glove_pos = np.einsum("vbij,vj,vb->vi", (np.linalg.inv(pal) @ a @ ai)[hj][:, :, :3], glove, hw)
        # One glove vertex near the tab does not prove a pinch. Check both
        # pads independently and make sure they reach opposite sides.
        pads = [glove_pos[primary[skin] == arm["names"].index("L_" + digit + "3")]
                for digit in ("Thumb", "Index")]
        for pad in pads:
            gap = np.linalg.norm(pad[:, None] - tab, axis=2).min()
            assert gap < .75, (f, gap)
        assert pads[0][:, 1].mean() > 0 > pads[1][:, 1].mean(), f


def check_sheriff_draw(doc, equip, buf):
    ax = importlib.import_module("import-agent")
    arm, gun = (doc[k]["skeleton"] for k in ("arms", "gun"))
    mount = ax.world(dict(parents=[-1], t=[0, 0, 0], q=doc["attach"]["q"]))[0]
    def pose(part, rig, frame):
        clip = equip[part]
        offset, size = equip["offsets"][part + ".anim"]
        keys = np.frombuffer(buf, "<f4", size // 4, offset).reshape(clip["frames"], len(clip["bones"]), 10)[frame]
        t = np.reshape(rig["t"], (-1, 3)).copy()
        q = np.reshape(rig["q"], (-1, 4)).copy()
        t[clip["bones"]], q[clip["bones"]] = keys[:, :3], keys[:, 3:7]
        return ax.world(dict(parents=rig["parents"], t=t, q=q))
    for frame, limit in ((32, .55), (33, .6), (35, .72)):
        aw = pose("arms", arm, frame)
        gw = aw[arm["names"].index(doc["attach"]["bone"])] @ mount @ pose("gun", gun, frame)
        pad = aw[arm["names"].index("R_Thumb3")] @ [-2.7, .97, 0., 1.]
        tab = gw[gun["names"].index("Hammer")] @ [-5.06, -.62, .65, 1.]
        assert np.linalg.norm(pad-tab) < limit, ("Sheriff draw pad markers, cm", frame, np.linalg.norm(pad-tab))


def test_magazines_and_reload_timings():
    expected = {
        "classic": 1.75, "shorty": 1.75, "frenzy": 1.5, "ghost": 1.5, "bandit": 1.5,
        "sheriff": 2.25, "stinger": 2.25, "spectre": 2.25, "judge": 2.2,
        "bulldog": 2.5, "guardian": 2.5, "warden": 2.5, "phantom": 2.5, "default-vandal": 2.5,
        "ares": 3.25, "odin": 5.0, "operator": 3.7, "outlaw": 3.8,
        "marshal": 2.5, "bucky": 2.5,
    }
    vm = CONTENT / "aim-viewmodel"
    for stem, target in expected.items():
        pk = vm / f"{stem}.pack"
        blobs = read_blobs(pk)
        doc = json.loads(blobs[f"aim-viewmodel/{stem}.json"])
        check_insert_frames(stem, doc, blobs[f"aim-viewmodel/{stem}.bin"])
        if stem == "judge":
            check_judge_grip(doc, blobs["aim-viewmodel/judge.bin"],
                             json.loads(blobs["aim-viewmodel/judge.equip.json"]),
                             blobs["aim-viewmodel/judge.equip.bin"])
        if stem == "sheriff":
            check_sheriff_draw(doc, json.loads(blobs["aim-viewmodel/sheriff.equip.json"]),
                               blobs["aim-viewmodel/sheriff.equip.bin"])
        assert abs(doc["reloadSeconds"] - target) <= 0.05, (stem, doc["reloadSeconds"], target)
        key = "vandal" if stem == "default-vandal" else stem
        rig = json.loads(read_blobs(vm.parent / "equipment" / ("weapon-" + key + ".pack"))["rig.json"])
        for action in (("reload", "empty") if key == "outlaw" else ("reload",)):
            pair = [rig["clips"][layer + "_" + action] for layer in ("TP", "GN")]
            assert all(x["duration"] > 0 and x["frames"] > 1 for x in pair), (key, action)
            if key in ("bucky", "shorty", "outlaw"):
                frames = {"bucky": 62, "shorty": 60, "outlaw": 124 if action == "empty" else 81}[key]
                assert all(x["frames"] == frames for x in pair), (key, action, pair)
        if stem in ("default-vandal", "warden"):
            assert "magazine" in doc and "magazineSpare" in doc, stem
            assert doc["magazineWindow"][1] > doc["magazineWindow"][0], (stem, doc["magazineWindow"])
            assert doc["spareWindow"][1] > doc["spareWindow"][0], (stem, doc["spareWindow"])
        if stem in ("bucky", "marshal"):
            loops = doc["reloadLoops"]
            frames = {role: [round(t*60) for t in values] for role, values in loops.items()}
            assert frames == ({"body": [14, 42], "gun": [14, 42]} if stem == "bucky" else
                              {"body": [16, 48], "gun": [16, 52]})
            assert abs(loops["body"][1] / doc["anims"]["armsReload"]["duration"] - doc["reloadLoopPhase"]) < .0001
        if stem == "outlaw":
            assert "armsReloadEmpty" in doc["anims"] and "gunReloadEmpty" in doc["anims"]
        if stem not in ("odin", "sheriff", "bucky", "marshal", "outlaw", "shorty") and "magazine" in doc:
            assert doc["magazineWindow"][1] > doc["magazineWindow"][0], (stem, doc["magazineWindow"])
    print(f"PASS: magazine windows and reload timings verified on {len(expected)}/20 S0 packs")


def test_turn_profiles():
    # Keep baked visual-step timing tied to the actual LB overlay; no pose search on game frames.
    import re
    ax = importlib.import_module("import-agent")
    src = (NATIVE / "engine/render/agents/planted_turn.hpp").read_text()
    rows = re.findall(r"\{(\.\d+)f, (\.\d+)f, (\.\d+)f, (\d+), (\d+)\}", src)
    keys = re.findall(r'"(TP_Core_(?:Crouch)?Turn[EW]\d+_LB)"', src)
    assert len(rows) == len(keys) == len(set(keys)) == 16
    blobs = read_blobs(CONTENT / "agents/core-motion.pack")
    rig = json.loads(blobs["rig.json"])
    names, parents = rig["names"], rig["bind"]["parents"]
    lower = lower_bones(rig)
    lower[names.index("Splitter")] = True
    ankles = [names.index("L_Foot"), names.index("R_Foot")]
    for key, row in zip(keys, rows):
        clip = rig["clips"][key]
        assert clip["frames"] == 31 and abs(clip["duration"] - 1.) < 1e-5, key
        track = rig["tracks"][clip["track"]]
        ids = np.asarray(rig["animated"])[track["moving"]]
        take = lower[ids]
        samples = []
        for f in range(clip["frames"]):
            pose = {"parents": parents}
            for k, width in (("t",3),("q",4)):
                values = np.asarray(rig["bind"]["local"+k.upper()], float).reshape(-1,width).copy()
                values[ids[take]] = decode(blobs["models.bin"],track,k,f,len(ids))[take]
                pose[k] = values
            samples.append(ax.world(pose)[ankles, :3, 3])
        feet = np.asarray(samples)
        travel = np.r_[0., np.cumsum(np.linalg.norm(np.diff(feet,axis=0),axis=-1).sum(axis=1))]
        curve = np.interp([7.5,15,22.5],np.arange(31),travel / travel[-1])
        np.testing.assert_allclose(curve, np.asarray(row[:3],float), atol=.00051, err_msg=key)
        speed = np.linalg.norm(np.gradient(feet,axis=0),axis=-1)
        height = feet[:,:,2] - feet[:,:,2].min(axis=0)
        cost = (speed + .15*height).min(axis=1)
        assert [a+np.argmin(cost[a:b]) for a,b in [(6,15),(16,25)]] == list(map(int,row[3:])), key
    print("16 planted-turn profiles match the packed ankle tracks")


def test_inertialization_and_motion_features():
    for x0 in (-15.0, 12.0, 0.5):
        for v0 in (-400., -20.0, 0.0, 15.0, 400.):
            t1 = 0.12
            prev = quintic_decay(x0, v0, 0.0, t1)
            assert math.isclose(prev, x0, abs_tol=1e-6)
            assert quintic_decay(x0, v0, t1, t1) == 0.0
            for k in range(1, 20):
                val = quintic_decay(x0, v0, k * t1 / 20.0, t1)
                assert math.isfinite(val)
                assert abs(val) <= abs(prev) + 1e-6 and val*x0 >= 0
                prev = val

    # Ensure core-motion.pack contains all clips referenced by agent_renderer.cpp.
    cm = CONTENT / "agents/core-motion.pack"
    rig = json.loads(read_blobs(cm)["rig.json"])
    clips = rig["clips"]
    required = (
        "TP_Core_Idle_LB", "TP_Core_CrouchIdle_LB", "TP_Core_Jump_LB",
        "TP_Core_JumpN_LB", "TP_Core_JumpE_LB", "TP_Core_JumpS_LB", "TP_Core_JumpW_LB",
        "TP_Core_Crouch_Jump_LB", "TP_Core_Falling_LB", "TP_Core_CrouchFalling_LB",
        "TP_Core_JumpLand_LB", "TP_Core_JumpLandAdd_LB", "TP_Core_HitReact_Body_Front_UB",
        "TP_Core_TurnE45_LB", "TP_Core_TurnW45_LB", "TP_Core_CrouchTurnE45_LB", "TP_Core_CrouchTurnW45_LB",
    )
    missing = [k for k in required if k not in clips]
    assert not missing, f"Missing clips in core-motion.pack: {missing}"
    print(f"PASS: inertializer curve and {len(required)}/{len(required)} core-motion clips verified")


def run_motion_stress(executable):
    """Stage only the validated rig blobs used by the standalone C++ CPU test."""
    import subprocess
    import tempfile
    agents = CONTENT / "agents"
    executable = pathlib.Path(executable).resolve(strict=True)
    with tempfile.TemporaryDirectory() as tmp:
        root = pathlib.Path(tmp)
        def stage(path, directory, keys):
            blobs, _ = validate(path)
            directory.mkdir(exist_ok=True, parents=True)
            for key in keys:
                (directory / key).write_bytes(blobs[key])
        stage(agents / "core-motion.pack", root, ("rig.json","models.bin","locomotion.json"))
        for path in sorted(agents.glob("*-local.pack")):
            stage(path, root / "models" / path.stem, ("rig.json","models.bin"))
        subprocess.run([str(executable), str(root)], check=True)


if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=pathlib.Path, nargs="?", help="Optional source texture statistics")
    parser.add_argument("--reference", type=pathlib.Path, default=REFERENCE)
    parser.add_argument("--content", type=pathlib.Path, default=CONTENT)
    parser.add_argument("--stress-exe", type=pathlib.Path)
    args = parser.parse_args()
    REFERENCE, CONTENT = args.reference, args.content
    if args.stress_exe:
        run_motion_stress(args.stress_exe)
        sys.exit(0)
    if args.source:
        source_stats(args.source)
    test_bot_rigs()
    test_agent_body_and_skinning()
    test_magazines_and_reload_timings()
    test_inertialization_and_motion_features()
    test_turn_profiles()
