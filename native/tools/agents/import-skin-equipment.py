"""Import qualified cosmetic 3P meshes; reference existing 1P material maps.

Run against a prepared viewmodels folder. The resulting mesh assets are
content-addressed and contain no textures. Only explicit, tested candidates
are enabled; unsupported skin rigs stay on the stock presentation.
"""
import argparse
import hashlib
import io
from contextlib import ExitStack
import json
import struct
import subprocess
from pathlib import Path
from typing import NamedTuple

import numpy as np

from agent_pack import validate
import importlib

ax = importlib.import_module("import-agent")
MAGIC = b"AIM3PSK1"
PARTS = ("gun", "magazine", "magazineSpare", "scope", "scopeGlass", "redDot", "silencer")
PILOTS = {
    "primordium-vandal": ("vandal", "primordium-vandal", ""),
    "primordium-vandal-cobalt": ("vandal", "primordium-vandal-cobalt", ""),
    "prime-axe": ("melee", "prime-axe", "Aggressive"),
    "smite-ghost": ("ghost", "smite-ghost", ""),
    "soulstrife": ("melee", "soulstrife", "Aggressive"),
    "half-life-crowbar": ("melee", "prime-axe-crowbar", "Aggressive"),
}
CUSTOM_GRIPS = {"l2-neo-frontier-axe": "Aggressive", "l2-oni-melee": "Fury"}
# Installed/native model names outside the built-in collection selector.
# Agent-specific -jettview and hands are not separate cosmetic IDs.
NATIVE_ONLY = {
    "champions-2021-karambit": "melee", "champions-2024-jade-sword": "melee",
    "orange-butterfly": "melee", "silkleaf-fan": "melee", "holo-meridian": "vandal",
    "kuronami-vandal-purple": "vandal", "kuronami-vandal-white": "vandal",
    "legion-vandal": "vandal", "legion-vandal-v1": "vandal",
    "legion-vandal-v2": "vandal", "legion-vandal-v3": "vandal", "prelude-vandal": "vandal",
}
VERTEX = np.dtype([("p", "<f4", 3), ("n", "<f4", 3), ("uv", "<f4", 2),
                   ("j", "u1", 4), ("w", "u1", 4)], align=False)
MIRROR = np.diag([1., -1., 1., 1.])


def read_viewmodel(path, stem, *, partial=False):
    """Read only the required blobs and image descriptors, not image payloads."""
    with ExitStack() as stack:
        f = stack.enter_context(path.open("rb"))
        end = path.stat().st_size
        if f.read(8) == b"AIMVALZ1":
            try:
                from compression import zstd
            except ImportError as exc:
                raise ValueError("Compressed skin packs require Python 3.14 or newer") from exc
            unpacked, index = struct.unpack("<II", f.read(8))
            if not 76 <= unpacked <= 512 * 1024**2 or not 0 <= index < end - 16:
                raise ValueError("Invalid compressed skin pack")
            f.seek(16 + index)
            with zstd.ZstdFile(f, mode="rb") as stream:
                decoded = stream.read(unpacked + 1)
            if len(decoded) != unpacked:
                raise ValueError("Skin decompression length mismatch")
            f = stack.enter_context(io.BytesIO(decoded))
            end = len(decoded)
        else:
            f.seek(0)
        header = f.read(36)
        magic, version, source_key, size, _ = struct.unpack("<8sIQQQ", header)
        if magic != b"AIMVALPK" or version != 1 or size != end - 36:
            raise ValueError(f"Bad viewmodel pack header: {path}")
        if not source_key:
            raise ValueError("Source pack has zero sourceKey; no reliable runtime identity")
        if f.read(40) != bytes(40):
            raise ValueError("Unexpected scene in viewmodel pack")

        def u64():
            return struct.unpack("<Q", f.read(8))[0]

        def take(n, read=True):
            if n < 0 or f.tell() + n > end:
                raise ValueError("Viewmodel pack block outside file")
            if read:
                return f.read(n)
            f.seek(n, 1)
            return None

        def name():
            return take(u64()).decode("utf-8")

        prefix = "aim-viewmodel/" + stem
        blobs, images = {}, {}
        for _ in range(u64()):
            key, n = name(), u64()
            if key in (prefix + ".json", prefix + ".bin"):
                if key in blobs:
                    raise ValueError("Duplicate viewmodel blob")
                blobs[key] = take(n)
            else:
                take(n, False)
        for _ in range(u64()):
            key = name()
            fmt, srgb, mips = struct.unpack("<BBQ", f.read(10))
            if key in images or not mips:
                raise ValueError("Duplicate or empty viewmodel image")
            size = None
            for _mip in range(mips):
                w, h = struct.unpack("<II", f.read(8))
                n = u64()
                if not w or not h or not n:
                    raise ValueError("Empty texture")
                if size is None:
                    size = (w, h)
                take(n, False)
            images[key] = (fmt, bool(srgb), size)
        if f.tell() != end:
            raise ValueError("Unexpected viewmodel trailing data")
    return (json.loads(blobs[prefix + ".json"]),
            blobs.get(prefix + ".bin") if partial else blobs[prefix + ".bin"], images, source_key)


def bind_world(rig):
    if len(rig["names"]) != len(rig["parents"]) or len(set(rig["names"])) != len(rig["names"]):
        raise ValueError("Invalid skin palette")
    if any(p < -1 or p >= i for i, p in enumerate(rig["parents"])):
        raise ValueError("Invalid skin parent order")
    t, q = np.reshape(rig["t"], (-1, 3)), np.reshape(rig["q"], (-1, 4))
    if len(t) != len(rig["names"]) or len(q) != len(t) or not np.isfinite(t).all() or not np.allclose(
            np.linalg.norm(q, axis=1), 1, atol=1e-4):
        raise ValueError("Invalid skin bind pose")
    return ax.world(rig)


