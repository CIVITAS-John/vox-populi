"""The release live driver's tree compare after the installer's removal (ticket 5571).

    python -I tools/release/remove_compare.py BEFORE.tsv AFTER.tsv [--out FILE]

BEFORE and AFTER are listings of a test copy's My Games folder by
research/06-tooling-and-workflows/evidence/2600/treehash.py list (rows `F|D|L TAB sha256 TAB size TAB relpath`), taken
before the install and after the removal. A clean install, play and removal changes only the game's and the harness's
run outputs below; they are listed apart, by class, and do not count. Every other row added, removed or changed counts:
prints IDENTICAL (exit 0) or DIFFERENT (exit 1) outside the run outputs; exit 2 when a listing cannot be read.

The run outputs (paths relative to My Games, any case), from the live checks of 0.1b8h1 (5480) and 0.1b8h2 (5567):
  game caches         cache\\Civ5*Database.db, cache\\Localization-*.db (and their -journal): the game rebuilds them
  harness             cache\\luaexec_result.txt: the harness's Lua channel answer (cache\\luaexec.enabled counts)
  game logs           Logs\\<name>.log directly in Logs, except the compositor's shell_composite.* logs, which the
                      removal moves into Logs\\VP64\\old\\<stamp>\\ (one left in Logs counts)
  removal's old logs  Logs\\VP64\\old\\<stamp>\\ and what is in it: the removal's move of the compositor's logs
  run logs            Logs\\VP64\\run\\<run>\\ and what is in it: the server's and the proxy's logs of the play
  autosaves           Saves|ModdedSaves\\single\\auto\\AutoSave_*.Civ5Save: the play's autosaves (the driver's snapshot
                      puts the folder back by hash later)
  mod options         ModUserData\\*.db: the mods' options databases, written by the play
The folders Logs\\VP64\\, Logs\\VP64\\old\\, Logs\\VP64\\run\\, Saves|ModdedSaves\\single\\auto\\ and ModUserData\\ are
run outputs too when a first run creates them. Written 2026-12-13 for this repository (GPL-3.0-or-later).
"""
import argparse
import fnmatch
import sys

CLASSES = (
    ('game caches', ('cache\\civ5*database.db', 'cache\\civ5*database.db-journal',
                     'cache\\localization-*.db', 'cache\\localization-*.db-journal')),
    ('harness', ('cache\\luaexec_result.txt',)),
    ('game logs', ('logs\\*.log',)),
    ("removal's old logs", ('logs\\vp64\\old\\?*\\*', 'logs\\vp64\\old\\', 'logs\\vp64\\')),
    ('run logs', ('logs\\vp64\\run\\?*\\*', 'logs\\vp64\\run\\')),
    ('autosaves', ('saves\\single\\auto\\autosave_*.civ5save', 'moddedsaves\\single\\auto\\autosave_*.civ5save',
                   'saves\\single\\auto\\', 'moddedsaves\\single\\auto\\')),
    ('mod options', ('moduserdata\\*.db', 'moduserdata\\')),
)
NAMES = [c for c, _ in CLASSES]


def run_output_class(rel):
    """The class of run output that `rel` (a listing's relative path, folders end in a backslash) belongs to, or None
    when a difference there counts."""
    r = rel.replace('/', '\\').lower()
    for name, pats in CLASSES:
        for p in pats:
            if p.endswith('\\') and not p.endswith('*\\'):
                if r == p:
                    return name
                continue
            if not fnmatch.fnmatchcase(r, p):
                continue
            # one level only where the pattern says so: no backslash inside the part a single * stands for
            if name in ('game caches', 'game logs', 'mod options', 'autosaves') and r.count('\\') != p.count('\\'):
                continue
            if name == 'game logs' and r.split('\\')[-1].startswith('shell_composite.'):
                continue
            return name
    return None


def read(p):
    out = {}
    with open(p, encoding='utf-8') as f:
        for ln in f:
            ln = ln.rstrip('\n')
            if not ln:
                continue
            k, h, s, r = ln.split('\t')
            out[r] = (k, h, s)
    return out


def compare(before, after):
    """(counted lines, {class: [lines]}) of the differences between two listings."""
    counted, apart = [], {n: [] for n in NAMES}
    for r in sorted(set(before) | set(after), key=str.lower):
        b, c = before.get(r), after.get(r)
        if b == c:
            continue
        if b is None:
            t = 'ADDED   %s %s %s' % (c[0], c[1][:16], r)
        elif c is None:
            t = 'REMOVED %s %s %s' % (b[0], b[1][:16], r)
        else:
            t = 'CHANGED %s %s -> %s %s' % (b[0], b[1][:16], c[1][:16], r)
        cls = run_output_class(r)
        (counted if cls is None else apart[cls]).append(t)
    return counted, apart


def report(before_path, after_path, nb, na, counted, apart):
    n_apart = sum(len(v) for v in apart.values())
    text = ['before %s (%d rows), after %s (%d rows)' % (before_path, nb, after_path, na),
            '%s outside the run outputs: %d difference(s)' % ('IDENTICAL' if not counted else 'DIFFERENT',
                                                                len(counted))] + counted
    text.append('run outputs listed apart: %d difference(s) (%s)'
                % (n_apart, ', '.join('%s %d' % (n, len(apart[n])) for n in NAMES)))
    for n in NAMES:
        text += ['  [%s] %s' % (n, t) for t in apart[n]]
    return text


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('before')
    ap.add_argument('after')
    ap.add_argument('--out')
    a = ap.parse_args(argv)
    try:
        b, c = read(a.before), read(a.after)
    except (OSError, ValueError) as e:
        print('remove_compare: cannot read a listing: %s' % e, file=sys.stderr)
        return 2
    counted, apart = compare(b, c)
    text = report(a.before, a.after, len(b), len(c), counted, apart)
    if a.out:
        with open(a.out, 'w', encoding='utf-8', newline='\n') as f:
            f.write('\n'.join(text) + '\n')
    # stdout: the counted differences in full, the run outputs' first 20 lines
    head = 2 + len(counted) + 1
    shown = text[:head + 20]
    if len(text) > len(shown):
        shown.append('  ... %d more run output line(s)%s' % (len(text) - len(shown), ', see %s' % a.out if a.out else ''))
    sys.stdout.write('\n'.join(shown) + '\n')
    return 0 if not counted else 1


if __name__ == '__main__':
    sys.exit(main())
