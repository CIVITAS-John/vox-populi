"""Ticket 5283: the server's side of the proxy/server wire protocol handshake (vp_wire.h kWireProtocol, carried on
kRt_Boot), against the real server.exe --remote. Nothing is played; no game is started.

    python -I server/tests/remote/test_wire_protocol.py --build <build_server.py --out tree> --out DIR [-v]

0418's stand-in EXE (server/tests/remote/exe_crash_standin.cpp, mode "boot <wire>") makes the vpipc client endpoint as
the proxy does, starts <build>/bin/server.exe in a D28-like layout under DIR, sends kRt_Boot with the given wire protocol
number and prints the answer. server.cfg's dll is the build's own x64 DLL.
Cases (each checks the answer, server.log and the stand-in's exit):
  proxy-none   a proxy older than 5283 (no number, as 0.1b7's): ok 0; the message names "sends no wire protocol number",
               the server's number and "Run the VP64 patch installer again."; server.log "FAILED: kRt_Boot: wire protocol
               mismatch"; the DLL was never loaded (no "boot: interface version" line, no dll-fatal handler); the
               RETURN still carries the server's number after the older fields (an old proxy reads what it did)
  proxy-newer  the number N + 1: ok 0; the message names both numbers and the remedy; the DLL never loaded
  matched      the number N: ok 1, the server's number N, server.log "boot: wire protocol N (the proxy's and this
               server's: match)" and the DLL's interface line (the boot went on as before)
On a build without 5283 (fail first on main): proxy-none and proxy-newer answer ok 1 and send no number: FAIL.
Every program runs on a hidden desktop (COMMON rule 14). Exit 0 when every check passes. Outputs only under --out.
Start it through perf/quietlock/quietlock.py run.
"""
import argparse
import importlib.util
import re
import shutil
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
_spec = importlib.util.spec_from_file_location('test_exe_crash_report', HERE / 'test_exe_crash_report.py')
ecr = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(ecr)  # 0418's builds, hidden desktop and layout
_spec = importlib.util.spec_from_file_location('build_server', REPO / 'server' / 'build_server.py')
bs = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(bs)   # what the build names the server (ticket 5814: it was a second literal, red since 5135)
rt = ecr.rt
check = rt.check
REMEDY = 'Run the VP64 patch installer again.'


def wire_protocol():
    m = re.search(r'const uint32_t kWireProtocol = (\d+)u;', rt.text(REPO / 'proxy' / 'include' / 'vp_wire.h'))
    return int(m.group(1)) if m else None


