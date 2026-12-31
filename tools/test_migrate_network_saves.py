import runpy
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

migrate = runpy.run_path(str(Path(__file__).with_name("migrate-network-saves.py")))["migrate"]


class NetworkSaves(unittest.TestCase):
    def test_preview_copy_collision_and_rollback(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            rom = root / "Quest.nes"
            rom.write_bytes(b"abc")
            with self.assertRaises(ValueError):
                migrate(root, rom, True)
            for suffix in ("sav", "state", "slot1", "slot2"):
                (root / f"Quest.nes.{suffix}").write_text(suffix)
            destination, files = migrate(root, rom)
            self.assertFalse(destination.exists())
            self.assertEqual(len(files), 4)
            self.assertEqual(destination.name,
                             "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad")
            with patch("shutil.copyfileobj", side_effect=OSError), self.assertRaises(OSError):
                migrate(root, rom, True)
            self.assertFalse(destination.exists())
            migrate(root, rom, True)
            for source in files:
                self.assertEqual(source.read_bytes(), (destination / source.name).read_bytes())
            with self.assertRaises(FileExistsError):
                migrate(root, rom, True)
            rom.write_bytes(b"abcd")
            self.assertNotEqual(migrate(root, rom)[0], destination)


if __name__ == "__main__":
    unittest.main()
