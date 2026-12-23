"""Import stock guns and the third-person knife from two parallel ActorX/FModel exports."""
import argparse
import importlib
import re
import tempfile
from pathlib import Path

import numpy as np
from PIL import Image, ImageChops

from agent_pack import encode, write

ax = importlib.import_module("import-agent")
NATIVE = ax.NATIVE
VM = NATIVE.parent / "app/site/aim-viewmodel"
IDS = dict(zip(
    "HMG LMG AK BattleRifle Burst Carbine AutoShotgun PumpShotgun AutoPistol BasePistol Compact Luger "
    "Revolver Slim Boltsniper DMR Doublesniper Leversniper MP5 Vector Melee".split(),
    "odin ares vandal warden bulldog phantom judge bucky frenzy classic bandit ghost sheriff shorty "
    "operator guardian outlaw marshal spectre stinger melee".split(), strict=True))
PREFIX = "aim-viewmodel/"
DIRECTIONS = ("N", "NE", "E", "SE", "S", "SW", "W", "NW")
GRIPS = ("Aggressive_Staff", "Aggressive", "Fury", "Macaron", "Tactical")
MELEE = ("Attack01", "Attack02", "Attack03", "Attack04", "Alt_Attack", "Jump", "Idle", "CrouchIdle",
         "EquipFast") + tuple(move + d for move in ("Run", "Walk", "CrouchWalk", "Sprint") for d in DIRECTIONS)


def stock_part(key, part):
    doc = ax.load(VM / (key + ".json"))
    start, size = doc["offsets"][part + ".mesh"]
    data = (VM / (key + ".bin")).read_bytes()[start:start + size]
    return doc, data


def rigid(mesh, sk, socket):
    j = sk["names"].index(socket)
    transform = ax.world(sk)[j]
    mesh["position"] = (np.array(mesh["position"]) @ transform[:3, :3].T + transform[:3, 3]).tolist()
    mesh["normal"] = (np.array(mesh["normal"]) @ transform[:3, :3].T).tolist()
    mesh["joints"] = [[j, 0, 0, 0]] * len(mesh["position"])
    mesh["weights"] = [[1, 0, 0, 0]] * len(mesh["position"])


def shared_part(key, part, sk, material):
    doc, data = stock_part(key, part)
    spec = doc["bullets"]["parts"][int(part.split(".")[1])] if "." in part else doc[part]
    n = spec["verts"]
    assert len(data) == n * 40 + spec["tris"] * 6
    m = dict(materials=[material], submeshes=[dict(start=0, count=spec["tris"] * 3, material=0)])
    for field, offset, width, dtype in (("position", 0, 3, "<f"), ("normal", 12, 3, "<f"),
                                        ("uv", 24, 2, "<f"), ("weights", 36, 4, "u1")):
        v = np.frombuffer(data, dtype, n * width, n * offset).reshape(n, width)
        m[field] = (v / 255 if field == "weights" else v).tolist()
    normals = np.array(m["normal"])
    length = np.linalg.norm(normals, axis=1)
    assert np.isfinite(length).all() and length.min() > 0, (key, part, length.min())
    m["normal"] = (normals / length[:, None]).tolist()
    names = doc["gun"]["skeleton"]["names"]
    joints = np.frombuffer(data, "u1", n * 4, n * 32).reshape(n, 4)
    m["joints"] = [[sk["names"].index(names[j]) if weight else 0 for j, weight in zip(row, w)]
                   for row, w in zip(joints, m["weights"])]
    m["indices"] = np.frombuffer(data, "<u2", offset=n * 40).tolist()
    return m


class Maps:
    def __init__(self, source):
        self.source = source
        self.cache = {}
        self.report = {}

    def maps(self, name):
        if name not in self.cache:
            self.cache[name] = self.load(name)
        return self.cache[name]

    def load(self, name):
        blend, cutoff = "Opaque", 0
        if name in ("Tritium_MI", "Weapon_Holo_Translucent_Mi") or name.endswith(".png"):
            # Shared sight dots and suppressors are outside the supplied S0 folders.
            if name.endswith(".png"):
                color = Image.open(VM / name).convert("RGBA")
            elif name == "Tritium_MI":
                color = Image.new("RGBA", (4, 4), (255, 255, 255, 255))
            else:
                color = Image.new("RGBA", (4, 4), (95, 183, 199, 70))
                blend = "Translucent"
            normal = Image.new("RGBA", color.size, (128, 128, 255, 255))
            orm = Image.new("RGBA", color.size, (255, 150, 0, 255 if name == "Tritium_MI" else 0))
            refs = {}
        else:
            key = name.lower()
            refs, params, blend, cutoff = self.source.texture_refs(key)
            color, orm, normal = self.source.maps(key)
            if "glass" in key and blend == "Opaque" and color.getextrema()[3] == (255, 255):
                # Native scopeGlass fallback when the parent shader is not exported.
                blend = "Translucent"
                color.putalpha(round(255 * .55))
            # S0 has white padding in G/B (including AK). Only enabled material channels emit.
            emit = [k.lower() for k, v in params.items() if "emiss" in k.lower() and v]
            mask = Image.new("L", color.size, 0)
            if emit and "aem" in refs:
                aem = Image.open(refs["aem"]).convert("RGB").resize(color.size)
                for param in emit:
                    mask = ImageChops.lighter(mask, aem.getchannel("B" if "blue" in param else "G"))
            orm.putalpha(mask)
        self.report[name] = dict(blend=blend, cutoff=cutoff, alpha=color.getextrema()[3],
                                 textures=[v.name for v in refs.values()])
        return color, orm, normal


