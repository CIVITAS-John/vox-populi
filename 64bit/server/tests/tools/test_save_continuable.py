"""Ticket 5914: a save of a run's last turn that plays on as the uninterrupted game (run_server.py --save-continuable).

Launcher (hermetic): the key and the refusals. Live (needs C5_SERVER_BIN and the release data): the last save of a run to
turn T is, byte for byte, the save a longer run makes on its way at T; without the option it is not (the failing-first case).
"""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))
import test_managed  # noqa: E402  (its stand-ins for the launcher)
SERVER = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(SERVER / 'tools'))
import civ5save  # noqa: E402

run_server = test_managed.run_server
SPEC = SERVER / 'specs' / 'continents-tiny-fixed-seed.json'
T = 5


def without_guids(body):
    """The body with the two random GUIDs blanked that every save gets: 36 characters before the embedded database and 16
    bytes behind it (server-host.md section 23)."""
    db = body.index(b'SQLite format 3\0')
    size = int.from_bytes(body[db + 16:db + 18], 'big') * int.from_bytes(body[db + 28:db + 32], 'big')
    out = bytearray(body)
    out[db - 40:db - 4] = bytes(36)
    out[db + size + 30:db + size + 46] = bytes(16)
    return bytes(out)


def saved_once_offset(body):
    """The offset of CvGame::m_bSavedOnce in a body. Vox Deorum: read from the header that CvGame::Write puts first, as its
    version string has any length and Vox Deorum adds a field that VP64 does not have."""
    r = civ5save.Reader(body)
    r.raw(4 + 16)  # the save version and the game data hash
    r.s()  # CURRENT_GAMECORE_VERSION
    if int.from_bytes(body[r.p:r.p + 4], 'little') & ~0xFF == 0x4D434300:  # SAVE_MAJOR_CIVS_TAG, over MAX_MAJOR_CIVS
        r.u32()
    # CvGame::Serialize up to m_bSavedOnce: 33 ints, 6 bools, m_eObserverUIOverridePlayer and m_bTunerEverConnected
    return r.p + 33 * 4 + 6 + 4 + 1


class SavedOnce(unittest.TestCase):
    def test_offset(self):
        """Both headers, with version strings of two lengths: the byte found is the flag, set apart from every other."""
        fields = b'\x11' * (33 * 4 + 6 + 4 + 1)
        for version in (b'Release-5.5.1-12-gabcdef012 Clean', b'vd-x64-0.10.1-3-gabcdef0 Dirty'):
            for major in (b'', (0x4D434300 | 22).to_bytes(4, 'little')):
                body = bytes(20) + len(version).to_bytes(4, 'little') + version + major + fields + b'\xff' + bytes(8)
                self.assertEqual(saved_once_offset(body), body.index(b'\xff'), (version, major))


class Launcher(unittest.TestCase):
    setUp = test_managed.Launcher.setUp
    tearDown = test_managed.Launcher.tearDown
    run_main = test_managed.Launcher.run_main
    refused = test_managed.Launcher.refused

    def keys(self, extra):
        lines, rc, out = self.run_main([str(self.spec)] + extra)
        self.assertEqual(rc, 0, out)
        return [x for x in lines if x.startswith(('save_continuable', 'idle_updates'))]

    def test_keys(self):
        self.assertEqual(self.keys([]), ['idle_updates=10'])
        self.assertEqual(self.keys(['--idle-updates', '0']), ['idle_updates=0'])
        self.assertEqual(self.keys(['--save-continuable']), ['idle_updates=0', 'save_continuable=1'])

    def test_note(self):
        """The note after --save-out: only for a run that played to its target without the option."""
        report = self.dir / 'report.txt'
        for text, want in (('x\nresult: passed; turns 0 -> 5 (5 played), autoplay', True),
                           ('result: passed; turns 5 -> 5 (0 played), autoplay', False),
                           ('result: closed; turns 0 -> 3 (3 played), autoplay', False),
                           ('result: game_over; turns 0 -> 3 (3 played), autoplay', False),
                           ('result: FAILED; turns 0 -> 5 (5 played), autoplay', False)):
            report.write_text(text, encoding='utf-8')
            self.assertIs(run_server.played_to_target(report), want, text)
        self.assertFalse(run_server.played_to_target(self.dir / 'none.txt'))
        for ended, extra, want in ((True, ['--save-out', 'end'], True), (True, ['--save-out', 'end', '--save-continuable'], False),
                                   (True, [], False), (False, ['--save-out', 'end'], False)):
            with mock.patch.object(run_server, 'played_to_target', return_value=ended):
                _, rc, out = self.run_main([str(self.spec)] + extra)
            self.assertEqual(rc, 0, out)
            self.assertEqual('may part from the uninterrupted one' in out, want, extra)

    def test_refused(self):
        self.assertIn('no --idle-updates with it', self.refused([str(self.spec), '--save-continuable', '--idle-updates', '3']))
        self.assertIn('direct runs only', self.refused([str(self.spec), '--save-continuable', '--remote-config',
                                                        str(self.dir / 'r.cfg')]))


@unittest.skipUnless(os.environ.get('C5_SERVER_BIN'), 'set C5_SERVER_BIN for the live checks')
class Live(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)

    def body(self, name, turns, extra):
        """Plays 0 -> turns with a rotating save of every turn and returns the body of the save of turn T."""
        saves = self.root / f'{name}-saves'
        p = subprocess.run([sys.executable, '-I', str(SERVER / 'run_server.py'), str(SPEC), '--bin', os.environ['C5_SERVER_BIN'],
                            '--run', str(self.root / name), '--turns', str(turns), '--save-out', 'end', '--autosave-dir',
                            str(saves), '--autosave-interval', str(T), '--autosave-keep', '1'] + extra,
                           capture_output=True, text=True, timeout=600)
        self.assertEqual(p.returncode, 0, p.stdout[-2000:] + p.stderr[-2000:])
        header, _, _, pieces = civ5save.split((saves / 'AutoSave-1.Civ5Save').read_bytes())
        self.assertEqual(header['turn'], T)
        return without_guids(civ5save.inflate(pieces))

    def test_last_save_is_the_running_games(self):
        # The longer run is armed for T + 1 turns, so its autoplay counter at T is that of the continuable run.
        running = self.body('running', T + 1, [])
        last = self.body('last', T, ['--save-continuable'])
        self.assertEqual(len(last), len(running))
        self.assertEqual([i for i in range(len(last)) if last[i] != running[i]][:20], [])
        # --save-out, made right after it, is the same save but for CvGame::m_bSavedOnce
        end = without_guids((self.root / 'last' / 'end.body.bin').read_bytes())
        self.assertEqual([i for i in range(len(last)) if last[i] != end[i]], [saved_once_offset(last)])

    def test_without_the_option_it_is_not(self):
        self.assertNotEqual(self.body('last', T, []), self.body('running', T + 1, []))


if __name__ == '__main__':
    unittest.main()
