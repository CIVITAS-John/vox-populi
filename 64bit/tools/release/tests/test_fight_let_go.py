"""Hermetic tests of ticket 5795: the release stages that read a game's vpproxy.log report a fight the server lost.

Since ticket 5783 the first fight route S loses is let go alone, with one LOUD line and no box; before, the disarm's box
failed the gate. _common.fight_lines / fight_faults read both lines apart; instance.count_log / arm_verdict and
hi_journey's product replay turn red on each. The logs are made up; no game, instance or lock.

    python -I -X utf8 -m unittest discover -s tools/release/tests -p "test_fight_let_go.py" -v
"""
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
sys.path.insert(0, str(HERE.parent))
sys.path.insert(0, str(HERE))
import export_fixture as xf  # noqa: E402
import test_hi_journey as T  # noqa: E402  (the module, so that its own cases are not collected here)
from stages import _common, instance  # noqa: E402

setUpModule, tearDownModule = T.setUpModule, T.tearDownModule
SRC = REPO / 'proxy' / 'src' / 'proxy_route_s.cpp'
STARTED, OUTER = 'started by the server, its 22 s bound', 'never started, the outer bound'


def let_go(ident, ms=22004, bound=STARTED, why='it is the first loss of this EXE process'):
    return (f"[ 812.104] [ 4242] LOUD: route S: ONE FIGHT LET GO: the hold's watchdog dropped fight event id {ident} after "
            f"{ms} ms ({bound}) without the server's OwnerEnd; the server's combat goes on, because {why} (1 let go and 40 "
            'played to their end in this EXE process); another loss disarms unless a fight has been played to its end and '
            '10 minutes of running time have passed by then\n')


CLEAN = ('[   3.100] [ 4242] route S: ARMED on build 1 (decided once for this EXE process)\n'
         '[ 700.000] [ 4242] combat hold: drop id 30 by OwnerEnd after 2900 ms, 170 frames: ok, counter 1 -> 0\n'
         '[ 900.000] [ 4242] route S: watchdogs 0 (fights let go 0)\n')
DISARM = ("[ 950.000] [ 4242] LOUD: route S: DISARMED as one on build 1 for the rest of this EXE process: the hold's watchdog "
          "dropped fight event id 77 after 22001 ms (started by the server, its 22 s bound) without the server's OwnerEnd (the "
          'last safety net); the second loss: fight event id 31 was let go 60000 ms of running time before\n')


class Lines(unittest.TestCase):
    def test_the_words_are_the_proxys(self):
        xf.skip_without(SRC, "the proxy's source")
        src = SRC.read_text(encoding='utf-8')
        for words in (_common.LET_GO_LINE + ": the hold's watchdog dropped fight event id %s", _common.DISARMED_LINE,
                      STARTED, OUTER, '%s%lu after %lu ms (%s)'):
            self.assertIn(words, src)

    def test_each_kind_apart(self):
        f = _common.fight_lines
        self.assertEqual(f(CLEAN), {'fights_let_go': [], 'disarmed': []})
        self.assertEqual(_common.fight_faults(f(CLEAN)), [])
        one = f(CLEAN + let_go(31))
        self.assertEqual(one, {'fights_let_go': [f'event id 31 ({STARTED})'], 'disarmed': []})
        self.assertEqual(_common.fight_faults(one), [f'one fight let go x1: event id 31 ({STARTED})'])
        dis = f(CLEAN + DISARM)
        self.assertEqual((len(dis['fights_let_go']), len(dis['disarmed'])), (0, 1))
        both = f(CLEAN + let_go(31) + let_go(55, 44010, OUTER) + DISARM)
        self.assertEqual(both['fights_let_go'], [f'event id 31 ({STARTED})', f'event id 55 ({OUTER})'])
        self.assertEqual(len(both['disarmed']), 1)
        self.assertEqual([x.split(':')[0] for x in _common.fight_faults(both)],
                         ['one fight let go x2', 'route S DISARMED x1'])

    def test_changed_words_are_still_a_lost_fight(self):
        got = _common.fight_lines('LOUD: route S: ONE FIGHT LET GO: other words\n')
        self.assertEqual(got['fights_let_go'], ['LOUD: route S: ONE FIGHT LET GO: other words'])

    def test_instance_arm(self):
        good = {'report_line': True, 'verified': 5, 'mismatches': 0, 'lock_errors': 0, 'lua_mismatches': 0,
                'lua_verified': 0, 'mismatch_lines': 0, 'fallback_lines': 0}
        with tempfile.TemporaryDirectory() as td:
            p = Path(td) / 'vpproxy.log'
            for text, red in ((CLEAN, []), (CLEAN + let_go(31), ['one fight let go x1: event id 31']),
                              (CLEAN + DISARM, ['route S DISARMED x1']),
                              (CLEAN + let_go(31) + DISARM, ['one fight let go x1', 'route S DISARMED x1'])):
                p.write_text(text, encoding='utf-8')
                ok, why = instance.arm_verdict(0, dict(instance.count_log(p), **good))
                self.assertEqual(ok, not red, why)
                for r in red:
                    self.assertIn(r, why)
                if len(red) == 1:
                    self.assertEqual(why.count('x1'), 1, why)


@T.needs_farm
class Journey(T.Fixture):
    def log(self, text, pid=4242):     # 4242: the fake launch's pid
        d = self.user() / 'Logs' / 'VP64' / 'run' / f'20261218-220000-{pid}-1'
        d.mkdir(parents=True, exist_ok=True)
        (d / 'vpproxy.log').write_text(text, encoding='utf-8')

    def rows(self):
        self.assertEqual(self.go(), T.tr.EXIT_OK, self.text())     # reports only: the stage is ok, the verdict says it
        o = self.entry()['outputs']
        return o, o['journeys']['release-basic']['routes']

    def test_clean_log_passes(self):
        self.log(CLEAN)
        o, r = self.rows()
        self.assertEqual(o['verdict'], 'passed')
        self.assertEqual(r['product']['fights_let_go'], [])
        self.assertNotIn('fight_log', r['stock'])

    def test_one_fight_let_go_fails_the_journey(self):
        self.log(CLEAN + let_go(31))
        self.log(CLEAN + let_go(99), pid=777)                       # another game's log is not this one's
        o, r = self.rows()
        self.assertEqual(o['verdict'], 'failed')
        self.assertEqual(r['product']['fights_let_go'], [f'event id 31 ({STARTED})'])
        self.assertIn('one fight let go x1: event id 31', r['product']['why'])
        self.assertNotIn('DISARMED', r['product']['why'])
        self.assertEqual(r['stock']['exit'], 0)
        self.assertIn('one fight let go x1', (self.work / 'hi_journey' / 'report.md').read_text(encoding='utf-8'))

    def test_both_kinds_counted_apart(self):
        self.log(CLEAN + let_go(31) + DISARM)
        o, r = self.rows()
        self.assertEqual(o['verdict'], 'failed')
        self.assertEqual((len(r['product']['fights_let_go']), len(r['product']['disarmed'])), (1, 1))

    def test_a_known_flakes_rerun_does_not_hide_it(self):
        self.setenv(FAKE_HI_FLAKE='product:1')
        self.log(CLEAN + let_go(31))
        o, r = self.rows()
        self.assertEqual(o['verdict'], 'failed')
        self.assertNotIn('first_run', r['product'])
        self.assertIn('the replay: exit 5', r['product']['why'])

    def test_no_log_is_said(self):
        o, r = self.rows()
        self.assertEqual(o['verdict'], 'passed')
        self.assertIn('not checked', r['product']['fight_log'])


if __name__ == '__main__':
    unittest.main()
