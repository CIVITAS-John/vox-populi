"""Offline test of the background autosave (ticket 5641, R1 and its worker): proxy/src/proxy_bgsave.cpp in a test DLL,
driven by a stand-in EXE (bgsave_host.cpp) that writes saves as the EXE does through its own import slots
(zlib1.dll 1.2.3 built here from the locked tarball, KERNEL32, MSVCR90), and the server's worker verb
(server/src/srv_save_repack.h) in civ5save.exe. No game, no server, no instance; every process on a hidden desktop
(COMMON rule 14). Own code, GPL-3.0-or-later, impl-5641, 2026-12-16.

    python -I -X utf8 proxy/tests/bgsave/test_bgsave.py --scratch <new dir> [--save SAVE ...] [--corpus DIR ...]
                                                         [--no-asan] [-v]

--save: the saves the scenarios write (default: keep/vp55-saves REL55-TINY_0008 and MPK55-STD-T0019; read only).
--corpus: folders for the worker's stored corpus (every *.Civ5Save below, read in place, never written; default
keep/vp55-saves). Project test saves only: never the owner's.

Parts:
 1. builds: civ5save.exe (x64, clang-cl /O2, the server's own flags), zlib1.dll (x86, zlib 1.2.3), bgsave_test.dll
    (x86, the proxy's toolchain: clang-cl -m32, VC9 headers, /MT) and bgsave_host.exe (x86, /MD = MSVCR90.dll, embedded
    VC90 CRT manifest).
 2. the worker (srv_save_repack.h): the probe; the stored corpus (make-stored, then the worker's repack, equal to the
    original byte for byte); the verb on inherited handles; every refusal path with its exit code and an untouched
    output (a level-6 save, a truncated stored save, a stored block with a wrong length, a non-empty output, the same
    file twice, a bad handle, wrong arguments).
 3. the proxy module in the stand-in EXE: the simulated writer equals the original (stock arm, the harness's own check);
    a post-turn save in the scope ends byte-identical to the original after the job; the stored form is really written
    first (hold mode keeps it: a valid stored save the worker turns into the original); two saves back to back (the
    second while the first's job runs: written as stock, equal); a read and an _wfopen of the file while its job runs
    (each waits, then reads the final bytes); a delete and a move of it while its job runs (each waits, then acts on
    the final file; no temporary left); the session's end during a job (Uninstall waits, published) and past the drain
    (cancelled, the stored file stays and is valid); the wait bound (an EXE read that waits too long cancels the job:
    stored stays); a quit (ExitProcess) and a crash (TerminateProcess) during a job: the stored file stays valid, the
    worker is ended with the job object, and the next session removes the orphaned temporary file; the ModdedSaves
    folder; a file outside the pattern is not touched (stock level); the refusals of Configure (a worker without the
    verb, a missing worker, an image without the zlib import, the key off).
    Ticket 5765, the option watches its own writes (a writer slowed on purpose, no slow drive needed): one stored save
    whose file calls took longer than it can gain sends the session's later saves the stock way, with one log line and a
    counter; the slow save itself is still finished; many small waits add up, a slow close counts; a slow create, the
    game's own work between the writes, a slow stock save, a fast session and a key that is off change nothing; the
    limit grows with the save; the next session starts fresh.
 4. ASan (COMMON rule 9): the worker (civ5save.exe, MSVC /fsanitize=address x64) on the corpus and the refusals; a canary
    first. The proxy module's ASan run is NOT made (an x86 ASan DLL inside a VC9 /MD host is not a supported mix); its
    code runs under the clang build only (said in the summary).
Exit 0 when every check passes. Outputs only under --scratch.
"""
import argparse
import hashlib
import msvcrt
import os
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
sys.path.insert(0, str(REPO / 'proxy' / 'tools'))
sys.path.insert(0, str(REPO / 'server' / 'tests' / 'remote'))
import test_proxy_rt as rt  # noqa: E402  (toolchain, hidden desktops, OnDesktop, vcvars_env)
import civ5save_bundle  # noqa: E402

SRC = REPO / 'proxy' / 'src'
SRV = REPO / 'server' / 'src'
KEEP = Path('C:/c5-64bit-work/keep/vp55-saves')
DEFAULT_SAVES = [KEEP / 'REL55-TINY_0008.Civ5Save', KEEP / 'MPK55-STD-T0019.Civ5Save']
RESULTS = []
VERBOSE = False
DESKS = {}
NOWIN = 0x08000000


def check(name, ok, detail=''):
    RESULTS.append((name, bool(ok)))
    print(('ok   ' if ok else 'FAIL ') + name + (('  [' + str(detail)[-2500:] + ']') if (detail and (VERBOSE or not ok)) else ''))
    return ok


def sha(p):
    return hashlib.sha256(Path(p).read_bytes()).hexdigest()


def desk():
    return DESKS.setdefault('d', rt.desktops.HiddenDesktop('C5T5641'))


def run_on_desk(argv, out, cwd, env=None, timeout=180):
    e = dict(env) if env is not None else dict(os.environ)
    p = rt.OnDesktop(desk().name, [str(a) for a in argv], e, out, cwd=cwd)
    rc = p.wait(timeout)
    return rc, p.text()


