"""Ticket 5812: the game database of a SECOND activation of mods in one EXE session, after a mod left a TEMP table with
AUTOINCREMENT behind, played headless in the x64 server.

    python -I -X utf8 server/tests/db/run_second_activation_test.py --bin BIN --db DB --loc-db LOC --game-dir GAME --out DIR
                                   [--second DB2] [--expect-crash] [--no-save] [--gap-message]

Why the database differs: Remapper.sql (the Community Patch's last file) reads `sqlite_sequence` without a schema name. SQLite
keeps a second, empty sqlite_sequence in the temp schema once a TEMP table with AUTOINCREMENT was made on the connection, also
after its DROP, and resolves temp before main; the EXE keeps one connection for the whole session. So the second build of the
database has an empty table Remapper, and no ID gap is closed (research/06-tooling-and-workflows/known-crash-causes.md K87).

  first    DB (Remapper has rows), plus one table of a mod of its own that the Community Patch does not know: must play;
  second   --second, or a copy of `first` put into the state above: Remapper emptied by the SHADOWED statement itself (checked:
           0 rows), the IDs of every table it named spread out again with gaps and not from 0, as the mods' files leave them.
           Must play, and its database after CacheGameDatabaseData must equal `first`'s in every table, row and value: the
           gaps closed as in `first`, the mod's own table left alone (--second: without sqlite_sequence, the MapScript
           tables, which the EXE fills at another time, and sqlite_stat1, which counts them);
  gap      with --gap-message only: a copy whose Remapper has rows but does not name Buildings, so a gap stays: must end in
           the DLL's check with a message that names the table, not in a read through NULL;
  saves    a save of each is loaded by the other (not with --no-save).
--expect-crash: `second` must end with a non-zero exit instead (a DLL without the repair, the failing-first arm).

Nothing of the game is in this file (D83): DB, LOC and GAME are the release descriptor's test data, read only.
Exit 0 pass, 1 fail, 2 set-up. DIR must be outside the repository.
"""
import argparse
import shutil
import sqlite3
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
SPEC = REPO / 'server' / 'specs' / 'continents-tiny-fixed-seed.json'
# What Remapper.sql leaves out (its own list).
EXCEPT = ('GreatWorkClasses', 'MultiplayerOptions', 'ReplayDataSets', 'HistoricRankings', 'FakeFeatures')
FILL = ("INSERT INTO Remapper(name) SELECT name FROM sqlite_sequence WHERE name NOT IN (%s)"
        % ','.join("'%s'" % n for n in EXCEPT))
EXE_FILLED = ('sqlite_sequence', 'sqlite_stat1', 'MapScripts', 'MapScriptOptions', 'MapScriptOptionPossibleValues',
              'MapScriptRequiredDLC')


def leave_temp_sequence(c):
    """What such a mod's .sql does."""
    c.execute('CREATE TEMP TABLE Scratch5812 (Seq INTEGER PRIMARY KEY AUTOINCREMENT, OldID INTEGER)')
    c.execute('DROP TABLE Scratch5812')


def make_first(src, dst):
    """dst = src plus a table as another mod makes it, after the Community Patch is done: IDs from 1, with a gap."""
    shutil.copy2(src, dst)
    Path(dst).chmod(0o666)
    c = sqlite3.connect(str(dst))
    c.execute('CREATE TABLE Mod5812_Things (ID INTEGER PRIMARY KEY AUTOINCREMENT, Type TEXT NOT NULL UNIQUE)')
    c.executemany('INSERT INTO Mod5812_Things VALUES (?, ?)', [(1, 'THING_ONE'), (5, 'THING_FIVE')])
    c.commit()
    c.close()


def make_gap(src, dst):
    shutil.copy2(src, dst)
    c = sqlite3.connect(str(dst))
    c.execute("DELETE FROM Remapper WHERE name = 'Buildings'")
    c.execute('UPDATE Buildings SET ID = (SELECT MAX(ID) FROM Buildings) + 2 WHERE ID = 7')
    c.commit()
    c.close()