def reload_round(sk, key):
    # The export contains the socket tracks but no loose rifle cartridge mesh.
    # Rebase a single stock rifle round from its chamber into the animated socket.
    source = ax.load(VM / "outlaw.json")
    donor = source["gun"]["skeleton"]
    mesh = shared_part("outlaw", "bullets.0", donor, source["bullets"]["texture"])
    bind = ax.world(donor)[donor["names"].index("Bullet")]
    local = (np.array(mesh["position"]) - bind[:3, 3]) @ bind[:3, :3]
    # Marshal loading gate is 2.22 cm high. Fit a 2.05 cm diameter cartridge.
    mesh["position"] = local * (.60 if key == "marshal" else 1.)
    mesh["normal"] = np.array(mesh["normal"]) @ bind[:3, :3]
    rigid(mesh, sk, "Bullet" if key == "marshal" else "Bullet3")
    return mesh


def warden_grip(rig, ids, values):
    # Clearance for the index finger beside the receiver while pulling the handle.
    # Move the whole left chain in weapon space, preserving lengths and finger curl.
    assert len(values) == 229
    names = rig["names"]
    clavicle = names.index("L_Clavicle")
    parent = rig["parents"][clavicle]
    mount = ax.world(dict(parents=[-1], t=[0, 0, 0], q=[.5, .5, .5, -.5]))[0]
    for f in range(97, 134):
        frame = values[f]
        q = np.reshape(rig["q"], (-1, 4)).copy()
        q[ids] = frame[:, 3:7]
        basis = ax.world(dict(parents=rig["parents"], t=rig["t"], q=q))
        gun = basis[names.index("MasterWeapon")] @ mount
        u = min(1., (f - 97) / 8, (134 - f) / 8)
        offset = basis[parent, :3, :3].T @ gun[:3, :3] @ [-3., 2.5, .4]
        frame[ids.index(clavicle), :3] += offset * (u*u*(3-2*u))


def sheriff_draw_thumb(rig, ids, values):
    """Local animation polish for the original 81-key S0 draw (not quick equip or skins)."""
    # These are additive rotation vectors in degrees, first the middle thumb
    # joint, then its base. The pad follows the animated rear tab at keys
    # 30-38; the limit leaves clearance for gloves thicker than the stock hand.
    # Author in the pack, so this costs nothing per frame in the renderer.
    keys = np.array([
        [24, 0, 0, 0, 0, 0, 0], [26, 0, -.09, -2.05, 0, 0, -1.31],
        [28, 0, -.17, -2.85, 0, .02, -1.27], [30, 0, -.18, -1.56, 0, .03, -.75],
        [32, .39, 1.35, -4.65, .05, .21, -1.07], [33, -.07, -.24, -4.01, 0, .03, -.84],
        [34, -.41, -1.34, -3.05, -.02, -.05, -.86], [35, -.64, -1.21, -1.67, -.03, -.05, .11],
        [36, -.43, -.56, -.96, -.16, -.30, -.72], [38, -.49, -.62, -1.16, -.16, -.30, -1.48],
        [39, -.45, -.58, -1.08, -.15, -.27, -1.21], [42, 0, 0, 0, 0, 0, 0],
    ])
    if len(values) != 81:
        return  # A new upstream cut needs its own contact pass.
    for j, name in enumerate(("R_Thumb2", "R_Thumb1")):
        slot = ids.index(rig["names"].index(name))
        for f in range(25, 42):
            v = np.deg2rad([np.interp(f, keys[:, 0], keys[:, col]) for col in range(1+3*j, 4+3*j)])
            angle = np.linalg.norm(v)
            if angle:
                q = v * (np.sin(angle/2) / angle)
                w = np.cos(angle/2)
                p = values[f, slot, 3:7].copy()
                values[f, slot, 3:7] = np.r_[p[3]*q + w*p[:3] + np.cross(p[:3], q), p[3]*w - p[:3] @ q]


def judge_bones(rig, ids, keys):
    t = np.reshape(rig["t"], (-1, 3)).copy()
    q = np.reshape(rig["q"], (-1, 4)).copy()
    t[ids], q[ids] = keys[:, :3], keys[:, 3:7]
    return ax.world(dict(parents=rig["parents"], t=t, q=q))


def judge_support_grip(rig, ids, values, idle_ids, idle, gun, attach):
    # The legacy open grip leaves the four fingertips up to 1.3 cm off the
    # fore-end. Curl them only near their holding pose, never on a free reach.
    names = rig["names"]
    master = names.index("MasterWeapon")
    anchors = [names.index(n) for n in ("L_Hand", "L_Index2", "L_Pinky2")]
    joints = [ids.index(names.index("L_" + n + "2")) for n in ("Index", "Middle", "Ring", "Pinky")]

    def relative(world):
        basis = world[master]
        return (world[anchors, :3, 3] - basis[:3, 3]) @ basis[:3, :3]

    base = judge_bones(rig, idle_ids, idle)
    rest = relative(base)
    mount = ax.world(dict(parents=[-1], t=[0, 0, 0], q=attach["q"]))[0]
    # The arm clip targets a generic grip. Seat its authored wrist-to-target
    # offset on the actual Judge fore-end socket instead of tightening fingers in midair.
    socket = (mount @ ax.world(gun)[gun["names"].index("Left_Hand_Target")])[:3, 3]
    target = np.linalg.solve(base[master], base[names.index("L_Weapon_HandTarget"), :, 3])[:3]
    wrist = rest[0] + socket - target
    clav = names.index("L_Clavicle")
    for frame in values:
        w = judge_bones(rig, ids, frame)
        current = relative(w)
        distance = np.linalg.norm(current - rest, axis=1).max()
        u = np.clip((6. - distance) / 5., 0., 1.)
        if u == 0:
            continue
        weight = u*u*(3 - 2*u)
        shift = w[master, :3, :3] @ (wrist - current[0])
        frame[ids.index(clav), :3] += weight * w[rig["parents"][clav], :3, :3].T @ shift
        half_angle = np.deg2rad([-12., -13., -15., -16.]) * .5 * weight
        s, c = np.sin(half_angle), np.cos(half_angle)
        # Postmultiply xyzw by a local Z rotation; keep the other finger axes.
        x, y, z, w = frame[joints, 3:7].T
        frame[joints, 3:7] = np.stack((c*x+s*y, c*y-s*x, c*z+s*w, c*w-s*z), axis=1)