# ---------------------------------------------------------------------------------------------------------- builds
def build_worker(s, kind='clang'):
    """civ5save.exe with the worker verb (x64). kind clang (as the server) or asan (MSVC /fsanitize=address /MT)."""
    d = s / ('worker-' + kind)
    d.mkdir(parents=True, exist_ok=True)
    env = rt.vcvars_env('x64')
    if env is None:
        check('worker (%s): vcvarsall x64' % kind, False)
        return None
    exe = d / 'civ5save.exe'
    if kind == 'clang':
        objs = civ5save_bundle.objects('clang', rt.tc.CLANG, env, s)
        zsrc = civ5save_bundle.zlib_source(s)
        cmd = [rt.tc.CLANG, '-m64', '/nologo', '/MD', '/O2', '/EHsc', '/std:c++14', '/W3', '/WX', '/D_CRT_SECURE_NO_WARNINGS',
               '/I' + str(zsrc), '/I' + str(SRV), str(SRV / 'civ5save-tool' / 'civ5save_main.cpp')] + \
              [str(o) for o in objs] + ['/Fe' + str(exe), '-fuse-ld=lld']
    else:
        cl = shutil.which('cl', path=env.get('PATH', env.get('Path', '')))
        if not check('worker (asan): cl.exe found', cl is not None):
            return None
        objs = civ5save_bundle.objects('asan', cl, env, s, crt='/MT')
        zsrc = civ5save_bundle.zlib_source(s)
        cmd = [cl, '/nologo', '/MT', '/Od', '/Oy-', '/Zi', '/EHsc', '/std:c++14', '/W3', '/utf-8', '/fsanitize=address',
               '/D_CRT_SECURE_NO_WARNINGS', '/I' + str(zsrc), '/I' + str(SRV),
               str(SRV / 'civ5save-tool' / 'civ5save_main.cpp')] + [str(o) for o in objs] + \
              ['/Fe' + str(exe), '/Fo' + str(d) + '\\', '/Fd' + str(d / 'civ5save.pdb')]
    cp = subprocess.run(cmd, cwd=str(d), env=env, capture_output=True, text=True, errors='replace', creationflags=NOWIN)
    check('worker (%s): civ5save.exe built (srv_save_repack.h, /W3 /WX for clang)' % kind, cp.returncode == 0 and exe.exists(),
          (cp.stdout + cp.stderr)[-3000:])
    if kind == 'asan':
        WORKER_ENV[str(exe)] = env
    return exe if exe.exists() else None


def build_x86(s, src):
    """zlib1.dll, bgsave_test.dll, bgsave_host.exe (the proxy's toolchain)."""
    d = s / 'x86'
    d.mkdir(parents=True, exist_ok=True)
    zsrc = civ5save_bundle.zlib_source(s)
    zc = [str(zsrc / (n + '.c')) for n in civ5save_bundle.ZLIB_C]
    # compile, then link the DLL with lld-link (clang-cl /LD with lld pulled the EXE's CRT start-up in as well)
    cp = rt.tc.run_in_env('x86', [rt.tc.CLANG, '-m32', '/c', '/MD', '/O2', '/W0', '/TC', '/D_CRT_SECURE_NO_WARNINGS',
                                  '/D_CRT_NONSTDC_NO_DEPRECATE', '/I' + str(zsrc)] + zc, cwd=str(d))
    if cp.returncode == 0:
        cp = rt.tc.run_in_env('x86', [rt.tc.LLD_LINK, '/nologo', '/DLL', '/MACHINE:X86', '/OUT:zlib1.dll',
                                      '/DEF:' + str(HERE / 'zlib1.def')] + [n + '.obj' for n in civ5save_bundle.ZLIB_C],
                              cwd=str(d))
    if not check('x86: zlib1.dll (zlib 1.2.3, clang-cl -m32)', cp.returncode == 0 and (d / 'zlib1.dll').exists() and
                 (d / 'zlib1.lib').exists(), (cp.stdout + cp.stderr)[-3000:]):
        return None
    cp = rt.tc.run_in_env('x86', [rt.tc.CLANG, '-m32', '/c', '/MD', '/O2', '/EHsc', '/W3', '/D_CRT_SECURE_NO_WARNINGS',
                                  '/I' + str(src), str(src / 'proxy_bgsave.cpp'), str(HERE / 'bgsave_dll.cpp')], cwd=str(d))
    out = cp.stdout + cp.stderr
    if cp.returncode == 0:
        cp = rt.tc.run_in_env('x86', [rt.tc.LLD_LINK, '/nologo', '/DLL', '/MACHINE:X86', '/OUT:bgsave_test.dll',
                                      'proxy_bgsave.obj', 'bgsave_dll.obj', 'kernel32.lib'], cwd=str(d))
        out += cp.stdout + cp.stderr
    if not check('x86: bgsave_test.dll (proxy_bgsave.cpp; clang-cl -m32, VC9 headers, /MD as the proxy, /W3)',
                 cp.returncode == 0 and (d / 'bgsave_test.dll').exists(), out[-3000:]):
        return None
    warn = [ln for ln in out.splitlines() if 'proxy_bgsave' in ln and 'warning' in ln]
    check('x86: no warning in proxy_bgsave.cpp or .h', not warn, '\n'.join(warn))
    cp = rt.tc.run_in_env('x86', [rt.tc.CLANG, '-m32', '/MD', '/O2', '/EHsc', '/W3', '-fuse-ld=lld', '/D_CRT_SECURE_NO_WARNINGS',
                                  '/I' + str(zsrc), str(HERE / 'bgsave_host.cpp'), '/Febgsave_host.exe', 'zlib1.lib',
                                  '/link', '/MANIFEST:EMBED'], cwd=str(d))
    if not check('x86: bgsave_host.exe (/MD = MSVCR90, zlib1.dll import)', cp.returncode == 0 and (d / 'bgsave_host.exe').exists(),
                 (cp.stdout + cp.stderr)[-3000:]):
        return None
    return d


# ---------------------------------------------------------------------------------------------------------- the worker
WORKER_ENV = {}   # exe -> environment (the ASan build needs the vcvars PATH for its runtime DLL)


def run_worker(exe, args, out):
    cp = subprocess.run([str(exe)] + [str(a) for a in args], capture_output=True, text=True, errors='replace',
                        creationflags=NOWIN, timeout=600, stdin=subprocess.DEVNULL, env=WORKER_ENV.get(str(exe)))
    Path(out).write_text(cp.stdout + cp.stderr, encoding='utf-8')
    return cp.returncode, cp.stdout + cp.stderr


