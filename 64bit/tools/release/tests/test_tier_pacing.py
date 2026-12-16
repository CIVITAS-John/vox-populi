"""Ticket 5533 (epic 0686 C3, D241 P9): the intermediate tier's stage `pacing`: its plan entry, minutes and holds, and
run(ctx) end to end with the driver's tools faked (tb.py submit, status, wait, fetch; build_installer.py), on the
synthetic launches of perf/pacing/tests/pan_fixture.py. Negative cases check the result and its reason: a freeze and
F5 below 1.000 fail; a fetched job that cannot be read, a job not done, a testbed that refuses, a missing file fail;
a 5.4.8 take, a 43-civ take and the hotfix tier are skipped, not failed.

    PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest -q tools/release/tests/test_tier_pacing.py
"""
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
sys.path.insert(0, str(HERE.parent))
sys.path.insert(0, str(HERE.parent / 'tiers'))
sys.path.insert(0, str(REPO / 'perf' / 'pacing' / 'tests'))
import take_release as tr  # noqa: E402
import take_tier as tt  # noqa: E402
import pan_fixture as PF  # noqa: E402

TIER_STAGES = HERE.parent / 'tiers' / 'stages'
PACING = tr.load_stage_module('pacing', TIER_STAGES)

FAKE_TB = r"""
import json, os, shutil, sys
from pathlib import Path
st = Path(os.environ['FAKE_TB_STATE'])
a = sys.argv[1:]
host = a[a.index('--host') + 1]
log = json.loads(st.read_text()) if st.is_file() else {'jobs': {}, 'calls': []}
log['calls'].append(a)
def save():
    st.write_text(json.dumps(log))
if 'submit' in a:
    if os.environ.get('FAKE_TB_DOWN'):
        save(); print('tb: the host does not answer'); sys.exit(5)
    jid = '20261212-16%04d-%04x' % (len(log['jobs']), len(log['jobs']) + 0xa0)
    log['jobs'][jid] = {'state': os.environ.get('FAKE_TB_STATE0', 'done')}
    save(); print('submitted %s to %s' % (jid, host)); sys.exit(0)
if 'status' in a:
    jid = a[-1]
    save(); print(json.dumps({'jobs': [{'id': jid, 'state': log['jobs'][jid]['state']}]})); sys.exit(0)
if 'wait' in a or 'cancel' in a:
    if 'cancel' in a:
        log['jobs'][a[-1]]['state'] = 'cancelled'
    save(); sys.exit(0)
if 'fetch' in a:
    out = Path(a[a.index('--out') + 1])
    shutil.copytree(os.environ['FAKE_TB_JOB'], out, dirs_exist_ok=True)
    save(); print('fetched'); sys.exit(0)
save(); sys.exit(2)
"""

FAKE_INSTALLER = r"""
import hashlib, json, sys
from pathlib import Path
a = sys.argv[1:]
out = Path(a[a.index('--out') + 1])
out.mkdir(parents=True, exist_ok=True)
exe = out / 'VP64-test.exe'
exe.write_bytes(b'installer')
(out / 'build-record.json').write_text(json.dumps({'exe': {'file': exe.name,
                                                            'sha256': hashlib.sha256(b'installer').hexdigest()}}))
"""


class Plan(unittest.TestCase):
    def test_the_entry_is_in_the_intermediate_plan_before_flash(self):
        names = [s[0] for s in tt.plans.stages('intermediate')]
        self.assertIn('pacing', names)
        self.assertEqual(names[-3:], ['pacing', 'flash', 'tierreport'])
        self.assertEqual(dict((s[0], s[2]) for s in tt.plans.stages('intermediate'))['pacing'], '5533')

    def test_not_in_the_hotfix_or_the_43_civ_plan_and_said_so(self):
        self.assertNotIn('pacing', [s[0] for s in tt.plans.stages('hotfix')])
        self.assertNotIn('pacing', [s[0] for s in tt.plans.stages('intermediate', 43)])
        self.assertIn('pacing', tt.plans.dropped('intermediate', 43))

    def test_minutes_and_holds(self):
        minutes, displaces, src = tt.plans.INTERMEDIATE_MINUTES['pacing']
        self.assertEqual(minutes, 12)
        self.assertIn('new gate', displaces)
        self.assertTrue(src.startswith('[L]'))
        self.assertEqual(tt.plans.holds('intermediate', 'pacing'), {})    # its game runs on the laptop

    def test_the_module_waits_for_build_and_pack(self):
        self.assertTrue((tt.TIER_STAGES_DIR / 'pacing.py').is_file())
        self.assertEqual(PACING.DEPENDS, ['build', 'pack'])
        names = [s[0] for s in tt.plans.stages('intermediate')]
        self.assertTrue(callable(PACING.run) and callable(PACING.inputs))
        held = {n: tt.plans.holds('intermediate', n) for n in names if tt.plans.holds('intermediate', n) is not None}
        w = tt.parallel.waits_for(names, names, lambda n: PACING.DEPENDS if n == 'pacing' else [], held, {})
        for need in ('suites', 'build', 'pack'):   # after the suites barrier and its DEPENDS
            self.assertIn(need, w['pacing'], need)
        self.assertIn('pacing', w['tierreport'])