def material(doc, mat, stem, images, spec=None):
    if mat.get("alphaMode", "OPAQUE") != "OPAQUE":
        raise ValueError("Unverified translucent or masked skin material")
    maps = mat.get("materialMaps", {})
    spec = spec or {}
    color = mat.get("unlitColor", mat.get("baseColorFactor", [1., 1., 1., 1.]))
    if len(color) == 3:
        color = [*color, 1.]
    if len(color) != 4 or not np.isfinite(color).all() or not all(0 <= c <= 1 for c in color):
        raise ValueError("Invalid material color")
    refs = {}
    # Unlit, solid-energy group has no source texture in the viewmodel.
    # Preserve its declared linear RGB instead of inheriting the body map.
    if "unlitColor" in mat:
        return {"map": {}, "color": color, **({"doubleSided": True} if mat.get("doubleSided") else {})}
    for kind, field, alternate, flag, suffix, srgb in (
        ("albedo", "map", "colorMap", "baseColorTexture", "color", True),
        ("normal", "normalMap", "normalMap", "normalTexture", "normal", False),
        ("orm", "roughnessMap", "ormMap", "ormTexture", "orm", False),
    ):
        # Legacy manifests store exact image names on the mesh spec. Use
        # those rather than inferring a name from the skin display ID.
        spec_field = "texture" if kind == "albedo" else flag
        value = maps.get(field) or mat.get(alternate)
        if value is None and mat.get(flag, True):
            value = spec.get(spec_field)
        if value is None and not spec.get("texture") and (mat.get(flag) or kind == "orm" and "unlitColor" not in mat):
            candidate = stem + "-" + suffix + ".png"
            if "aim-viewmodel/" + candidate in images:
                value = candidate
            elif mat.get(flag):
                raise ValueError(f"Missing material texture {candidate}")
        if value is not None:
            key = "aim-viewmodel/" + value
            if key not in images or images[key][1] != srgb:
                raise ValueError(f"Missing/mismatched color space: {key}")
            refs[kind] = key
    if mat.get("baseColorTexture") and "albedo" not in refs:
        raise ValueError("Missing required diffuse map")
    # Runtime multiplies linear RGB by the declared tint before SRGB upload.
    # This preserves per-group color even when the image is shared.
    if "normal" in refs and mat.get("normalScale", 1) != 1:
        raise ValueError("Non-unit normal scale is not qualified")
    normal_y = mat.get("normalScaleY", 1)
    if normal_y not in (-1, 1) or "normal" in refs and normal_y == -1 and images[refs["normal"]][0] != 0:
        raise ValueError("Unsupported normal map orientation")
    result = {"map": refs}
    if "albedo" not in refs or color != [1, 1, 1, 1]:
        result["color"] = color
    if mat.get("doubleSided", False):
        result["doubleSided"] = True
    if normal_y == -1 and "normal" in refs:
        result["normalScaleY"] = -1
    return result


def preview_material(doc, mat, stem, images, spec):
    """Class-compatible cosmetic material, preserving authored straight-alpha layers."""
    mat = dict(mat)
    color = np.asarray(mat.get("unlitColor", mat.get("baseColorFactor", [1., 1., 1., 1.])), dtype=float)
    if color.shape not in ((3,), (4,)) or not np.isfinite(color).all():
        raise ValueError("Invalid preview color")
    blend = mat.get("alphaMode") == "BLEND" and not mat.get("additive")
    opacity = float(np.clip(color[3], 0, 1)) if blend and len(color) == 4 else 1.
    color = np.clip(color[:3], 0, 1).tolist() + [opacity]
    maps = mat.get("materialMaps", {})
    result = {"map": {}, "color": color}
    if blend:
        result["blend"] = True
    for kind, field, alt, flag, srgb in (
        ("albedo", "map", "colorMap", "baseColorTexture", True),
        ("normal", "normalMap", "normalMap", "normalTexture", False),
        ("orm", "roughnessMap", "ormMap", "ormTexture", False),
    ):
        value = maps.get(field) or mat.get(alt)
        if value is None and mat.get(flag, True):
            value = spec.get("texture" if kind == "albedo" else flag)
        if value is None and mat.get(flag):
            suffix = "color" if kind == "albedo" else kind
            value = stem + "-" + suffix + ".png"
        if value:
            key = "aim-viewmodel/" + value
            if value.startswith("../aim-ui/collection/") and "/" not in value[len("../aim-ui/collection/"):]:
                key = value[3:]
            if key in images and images[key][1] == srgb:
                if kind == "normal" and (mat.get("normalScale", 1) != 1
                        or mat.get("normalScaleY", 1) != 1):
                    continue
                result["map"][kind] = key
            elif kind == "albedo":
                raise ValueError(f"Missing preview albedo: {key}")
    if mat.get("doubleSided"):
        result["doubleSided"] = True
    return result


def topology(positions, indices):
    _, remap = np.unique(np.rint(positions.astype(float) * 1000).astype(np.int64),
                         axis=0, return_inverse=True)
    i = remap.reshape(-1)[indices]
    edges = np.concatenate((i[:, [0, 1]], i[:, [1, 2]], i[:, [2, 0]]))
    edges.sort(axis=1)
    _, counts = np.unique(edges, axis=0, return_counts=True)
    if not len(counts):
        raise ValueError("Empty topology")
    return (float(np.count_nonzero(counts == 1) / len(counts)),
            float(np.count_nonzero(counts > 2) / len(counts)))