def verb_on_handles(exe, src, dst, mode_dst='wb', extra=None):
    """exe --stored-save-repack <in> <out> with the two handles inherited (as the proxy passes them)."""
    fi = open(src, 'rb')
    fo = open(dst, mode_dst)
    try:
        hi, ho = msvcrt.get_osfhandle(fi.fileno()), msvcrt.get_osfhandle(fo.fileno())
        os.set_handle_inheritable(hi, True)
        os.set_handle_inheritable(ho, True)
        si = subprocess.STARTUPINFO()
        si.lpAttributeList = {'handle_list': [hi, ho]}
        args = [str(exe), '--stored-save-repack', str(hi), str(ho)] if extra is None else [str(exe)] + extra(hi, ho)
        cp = subprocess.run(args, startupinfo=si, close_fds=True, capture_output=True, text=True, errors='replace',
                            creationflags=NOWIN, timeout=300, stdin=subprocess.DEVNULL, env=WORKER_ENV.get(str(exe)))
        return cp.returncode
    finally:
        fi.close()
        fo.close()


def test_worker(s, exe, corpus, label):
    d = s / ('w-' + label)
    d.mkdir(parents=True, exist_ok=True)
    rc, out = run_worker(exe, ['--stored-save-repack', '--probe'], d / 'probe.out')
    check('%s: --stored-save-repack --probe exits 0' % label, rc == 0, out)
    rc, out = run_worker(exe, ['stored-corpus', '--json', d / 'stored-corpus.json'] + list(corpus), d / 'stored-corpus.out')
    m = re.search(r'files (\d+), identical (\d+), different (\d+), errors (\d+)', out)
    check('%s: stored corpus: every save made stored and repacked by the worker equals the original (%s)' %
          (label, m.group(0) if m else 'no summary'),
          rc == 0 and m and int(m.group(1)) > 0 and m.group(1) == m.group(2), out[-3000:])
    save = DEFAULT_SAVES[0]
    stored = d / 'stored.Civ5Save'
    rc, out = run_worker(exe, ['make-stored', save, stored], d / 'make.out')
    if not check('%s: make-stored (a level-0 save of the game form)' % label,
                 rc == 0 and stored.exists() and stored.stat().st_size > save.stat().st_size, out):
        return
    rep = d / 'repacked.Civ5Save'
    rc = verb_on_handles(exe, stored, rep)
    check('%s: the verb on inherited handles: exit 0, output equal to the original save' % label,
          rc == 0 and rep.exists() and sha(rep) == sha(save), 'exit %s' % rc)
    # refusals: exit code and an untouched (empty) output
    cases = []
    lvl6 = d / 'level6.Civ5Save'
    shutil.copyfile(save, lvl6)
    cases.append(('a level-6 save (not stored)', lvl6, 3))
    trunc = d / 'truncated.Civ5Save'
    b = stored.read_bytes()
    trunc.write_bytes(b[:len(b) - 1000])
    cases.append(('a truncated stored save', trunc, 3))
    bad = d / 'badblock.Civ5Save'
    bb = bytearray(b)
    # the first stored block's LEN (after the prefix: u32 2, u32 piece length, 78 01, the block header byte 00)
    m = re.search(rb'\x02\x00\x00\x00....\x78\x01\x00', b, re.S)
    if m:
        bb[m.end()] ^= 0x01
    bad.write_bytes(bytes(bb))
    cases.append(('a stored block with a wrong length', bad, 3))
    mid = d / 'midflush.Civ5Save'
    rc, out = run_worker(exe, ['make-stored', save, mid, '--mid-flush'], d / 'midflush-make.out')
    if check('%s: make-stored --mid-flush (a stored save with a flush inside its stream)' % label, rc == 0 and mid.exists(), out):
        cases.append(('a stored save with a flush inside its stream (review 5641 (3))', mid, 3))
    for what, src, code in cases:
        o = d / ('out-' + src.stem)
        rc = verb_on_handles(exe, src, o)
        check('%s: refused (exit %d), output left empty: %s' % (label, code, what), rc == code and o.stat().st_size == 0,
              'exit %s, output %d bytes' % (rc, o.stat().st_size))
    o = d / 'nonempty.out'
    o.write_bytes(b'x' * 10)
    rc = verb_on_handles(exe, stored, o, mode_dst='ab')
    check('%s: refused (exit 2): the output is not empty; it keeps its 10 bytes' % label, rc == 2 and o.stat().st_size == 10,
          'exit %s, %d bytes' % (rc, o.stat().st_size))
    o = d / 'same.out'
    rc = verb_on_handles(exe, stored, o, extra=lambda hi, ho: ['--stored-save-repack', str(hi), str(hi)])
    check('%s: refused (exit 2): input and output are one file' % label, rc == 2, 'exit %s' % rc)
    for what, args in (('a handle that is not a number', ['--stored-save-repack', 'x12', '16']),
                       ('a handle value of 0', ['--stored-save-repack', '0', '16']),
                       ('handles that are not open', ['--stored-save-repack', '4000', '4004']),
                       ('one argument too few', ['--stored-save-repack', '16'])):
        rc, out = run_worker(exe, args, d / 'neg.out')
        check('%s: refused (exit 2): %s' % (label, what), rc == 2, 'exit %s: %s' % (rc, out[-300:]))
    rc, out = run_worker(exe, ['stored-repack', save, d / 'x.out'], d / 'srn.out')
    check('%s: stored-repack of a level-6 save is refused (exit 3) and writes nothing' % label,
          rc == 3 and not (d / 'x.out').exists(), 'exit %s: %s' % (rc, out[-300:]))
    if 'asan' in label:
        check('%s: no AddressSanitizer report in any run' % label,
              not any('AddressSanitizer' in p.read_text(errors='replace') for p in d.glob('*.out')))


