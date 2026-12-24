"""Cook camera-relative grip motion for stock first-person setups with no authored air graph."""
import argparse
import importlib
from pathlib import Path
import tempfile

import numpy as np
from agent_pack import write

ax = importlib.import_module("import-agent")
FILES = {
    "jump": ("AdditiveMovement/FP_Core_Jump", "FP_Core_NullBase"),
    "land": ("AdditiveMovement/FP_Core_JumpLand", "FP_Core_NullBase"),
    "rifleJump": ("Rifle/FP_Core_Rifle_Jump", "Rifle/FP_Core_Rifle_Idle_Pose"),
    "rifleLand": ("Rifle/FP_Core_Rifle_JumpLand", "Rifle/FP_Core_Rifle_Idle_Pose"),
}
CORE = Path("Characters/_Core/1P/Anims")


def mul(a, b):
    return np.r_[a[3]*b[:3] + b[3]*a[:3] + np.cross(a[:3], b[:3]), a[3]*b[3] - a[:3] @ b[:3]]


def inv(q):
    return q * [-1, -1, -1, 1]


def rotate(q, p):
    return p + 2*np.cross(q[:3], np.cross(q[:3], p) + q[3]*p)


def load_anchors(staged):
    info, prefix = staged
    names, parents = info["names"], info["parents"]
    if len(set(names)) != len(names) or not all(-1 <= p < i for i, p in enumerate(parents)):
        raise ValueError("Invalid source hierarchy")
    source = np.fromfile(prefix.with_suffix(".bin"), dtype="<f4").reshape(info["frames"], len(names), 10)
    joints = [names.index(x) for x in ("Camera", "MasterWeapon")]
    if parents[joints[0]] != parents[joints[1]]:
        raise ValueError("Camera and grip must share their parent space")
    needed = set(joints)
    for i in joints:
        while parents[i] >= 0:
            i = parents[i]
            needed.add(i)
    order = sorted(needed)
    for frame in source:
        global_t, global_q = {}, {}
        for i in order:
            k, p = frame[i], parents[i]
            # Compare anchor origins in unscaled skeleton centimetres. The generic
            # export has a constant uniform 2x root/leaf scale; neither resizes a hand.
            if k[7] <= 0 or not np.allclose(source[:, i, 7:10], k[7], atol=1e-4):
                raise ValueError("Animated/nonuniform anchor scale is not supported")
            t, q = k[:3].astype(float), k[3:7].astype(float)
            global_t[i] = t if p < 0 else global_t[p] + rotate(global_q[p], t)
            global_q[i] = q if p < 0 else mul(global_q[p], q)
            global_q[i] /= np.linalg.norm(global_q[i])
        cam, gun = joints
        yield global_t[cam], global_q[cam], global_t[gun], global_q[gun]


def cook(assets, metadata, output):
    paths = sorted({assets / CORE / (x + ".psa") for pair in FILES.values() for x in pair})
    curves = {}
    with tempfile.TemporaryDirectory() as scratch:
        data = ax.stage(paths, Path(scratch))
        for key, (src, ref) in FILES.items():
            name, refname = Path(src).name, Path(ref).name
            records = [x for x in ax.exports(metadata / CORE / (src + ".json")) if x.get("Type") == "AnimSequence" and x.get("Name") == name]
            if len(records) != 1:
                raise ValueError("Missing or ambiguous source AnimSequence " + name)
            props = records[0]["Properties"]
            if (not props["AdditiveAnimType"].endswith("::AAT_RotationOffsetMeshSpace")
                    or not props["RefPoseType"].endswith("::ABPT_AnimFrame")
                    or props.get("RefFrameIndex", 0) != 0
                    or ax.ref(props["RefPoseSeq"]) != (CORE / ref).as_posix()):
                raise ValueError("Unsupported additive reference for " + name)
            cr, cq, gr, gq = next(load_anchors(data[refname]))
            prev = np.array([0., 0., 0., 1.])
            keys = []
            for ct, q, gt, r in load_anchors(data[name]):
                undo_camera = mul(cq, inv(q))
                offset = cr + rotate(undo_camera, gt-ct) - gr
                delta = mul(mul(undo_camera, r), inv(gq))
                delta /= np.linalg.norm(delta)
                if delta @ prev < 0:
                    delta = -delta
                prev = delta
                if not np.all(np.isfinite(np.r_[offset, delta])):
                    raise ValueError("Invalid source sample")
                keys.append(np.round(np.r_[offset, delta], 6).tolist())
            # ActorX records number of samples / duration; inclusive frame intervals are N-1.
            length = props["SequenceLength"]
            rate = (len(keys)-1)/length
            if abs(len(keys)/data[name][0]["rate"]-length) > 0.0001:
                raise ValueError("Sequence length mismatch")
            curves[key] = {"hz": rate, "keys": keys}
            a = np.array(keys)
            print(f"{key}: {len(a)} frames, {rate:g} Hz; peak {max(np.linalg.norm(a[:, :3],axis=1)):.2f} cm, "
                  f"{np.degrees(2*np.arccos(np.clip(abs(a[:, 6]),0,1))).max():.2f} degrees")
    write(output, {"core-air.json": {"version": 1, "curves": curves}}, {})


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    for arg in ("assets", "metadata", "output"):
        p.add_argument(arg, type=Path)
    args = p.parse_args()
    cook(args.assets, args.metadata, args.output)
