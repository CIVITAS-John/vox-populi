"""Issue 0303: a direct-mode new game's save written by run_server.py lists the release descriptor's mods in its header.

    python -I server/tests/tools/test_save_mods.py              (hermetic checks only)
    set C5_SERVER_BIN=<build_server out>/bin                    (also the live checks: a new game and its load)
    set C5_TEST_RUN_ROOT=<folder for the run folders>           (default: a temporary folder, removed afterwards)

Hermetic: check server.cfg with a stub descriptor and no external process. Live (C5_SERVER_BIN and a descriptor): a
Tiny Continents new game with --save-at-start lists the descriptor's mods; the same save loads in the server and plays
two turns; --save-mods none lists none. Headers are read with server/tools/civ5save.py.
"""
import io
import os
import shutil
import sqlite3
import subprocess
import sys
import tempfile
import types
import unittest
from contextlib import redirect_stdout
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'server'))
sys.path.insert(0, str(ROOT / 'server' / 'tools'))
import run_server  # noqa: E402
import civ5save  # noqa: E402

SPEC = ROOT / 'server' / 'specs' / 'continents-tiny-fixed-seed.json'


def mods_of(save: Path) -> list:
    return civ5save.parse_header(save.read_bytes())[0]['mods']


def fake_db(path: Path):
    c = sqlite3.connect(path)
    c.execute('CREATE TABLE Worlds (ID INTEGER, Type TEXT, DefaultPlayers INTEGER, DefaultMinorCivs INTEGER)')
    c.execute("INSERT INTO Worlds VALUES (0, 'WORLDSIZE_STANDARD', 8, 16)")
    for t, typ in (('GameSpeeds', 'GAMESPEED_STANDARD'), ('Eras', 'ERA_ANCIENT'), ('HandicapInfos', 'HANDICAP_EMPEROR'),
                   ('Victories', 'VICTORY_TIME')):
        c.execute(f'CREATE TABLE {t} (ID INTEGER, Type TEXT)')
        c.execute(f'INSERT INTO {t} VALUES (0, ?)', (typ,))
    c.commit()
    c.close()


class MainInProcess(unittest.TestCase):
    """run_server.main() with the server and the launch gate replaced (no process is started)."""

    def setUp(self):
        self.dir = Path(tempfile.mkdtemp(prefix='t0303m-'))
        self.db = self.dir / 'fake.db'
        fake_db(self.db)
        self.spec = self.dir / 'spec.json'
        self.spec.write_text('{"seeds": {"map": 1, "sync": 2}}', encoding='utf-8')
        (self.dir / 'bin').mkdir()

    def tearDown(self):
        shutil.rmtree(self.dir, ignore_errors=True)

    def launch(self, extra):
        """Capture the configuration delivered to the server, without running it."""
        # The server is started by subprocess.run (before ticket 0488) or jobcap.run (since 0488, main 4a515a43f).
        # Both are replaced by the fake. Every other way of starting a process is refused, and a run in which neither
        # fake started the server fails. Ticket 0627: from 2026-11-17 to 2026-11-20 this test patched only
        # subprocess.run, and jobcap.run started a real process (WinError 2: no server.exe in the fake bin).
        started = []

        def fake_run(cmd, *a, **kw):
            started.append(Path(cmd[2]).read_text(encoding='utf-8').splitlines())
            cp = subprocess.CompletedProcess(cmd, 0)
            cp.jobcap_events = []
            return cp

        def refuse_popen(cmd, *a, **kw):
            raise AssertionError(f'run_server.main() started a real process outside the fakes: {cmd}')
        gate = types.ModuleType('gate')
        gate.require = lambda *a, **k: None
        gate.require_memory = lambda *a, **k: None
        argv = ['run_server.py', '--turns', '0', '--run', str(self.dir / 'run'), '--bin', str(self.dir / 'bin'),
                '--db', str(self.db), '--loc-db', 'none', '--game-dir', str(self.dir)] + extra
        out = io.StringIO()
        release = types.SimpleNamespace(mods=[
            types.SimpleNamespace(guid='12345678-1234-1234-1234-123456789ABC', version=7, folder='First'),
            types.SimpleNamespace(guid='abcd1234-5678-1234-1234-123456789abc', version=12, folder='Next | mod'),
        ])
        with mock.patch.object(run_server, 'REL', release), mock.patch.dict(sys.modules, {'gate': gate}), mock.patch.object(sys, 'argv', argv), \
                mock.patch.object(run_server.subprocess, 'run', fake_run), \
                mock.patch.object(run_server.jobcap, 'run', fake_run), \
                mock.patch.object(subprocess, 'Popen', refuse_popen), redirect_stdout(out):
            with self.assertRaises(SystemExit) as cm:
                run_server.main()
        self.assertEqual(len(started), 1, f'the server was started {len(started)} times through the fakes: {out.getvalue()}')
        self.assertEqual(cm.exception.code, 0, out.getvalue())
        return [line for line in started[0] if line.startswith('save_mod=')]

    def test_new_game_gets_mods(self):
        """Supply the ordered mod list once for all native saves."""
        self.assertEqual(self.launch([str(self.spec), '--save-at-start', 's0', '--save-out', 's1']), [
            'save_mod=12345678-1234-1234-1234-123456789abc|7|First',
            'save_mod=abcd1234-5678-1234-1234-123456789abc|12|Next | mod',
        ])

    def test_save_mods_none(self):
        """Explicit opt-out leaves the default empty list."""
        self.assertEqual(self.launch([str(self.spec), '--save-at-start', 's0', '--save-mods', 'none']), [])

    def test_load_keeps_header(self):
        """The loaded save supplies its own mods."""
        self.assertEqual(self.launch(['--load', str(self.dir / 'in.Civ5Save'), '--save-out', 's1']), [])


