"""Ticket 0744 (K31): hermetic tests of the end at the DLL's first deserialization error of a load
(server/src/remote/srv_remote_savemods.cpp), the save-mod-mismatch record after a render end (a), and the proxy's rule
for a server-fatal.txt of this server's pid after an exception death (b, proxy/src/proxy_report.h UseFatalRecord).

    python -I -X utf8 server/tests/remote/test_savemods.py --out DIR [--asan] [-v]

The unit: server/tests/remote/savemods_unit.cpp + srv_remote_savemods.cpp + srv_exe_crash.cpp (clang-cl x64, /W3 /WX as
the server's own code, test_exe_crash_report.py's build). Each case runs with its own run folder and C5_DOCUMENTS
naming an empty folder under DIR (the active mods cannot be read there; nothing reaches the real Documents folder),
on a hidden desktop (COMMON rule 14). Cases:
  end            (c) a load, the DLL's game data mismatch, its first "Deserialization Error": the process ends with exit
                 6 from inside that log call (RETURNED never printed); server-fatal.txt: exit 6, this pid, code
                 save-mod-mismatch, the player's words, the reason names both hashes, "after the game data mismatch",
                 "deserialization errors 1" and that the server ended at the DLL's first deserialization error;
                 server.log has the LOUD end line
  end-nohash     (c) the same without the mismatch line: exit 6, code save-mod-mismatch, the reason says there was no
                 game data hash mismatch before it
  direct         direct mode (no end hook): the load reads on (RETURNED), one deserialization line logged for two; (a) a
                 later render end (exit 5, ice) gets code save-mod-mismatch and "what ended the server (code render-ice)"
  direct-nohash  (a) the same with no mismatch line, a units end: save-mod-mismatch, code render-units named
  render-nosentinel (negative) the mismatch alone, then a render end: the record keeps render-ice (0681's rule)
  noload         (negative) a deserialization line before any load began: no end, one line says so
  same           (negative, D239) a load with no mismatch and no deserialization error: no end, the K29 exit 6 keeps
                 engine-exception
  second         a hook that returns: called once for two deserialization lines
  mods-read      (ticket 5172, K56) the case 'same' with a Documents folder holding a Civ5ModsDatabase.db: the active
                 mods are read through the bundled SQLite (deps/sqlite/), once as is and once with C5_TEST_NO_WINSQLITE3=1
                 (server/tests/feed/no_winsqlite3_auto.cpp refuses every load of winsqlite3.dll, as on Proton 10.0; it
                 must never be in the process); negative: with the TEST key C5_SQLITE_SOURCE=winsqlite3 as well, the read
                 fails, named, and the load goes on
  fit            (b) UseFatalRecord: exit codes equal -> used (1); a running server -> used; an exception death
                 (0xC0000005, 0xE06D7363, 0x80000003) with the record's pid = the server's -> used by pid (2); no pid,
                 another pid, an unknown server pid, 0xC000013A, exit 1 or 6 -> not used (0) with the reason
  cut            (ticket 5245, fork #59) a load of a CUT save (our own synthetic .Civ5Save, written here: header, pregame,
                 u32 2 and only the first full 65,536-byte piece of its zlib stream, no sync flush; in the Documents
                 folder's ModdedSaves\single\auto) ends by a read past the end (exit 6, kRtE_StreamRead): server-fatal.txt
                 code save-incomplete, the player's words, the reason names the file, "1 compressed piece", "NOT ending
                 on the zlib sync flush" and "what ended the server (code engine-exception)"; server.log one LOUD
                 "save cut:" line. Failing first: before ticket 5245 the record kept engine-exception
  cut-whole      (negative) the same end with the COMPLETE save (every piece, the last ending on 00 00 FF FF): the code
                 stays engine-exception, server.log says "not cut"
  cut-more       (negative) the cut save, but the DLL read one byte more than its body holds: not the loaded save, the
                 code stays engine-exception
  cut-other      (negative) the cut save, but the end is an exception in ICvPlayer1::Read: no search, engine-exception
  cut-nofn       (negative, direct mode) no load-bytes function set: no search, engine-exception
  cut-nosave     (negative) no save in the Documents folder: the code stays engine-exception, server.log says the save
                 was not found
  refused        (ticket 6030) the DLL refuses the save (5997's line): exit 6 from inside the log call, code save-refused,
                 the reason names the save's file; server.log one "save file:" line with its folder below the game's
                 documents folder and its size, never the documents path. Failing first: before 6030 "(no file name)"
  refused-nosave (negative) no such save: the same record, "(no file name)" and why
  refused-throw, refused-fault, refused-hang, refused-locked, refused-nofolder (negative) the search throws, reads bad
                 memory, does not come back, cannot open the save, ModdedSaves cannot be listed: the same end and record without a name, within 5 s
  refused-late   (negative) the search comes back after the wait while the process still runs: no line in the log
The unit links server/src/srv_civ5save.cpp and zlib 1.2.3 (civ5save_bundle.py) since ticket 5245.
--asan: the cases once more with an MSVC /fsanitize=address build (x64) after a canary is caught; no ASan report.
Exit 0 when every check passes. Outputs only under --out. Start it through perf/quietlock/quietlock.py run.
"""
import argparse
import importlib.util
import re
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
_spec = importlib.util.spec_from_file_location('test_exe_crash_report', HERE / 'test_exe_crash_report.py')
ecr = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(ecr)  # 0418's build, hidden desktop and checks
rt = ecr.rt
check = rt.check

