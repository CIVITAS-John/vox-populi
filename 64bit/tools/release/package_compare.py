#!/usr/bin/env python3
"""Compares two installed trees file for file by SHA-256 (ticket 5723, epic 5672; release-builds.md 37.4).

    python -I tools/release/package_compare.py <treeA> <treeB> [--exclude-default]

Walks both trees (links and junctions are never followed: one found is a difference, named) and matches files by
their path relative to the tree, in any letter case, as Windows does. Folders are not compared, only files.
--exclude-default leaves out exactly the 37.4 list, at any depth of the tree, and prints it with the result:
  <My Games>\\VP64\\install\\      the installer's own record and backups (any path with the folders VP64\\install\\)
  the logs                       any path with a folder named Logs, and any file *.log
  <cpdir>\\VP64\\vp64-package.json  the one reader-only file (37.3)
Exit 0 equal (EQUAL), 1 different (DIFFERENT, every path named: only in A, only in B, differs with both SHA-256),
2 usage (a tree that is not a folder, a bad argument).

Python standard library only. Written 2026-12-17 for this repository (GPL-3.0-or-later).
"""
from __future__ import annotations

import argparse
import hashlib
import os
import stat
import sys

EXIT_EQUAL, EXIT_DIFFERENT, EXIT_USAGE = 0, 1, 2

# (pattern as printed, what it is, test on the lower-case relative path's parts)
DEFAULT_EXCLUDES = (
    ('**\\VP64\\install\\**', "the installer's own record and backups (<My Games>\\VP64\\install\\)",
     lambda parts: any(parts[i] == 'vp64' and parts[i + 1] == 'install' for i in range(len(parts) - 2))),
    ('**\\Logs\\**', 'the logs (a folder named Logs)',
     lambda parts: 'logs' in parts[:-1]),
    ('**\\*.log', 'the logs (a file *.log)',
     lambda parts: parts[-1].endswith('.log')),
    ('**\\VP64\\vp64-package.json', "the reader-only file <cpdir>\\VP64\\vp64-package.json (37.3)",
     lambda parts: len(parts) >= 2 and parts[-2] == 'vp64' and parts[-1] == 'vp64-package.json'),
)


def excluded_by(rel: str, excludes) -> str:
    parts = rel.lower().split('\\')
    for pat, _what, test in excludes:
        if test(parts):
            return pat
    return ''


def is_link(path: str) -> bool:
    try:
        st = os.lstat(path)
    except OSError:
        return False
    if stat.S_ISLNK(st.st_mode):
        return True
    return bool(getattr(st, 'st_file_attributes', 0) & getattr(stat, 'FILE_ATTRIBUTE_REPARSE_POINT', 0x400))


def sha256_file(path: str) -> str:
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for chunk in iter(lambda: f.read(1 << 20), b''):
            h.update(chunk)
    return h.hexdigest()


def listing(root: str):
    """({lower rel: (rel, sha256)}, [links rel]) of a tree, links never followed."""
    files, links = {}, []
    for dirpath, dirnames, filenames in os.walk(root, followlinks=False):
        keep = []
        for d in dirnames:
            p = os.path.join(dirpath, d)
            if is_link(p):
                links.append(os.path.relpath(p, root).replace('/', '\\') + '\\')
            else:
                keep.append(d)
        dirnames[:] = sorted(keep)
        for f in sorted(filenames):
            p = os.path.join(dirpath, f)
            rel = os.path.relpath(p, root).replace('/', '\\')
            if is_link(p):
                links.append(rel)
                continue
            files[rel.lower()] = (rel, sha256_file(p))
    return files, links


def compare(a: str, b: str, excludes) -> tuple:
    """(lines, number of differences, files compared, files excluded)."""
    fa, la = listing(a)
    fb, lb = listing(b)
    out, diff, n_ex, n_cmp = [], 0, 0, 0
    for rel in sorted(set(la) | set(lb), key=str.lower):
        if excluded_by(rel.rstrip('\\'), excludes):
            continue
        out.append(f'link (not followed, not compared): {rel} in ' + ' and '.join(
            x for x, l in (('A', la), ('B', lb)) if rel in l))
        diff += 1
    for key in sorted(set(fa) | set(fb)):
        rel = (fa.get(key) or fb.get(key))[0]
        if excluded_by(rel, excludes):
            n_ex += 1
            continue
        if key not in fb:
            out.append(f'only in A: {rel} ({fa[key][1]})')
            diff += 1
        elif key not in fa:
            out.append(f'only in B: {rel} ({fb[key][1]})')
            diff += 1
        else:
            n_cmp += 1
            if fa[key][1] != fb[key][1]:
                out.append(f'differs: {rel} A {fa[key][1]} B {fb[key][1]}')
                diff += 1
    return out, diff, n_cmp, n_ex


class Parser(argparse.ArgumentParser):
    def error(self, message):
        self.print_usage(sys.stdout)
        print(f'RESULT: USAGE (exit {EXIT_USAGE}): {message}', flush=True)
        raise SystemExit(EXIT_USAGE)


def main(argv=None) -> int:
    ap = Parser(prog='package_compare.py', description=__doc__.split('\n\n')[0])
    ap.add_argument('tree_a')
    ap.add_argument('tree_b')
    ap.add_argument('--exclude-default', action='store_true', help='leave out exactly the 37.4 list')
    try:
        a = ap.parse_args(argv)
    except SystemExit as e:
        return e.code if isinstance(e.code, int) else EXIT_USAGE
    for t in (a.tree_a, a.tree_b):
        if not os.path.isdir(t) or is_link(t):
            print(f'RESULT: USAGE (exit {EXIT_USAGE}): {t} is not a folder', flush=True)
            return EXIT_USAGE
    excludes = DEFAULT_EXCLUDES if a.exclude_default else ()
    print(f'A: {os.path.abspath(a.tree_a)}')
    print(f'B: {os.path.abspath(a.tree_b)}')
    if excludes:
        print('excluded (release-builds.md 37.4, exactly these):')
        for pat, what, _t in excludes:
            print(f'  {pat}  {what}')
    else:
        print('excluded: nothing')
    lines, diff, n_cmp, n_ex = compare(a.tree_a, a.tree_b, excludes)
    for ln in lines:
        print(ln)
    if diff:
        print(f'RESULT: DIFFERENT: {diff} paths differ ({n_cmp} files in both, {n_ex} excluded)', flush=True)
        return EXIT_DIFFERENT
    print(f'RESULT: EQUAL: {n_cmp} files equal by SHA-256 ({n_ex} excluded)', flush=True)
    return EXIT_EQUAL


if __name__ == '__main__':
    sys.exit(main())