# ---------------------------------------------------------------------------------------------------------- the module
class Host:
    def __init__(self, s, x86, worker):
        self.s, self.x86, self.worker = s, x86, worker
        self.n = 0

    def run(self, steps, folders, key=1, wait_ms=15000, delay_ms=0, worker=None, label='', timeout=180, option=None, var=None):
        self.n += 1
        env = dict(os.environ)
        env.pop('VP64_BACKGROUND_AUTOSAVE_TEST_DELAY_MS', None)
        env.pop('VP64_BACKGROUND_AUTOSAVE', None)
        if var is not None:
            env['VP64_BACKGROUND_AUTOSAVE'] = var
        if delay_ms:
            env['VP64_BACKGROUND_AUTOSAVE_TEST_DELAY_MS'] = str(delay_ms)
        argv = [self.x86 / 'bgsave_host.exe', '--dll', self.x86 / 'bgsave_test.dll', '--worker', worker or self.worker,
                '--key', str(key), '--wait-ms', str(wait_ms)]
        if option is not None:
            argv += ['--option', str(option)]
        for f in folders:
            argv += ['--folder', str(f)]   # no trailing backslash: it would escape the closing quote
        argv += steps
        out = self.s / ('host-%02d-%s.out' % (self.n, label or 'run'))
        rc, text = run_on_desk(argv, out, self.x86, env, timeout)
        if VERBOSE:
            print('\n'.join('    ' + ln for ln in text.splitlines()))
        return rc, text


def counters(text):
    m = None
    for m in re.finditer(r'counters (scopes=.*)', text):
        pass
    if not m:
        return {}
    return dict(kv.split('=', 1) for kv in m.group(1).split(' last=')[0].split())


def step_ms(text, step):
    m = re.search(r'step %s: .*?after (\d+) ms' % step, text)
    return int(m.group(1)) if m else -1


