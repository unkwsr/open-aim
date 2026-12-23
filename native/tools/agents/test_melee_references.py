"""Regression tests for the explicit local-space melee reference contract."""
import importlib
from pathlib import Path
import tempfile
import unittest

import numpy as np

importer = importlib.import_module("import-equipment")


class MeleeReferenceTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.assets = Path(self.temp.name)
        parent = self.assets / "Equippables/Melee/S0/3P/Anims"
        parent.mkdir(parents=True)
        self.source = parent / "TP_WalkN.psa"
        self.ref = parent / "TP_Ref.psa"
        self.ref.touch()
        self.source.touch()
        self.meta = {
            "AdditiveAnimType": "EAdditiveAnimationType::AAT_LocalSpaceBase",
            "RefPoseType": "EAdditiveBasePoseType::ABPT_AnimFrame",
            "RefPoseSeq": {"ObjectPath": "/Game/Equippables/Melee/S0/3P/Anims/TP_Ref.0"},
        }

    def resolve(self, **overrides):
        return importer.melee_reference(self.meta | overrides, self.assets, self.source)

    def test_explicit_actorx_base(self):
        self.assertEqual(self.resolve(), (self.ref, "ABPT_AnimFrame"))
        self.assertEqual(self.resolve(RefPoseType="ABPT_AnimScaled"), (self.ref, "ABPT_AnimScaled"))

    def test_unsupported_or_missing_reference(self):
        for overrides in (
            {"AdditiveAnimType": "AAT_RotationOffsetMeshSpace"},
            {"AdditiveAnimType": "AAT_None"},
            {"RefPoseType": "ABPT_RefPose"},
            {"RefFrameIndex": 1},
            {"RefPoseSeq": {}},
            {"RefPoseSeq": {"ObjectPath": "/Game/Equippables/Melee/S0/3P/Anims/TP_Missing.0"}},
            {"RefPoseSeq": {"ObjectPath": "/Game/Equippables/Melee/S0/3P/Anims/TP_WalkN.0"}},
            {"RefPoseSeq": {"ObjectPath": "/Game/Equippables/Melee/S0/3P/../1P/TP_Ref.0"}},
            {"RefPoseSeq": {"ObjectPath": "/Game/Equippables/Guns/S0/3P/Anims/TP_Ref.0"}},
        ):
            with self.subTest(overrides=overrides):
                self.assertIsNone(self.resolve(**overrides))

    def test_animscaled_requires_stationary_reference(self):
        desc = {"frames": 2, "names": ["Head", "R_WeaponPoint"]}
        frames = np.zeros((2, 2, 10), dtype="<f")
        frames[:, :, 6:] = 1
        path = self.assets / "base"
        frames[1, :, 3:7] *= -1
        frames.tofile(path.with_suffix(".bin"))
        self.assertTrue(importer.static_reference((desc, path)))
        frames[1, 0, 0] = 0.02
        frames.tofile(path.with_suffix(".bin"))
        self.assertFalse(importer.static_reference((desc, path)))


if __name__ == "__main__":
    unittest.main()
