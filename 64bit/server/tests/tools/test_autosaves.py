"""Live direct-mode checks with the release descriptor and C5_SERVER_BIN."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

SERVER = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(SERVER / 'tools'))
import civ5save  # noqa: E402


@unittest.skipUnless(os.environ.get('C5_SERVER_BIN'), 'set C5_SERVER_BIN for the live checks')
class Autosaves(unittest.TestCase):
    def test_rotation_and_reload(self):
        """A fresh server continues the same ring without touching a different game's save."""
        with tempfile.TemporaryDirectory() as tmp:
            saves = Path(tmp) / 'saves'
            saves.mkdir()
            other = saves / 'Other-1.Civ5Save'
            other.write_bytes(b'other')
            cmd = [sys.executable, '-I', str(SERVER / 'run_server.py'), '--bin', os.environ['C5_SERVER_BIN'],
                   '--autosave-dir', str(saves), '--autosave-prefix', 'Test', '--autosave-interval', '2',
                   '--autosave-keep', '2', '--idle-updates', '0']
            first = saves / 'Test-1.Civ5Save'
            second = saves / 'Test-2.Civ5Save'
            subprocess.run(cmd + [str(SERVER / 'specs' / 'continents-tiny-fixed-seed.json'),
                                  '--run', str(Path(tmp) / 'new'), '--turns', '4'], check=True, timeout=300)
            self.assertEqual(civ5save.parse_header(first.read_bytes())[0]['turn'], 2)
            self.assertEqual(civ5save.parse_header(second.read_bytes())[0]['turn'], 4)
            second.unlink()
            subprocess.run(cmd + ['--load', str(first), '--run', str(Path(tmp) / 'continued'), '--turns', '7'],
                           check=True, timeout=300)
            self.assertEqual(civ5save.parse_header(first.read_bytes())[0]['turn'], 6)
            self.assertEqual(civ5save.parse_header(second.read_bytes())[0]['turn'], 4)
            self.assertEqual(other.read_bytes(), b'other')
            self.assertEqual(set(saves.iterdir()), {other, first, second})


if __name__ == '__main__':
    unittest.main()