def make_second(src, dst):
    """dst = src in the state a second activation leaves it in. Returns (tables with gaps, rows of Remapper)."""
    shutil.copy2(src, dst)
    Path(dst).chmod(0o666)
    c = sqlite3.connect(str(dst))
    names = [r[0] for r in c.execute('SELECT name FROM Remapper ORDER BY rowid')]
    spread = 0
    for t in names:
        cols = {r[1]: r[5] for r in c.execute('PRAGMA table_info("%s")' % t)}
        ids = [r[0] for r in c.execute('SELECT ID FROM "%s" ORDER BY ID DESC' % t)] if cols.get('ID') == 1 else []
        if not ids or ids[-1] < 0:
            continue
        for i in ids:   # from the top down, so no ID is met twice: starts at 1, one more gap after every 10 rows
            c.execute('UPDATE "%s" SET ID = ? WHERE ID = ?' % t, (i + 1 + i // 10, i))
        spread += 1
    c.execute('DELETE FROM Remapper')
    leave_temp_sequence(c)
    c.execute(FILL)
    rows = c.execute('SELECT COUNT(*) FROM Remapper').fetchone()[0]
    c.commit()
    c.close()
    return spread, rows


def tables(path, skip=()):
    c = sqlite3.connect('file:%s?mode=ro' % Path(path).as_posix(), uri=True)
    names = [r[0] for r in c.execute("SELECT name FROM sqlite_master WHERE type='table' ORDER BY name")]
    out = {n: sorted(map(repr, c.execute('SELECT * FROM "%s"' % n))) for n in names if n not in skip}
    c.close()
    return out


def run(a, name, turns, extra):
    d = a.out / name
    # run_server.py turns the spec's names into IDs from the database file as it is, before the DLL has closed the gaps; the
    # EXE's menus do that afterwards. So every run takes the IDs from `first` (child mode below).
    cp = subprocess.run([sys.executable, '-I', '-X', 'utf8', __file__, '--child', str(a.db), '--turns', str(turns),
                         '--run', str(d), '--bin', str(a.bin), '--loc-db', str(a.loc_db), '--game-dir', str(a.game_dir)]
                        + [str(x) for x in extra], capture_output=True, text=True, encoding='utf-8', errors='replace')
    (a.out / (name + '.txt')).write_text(cp.stdout + cp.stderr, encoding='utf-8')
    return cp.returncode, d


def child(ids_db, argv):
    sys.path.insert(0, str(REPO / 'server'))
    import run_server
    resolve = run_server.resolve
    run_server.resolve = lambda spec, db, seeds: resolve(spec, Path(ids_db), seeds)
    sys.argv = [str(REPO / 'server' / 'run_server.py')] + argv
    return run_server.main()


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    for o in ('--bin', '--db', '--loc-db', '--game-dir', '--out'):
        ap.add_argument(o, type=Path, required=True)
    ap.add_argument('--second', type=Path)
    ap.add_argument('--expect-crash', action='store_true')
    ap.add_argument('--no-save', action='store_true')
    ap.add_argument('--gap-message', action='store_true')
    a = ap.parse_args(argv)
    a.out = a.out.resolve()
    if REPO in a.out.parents or a.out.exists() and any(a.out.iterdir()):
        print('--out must be a new or empty folder outside the repository')
        return 2
    a.out.mkdir(parents=True, exist_ok=True)
    failed = []

    def check(ok, what):
        print('%s  %s' % ('PASS' if ok else 'FAIL', what), flush=True)
        if not ok:
            failed.append(what)
        return ok

    first, second = a.db, a.second
    if second is None:
        first, second = a.out / 'first.db', a.out / 'second.db'
        make_first(a.db, first)
        n, rows = make_second(first, second)
        check(rows == 0 and n > 50, 'set-up: %d tables with gaps, Remapper filled by the shadowed statement: %d rows'
              % (n, rows))
    save = [] if a.no_save else ['--save-out', 'S5812']
    ids = {}
    for name, db in (('first', first), ('second', second)):
        code, d = run(a, name, 1, [SPEC, '--db', db] + save)
        if name == 'second' and a.expect_crash:
            log = (d / 'server.log').read_text(encoding='utf-8', errors='replace') if (d / 'server.log').exists() else ''
            hit = [x.split('] ', 1)[-1] for x in log.splitlines() if 'EXCEPTION 0xC0000005 in database' in x]
            check(code != 0 and hit, 'second: dies in the database phase, as expected of a DLL without the repair: %s'
                  % (hit or ['exit %d, no such line' % (code & 0xFFFFFFFF)])[0])
            break
        if check(code == 0, '%s: plays to turn 1 (exit %d)' % (name, code & 0xFFFFFFFF)):
            ids[name] = d
    if len(ids) == 2:
        skip = EXE_FILLED if a.second else ()
        want, got = (tables(ids[n] / 'db' / 'Civ5DebugDatabase.db', skip) for n in ('first', 'second'))
        diff = sorted(t for t in set(want) | set(got) if want.get(t) != got.get(t))
        check(not diff, 'the whole database of both: %d tables, %d rows, different: %s'
              % (len(want), sum(map(len, want.values())), ', '.join(diff) or 'none'))
        for name, other in (('first', 'second'), ('second', 'first')) if save else ():
            code, _ = run(a, 'load-%s-in-%s' % (name, other), 2,
                          ['--load', ids[name] / 'S5812.Civ5Save', '--db', first if other == 'first' else second])
            check(code == 0, "the save of '%s' loads in '%s' and plays a turn (exit %d)"
                  % (name, other, code & 0xFFFFFFFF))
    if a.gap_message:
        make_gap(first, a.out / 'gap.db')
        code, d = run(a, 'gap', 1, [SPEC, '--db', a.out / 'gap.db'])
        log = d / 'crashlogs' / 'CvAssert.log'
        said = [x.strip() for x in log.read_text(encoding='utf-8', errors='replace').splitlines()
                if 'table Buildings has no row with ID 7' in x] if log.exists() else []
        check(code != 0 and said, 'gap: the DLL says which ID is missing: %s' % (said or ['no such line'])[0][:200])
    print('run_second_activation_test: %s' % ('FAIL' if failed else 'PASS'))
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(child(sys.argv[2], sys.argv[3:]) if sys.argv[1:2] == ['--child'] else main())