def test_module(s, x86, worker, saves, worker_exe_for_stored):
    root = s / 'mygames'
    auto = root / 'Saves' / 'single' / 'auto'
    modded = root / 'ModdedSaves' / 'single' / 'auto'
    for f in (auto, modded):
        f.mkdir(parents=True, exist_ok=True)
    folders = [auto, modded]
    parts = []
    for i, sv in enumerate(saves):
        base = s / 'parts' / ('s%d' % i)
        base.parent.mkdir(parents=True, exist_ok=True)
        rc, out = run_worker(worker_exe_for_stored, ['unpack', sv, base], s / 'unpack.out')
        if not check('inputs: %s unpacked' % sv.name, rc == 0, out):
            return
        parts.append((sv, '%s.header.bin|%s.pregame.bin|%s.body.bin' % (base, base, base)))
    h = Host(s, x86, worker)
    sv0, p0 = parts[0]

    def P(name, folder=auto):
        return folder / name

    # ticket 5645: [Performance] BackgroundAutosave, and a test's variable wins over it in both directions
    for option, var, on in ((0, None, False), (1, None, True), (1, '0', False), (0, '1', True), (0, 'on', True), (1, 'x', False)):
        rc, t = h.run(['configure' if on else 'configure-fail', 'counters'], folders, key=-1, option=option, var=var, label='option')
        check('option %d, variable %s: %s' % (option, var, 'on' if on else 'off'),
              rc == 0 and ('step configure: ON' if on else 'step configure-fail: OFF') in t, t[-800:])

    # 0. the harness's own writer equals the original (stock, no scope, key off)
    rc, t = h.run(['configure-fail', 'stock|%s|AutoSave_Post_0001 X.Civ5Save|%s' % (auto, p0)], folders, key=0, label='stock')
    check('stock arm: key off: Configure refuses, the stand-in writes the original save byte for byte',
          rc == 0 and 'step configure-fail: OFF' in t and sha(P('AutoSave_Post_0001 X.Civ5Save')) == sha(sv0), t[-1500:])
    for sv, p in parts[1:]:
        rc, t = h.run(['stock|%s|AutoSave_Post_0002 X.Civ5Save|%s' % (auto, p)], folders, key=0, label='stock2')
        check('stock arm: %s written byte for byte' % sv.name, rc == 0 and sha(P('AutoSave_Post_0002 X.Civ5Save')) == sha(sv), t[-800:])

    # 1. a post-turn save in the scope: stored first, published, equal to the original; per save
    for k, (sv, p) in enumerate(parts):
        name = 'AutoSave_Post_%04d AD-1900.Civ5Save' % (10 + k)
        rc, t = h.run(['configure', 'save|%s|%s|%s' % (auto, name, p), 'idle|60000', 'counters'], folders, label='save%d' % k)
        c = counters(t)
        check('save %s: Configure on; stored %s, published %s; the final file equals the original byte for byte' %
              (sv.name, c.get('stored'), c.get('published')),
              rc == 0 and 'step configure: ON' in t and c.get('stored') == '1' and c.get('published') == '1' and
              sha(P(name)) == sha(sv), t[-2000:])
        check('save %s: no temporary file left' % sv.name, not list(auto.glob('~vp64bg-*')), [x.name for x in auto.glob('*')])

    # 2. hold mode: the stored form stays and is a valid save that the worker turns into the original
    name = 'AutoSave_Post_0020 AD-1910.Civ5Save'
    rc, t = h.run(['configure', 'save|%s|%s|%s' % (auto, name, p0), 'counters'], folders, key=2, label='hold')
    rep = s / 'hold-repacked.Civ5Save'
    rc2, out = run_worker(worker_exe_for_stored, ['stored-repack', P(name), rep], s / 'hold.out')
    check('hold: the file stays stored (larger than the original), and the worker turns it into the original',
          rc == 0 and P(name).stat().st_size > sv0.stat().st_size and rc2 == 0 and sha(rep) == sha(sv0), t[-1500:] + out)

    # 3. two saves back to back: the second while the first's job runs is written as stock
    a, b = 'AutoSave_Post_0030 AD-1920.Civ5Save', 'AutoSave_Post_0031 AD-1921.Civ5Save'
    rc, t = h.run(['configure', 'save|%s|%s|%s' % (auto, a, p0), 'save|%s|%s|%s' % (auto, b, p0), 'idle|60000', 'counters'],
                  folders, delay_ms=2500, label='backtoback')
    c = counters(t)
    check('back to back: busy 1 (the second save as stock), published 1, both files equal the original',
          rc == 0 and c.get('busy') == '1' and c.get('published') == '1' and sha(P(a)) == sha(sv0) and sha(P(b)) == sha(sv0),
          t[-2000:])

    # 4. a read and an _wfopen while the job runs: each waits, then reads the final bytes
    for how in ('read', 'fopen'):
        name = 'AutoSave_Post_004%d AD-1930.Civ5Save' % (0 if how == 'read' else 1)
        rc, t = h.run(['configure', 'save|%s|%s|%s' % (auto, name, p0), '%s|%s|%s' % (how, P(name), sv0), 'counters'],
                      folders, delay_ms=2500, label='load-' + how)
        c = counters(t)
        ms = step_ms(t, how)
        check('load during compression (%s): the call waited (%d ms, at least 1500), then read the final file, EQUAL to the '
              'original; waits %s' % (how, ms, c.get('waits')),
              rc == 0 and ms >= 1500 and 'EQUAL to the expected' in t and c.get('waits') == '1' and c.get('published') == '1',
              t[-2000:])

    # 5. a delete and a move (the EXE's rotation) while the job runs: each waits for the job, then acts; nothing left over
    name = 'AutoSave_Post_0050 AD-1940.Civ5Save'
    rc, t = h.run(['configure', 'save|%s|%s|%s' % (auto, name, p0), 'delete|%s' % P(name), 'idle|60000', 'counters'],
                  folders, delay_ms=2500, label='delete')
    c = counters(t)
    check('delete during compression: waited (%d ms), deleted; published before it; no file and no temporary left' %
          step_ms(t, 'delete'),
          rc == 0 and 'step delete: 1' in t and step_ms(t, 'delete') >= 1500 and not P(name).exists() and
          not list(auto.glob('~vp64bg-*')) and c.get('published') == '1', t[-2000:])
    name, moved = 'AutoSave_Post_0051 AD-1941.Civ5Save', 'AutoSave_Post_0051 moved.Civ5Save'
    rc, t = h.run(['configure', 'save|%s|%s|%s' % (auto, name, p0), 'movew|%s|%s' % (P(name), P(moved)), 'idle|60000',
                   'counters'], folders, delay_ms=2500, label='move')
    check('move during compression: waited (%d ms), moved the final file (EQUAL to the original)' % step_ms(t, 'movew'),
          rc == 0 and 'step movew: 1' in t and step_ms(t, 'movew') >= 1500 and not P(name).exists() and
          P(moved).exists() and sha(P(moved)) == sha(sv0), t[-2000:])

    # 6. the session's end: Uninstall waits for the job; past the drain the job is cancelled and the stored file stays
    name = 'AutoSave_Post_0060 AD-1950.Civ5Save'
    rc, t = h.run(['configure', 'save|%s|%s|%s' % (auto, name, p0), 'uninstall|10000', 'counters'], folders, delay_ms=2000,
                  label='drain')
    check('session end during a job: Uninstall waited, the job published, the slots went back; equal to the original',
          rc == 0 and 'waited for the running job' in t and 'slot(s) given back' in t and sha(P(name)) == sha(sv0), t[-2000:])
    name = 'AutoSave_Post_0061 AD-1951.Civ5Save'
    rc, t = h.run(['configure', 'save|%s|%s|%s' % (auto, name, p0), 'uninstall|800', 'counters'], folders, delay_ms=6000,
                  label='drain-cancel')
    rep = s / 'cancel-repacked.Civ5Save'
    rc2, out = run_worker(worker_exe_for_stored, ['stored-repack', P(name), rep], s / 'cancel.out')
    check('session end past the drain: cancelled, the stored file stays (valid: the worker turns it into the original), '
          'no temporary left',
          rc == 0 and 'cancelled' in t and rc2 == 0 and sha(rep) == sha(sv0) and not list(auto.glob('~vp64bg-*')), t[-2000:])

    # 7. the wait bound: an EXE read that waits longer cancels the job; the read gets the stored file
    name = 'AutoSave_Post_0070 AD-1960.Civ5Save'
    stored0 = s / 'stored0.Civ5Save'
    run_worker(worker_exe_for_stored, ['make-stored', sv0, stored0], s / 'mk0.out')
    rc, t = h.run(['configure', 'save|%s|%s|%s' % (auto, name, p0), 'read|%s|%s' % (P(name), stored0), 'idle|60000',
                   'counters'], folders, delay_ms=6000, wait_ms=1000, label='waitbound')
    c = counters(t)
    rep = s / 'wb-repacked.Civ5Save'
    rc2, out = run_worker(worker_exe_for_stored, ['stored-repack', P(name), rep], s / 'wb.out')
    check('wait bound: the read waited about 1 s, the job was cancelled (waitTimeouts %s, cancelled %s), the file stays '
          'stored and valid' % (c.get('waitTimeouts'), c.get('cancelled')),
          rc == 0 and c.get('waitTimeouts') == '1' and c.get('cancelled') == '1' and rc2 == 0 and sha(rep) == sha(sv0) and
          900 <= step_ms(t, 'read') < 4000, t[-2000:])

    # 8. a quit and a crash during a job: the stored file stays valid, the worker is ended, the next session sweeps
    for how in ('exit', 'crash'):
        name = 'AutoSave_Post_008%d AD-1970.Civ5Save' % (0 if how == 'exit' else 1)
        rc, t = h.run(['configure', 'save|%s|%s|%s' % (auto, name, p0), 'sleep|500', how], folders, delay_ms=6000,
                      label='quit-' + how)
        time.sleep(1.0)
        temps = list(auto.glob('~vp64bg-*'))
        rep = s / ('quit-%s-repacked.Civ5Save' % how)
        rc2, out = run_worker(worker_exe_for_stored, ['stored-repack', P(name), rep], s / ('quit-%s.out' % how))
        alive = subprocess.run(['tasklist', '/FI', 'IMAGENAME eq civ5save.exe', '/FO', 'CSV', '/NH'], capture_output=True,
                               text=True, creationflags=NOWIN).stdout
        mine = [ln for ln in alive.splitlines() if 'civ5save.exe' in ln.lower()]
        check('%s during compression: the file is the stored save (valid: the worker turns it into the original); one '
              'temporary file left; no worker process still running' % how,
              rc2 == 0 and sha(rep) == sha(sv0) and len(temps) == 1 and not mine,
              'host rc %s; temps %s; workers %s; %s' % (rc, temps, mine, t[-1200:]))
        rc, t = h.run(['configure', 'counters'], folders, label='sweep-' + how)
        c = counters(t)
        check('%s: the next session removes the orphaned temporary file (orphans %s)' % (how, c.get('orphans')),
              rc == 0 and c.get('orphans') == '1' and not list(auto.glob('~vp64bg-*')), t[-1500:])

    # 9. the ModdedSaves folder; a name outside the pattern is not touched
    name = 'AutoSave_Post_0090 AD-1980.Civ5Save'
    rc, t = h.run(['configure', 'save|%s|%s|%s' % (modded, name, p0), 'idle|60000', 'counters'], folders, label='modded')
    c = counters(t)
    check('ModdedSaves: published, equal to the original', rc == 0 and c.get('published') == '1' and sha(P(name, modded)) == sha(sv0),
          t[-1500:])
    rc, t = h.run(['configure', 'save|%s|%s|%s' % (auto, 'MySave_0091.Civ5Save', p0), 'idle|60000', 'counters'], folders,
                  label='pattern')
    c = counters(t)
    check('a file outside the pattern (MySave_0091) is written at the game level (stored 0), equal to the original',
          rc == 0 and c.get('stored') == '0' and sha(P('MySave_0091.Civ5Save')) == sha(sv0), t[-1500:])
    rc, t = h.run(['configure', 'save|%s|%s|%s' % (s, 'AutoSave_Post_0092 X.Civ5Save', p0), 'idle|60000', 'counters'], folders,
                  label='folder')
    c = counters(t)
    check('a file in another folder is written at the game level (stored 0)', rc == 0 and c.get('stored') == '0', t[-1500:])

    # 9b. a flush inside the stream (not the EXE's form): the save stays stored, a valid save (review 5641 (3))
    name = 'AutoSave_Post_0094 AD-1990.Civ5Save'
    rc, t = h.run(['configure', 'savemid|%s|%s|%s' % (auto, name, p0), 'idle|60000', 'counters'], folders, label='midflush')
    c = counters(t)
    check('a flush inside the stream: kept stored (stored 1, kept 1, published 0), no job, a file that inflates',
          rc == 0 and c.get('stored') == '1' and c.get('kept') == '1' and c.get('published') == '0' and
          P(name).stat().st_size > sv0.stat().st_size and not list(auto.glob('~vp64bg-*')), t[-1500:])
    rc2, out = run_worker(worker_exe_for_stored, ['unpack', P(name), s / 'midflush-unpacked'], s / 'midflush-unpack.out')
    body0 = s / 'parts' / 's0.body.bin'
    got = s / 'midflush-unpacked.body.bin'
    check('a flush inside the stream: the kept file inflates to the original body (a valid save)',
          rc2 == 0 and got.exists() and sha(got) == sha(body0), out[-800:])

    test_slow_writes(s, h, parts, auto, folders, worker_exe_for_stored)

    # 10. Configure's refusals
    rc, t = h.run(['configure-fail'], folders, worker=x86 / 'bgsave_host.exe', label='noverb')
    check('Configure refuses a worker without the verb (probe exit 1)', rc == 0 and 'OFF' in t and 'does not know' in t, t[-800:])
    rc, t = h.run(['configure-fail'], folders, worker=s / 'missing.exe', label='missing')
    check('Configure refuses a missing worker', rc == 0 and 'OFF' in t and 'missing' in t, t[-800:])
    rc, t = h.run(['configure-self'], folders, label='noimport')
    check('Configure refuses an image without the zlib1.dll import (nothing written)',
          rc == 0 and 'OFF' in t and 'deflateInit_ is not in the image' in t, t[-800:])
    rc, t = h.run(['configure-fail', 'save|%s|%s|%s' % (auto, 'AutoSave_Post_0093 X.Civ5Save', p0), 'counters'], folders, key=0,
                  label='keyoff')
    c = counters(t)
    check('key off: no scope, the save at the game level, equal to the original',
          rc == 0 and c.get('scopes') == '0' and sha(P('AutoSave_Post_0093 X.Civ5Save')) == sha(sv0), t[-800:])