class Stage(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp(prefix='pacing5533-stage-'))
        self.old = dict(os.environ)
        (self.tmp / 'tb.py').write_text(FAKE_TB)
        (self.tmp / 'inst.py').write_text(FAKE_INSTALLER)
        self.state = self.tmp / 'tbstate.json'
        save = self.tmp / 'C5522-LARGE-T200.Civ5Save'
        save.write_bytes(b'save bytes')
        for d in ('native', 'assets'):
            (self.tmp / d).mkdir()
        self.work = self.tmp / 'work'
        (self.work / 'inputs' / 'player-x86').mkdir(parents=True)
        (self.work / 'inputs' / 'player-x86' / 'CvGameCore_Expansion2.dll').write_bytes(b'vp dll')
        for k in list(os.environ):
            if k.startswith(('C5_RELEASE_PACING_', 'FAKE_TB_')):
                os.environ.pop(k)
        os.environ.update(FAKE_TB_STATE=str(self.state), FAKE_TB_JOB=str(self.job()),
                          C5_RELEASE_PACING_SAVE_FILE=str(save),
                          C5_RELEASE_PACING_SAVE_SHA256=hashlib.sha256(b'save bytes').hexdigest(),
                          C5_RELEASE_PACING_ASSETS=str(self.tmp / 'assets'), C5_HARNESS_BIN=str(self.tmp / 'native'))
        b = self.tmp / 'build'
        (b / 'bin').mkdir(parents=True)
        (b / 'bin' / 'CvGameCore_Expansion2.dll').write_bytes(b'x64')
        (b / 'bin' / 'VP64Server.exe').write_bytes(b'server')
        (b / 'proxy.dll').write_bytes(b'proxy')
        (b / 'composite.dll').write_bytes(b'composite')
        self.build = {'x64_bin': str(b / 'bin'), 'proxy_dll': str(b / 'proxy.dll'),
                      'composite_dll': str(b / 'composite.dll'), 'x64_hashes': {}, 'composite_sha256': 'c'}

    def tearDown(self):
        os.environ.clear()
        os.environ.update(self.old)
        shutil.rmtree(self.tmp, ignore_errors=True)

    def job(self, name='fixture', **kw):
        return PF.make_job(str(self.tmp / name), **kw)

    def ctx(self, tag='Release-5.5.1', tier='intermediate', major=None):
        t = self
        tools = {'tb': [sys.executable, '-I', str(self.tmp / 'tb.py')],
                 'build_installer': [sys.executable, '-I', str(self.tmp / 'inst.py')]}

        class D:
            pass
        d = D()
        d.tools = tools

        class C:
            who, stage = 'w3-0686', 'pacing'
            config = {'tier': tier, **({'major_civs': major} if major else {})}
            desc = type('Desc', (), {'tag': tag})()
            _d = d
            said, partials = [], {}
            work = t.work

            def __init__(self):
                self.tag = tag

            def outputs(self, n):
                return dict(t.build)

            def outputs_if_ok(self, n):
                return {'build': dict(t.build)}.get(n)

            def tool(self, n):
                return list(tools[n])

            def say(self, *a):
                self.said.append(' '.join(str(x) for x in a))

            def check_stop(self):
                pass

            def partial(self, **o):
                self.partials.update(o)

            def previous_outputs(self):
                return {}

            def dir(self, *p):
                q = t.work.joinpath(*p)
                q.mkdir(parents=True, exist_ok=True)
                return q

            def run(self, cmd, *, name=None, heavy=True, **kw):
                import time as _t
                t0 = _t.time()
                p = subprocess.run([str(c) for c in cmd], capture_output=True, text=True)
                lg = t.tmp / f'{name}.log'
                lg.write_text(p.stdout + p.stderr)
                return tr.RunResult(p.returncode, lg, _t.time() - t0, p.stdout + p.stderr)
        return C()

    def calls(self):
        return json.loads(self.state.read_text())['calls'] if self.state.is_file() else []

    def test_pass_one_job_the_h_arm_a_record_and_the_report(self):
        res = PACING.run(self.ctx())
        self.assertEqual(res.status, 'ok', res.what)
        self.assertEqual(res.outputs['verdict'], 'PASS')
        subs = [c for c in self.calls() if 'submit' in c]
        self.assertEqual(len(subs), 1)
        s = subs[0]
        self.assertIn('--headed', s)
        self.assertIn('--quiet', s)
        cmd = s[s.index('--') + 1:]
        self.assertEqual(cmd[:2], ['%TESTBED_PYTHON%', 'perf/evidence/0686/c1/job5522.py'])
        self.assertEqual(cmd[cmd.index('--order') + 1], 'h')
        self.assertEqual(cmd[cmd.index('--instance') + 1], 'tb1-551')
        self.assertEqual(cmd[cmd.index('--save') + 1], 'C5522-LARGE-T200')
        for flag in ('--csv', '--jump'):
            self.assertIn(flag, cmd)
        files = [s[i + 1] for i, x in enumerate(s) if x == '--file']
        self.assertTrue(any(f.endswith('=inst/installer.exe') and 'VP64-test.exe' in f for f in files), files)
        self.assertTrue(any(f.endswith('=inst/player/CvGameCore_Expansion2.dll') for f in files), files)
        self.assertTrue(any(f.endswith('=saves0867/C5522-LARGE-T200.Civ5Save') for f in files), files)
        self.assertTrue(res.outputs['run_id'])
        rec = json.loads((Path(res.outputs['record']) / 'run.json').read_text(encoding='utf-8'))
        self.assertEqual(sorted(rec['build']['binaries']), ['compositor', 'dll', 'installer', 'proxy', 'server'])
        self.assertEqual(len(rec['metrics']), 6)
        md = Path(res.outputs['report']).read_text(encoding='utf-8')
        self.assertIn('# pacing: PASS', md)

    def test_a_freeze_fails_the_stage(self):
        os.environ['FAKE_TB_JOB'] = self.job('frz', freeze_at=('drag', 7))
        res = PACING.run(self.ctx())
        self.assertEqual(res.status, 'failed')
        self.assertIn('pacing: FAIL: 1 freeze(s) over 50 ms', res.what)

    def test_f5_below_1_fails_the_stage(self):
        os.environ['FAKE_TB_JOB'] = self.job('old', older_at=('auto', 1))
        res = PACING.run(self.ctx())
        self.assertEqual(res.status, 'failed')
        self.assertIn('F5 below 1.000', res.what)

    def test_a_fetched_job_that_cannot_be_read_fails_not_judged(self):
        os.environ['FAKE_TB_JOB'] = self.job('nolk', drop=('shell_composite.lockstep.csv',))
        res = PACING.run(self.ctx())
        self.assertEqual(res.status, 'failed')
        self.assertIn('NOT JUDGED', res.what)
        self.assertIn('no lockstep record', res.what)

    def test_a_job_that_ended_failed_fails(self):
        os.environ['FAKE_TB_STATE0'] = 'failed'
        res = PACING.run(self.ctx())
        self.assertEqual(res.status, 'failed')
        self.assertIn("ended 'failed' (not done)", res.what)

    def test_a_refusing_testbed_fails_blocked(self):
        os.environ['FAKE_TB_DOWN'] = '1'
        res = PACING.run(self.ctx())
        self.assertEqual(res.status, 'failed')
        self.assertIn('BLOCKED: tb.py submit', res.what)

    def test_a_job_never_started_is_cancelled_and_fails_blocked(self):
        os.environ.update(FAKE_TB_STATE0='queued', C5_RELEASE_PACING_QUEUE_MIN='0')
        res = PACING.run(self.ctx())
        self.assertEqual(res.status, 'failed')
        self.assertIn('was not started by laptop within 0 min', res.what)
        self.assertTrue(any('cancel' in c for c in self.calls()))

    def test_a_save_that_is_not_the_expected_one_fails_before_any_job(self):
        os.environ['C5_RELEASE_PACING_SAVE_SHA256'] = 'b' * 64
        res = PACING.run(self.ctx())
        self.assertEqual(res.status, 'failed')
        self.assertIn('is not the expected one', res.what)
        self.assertEqual([c for c in self.calls() if 'submit' in c], [])

    def test_a_missing_player_dll_fails_before_any_job(self):
        (self.work / 'inputs' / 'player-x86' / 'CvGameCore_Expansion2.dll').unlink()
        res = PACING.run(self.ctx())
        self.assertEqual(res.status, 'failed')
        self.assertIn('the player DLL is missing', res.what)
        self.assertEqual(self.calls(), [])

    def test_a_548_take_is_skipped_not_failed(self):
        res = PACING.run(self.ctx(tag='Release-5.4.8'))
        self.assertEqual(res.status, 'skipped')
        self.assertIn('VP 5.4.8', res.what)
        self.assertEqual(self.calls(), [])

    def test_a_43_civ_take_is_skipped_not_failed(self):
        res = PACING.run(self.ctx(major=43))
        self.assertEqual(res.status, 'skipped')
        self.assertIn('43 major civilizations', res.what)

    def test_the_hotfix_tier_is_skipped(self):
        res = PACING.run(self.ctx(tier='hotfix'))
        self.assertEqual(res.status, 'skipped')
        self.assertIn('not in the hotfix tier', res.what)

    def test_the_kit_names_the_save_by_path_and_hash(self):
        p, h, why = PACING.kit_save(str(REPO / 'tools' / 'hi' / 'kit' / 'kit-55.json'), 'era-medieval')
        self.assertIsNone(why)
        self.assertTrue(p.endswith('HI-KIT-MEDIEVAL-LARGE-55-T200.Civ5Save'))
        self.assertEqual(h, '699e9bde711724905d9439a56350f30899a08a5e83aee974196502b5cc66332c')
        p, h, why = PACING.kit_save(str(REPO / 'tools' / 'hi' / 'kit' / 'kit-55.json'), 'no-such')
        self.assertIsNone(p)
        self.assertIn('names no save', why)


if __name__ == '__main__':
    unittest.main()
