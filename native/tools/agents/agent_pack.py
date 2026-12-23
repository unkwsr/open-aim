"""AIMVALPK v1 for blob/image-only content. Mirrors rust/av_pack/src/pack.rs."""

import base64
import json
from pathlib import Path
import struct
import sys
import tempfile
import shutil
import os

import numpy as np

import xxhash


def encode(value):
    return json.dumps(value, separators=(",", ":"), allow_nan=False).encode()


def u64(n):
    return struct.pack("<Q", n)


def write(path, blobs, images):
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = None
    try:
        with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as f:
            tmp = Path(f.name)
            f.write(bytes(36))

            def block(data):
                if isinstance(data, str):
                    data = data.encode()
                f.write(u64(len(data)))
                f.write(data)

            f.write(bytes(40))
            f.write(u64(len(blobs)))
            for key, data in blobs.items():
                block(key)
                block(data if isinstance(data, (bytes, bytearray)) else encode(data))
            f.write(u64(len(images)))
            for name, (im, srgb) in images.items():
                block(name)
                f.write(struct.pack("<BBQII", 0, srgb, 1, *im.size))
                block(im.convert("RGBA").tobytes())
        with tmp.open("r+b") as f:
            f.seek(36)
            payload = f.read()
            key = xxhash.xxh3_64_intdigest(payload)
            h = xxhash.xxh3_64(u64(key))
            h.update(payload)
            f.seek(0)
            f.write(struct.pack("<8sIQQQ", b"AIMVALPK", 1, key, len(payload), h.intdigest()))
            del payload
        validate(tmp)
        if path.exists():
            if path.read_bytes() == tmp.read_bytes():
                return
            backup = path.with_suffix(".pack.bak")
            if backup.exists():
                raise FileExistsError(f"Preserving existing backup {backup}")
            shutil.copy2(path, backup)
        os.replace(tmp, path)
    finally:
        if tmp is not None:
            tmp.unlink(missing_ok=True)