@unittest.skipUnless(os.environ.get('C5_SERVER_BIN'), 'set C5_SERVER_BIN for the live checks')
class Live(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        keep = os.environ.get('C5_TEST_RUN_ROOT')
        cls.root = Path(keep) if keep else Path(tempfile.mkdtemp(prefix='t0303-live-'))
        cls.keep = bool(keep)
        cls.root.mkdir(parents=True, exist_ok=True)

    @classmethod
    def tearDownClass(cls):
        if not cls.keep:
            shutil.rmtree(cls.root, ignore_errors=True)

    def run_server(self, name, args):
        run = self.root / name
        cmd = [sys.executable, '-I', str(ROOT / 'server' / 'run_server.py')] + args + \
              ['--run', str(run), '--bin', os.environ['C5_SERVER_BIN']]
        p = subprocess.run(cmd, capture_output=True, text=True, timeout=1800)
        print(f'--- {name}: rc {p.returncode}\n{p.stdout[-1500:]}')
        return run, p

    def test_new_game_then_load(self):
        want = run_server.descriptor_mods()
        run, p = self.run_server('new', [str(SPEC), '--turns', '0', '--save-at-start', 's0'])
        save = run / 's0.Civ5Save'
        self.assertTrue(save.is_file(), p.stderr[-2000:])
        self.assertEqual(p.returncode, 0)
        h = civ5save.parse_header(save.read_bytes())[0]
        print('header mods:', h['mods'])
        print('header DLC:', [n for _, _, n in h['dlc']])
        self.assertEqual(h['mods'], want)
        self.assertNotIn('VP Modpack', [n for _, _, n in h['dlc']])
        run2, p2 = self.run_server('load', ['--load', str(save), '--turns', '2', '--save-out', 's2'])
        self.assertEqual(p2.returncode, 0, p2.stdout[-2000:])
        self.assertEqual(mods_of(run2 / 's2.Civ5Save'), want, 'the loaded game keeps the header\'s mods')

    def test_none_lists_none(self):
        run, p = self.run_server('none', [str(SPEC), '--turns', '0', '--save-at-start', 's0', '--save-mods', 'none'])
        self.assertEqual(p.returncode, 0, p.stdout[-2000:])
        self.assertEqual(mods_of(run / 's0.Civ5Save'), [])


if __name__ == '__main__':
    unittest.main(verbosity=2)