SRCS = [HERE / 'savemods_unit.cpp', REPO / 'server' / 'src' / 'remote' / 'srv_remote_savemods.cpp',
        REPO / 'server' / 'src' / 'remote' / 'srv_exe_crash.cpp',
        # ticket 5172: the stand-in for a system without winsqlite3.dll (active only with C5_TEST_NO_WINSQLITE3=1)
        REPO / 'server' / 'tests' / 'feed' / 'no_winsqlite3_auto.cpp']
# Ticket 5172: srv_remote_savemods.cpp takes SQLite from server/src/common/sqlite_api.cpp and the bundled amalgamation;
# their objects are compiled by server/tests/feed/sqlite_bundle.py and linked with SRCS.
sys.path.insert(0, str(REPO / 'server' / 'tests' / 'feed'))
import sqlite_bundle  # noqa: E402
# Ticket 5245: the real save container (srv_civ5save.cpp) and zlib, for the cut cases
sys.path.insert(0, str(HERE))
import civ5save_bundle  # noqa: E402
CUT_SUMMARY = ('This save file is incomplete: the game stopped while it was writing this save, so the file holds only the '
               'start of the game\'s data, and no version of the game can load it, with or without the 64-bit patch. Load '
               'an earlier save.')
CUT_NAME = 'AutoSave_0010 BC-3600.Civ5Save'


def _civ5save(body, cut):
    """Ticket 5245: our own synthetic .Civ5Save (srv_civ5save.h's layout): a header Civ5ParseHeader accepts, a pregame
    without the marker, u32 2, then the body deflated as the game does (level 6, Z_NO_FLUSH, one Z_SYNC_FLUSH) in pieces
    of 65,536 bytes; cut: only the first piece (the game stopped while writing)."""
    import struct
    import zlib

    def s(t):
        b = t.encode('utf-8')
        return struct.pack('<I', len(b)) + b
    hdr = b'CIV5' + struct.pack('<I', 8) + s('1.0.3.279 (403694)') + s('403694') + struct.pack('<I', 10) + b'\x00'
    for t in ('CIVILIZATION_ROME', 'HANDICAP_PRINCE', 'ERA_ANCIENT', 'ERA_ANCIENT', 'GAMESPEED_STANDARD',
              'WORLDSIZE_TINY', 'Assets\\Maps\\Continents.lua'):
        hdr += s(t)
    hdr += struct.pack('<I', 0) + struct.pack('<I', 0)   # no DLC, no mods
    hdr += s('') + s('') + s('PLAYERCOLOR_ROME') + bytes(16) + s('1.0.0')
    hdr += bytes([0x2c, 0x15, 0x41, 0x0d, 0x8e, 0x94, 0x8f, 0x49, 0x8c, 0xdf, 0x69, 0x9d, 0x04, 0xc9, 0x8a, 0x95])
    hdr += struct.pack('<I', 0)
    co = zlib.compressobj(6, zlib.DEFLATED, 15, 8)
    z = co.compress(body) + co.flush(zlib.Z_SYNC_FLUSH)
    assert z.endswith(b'\x00\x00\xff\xff') and len(z) > 2 * 65536, len(z)
    pieces = [z[i:i + 65536] for i in range(0, len(z), 65536)]
    if cut:
        pieces = pieces[:1]
    out = hdr + b'P' * 300 + struct.pack('<I', 2)
    for p in pieces:
        out += struct.pack('<I', len(p)) + p
    return out


