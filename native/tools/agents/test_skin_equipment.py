"""Focused CPU regression tests for cosmetic mesh qualification.

Synthetic fixtures need no game assets. To include real local packs, set
AIMVAL_TEST_SKIN_VIEWMODELS to a prepared build's viewmodels folder.
Optional AIMVAL_TEST_SKIN_CONTENT and AIMVAL_TEST_SKIN_CUSTOM_ROOT choose
external read-only equipment/asset and CustomSkins roots.
"""
import copy
import hashlib
import json
import os
from pathlib import Path
import importlib
import struct
import tempfile
import unittest

import numpy as np

m = importlib.import_module("import-skin-equipment")


def fixture():
    # Closed, outward facing tetrahedron with duplicated normal/UV seam vertices.
    points = np.array([[0, 0, 0], [1, 0, 0], [0, 1, 0], [0, 0, 1]], dtype="<f4")
    faces = np.array([[0, 2, 1], [0, 1, 3], [0, 3, 2], [1, 2, 3]])
    positions = points[faces].reshape(-1, 3)
    normal = np.cross(points[faces[:, 1]] - points[faces[:, 0]], points[faces[:, 2]] - points[faces[:, 0]])
    normal /= np.linalg.norm(normal, axis=1, keepdims=True)
    normal = np.repeat(normal, 3, axis=0)
    count = len(positions)
    uv = np.zeros((count, 2), dtype="<f4")
    joint = np.zeros((count, 4), dtype="u1")
    joint[:, 0] = 1
    weights = np.zeros_like(joint)
    weights[:, 0] = 255
    indices = np.arange(count, dtype="<u2")
    payload = b"".join(v.tobytes() for v in (positions, normal, uv, joint, weights, indices))
    source = dict(names=["Skeleton", "Root"], parents=[-1, 0], t=[0., 0., 0.] * 2, q=[0., 0., 0., 1.] * 2)
    doc = dict(attach=dict(bone="R_WeaponPoint", q=[.5, .5, .5, -.5]),
               gun=dict(verts=count, tris=len(faces), skeleton=source),
               offsets={"gun.mesh": [0, len(payload)]},
               skinMaterials=[{"unlitColor": [.4, .5, .6]}])
    stock = dict(names=["Body", "gun/Skeleton", "gun/Root"],
                 bind=dict(parents=[-1, -1, 1], localT=[0., 0., 0.] * 3, localQ=[0., 0., 0., 1.] * 3),
                 equipment=dict(id="melee", start=1))
    return doc, payload, stock, positions, normal


