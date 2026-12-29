"""Live direct-mode checks with the release descriptor and C5_SERVER_BIN.

Ticket 5711 added: Launcher (hermetic: the keys, the refusals, an --autosave-dir inside --run) and Trouble (live: a slot
that is read-only, open or whose temporary file cannot be made; a bad folder; a server killed in the middle of a write; two
games with one prefix; the victory save). C5_TEST_RUN_ROOT=<folder> keeps the run folders there; C5_AUTOSAVE_LOAD=<a large
.Civ5Save> makes the killed server write a larger file (a wider window; default: the Tiny new game).
"""
import os
from pathlib import Path
import stat
import subprocess
import sys
import tempfile
import time
import unittest
from unittest import mock

SERVER = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(SERVER / 'tools'))
import civ5save  # noqa: E402
sys.path.insert(0, str(Path(__file__).resolve().parent))
import test_managed  # noqa: E402  (its stand-ins for the launcher, and the victory probe)

run_server = test_managed.run_server
SPEC = SERVER / 'specs' / 'continents-tiny-fixed-seed.json'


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


class Launcher(unittest.TestCase):
    """What run_server.py puts into server.cfg, and what it refuses. No server is started."""
    setUp = test_managed.Launcher.setUp
    tearDown = test_managed.Launcher.tearDown
    run_main = test_managed.Launcher.run_main
    refused = test_managed.Launcher.refused

    def keys(self, extra):
        lines, rc, out = self.run_main([str(self.spec)] + extra)
        self.assertEqual(rc, 0, out)
        return [line for line in lines if line.startswith('autosave_')]

    def test_keys(self):
        saves = self.dir / 'saves'
        self.assertEqual(self.keys([]), [])
        self.assertEqual(self.keys(['--autosave-dir', str(saves)]),
                         [f'autosave_dir={saves.resolve()}', 'autosave_victory=1'])
        self.assertEqual(self.keys(['--autosave-dir', str(saves), '--autosave-prefix', 'G', '--autosave-interval', '0',
                                    '--autosave-keep', '3', '--no-autosave-victory']),
                         [f'autosave_dir={saves.resolve()}', 'autosave_prefix=G', 'autosave_interval=0', 'autosave_keep=3',
                          'autosave_victory=0'])

    def test_refused(self):
        spec, saves = [str(self.spec)], ['--autosave-dir', str(self.dir / 'saves')]
        for extra, why in ((['--autosave-prefix', 'G'], 'require --autosave-dir'),
                           (['--no-autosave-victory'], 'require --autosave-dir'),
                           (saves + ['--autosave-prefix', ''], 'filename prefix'),
                           (saves + ['--autosave-prefix', 'a/b'], 'filename prefix'),
                           (saves + ['--autosave-interval', '-1'], 'nonnegative'),
                           (saves + ['--autosave-keep', '0'], 'positive'),
                           (saves + ['--remote-config', str(self.dir / 'r.cfg')], 'direct runs only')):
            self.assertIn(why, self.refused(spec + extra))

    def test_inside_run_is_refused(self):
        run = self.dir / 'Run'
        run.mkdir()
        was = os.getcwd()
        self.addCleanup(os.chdir, was)
        os.chdir(self.dir)
        for saves in (str(run), str(run / 'saves'), str(run / 'saves').upper(), str(run / 'saves').replace('\\', '/'),
                      'Run/saves', 'run\\SAVES', 'x/../Run/saves'):
            for folder in (run, 'Run', str(run).lower() + '/'):
                self.assertIn('lies inside --run', self.refused([str(self.spec), '--autosave-dir', saves], folder))
        os.chdir(was)
        self.assertEqual(self.keys(['--autosave-dir', str(self.dir / 'run-saves')])[0],
                         f"autosave_dir={(self.dir / 'run-saves').resolve()}")