def _body():
    """A body that compresses about as a game's does (several pieces): the version fields, then pseudo-random records
    of small values (fixed seed)."""
    import random
    import struct
    r = random.Random(5245)
    b = struct.pack('<I', 0) + bytes(range(16)) + struct.pack('<I', 16) + b'Release-5.5-unit'
    recs = []
    for i in range(60000):
        recs.append(struct.pack('<iiHHi', i // 100, r.randrange(12), r.randrange(180), r.randrange(94), r.randrange(-1, 64)))
        if r.random() < 0.05:
            recs.append(('City %d is founded.' % r.randrange(5000)).encode())
    return b + b''.join(recs)


def _cut_docs(s, tag, name, which):
    """A Documents folder for a cut case: which = 'cut', 'whole' or None (no save)."""
    docs = s / tag / 'cases' / name / 'docs'
    auto = docs / 'My Games' / "Sid Meier's Civilization 5" / 'ModdedSaves' / 'single' / 'auto'
    auto.mkdir(parents=True, exist_ok=True)
    body = _body()
    save = auto / CUT_NAME
    data = _civ5save(body, which != 'whole')
    if which == 'nofolder':   # ticket 6030: ModdedSaves is there and cannot be listed (a file stands in its place)
        shutil.rmtree(auto.parents[1])
        auto.parents[1].write_bytes(b'')
        which = None
    if which is not None:
        save.write_bytes(data)
    else:   # the unit still needs a save to read its body from: outside the Documents folder
        save = s / tag / 'cases' / name / CUT_NAME
        save.write_bytes(data)
    return docs, save
SUMMARY = ('This save was made with a different set of mods (or mod versions) than the mods active now, so the game '
           'could not load it; this is not a failure of the 64-bit patch, and the same save fails in Vox Populi without '
           'the patch too. Load the save with the mods it was made with.')
SAVE_HASH = '0x9b1c10f9-0xbd3db0a1-0x2727ecfe-0x06656a49'
GAME_HASH = '0x4510836f-0x6b3aac37-0x0fa52c26-0x20ec3e4f'


def record(run):
    p = run / 'server-fatal.txt'
    if not p.exists():
        return None
    out = {}
    for ln in p.read_bytes().decode('utf-8', errors='replace').split('\r\n'):
        k, sep, v = ln.partition(': ')
        if sep:
            out.setdefault(k, v)
    return out


def _run_case(s, unit, name, tag, env_base):
    d = s / tag / 'cases' / name
    run, docs = d / 'run', d / 'docs'
    run.mkdir(parents=True, exist_ok=True)
    docs.mkdir(parents=True, exist_ok=True)
    rc, out = ecr.run_on_desk(unit, ['case', name, run], d / 'out.txt', ecr.safe_env({'C5_DOCUMENTS': str(docs)}, env_base),
                              cwd=d, timeout=60)
    rc = rc & 0xFFFFFFFF if rc is not None else None
    m = re.search(r'(?m)^PID (\d+)\r?$', out)
    slog = ecr.text(run / 'server.log') if (run / 'server.log').exists() else ''
    return rc, out, record(run), (m.group(1) if m else None), slog


def _run_cut_case(s, unit, case, label, which, tag, env_base):
    """Ticket 5245: a cut case (savemods_unit.cpp) with its own Documents folder (_cut_docs) and the save's path."""
    d = s / tag / 'cases' / label
    run = d / 'run'
    run.mkdir(parents=True, exist_ok=True)
    docs, save = _cut_docs(s, tag, label, which)
    rc, out = ecr.run_on_desk(unit, ['case', case, run, save], d / 'out.txt', ecr.safe_env({'C5_DOCUMENTS': str(docs)},
                                                                                          env_base), cwd=d, timeout=60)
    rc = rc & 0xFFFFFFFF if rc is not None else None
    m = re.search(r'(?m)^PID (\d+)\r?$', out)
    slog = ecr.text(run / 'server.log') if (run / 'server.log').exists() else ''
    return rc, out, record(run), (m.group(1) if m else None), slog


def _mods_db(docs):
    """Ticket 5172: a Civ5ModsDatabase.db with one activated mod (named, AffectsSavedGames 1) and one that is not, in the
    schema srv_remote_savemods.cpp ReadActiveMods queries (Mods, ModProperties)."""
    import sqlite3
    cache = docs / 'My Games' / "Sid Meier's Civilization 5" / 'cache'
    cache.mkdir(parents=True, exist_ok=True)
    db = sqlite3.connect(str(cache / 'Civ5ModsDatabase.db'))
    try:
        db.executescript('CREATE TABLE Mods(ModID TEXT, Version INTEGER, Activated INTEGER);'
                         'CREATE TABLE ModProperties(ModID TEXT, Version INTEGER, Name TEXT, Value TEXT);'
                         "INSERT INTO Mods VALUES('5172AAAA-0000-0000-0000-000000000001', 7, 1);"
                         "INSERT INTO Mods VALUES('5172BBBB-0000-0000-0000-000000000002', 2, 0);"
                         "INSERT INTO ModProperties VALUES('5172AAAA-0000-0000-0000-000000000001', 7, 'Name', "
                         "'Bundled SQLite Test Mod');"
                         "INSERT INTO ModProperties VALUES('5172AAAA-0000-0000-0000-000000000001', 7, "
                         "'AffectsSavedGames', '1');"
                         "INSERT INTO ModProperties VALUES('5172BBBB-0000-0000-0000-000000000002', 2, 'Name', 'Off');")
        db.commit()
    finally:
        db.close()


def _run_mods_case(s, unit, label, tag, env_base, extra):
    """Ticket 5172: the case 'same' with a Documents folder that holds a mods database (_mods_db) and extra variables."""
    d = s / tag / 'cases' / re.sub(r'[^a-z0-9]+', '-', label.lower()).strip('-')
    run, docs = d / 'run', d / 'docs'
    run.mkdir(parents=True, exist_ok=True)
    _mods_db(docs)
    env = ecr.safe_env(dict({'C5_DOCUMENTS': str(docs)}, **extra), env_base)
    if 'C5_SQLITE_SOURCE' not in extra:
        env.pop('C5_SQLITE_SOURCE', None)
    rc, out = ecr.run_on_desk(unit, ['case', 'same', run], d / 'out.txt', env, cwd=d, timeout=60)
    rc = rc & 0xFFFFFFFF if rc is not None else None
    m = re.search(r'(?m)^PID (\d+)\r?$', out)
    slog = ecr.text(run / 'server.log') if (run / 'server.log').exists() else ''
    return rc, out, record(run), (m.group(1) if m else None), slog


def cases(s, unit, tag='clang', env_base=None):
    def run_case(s, unit, name):
        return _run_case(s, unit, name, tag, env_base)

    def chk(name, ok, detail=''):
        return check('%s %s' % (tag, name), ok, detail)
    # (c) the end at the first deserialization error
    rc, out, rec, pid, slog = run_case(s, unit, 'end')
    chk('end (c): the process ends with exit 6 from inside the DLL\'s log call (the hook ran once, RETURNED never)',
          rc == 6 and out.count('END 6') == 1 and 'RETURNED' not in out, '%s %s' % (rc, out[-1500:]))
    chk('end (c): server-fatal.txt: exit 6, this pid, code save-mod-mismatch, the player\'s words',
          rec is not None and rec.get('exit') == '6' and pid is not None and rec.get('pid') == pid and
          rec.get('code') == 'save-mod-mismatch' and rec.get('summary') == SUMMARY, '%s pid %s' % (rec, pid))
    r = (rec or {}).get('reason', '')
    chk('end (c): the reason names both hashes, the mismatch before the error, one error and the deliberate end',
          r.startswith('save-mod-mismatch: the game\'s DLL reports that the save\'s game data hash [%s] differs from the '
                       'running game\'s [%s]' % (SAVE_HASH, GAME_HASH)) and
          '; deserialization errors 1; the server ended at the DLL\'s first deserialization error: '
          'save-mod-mismatch: the game\'s DLL reports a deserialization error in the save\'s read (' in r and
          ', after the game data mismatch): its read is out of step with the save, so the server ends before the misread '
          'can damage its memory' in r and 'body version "Release-5.4.8-unit"' in r, r)
    chk('end (c): server.log has the mismatch, the deserialization line and the LOUD end line, then the result line',
          'save mods: LOUD: the game\'s DLL reports that the save\'s game data hash' in slog and
          'the DLL reports a deserialization error (a sentinel of the save did not match) after the game data mismatch' in slog
          and 'save mods: LOUD: the server ends at the DLL\'s first deserialization error of the load (exit 6, code '
          'save-mod-mismatch)' in slog and 'server-fatal.txt written (exit 6, code save-mod-mismatch)' in slog
          and 'result: FAILED: save-mod-mismatch: ' in slog, slog[-2500:])

    rc, out, rec, pid, slog = run_case(s, unit, 'end-nohash')
    r = (rec or {}).get('reason', '')
    chk('end-nohash (c): exit 6, code save-mod-mismatch, the player\'s words; the reason says no game data hash mismatch '
          'came before the error',
          rc == 6 and 'RETURNED' not in out and rec is not None and rec.get('exit') == '6' and rec.get('pid') == pid and
          rec.get('code') == 'save-mod-mismatch' and rec.get('summary') == SUMMARY and
          r.startswith('save-mod-mismatch: the game\'s DLL reports a deserialization error in the save\'s read (a sentinel '
                       'of the save did not match) without a game data hash mismatch before it') and
          'the active mods could not be read' in r and 'after the game data mismatch' not in r and
          '; the server ended at the DLL\'s first deserialization error: ' in r,
          '%s %s %s' % (rc, rec, out[-800:]))

    # (a) render* after a deserialization error, direct mode (no end hook)
    rc, out, rec, pid, slog = run_case(s, unit, 'direct')
    r = (rec or {}).get('reason', '')
    chk('direct: no end hook (direct mode): the load reads on, one deserialization line for two, exit 0',
          rc == 0 and 'RETURNED' in out and 'END ' not in out and
          slog.count('the DLL reports a deserialization error') == 1 and 'the server ends at the DLL' not in slog,
          '%s %s' % (rc, out[-1200:]))
    chk('direct (a): a later render end (exit 5, ice) is recorded as save-mod-mismatch with the render code as what '
          'ended the server',
          'WROTE 1' in out and rec is not None and rec.get('exit') == '5' and rec.get('code') == 'save-mod-mismatch' and
          rec.get('summary') == SUMMARY and '; deserialization errors 2; what ended the server (code render-ice): ice: the '
          'render pass faulted' in r, '%s %s' % (rec, out[-800:]))
    rc, out, rec, pid, slog = run_case(s, unit, 'direct-nohash')
    r = (rec or {}).get('reason', '')
    chk('direct-nohash (a): no mismatch line, two deserialization lines, a units end: save-mod-mismatch, code '
          'render-units named',
          rc == 0 and 'RETURNED' in out and rec is not None and rec.get('code') == 'save-mod-mismatch' and
          'without a game data hash mismatch before it' in r and
          '; what ended the server (code render-units): units: the unit readiness was lost' in r, '%s %s' % (rec, out[-800:]))

    # negatives
    rc, out, rec, pid, slog = run_case(s, unit, 'render-nosentinel')
    chk('render-nosentinel (negative): the mismatch alone, then a render end: no end, the record keeps code render-ice '
          '(0681\'s rule)',
          rc == 0 and 'RETURNED' in out and 'END ' not in out and rec is not None and rec.get('code') == 'render-ice' and
          rec.get('reason') == 'ice: the render pass faulted', '%s %s' % (rec, out[-800:]))
    rc, out, rec, pid, slog = run_case(s, unit, 'noload')
    chk('noload (negative): a deserialization line before any load: no end, no record, one line says so',
          rc == 0 and 'RETURNED' in out and 'END ' not in out and rec is None and
          'that deserialization error came before any save\'s read began: the server does not end on it (ticket 0744)'
          in slog, '%s %s' % (rec, slog[-800:]))
    rc, out, rec, pid, slog = run_case(s, unit, 'same')
    chk('same (negative, D239): a load with no mismatch and no deserialization error: no end, no save-mods line but the '
          'load\'s, the K29 exit 6 keeps engine-exception',
          rc == 0 and 'RETURNED' in out and 'END ' not in out and rec is not None and rec.get('code') == 'engine-exception'
          and rec.get('reason', '').startswith('exe_exception: ') and 'LOUD' not in slog and
          slog.count('save mods:') == 1 and 'save mods: load of \'(no file name)\'' in slog, '%s %s' % (rec, slog[-800:]))
    rc, out, rec, pid, slog = run_case(s, unit, 'second')
    chk('second: a hook that returns is called once for two deserialization lines',
          rc == 0 and out.count('HOOK 6') == 1 and 'RETURNED hooks=1' in out, out[-800:])

    # Ticket 5172 (K56): the active mods are read through the bundled SQLite, also with System32's winsqlite3.dll absent
    # (C5_TEST_NO_WINSQLITE3=1: no_winsqlite3_auto.cpp refuses its loads, as on Proton 10.0); the TEST key
    # C5_SQLITE_SOURCE=winsqlite3 on such a system must fail the read, named.
    want = '; active now: 1: Bundled SQLite Test Mod v7'
    for label, extra in (('mods-read', {}), ('mods-read (no winsqlite3)', {'C5_TEST_NO_WINSQLITE3': '1'})):
        rc, out, rec, pid, slog = _run_mods_case(s, unit, label, tag, env_base, extra)
        chk('%s (5172): the active mods are read from Civ5ModsDatabase.db through the bundled SQLite' % label,
            rc == 0 and 'RETURNED' in out and want in slog and '(the active mods:' not in slog, slog[-1200:])
        if extra:
            m = re.search(r'NO-WINSQLITE3 slots (\d+) refused (\d+) loaded (\w+)', out)
            chk('%s (5172): the stand-in was installed and winsqlite3.dll was never in the process' % label,
                m is not None and int(m.group(1)) > 0 and m.group(3) == 'no', out[-600:])
    rc, out, rec, pid, slog = _run_mods_case(s, unit, 'mods-read (negative: TEST key, no winsqlite3)', tag, env_base,
                                             {'C5_TEST_NO_WINSQLITE3': '1', 'C5_SQLITE_SOURCE': 'winsqlite3'})
    m = re.search(r'NO-WINSQLITE3 slots (\d+) refused (\d+) loaded (\w+)', out)
    chk('mods-read (negative, 5172): C5_SQLITE_SOURCE=winsqlite3 without winsqlite3.dll: the read fails, named, and the '
        'load goes on',
        rc == 0 and 'RETURNED' in out and want not in slog and
        '(the active mods: SQLite is not available: winsqlite3.dll not loadable from System32' in slog and
        m is not None and int(m.group(2)) >= 1 and m.group(3) == 'no', '%s %s' % (out[-600:], slog[-800:]))

    # Ticket 5245 (fork #59): a load that ran off the end of a CUT save file (our own synthetic save)
    stream_end = ('exe_exception: the engine threw a C++ exception in kRtE_StreamRead (exe_exception: rtE:StreamRead threw '
                  'a C++ exception of unknown type)')
    rc, out, rec, pid, slog = _run_cut_case(s, unit, 'cut', 'cut', 'cut', tag, env_base)
    r = (rec or {}).get('reason', '')
    chk('cut (5245): a read past the end of a cut save: exit-6 record with this pid, code save-incomplete, the player\'s '
        'words',
        rc == 0 and 'RETURNED' in out and 'WROTE 1' in out and rec is not None and rec.get('exit') == '6' and
        rec.get('pid') == pid and rec.get('code') == 'save-incomplete' and rec.get('summary') == CUT_SUMMARY,
        '%s %s %s' % (rc, rec, out[-1200:]))
    chk('cut (5245): the reason names the file, one full piece without the sync flush, and what ended the server',
        r.startswith('save-incomplete: the save \'%s\' (found by the load\'s first ' % CUT_NAME) and
        '1 compressed piece, 65536 bytes, the last one 65536 bytes long (a full piece), NOT ending on the zlib sync flush '
        '00 00 FF FF (the game stopped while writing it)' in r and
        r.endswith('; what ended the server (code engine-exception): ' + stream_end), r)
    chk('cut (5245): server.log has one LOUD "save cut:" line naming code save-incomplete',
        slog.count('save cut: LOUD: ') == 1 and 'code save-incomplete (ticket 5245)' in slog and
        'server-fatal.txt written (exit 6, code save-incomplete)' in slog, slog[-1500:])
    rc, out, rec, pid, slog = _run_cut_case(s, unit, 'cut', 'cut-whole', 'whole', tag, env_base)
    chk('cut-whole (negative, 5245): the same end with the complete save: the record keeps engine-exception, the log '
        'says not cut',
        rc == 0 and rec is not None and rec.get('code') == 'engine-exception' and rec.get('reason') == stream_end and
        'ending on the zlib sync flush 00 00 FF FF (the game finished writing it)' in slog and
        '; not cut: the end keeps its code (ticket 5245)' in slog and 'save cut: LOUD' not in slog,
        '%s %s' % (rec, slog[-1200:]))
    rc, out, rec, pid, slog = _run_cut_case(s, unit, 'cut-more', 'cut-more', 'cut', tag, env_base)
    chk('cut-more (negative, 5245): the DLL read more than the cut file holds: not the loaded save, engine-exception',
        rc == 0 and rec is not None and rec.get('code') == 'engine-exception' and
        'the DLL read more than this file holds, so it is not the loaded save' in slog, '%s %s' % (rec, slog[-1200:]))
    rc, out, rec, pid, slog = _run_cut_case(s, unit, 'cut-other', 'cut-other', 'cut', tag, env_base)
    chk('cut-other (negative, 5245): an end that is not a stream read: no search, engine-exception',
        rc == 0 and rec is not None and rec.get('code') == 'engine-exception' and 'save cut:' not in slog,
        '%s %s' % (rec, slog[-1200:]))
    rc, out, rec, pid, slog = _run_cut_case(s, unit, 'cut-nofn', 'cut-nofn', 'cut', tag, env_base)
    chk('cut-nofn (negative, 5245): no load-bytes function (direct mode): no search, engine-exception',
        rc == 0 and rec is not None and rec.get('code') == 'engine-exception' and 'save cut:' not in slog,
        '%s %s' % (rec, slog[-1200:]))
    rc, out, rec, pid, slog = _run_cut_case(s, unit, 'cut', 'cut-nosave', None, tag, env_base)
    chk('cut-nosave (negative, 5245): no save in the Documents folder: engine-exception, the log says not found',
        rc == 0 and rec is not None and rec.get('code') == 'engine-exception' and
        'its save was not found (no save under ModdedSaves or Saves begins with the loaded body' in slog,
        '%s %s' % (rec, slog[-1200:]))

    # Ticket 6030: the save the DLL refuses is named, and the end comes whatever the search for it does
    line = "save file: 'ModdedSaves\\single\\auto\\%s' (%%d bytes) is the save being loaded" % CUT_NAME
    for label, case, which, named in (('refused', 'refused', 'whole', True), ('refused-nosave', 'refused', None, False),
                                      ('refused-throw', 'refused-throw', 'whole', False),
                                      ('refused-fault', 'refused-fault', 'whole', False), ('refused-hang', 'refused-hang', 'whole', False),
                                      ('refused-locked', 'refused-locked', 'whole', False), ('refused-nofolder', 'refused', 'nofolder', False)):
        rc, out, rec, pid, slog = _run_cut_case(s, unit, case, label, which, tag, env_base)
        r = (rec or {}).get('reason', '')
        m = re.search(r'(?m)^AFTER (\d+) ms', out)
        chk('%s (6030): the end comes within 5 s: exit 6, code save-refused, this pid, the DLL\'s own words' % label,
            rc == 6 and out.count('END 6') == 1 and 'RETURNED' not in out and m is not None and int(m.group(1)) < 5000 and
            rec is not None and rec.get('code') == 'save-refused' and rec.get('pid') == pid and
            r.startswith("save-refused: the game's DLL refuses the save (save '") and 'body version "Release-5.5-unit"' in r and
            r.endswith('The game will now close.'), '%s %s %s' % (rc, rec, out[-1200:]))
        docs = str(s / tag / 'cases' / label / 'docs')
        if named:
            size = (s / tag / 'cases' / label / 'docs' / 'My Games' / "Sid Meier's Civilization 5" / 'ModdedSaves' / 'single' / 'auto' /
                    CUT_NAME).stat().st_size
            chk('%s (6030): the reason names the save; one log line has its folder and size, no path of the player' % label,
                "(save '%s' (found by its body among the saves in " % CUT_NAME in r and slog.count(line % size) == 1 and
                docs not in slog and docs not in r, '%s %s' % (r, slog[-1200:]))
        else:
            chk('%s (6030, negative): the reason says that the name is not known, and why; no "save file:" line' % label,
                "(save '(no file name)' (" in r and 'save file:' not in slog and docs not in slog and docs not in r, '%s %s' % (r, slog[-1200:]))

    rc, out, rec, pid, slog = _run_cut_case(s, unit, 'refused-late', 'refused-late', 'whole', tag, env_base)
    chk('refused-late (6030, negative): a search that comes back after the wait writes nothing into the log',
        rc == 0 and out.count('HOOK 6') == 1 and 'TRAP 0' in out and 'did not end within 3 s' in slog and 'save file:' not in slog,
        '%s %s' % (rc, out[-900:]))

    # (b) the proxy's rule
    d = s / tag / 'fit'
    d.mkdir(parents=True, exist_ok=True)
    rc, out = ecr.run_on_desk(unit, ['fit'], d / 'out.txt', ecr.safe_env({'C5_DOCUMENTS': str(d)}, env_base), cwd=d,
                              timeout=60)
    got = dict((m.group(1), (int(m.group(2)), m.group(3))) for m in re.finditer(r'(?m)^FIT (\S+) (\d) (.*?)\r?$', out))
    want = {
        'match': (1, '-'), 'match-nopid': (1, '-'), 'running': (1, '-'),
        'av-pid': (2, '-'), 'cxx-pid': (2, '-'), 'bp-pid': (2, '-'),
        'av-nopid': (0, 'the record names no pid'), 'av-otherpid': (0, 'the record is of another server process'),
        'av-pid-unknown': (0, 'the server\'s pid is unknown'),
        'ctrlc-pid': (0, 'the server\'s exit code is not an exception code'),
        'exit1-pid': (0, 'the server\'s exit code is not an exception code'),
        'exit6-pid': (0, 'the server\'s exit code is not an exception code'),
    }
    for k, v in want.items():
        chk('fit (b): %s -> %d (%s)' % (k, v[0], v[1]), rc == 0 and got.get(k) == v, '%s: %s' % (k, got.get(k)))


def test_asan(s):
    """The unit once more as an MSVC /fsanitize=address build (x64) after a canary is caught; no ASan report."""
    env = rt.vcvars_env('x64')
    if not check('asan: vcvarsall x64', env is not None):
        return
    cl = shutil.which('cl', path=env.get('PATH', env.get('Path', '')))
    if not check('asan: cl.exe found', cl is not None):
        return
    d = s / 'asan-build'
    d.mkdir(parents=True, exist_ok=True)
    (d / 'canary.cpp').write_text('#include <stdio.h>\n#include <stdlib.h>\nint main() { char* volatile p = (char*)malloc(16);'
                                  ' p[16] = 1; printf("canary NOT caught\\n"); free(p); return 0; }\n', encoding='ascii')
    flags = ['/nologo', '/EHsc', '/W3', '/Zi', '/Oy-', '/fsanitize=address', '/DWIN32_LEAN_AND_MEAN', '/DNOMINMAX',
             '/D_CRT_SECURE_NO_WARNINGS', '/I' + str(REPO / 'server' / 'src')]
    try:
        sobjs = sqlite_bundle.objects('asan', cl, env, s, crt='/MT')   # ticket 5172 (this build: the static CRT)
        sobjs += civ5save_bundle.objects('asan', cl, env, s, crt='/MT')   # ticket 5245
    except RuntimeError as e:
        check('asan: the bundled SQLite, the save container and zlib compiled with MSVC /fsanitize=address (x64)', False,
              str(e))
        return
    for exe, srcs, fl, libs in (('canary.exe', [d / 'canary.cpp'], ['/nologo', '/Zi', '/Od', '/fsanitize=address'], []),
                                ('savemods_unit.exe', SRCS + sobjs, flags, ecr.LIBS)):
        cp = subprocess.run([cl] + fl + [str(x) for x in srcs] + ['/Fe' + str(d / exe), '/Fo' + str(d) + '\\',
                                                                  '/Fd' + str(d / (exe + '.pdb'))] + libs,
                            cwd=str(d), env=env, capture_output=True, text=True, errors='replace')
        if not check('asan: %s compiled with MSVC /fsanitize=address (x64)' % exe, cp.returncode == 0,
                     (cp.stdout + cp.stderr)[-2000:]):
            return
    rc, out = ecr.run_on_desk(d / 'canary.exe', [], d / 'canary.txt', env)
    check('asan (negative): the canary\'s heap-buffer-overflow is reported (ASan active)',
          rc != 0 and 'heap-buffer-overflow' in out, out[-600:])
    first = len(rt.RESULTS)
    cases(s, d / 'savemods_unit.exe', 'asan', env)
    reports = [q for q in (s / 'asan').rglob('*.txt') if 'AddressSanitizer' in ecr.text(q)]
    check('asan: no AddressSanitizer report in any run of the ASan build (%d checks above)' % (len(rt.RESULTS) - first),
          not reports, ', '.join(str(q) for q in reports[:5]))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--out', type=Path, required=True)
    ap.add_argument('--asan', action='store_true', help='also the MSVC /fsanitize=address build of the unit')
    ap.add_argument('-v', action='store_true')
    a = ap.parse_args()
    rt.VERBOSE = a.v
    s = a.out.resolve()
    shutil.rmtree(s, ignore_errors=True)
    s.mkdir(parents=True)
    try:
        unit = s / 'clang' / 'savemods_unit.exe'
        try:   # ticket 5172: the bundled SQLite's objects
            sobjs = sqlite_bundle.objects('clang', rt.tc.CLANG, rt.vcvars_env('x64'), s)
            # ticket 5245: the save container and zlib
            sobjs += civ5save_bundle.objects('clang', rt.tc.CLANG, rt.vcvars_env('x64'), s)
            ok, txt = ecr.build_clang(unit, SRCS + sobjs)
        except RuntimeError as e:
            ok, txt = False, str(e)
        if check('build: savemods_unit.cpp + srv_remote_savemods.cpp + srv_exe_crash.cpp + srv_civ5save.cpp (clang-cl x64, '
                 '/W3 /WX)', ok,
                 txt[-2500:]):
            cases(s, unit)
        if a.asan:
            test_asan(s)
    finally:
        for dk in ecr.DESKS.values():
            dk.close()
    bad = [nm for nm, ok in rt.RESULTS if not ok]
    print('test_savemods: %d/%d checks passed' % (len(rt.RESULTS) - len(bad), len(rt.RESULTS)))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