class CosmeticMeshTest(unittest.TestCase):
    def test_blended_overlay_preserves_source_opacity(self):
        tint = [0.25, 0.75, 0.18, 0.45]
        mat = {"alphaMode": "BLEND", "baseColorFactor": tint,
               "materialMaps": {"map": "tendrils.png"}}
        images = {"aim-viewmodel/tendrils.png": (0, True, (32, 32))}
        layer = m.preview_material({}, mat, "fixture", images, {})
        self.assertTrue(layer["blend"])
        self.assertEqual(layer["color"], tint)
        opaque = m.preview_material({}, dict(mat, alphaMode="OPAQUE"), "fixture", images, {})
        self.assertNotIn("blend", opaque)
        self.assertEqual(opaque["color"][3], 1)

    def test_collection_read_does_not_execute_browser_module(self):
        with tempfile.TemporaryDirectory() as directory:
            app = Path(directory) / "collection.js"
            app.write_text("""(() => {
  if (window.__aimCollection) return;
  const WEAPONS = [
    {id: "melee", skins: [
      ...["a", "b"].flatMap(id => {
        return [{id}];
      }),
    ]},
  ];
  throw new Error("browser setup must not execute");
})();""")
            self.assertEqual(m.read_collection(app), [{"id":"melee","skins":[{"id":"a"},{"id":"b"}]}])

    def test_exact_reflection_and_palette(self):
        doc, payload, stock, p, n = fixture()
        asset, parts, audit, joints = m.convert(doc, payload, {}, stock, "fixture", "melee")
        self.assertEqual(struct.unpack_from("<8sII", asset), (b"AIM3PSK1", 12, 12))
        vertex = np.frombuffer(asset, m.VERTEX, 12, 16)
        np.testing.assert_array_equal(vertex["p"], p * [1, -1, 1])
        np.testing.assert_array_equal(vertex["n"], n * [1, -1, 1])
        np.testing.assert_array_equal(vertex["j"][:, 0], 2)
        np.testing.assert_array_equal(vertex["w"][:, 0], 255)
        indices = np.frombuffer(asset, "<u2", 12, 16 + 12 * 40).reshape(-1, 3)
        np.testing.assert_array_equal(indices, np.arange(12).reshape(-1, 3)[:, [0, 2, 1]])
        self.assertEqual(joints, {"2": "gun/Root"})
        self.assertEqual(parts, [dict(first=0, count=12, socket="right", map={}, color=[.4, .5, .6, 1.])])
        self.assertEqual(audit[0]["boundary"], 0)

    def test_unqualified_sources_fall_back(self):
        doc, payload, stock, p, _ = fixture()
        cases = []
        bad = copy.deepcopy(doc); bad["dualMelee"] = {"leftRoot": "L:Root"}; cases.append((bad, payload, stock))
        bad = copy.deepcopy(doc); bad["gun"]["skeleton"]["names"][1] = "Unknown"; cases.append((bad, payload, stock))
        bad_stock = copy.deepcopy(stock); bad_stock["bind"]["localT"][6] = 1.; cases.append((doc, payload, bad_stock))
        bad = copy.deepcopy(doc); bad["skinMaterials"][0]["alphaMode"] = "BLEND"; cases.append((bad, payload, stock))
        bad = bytearray(payload); bad[len(p) * 36:len(p) * 36 + 2] = bytes([128,127]); cases.append((doc, bad, stock))
        for d, data, s in cases:
            with self.subTest(d=d, s=s):
                with self.assertRaises(ValueError):
                    m.convert(d, data, {}, s, "fixture", "melee")

    def test_preview_freezes_only_known_decorative_children_and_preserves_weights(self):
        doc, payload, stock, p, _ = fixture()
        doc["attach"]["bone"] = "MasterWeapon"
        stock["equipment"]["id"] = "vandal"
        src = doc["gun"]["skeleton"]
        src["names"].append("Attachment_01")
        src["parents"].append(1)
        src["t"].extend([1., 2., 3.])
        src["q"].extend([0., 0., 0., 1.])
        payload = bytearray(payload)
        payload[len(p)*32:len(p)*32+2] = bytes([1, 2])
        payload[len(p)*36:len(p)*36+2] = bytes([128,127])
        with self.assertRaises(ValueError):
            m.convert(doc, payload, {}, stock, "fixture", "vandal")
        data, _, audit, palette = m.convert(doc, payload, {}, stock, "fixture", "vandal", preview=True)
        v = np.frombuffer(data, m.VERTEX, len(p), 16)
        np.testing.assert_array_equal(v["j"][0], [2,2,0,0])
        np.testing.assert_array_equal(v["w"][0], [128,127,0,0])
        self.assertEqual(palette, {"2": "gun/Root"})
        self.assertEqual(audit[0]["frozen"], {"gun/Attachment_01": "gun/Root"})
        src["names"][-1] = "UnknownMovingPart"
        with self.assertRaises(ValueError):
            m.convert(doc, payload, {}, stock, "fixture", "vandal", preview=True)

    def test_melee_family_selection_requires_available_authored_clips(self):
        doc, payload, stock, _, _ = fixture()
        clips = {}
        for family in m.MELEE_GRIPS:
            for name in ("Idle", "equip", "EquipFast", "Attack01"):
                clips["TP_" + family + "_" + name] = {}
        stock["clips"] = clips
        data, _, _, _ = m.convert(doc, payload, {}, stock, "fixture", "melee")
        for family in m.MELEE_GRIPS:
            doc["anims"] = {"armsIdle":{"source":"FP_Core_Melee_S0_" + family + "_IdlePose"}}
            selection = m.choose_melee_grip(doc,data,stock)
            self.assertEqual(selection.grip,family)
            self.assertFalse(selection.crouch_idle_when_moving)
        # A made-up display name or missing authored TP clips is not evidence.
        doc["anims"] = {"armsIdle":{"source":"FP_Core_Melee_S0_Unknown_IdlePose"}}
        doc["skin"] = {"name":"Huge Katana Hammer"}
        self.assertEqual(m.choose_melee_grip(doc,data,stock)[0],"")
        del clips["TP_Aggressive_Attack01"]
        doc["anims"]["armsIdle"]["source"] = "FP_Core_Melee_S0_Aggressive_IdlePose"
        self.assertEqual(m.choose_melee_grip(doc,data,stock)[0],"")
        # A future artist can choose an available family in the existing
        # skin manifest without modifying a renderer or per-ID table.
        doc["skin"]["thirdPersonGrip"] = "Aggressive_Staff"
        selection = m.choose_melee_grip(doc,data,stock)
        self.assertEqual(selection.grip,"Aggressive_Staff")
        self.assertFalse(selection.crouch_idle_when_moving)
        doc["skin"]["thirdPersonGrip"] = "Aggressive"
        with self.assertRaises(ValueError):
            m.choose_melee_grip(doc,data,stock)
        doc["skin"]["thirdPersonGrip"] = "Unknown"
        with self.assertRaises(ValueError):
            m.choose_melee_grip(doc,data,stock)
        # Null optional documents are absent, while non-object metadata
        # fails this candidate with ValueError instead of aborting the cook.
        doc["skin"] = None
        doc["anims"] = None
        doc["naruKami"] = None
        self.assertEqual(m.choose_melee_grip(doc,data,stock)[0],"")
        for field in ("skin","anims","naruKami"):
            bad = copy.deepcopy(doc)
            bad[field] = []
            with self.assertRaises(ValueError):
                m.choose_melee_grip(bad,data,stock)
        bad = copy.deepcopy(doc)
        bad["naruKami"] = {"start":"katana","bones":[]}
        with self.assertRaises(ValueError):
            m.choose_melee_grip(bad,data,stock)
        bad = copy.deepcopy(doc)
        bad["anims"] = {"armsIdle":{"source":123}}
        with self.assertRaises(ValueError):
            m.choose_melee_grip(bad,data,stock)
        # EquipFast by itself does not qualify a normal equip family.
        del clips["TP_Fury_equip"]
        doc["anims"] = {"armsIdle":{"source":"FP_Core_Melee_S0_Fury_IdlePose"}}
        self.assertEqual(m.choose_melee_grip(doc,data,stock)[0],"")


    def test_material_requires_correct_color_space(self):
        spec = {"baseColorTexture": True, "baseColorFactor": [1, 1, 1, 1]}
        with self.assertRaises(ValueError):
            m.material({}, spec, "fixture", {"aim-viewmodel/fixture-color.png": (0, False, (4, 4))})
        refs = m.material({}, spec, "fixture", {"aim-viewmodel/fixture-color.png": (0, True, (4, 4))})
        self.assertEqual(refs, {"map": {"albedo": "aim-viewmodel/fixture-color.png"}})