def judge_index_contact(rig, ids, frame, root, mid, tip, target):
    # Rotate two phalanges toward the contact, keeping their lengths and the
    # authored bend plane. The contact is the pad, not the last joint's pivot.
    pad = np.array([2.5, 0., 0., 1.])
    w = judge_bones(rig, ids, frame)
    a, b = w[[root, mid], :3, 3]
    c = (w[tip] @ pad)[:3]
    delta = target - a
    dist = np.linalg.norm(delta)
    if dist < 1e-5:
        return
    direction = delta / dist
    upper, lower = np.linalg.norm(b - a), np.linalg.norm(c - b)
    if min(upper, lower) <= 1e-4:
        return
    radius = np.clip(dist, abs(upper - lower) + 1e-4, upper + lower - 1e-4)
    tangent = b - a - np.dot(b - a, direction) * direction
    if np.linalg.norm(tangent) < 1e-5:
        return
    along = (upper**2 - lower**2 + radius**2) / (2 * radius)
    bend = a + along * direction + np.sqrt(max(0., upper**2 - along**2)) * tangent / np.linalg.norm(tangent)
    for joint, point, goal in ((root, mid, bend), (mid, tip, a + radius * direction)):
        w = judge_bones(rig, ids, frame)
        at = w[joint, :3, 3]
        end = w[point, :3, 3] if joint == root else (w[point] @ pad)[:3]
        u, v = w[joint, :3, :3].T @ (end - at), w[joint, :3, :3].T @ (goal - at)
        u, v = u / np.linalg.norm(u), v / np.linalg.norm(v)
        q = np.r_[np.cross(u, v), 1. + np.clip(np.dot(u, v), -1., 1.)]
        if np.linalg.norm(q) < 1e-6:
            return
        q /= np.linalg.norm(q)
        idx = ids.index(joint)
        p = frame[idx, 3:7].copy()
        frame[idx, 3:7] = np.r_[p[3]*q[:3] + q[3]*p[:3] + np.cross(p[:3], q[:3]), p[3]*q[3] - p[:3] @ q[:3]]


def judge_reload_grip(arms, hand_ids, hands, gun, gun_ids, mechanism, attach):
    # Move the glove with the drum, then close the index finger on the handle.
    # Keep both changes within their contact windows; offsets are in bind space.
    assert len(hands) == len(mechanism) == 171
    clavicle = arms["names"].index("L_Clavicle")
    shoulder_track = hand_ids.index(clavicle)
    mount_bone = arms["names"].index(attach["bone"])
    mount = ax.world(dict(parents=[-1], t=[0, 0, 0], q=attach["q"]))[0]
    drum, handle = (gun["names"].index(n) for n in ("Magazine_Main", "Charging_Handle"))
    inverse_bind = np.linalg.inv(ax.world(gun))
    index = [arms["names"].index("L_Index" + str(i)) for i in (1, 2, 3)]

    def ramp(frame, start, end):
        t = min(1., max(0., (frame - start) / (end - start)))
        return t * t * (3 - 2*t)

    for f in range(30, 114):
        lift = ramp(f, 29, 40) * (1 - ramp(f, 75, 84))
        hold = ramp(f, 86, 91) * (1 - ramp(f, 109, 114))
        pull = ramp(f, 92, 96) * (1 - ramp(f, 96, 99))
        if not (lift or hold or pull):
            continue
        aw = judge_bones(arms, hand_ids, hands[f])[:, :3, :3]
        gw = judge_bones(gun, gun_ids, mechanism[f])[:, :3, :3]
        # These attachment chains have unit scale in the source clip.
        origin = aw[mount_bone] @ mount[:3, :3]
        # The drum tilts twice. Ease the thumb clear as the prop reappears
        # and as it seats; no displacement while the hand is free.
        pickup = ramp(f, 29, 33) * (1 - ramp(f, 34, 40))
        seat = ramp(f, 61, 67) * (1 - ramp(f, 75, 80))
        delta = gw[drum] @ inverse_bind[drum, :3, :3] @ (
            np.array([1.5, 1.3, -1.9]) * lift + np.array([.85, 0., .35]) * pickup
            + np.array([.8, 1.5, -1.2]) * seat)
        delta += gw[handle] @ inverse_bind[handle, :3, :3] @ (
            np.array([-.20, -.77, -.56]) * hold + np.array([-1.30, -1.70, -.35]) * pull)
        hands[f, shoulder_track, :3] += aw[arms["parents"][clavicle]].T @ origin @ delta
        pinch = ramp(f, 85, 91) * (1 - ramp(f, 109, 112))
        if pinch:
            w = judge_bones(arms, hand_ids, hands[f])
            h = judge_bones(gun, gun_ids, mechanism[f])[handle]
            # Pad against the outside of the exposed tab, opposite the thumb.
            contact = (w[mount_bone] @ mount @ h @ [-1., 1.3, -.05, 1.])[:3]
            pad = (w[index[-1]] @ [2.5, 0., 0., 1.])[:3]
            judge_index_contact(arms, hand_ids, hands[f], *index, pad + pinch * (contact - pad))


