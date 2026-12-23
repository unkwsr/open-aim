"""Failure and atomic replacement checks for the local asset pack writer."""
from pathlib import Path
import tempfile
import unittest

from agent_pack import write, validate


class PackWriterTests(unittest.TestCase):
    def test_bad_input_leaves_existing_pack_and_no_partial_file(self):
        with tempfile.TemporaryDirectory() as work:
            target = Path(work) / "existing.pack"
            write(target, {"blob": {"original": 1}}, {})
            before = target.read_bytes()
            with self.assertRaises(TypeError):
                write(target, {"blob": object()}, {})
            self.assertEqual(target.read_bytes(), before)
            self.assertEqual(list(target.parent.iterdir()), [target])

    def test_identical_and_replacement_preserve_first_backup(self):
        with tempfile.TemporaryDirectory() as work:
            target = Path(work) / "existing.pack"
            write(target, {"blob": {"original": 1}}, {})
            before = target.read_bytes()
            write(target, {"blob": {"original": 1}}, {})
            self.assertEqual(list(target.parent.iterdir()), [target])
            write(target, {"blob": {"new": 2}}, {})
            second = target.read_bytes()
            backup = target.with_suffix(".pack.bak")
            self.assertEqual(backup.read_bytes(), before)
            self.assertEqual(bytes(validate(target)[0]["blob"]), b'{"new":2}')
            with self.assertRaises(FileExistsError):
                write(target, {"blob": {"third": 3}}, {})
            self.assertEqual(target.read_bytes(), second)
            self.assertEqual(backup.read_bytes(), before)
            self.assertEqual(set(target.parent.iterdir()), {target, backup})


if __name__ == "__main__":
    unittest.main()