def preview_bone(src, dst, src_bind, dst_bind, j, offset):
    """Freeze known cosmetic bones to a proven, bind-equivalent ancestor."""
    name = src["names"][j]
    bone = "gun/" + name
    # These are skin-only decorative subtrees, not a generic unknown-bone
    # fallback. Keep class magazine/bolt/slide animation bindings independent.
    prefixes = ("Attachment_", "L_Edge_", "R_Edge_", "Edge_", "Familiar_",
                "Oni_Tassel_", "Oni_Nose_Ring", "Flower", "Leaf_", "Follow_",
                "Face_", "Accessory_", "Shuriken")
    i = int(j)
    while "gun/" + src["names"][i] not in dst["names"]:
        if not src["names"][i].startswith(prefixes) or src["parents"][i] < 0:
            raise ValueError(f"Unverified preview bone {bone}")
        i = src["parents"][i]
    target = "gun/" + src["names"][i]
    k = dst["names"].index(target)
    a, b = src["parents"][i], dst["parents"][k]
    if k < offset or (a < 0) != (b < 0) or (a >= 0 and "gun/" + src["names"][a] != dst["names"][b]):
        raise ValueError(f"Different skin bone hierarchy: {target}")
    error = float(np.max(np.abs(dst_bind[k] - MIRROR @ src_bind[i] @ MIRROR)))
    if error > .001:
        raise ValueError(f"Skin bind differs from stock animation: {target}")
    return k, target, error


