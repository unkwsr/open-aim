"""Regression fixtures for the optional, source-bound BC7 agent pack."""
import importlib.util
import pathlib
import struct
import unittest

spec = importlib.util.spec_from_file_location("cook_agent",
    pathlib.Path(__file__).with_name("cook-agent-bc7.py"))
cook = importlib.util.module_from_spec(spec)
spec.loader.exec_module(cook)


def fixture(key, fmt, color=1, dims=None, blob=b"rig", name=b"albedo"):
    block = lambda x: struct.pack("<Q", len(x)) + x
    body = bytes(40) + struct.pack("<Q", 1) + block(b"mesh") + block(blob)
    dims = dims if dims is not None else ([(4, 4)] if not fmt else [(4, 4), (2, 2), (1, 1)])
    body += struct.pack("<Q", 1) + block(name) + struct.pack("<BBQ", fmt, color, len(dims))
    for w, h in dims:
        n = 4*w*h if not fmt else 16*((w+3)//4)*((h+3)//4)
        body += struct.pack("<II", w, h) + block(bytes(n))
    checksum = cook.xxhash.xxh3_64(struct.pack("<Q", key)+body).intdigest()
    return cook.HEADER.pack(b"AIMVALPK", 1, key, len(body), checksum)+body


class AgentCacheTests(unittest.TestCase):
    def setUp(self):
        self.src = fixture(12, 0)
        self.key = cook.parse(self.src)[1]

    def test_complete_source_bound_cache(self):
        cook.validate(self.src, fixture(self.key, 1))

    def test_rejects_stale_source_or_corrupt_payload(self):
        with self.assertRaises(ValueError):
            cook.validate(self.src, fixture(self.key ^ 1, 1))
        broken = bytearray(fixture(self.key, 1))
        broken[-1] ^= 1
        with self.assertRaises(ValueError):
            cook.validate(self.src, bytes(broken))

    def test_rejects_changed_nontexture_data_or_interpretation(self):
        for edit in (dict(blob=b"other"), dict(color=0), dict(name=b"normal")):
            with self.subTest(edit=edit), self.assertRaises(ValueError):
                cook.validate(self.src, fixture(self.key, 1, **edit))

    def test_rejects_partial_or_wrong_mip_chain(self):
        for dims in ([(4, 4), (2, 2)], [(4, 4), (3, 3), (1, 1)]):
            with self.subTest(dims=dims), self.assertRaises(ValueError):
                cook.validate(self.src, fixture(self.key, 1, dims=dims))


if __name__ == "__main__":
    unittest.main()
