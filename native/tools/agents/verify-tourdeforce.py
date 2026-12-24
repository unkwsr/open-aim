"""Verify the independently cooked Tour de Force 3P visual and shared actor rigs."""
from pathlib import Path
import importlib
import json
import numpy as np

ax = importlib.import_module("import-agent")
verify = importlib.import_module("verify-equipment-motion")
content = ax.NATIVE / "assets-local/content"


def bundle(path):
    b = verify.read_blobs(path)
    return json.loads(b["rig.json"]), b


def local_bind(rig):
    b = rig["bind"]
    return ax.world(dict(parents=[-1] * len(rig["names"]), t=b["localT"], q=b["localQ"]))


def world(rig, local):
    matrices = local.copy()
    for i, par in enumerate(rig["bind"]["parents"]):
        if par >= 0:
            matrices[i] = matrices[par] @ matrices[i]
    return matrices


def check():
    r, b = bundle(content / "equipment/weapon-tourdeforce.pack")
    raw = b["models.bin"]
    mesh = json.loads(b["mesh.json"])
    start = r["equipment"]["start"]
    core, _ = bundle(content / "agents/core-motion.pack")
    assert r["equipment"]["id"] == "tourdeforce"
    assert r["equipment"]["reload"] == 0
    assert start == len(core["names"]) == 117
    assert r["names"][:start] == core["names"]
    assert r["bind"]["parents"][:start] == core["bind"]["parents"]
    assert r["names"][start:] == ["gun/" + x.removeprefix("gun/") for x in r["names"][start:]]
    assert len(r["names"]) == 152
    assert mesh["verts"] == 13505 and mesh["tris"] == 15408
    assert len(mesh["materials"]) == 3 and "AB_Deadeye_S0_Rifle_3P_MI" in mesh["materials"]
    clips = r["clips"]
    assert len(clips) == 13
    for action in ("idle", "equip", "EquipFast", "fire", "zoom"):
        assert clips["TP_" + action]["duration"] == clips["GN_" + action]["duration"]
        assert clips["TP_" + action]["frames"] == clips["GN_" + action]["frames"]
    scales = {}
    for key, track in r["tracks"].items():
        ids = np.asarray(r["animated"])[track["moving"]]
        assert (ids >= start).all() if key.startswith("GN_") else (ids < start).all()
        frames = clips[key]["frames"]
        for axis, width in (("t", 3), ("q", 4)):
            off, length = track[axis]
            assert length == frames * len(ids) * width * 2
            assert off >= 0 and off + length <= len(raw)
            a = np.frombuffer(raw, "<i2", length // 2, off).reshape(frames, len(ids), width)
            if axis == "q":
                assert np.allclose(np.linalg.norm(a / 32767, axis=2), 1, atol=.0002)
        if "scale" in track:
            off, size = track["scale"]
            assert key.startswith("GN_") and size == frames * len(ids) * 3 * 4
            a = np.frombuffer(raw, "<f4", size // 4, off)
            assert np.isfinite(a).all() and (a >= 0).all() and (a <= 16).all()
            scales[key] = (float(a.min()), float(a.max()))
    assert set(scales) == {"GN_equip", "GN_EquipFast", "GN_fire", "GN_zoom"}
    data = b["mesh.bin"]
    n = mesh["verts"]
    o = mesh["layout"]
    positions = np.frombuffer(data, "<i2", n * 3, o[0]).reshape(n, 3) / 10
    joints = np.frombuffer(data, "u1", n * 4, o[3]).reshape(n, 4)
    weights = np.frombuffer(data, "u1", n * 4, o[4]).reshape(n, 4)
    indices = np.frombuffer(data, "<u2", mesh["tris"] * 3, o[5]).reshape(-1, 3)
    inv = np.frombuffer(data, "<f4", len(r["names"]) * 16, o[6]).reshape(-1, 4, 4).transpose(0, 2, 1)
    assert np.all(weights.sum(1) == 255) and np.all(joints >= start) and np.all(joints < len(r["names"]))
    assert indices.max() < n
    bind = world(r, local_bind(r))
    assert np.max(np.abs(bind @ inv - np.eye(4))) < 1e-4
    actor_rigs = []
    for path in sorted((content / "agents").glob("*-local.pack")):
        actor, a = bundle(path)
        actor_rigs.append((path.stem, actor))
    assert len(actor_rigs) == 8
    actor_rigs.append(("stock-Sova", core))
    shared_parent = dict(zip(core["names"], core["bind"]["parents"]))
    critical = ("Splitter", "Spine1", "Spine2", "Spine3", "L_Hand", "R_Hand", "R_WeaponPoint")
    for name, actor in actor_rigs:
        names = actor["names"]; parents = actor["bind"]["parents"]
        for key in critical:
            assert key in names, (name, key)
            ci = shared_parent[key]
            ai = parents[names.index(key)]
            assert names[ai] == core["names"][ci], (name, key)
        assert names[parents[names.index("R_WeaponPoint")]] == "R_Hand"
    print(f"PASS: X visual mesh {n} vertices/{mesh['tris']} triangles, 13 paired clips, shared 117 + 35 palette, 8 local rigs and stock-Sova socket topology")
    print("Authored visual scales", scales)

    # The existing first-person pack contains both original equip pairs;
    # activation uses the normal clip stored under the legacy Reload keys.
    fp = verify.read_blobs(content / "aim-viewmodel/tourdeforce.pack")
    stem = "aim-viewmodel/tourdeforce"
    manifest = json.loads(fp[stem + ".json"])
    equip = json.loads(fp[stem + ".equip.json"])
    for role, prefix in (("arms", "FP"), ("gun", "AB")):
        initial = manifest["anims"][role + "Reload"]
        ordinary = equip[role]
        assert initial["source"] == prefix + "_Deadeye_S0_X_Ultimate_Equip"
        assert ordinary["source"] == prefix + "_Deadeye_S0_X_Ultimate_FastEquip"
        assert abs(initial["duration"] - 3.0) < .001
        assert abs(ordinary["duration"] - 2.3166666) < .001
    print("PASS: existing 1P normal/fast appearance pair; no extra pack needed")


if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--content", type=Path, default=content)
    content = parser.parse_args().content
    check()