SLOW_LINE = re.compile(r'log: (background autosave: the stored save took (\d+) ms to write to (\S+) \(limit (\d+) ms for '
                       r'(\d+) MB\).*)')
LARGE = KEEP / 'HI-KIT-MEDIEVAL-LARGE-55-T200.Civ5Save'


def test_slow_writes(s, h, parts, auto, folders, worker_exe):
    """Ticket 5765. The limit: 262 ms for a stored file of 29.48 MB, in proportion (115 ms for the Tiny save), at least
    100 ms."""
    sv, p = parts[0]
    seq = [100]

    def run(label, steps, **kw):
        """steps: 'save', 'stock', 'savepause' (each the Tiny save under a new name, then idle), '+save' (no idle), or a
        host step as it is. Returns rc, text, counters, the slow lines, all files equal to the original."""
        argv, names = ['configure'], []
        for st in steps:
            kind = st.lstrip('+')
            if kind in ('save', 'stock', 'savepause'):
                seq[0] += 1
                names.append('AutoSave_Post_%04d AD-2000.Civ5Save' % seq[0])
                argv.append('%s|%s|%s|%s' % (kind, auto, names[-1], p))
                if not st.startswith('+'):
                    argv.append('idle|60000')
            else:
                argv.append(st)
        rc, t = h.run(argv + ['counters'], folders, label='slow-' + label, **kw)
        equal = all((auto / n).exists() and sha(auto / n) == sha(sv) for n in names) and not list(auto.glob('~vp64bg-*'))
        return rc, t, counters(t), SLOW_LINE.findall(t), equal

    cases = [(29480000, 262000, 0, 262), (29480000, 262001, 1, 262), (12977670, 115000, 0, 115), (12977670, 115400, 1, 115),
             (40875642, 363000, 0, 363), (40875642, 364000, 1, 363), (12977670, 200000, 1, 115), (29480000, 200000, 0, 262),
             (76546048, 680000, 0, 680), (76546048, 681000, 1, 680), (11000000, 100000, 0, 100), (11000000, 100001, 1, 100),
             (1000000, 99000, 0, 100), (1000000, 101000, 1, 100), (0, 100000, 0, 100)]
    rc, t = h.run(['limit|%d|%d' % (b, us) for b, us, _, _ in cases], folders, label='slow-rule')
    want = ['step limit: %d bytes %d us slow=%d limit=%d' % x for x in cases]
    check('the rule: just under and just over the limit at 13, 29.5, 41 and 77 MB, 200 ms too slow at 13 MB and not at 29.5, the '
          'floor of 100 ms below 11.3 MB (%d cases)' % len(cases), rc == 0 and all(w in t.splitlines() for w in want), t[-2500:])
    rc, t, c, lines, equal = run('piece', ['slow|piece|400', 'save', 'save', 'save'])
    check('slow write: one stored save took 400 ms: the two later saves go the stock way (stored 1, slowStock 2, busy 0)',
          rc == 0 and c.get('stored') == '1' and c.get('slowStock') == '2' and c.get('busy') == '0', t[-2500:])
    check('slow write: the slow save itself is finished (published 1) and all three files equal the original',
          rc == 0 and c.get('published') == '1' and equal, t[-2500:])
    ok = len(lines) == 1 and 400 <= int(lines[0][1]) < 2000 and lines[0][3] == '115' and lines[0][4] == '13'
    check('slow write: one log line with the time, the limit (115 ms for 13 MB) and the drive letter, no path and no name',
          ok and lines[0][2] == str(auto)[:2] and '\\' not in lines[0][0] and '/' not in lines[0][0] and
          'AutoSave' not in lines[0][0], (lines, t[-2500:]))
    check('slow write: the counters line names it', 'stock because a stored write was slow 2' in t, t[-1500:])
    rc, t, c, lines, equal = run('session', ['slow|piece|400', 'save', 'save', 'uninstall|10000', 'configure', 'save', 'save'])
    check('slow write: the next session starts fresh (stored 3, slowStock 1, one line in all), all files equal the original',
          rc == 0 and c.get('stored') == '3' and c.get('slowStock') == '1' and len(lines) == 1 and equal, t[-2500:])
    rc, t, c, lines, equal = run('each', ['slow|each|2', 'save', 'slow|each|0', 'save'])
    check('slow write: many small waits add up (about 200 writes of 2 ms or more): the second save is stock',
          rc == 0 and c.get('stored') == '1' and c.get('slowStock') == '1' and len(lines) == 1 and equal, t[-2500:])
    rc, t, c, lines, equal = run('close', ['slow|close|400', 'save', 'save'])
    check('slow write: a slow close counts: the second save is stock',
          rc == 0 and c.get('stored') == '1' and c.get('slowStock') == '1' and len(lines) == 1 and equal, t[-2500:])
    rc, t, c, lines, equal = run('notours', ['slow|create|400', 'save', 'savepause', 'save'])
    check('slow write: a slow create (stock has it too) and 600 ms of the game\'s own work between the writes do not count',
          rc == 0 and c.get('stored') == '3' and c.get('slowStock') == '0' and not lines and equal, t[-2500:])
    rc, t, c, lines, equal = run('stock', ['slow|piece|400', 'stock', '+save', 'slow|piece|400', '+save', 'idle|60000', 'save'],
                                 delay_ms=2500)
    check('slow write: a slow save by the stock way never counts (outside a scope, or stock because a job ran: busy 1)',
          rc == 0 and c.get('stored') == '2' and c.get('busy') == '1' and c.get('slowStock') == '0' and not lines and equal,
          t[-2500:])
    rc, t, c, lines, equal = run('fast', ['save'] * 4)
    check('fast session: never switches (stored 4, published 4, slowStock 0, no line); slowest write %s ms of 115' %
          c.get('maxWriteMs'),
          rc == 0 and c.get('stored') == '4' and c.get('published') == '4' and c.get('slowStock') == '0' and not lines and equal and
          0 < int(c.get('maxWriteMs', 0)) < 115, t[-2500:])
    base = s / 'parts' / 'large'
    rc, out = run_worker(worker_exe, ['unpack', LARGE, base], s / 'unpack-large.out')
    large = '%s.header.bin|%s.pregame.bin|%s.body.bin' % (base, base, base)
    argv = ['slow|piece|190', 'save|%s|AutoSave_Post_0190 X.Civ5Save|%s' % (auto, large), 'idle|60000', 'counters',
            'slow|piece|190', 'save', 'save']
    rc2, t, c, lines, equal = run('size', argv)
    check('the limit grows with the save: a wait of 190 ms is under it at 29.5 MB (262) and over it at 13 MB (115): stored 2, '
          'slowStock 1',
          rc == 0 and rc2 == 0 and c.get('stored') == '2' and c.get('slowStock') == '1' and len(lines) == 1 and
          lines[0][4] == '13' and equal and sha(auto / 'AutoSave_Post_0190 X.Civ5Save') == sha(LARGE), t[-2500:])

    hdr, pre, body = p.split('|')
    small = s / 'parts' / 'small.body.bin'
    small.write_bytes(Path(body).read_bytes()[:4000000])
    ps = '%s|%s|%s' % (hdr, pre, small)
    a, b, o = ['AutoSave_Post_019%d X.Civ5Save' % i for i in (1, 2, 3)]
    rc, t, c, lines, equal = run('floor', ['stock|%s|%s|%s' % (auto, o, ps), 'slow|piece|60', 'save|%s|%s|%s' % (auto, a, ps),
                                           'idle|60000', 'counters', 'slow|piece|200', 'save|%s|%s|%s' % (auto, b, ps),
                                           'idle|60000', 'save'])
    first = re.search(r'counters (scopes=.*)', t)
    check('the floor: a save of 4 MB (35 ms by the size alone) is not slow at 60 ms and is at 200 ms (limit 100); both files '
          'equal the stock one',
          rc == 0 and first and ' stored=1 ' in first.group(1) and c.get('stored') == '2' and c.get('slowStock') == '1' and
          len(lines) == 1 and lines[0][3] == '100' and int(lines[0][1]) >= 190 and equal and
          sha(auto / a) == sha(auto / o) and sha(auto / b) == sha(auto / o), t[-2500:])