def geometry(args, base, code, key, folder):
    files = {f.stem.lower(): f for f in (base / "1P/Models").glob("*.psk*")}
    body = ("eq_" if code == "Melee" else "gn_") + code.lower()
    parts = {"gun": files[body + "_s0_skelmesh"]}
    for kind, suffix in (("magazine", "_magazine_s0_staticmesh"), ("scope", "_sniperscope_s0_skelmesh")):
        if body + suffix in files:
            parts[kind] = files[body + suffix]
    stage = ax.stage(list(parts.values()), folder)
    meshes = {k: ax.load(stage[p.stem][1].with_suffix(".json")) for k, p in parts.items()}
    for path in parts.values():
        meta = ax.exports(args.metadata / path.relative_to(args.assets).with_suffix(".json"))
        if meta:
            assert any(o["Type"] in ("SkeletalMesh", "StaticMesh") for o in meta), path
    sk = ax.skeleton(meshes["gun"])
    if "magazine" in meshes:
        # Revolver's static piece is the speed loader, not a second cylinder.
        rigid(meshes["magazine"], sk, "Magazine_Extra" if key == "sheriff" else "Magazine_Main")
        if key in ("vandal", "warden"):
            spare = ax.load(stage[parts["magazine"].stem][1].with_suffix(".json"))
            rigid(spare, sk, "Magazine_Extra")
            meshes["magazineSpare"] = spare
    if "scope" in meshes:
        scope = meshes["scope"]
        rigid(scope, sk, "Reflex")
        # Keep optical markers as children of the mounting bone.
        offset = len(sk["names"])
        for bone in scope["bones"]:
            sk["names"].append("optic/" + bone["name"])
            sk["parents"].append(offset + bone["parent"] if bone["parent"] >= 0 else sk["names"].index("Reflex"))
            for k in ("t", "q"):
                sk[k].extend(bone[k])
    if key in ("spectre", "phantom", "ghost"):
        meshes["silencer"] = shared_part("smite-ghost" if key == "ghost" else key, "silencer", sk, "silencer-s0.png")
    if key in ("odin", "outlaw"):
        spec = ax.load(VM / (key + ".json"))["bullets"]
        for n in range(len(spec["parts"])):
            meshes[f"bullet{n}"] = shared_part(key, f"bullets.{n}", sk, spec["texture"])
    if key in ("marshal", "outlaw"):
        meshes["reloadRound"] = reload_round(sk, key)
    assert len(sk["names"]) == len(set(sk["names"])) <= 256
    assert code == "Melee" or "Muzzle" in sk["names"]
    return meshes, sk


def combine(parts):
    out = {k: [] for k in ("position", "normal", "uv", "joints", "weights", "indices", "materials", "submeshes")}
    for m in parts:
        offset = len(out["position"])
        for g in m["submeshes"]:
            out["submeshes"].append(dict(start=len(out["indices"]) + g["start"], count=g["count"],
                                         material=len(out["materials"]) + g["material"]))
        out["indices"].extend(j + offset for j in m["indices"])
        for k in ("position", "normal", "uv", "joints", "weights", "materials"):
            out[k].extend(m[k])
    assert len(out["position"]) <= 65536
    return out


def melee_reference(meta, assets, source):
    """Only import UE local-space deltas with an explicit, resolvable base pose."""
    if meta.get("AdditiveAnimType", "").split("::")[-1] != "AAT_LocalSpaceBase":
        return None
    mode = meta.get("RefPoseType", "").split("::")[-1]
    if mode not in ("ABPT_AnimFrame", "ABPT_AnimScaled") or meta.get("RefFrameIndex", 0) != 0:
        return None
    reference = Path(ax.ref(meta.get("RefPoseSeq") or {}))
    if (reference.is_absolute() or ".." in reference.parts
            or reference.parts[:4] != ("Equippables", "Melee", "S0", "3P")):
        return None
    path = assets / reference.with_suffix(".psa")
    if path == source or not path.is_file():
        return None
    return path, mode


def static_reference(entry):
    """An AnimScaled base can use our frame-zero contract only if it never changes."""
    desc, path = entry
    poses = np.fromfile(path.with_suffix(".bin"), "<f").reshape(desc["frames"], len(desc["names"]), 10)
    first = poses[:1]
    # q and -q represent the same animation pose.
    dot = (poses[:, :, 3:7] * first[:, :, 3:7]).sum(2, keepdims=True)
    rotations = poses[:, :, 3:7] * np.where(dot < 0, -1, 1)
    return (np.allclose(poses[:, :, :3], first[:, :, :3], atol=1e-6, rtol=0)
            and np.allclose(rotations, first[:, :, 3:7], atol=1e-6, rtol=0)
            and np.allclose(poses[:, :, 7:], first[:, :, 7:], atol=1e-6, rtol=0))


def melee_references(args, paths, report):
    direction = re.compile(r"(?:Walk|Run|Sprint|CrouchWalk)(?:" + "|".join(DIRECTIONS) + r")$")
    references = {}
    for (view, role, tag), source in list(paths.items()):
        if view != "3P" or role != "body":
            continue
        action = tag.rsplit("_", 1)[-1]
        if action != "Jump" and not direction.fullmatch(action):
            continue
        meta = next((x.get("Properties", {}) for x in ax.exports(
            args.metadata / source.relative_to(args.assets).with_suffix(".json"))
            if x.get("Type") == "AnimSequence"), {})
        found = melee_reference(meta, args.assets, source)
        if not found:
            report["fallback"].append("Melee navigation omitted: " + tag + " (unresolved additive reference)")
            continue
        reference, mode = found
        ref_tag = "ref_" + reference.stem
        paths["3P", "body", ref_tag] = reference
        references[tag] = (ref_tag, mode)
    return references