def rigid_melee_mesh(doc, payload, src, src_bind, dst, dst_bind,
                     p, n, uv, joints, weights, idx, groups):
    """Use one authored idle cosmetic, with no simulation or dual attachment."""
    names = src["names"]
    primary = "R:Root" if doc.get("dualMelee") else "Root"
    if primary not in names or "gun/Root" not in dst["names"]:
        raise ValueError("Missing melee primary root")
    root, target = names.index(primary), dst["names"].index("gun/Root")
    if np.max(np.abs(dst_bind[target] - MIRROR @ src_bind[root] @ MIRROR)) > .001:
        raise ValueError("Melee root does not match stock attachment")
    # Freeze the actual authored packed idle pose, never an extended chain or
    # alternate inspection/deploy pose. All currently supported clips are TRS32.
    if np.all(joints[weights > 0] == root):
        posed = src_bind
    else:
        clip = doc["anims"]["gunIdle"]
        off, size = doc["offsets"]["gunIdle.anim"]
        bones = clip["bones"]
        if (clip.get("format") != "trs32" or not clip["frames"] or
                len(set(bones)) != len(bones) or not all(0 <= j < len(names) for j in bones) or
                size != clip["frames"] * len(bones) * 40 or off < 0 or off + size > len(payload)):
            raise ValueError("Invalid melee idle tracks")
        pose = np.frombuffer(payload, "<f4", len(bones)*10, off).reshape(-1,10)
        if not np.isfinite(pose).all() or not np.allclose(pose[:,7:], 1, atol=.001):
            raise ValueError("Unverified melee idle scale")
        idle = dict(src)
        t = np.array(src["t"], float).reshape(-1,3)
        q = np.array(src["q"], float).reshape(-1,4)
        t[bones], q[bones] = pose[:,:3], pose[:,3:7]
        idle["t"], idle["q"] = t.flatten().tolist(), q.flatten().tolist()
        posed = bind_world(idle)
    # Normalize the frame to the shared right-hand socket. Internal geometry
    # receives the source pose; runtime moves this single rigid assembly.
    delta = src_bind[root] @ np.linalg.inv(posed[root])
    transform = delta @ posed @ np.linalg.inv(src_bind)
    allowed = np.ones(len(names), bool)
    if doc.get("dualMelee"):
        dual = doc["dualMelee"]
        if (dual.get("leftRoot"),dual.get("rightRoot"),dual.get("leftAttachBone")) != ("L:Skeleton","R:Skeleton","L_WeaponPoint"):
            raise ValueError("Unverified dual attachment")
        allowed = np.array([name.startswith("R:") for name in names])
        if "R:Chain_jnt_1" in names:
            # Only the rigid mounted dagger: the chain would protrude through
            # the actor and requires an unavailable chain animation.
            allowed[:] = False
            allowed[names.index("R:Chain_jnt_1")] = True
    elif doc.get("naruKami"):
        if "Katana_J" not in names:
            raise ValueError("Missing authored primary katana")
        allowed[:] = False
        allowed[names.index("Katana_J")] = True

    keep = np.all(allowed[joints] | (weights == 0), axis=1)
    if not np.any(keep):
        raise ValueError("Missing primary melee vertices")
    selected, selected_groups = [], []
    covered = np.zeros(len(idx)*3, np.uint8)
    cursor = 0
    for g in groups:
        start, count = g["start"], g["count"]
        if start < 0 or count <= 0 or start % 3 or count % 3 or start+count > len(idx)*3:
            raise ValueError("Invalid primary mesh group")
        covered[start:start+count] += 1
        face = idx[start//3:(start+count)//3]
        face = face[np.all(keep[face], axis=1)]
        if len(face):
            selected.append(face)
            selected_groups.append(dict(start=cursor,count=len(face)*3,materialIndex=g["materialIndex"]))
            cursor += len(face)*3
    if np.any(covered != 1) or not selected:
        raise ValueError("Invalid primary mesh groups")
    faces = np.concatenate(selected)
    used, remap = np.unique(faces.reshape(-1), return_inverse=True)
    faces = remap.reshape(-1,3).astype("<u2")
    if len(used) < 3 or len(faces) < 1:
        raise ValueError("Missing primary mesh")
    # Apply original skinning exactly once at the sampled idle pose.
    pp, nn = np.zeros((len(used),3)), np.zeros((len(used),3))
    for j in np.unique(joints[used][weights[used] > 0]):
        w = np.sum(np.where(joints[used] == j, weights[used], 0), axis=1) / 255.
        pp += w[:,None] * (p[used] @ transform[j,:3,:3].T + transform[j,:3,3])
        nn += w[:,None] * (n[used] @ transform[j,:3,:3].T)
    length = np.linalg.norm(nn,axis=1)
    if not np.isfinite(pp).all() or not np.isfinite(nn).all() or np.any(length < 1e-5):
        raise ValueError("Bad frozen melee pose")
    nn /= length[:,None]
    if np.max(np.ptp(pp,axis=0)) > 100 or np.max(np.abs(pp)) > 80:
        raise ValueError("Preview melee extends outside held geometry")
    return pp.astype("<f4"), nn.astype("<f4"), uv[used], faces, selected_groups, target


def convert(doc, payload, images, stock, stem, weapon, *, preview=False):
    """Map all weighted bones by exact name/parent and equivalent mirrored bind."""
    rigid_melee = preview and weapon == "melee"
    if doc.get("dualMelee") and not rigid_melee:
        raise ValueError("No verified third-person dual stance")
    attach = doc["attach"]
    if attach.get("bone") != ("R_WeaponPoint" if weapon == "melee" else "MasterWeapon") or not np.allclose(
            attach.get("q", []), [.5, .5, .5, -.5], atol=1e-5):
        raise ValueError("Unexpected source attachment")
    unexpected = [k for k in doc["offsets"] if k.endswith(".mesh")
                  and k[:-5] not in (*PARTS, "arms")]
    if preview:
        unexpected = [k for k in unexpected if k not in ("gunAura.mesh", "optic.mesh")]
    if unexpected:
        raise ValueError(f"Unsupported mesh attachments: {unexpected}")

    src = doc["gun"]["skeleton"]
    dst = {"names": stock["names"], "parents": stock["bind"]["parents"],
           "t": stock["bind"]["localT"], "q": stock["bind"]["localQ"]}
    src_bind, dst_bind = bind_world(src), bind_world(dst)
    offset = stock["equipment"]["start"]
    if stock["equipment"]["id"] != weapon or len(dst["names"]) > 256:
        raise ValueError("Mismatched stock equipment")
    material_defs = doc.get("skinMaterials")
    if not isinstance(material_defs, list) or not material_defs:
        raise ValueError("No qualified skin material declarations")

    vertices, triangles, parts, report = [], [], [], []
    palette = {}
    vertex_count = index_count = 0
    primordium = weapon == "vandal" and stem in ("primordium-vandal", "primordium-vandal-cobalt")
    main_magazine_seen = False
    for part in PARTS:
        if part + ".mesh" not in doc["offsets"]:
            continue
        spec = doc[part]
        nv, nt = spec["verts"], spec["tris"]
        off, size = doc["offsets"][part + ".mesh"]
        expected = 40 * nv + 6 * nt
        embedded_tangent = size == expected + 16 * nv and spec.get("tangentOffset") == off + expected
        if nv < 1 or nt < 1 or nv + vertex_count > 65536 or (size != expected and not embedded_tangent) or off < 0 or off + size > len(payload):
            raise ValueError(f"Unsupported or invalid mesh layout: {part}")
        raw = memoryview(payload)[off:off + size]
        p = np.frombuffer(raw, "<f4", nv * 3).reshape(nv, 3)
        n = np.frombuffer(raw, "<f4", nv * 3, nv * 12).reshape(nv, 3)
        uv = np.frombuffer(raw, "<f4", nv * 2, nv * 24).reshape(nv, 2)
        joints = np.frombuffer(raw, "u1", nv * 4, nv * 32).reshape(nv, 4)
        weights = np.frombuffer(raw, "u1", nv * 4, nv * 36).reshape(nv, 4)
        idx = np.frombuffer(raw, "<u2", nt * 3, nv * 40).reshape(nt, 3)
        if not (np.isfinite(p).all() and np.isfinite(n).all() and np.isfinite(uv).all()
                and np.allclose(np.linalg.norm(n, axis=1), 1, atol=.01)
                and idx.max() < nv and np.all(weights.sum(1) == 255)
                and np.all(joints[weights > 0] < len(src["names"]))):
            raise ValueError(f"Invalid source mesh: {part}")
        # A rigid vertex can be mapped without collapsing an authored deformation.
        # Only allow rigid weights in these pilots, preserving all visual mechanics.
        if not preview and np.any(np.count_nonzero(weights, axis=1) != 1):
            raise ValueError(f"Unverified multi-bone weights: {part}")
        if (primordium or preview) and part == "magazine":
            if {src["names"][j] for j in np.unique(joints[weights > 0])} != {"Magazine_Main"}:
                raise ValueError("Main magazine binding changed")
            main_magazine_seen = True
        if (primordium or preview) and part == "magazineSpare":
            # The separate 1P spare is attached to Magazine_Extra, whose 3P
            # stock mesh has no vertices and no visibility window. Preserve
            # the validated main magazine; never expose the 1P-only duplicate.
            if (not main_magazine_seen and not preview) or {src["names"][j] for j in np.unique(joints[weights > 0])} != {"Magazine_Extra"}:
                raise ValueError("Spare magazine binding changed")
            report.append(dict(part=part, verts=nv, tris=nt,
                               omitted="1P-only spare, no stock 3P visibility window"))
            continue
        if preview and "Magazine_Extra" in {src["names"][j] for j in np.unique(joints[weights > 0])}:
            raise ValueError(f"Unverified embedded spare magazine: {part}")
        groups = spec.get("groups", [{"start": 0, "count": nt * 3, "materialIndex": 0}])
        if rigid_melee:
            if part != "gun":
                raise ValueError(f"Unverified extra melee mesh: {part}")
            p, n, uv, idx, groups, target = rigid_melee_mesh(
                doc, payload, src, src_bind, dst, dst_bind, p, n, uv, joints, weights, idx, groups)
            nv, nt = len(p), len(idx)
            joints = np.zeros((nv,4), np.uint8)
            weights = np.zeros_like(joints)
            weights[:,0] = 255
        remap = {}
        frozen = {}
        max_bind_error = 0.
        for j in np.unique(joints[weights > 0]):
            if rigid_melee:
                remap[0] = target
                palette[str(target)] = "gun/Root"
                continue
            bone = "gun/" + src["names"][j]
            if preview:
                k, target, error = preview_bone(src, dst, src_bind, dst_bind, j, offset)
                if bone != target:
                    frozen[bone] = target
                remap[int(j)] = k
                palette[str(k)] = target
                max_bind_error = max(max_bind_error, error)
                continue
            if bone not in dst["names"]:
                raise ValueError(f"Missing stock animated bone {bone}")
            k = dst["names"].index(bone)
            a, b = src["parents"][j], dst["parents"][k]
            if k < offset or (a < 0) != (b < 0) or (a >= 0 and "gun/" + src["names"][a] != dst["names"][b]):
                raise ValueError(f"Different skin bone hierarchy: {bone}")
            error = float(np.max(np.abs(dst_bind[k] - MIRROR @ src_bind[j] @ MIRROR)))
            max_bind_error = max(max_bind_error, error)
            if error > .001:
                raise ValueError(f"Skin bind differs from stock animation: {bone}")
            remap[int(j)] = k
            palette[str(k)] = bone
        # The source and reflected stock bind are equivalent. Reflect every vertex
        # and reverse winding exactly once; retain UVs and the mapped weights.
        v = np.zeros(nv, dtype=VERTEX)
        v["p"] = p * [1, -1, 1]
        v["n"] = n * [1, -1, 1]
        v["uv"] = uv
        v["w"] = weights
        for j, k in remap.items():
            v["j"][(joints == j) & (weights > 0)] = k
        face = np.cross(p[idx[:, 1]] - p[idx[:, 0]], p[idx[:, 2]] - p[idx[:, 0]])
        agree = np.einsum("ij,ij->i", face, n[idx].sum(1)) > 0
        if rigid_melee and np.count_nonzero(agree) < .01 * nt:
            # One source exporter has a uniformly reversed front face. A
            # global reversal is safe only when >=99% of faces agree after it.
            idx = idx[:, [0,2,1]]
            agree = np.einsum("ij,ij->i", -face, n[idx].sum(1)) > 0
        if np.count_nonzero(agree) < .99 * nt:
            raise ValueError(f"Unexpected winding/normals: {part}")
        tangent_ok = True
        if embedded_tangent and not rigid_melee:
            # Agents reconstruct tangents from UV derivatives. Qualify an
            # authored tangent tail only when it agrees with that basis.
            tangent = np.frombuffer(raw, "<f4", nv * 4, expected).reshape(nv, 4)
            e1, e2 = p[idx[:, 1]] - p[idx[:, 0]], p[idx[:, 2]] - p[idx[:, 0]]
            d1, d2 = uv[idx[:, 1]] - uv[idx[:, 0]], uv[idx[:, 2]] - uv[idx[:, 0]]
            det = d1[:, 0] * d2[:, 1] - d1[:, 1] * d2[:, 0]
            valid = np.abs(det) > 1e-8
            if not np.any(valid) or not np.isfinite(tangent).all() or not np.allclose(
                    np.linalg.norm(tangent[:, :3], axis=1), 1, atol=.01):
                raise ValueError(f"Invalid source tangents: {part}")
            basis = (e1 * d2[:, 1, None] - e2 * d1[:, 1, None])[valid] / det[valid, None]
            basis /= np.maximum(np.linalg.norm(basis, axis=1, keepdims=True), 1e-9)
            agreement = (tangent[idx[valid], :3] * basis[:, None, :]).sum(2)
            if np.mean(agreement > .8) < .99:
                if not preview:
                    raise ValueError(f"Authored tangent basis is incompatible: {part}")
                tangent_ok = False
        boundary, nonmanifold = topology(p, idx)
        if boundary > (.20 if preview else .08) or nonmanifold > (.05 if preview else .02):
            raise ValueError(f"Unverified open or non-manifold mesh: {part}")
        covered = np.zeros(nt * 3, np.uint8)
        selected = []
        kept = 0
        for group in groups:
            first, count, mi = (group[k] for k in ("start", "count", "materialIndex"))
            if first < 0 or count <= 0 or first % 3 or count % 3 or first + count > nt * 3 or not 0 <= mi < len(material_defs):
                raise ValueError(f"Invalid material group: {part}")
            mat = material_defs[mi]
            if preview and (mat.get("championsOutline") or mat.get("midasGlow") or
                            mat.get("midasGoldenLine") or "decal" in mat.get("name", "").lower()):
                # Separate overlays are not structural body geometry.
                covered[first:first + count] = np.maximum(covered[first:first + count], 1)
                continue
            covered[first:first + count] += 1
            if preview:
                pm = preview_material(doc, mat, stem, images, spec)
                if rigid_melee or not tangent_ok:
                    # No trustworthy tangent basis for this preview section.
                    pm["map"].pop("normal", None)
                parts.append(dict(first=index_count + kept, count=count, socket="right", **pm))
                selected.append(idx.reshape(-1)[first:first + count].reshape(-1, 3))
                kept += count
            else:
                parts.append(dict(first=index_count + first, count=count, socket="right",
                                  **material(doc, mat, stem, images, spec)))
        if np.any(covered != 1):
            raise ValueError(f"Missing or overlapping material ranges: {part}")
        if preview:
            if not selected or kept < .45 * nt * 3:
                raise ValueError(f"Too much preview geometry removed: {part}")
            idx = np.concatenate(selected)
            nt = len(idx)
        vertices.append(v.tobytes())
        triangles.append((idx[:, [0, 2, 1]].astype(np.uint32) + vertex_count).astype("<u2").tobytes())
        vertex_count += nv
        index_count += 3 * nt
        report.append(dict(part=part, verts=nv, tris=nt, boundary=boundary,
                           nonmanifold=nonmanifold, bindError=max_bind_error,
                           **({"frozen": frozen} if frozen else {})))
    if not vertices:
        raise ValueError("Missing visual geometry")
    asset = MAGIC + struct.pack("<II", vertex_count, index_count) + b"".join(vertices + triangles)
    if preview:
        try:
            preview_budget(asset, parts, images)
        except ValueError as exc:
            if str(exc) != "Preview material budget exceeded":
                raise
            # Keep authored diffuse/chroma; use constant normal and ORM
            # rather than upload above the renderer's bounded cache limit.
            for part in parts:
                part["map"].pop("normal", None)
                part["map"].pop("orm", None)
            preview_budget(asset, parts, images)
            report.append({"approximation": "albedo-only preview to fit GPU budget"})
    return asset, parts, report, palette


def preview_budget(asset, parts, images):
    """Conservative RGBA8 full-chain bound for each distinct runtime material."""
    if len(parts) > 32 or len(asset) > 8 * 1024**2:
        raise ValueError("Preview segment/geometry budget exceeded")
    seen = set()
    # GPU expands weights to four floats; allow for aligned glm Vertex.
    _, nv, ni = struct.unpack_from("<8sII", asset)
    total = 64 * nv + 2 * ni
    for part in parts:
        refs = tuple(part["map"].get(k, "") for k in ("albedo", "normal", "orm"))
        color = tuple(part.get("color", [1., 1., 1., 1.]))
        key = (refs, color, part.get("normalScaleY", 1))
        if key in seen:
            continue
        seen.add(key)
        for ref in refs:
            if not ref:
                total += 4
                continue
            fmt, srgb, (w, h) = images[ref]
            # Do not speculate about missing compressed mip levels, transforms,
            # or unsupported formats in the optional preview.
            if fmt != 0:
                raise ValueError("Preview texture requires unverified compressed path")
            while max(w,h) > 1024:
                w, h = max(1,w//2), max(1,h//2)
            while True:
                total += 4*w*h
                if w == h == 1:
                    break
                w, h = max(1,w//2), max(1,h//2)
    if total > 48 * 1024**2:
        raise ValueError("Preview material budget exceeded")
    return total


# Match authored S0 family prefixes, not display names or skin IDs.
# The list is the known family set exported by import-equipment.py.
MELEE_GRIPS = ("Aggressive_Staff", "Aggressive", "Fury", "Macaron", "Tactical")


class GripChoice(NamedTuple):
    grip: str
    reason: str
    crouch_idle_when_moving: bool = False


def choose_melee_grip(doc, asset, stock, authored=""):
    """Return a verified family, or an explicitly approximate sword grip.

    3P family clips are independent of the cosmetic render mesh. A short
    blade keeps the stock grip unless the source explicitly declares a
    compatible S0 family. Long primary katana/wakizashi uses the stock
    forward-held Aggressive family; the original dual/Afterglow 3P montage
    is not available. Never infer a hammer/axe/knife type from a display ID.
    """
    clips = stock.get("clips", {})
    def metadata_object(container, key):
        value = container.get(key)
        if value is None:
            return {}
        if not isinstance(value, dict):
            raise ValueError(f"Invalid melee metadata object: {key}")
        return value

    def available(grip):
        prefix = "TP_" + grip + "_"
        return (any(prefix + name in clips for name in ("idle", "Idle"))
                and prefix + "equip" in clips
                and prefix + "Attack01" in clips)
    if authored:
        if authored not in MELEE_GRIPS or not available(authored):
            raise ValueError(f"Missing authored melee family: {authored}")
        return GripChoice(authored, "verified authored family")
    # Future authored custom packs may opt in via the existing skin
    # manifest. This is an explicit art-direction choice, not inference.
    declared = metadata_object(doc, "skin").get("thirdPersonGrip")
    if declared is not None:
        if declared == "S0":
            if all("TP_" + name in clips for name in ("idle", "equip", "Attack01")):
                return GripChoice("", "explicit stock grip in skin manifest")
            raise ValueError("Missing declared stock melee clips")
        if not isinstance(declared, str) or declared not in MELEE_GRIPS or not available(declared):
            raise ValueError("Invalid or unavailable declared thirdPersonGrip")
        return GripChoice(declared, "explicit preview grip in skin manifest")
    source = metadata_object(metadata_object(doc, "anims"), "armsIdle").get("source") or ""
    if not isinstance(source, str):
        raise ValueError("Invalid melee idle source")
    for grip in MELEE_GRIPS:
        if source.startswith("FP_Core_Melee_S0_" + grip + "_"):
            if available(grip):
                return GripChoice(grip, "matching authored S0 family and 3P clips")
            return GripChoice("", "authored family unavailable; default grip")
    # The converter already proved the primary and exact attachment.
    # Naru's source manifest declares its initial katana; the single
    # right Wakizashi comes from a distinct authored dual rig.
    names = doc["gun"]["skeleton"]["names"]
    naru = metadata_object(doc, "naruKami")
    role_bones = metadata_object(naru, "bones")
    katana = naru.get("start") == "katana" and role_bones.get("katana") == "Katana_J" and "Katana_J" in names
    wakizashi = bool(doc.get("dualMelee")) and "Dual_Wakizashi_" in source
    # Other future single blades can explicitly name Katana/Sword in
    # the authored animation family; no classification by marketing name.
    sword = (source.startswith("FP_Core_Melee_") and
             any(token in source.split("_") for token in ("Katana", "Sword", "Wakizashi")))
    if (katana or wakizashi or sword) and available("Aggressive"):
        # In the proven attachment frame +Z is the longitudinal blade
        # direction. A substantial narrow primary extending forward
        # rules out small knife and multi-object impostors.
        magic, nv, _ = struct.unpack_from("<8sII", asset)
        if magic != MAGIC or not nv:
            raise ValueError("Invalid melee preview geometry")
        v = np.frombuffer(asset, VERTEX, nv, 16)["p"]
        span = np.ptp(v, axis=0)
        if (span[2] >= 50 and span[2] >= 3 * max(span[0], span[1]) and
                np.max(v[:, 2]) >= 30 and np.min(v[:, 2]) <= 0):
            # The authored crouch-walk poses are safe for the actual
            # Aggressive axes, but long cosmetic swords can hit the thigh.
            # Only this approximation holds the family crouch-idle upper pose.
            return GripChoice("Aggressive", "long single sword: forward-held 3P family approximation", True)
    return GripChoice("", "no confirmed alternative 3P family; default grip")


def read_collection(path):
    # The web module creates a UI and is not a CommonJS data module.
    # Evaluate only its local WEAPONS initializer, including chroma flatMap
    # expressions, without running the surrounding browser code.
    script = r"""
const source = require('node:fs').readFileSync(process.argv[1], 'utf8');
const match = source.match(/^  const WEAPONS = (\[[\s\S]*?^  \]);/m);
if (!match) throw new Error('Missing WEAPONS catalog initializer');
const weapons = require('node:vm').runInNewContext('(' + match[1] + ')', {}, {timeout: 1000});
console.log(JSON.stringify(weapons));
"""
    return json.loads(subprocess.check_output(["node", "-e", script, str(path)], text=True))


def collection_candidates():
    app = Path(__file__).resolve().parents[3] / "app" / "collection.js"
    collections = read_collection(app)
    for weapon in collections:
        for skin in weapon["skins"]:
            id = skin["id"]
            if id in ("default", "default-vandal"):
                continue
            stem = {"half-life-crowbar": "prime-axe-crowbar",
                    "prelude-vandal": "prelude-chaos-vandal-standard"}.get(
                        id, id.replace("prelude-vandal-", "prelude-chaos-vandal-"))
            grip = {"prime-axe": "Aggressive", "half-life-crowbar": "Aggressive",
                    "soulstrife": "Aggressive"}.get(id, "")
            # Prelude collection aliases are resolved to canonical model IDs by
            # host_settings.cpp; never key the native catalog by a JS-only alias.
            yield stem if id.startswith("prelude-vandal") else id, weapon["id"], stem, grip, "viewmodels"
    for id, weapon in NATIVE_ONLY.items():
        yield id, weapon, id, "", "viewmodels"


def custom_candidates(root):
    for manifest in sorted(root.glob("*/manifest.json")):
        d = json.loads(manifest.read_bytes())
        id = d["id"]
        if id != manifest.parent.name or d["weapon"] not in ("melee", "vandal", "phantom", "guardian",
                                                               "operator", "sheriff", "ghost"):
            raise ValueError(f"Unexpected custom manifest: {manifest}")
        yield id, d["weapon"], id, CUSTOM_GRIPS.get(id, ""), "custom"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("viewmodels", type=Path)
    parser.add_argument("equipment", type=Path)
    parser.add_argument("--out", type=Path)
    parser.add_argument("--only", nargs="+", choices=PILOTS, default=list(PILOTS))
    parser.add_argument("--preview-collection", action="store_true", help="Optional class-matched cosmetic preview, independent of strict catalog")
    parser.add_argument("--audit-collection", action="store_true", help="Read-only qualification of the whole built-in collection")
    parser.add_argument("--custom-root", type=Path, help="Optional CustomSkins sources; qualify explicitly known families")
    args = parser.parse_args()
    if not args.audit_collection:
        if not args.out:
            parser.error("--out required unless auditing")
        args.out.mkdir(parents=True, exist_ok=True)
    entries, findings = [], {}
    candidates = list(collection_candidates() if args.audit_collection or args.preview_collection else
                      ((id, *PILOTS[id], "viewmodels") for id in args.only))
    if args.custom_root:
        candidates += [c for c in custom_candidates(args.custom_root)
                       if args.audit_collection or args.preview_collection or c[0] == "l2-oni-melee"]
        # The Level 1 override is a complete, independently qualified mesh
        # and material source. Its upgraded siblings have absent stock bones.
        candidates.append(("l2-neo-frontier-axe--lv1", "melee", "l2-neo-frontier-axe",
                           "Aggressive", "customOverride"))
        if args.preview_collection:
            for stem, weapon, _, grip, _ in custom_candidates(args.custom_root):
                for variant in sorted((args.custom_root / stem / "variants").glob("*/variant.json")):
                    if (variant.parent / "viewmodel" / "override.pack").is_file():
                        candidates.append((stem + "--" + variant.parent.name, weapon, stem, grip, "customOverride"))

    stock_by_weapon = {}
    preview_source_keys = set()
    if args.preview_collection:
        candidates = [c for c in candidates if c[0] not in PILOTS and c[0] not in ("l2-oni-melee","l2-neo-frontier-axe--lv1")]
        candidates = list({c[0]: c for c in candidates}.values())
    for id, weapon, stem, grip, kind in candidates:
        source_path = (args.viewmodels / (stem + ".pack") if kind == "viewmodels" else
                       args.custom_root / stem / "viewmodel" / (stem + ".pack"))
        if kind == "customOverride":
            variant = id.removeprefix(stem + "--")
            source_path = args.custom_root / stem / "variants" / variant / "viewmodel" / "override.pack"
        try:
            if weapon not in stock_by_weapon:
                stock_by_weapon[weapon] = json.loads(bytes(validate(
                    args.equipment / ("weapon-" + weapon + ".pack"))[0]["rig.json"]))
            stock = stock_by_weapon[weapon]
            doc, payload, images, source_key = read_viewmodel(source_path, stem)
            if args.preview_collection and kind == "customOverride":
                if source_key in preview_source_keys:
                    raise ValueError("Duplicate custom override sourceKey")
                preview_source_keys.add(source_key)
            asset, parts, report, palette = convert(doc, payload, images, stock, stem, weapon, preview=args.preview_collection)
            budget = preview_budget(asset, parts, images) if args.preview_collection else None
            grip_reason = None
            crouch_idle_when_moving = False
            if weapon == "melee" and args.preview_collection:
                selection = choose_melee_grip(doc, asset, stock, grip)
                grip, grip_reason, crouch_idle_when_moving = selection
            if weapon == "melee" and not grip and not args.preview_collection:
                raise ValueError("No verified third-person grip for this skin family")
        except (ValueError, KeyError, TypeError, OSError, struct.error) as exc:
            findings[id] = {"fallback": str(exc)}
            continue
        name = hashlib.sha256(asset).hexdigest() + ".mesh"
        if not args.audit_collection:
            path = args.out / name
            if path.exists():
                if path.read_bytes() != asset:
                    raise ValueError(f"Geometry hash collision: {path}")
            else:
                with path.open("xb") as f:
                    f.write(asset)
        entry = dict(id=id, weapon=weapon, asset=name,
                     source=dict(type=kind, stem=stem), sourceKey=source_key, joints=palette, parts=parts)
        if grip:
            entry["grip"] = grip
        if crouch_idle_when_moving:
            entry["crouchIdleWhenMoving"] = True
        entries.append(entry)
        findings[id] = {"qualified": report, "geometryBytes": len(asset),
                        **({"gpuBytesUpperBound": budget} if budget is not None else {}),
                        **({"gripReason": grip_reason} if grip_reason is not None else {})}
    if args.audit_collection and args.custom_root and not args.preview_collection:
        for stem, weapon, _, grip, _ in custom_candidates(args.custom_root):
            base = args.custom_root / stem / "viewmodel" / (stem + ".pack")
            for variant in sorted((args.custom_root / stem / "variants").glob("*/variant.json")):
                id = stem + "--" + variant.parent.name
                if id in findings:
                    continue
                # Runtime resolves whole source packs from the overlay, but does
                # not silently treat an independent override as the base source.
                full = variant.parent / "viewmodel" / (stem + ".pack")
                override = variant.parent / "viewmodel" / "override.pack"
                overlay_name = "override read failed"
                try:
                    d, b, imgs, _ = read_viewmodel(full if full.is_file() else base, stem)
                    overlay_name = "full source" if full.is_file() else "base source"
                    if override.is_file():
                        od, ob, oi, _ = read_viewmodel(override, stem, partial=True)
                        d, b, imgs = od, b if ob is None else ob, imgs | oi
                        overlay_name = "material/manifest override" if ob is None else "full geometry override"
                    stock = stock_by_weapon[weapon]
                    _, _, report, _ = convert(d, b, imgs, stock, stem, weapon)
                    if weapon == "melee" and not grip:
                        raise ValueError("No verified third-person grip for this skin family")
                    findings[id] = {"fallback": "Variant source not yet bound by runtime catalog",
                                    "source": overlay_name, "qualifiedGeometry": report}
                except (ValueError, KeyError, TypeError, OSError, struct.error) as exc:
                    findings[id] = {"fallback": str(exc),
                                    "source": overlay_name}
    print(json.dumps({"version": 1, "entries": entries, "audit": findings}, indent=2))


if __name__ == "__main__":
    main()
