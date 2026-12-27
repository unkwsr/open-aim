import json
from pathlib import Path
import struct
import tempfile
import unittest

import material_cache as cache


class CacheTest(unittest.TestCase):
    def make_pack(self, path, images, key=7, manifest=None, effects=None):
        metadata = [('.json', manifest), ('.vfx.json', effects)]
        data = bytearray(bytes(40) + struct.pack('<Q', sum(doc is not None for _, doc in metadata)))
        for suffix, doc in metadata:
            if doc is None:
                continue
            for field in (f'aim-viewmodel/{path.stem}{suffix}'.encode(), json.dumps(doc).encode()):
                data += struct.pack('<Q', len(field)) + field
        data += struct.pack('<Q', len(images))
        for name, srgb, pixels in images:
            name = name.encode()
            data += struct.pack('<Q', len(name)) + name
            data += struct.pack('<BBQIIQ', 0, srgb, 1, 4, 4, len(pixels)) + pixels
        checksum = cache.xxh3_bytes(struct.pack('<Q', key) + data)
        path.write_bytes(cache.PACK_HEADER.pack(b'AIMVALPK', 1, key, len(data), checksum) + data)
        return path.read_bytes()

    def test_exact_texture_blocks_shared_and_original_unchanged(self):
        with tempfile.TemporaryDirectory() as work:
            base = Path(work)
            source=base/'source';source.mkdir();a, b = source/'a.pack', source/'b.pack'
            pixels = bytes(range(64))
            original_a = self.make_pack(a, [('one-color.png', 1, pixels)])
            original_b = self.make_pack(b, [('different-color.png', 1, pixels), ('normal', 0, pixels)], key=8)
            root = base/'cache'
            x = cache.cook_pack(a, root, 'viewmodel', 'dedup')
            y = cache.cook_pack(b, root, 'viewmodel', 'dedup')
            self.assertEqual(x['images'][0]['block'], y['images'][0]['block'])
            self.assertNotEqual(y['images'][0]['block'], y['images'][1]['block'])
            self.assertEqual(len(list((root/'blocks').glob('*.avtex'))), 2)
            self.assertEqual(cache.verify(a, root, 'viewmodel'), x)
            self.assertEqual(cache.verify(b, root, 'viewmodel'), y)
            self.assertEqual(a.read_bytes(), original_a)
            self.assertEqual(b.read_bytes(), original_b)

    def test_corrupted_shared_block_is_rejected(self):
        with tempfile.TemporaryDirectory() as work:
            base = Path(work); source=base/'source';source.mkdir();p = source/'a.pack'; root = base/'cache'
            self.make_pack(p, [('color', 1, bytes(64))])
            manifest = cache.cook_pack(p, root, 'equipment', 'dedup')
            block = root/'blocks'/(manifest['images'][0]['block']+'.avtex')
            block.write_bytes(block.read_bytes()[:-1] + b'X')
            with self.assertRaises(ValueError):
                cache.verify(p, root, 'equipment')
            block.unlink()
            with self.assertRaises((ValueError, FileNotFoundError)):
                cache.verify(p, root, 'equipment')

    def test_source_pack_checksum_checked_and_modes_separated(self):
        with tempfile.TemporaryDirectory() as work:
            base = Path(work); source=base/'source';source.mkdir();p = source/'a.pack'; root = base/'cache'
            original = self.make_pack(p, [('color', 1, bytes(64))])
            cache.cook_pack(p, root, 'viewmodel', 'dedup')
            p.write_bytes(original[:-1] + b'x')
            with self.assertRaises(ValueError):
                cache.cook_pack(p, root, 'viewmodel', 'dedup')
            p.write_bytes(original)
            with self.assertRaises(ValueError):
                cache.cook_pack(p, root, 'viewmodel', 'bc7')

    def test_known_roles_and_physical_flip(self):
        self.assertEqual(cache.role('aim-viewmodel/test-color.png', True), 'color')
        self.assertEqual(cache.role('normal', False), 'normal')
        self.assertEqual(cache.role('test-orm.png', False), 'orm')
        self.assertEqual(cache.role('aim-viewmodel/jett-wushu-arms.png', True), 'color')
        self.assertEqual(cache.role('aim-viewmodel/gaia-vandal-white-color.png', True), 'raw')
        self.assertEqual(cache.role('aim-viewmodel/damascus-karambit-normal.png', False), 'raw')
        self.assertEqual(cache.role('other-sprite.png', True), 'raw')
        self.assertEqual(cache.role('test-normal.png', True), 'raw')

    def test_legacy_fx_consumers_keep_incompatible_source_channels_raw(self):
        self.assertEqual(cache.legacy_color_policy({'skin': {'id': 'prelude-vandal'}}), 'srgb-only')
        self.assertEqual(cache.legacy_color_policy({'rogueLaser': {}}), 'srgb-only')
        self.assertEqual(cache.legacy_color_policy({'naruKami': {}}), 'srgb-only')
        self.assertEqual(cache.legacy_color_policy({'primeKunai': {}}), 'raw')
        self.assertEqual(cache.legacy_color_policy({'skin': {'id': 'other'}}), 'all')

    def test_shader_inputs_bypass_compression_even_with_shared_color_bytes(self):
        with tempfile.TemporaryDirectory() as work:
            base = Path(work)
            source = base/'source'
            source.mkdir()
            path = source/'a.pack'
            calls = []
            def encode(root, raw, semantic, name):
                calls.append(name)
                return None
            names = ['aim-viewmodel/body-color.png', 'aim-viewmodel/palette-color.png']
            shader = {'textures': [{'picture': 'palette-color.png', 'nearest': True}]}
            self.make_pack(path, [(name, 1, bytes(64)) for name in names],
                           manifest={'skinMaterials': [{'gameShader': shader}]})
            cache.cook_pack(path, base/'cache', 'viewmodel', 'bc7', encode)
            self.assertEqual(calls, names[:1])
            self.assertIsNone(cache.shader_inputs({'gameShader': {'textures': [{}]}}))

    def test_packed_vfx_shader_and_mask_keep_original_bytes(self):
        with tempfile.TemporaryDirectory() as work:
            base = Path(work)
            source = base/'source'
            source.mkdir()
            path = source/'a.pack'
            names = ['aim-viewmodel/' + n + '-color.png' for n in ('body', 'table', 'mask')]
            effects = {'textures': ['mask-color.png'], 'descriptor': {'effects': {
                'sight': {'gameShader': {'textures': [{'picture': 'table-color.png'}]}}
            }}}
            images = [(n, 1, bytes([i])*64) for i, n in enumerate(names)]
            self.make_pack(path, images, manifest={}, effects=effects)
            calls = []
            cache.cook_pack(path, base/'cache', 'viewmodel', 'bc7',
                            lambda root, raw, semantic, name: calls.append(name))
            self.assertEqual(calls, names[:1])
            self.make_pack(path, images, manifest={}, effects={'textures': [False]})
            self.assertEqual(cache.pack_policy(path, 'viewmodel'), ('raw', set()))

    def test_complete_mip_geometry(self):
        self.assertEqual(cache.mip_sizes(12, 8), [(12,8), (6,4), (3,2), (1,1)])
        self.assertEqual(cache.level_bytes(1, 1, 1), 16)
        self.assertEqual(cache.level_bytes(1, 6, 4), 32)


if __name__ == '__main__':
    unittest.main()