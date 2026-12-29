"""Lua-held standalone games: managed_shutdown, start_paused and turn_timeout_seconds (ticket 5710, fork PR #107).

    python -I server/tests/tools/test_managed.py                (hermetic checks of run_server.py only)
    set C5_SERVER_BIN=<build_server out>/bin                    (also the live checks, Tiny games of a few turns)
    set C5_TEST_RUN_ROOT=<folder for the run folders>           (default: a temporary folder, removed afterwards)

Hermetic: the server.cfg keys, the refused combinations, and --load of a save inside --run (refused, nothing deleted).
Live: server/tests/managed.lua (held before the first turn, resumed, closed early); a victory inside the turn loop, held
for 50 polls with no Update and no changed unit, then closed; the same victory without a StandalonePoll; a paused game
whose probe file is broken; an error in StandalonePoll; a turn limit shorter than the hold; a turn that stops; the
turn limit of the run reached in managed mode.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import types
import unittest
from contextlib import redirect_stderr
from io import StringIO
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(Path(__file__).resolve().parent))
import test_save_mods as base  # noqa: E402  (its stand-in for the server and the launch gate)

run_server = base.run_server
SPEC = ROOT / 'server' / 'specs' / 'continents-tiny-fixed-seed.json'
KEYS = ('start_paused', 'managed_shutdown', 'turn_timeout_seconds')

# Player 0's team wins at the start of its turn 2, inside an Update and with autoplay on, as a real victory does.
WIN = '''
local won = false
GameEvents.PlayerDoTurn.Add(function(player)
    if player == 0 and Game.GetGameTurn() >= 2 and not won then
        won = true
        Game.SetWinner(0, GameInfo.Victories["VICTORY_TIME"].ID)
    end
end)
'''
COLLECT = '''
local updates, polls, first, at = 0, 0, nil, nil
GameEvents.GameCoreUpdateBegin.Add(function() updates = updates + 1 end)
local function units()
    local out = {}
    for p = 0, GameDefines.MAX_PLAYERS - 1 do
        if Players[p] then
            for u in Players[p]:Units() do
                out[#out + 1] = table.concat({p, u:GetID(), u:GetX(), u:GetY(), u:MovesLeft(), u:GetDamage()}, ",")
            end
        end
    end
    return table.concat(out, ";")
end
function StandalonePoll(gameOver)
    if not gameOver then return end
    polls = polls + 1
    if polls == 1 then
        first, at = units(), updates
        assert(#first > 0)
    elseif polls == 50 then
        assert(updates == at, "an Update ran after the victory")
        assert(units() == first, "a unit changed after the victory")
        print("managed victory OK: turn " .. Game.GetGameTurn() .. ", updates " .. updates)
        Events.UserRequestClose()
    end
end
'''


class Launcher(unittest.TestCase):
    """What run_server.py puts into server.cfg, and what it refuses. No server is started."""
    setUp = base.MainInProcess.setUp
    tearDown = base.MainInProcess.tearDown
    run_main = base.MainInProcess.run_main

    def keys(self, extra):
        lines, rc, out = self.run_main([str(self.spec)] + extra)
        self.assertEqual(rc, 0, out)
        return [line for line in lines if line.startswith(KEYS)]

    def refused(self, extra, run=None):
        """The error text of a command line that run_server.py must refuse before it starts or deletes anything."""
        gate = types.ModuleType('gate')
        gate.require = gate.require_memory = lambda *a, **k: None
        argv = ['run_server.py', '--turns', '1', '--run', str(run or self.dir / 'run'), '--bin', str(self.dir / 'bin'),
                '--db', str(self.db), '--loc-db', 'none', '--game-dir', str(self.dir)]
        err = StringIO()
        with mock.patch.dict(sys.modules, {'gate': gate}), mock.patch.object(sys, 'argv', argv + extra), \
                mock.patch.object(run_server.jobcap, 'run', side_effect=AssertionError('a server was started')), \
                mock.patch.object(run_server.shutil, 'rmtree', side_effect=AssertionError('a folder was deleted')), \
                redirect_stderr(err), self.assertRaises(SystemExit) as cm:
            run_server.main()
        self.assertEqual(cm.exception.code, 2, extra)
        return err.getvalue()

    def test_ordinary_run_has_no_key(self):
        self.assertEqual(self.keys([]), [])

    def test_keys(self):
        self.assertEqual(self.keys(['--start-paused']), ['start_paused=1'])
        self.assertEqual(self.keys(['--managed-shutdown', '--turn-timeout-seconds', '0']),
                         ['managed_shutdown=1', 'turn_timeout_seconds=0'])

    def test_refused(self):
        spec, remote = [str(self.spec)], ['--remote-config', str(self.dir / 'r.cfg')]
        for extra in (['--turn-timeout-seconds', '-1'], ['--turn-timeout-seconds', '5', '--max-updates', '9']):
            self.assertIn('use a nonnegative --turn-timeout-seconds', self.refused(spec + extra))
        for extra in (['--start-paused'], ['--managed-shutdown'], ['--turn-timeout-seconds', '5']):
            self.assertIn('direct runs only', self.refused(spec + remote + extra))
        self.assertFalse((self.dir / 'r.cfg').exists())

    def test_load_inside_run_is_refused(self):
        """--run is emptied at every start, so a save in it was deleted before the server could read it."""
        run = self.dir / 'Run'
        (run / 'saves').mkdir(parents=True)
        save = run / 'saves' / 'a.Civ5Save'
        save.write_bytes(b'save')
        was = os.getcwd()
        self.addCleanup(os.chdir, was)
        os.chdir(self.dir)
        for load in (str(save), str(save).upper(), str(save).replace('\\', '/'), 'Run/saves/a.Civ5Save',
                     'run\\SAVES\\a.Civ5Save', str(self.dir / 'other' / '..' / 'Run' / 'saves' / 'a.Civ5Save')):
            for folder in (run, 'Run', str(run).lower() + '/'):
                self.assertIn('lies inside --run', self.refused(['--load', load], folder))
        self.assertEqual(save.read_bytes(), b'save')
        os.chdir(was)
        # A folder whose name only starts the same is another folder.
        beside = self.dir / 'Run2' / 'a.Civ5Save'
        beside.parent.mkdir()
        beside.write_bytes(b'save')
        self.assertFalse(run_server.inside(beside, run))
        lines, rc, out = self.run_main(['--load', str(beside)])
        self.assertEqual(rc, 0, out)
        self.assertIn(f'load_save={beside.resolve()}', lines)


@unittest.skipUnless(os.environ.get('C5_SERVER_BIN'), 'set C5_SERVER_BIN for the live checks')
class Live(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        keep = os.environ.get('C5_TEST_RUN_ROOT')
        cls.keep = bool(keep)
        cls.root = Path(keep) if keep else Path(tempfile.mkdtemp(prefix='managed-live-'))
        cls.root.mkdir(parents=True, exist_ok=True)

    @classmethod
    def tearDownClass(cls):
        if not cls.keep:
            shutil.rmtree(cls.root, ignore_errors=True)

    def play(self, name, lua, args, turns=3):
        """(exit code, server-report.txt, Lua.log, run folder). lua: probe text, or the path of a probe file."""
        probe = lua
        if not isinstance(lua, Path):
            probe = self.root / f'{name}.lua'
            probe.write_text(lua, encoding='utf-8')
        run = self.root / name
        p = subprocess.run([sys.executable, '-I', str(ROOT / 'server' / 'run_server.py'), str(SPEC), '--turns', str(turns),
                            '--run', str(run), '--bin', os.environ['C5_SERVER_BIN'], '--lua-probe', str(probe)] + args,
                           capture_output=True, text=True, timeout=1200)
        self.assertTrue((run / 'server-report.txt').is_file(), p.stdout[-1500:] + p.stderr[-1500:])
        report = (run / 'server-report.txt').read_text(encoding='utf-8', errors='replace')
        log = run / 'Logs' / 'Lua.log'
        print(f'--- {name}: rc {p.returncode}; ' + next((x for x in report.splitlines() if x.startswith('result: ')), 'no result'))
        return p.returncode, report, log.read_text(encoding='utf-8', errors='replace') if log.is_file() else '', run

    def updates(self, report):
        return int(re.search(r'^turn loop: reached turn \d+, (\d+) updates in all', report, re.M).group(1))

    def idle(self, run):
        return [x.split('\t')[2] for x in (run / 'turn-times.tsv').read_text().splitlines() if '(idle)' in x]

    def test_hold_resume_close(self):
        rc, rep, _, run = self.play('close', ROOT / 'server' / 'tests' / 'managed.lua',
                                    ['--start-paused', '--turn-timeout-seconds', '60', '--save-out', 'end'])
        self.assertEqual(rc, 0, rep[:3000])
        self.assertIn('managed.lua: ok', rep)
        self.assertRegex(rep, r'(?m)^result: closed; turns 0 -> 1 \(1 played\).*Lua errors 0$')
        self.assertEqual(self.idle(run), ['0'])
        self.assertTrue((run / 'end.Civ5Save').is_file())

    def test_victory_is_held(self):
        rc, rep, log, run = self.play('victory', WIN + COLLECT, ['--managed-shutdown'], turns=6)
        self.assertEqual(rc, 0, rep[:3000])
        self.assertRegex(rep, r'(?m)^GAME OVER at turn 2: winner team 0, .*game state 2 ')
        self.assertRegex(rep, r'(?m)^result: game_over; turns 0 -> 2 .*Lua errors 0$')
        m = re.search(r'managed victory OK: turn 2, updates (\d+)', log)
        self.assertTrue(m, log[-1500:])
        self.assertEqual(int(m.group(1)), self.updates(rep), 'every Update of the server was seen before the victory')
        self.assertEqual(self.idle(run), ['0'])

    def test_victory_without_a_poll_ends(self):
        # Vox Deorum: the server installs Game.PollConnection as the poll, so the probe removes it first.
        rc, rep, _, _ = self.play('victory-nopoll', 'StandalonePoll = nil\n' + WIN, ['--managed-shutdown'], turns=6)
        self.assertEqual(rc, 0, rep[:3000])
        self.assertIn('managed: no StandalonePoll to collect the results', rep)
        self.assertRegex(rep, r'(?m)^result: game_over; turns 0 -> 2 ')

    def test_paused_with_a_broken_probe_fails(self):
        # Vox Deorum: a syntax error would leave the bridge's default poll in place, so this probe fails after removing it.
        rc, rep, _, _ = self.play('broken', 'StandalonePoll = nil\nerror("broken probe")', ['--start-paused'])
        self.assertEqual(rc, 2)
        self.assertIn('FAILED: the game is paused and no StandalonePoll is defined to resume or close it', rep)
        self.assertEqual(self.updates(rep), 0)

    def test_error_in_the_poll_fails(self):
        rc, rep, _, run = self.play('poll-error', 'function StandalonePoll() error("poll went wrong") end',
                                    ['--start-paused', '--save-out', 'end'])
        self.assertEqual(rc, 2)
        self.assertRegex(rep, r'(?m)^FAILED: .*poll went wrong')
        self.assertFalse((run / 'end.Civ5Save').exists())

    def test_turn_timeout_leaves_the_hold_out(self):
        """A hold of 600 polls (over 6 s) under a 3 s limit: the game goes on and is closed at turn 2."""
        rc, rep, _, _ = self.play('timeout-hold', '''
local n = 0
function StandalonePoll()
    n = n + 1
    if n <= 600 then return true end
    if Game.GetGameTurn() >= 2 then Events.UserRequestClose() end
end
''', ['--managed-shutdown', '--turn-timeout-seconds', '3'])
        self.assertEqual(rc, 0, rep[:3000])
        self.assertRegex(rep, r'(?m)^result: closed; turns 0 -> 2 ')
        self.assertGreater(float(re.search(r'autoplay ([\d.]+) s', rep).group(1)), 6.0)

    def test_turn_timeout_ends_a_stopped_turn(self):
        """An ordinary run whose turn 1 stops: more than 2000 Updates pass, and the time limit ends it."""
        rc, rep, _, _ = self.play('timeout-stuck', '''
GameEvents.PlayerDoTurn.Add(function(p) if p == 0 and Game.GetGameTurn() == 1 then Game.SetPausePlayer(0) end end)
''', ['--turn-timeout-seconds', '3'])
        self.assertEqual(rc, 2)
        self.assertIn('FAILED: turn does not advance (turn_timeout_seconds)', rep)
        self.assertGreater(self.updates(rep), 2000)

    def test_turn_limit_ends_a_managed_game(self):
        rc, rep, _, run = self.play('limit', 'function StandalonePoll() end', ['--managed-shutdown'], turns=2)
        self.assertEqual(rc, 0, rep[:3000])
        self.assertRegex(rep, r'(?m)^result: passed; turns 0 -> 2 ')
        self.assertEqual(self.idle(run), ['0'])


if __name__ == '__main__':
    unittest.main(verbosity=2)