def motions(args, base, code, key, folder, report):
    paths = {}
    for view in ("1P", "3P"):
        if key == "melee" and view == "1P":
            continue
        for p in (base / view).rglob("*.psa"):
            if re.search("Montage|TopBreak|Rope|Aim[NEWS]|_LB", p.stem, re.I):
                continue
            prefix = p.stem.split("_")[0]
            role = "body" if prefix in ("TP", "FP") else "gun"
            action = re.split("_S0_", p.stem, flags=re.I)[-1].removesuffix("_UB")
            if key == "melee" and p.stem.endswith("_UB"):
                grip = next((name for name in GRIPS if action.startswith(name + "_")), None)
                if grip:
                    suffix = action[len(grip) + 1:]
                    suffix = {"Attack_Alt": "Alt_Attack", "Equip": "equip", "IdlePose": "idle",
                              "CrouchPose": "crouch"}.get(suffix, suffix)
                    if suffix == "Attack01_SideBlade" and grip == "Macaron":
                        suffix = "Attack01"
                    if suffix in MELEE or suffix in ("idle", "crouch", "equip"):
                        paths[view, role, grip + "_" + suffix] = p
                    continue
            if p.stem == "FP_Core_PumpShotgun_Fire_Alt":
                action = "Fire_Alt"
            if not (key == "melee" and action in MELEE) and action not in (
                              "IdlePose", "CrouchPose", "AltIdlePose", "AltCrouchPose", "CrouchIdlePose",
                              "Crouch_AltIdlePose", "ADSIdlePose", "Fire", "FireAdd", "FireZoomed", "Fire_Alt",
                              "Equip", "Reload", "ReloadEmpty", "Inspect", "WalkAdd", "RunAdd"):
                continue
            tag = (view, role, action)
            if tag not in paths or p.stem.endswith("_UB") or prefix == "GNTP":
                paths[tag] = p
    if key in ("bandit", "warden"):
        donor = "Sidearms/Luger" if key == "bandit" else "Rifles/AK"
        for action in (["IdlePose", "CrouchPose", "FireAdd"] if key == "bandit" else ["FireAdd"]):
            paths["3P", "body", action] = next((base.parents[2] / donor / "S0/3P/Anims").glob(
                "TP_*_S0_" + action + ("" if action == "FireAdd" and key == "warden" else "_UB") + ".psa"))
    if key != "melee":
        for action in ("WalkAdd", "RunAdd"):
            if ("1P", "body", action) not in paths:
                donor = "Sidearms/Luger" if key == "bandit" else "Rifles/Burst"
                paths["1P", "body", action] = next((base.parents[2] / donor / "S0/1P/Anims").glob(
                    "FP_*_S0_" + action + ".psa"))
                report["fallback"].append(action + " <- " + donor.split("/")[-1])
    fire = paths.get(("3P", "body", "FireAdd"))
    if fire:
        props = ax.props(args.metadata / fire.relative_to(args.assets).with_suffix(".json"))[0]
        reference = ax.ref(props.get("RefPoseSeq") or {})
        assert reference.startswith("Equippables/Guns/") and ".." not in Path(reference).parts
        ref = args.assets / (reference + ".psa")
        report["fireMode"] = props["AdditiveAnimType"].split("::")[-1]
        if ref != paths["3P", "body", "IdlePose"]:
            if ref.is_file():
                paths["3P", "body", "reference"] = ref
            else:
                report["fallback"].append("FireSubtract <- IdlePose")
    melee_refs = melee_references(args, paths, report) if key == "melee" else {}
    result = {}
    for view in ("1P", "3P"):
        files = {k: p for k, p in paths.items() if k[0] == view}
        if not files:
            continue
        temp = folder / view
        temp.mkdir()
        entries = ax.read_sequences(list(dict.fromkeys(files.values())), args, temp)
        for tag, p in files.items():
            entry = entries[p.stem]
            props = ax.props(args.metadata / p.relative_to(args.assets).with_suffix(".json"))
            meta = next((v for v in props if "SequenceLength" in v), {})
            montage = (args.metadata / p.relative_to(args.assets)).with_name(
                p.stem.removesuffix("_UB") + "_Montage.json")
            mont = next((x["Properties"] for x in ax.exports(montage) if x["Type"] == "AnimMontage"), {})
            if view == "1P" and tag[2] == "Reload":
                sections = {v["SectionName"]: v.get("LinkValue", 0) for v in mont.get("CompositeSections", [])}
                if "Reload_Loop" in sections and "Reload_Exit" in sections:
                    lo, hi = sections["Reload_Loop"], sections["Reload_Exit"]
                    assert 0 < lo < hi < entry[0]["seconds"]
                    report.setdefault("reloadLoops", {})[tag[1]] = [lo, hi]
            events = []
            for item in (meta, mont):
                length = item.get("SequenceLength", entry[0]["seconds"])
                for event in item.get("Notifies", []):
                    name = event.get("NotifyName", "")
                    start = event.get("LinkValue", 0)
                    end = start + event.get("Duration", 0)
                    assert np.isfinite([start, end, length]).all() and length > 0
                    events.append([name, start, end, length])
                    if name == "Show-Hide_" + view + "Magazine_State_C" and tag[2] == "Reload":
                        assert 0 <= start < end <= length + .001
                        report["magazine"][view] = [start / length, min(1., end / length)]
                    if name == "ReloadLoopComplete" and tag == ("1P", "body", "Reload"):
                        report["reloadLoopPhase"] = round(start / length, 5)
            report["timing"][view + "/" + p.stem] = dict(duration=entry[0]["seconds"], notifies=events,
                rate=meta.get("RateScale", 1), json=bool(meta),
                frameDelta=round((entry[0]["frames"] - 1) / entry[0]["rate"] - entry[0]["seconds"], 5))
            result[tag] = entry
    if key == "melee":
        mapping = {}
        for tag, (ref_tag, mode) in melee_refs.items():
            entry = result["3P", "body", tag]
            ref_entry = result["3P", "body", ref_tag]
            if ((entry[0]["names"], entry[0]["parents"]) != (ref_entry[0]["names"], ref_entry[0]["parents"])
                    or (mode == "ABPT_AnimScaled" and not static_reference(ref_entry))):
                report["fallback"].append("Melee navigation omitted: " + tag + " (incompatible base pose)")
                continue
            mapping["TP_" + tag] = "TP_" + ref_tag
        report["meleeAdditives"] = mapping
    return result


