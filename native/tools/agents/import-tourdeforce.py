"""Cook only Chamber's Tour de Force third-person visual from ActorX/FModel exports.

The game's metadata uses the exact same mesh in its 1P and 3P components, with a
3P material override. No first-person, weapon rule, or gameplay data is changed.
"""
import argparse
import importlib
from pathlib import Path
import tempfile

import numpy as np
from PIL import Image

from agent_pack import write, validate

ax = importlib.import_module("import-agent")
equipment = importlib.import_module("import-equipment")
ROOT = ax.NATIVE.parent
SOURCE = Path("Characters/Deadeye/S0/Ability_X")
BASE = "AB_Deadeye_S0_Rifle_3P_MI"
GLOW = "AB_Deadeye_S0_Rifle_Emissive_MI"
DECAL = "AB_Deadeye_S0_Rifle_Decal_MI"
BODY_PREFIX = "TP_Deadeye_S0_X_"
GUN_PREFIX = "ABTP_Deadeye_S0_X_Sniper_"
BODY = {
    "TP_idle": "Sniper_Idle_UB",
    "TP_ads": "Idle_ADS_UB",
    "TP_equip": "Sniper_Equip_UB",
    "TP_EquipFast": "Sniper_Fast_Equip_UB",
    "TP_fire": "Sniper_Fire_UB",
    "TP_zoom": "Sniper_Fire_ADS_UB",
    "TP_ADSIn": "Sniper_ADS_In_UB",
    "TP_ADSOut": "ADS_Out_UB",
}
GUN = {
    "GN_idle": "Idle",
    "GN_equip": "Equip",
    "GN_EquipFast": "Fast_Equip",
    "GN_fire": "Fire",
    "GN_zoom": "Fire_ADS",
}


class TourMaterials(equipment.Maps):
    """Reuse the stock atlas path for the body, static approximations for UE shader-only slots."""

    def load(self, name):
        if name == BASE:
            color, orm, normal = super().load(name)
        elif name == GLOW:
            refs, params, _, _ = self.source.texture_refs(name.lower())
            # The source material is unlit with no textures. Represent the
            # authored first orange tint, not the time-varying UE gradient.
            tint = params["Emissive Color 01"]["Hex"]
            rgb = tuple(bytes.fromhex(tint[:6]))
            size = (4, 4)
            color = Image.new("RGBA", size, (*rgb, 255))
            orm = Image.new("RGBA", size, (255, 255, 0, 255))
            normal = Image.new("RGBA", size, (128, 128, 255, 255))
            self.report[name] = dict(blend="Opaque", cutoff=0, alpha=(255, 255),
                                     textures=[], approximation="Static source emissive tint")
        elif name == DECAL:
            refs, params, blend, cutoff = self.source.texture_refs(name.lower())
            mask = Image.open(refs["decal texture"]).convert("L")
            alpha = mask.point(lambda x: 255 if x >= cutoff * 255 else 0)
            rgb = tuple(bytes.fromhex(params["Color 01"]["Hex"][:6]))
            color = Image.new("RGBA", mask.size, (*rgb, 255))
            color.putalpha(alpha)
            orm = Image.new("RGBA", mask.size, (255, round(params["Roughness"] * 255),
                                               round(params["Metal"] * 255), 0))
            normal = Image.open(refs["normal"]).convert("RGBA").resize(mask.size)
            self.report[name] = dict(blend=blend, cutoff=cutoff, alpha=alpha.getextrema(),
                                     textures=[refs[k].name for k in ("decal texture", "normal")])
        else:
            raise ValueError(f"Unverified Tour de Force material: {name}")
        # Like the shared equipment importer: one bounded atlas, no second
        # full-size copy for the 3P shader-only decal or emissive slots.
        if max(color.size) > 1024:
            size = tuple(max(1, round(d * 1024 / max(color.size))) for d in color.size)
            color, orm, normal = tuple(
                Image.merge("RGBA", [c.resize(size) for c in im.split()])
                for im in (color, orm, normal))
        return color, orm, normal


def source_mesh(args):
    p = args.metadata / SOURCE / "Gun_Giantslayer/Gun_Deadeye_X_Giantslayer_Prototype.json"
    components = {o["Name"]: o["Properties"] for o in ax.exports(p)
                  if o.get("Type") == "SkeletalMeshComponent"}
    fp = components["WeaponMesh1P"]
    tp = components["WeaponMesh3P"]
    name = ax.ref(tp["SkeletalMesh"])
    assert name == ax.ref(fp["SkeletalMesh"])
    assert name == (SOURCE / "1P/Models/AB_Deadeye_S0_X_Sniper_Skelmesh").as_posix()
    material = Path(ax.ref(tp["OverrideMaterials"][0])).name
    assert material == BASE
    return args.assets / (name + ".psk")