def validate(path, *, textures=None):
    data = path.read_bytes()
    magic, v, key, size, checksum = struct.unpack_from("<8sIQQQ", data)
    assert magic == b"AIMVALPK" and v == 1 and size == len(data) - 36
    h = xxhash.xxh3_64(u64(key))
    h.update(memoryview(data)[36:])
    assert h.intdigest() == checksum and data[36:76] == bytes(40)
    at = 76

    def read(fmt):
        nonlocal at
        val = struct.unpack_from("<" + fmt, data, at)
        at += struct.calcsize("<" + fmt)
        return val

    def block():
        nonlocal at
        (n,) = read("Q")
        at += n
        assert at <= len(data)
        return memoryview(data)[at - n : at]

    blobs = {}
    for _ in range(read("Q")[0]):
        name = bytes(block()).decode()
        assert name not in blobs
        blobs[name] = block()
    images = set()
    for _ in range(read("Q")[0]):
        name = bytes(block()).decode()
        assert name not in images
        images.add(name)
        fmt, srgb, mips, w, h = read("BBQII")
        pixels = block()
        assert fmt == 0 and srgb <= 1 and mips == 1 and w and h and len(pixels) == 4 * w * h
        if textures is not None:
            textures[name] = (bool(srgb), np.frombuffer(pixels, "u1").reshape(h, w, 4))
    assert at == len(data)

    def array(buf, offset, count, dtype):
        assert offset >= 0 and count >= 0
        out = np.frombuffer(buf, dtype, count, offset)
        assert len(out) == count and np.isfinite(out).all()
        return out

    def document(key):
        return json.loads(bytes(blobs[key]))

    if "rig.json" in blobs:
        rig = document("rig.json")
        n = len(rig["names"])
        bind = rig["bind"]
        assert 0 < n <= 256 and len(set(rig["names"])) == n and len(bind["parents"]) == n
        assert {"Head", "R_WeaponPoint"} <= set(rig["names"])
        assert all(-1 <= p < i for i, p in enumerate(bind["parents"]))
        assert all(0 <= i < n for i in rig["animated"])
        assert len(base64.b64decode(bind["t"])) == 6 * n and len(base64.b64decode(bind["q"])) == 8 * n
        if "localQ" in bind:
            assert len(bind["localQ"]) == 4 * n and len(bind["localT"]) == 3 * n
            assert np.allclose(np.linalg.norm(np.reshape(bind["localQ"], (-1, 4)), axis=1), 1)
        for key, clip in rig["clips"].items():
            assert clip["base"] in rig["bases"] and clip["frames"] >= 1 and clip["duration"] >= 0
            if not clip.get("track"):
                continue
            track = rig["tracks"][clip["track"]]
            assert all(0 <= j < len(rig["animated"]) for j in track["moving"])
            for field, stride in [("t", 6), ("q", 8)]:
                p, length = track[field]
                assert 0 <= p <= p + length <= len(blobs["models.bin"])
                assert length == clip["frames"] * stride * len(track["moving"])
                if field == "q" and length:
                    q = array(blobs["models.bin"], p, length // 2, "<i2").reshape(-1, 4)
                    # The stock quantized tracks use approximate normalization (~0.9983).
                    tolerance = 0.0001 if "localQ" in bind else 0.002
                    assert np.allclose(
                        np.linalg.norm(q.astype(float) / 32767, axis=1), 1, atol=tolerance
                    ), key
        if "mesh.json" in blobs:
            m = document("mesh.json")
            buf = blobs["mesh.bin"]
            nv = m["verts"]
            p, norm, uv, j, w, idx, inv = m["layout"]
            assert [norm - p, uv - norm, j - uv, w - j, idx - w, inv - idx] == [
                6 * nv,
                3 * nv,
                4 * nv,
                4 * nv,
                4 * nv,
                m["tris"] * 6,
            ]
            assert array(buf, j, nv * 4, "u1").max() < n
            normals = array(buf, norm, nv * 3, "i1").reshape(-1, 3) / 127
            assert np.allclose(np.linalg.norm(normals, axis=1), 1, atol=0.008)
            assert (array(buf, w, nv * 4, "u1").reshape(-1, 4).sum(1) == 255).all()
            assert array(buf, idx, 3 * m["tris"], "<u2").max() < nv and inv + n * 64 == len(buf)
            assert np.allclose(np.linalg.det(array(buf, inv, n * 16, "<f").reshape(-1, 4, 4)), 1, atol=0.001)
            assert {"albedo", "normal", "orm"} <= images
            if "blade.json" in blobs:
                for part in document("blade.json")["parts"]:
                    assert part["texture"] in images
                    assert (
                        array(blobs["blade.bin"], part["idx"], part["tris"] * 3, "<u2").max() < part["verts"]
                    )
    if "locomotion.json" in blobs:
        doc = document("locomotion.json")
        for layer in ("legs", "upper"):
            part = doc[layer]
            assert len(part["slots"]) and all(0 <= i < len(rig["names"]) for i in part["slots"])
            for group in part["sets"].values():
                assert group["samples"]
                for sample in group["samples"]:
                    clip = part["clips"][sample["clip"]]
                    if not clip["frames"]:
                        assert sample["clip"] == "TP_Core_nullAddLocal"
                        continue
                    assert sample["clip"] in rig["clips"] and clip["length"] > 0
                    for k, stride in (("t", 6), ("q", 8)):
                        assert len(base64.b64decode(clip[k])) == stride * clip["frames"] * len(part["slots"])
    if "effects.json" in blobs:
        fx = document("effects.json")
        buf = blobs["effects.bin"]
        for names in fx["slots"].values():
            assert set(names) <= fx["meshes"].keys()
        for m in fx["meshes"].values():
            v, vl = m["vertices"]
            i, il = m["indices"]
            assert vl % 20 == il % 6 == 0 and array(buf, i, il // 2, "<u2").max() < vl // 20
            array(buf, v, vl // 4, "<f")
        for seq in fx["sequences"].values():
            p, length = seq["data"]
            assert length == seq["frames"] * 40 * len(fx["markers"]["names"])
            array(buf, p, length // 4, "<f")
        if fx["projectiles"]:
            sockets = {
                entry["StartBoneName"]
                for entries in fx["projectiles"].values()
                for entry in entries
                if "StartBoneName" in entry
            }
            assert sockets == {"Knife" + str(i) for i in range(1, 6)} <= set(fx["markers"]["names"])
    for name, value in blobs.items():
        if not name.endswith(".json"):
            continue
        doc = json.loads(bytes(value))
        if "offsets" in doc:
            buf = blobs[name[:-5] + ".bin"]
            for start, n in doc["offsets"].values():
                assert 0 <= start <= start + n <= len(buf)
            for part in ("arms", "gun"):
                if part not in doc or "skeleton" not in doc[part]:
                    continue
                m = doc[part]
                rig = m["skeleton"]
                count = len(rig["names"])
                assert 0 < count <= 256 and len(rig["parents"]) == count
                assert all(-1 <= p < i for i, p in enumerate(rig["parents"]))
                for k in ("texture", "normalTexture", "ormTexture", "emissiveTexture"):
                    if m.get(k):
                        assert "aim-viewmodel/" + m[k] in images
                p, n = doc["offsets"][part + ".mesh"]
                nv = m["verts"]
                assert n == 40 * nv + 6 * m["tris"]
                assert np.isfinite(np.frombuffer(buf, "<f", nv * 8, p)).all()
                normals = array(buf, p + nv * 12, nv * 3, "<f").reshape(-1, 3)
                assert np.allclose(np.linalg.norm(normals, axis=1), 1, atol=0.001)
                materials = m.get("overrides") if part == "arms" else doc.get("skinMaterials")
                if materials and m.get("groups"):
                    for material in materials:
                        for k in ("colorMap", "normalMap", "ormMap", "emissiveMap"):
                            if material.get(k):
                                assert "aim-viewmodel/" + material[k] in images
                        for texture in material.get("materialMaps", {}).values():
                            if texture:
                                assert "aim-viewmodel/" + texture in images
                    cursor = 0
                    for group in sorted(m["groups"], key=lambda g: g["start"]):
                        start, size = group["start"], group["count"]
                        assert start == cursor and size > 0 and size % 3 == 0
                        assert 0 <= group["materialIndex"] < len(materials)
                        cursor += size
                    assert cursor == m["tris"] * 3
                assert max(buf[p + 32 * nv : p + 36 * nv]) < count
                assert (np.frombuffer(buf, "u1", nv * 4, p + nv * 36).reshape(-1, 4).sum(1) == 255).all()
                assert np.frombuffer(buf, "<u2", 3 * m["tris"], p + nv * 40).max() < nv
            equip = name.endswith(".equip.json")
            specs = {k: doc[k] for k in ("arms", "gun")} if equip else doc.get("anims", {})
            if "inspectMotion" in doc:
                assert name.replace(".json", ".equip.json") in blobs
                assert doc["attach"]["bone"] in doc["arms"]["skeleton"]["names"]
                assert {"armsIdle", "gunIdle", "armsFire", "gunFire", "armsInspect", "gunInspect",
                        "armsAds", "armsAdsIn", "armsAdsOut"} <= specs.keys()
                if name.endswith("/headhunter.json"):
                    assert {"gunAdsIn", "gunAdsOut", "armsAdsIdle", "gunAdsIdle",
                            "armsAdsFire", "gunAdsFire"} <= specs.keys()
                assert 0 < specs["armsInspect"]["duration"] <= specs["gunInspect"]["duration"] + .001
                assert abs(specs["armsFire"]["duration"] - specs["gunFire"]["duration"]) < .001
            model = document(name.replace(".equip.json", ".json")) if equip else doc
            for k, clip in specs.items():
                p, n = doc["offsets"][k + ".anim"]
                assert (
                    n == clip["frames"] * len(clip["bones"]) * 40
                    and np.isfinite(np.frombuffer(buf, "<f", n // 4, p)).all()
                )
                assert (
                    0
                    <= min(clip["bones"])
                    <= max(clip["bones"])
                    < len(model[clip["rig"]]["skeleton"]["names"])
                )
                q = array(buf, p, n // 4, "<f").reshape(-1, 10)[:, 3:7]
                assert np.allclose(np.linalg.norm(q, axis=1), 1, atol=0.0001)
    return blobs, images


if __name__ == "__main__":
    for file in sys.argv[1:]:
        b, i = validate(Path(file))
        print(file, len(b), "blobs", len(i), "images", Path(file).stat().st_size, "bytes OK")