def first_person(key, rules, meshes, sk, tracks, mats, report):
    name = "default-vandal" if key == "vandal" else key
    stem = PREFIX + name
    template = ax.load(VM / "phantom.json")
    doc = {k: template[k] for k in ("camera", "toViewQuat", "attach")}
    arms = ax.load(VM / "jett-player-arms.json")["arms"]
    assert arms["skeleton"]["names"] == template["arms"]["skeleton"]["names"]
    doc.update(arms=arms, offsets={}, anims={}, skinMaterials=[], s0=True,
               reloadSeconds=rules["reloadSeconds"], magazineWindow=report["magazine"].get("1P", [0, 0]))
    if "reloadLoopPhase" in report:
        doc["reloadLoopPhase"] = report["reloadLoopPhase"]
        if "reloadLoops" in report:
            doc["reloadLoops"] = report["reloadLoops"]
    if key == "vandal":
        doc["spareWindow"] = [9 / 176, 81 / 176]
    elif key == "warden":
        # Extra carries the new magazine from frame zero. Main is the outgoing
        # magazine until EjectMagazine (86.36), then takes over the seated pose.
        doc["magazineWindow"] = [80 / 228, 87 / 228]
        doc["spareWindow"] = [0, 87 / 228]
    if key == "odin":
        doc["gunIdlePins"] = ax.load(VM / "odin.json")["gunIdlePins"]
    data, equip_data = bytearray(), bytearray()
    equip = dict(offsets={})
    if rules.get("viewmodelEquip"):
        equip["readySeconds"] = rules["viewmodelEquip"]["readySeconds"]
    images = {PREFIX + arms["texture"]: (Image.open(VM / arms["texture"]), True)}

    def block(k, v, draw=False):
        buf, spec = (equip_data, equip) if draw else (data, doc)
        buf.extend(bytes(-len(buf) % 4))
        spec["offsets"][k] = [len(buf), len(v)]
        buf.extend(v)

    block("arms.mesh", (VM / "jett-player-arms.bin").read_bytes())
    grouped = {k: v for k, v in meshes.items() if not k.startswith("bullet")}
    bullets = [v for k, v in meshes.items() if k.startswith("bullet")]
    if bullets:
        grouped["bullets"] = combine(bullets)
    slots = {}
    for part, m in grouped.items():
        spec = dict(verts=len(m["position"]), tris=len(m["indices"]) // 3, groups=[])
        if part == "gun":
            spec["skeleton"] = sk
        for g in m["submeshes"]:
            material = m["materials"][g["material"]]
            if material not in slots:
                index = len(slots)
                slots[material] = index
                color, orm, normal = mats.maps(material)
                desc = mats.report[material]
                fields = dict(name=material, normalScaleY=-1, materialMaps={})
                if "Translucent" in desc["blend"]:
                    fields.update(alphaMode="BLEND", doubleSided=True)
                if "Masked" in desc["blend"]:
                    fields.update(alphaMode="MASK", alphaCutoff=desc["cutoff"])
                for channel, img in (("map", color), ("normalMap", normal), ("roughnessMap", orm),
                                     ("emissiveMap", orm.getchannel("A"))):
                    if channel == "emissiveMap":
                        if not img.getbbox():
                            continue
                        fields["emissiveFactor"] = [1, 1, 1]
                        img = img.convert("RGBA")
                    file = f"{name}-{index}-{channel}.png"
                    images[PREFIX + file] = (img, channel == "map")
                    fields["materialMaps"][channel] = file
                doc["skinMaterials"].append(fields)
            spec["groups"].append(dict(start=g["start"], count=g["count"], materialIndex=slots[material]))
        spec["groups"].sort(key=lambda g: doc["skinMaterials"][g["materialIndex"]].get("alphaMode") == "BLEND")
        doc[part] = spec
        block(part + ".mesh", ax.arm_mesh(m))

    judge_idle = ax.anim(tracks["1P", "body", "IdlePose"], arms["skeleton"]) if key == "judge" else None

    def clip(which, action, *options):
        rig = arms["skeleton"] if which == "arms" else sk
        role = "body" if which == "arms" else "gun"
        entry = next((tracks["1P", role, k] for k in options if ("1P", role, k) in tracks), None)
        draw = action == "Equip"
        label = which if draw else which + action
        if entry:
            ids, v = ax.anim(entry, rig)
            if key == "sheriff" and which == "arms" and action == "Equip" and entry[0]["name"] == "FP_Core_Revolver_S0_Equip":
                sheriff_draw_thumb(rig, ids, v)
            if key == "judge" and which == "arms" and action == "Reload":
                gun_ids, mechanism = ax.anim(tracks["1P", "gun", "Reload"], sk)
                judge_reload_grip(rig, ids, v, sk, gun_ids, mechanism, doc["attach"])
            if key == "outlaw" and which == "gun" and action == "Reload":
                # Bullet3 already occupies the chamber. Don't interpolate the spent
                # casing from its ejected position back through the camera on the last key.
                spent = ids.index(rig["names"].index("Bullet"))
                v[-1, spent] = v[-2, spent]
            if key == "warden" and action == "Reload":
                if which == "arms":
                    warden_grip(rig, ids, v)
                else:
                    # Pin one sample early so interpolation never sweeps in from offscreen.
                    main, extra = (ids.index(rig["names"].index("Magazine_" + bone)) for bone in ("Main", "Extra"))
                    v[86:, main] = v[86:, extra]
            src, duration = entry[0]["name"], entry[0]["seconds"]
        elif which == "arms" and action in ("Ads", "Fire"):
            # Existing composite poses (not custom skin meshes) authored for this base weapon.
            old = {"guardian": "prime-guardian", "operator": "rogue-operator"}.get(key, key)
            f = VM / (old + ".json")
            if not f.exists():
                return
            ref = ax.load(f)
            if label not in ref["anims"]:
                return
            c = ref["anims"][label]
            ids = c["bones"]
            assert ref["arms"]["skeleton"]["names"] == rig["names"]
            pos, size = ref["offsets"][label + ".anim"]
            raw = np.fromfile(f.with_suffix(".bin"), "<f", size // 4, offset=pos).reshape(c["frames"], len(ids), -1)
            v = np.ones((*raw.shape[:2], 10), "<f")
            v[:, :, :raw.shape[-1]] = raw
            src, duration = c["source"], c["duration"]
            report["fallback"].append(label + " <- " + old)
        else:
            return
        if judge_idle and which == "arms" and action in ("Idle", "Equip", "Reload", "Fire", "Inspect"):
            idle_ids, idle = judge_idle
            judge_support_grip(rig, ids, v, idle_ids, idle[0], sk, doc["attach"])
        (equip if draw else doc["anims"])[label] = dict(source=src, format="trs32", bones=ids,
            rig=which, duration=duration, frames=len(v))
        block(label + ".anim", v.tobytes(), draw)

    for which in ("arms", "gun"):
        for action in ("Equip", "Reload", "ReloadEmpty", "Inspect", "FireZoomed"):
            clip(which, action, action)
        clip(which, "Fire", "Fire", "FireAdd")
        clip(which, "FireAlt", "Fire_Alt")
        # Judge's GN IdlePose uses undersized attachment positions. Its mesh
        # bind pose already matches the last equip frame on every weighted bone.
        if key != "judge" or which != "gun":
            clip(which, "Idle", "IdlePose")
    clip("arms", "Walk", "WalkAdd")
    clip("arms", "Run", "RunAdd")
    if rules["ads"] or rules["hasAdsPose"]:
        clip("arms", "Ads", "AltIdlePose", "ADSIdlePose")
    if key not in ("warden", "vandal", "sheriff") and "magazine" in doc and doc["magazineWindow"] == [0, 0] and "gunReload" in doc["anims"]:
        # Fallback when UE did not export Show-Hide_1PMagazine_State_C: hide while parked >40 cm off rest.
        gr = doc["anims"]["gunReload"]
        if "Magazine_Main" in sk["names"] and sk["names"].index("Magazine_Main") in gr["bones"]:
            bi = sk["names"].index("Magazine_Main")
            sl = gr["bones"].index(bi)
            pos_off, pos_sz = doc["offsets"]["gunReload.anim"]
            arr = np.frombuffer(data, "<f4", pos_sz // 4, pos_off).reshape(gr["frames"], len(gr["bones"]), 10)
            rest = np.array(sk["t"][bi * 3 : bi * 3 + 3])
            dist = np.linalg.norm(arr[:, sl, :3] - rest, axis=1)
            off = np.where(dist > 40.0)[0]
            if len(off):
                denom = max(1, gr["frames"] - 1)
                doc["magazineWindow"] = [round(float(off[0]) / denom, 5),
                                         round(min(1.0, float(off[-1] + 1) / denom), 5)]
    assert {"armsIdle", "armsReload", "gunReload", "armsInspect", "armsFire", "gunFire"} <= doc["anims"].keys(), key
    assert "arms" in equip and "gun" in equip
    report["fp"] = {k: v["source"] for k, v in {**doc["anims"], "armsEquip": equip["arms"],
                    "gunEquip": equip["gun"]}.items()}
    report["armBones"] = len(arms["skeleton"]["names"])
    blobs = {stem + ".json": doc, stem + ".bin": data, stem + ".equip.json": equip,
             stem + ".equip.bin": equip_data}
    graphs = ax.load(NATIVE / "data/render/viewmodel-graphs.json")
    for mode in ("ads", "locomotion"):
        graph = graphs[mode].get("viewmodel" if key == "vandal" else key)
        if graph and (VM.parent / (graph + ".json")).is_file():
            for ext in (".json", ".bin"):
                blobs[graph + ext] = (VM.parent / (graph + ext)).read_bytes()
            report[mode] = graph
    if key == "shorty":
        from slim_shells import add_shells
        blobs[stem + ".bin"] = add_shells(doc, data, images, ax.world)
    return blobs, images


def third_person(key, rules, meshes, sk, tracks, mats, stock, report):
    selected = {}

    def add(role, action, *options):
        for option in options:
            source = ("3P", role, option)
            if source not in tracks:
                continue
            entry = tracks[source]
            selected[("TP_" if role == "body" else "GN_") + action] = entry
            return
        if role == "gun" and ("1P", role, options[0]) in tracks:
            selected["GN_" + action] = tracks["1P", role, options[0]]
            report["fallback"].append("GN_" + action + " <- 1P")

    add("body", "idle", "IdlePose")
    add("body", "crouch", "CrouchPose", "CrouchIdlePose")
    add("body", "ads", "AltIdlePose")
    add("body", "lowAds", "AltCrouchPose", "Crouch_AltIdlePose")
    add("body", "reference", "reference")
    for action, options in (("equip", ("Equip",)), ("reload", ("Reload",)), ("empty", ("ReloadEmpty",)),
                            ("fire", ("Fire", "FireAdd")), ("zoom", ("FireZoomed",))):
        add("body", action, *options)
        if "TP_" + action in selected:
            add("gun", action, *options)
    if key == "melee":
        for tag in MELEE:
            add("body", tag, tag)
        for view, role, tag in tracks:
            if view == "3P" and role == "body" and tag.startswith(tuple(g + "_" for g in GRIPS)):
                add("body", tag, tag)
        for tag in dict.fromkeys(report.get("meleeAdditives", {}).values()):
            add("body", tag.removeprefix("TP_"), tag.removeprefix("TP_"))
    if key in ("warden", "bandit"):
        report["fallback"].append("TP fire <- AK" if key == "warden" else "TP idle/crouch/fire <- Luger")
    assert {"TP_idle", "TP_crouch", "TP_equip"} <= selected.keys(), selected.keys()
    if key != "melee":
        assert {"TP_fire", "TP_reload", "GN_reload"} <= selected.keys(), selected.keys()
    report["tp"] = {k: v[0]["name"] for k, v in selected.items()}
    report["pairs"] = {}
    for k, entry in selected.items():
        if k.startswith("GN_"):
            body = selected["TP_" + k[3:]][0]
            report["pairs"][k] = [body["seconds"], entry[0]["seconds"], entry[0]["name"].startswith("GNTP_")]

    # One palette, two independent roots. Only the body prefix participates in retargeting.
    mesh = combine([m for k, m in meshes.items() if k not in ("magazineSpare", "reloadRound")])
    offset = len(stock["names"])
    mesh["bones"] = []
    for rig, prefix, shift in ((stock, "", 0), (sk, "gun/", offset)):
        for j, name in enumerate(rig["names"]):
            parent = rig["parents"][j]
            mesh["bones"].append(dict(name=prefix + name, parent=parent + shift if parent >= 0 else -1,
                t=rig["t"][j*3:j*3+3], q=rig["q"][j*4:j*4+4]))
    assert len(mesh["bones"]) <= 256
    mesh["joints"] = (np.array(mesh["joints"]) + offset).tolist()
    # Wrap UV tiles before the atlas conversion; leave the right edge of the first tile intact.
    uv = np.array(mesh["uv"])
    uv[uv > 1.001] %= 1
    mesh["uv"] = uv.tolist()
    # Keep full-resolution textures in 1P. Cap each atlas tile at 1024 for distant actors.
    for name in set(mesh["materials"]):
        tile = mats.maps(name)
        if max(tile[0].size) > 1024:
            size = tuple(max(1, round(d * 1024 / max(tile[0].size))) for d in tile[0].size)
            # ORM alpha is an independent emission mask. PIL's premultiplied RGBA would erase RGB.
            mats.cache[name] = tuple(Image.merge("RGBA", [c.resize(size) for c in im.split()]) for im in tile)
    blobs, images = ax.body_pack(mesh, mats, selected, report)
    blobs["rig.json"]["equipment"] = dict(id=key, start=offset, reload=rules["reloadSeconds"] or 0,
        fireMode=report.get("fireMode", ""),
        magazineWindow=report["magazine"].get("3P", [0, 0]),
        muzzle=offset + sk["names"].index("Muzzle") if "Muzzle" in sk["names"] else -1)
    if key == "melee":
        mapping = report["meleeAdditives"]
        clips = blobs["rig.json"]["clips"]
        assert all(clip in clips and ref in clips for clip, ref in mapping.items()), mapping
        blobs["rig.json"]["equipment"]["meleeAdditives"] = mapping
    report["third"] = [blobs["mesh.json"][k] for k in ("verts", "tris")]
    return blobs, images


def main():
    global VM
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("assets", type=Path)
    parser.add_argument("metadata", type=Path)
    parser.add_argument("--out", type=Path, default=NATIVE / "assets-local/content")
    parser.add_argument("--reference", type=Path, default=NATIVE.parent, help="Checkout with the reference web agent assets")
    parser.add_argument("--audit-dir", type=Path, default=NATIVE / "assets-local/_work")
    parser.add_argument("--only", nargs="+", choices=list(IDS.values()))
    args = parser.parse_args()
    VM = args.reference / "app/site/aim-viewmodel"
    stock = ax.shared_skeleton(ax.reference_tables(args.reference)[0])
    source = ax.Materials(args.assets, args.metadata, "Equippables")
    source.files = {k.lower(): p for k, p in source.files.items()}
    roots = args.assets / "Equippables"
    rules = {r["id"]: r for r in ax.load(NATIVE / "data/rulesets/upstream-weapons.json")["weapons"]}
    reports = {}
    for code, key in IDS.items():
        if args.only and key not in args.only:
            continue
        base = roots / "Melee/S0" if code == "Melee" else next((roots / "Guns").glob("*/" + code + "/S0"))
        print(code, key, flush=True)
        mats = Maps(source)
        report = reports[key] = dict(source=code, timing={}, fallback=[], materials=mats.report, magazine={})
        with tempfile.TemporaryDirectory() as tmp:
            meshes, sk = geometry(args, base, code, key, Path(tmp))
            tracks = motions(args, base, code, key, Path(tmp), report)
            report["parts"] = {k: [len(m["position"]), len(m["indices"]) // 3] for k, m in meshes.items()}
            report["bones"] = sk["names"]
            positions = np.concatenate([m["position"] for k, m in meshes.items() if k not in ("magazineSpare", "reloadRound")])
            report["bbox"] = [positions.min(0).tolist(), positions.max(0).tolist()]
            assert np.isfinite(positions).all() and np.abs(positions).max() < 250
            if key != "melee":
                fp = first_person(key, rules[key], meshes, sk, tracks, mats, report)
                name = "default-vandal" if key == "vandal" else key
                if key == "bucky":
                    from slim_shells import add_shells
                    # Reuse the Shorty artwork source, even in a clean --only bucky cook.
                    donor_file = roots / "Guns/Sidearms/Slim/S0/1P/Models/GN_Slim_S0_Skelmesh.psk"
                    if not donor_file.is_file():
                        raise FileNotFoundError(f"Bucky cosmetic requires Shorty source: {donor_file}")
                    donor_dir = Path(tmp) / "shorty-source"
                    donor_dir.mkdir()
                    staged = ax.stage([donor_file], donor_dir)
                    donor = ax.skeleton(ax.load(staged[donor_file.stem][1].with_suffix(".json")))
                    stem = PREFIX + name
                    fp[0][stem + ".bin"] = add_shells(
                        fp[0][stem + ".json"], fp[0][stem + ".bin"], fp[1], ax.world, donor_sk=donor)
                write(args.out / "aim-viewmodel" / (name + ".pack"), *fp)
                del fp
            tp = third_person(key, rules[key], meshes, sk, tracks, mats, stock, report)
            write(args.out / "equipment" / ("weapon-" + key + ".pack"), *tp)
            del tp
    audit = args.audit_dir
    audit.mkdir(parents=True, exist_ok=True)
    report_file = audit / "equipment.json"
    if args.only and report_file.exists():
        reports = ax.load(report_file) | reports
    report_file.write_bytes(encode(reports))


if __name__ == "__main__":
    main()