def asan_canary(s):
    env = rt.vcvars_env('x64')
    cl = shutil.which('cl', path=env.get('PATH', env.get('Path', ''))) if env else None
    if not check('asan: cl.exe x64 found', cl is not None):
        return False
    d = s / 'asan-canary'
    d.mkdir(parents=True, exist_ok=True)
    (d / 'canary.cpp').write_text('#include <stdio.h>\n#include <stdlib.h>\nint main() { char* volatile p = (char*)malloc(16);'
                                  ' p[16] = 1; printf("canary NOT caught\\n"); free(p); return 0; }\n', encoding='ascii')
    cp = subprocess.run([cl, '/nologo', '/Zi', '/Od', '/fsanitize=address', 'canary.cpp', '/Fecanary.exe'], cwd=str(d), env=env,
                        capture_output=True, text=True, errors='replace', creationflags=NOWIN)
    if not check('asan: canary built', cp.returncode == 0, (cp.stdout + cp.stderr)[-1500:]):
        return False
    cp = subprocess.run([str(d / 'canary.exe')], cwd=str(d), env=env, capture_output=True, text=True, errors='replace',
                        creationflags=NOWIN, timeout=120)
    return check('asan (negative): the canary\'s heap-buffer-overflow is reported (ASan active)',
                 cp.returncode != 0 and 'heap-buffer-overflow' in cp.stdout + cp.stderr, (cp.stdout + cp.stderr)[-800:])