@unittest.skipUnless(os.environ.get('C5_SERVER_BIN'), 'set C5_SERVER_BIN for the live checks')
class Trouble(unittest.TestCase):
    """Ticket 5711: a save that fails never ends the game, and a slot never holds half a save."""
    def setUp(self):
        keep = os.environ.get('C5_TEST_RUN_ROOT')
        if keep:
            self.root = Path(keep) / self._testMethodName
            self.root.mkdir(parents=True)   # a folder of an earlier test run is an error, not something to delete
        else:
            tmp = tempfile.TemporaryDirectory()
            self.addCleanup(tmp.cleanup)
            self.root = Path(tmp.name)
        self.saves = self.root / 'saves'
        self.saves.mkdir()

    def command(self, name, args, saves=None):
        return [sys.executable, '-I', str(SERVER / 'run_server.py'), '--bin', os.environ['C5_SERVER_BIN'], '--run',
                str(self.root / name), '--autosave-dir', str(saves or self.saves), '--idle-updates', '0'] + args

    def play(self, name, args, saves=None):
        p = subprocess.run(self.command(name, args, saves), capture_output=True, text=True, timeout=1200)
        report = self.root / name / 'server-report.txt'
        self.assertTrue(report.is_file(), p.stdout[-1500:] + p.stderr[-1500:])
        return p.returncode, report.read_text(encoding='utf-8', errors='replace')

    def turn(self, path):
        """The turn of a complete save: the header parses and the whole body inflates."""
        header, _, pregame, pieces = civ5save.split(path.read_bytes())
        self.assertGreater(len(pregame), 1000)
        self.assertGreater(len(civ5save.inflate(pieces)), 100000)
        return header['turn']

    def test_slot_cannot_be_replaced(self):
        """Turns 1 to 3 meet a read-only slot, an open slot and a folder in the temporary file's place; turn 4 is saved."""
        readonly, opened, blocked, good = (self.saves / f'AutoSave-{i}.Civ5Save' for i in (1, 2, 3, 4))
        for old in (readonly, opened, blocked):
            old.write_bytes(b'old')
        Path(str(blocked) + '.tmp').mkdir()
        readonly.chmod(stat.S_IREAD)
        try:
            with opened.open('rb'):
                rc, rep = self.play('run', [str(SPEC), '--turns', '4'])
        finally:
            readonly.chmod(stat.S_IREAD | stat.S_IWRITE)
        self.assertEqual(rc, 0, rep[:3000])
        self.assertIn('result: passed; turns 0 -> 4 ', rep)
        for t, why in ((1, 'cannot rename'), (2, 'cannot rename'), (3, 'cannot write')):
            self.assertIn(f'WARNING: autosave turn {t} failed: {why}', rep)
        for old in (readonly, opened, blocked):
            self.assertEqual(old.read_bytes(), b'old')
        self.assertEqual(self.turn(good), 4)
        self.assertEqual(self.turn(Path(str(opened) + '.tmp')), 2, 'the new save is kept beside the slot')

    def test_bad_folder_fails(self):
        """A file in the folder's place and a missing parent end the run before the first Update."""
        (self.root / 'file').write_bytes(b'x')
        for i, (bad, why) in enumerate((('file', 'invalid autosave_dir'), ('missing/saves', 'cannot create autosave_dir'))):
            rc, rep = self.play(f'run{i}', [str(SPEC), '--turns', '1'], self.root / bad)
            self.assertEqual(rc, 2)
            self.assertIn(f'FAILED: {why}', rep)

    def test_killed_in_the_middle_of_a_write(self):
        """The server is killed as soon as the temporary file of a replacement appears. The slot is a complete save every
        time, and the last one is played on, over the file the killed server left."""
        big = os.environ.get('C5_AUTOSAVE_LOAD')
        start = ['--load', big] if big else [str(SPEC)]
        base = civ5save.parse_header(Path(big).read_bytes())[0]['turn'] if big else 0
        slot = self.saves / 'AutoSave-1.Civ5Save'
        tmp = str(slot) + '.tmp'
        left = []

        def killed(cmd, cap=None, timeout=None, log=None, **kw):
            p = subprocess.Popen(cmd, **kw)
            end = time.time() + 600
            try:
                while not slot.exists() and p.poll() is None and time.time() < end:
                    time.sleep(0.02)
                while not os.path.exists(tmp) and p.poll() is None:   # no sleep: the write takes a few ms
                    pass
            finally:
                p.kill()
                p.wait()
            cp = subprocess.CompletedProcess(cmd, p.returncode)
            cp.jobcap_events = []
            return cp

        for i in range(10):
            slot.unlink(missing_ok=True)
            Path(tmp).unlink(missing_ok=True)
            argv = self.command(f'kill{i}', start + ['--turns', str(base + 40), '--autosave-keep', '1'])[2:]
            with mock.patch.object(sys, 'argv', argv), mock.patch.object(run_server.jobcap, 'run', killed), \
                    self.assertRaises(SystemExit) as cm:
                run_server.main()
            self.assertNotEqual(cm.exception.code, 0, 'the server ended before it was killed')
            t = self.turn(slot)
            size = os.path.getsize(tmp) if os.path.exists(tmp) else None
            print(f'--- kill {i}: slot turn {t}, {slot.stat().st_size} bytes; temporary file {size}')
            self.assertGreater(t, base)
            if size is not None:
                left.append(size)
            if len(left) == 3:
                break
        self.assertTrue(left, 'no kill fell into a write: the test proved nothing')
        checkpoint = self.root / 'checkpoint.Civ5Save'
        checkpoint.write_bytes(slot.read_bytes())
        rc, rep = self.play('again', ['--load', str(checkpoint), '--turns', str(t + 2), '--autosave-keep', '1'])
        self.assertEqual(rc, 0, rep[:3000])
        self.assertEqual(self.turn(slot), t + 2)
        self.assertFalse(os.path.exists(tmp))

    def test_two_games_with_one_prefix(self):
        """Not supported (each game needs its own prefix), but both games go on and no slot is torn."""
        runs = [subprocess.Popen(self.command(n, [str(SPEC), '--turns', '8', '--autosave-keep', '2']),
                                 stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL) for n in ('one', 'two')]
        self.assertEqual([p.wait(1200) for p in runs], [0, 0])
        for i in (1, 2):
            self.assertIn(self.turn(self.saves / f'AutoSave-{i}.Civ5Save'), range(1, 9))

    def test_victory_save(self):
        """The victory gets its own file, the last turn before it stays in its slot, and the victory save loads."""
        probe = self.root / 'win.lua'
        probe.write_text(test_managed.WIN, encoding='utf-8')
        args = [str(SPEC), '--turns', '6', '--lua-probe', str(probe)]
        rc, rep = self.play('win', args)
        self.assertEqual(rc, 0, rep[:3000])
        self.assertIn('GAME OVER at turn 2: winner team 0', rep)
        self.assertEqual(self.turn(self.saves / 'AutoSave-1.Civ5Save'), 1)
        victory = self.saves / 'AutoSave-Victory.Civ5Save'
        self.assertEqual(self.turn(victory), 2)
        rc, rep = self.play('load', ['--load', str(victory), '--turns', '4'], self.root / 'other')
        self.assertEqual(rc, 0, rep[:3000])
        self.assertIn('result: game_over; turns 2 -> 2 ', rep)
        rc, rep = self.play('none', args + ['--no-autosave-victory', '--autosave-interval', '0'], self.root / 'none-saves')
        self.assertEqual(rc, 0, rep[:3000])
        self.assertEqual(list((self.root / 'none-saves').iterdir()), [])


if __name__ == '__main__':
    unittest.main()