def build(args, folder):
    mesh_file = source_mesh(args)
    stage = ax.stage([mesh_file], folder)
    mesh = ax.load(stage[mesh_file.stem][1].with_suffix(".json"))
    gun = ax.skeleton(mesh)
    assert mesh["materials"] == ["AB_Deadeye_S0_Rifle_MI", GLOW, DECAL]
    assert len(gun["names"]) == len(set(gun["names"])) == 35
    mesh["materials"][0] = BASE
    paths = {k: args.assets / SOURCE / "3P/Anims" / (BODY_PREFIX + v + ".psa")
             for k, v in BODY.items()}
    paths.update({k: args.assets / SOURCE / "3P/Anims" / (GUN_PREFIX + v + ".psa")
                  for k, v in GUN.items()})
    motion = folder / "motion"
    motion.mkdir()
    raw = ax.read_sequences(list(paths.values()), args, motion)
    selected = {k: raw[p.stem] for k, p in paths.items()}
    stock = ax.shared_skeleton(ax.reference_tables(args.reference)[0])
    shift = len(stock["names"])
    # All actual common body tracks share the same parent names. Weapon
    # tracks have extra fin bones which are deliberately not in this mesh.
    for key, entry in selected.items():
        target = stock if key.startswith("TP_") else gun
        source = entry[0]
        for j, name in enumerate(target["names"]):
            if name not in source["names"] or target["parents"][j] < 0:
                continue
            i = source["names"].index(name)
            assert source["parents"][i] >= 0
            assert target["names"][target["parents"][j]] == source["names"][source["parents"][i]], (key, name)
    for action in ("idle", "equip", "EquipFast", "fire", "zoom"):
        assert selected["TP_" + action][0]["seconds"] == selected["GN_" + action][0]["seconds"]
    mesh["bones"] = []
    for rig, prefix, offset in ((stock, "", 0), (gun, "gun/", shift)):
        for j, name in enumerate(rig["names"]):
            parent = rig["parents"][j]
            mesh["bones"].append(dict(name=prefix + name,
                                     parent=parent + offset if parent >= 0 else -1,
                                     t=rig["t"][j * 3:j * 3 + 3],
                                     q=rig["q"][j * 4:j * 4 + 4]))
    mesh["joints"] = (np.array(mesh["joints"]) + shift).tolist()
    uv = np.array(mesh["uv"])
    uv[uv > 1.001] %= 1
    mesh["uv"] = uv.tolist()
    material_source = ax.Materials(args.assets, args.metadata, SOURCE.as_posix())
    material_source.files = {k.lower(): p for k, p in material_source.files.items()}
    materials = TourMaterials(material_source)
    report = {}
    blobs, images = ax.body_pack(mesh, materials, selected, report)
    rig = blobs["rig.json"]
    rig["equipment"] = dict(id="tourdeforce", start=shift, reload=0.0, fireMode="",
                            magazineWindow=[0, 0], muzzle=shift + gun["names"].index("Muzzle"))
    # ABTP fire clips use nontrivial local scale on the animated visual fins.
    # Retain exact float samples, sparse alongside their normal t/q track.
    models = bytearray(blobs["models.bin"])
    for key, entry in selected.items():
        if not key.startswith("GN_"):
            continue
        indices, values = ax.anim(entry, gun)
        tr = rig["tracks"][key]
        assert [shift + i for i in indices] == tr["moving"]
        scale = np.asarray(values[:, :, 7:10], "<f4")
        assert np.isfinite(scale).all() and (scale >= 0).all()
        if np.max(np.abs(scale - 1)) <= 1e-5:
            continue
        models.extend(bytes(-len(models) % 4))
        tr["scale"] = [len(models), scale.nbytes]
        models.extend(scale.tobytes())
    blobs["models.bin"] = bytes(models)
    report["source"] = str(mesh_file.relative_to(args.assets))
    report["trackSources"] = {k: v[0]["name"] for k, v in selected.items()}
    report["materials"] = materials.report
    print(report, flush=True)
    return blobs, images


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("assets", type=Path)
    parser.add_argument("metadata", type=Path)
    parser.add_argument("--reference", type=Path, default=ROOT, help="Checkout with the reference web agent assets")
    parser.add_argument("--out", type=Path, default=ax.NATIVE / "assets-local/content/equipment")
    args = parser.parse_args()
    dest = args.out / "weapon-tourdeforce.pack"
    if dest.exists():
        raise FileExistsError(f"Refusing to overwrite an existing pack: {dest}")
    with tempfile.TemporaryDirectory(prefix="tourdeforce-3p-") as folder:
        blobs, images = build(args, Path(folder))
        scratch = sum(p.stat().st_size for p in Path(folder).rglob("*") if p.is_file())
        raw_images = sum(im.width * im.height * 4 for im, _ in images.values())
        print(f"Scratch: {scratch / 2**20:.2f} MiB; image payload: {raw_images / 2**20:.2f} MiB")
        assert scratch <= 100 * 2**20 and raw_images <= 35 * 2**20
        write(dest, blobs, images)
        validate(dest)
        print(dest, dest.stat().st_size, "bytes", flush=True)


if __name__ == "__main__":
    main()