def main():
    global VERBOSE
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--scratch', required=True, type=Path)
    ap.add_argument('--save', action='append', type=Path)
    ap.add_argument('--corpus', action='append', type=Path)
    ap.add_argument('--no-asan', action='store_true')
    ap.add_argument('--worker-exe', type=Path, help='the worker the module part starts instead of the civ5save.exe built '
                    'here: a built VP64Server.exe (the program the product starts)')
    ap.add_argument('--module-src', type=Path, default=SRC, help='another folder with proxy_bgsave.cpp and .h (to see the '
                    'tests fail on an older state of the module)')
    ap.add_argument('--only', choices=['worker', 'module'], help='run one part (the builds always)')
    ap.add_argument('-v', action='store_true')
    a = ap.parse_args()
    VERBOSE = a.v
    s = a.scratch.resolve()
    a.module_src = a.module_src.resolve()
    s.mkdir(parents=True, exist_ok=True)
    saves = a.save or DEFAULT_SAVES
    corpus = a.corpus or [KEEP]
    if not check('inputs: the saves exist (%s)' % ', '.join(p.name for p in saves), all(p.is_file() for p in saves)):
        return 1
    try:
        worker = build_worker(s, 'clang')
        if worker and a.only != 'module':
            test_worker(s, worker, corpus, 'worker')
        if worker and a.only != 'worker':
            x86 = build_x86(s, a.module_src)
            if x86:
                (s / 'module').mkdir(exist_ok=True)
                test_module(s / 'module', x86, a.worker_exe.resolve() if a.worker_exe else worker, saves, worker)
        if not a.no_asan and a.only != 'module':
            if asan_canary(s):
                wa = build_worker(s, 'asan')
                if wa:
                    test_worker(s, wa, corpus, 'worker-asan')
        else:
            print('note: the ASan run NOT made')
    finally:
        if 'd' in DESKS:
            DESKS['d'].close()
    bad = [n for n, ok in RESULTS if not ok]
    print('test_bgsave: %d/%d passed%s; the proxy module is not run under ASan (see the docstring)' %
          (len(RESULTS) - len(bad), len(RESULTS), ' (ASan NOT run)' if a.no_asan else ''))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