def run_case(root, name, b, standin, fake, wire_arg):
    bins = b / 'bin'
    server = bs.server_exe(bins).name
    c = ecr.Case(root, name, standin, fake)
    for f in (server, 'lua51_x64.dll', 'CvGameDatabase_x64.dll', 'CvLocalization_x64.dll'):
        shutil.copy2(bins / f, c.proxy / 'VP64' / f)
    (c.run / 'server.log').unlink()   # the real server writes its own
    c.cfg.update({'dll': str(bins / 'CvGameCore_Expansion2.dll'), 'lua_dll': str(c.proxy / 'VP64' / 'lua51_x64.dll'),
                  'db_dll': str(c.proxy / 'VP64' / 'CvGameDatabase_x64.dll'),
                  'loc_dll': str(c.proxy / 'VP64' / 'CvLocalization_x64.dll'), 'loc_db': '', 'dll_logs': '0',
                  'fail_on_unexpected': '0', 'connect_timeout_ms': '30000'})
    cfg = c.write_cfg()
    go = c.d / 'go'
    go.write_text('go\n', encoding='ascii')
    p = rt.OnDesktop(ecr.desk().name, [str(c.exe), str(c.proxy / 'VP64' / server), str(cfg), '0', str(go), 'boot',
                                       wire_arg], ecr.safe_env(), c.d / 'standin.txt', cwd=c.d)
    src = p.wait(90)
    out = p.text()
    slog = ''
    for _ in range(100):   # the server notices the stand-in's end and finishes its log
        slog = ecr.text(c.run / 'server.log')
        if 'kRt_Boot' in slog and ('FAILED' in slog or 'context registered' in slog):
            break
        time.sleep(0.1)
    m = re.search(r'kRt_Boot ok (\d+)', out)
    okv = int(m.group(1)) if m else None
    msg = re.search(r"kRt_Boot message '(.*)'", out)
    msg = msg.group(1) if msg else ''
    sw = re.search(r'kRt_Boot server wire (\d+|none)', out)
    sw = sw.group(1) if sw else None
    return src, out, okv, msg, sw, slog


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--build', type=Path, required=True, help='a build_server.py --out tree')
    ap.add_argument('--out', type=Path, required=True)
    ap.add_argument('-v', action='store_true')
    a = ap.parse_args()
    rt.VERBOSE = a.v
    s = a.out.resolve()
    b = a.build.resolve()
    shutil.rmtree(s, ignore_errors=True)
    s.mkdir(parents=True)
    wire = wire_protocol()
    try:
        if not check('source: vp_wire.h has kWireProtocol', wire is not None):
            return 1
        exe, txt = ecr.build_standin(b)
        if not check('build: 0418\'s stand-in EXE (exe_crash_standin.cpp, mode boot) against %s' % b.name,
                     exe is not None, txt[-1500:]):
            return 1
        fake = s / 'fake' / 'vp64helper.exe'
        ok, txt = ecr.build_clang(fake, [ecr.FAKE_HELPER])
        if not check('build: the fake vp64helper.exe', ok, txt[-1500:]):
            return 1
        root = s / 'cases'
        root.mkdir()
        server_says = 'the patch\'s server (VP64\\VP64Server.exe) speaks wire protocol %d' % wire
        for name, arg, want in (('proxy-none', 'none', 'the patch\'s proxy (CvGameCore_Expansion2.dll in the game\'s '
                                                       'folder) sends no wire protocol number (it is older than this '
                                                       'check)'),
                                ('proxy-newer', str(wire + 1), 'the patch\'s proxy (CvGameCore_Expansion2.dll in the '
                                                               'game\'s folder) speaks wire protocol %d' % (wire + 1))):
            src, out, okv, msg, sw, slog = run_case(root, name, b, exe, fake, arg)
            detail = 'stand-in exit %s\n%s\n--- server.log\n%s' % (src, out[-1200:], slog[-1500:])
            check('%s: kRt_Boot answers ok 0 with "wire protocol mismatch: %s ... %s ... %s"' %
                  (name, want[:40], server_says[-24:], REMEDY),
                  okv == 0 and msg.startswith('wire protocol mismatch: ') and want in msg and server_says in msg and
                  msg.endswith(REMEDY), detail)
            check('%s: the RETURN carries the server\'s number %d after the older fields (the reader stayed ok)' %
                  (name, wire), sw == str(wire) and 'reader ok' in out, detail)
            check('%s: server.log "FAILED: kRt_Boot: wire protocol mismatch" with both numbers' % name,
                  'FAILED: kRt_Boot: wire protocol mismatch: ' + want in slog and server_says in slog, detail)
            check('%s: the DLL was never loaded (no interface version line, no dll-fatal handler, no context)' % name,
                  'boot: interface version' not in slog and 'dll-fatal: vectored handler installed' not in slog and
                  'context registered' not in slog, detail)
            check('%s: the stand-in reached its own end (exit 0), no engine call came back' % name,
                  src == 0 and 'engine call' not in out, detail)
        src, out, okv, msg, sw, slog = run_case(root, 'matched', b, exe, fake, str(wire))
        detail = 'stand-in exit %s\n%s\n--- server.log\n%s' % (src, out[-1200:], slog[-1500:])
        check('matched: kRt_Boot ok 1, message ok, the server\'s number %d' % wire,
              okv == 1 and msg == 'ok' and sw == str(wire), detail)
        check('matched: server.log "boot: wire protocol %d (the proxy\'s and this server\'s: match)", then the DLL\'s '
              'interface line and "context registered" (the boot went on as before)' % wire,
              ('boot: wire protocol %d (the proxy\'s and this server\'s: match)' % wire) in slog and
              'boot: interface version' in slog and 'context registered' in slog and 'wire protocol mismatch' not in slog,
              detail)
    finally:
        for dk in ecr.DESKS.values():
            dk.close()
    bad = [nm for nm, ok in rt.RESULTS if not ok]
    print('test_wire_protocol: %d/%d checks passed' % (len(rt.RESULTS) - len(bad), len(rt.RESULTS)))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
