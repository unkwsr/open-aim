"""buddy-mount-material-v1: rebuild the holder materials in data/overrides/aim-viewmodel/buddy-mounts.json
from VALORANT's own material instances.

Input: a JSON made by reading each holder MI with original/tools/valorant-export (export.ps1 show), shaped
{entry: {"textures": {Albedo, AEM, MRS, Normal}, "scalars": {...}, "vectors": {...}, "parent": ...}}.

Rule (1P_Weapon_Mat_Base_V5): albedo x Color (NoColor parent), metal = MRS.r, rough = MRS.g, AO = AEM.r,
glow = Emissive Color x Emissive Intensity x AEM.g. The engine's kuronamiMaps "packed" mode reads exactly
that. GLOW_SCALE turns UE intensity into engine units: the default S0 holder (intensity 3) was already right
at 1.5x its color, so 0.5. No glow when the MI sets no Emissive Color.

usage: python tools/buddy_mount_materials.py <mount-mis.json>
"""
import json
import os
import sys

GLOW_SCALE = 0.5
HERE = os.path.dirname(os.path.abspath(__file__))
CFG = os.path.join(HERE, "..", "data", "overrides", "aim-viewmodel", "buddy-mounts.json")
TEX = os.path.join(HERE, "..", "assets-local", "aim-viewmodel", "buddy-mounts", "tex")


def tex(name):
    if not name:
        return None
    have = {f.lower(): f for f in os.listdir(TEX)}
    hit = have.get((name + ".png").lower())
    if not hit:
        raise SystemExit(f"missing texture {name}.png in {TEX}")
    return "buddy-mounts/tex/" + hit


def material(mi):
    t, s, v = mi["textures"], mi.get("scalars", {}), mi.get("vectors", {})
    color = v.get("Color") if "NoColor" in (mi.get("parent") or "") else None
    glow = [0.0, 0.0, 0.0]
    if "Emissive Color" in v:
        k = s.get("Emissive Intensity", 1.0) * GLOW_SCALE
        glow = [round(c * k, 4) for c in v["Emissive Color"][:3]]
    return {
        "name": "buddy:mount",
        "colorMap": tex(t.get("Albedo")),
        "normalMap": tex(t.get("Normal")),
        "normalScaleY": -1,
        "materialMaps": {"aoMap": tex(t.get("AEM")), "roughnessMap": tex(t.get("MRS"))},
        "kuronamiMaps": "packed",
        "baseColorFactor": [color[0], color[1], color[2], 1] if color else [1, 1, 1, 1],
        "roughness": 1,
        "metalness": 1,
        "emissiveFactor": glow,
        "source": mi["mi"].split("/Content/", 1)[-1],
    }


def main():
    mis = json.load(open(sys.argv[1], encoding="utf-8"))
    cfg = json.load(open(CFG, encoding="utf-8"))
    entries = {"default": cfg["default"], **cfg["skins"]}
    for key, entry in entries.items():
        mi = mis.get(key)
        if not mi or not mi.get("mi"):
            print(f"kept {key}: no game material found")
            continue
        entry["materials"] = [material(mi)]
    with open(CFG, "w", encoding="utf-8", newline="\n") as out:
        json.dump(cfg, out, indent=2)
        out.write("\n")


if __name__ == "__main__":
    main()