@unittest.skipUnless(os.environ.get("AIMVAL_TEST_SKIN_VIEWMODELS"),
                     "Set AIMVAL_TEST_SKIN_VIEWMODELS to a prepared build viewmodels directory")
class RealCatalogTest(unittest.TestCase):
    def test_primordium_never_draws_the_first_person_spare_in_third_person(self):
        from agent_pack import validate
        root = Path(os.environ.get("AIMVAL_TEST_SKIN_CONTENT", str(Path(__file__).resolve().parents[2] / "assets-local/content"))) / "equipment"
        source_root = Path(os.environ["AIMVAL_TEST_SKIN_VIEWMODELS"])
        stock_blobs = validate(root / "weapon-vandal.pack")[0]
        stock = json.loads(bytes(stock_blobs["rig.json"]))
        stock_mesh = json.loads(bytes(stock_blobs["mesh.json"]))
        stock_vertices = stock_mesh["verts"]
        stock_joints = np.frombuffer(stock_blobs["mesh.bin"], "u1", stock_vertices * 4,
                                     stock_mesh["layout"][3]).reshape(-1, 4)
        stock_weights = np.frombuffer(stock_blobs["mesh.bin"], "u1", stock_vertices * 4,
                                      stock_mesh["layout"][4]).reshape(-1, 4)
        extra = stock["names"].index("gun/Magazine_Extra")
        self.assertFalse(np.any((stock_joints == extra) & (stock_weights != 0)))
        for stem in ("primordium-vandal", "primordium-vandal-cobalt"):
            with self.subTest(stem=stem):
                doc, payload, images, _ = m.read_viewmodel(source_root / (stem + ".pack"), stem)
                data, parts, _, joints = m.convert(doc, payload, images, stock, stem, "vandal")
                expected_verts = doc["gun"]["verts"] + doc["magazine"]["verts"]
                expected_indices = (doc["gun"]["tris"] + doc["magazine"]["tris"]) * 3
                self.assertEqual(struct.unpack_from("<8sII", data), (m.MAGIC, expected_verts, expected_indices))
                self.assertNotIn(str(extra), joints)
                self.assertIn("gun/Magazine_Main", joints.values())
                self.assertEqual(sum(p["count"] for p in parts), expected_indices)

    def test_actual_single_sword_preview_selects_forward_family(self):
        root = Path(os.environ.get("AIMVAL_TEST_SKIN_CONTENT", str(Path(__file__).resolve().parents[2] / "assets-local/content"))) / "equipment"
        source_root = Path(os.environ["AIMVAL_TEST_SKIN_VIEWMODELS"])
        blobs = m.validate(root / "weapon-melee.pack")[0]
        stock = json.loads(bytes(blobs["rig.json"]))
        # Reconstruct the actual quantized 3P idle transforms (rig pack
        # coordinates, not a game screenshot). The held +Z blade direction
        # is below the hand in S0 and forward/up in Aggressive.
        rig = dict(names=stock["names"],parents=stock["bind"]["parents"],
                   t=stock["bind"]["localT"],q=stock["bind"]["localQ"])
        def socket(clip):
            tr = stock["tracks"][stock["clips"][clip]["track"]]
            ids = tr["moving"]; n = len(ids)
            t = np.array(rig["t"]).reshape(-1,3)
            q = np.array(rig["q"]).reshape(-1,4)
            t[ids] = np.frombuffer(blobs["models.bin"],"<i2",n*3,tr["t"][0]).reshape(-1,3) / tr["tScale"]
            q[ids] = np.frombuffer(blobs["models.bin"],"<i2",n*4,tr["q"][0]).reshape(-1,4) / 32767.
            world = m.ax.world(dict(rig,t=t.flatten(),q=q.flatten()))
            mount = m.ax.world(dict(parents=[-1], t=[0,0,0], q=[.5,-.5,.5,.5]))[0]
            return world[rig["names"].index("R_WeaponPoint")] @ mount
        for family in m.MELEE_GRIPS:
            prefix = "TP_" + family + "_"
            self.assertTrue(any(prefix + name in stock["clips"] for name in ("idle","Idle")))
            for suffix in ("CrouchIdle","equip","EquipFast","Attack01","Attack02"):
                self.assertIn(prefix + suffix, stock["clips"])
        old, new = socket("TP_idle"), socket("TP_Aggressive_idle")
        for stem in ("prime-axe","prime-axe-crowbar","soulstrife"):
            doc,payload,images,_ = m.read_viewmodel(source_root/(stem+".pack"),stem)
            asset,_,_,_ = m.convert(doc,payload,images,stock,stem,"melee")
            selection = m.choose_melee_grip(doc,asset,stock,"Aggressive")
            self.assertEqual(selection.grip,"Aggressive")
            self.assertFalse(selection.crouch_idle_when_moving)
        self.assertLess(float(old[2,2]),-.8)
        self.assertGreater(float(new[2,2]),.2)
        for stem in ("naru-kami","naru-kami-purple","naru-kami-white","naru-kami-black",
                     "kogitsune","kogitsune-red","kogitsune-pink","kogitsune-blue","kogitsune-red-lv1",
                     "kuronami","blackmarket-butterfly","reaver-karambit","holoflare"):
            with self.subTest(stem=stem):
                doc,payload,images,_ = m.read_viewmodel(source_root/(stem+".pack"),stem)
                asset,_,_,_ = m.convert(doc,payload,images,stock,stem,"melee",preview=True)
                grip,_,hold = m.choose_melee_grip(doc,asset,stock)
                is_sword = stem.startswith(("naru-kami","kogitsune"))
                self.assertEqual(grip,"Aggressive" if is_sword else "")
                self.assertEqual(hold,is_sword)
                if is_sword:
                    _,nv,_ = struct.unpack_from("<8sII",asset)
                    p = np.frombuffer(asset,m.VERTEX,nv,16)["p"]
                    tip = p[p[:,2] > np.percentile(p[:,2],95)].mean(axis=0)
                    self.assertLess(float((old[:3,:3] @ tip)[2]), -10)
                    self.assertGreater(float((new[:3,:3] @ tip)[2]), 5)

    def test_optional_preview_catalog(self):
        from agent_pack import validate
        root = Path(os.environ.get("AIMVAL_TEST_SKIN_CONTENT", str(Path(__file__).resolve().parents[2] / "assets-local/content"))) / "equipment"
        source_root = Path(os.environ["AIMVAL_TEST_SKIN_VIEWMODELS"])
        custom_root = Path(os.environ.get("AIMVAL_TEST_SKIN_CUSTOM_ROOT", str(Path(__file__).resolve().parents[3] / "CustomSkins")))
        path = root / "skins-preview.json"
        if not path.exists():
            self.skipTest("Optional preview not cooked")
        preview = json.loads(path.read_text(encoding="utf-8"))
        self.assertEqual(preview["version"], 1)
        strict = json.loads((root / "skins.json").read_text(encoding="utf-8"))
        strict_ids = {e["id"] for e in strict["entries"]}
        ids = set()
        for e in preview["entries"]:
            with self.subTest(id=e["id"]):
                self.assertNotIn(e["id"], strict_ids | ids)
                ids.add(e["id"])
                stem = e["source"]["stem"]
                path = (source_root / (stem + ".pack") if e["source"]["type"] == "viewmodels"
                        else custom_root / stem / "viewmodel" / (stem + ".pack"))
                if e["source"]["type"] == "customOverride":
                    variant = e["id"].removeprefix(stem + "--")
                    path = custom_root / stem / "variants" / variant / "viewmodel" / "override.pack"
                doc, payload, images, key = m.read_viewmodel(path, stem)
                stock = json.loads(bytes(validate(root / ("weapon-" + e["weapon"] + ".pack"))[0]["rig.json"]))
                asset, parts, _, joints = m.convert(doc, payload, images, stock, stem, e["weapon"], preview=True)
                self.assertEqual(key, e["sourceKey"])
                self.assertEqual(parts, e["parts"])
                self.assertEqual(joints, e["joints"])
                self.assertNotIn("gun/Magazine_Extra", joints.values())
                if e["weapon"] == "melee":
                    self.assertEqual(list(joints.values()), ["gun/Root"])
                    self.assertEqual(set(p["socket"] for p in parts), {"right"})
                self.assertEqual(asset, (root / "skin-meshes-preview" / e["asset"]).read_bytes())
                _, nv, ni = struct.unpack_from("<8sII", asset)
                v = np.frombuffer(asset, m.VERTEX, nv, 16)
                i = np.frombuffer(asset, "<u2", ni, 16 + 40 * nv)
                self.assertTrue(np.all(v["w"].sum(1) == 255))
                self.assertLess(i.max(), nv)
                self.assertEqual(set(map(str, v["j"][v["w"] > 0])), set(joints))
                if e["id"] == "oni-phantom":
                    sheets = [p for p in parts if p.get("blend")]
                    self.assertEqual(len(sheets), 5)
                    self.assertEqual(sum(p["count"] for p in sheets), 4608)
                    for section in sheets:
                        self.assertEqual(section["color"][3], .45)
                        self.assertTrue(section["map"]["albedo"].endswith("oni-phantom-tendrils.png"))
                    self.assertNotIn("blend", parts[0])
                if e["id"] == "kuronami":
                    self.assertEqual(nv,1729)
                    self.assertGreaterEqual(ni,7026)
                    self.assertLessEqual(ni,7038)
                    self.assertLess(float(np.max(np.ptp(v["p"],axis=0))), 44)
                if e["id"].startswith("kogitsune"):
                    self.assertEqual(nv,3402)
                    self.assertGreater(ni, 3200*3)
                    self.assertLessEqual(ni,3564*3)
                if e["id"].startswith("naru-kami"):
                    self.assertEqual(nv,2343)
                    self.assertGreater(ni, 2400*3)
                    self.assertLessEqual(ni,2702*3)
                ranges = np.zeros(ni, np.uint8)
                for part in e["parts"]:
                    ranges[part["first"]:part["first"] + part["count"]] += 1
                self.assertTrue(np.all(ranges == 1))

    def test_local_catalog_reproduces_source_geometry(self):
        from agent_pack import validate
        root = Path(os.environ.get("AIMVAL_TEST_SKIN_CONTENT", str(Path(__file__).resolve().parents[2] / "assets-local/content"))) / "equipment"
        source_root = Path(os.environ["AIMVAL_TEST_SKIN_VIEWMODELS"])
        custom_root = Path(os.environ.get("AIMVAL_TEST_SKIN_CUSTOM_ROOT", str(Path(__file__).resolve().parents[3] / "CustomSkins")))
        catalog = json.loads((root / "skins.json").read_text(encoding="utf-8"))
        self.assertEqual(catalog["version"], 1)
        self.assertTrue(catalog["entries"])
        for entry in catalog["entries"]:
            with self.subTest(id=entry["id"]):
                stem = entry["source"]["stem"]
                path = (source_root / (stem + ".pack") if entry["source"]["type"] == "viewmodels"
                        else custom_root / stem / "viewmodel" / (stem + ".pack"))
                if entry["source"]["type"] == "customOverride":
                    variant = entry["id"].removeprefix(stem + "--")
                    path = custom_root / stem / "variants" / variant / "viewmodel" / "override.pack"
                doc, payload, images, key = m.read_viewmodel(path, stem)
                stock = json.loads(bytes(validate(root / ("weapon-" + entry["weapon"] + ".pack"))[0]["rig.json"]))
                packed, parts, _, joints = m.convert(doc, payload, images, stock, stem, entry["weapon"])
                self.assertEqual(entry["sourceKey"], key)
                self.assertEqual(parts, entry["parts"])
                self.assertEqual(joints, entry["joints"])
                self.assertEqual(entry["asset"], hashlib.sha256(packed).hexdigest() + ".mesh")
                self.assertEqual(packed, (root / "skin-meshes" / entry["asset"]).read_bytes())
                magic, nv, ni = struct.unpack_from("<8sII", packed)
                self.assertEqual(magic, m.MAGIC)
                self.assertEqual(len(packed), 16 + 40 * nv + 2 * ni)
                v = np.frombuffer(packed, m.VERTEX, nv, 16)
                i = np.frombuffer(packed, "<u2", ni, 16 + 40 * nv)
                self.assertTrue(np.all(v["w"].sum(1) == 255))
                self.assertLess(i.max(), nv)
                self.assertEqual(set(int(j) for j in v["j"][v["w"] > 0]), set(map(int, joints)))
                covered = np.zeros(ni, np.uint8)
                for part in parts:
                    covered[part["first"]:part["first"] + part["count"]] += 1
                self.assertTrue(np.all(covered == 1))


if __name__ == "__main__":
    unittest.main()
