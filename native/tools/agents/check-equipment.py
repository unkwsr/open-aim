"""Check S0 AIMVALPK output, viewmodel graphs and weapon socket retargets without a game build."""
import argparse
import importlib
import json
import re
from pathlib import Path

import numpy as np

from agent_pack import validate

eq = importlib.import_module("import-equipment")
ax = eq.ax


def document(blobs, name):
    return json.loads(bytes(blobs[name + ".json"]))


def local(rig):
    bind = rig["bind"]
    return ax.world(dict(parents=[-1] * len(rig["names"]), t=bind["localT"], q=bind["localQ"]))


def socket_chain(rig, tip):
    j = rig["names"].index(tip)
    chain = []
    while j >= 0:
        chain.append(rig["names"][j])
        j = rig["bind"]["parents"][j]
    return chain[::-1]


def retarget(rig, bs, agents, tip):
    chain = socket_chain(rig, tip)
    indices = [rig["names"].index(n) for n in chain]
    rest = local(rig)
    max_distance = max_angle = 0.
    for name in rig["clips"]:
        if not name.startswith("TP_"):
            continue
        track = rig["tracks"][name]
        slots = track["moving"]
        assert indices[-1] in slots
        fields = {}
        for k, width, scale in (("t", 3, track["tScale"]), ("q", 4, 32767)):
            pos, size = track[k]
            fields[k] = np.frombuffer(bs["models.bin"], "<i2", size // 2, pos).reshape(-1, len(slots), width) / scale
        for frame in {0, len(fields["t"]) // 2, len(fields["t"]) - 1}:
            mats = rest.copy()
            mats[slots] = ax.world(dict(parents=[-1] * len(slots),
                                        **{k: a[frame].flatten() for k, a in fields.items()}))
            reference = np.linalg.multi_dot(mats[indices])
            for agent in agents:
                assert socket_chain(agent, tip) == chain
                joints = mats[indices].copy()
                for j, bone in enumerate(chain):
                    corr = agent.get("corrections", {}).get(bone)
                    if corr:
                        if bone.endswith("_WeaponPoint"):
                            continue
                        if bone.endswith("_Shoulder"):
                            assert chain[j+1:j+3] == [bone[0] + "_Elbow", bone[0] + "_Hand"]
                            delta = np.asarray(corr["offset"])
                            half = joints[j, :3, :3].T @ delta * .5
                            joints[j, :3, 3] += delta
                            joints[j+1, :3, 3] -= half
                            joints[j+2, :3, 3] -= joints[j+1, :3, :3].T @ half
                            continue
                        joints[j, :3, 3] += corr["offset"]
                        joints[j, :3, :3] = np.reshape(corr["basis"], (3, 3)).T @ joints[j, :3, :3]
                matrix = np.linalg.multi_dot(joints)
                assert np.isfinite(matrix).all() and abs(np.linalg.det(matrix) - 1) < .001
                diff = np.linalg.inv(reference) @ matrix
                max_distance = max(max_distance, np.linalg.norm(diff[:3, 3]))
                max_angle = max(max_angle, np.degrees(np.arccos(np.clip((diff.trace() - 2) / 2, -1, 1))))
    return round(float(max_distance), 4), round(float(max_angle), 4)


def viewmodel(path, arms, report):
    bs, images = validate(path)
    stem = eq.PREFIX + path.stem
    doc = document(bs, stem)
    assert doc["s0"] and doc["reloadSeconds"] > 0
    body = doc["arms"]["skeleton"]["names"]
    assert doc["attach"]["bone"] == "MasterWeapon" and "MasterWeapon" in body
    for target in arms:
        assert set(body) - set(target) <= {"L_ShoulderPad", "R_ShoulderPad"}
    assert doc["gun"]["skeleton"]["names"] == report["bones"]
    assert set(doc["anims"]) | {"armsEquip", "gunEquip"} == report["fp"].keys(), (path, "cook report/pack animation mismatch; check matching output and report")
    assert {"armsFire", "gunFire", "armsIdle", "armsInspect", "armsReload", "gunReload"} <= doc["anims"].keys()
    for action in ("ReloadEmpty", "FireAlt", "FireZoomed"):
        assert ("arms" + action in doc["anims"]) == ("gun" + action in doc["anims"])
    for material in doc["skinMaterials"]:
        # The local shell preview material is generated for either shotgun.
        if path.stem in ("shorty", "bucky") and material["name"] == "shorty-shell-preview":
            meta = {"blend": "Opaque"}
            mats = doc["skinMaterials"]
            assert all(mats[g["materialIndex"]]["name"] == material["name"] for g in doc["reloadRound"]["groups"])
        else:
            meta = report["materials"][material["name"]]
        assert (material.get("alphaMode") == "BLEND") == ("Translucent" in meta["blend"])
        assert {"map", "normalMap", "roughnessMap"} <= material["materialMaps"].keys()
        assert material["normalScaleY"] == -1
        assert all(eq.PREFIX + image in images for image in material["materialMaps"].values())
    points = []
    counts = np.zeros(2, dtype=int)
    for name, spec in doc.items():
        if not isinstance(spec, dict) or "verts" not in spec or name == "arms":
            continue
        p, size = doc["offsets"][name + ".mesh"]
        n, tris = spec["verts"], spec["tris"]
        if path.stem in ("shorty", "bucky") and name == "reloadRound":
            assert (n, tris) == ((76, 144) if path.stem == "shorty" else (38, 72))
        else:
            counts += [n, tris]
        assert size == 40 * n + tris * 6
        buf = bs[stem + ".bin"]
        assert np.isfinite(np.frombuffer(buf, "<f", 8 * n, p)).all()
        positions = np.frombuffer(buf, "<f", 3 * n, p).reshape(-1, 3)
        if name not in ("magazineSpare", "reloadRound"):
            points.append(positions)
        normals = np.frombuffer(buf, "<f", 3 * n, p + 12 * n).reshape(-1, 3)
        assert np.allclose(np.linalg.norm(normals, axis=1), 1, atol=.001)
        assert np.frombuffer(buf, "u1", 4 * n, p + 32 * n).max() < len(report["bones"])
        assert (np.frombuffer(buf, "u1", 4 * n, p + 36 * n).reshape(-1, 4).sum(1) == 255).all()
        indices = np.frombuffer(buf, "<u2", tris * 3, p + 40 * n).reshape(-1, 3)
        assert indices.max() < n
        a, b, c = positions[indices].transpose(1, 0, 2)
        area = np.cross(b - a, c - a)
        assert (area * normals[indices].mean(1)).sum() > 0
        cursor = 0
        for group in sorted(spec["groups"], key=lambda g: g["start"]):
            assert group["start"] == cursor and group["materialIndex"] < len(doc["skinMaterials"])
            cursor += group["count"]
        assert cursor == 3 * tris
    assert np.array_equal(counts, np.sum(list(report["parts"].values()), axis=0))
    vertices = np.concatenate(points)
    assert np.allclose([vertices.min(0), vertices.max(0)], report["bbox"], atol=.001)
    for key in ("ads", "locomotion"):
        if key not in report:
            continue
        graph = document(bs, report[key])
        assert graph["tScale"] > 0 and graph["qScale"] > 0
        for label, clip in graph["clips"].items():
            for field, suffix, stride in (("bones", "anim", 14), ("hold", "hold", 28), ("scaleBones", "scale", 12)):
                rows = clip.get(field, [])
                if not rows and suffix == "scale":
                    continue
                count = len(rows) * (1 if field == "hold" else clip["frames"])
                assert graph["offsets"][label + "." + suffix][1] >= stride * count
    return len(doc["anims"]) + 2


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--content", type=Path, default=eq.NATIVE / "assets-local/content")
    parser.add_argument("--agents", type=Path, default=eq.NATIVE / "assets-local/content")
    parser.add_argument("--reference", type=Path, default=eq.NATIVE.parent)
    parser.add_argument("--report", type=Path, default=eq.NATIVE / "assets-local/_work/equipment.json")
    parser.add_argument("--output", type=Path, help="Optional validation report output (otherwise read-only)")
    parser.add_argument("--only", nargs="+", choices=list(eq.IDS.values()), help="Validate a partial cook")
    args = parser.parse_args()
    reports = ax.load(args.report)
    agents, arms = [], []
    for agent in ("jett", "neon", "chamber", "reyna", "iso", "raze", "cypher", "smonk"):
        agents.append(document(validate(args.agents / "agents" / (agent + "-local.pack"))[0], "rig"))
        name = "jett-kit" if agent == "jett" else agent + "-player-arms"
        data = document(validate(args.agents / "aim-viewmodel" / (name + ".pack"))[0], eq.PREFIX + name)
        arms.append(data["arms"]["skeleton"]["names"])
    stock = ax.reference_tables(args.reference)[0]
    registry = (eq.NATIVE / "engine/core/include/av/core/stock_guns.hpp").read_text()
    assert set(re.findall(r'"([a-z]+)"', registry)) == set(eq.IDS.values()) - {"melee"}
    rows = []
    for code, key in eq.IDS.items():
        if args.only and key not in args.only:
            continue
        report = reports[key]
        assert report["source"] == code
        for timing in report["timing"].values():
            assert timing["json"] and abs(timing["frameDelta"]) < .05
            for _, start, end, length in timing["notifies"]:
                assert -.01 <= start <= end <= length + .05
        for body, gun, original in report["pairs"].values():
            assert body > 0 and gun > 0 and (not original or abs(body - gun) <= .001)
        path = args.content / "equipment" / ("weapon-" + key + ".pack")
        bs, _ = validate(path)
        rig = document(bs, "rig")
        spec = rig["equipment"]
        count = spec["start"]
        assert spec["id"] == key and rig["names"][:count] == stock["names"]
        assert rig["bind"]["parents"][:count] == stock["bind"]["parents"]
        assert rig["names"][count:] == ["gun/" + n for n in report["bones"]]
        assert rig["animated"] == list(range(len(rig["names"])))
        assert set(rig["clips"]) == report["tp"].keys()
        assert {"TP_idle", "TP_equip", "TP_crouch"} <= rig["clips"].keys()
        for name, clip in rig["clips"].items():
            track = rig["tracks"][clip["track"]]
            assert all((j >= count) == name.startswith("GN_") for j in track["moving"])
            assert clip["duration"] > 0 and len(track["moving"]) > 0
            offset, length = track["q"]
            qs = np.frombuffer(bs["models.bin"], "<i2", length // 2, offset).reshape(-1, 4) / 32767
            assert np.allclose(np.linalg.norm(qs, axis=1), 1, atol=.0002)
        mesh = document(bs, "mesh")
        assert [mesh["verts"], mesh["tris"]] == report["third"]
        assert bool(mesh["blendedIndices"]) == any("Translucent" in m["blend"] for m in report["materials"].values())
        buf = bs["mesh.bin"]
        pos, _, _, j, _, _, inv = mesh["layout"]
        assert np.frombuffer(buf, "u1", 4 * mesh["verts"], j).min() >= count
        points = np.frombuffer(buf, "<i2", 3 * mesh["verts"], pos).reshape(-1, 3) / 10
        assert np.allclose([points.min(0), points.max(0)], [[report["bbox"][i][0], -report["bbox"][1-i][1], report["bbox"][i][2]]
                                 for i in range(2)], atol=.051)
        bind = ax.world(dict(parents=rig["bind"]["parents"], t=rig["bind"]["localT"], q=rig["bind"]["localQ"]))
        inverse = np.frombuffer(buf, "<f", offset=inv).reshape(-1, 4, 4).transpose(0, 2, 1)
        assert np.max(abs(bind @ inverse - np.eye(4))) < .0001
        if key == "melee":
            assert all("TP_" + tag in rig["clips"] for tag in eq.MELEE)
            assert all("TP_" + grip + "_equip" in rig["clips"] for grip in eq.GRIPS)
            fp = 0
        else:
            assert {"TP_reload", "GN_reload", "TP_fire", "GN_fire"} <= rig["clips"].keys()
            assert rig["names"][spec["muzzle"]] == "gun/Muzzle"
            assert bind[spec["muzzle"], 0, 3] > 0
            name = "default-vandal" if key == "vandal" else key
            fp = viewmodel(args.content / "aim-viewmodel" / (name + ".pack"), arms, report)
        drift = np.max([retarget(rig, bs, agents, joint)
                        for joint in ("R_WeaponPoint", "R_Hand", "L_Hand")], axis=0).tolist()
        assert drift[0] < .01 and drift[1] < .01, (key, drift)
        print(key, "FP", fp, "TP", len(rig["clips"]), "socket delta (cm, deg)", drift, flush=True)
        rows.append(dict(id=key, fp=fp, tp=len(rig["clips"]), socket=drift))
    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_bytes(eq.encode(rows))


if __name__ == "__main__":
    main()
