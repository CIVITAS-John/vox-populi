#!/usr/bin/env python3
"""Read-only check that a VP64 release can go public (ticket 0992): its full build source and build inputs are on the
fork before anyone can download the installer.

    python -I tools/release/publish_check.py <release> --installer <exe> [--record <build-record.json>]
        [--fork URL] [--clone DIR] [--branch NAME] [--release-dir DIR] [--offline] [--gh gh]
        [--package DIR] [--keep-tip-outside PATH ...] [--descriptor FILE] [--require-package]
    python -I tools/release/publish_check.py <release> --package-out DIR [--require-package]

<release> is the GitHub release's tag on the fork (for example 0.1b5h3). The installer's build record (default:
build-record.json beside the installer, as tools/installer/build_installer.py writes it) gives the source tag the
installer's notice names (`source.tag`, export/x64-<rev7>), the branch the notice names (`source.branch`) and the x64 DLL
pin (`source.dll_commit`, else the works' `x64_commit`). The record counts only when its `exe.sha256` is the installer's.

Checks (one PASS or FAIL line each, and a NOTE line under a PASS that holds by an exception named below; exit 0 only
when every check passes, 1 when one fails, 2 on a usage error):

  record          the record belongs to this installer and this release, names an export tag and one pin
  installer-asset the release has the installer as an asset, byte-equal (by SHA-256) to the file given
  tag-on-fork     the export tag exists on the fork
  pin-on-fork     the pin commit can be fetched from the fork (offline: the clone's fork refs contain it)
  tag-tree        the tag's tree has 64bit/ with the build folders and files (REQUIRED_IN_PART and the record's
                  notice_paths, the folders the installer's notice names), and the DLL source; outside 64bit/ it is
                  exactly the pin's tree; 64bit/deps/dll.lock's `commit` is the pin. A record built before ticket 0993
                  (no notice_paths: 0.1b5h2 to 0.1b6h1) does not need 64bit/tools/installer/; a WARN line, not a
                  failure, names it when the tag lacks it and the record's notice.txt names it or cannot be read.
                  Kept paths (ticket 5407): a file outside 64bit/ that tools/export/package.py --keep-tip-outside laid
                  over the pin (the fork's own .github files, beta 8) may differ from the pin when the package says so:
                  --package DIR reads DIR/summary.txt's `kept-tip-outside` lines, and the tag's entry must be the one
                  the package recorded (blob and mode, or absence); --keep-tip-outside PATH names one without that
                  binding. A NOTE line names them; any other difference still fails
  tag-on-branch   the branch (--branch, else the record's source.branch, else master: the fork's release branch and
                  default branch since ticket 5114; x64 before) contains the tag's commit. Since the fork's org
                  rulesets (2026-12-10) master is the owner's merge commit of the release pull request, which contains it
  profile         64bit/tools/x64-dll/pgo/pgo.lock at the tag is for the pin; its profile (vp64-<pin9>.profdata) is a
                  release asset with the lock's SHA-256 and size and is in SHA256SUMS.txt with that SHA-256; the
                  `profile` line of 64bit/deps/dll.lock, when present, names the same SHA-256. Two exceptions, each
                  with a NOTE line (ticket 5407): (1) the descriptor's pgo_commit_override (release-builds.md 16) names
                  the pin: the profile of another commit built it (--descriptor FILE, else the descriptor at the tag,
                  64bit/tools/release/releases/<the record's VP tag>.json, else, since that folder is not exported,
                  tools/release/releases/<VP tag>.json of this repository at the record's works' tools_commit, the
                  take's cut); every other part of the check stays; (2) the release is declared without PGO by 64bit/deps/dll.lock at the tag, as
                  tools/release/stages/build.py reads it: `release-config = release`, or no release-config line and
                  no profile line (the VP 5.4.8 lock): no profile asset is needed. A profile line without a
                  release-config line is no declaration: the profile is checked
  sums            SHA256SUMS.txt is an asset, has a matching line for every other asset and names no file that is not one
  body            the release body names the source tag
  package         (ticket 5725, release-builds.md 37) for a release with vp64-package.json: the json is format 1 and
                  passes tools/release/package_reader.py's checks of the json for each of its packages; each package's
                  zip is an asset with the size and SHA-256 the json names, and its entries are exactly the json's
                  files and file_changes, each with its SHA-256 (package_reader.read_zip); the json's installer is the
                  release's one VP64-Patch-*.exe asset (name, size, SHA-256); the json, the installer, each zip and
                  each profile the json names have a line in the sums file of 37.1 (SHA256SUMS.txt, and also
                  VP64-PACKAGE-SHA256SUMS.txt when that asset is there: the second form 37.1 first allowed) with the
                  same SHA-256; the json's release.label is <release>. Every disagreement names the asset and both
                  values. A release without the json: a NOTE line, not counted, while PACKAGE_REQUIRED (this file) is
                  False and --require-package is not given; else a FAIL. Set PACKAGE_REQUIRED to True in the change
                  that ships the first release with the package.

--package-out DIR runs the package check alone, offline, on an installer --out folder (build_installer.py --out, which
runs tools/release/package.py): the folder's files stand for the release's assets; --installer, --clone and the record
are not needed. There a profile the json names without a sums line is a NOTE (the profile and its line are added at
publishing, D338); on a release it is a FAIL.

Where the facts come from:
  fork    online (default): `git ls-remote` on --fork (default: the release setting fork_url) for the tag and branch,
          then `git fetch` of the tag, the branch and the pin into the local clone --clone under refs/publish-check/
          only (no branch, tag or remote-tracking ref of the clone is touched). --offline: the clone alone stands for
          the fork (tags in refs/tags/, branches in refs/remotes/origin/ or refs/heads/); nothing is fetched.
  release online (default): `gh release view` and `gh release download` (SHA256SUMS.txt, and an asset whose digest
          GitHub does not give) on the fork's repository; drafts included. --release-dir DIR (required with
          --offline): DIR/release.json in `gh release view --json tagName,isDraft,body,assets` form, and the asset
          files in DIR (a file's own SHA-256 is used where it is there, else the asset's `digest`).

Nothing is ever pushed, published, uploaded or deleted. The order of a release (research/06-tooling-and-workflows/
release-builds.md sections 15 and 23; runbook 1.13a): push the export commit to a release branch (and x64) with its
export tag, open the pull request into master, the owner merges it with a merge commit, attach the assets to the DRAFT
release (its tag is created by the owner when the draft is published), run this check, and publish only when it exits 0.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import shutil
import stat
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent           # this repository: the descriptor at the take's cut (load_override)

EXPORT_TAG_RE = re.compile(r'^export/x64-[0-9a-f]{7}$')
# The release branch when neither --branch nor the record's source.branch names one: the fork's master since ticket
# 5114 (the default branch, which outside pull requests go to; x64 before, kept in lockstep until it is retired).
DEFAULT_BRANCH = 'master'
SHA40_RE = re.compile(r'^[0-9a-f]{40}$')
SHA256_RE = re.compile(r'^[0-9a-f]{64}$')
SUMS_LINE_RE = re.compile(r'^([0-9a-fA-F]{64}) [ *](.+)$')
LOCK_LINE_RE = re.compile(r'^([a-z][a-z0-9-]*)\s*=\s*(.*?)\s*$')
GITHUB_RE = re.compile(r'^https://github\.com/([A-Za-z0-9_.-]+)/([A-Za-z0-9_.-]+?)(?:\.git)?/?$')

SUMS = 'SHA256SUMS.txt'
PART = '64bit'
DLL_SOURCE = 'CvGameCoreDLL_Expansion2'
PGO_LOCK = 'tools/x64-dll/pgo/pgo.lock'        # under 64bit/
DLL_LOCK = 'deps/dll.lock'                      # under 64bit/
# The folders the installer's notice names (tools/installer/notices.py NOTICE_PATHS) and the two lock files of the DLL
# build. A build record that keeps the notice's list (`notice_paths`, ticket 0993) adds every folder of that list.
REQUIRED_IN_PART = ('server', 'proxy', 'ipc', 'shell', 'tools/x64-dll', 'tools/installer', DLL_LOCK, PGO_LOCK)
# Ticket 0993: no export before 0993 carried 64bit/tools/installer/ (found by this check on 0.1b5h3, 2026-11-30, ticket
# 0992), though the notices of 0.1b5h2 and 0.1b5h3 name it. A record without `notice_paths` was built before 0993:
# for it these folders are not required, and a WARN line names one the tag lacks when the notice beside the record
# (notice.txt, bound by the record's notice_sha256) names it, or when that notice cannot be read.
LEGACY_NOTICE_ONLY = ('tools/installer',)
NOTICE_FILE = 'notice.txt'      # beside build-record.json (tools/installer/build_installer.py)
REF_NS = 'refs/publish-check'
# Ticket 5407: tools/export/package.py's summary.txt names each --keep-tip-outside path with the tip's entry:
# "kept-tip-outside\t<path>  (the tip's <blob12>, mode <mode>)" or "... (the tip's absence)".
PACKAGE_SUMMARY = 'summary.txt'
KEPT_LINE_RE = re.compile(r"^kept-tip-outside\t(.+?)  \(the tip's (?:([0-9a-f]{7,40}), mode ([0-7]{6})|absence)\)\s*$")
KEPT_ANY = 'any'                # a path named by --keep-tip-outside alone: no recorded entry to compare
DESCRIPTORS = 'tools/release/releases'  # under 64bit/: the release descriptors (<VP tag>.json), exported
HEX40_RE = re.compile(r'^[0-9a-f]{40}$')
# Ticket 5725 (release-builds.md 37): the package manifest, the second sums file 37.1 first allowed, the installer's
# asset name as the launcher takes it (37.2a: prefix VP64-Patch-, suffix .exe), and the switch that makes a release
# without the manifest a FAIL: False until the first release that ships vp64-package.json (that change sets it True).
PACKAGE_JSON = 'vp64-package.json'
PACKAGE_SUMS = 'VP64-PACKAGE-SHA256SUMS.txt'
EXE_ASSET_RE = re.compile(r'^VP64-Patch-.+\.exe$')
PACKAGE_REQUIRED = False


class Usage(Exception):
    """A usage or setup error: exit 2, nothing checked."""


# ------------------------------------------------------------------------------------------------- small helpers

def sha256_file(p: Path) -> str:
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for block in iter(lambda: f.read(1 << 20), b''):
            h.update(block)
    return h.hexdigest()


def parse_lock(text: str) -> dict:
    """`key = value` lines of a lock file at column 0; the first line of a key wins (later sections such as
    release-old repeat keys); comment and continuation lines are skipped."""
    out = {}
    for line in text.splitlines():
        if not line or line[0] in '#; \t':
            continue
        m = LOCK_LINE_RE.match(line)
        if m and m.group(1) not in out:
            out[m.group(1)] = m.group(2)
    return out


def parse_profile_line(value: str) -> dict:
    """deps/dll.lock's `profile = sha256 <hex> bytes <n> pin <sha> name <file>` as a dict."""
    words = value.split()
    return {words[i]: words[i + 1] for i in range(0, len(words) - 1, 2)}


def parse_sums(text: str):
    """({name: sha256}, [bad lines]) of a sha256sum-format file."""
    sums, bad = {}, []
    for n, line in enumerate(text.splitlines(), 1):
        if not line.strip():
            continue
        m = SUMS_LINE_RE.match(line.rstrip('\r'))
        if not m:
            bad.append(f'line {n} is not "<sha256>  <name>"')
            continue
        name = m.group(2).strip()
        if name in sums:
            bad.append(f'line {n} names {name} a second time')
            continue
        sums[name] = m.group(1).lower()
    return sums, bad


def parse_kept(text: str) -> dict:
    """{path: (mode, blob prefix) or None (the tip's absence)} of the kept-tip-outside lines of package.py's
    summary.txt (ticket 5407)."""
    out = {}
    for line in text.splitlines():
        m = KEPT_LINE_RE.match(line.rstrip('\r'))
        if m:
            out[m.group(1)] = (m.group(3), m.group(2)) if m.group(2) else None
    return out


def kept_path(value: str) -> str:
    """A kept path, normalised as package.py does (forward slashes, no leading './' or '/'); one under 64bit/ or
    naming nothing is a usage error."""
    p = value.replace('\\', '/').strip()
    while p.startswith('./') or p.startswith('/'):
        p = p[2:] if p.startswith('./') else p[1:]
    p = p.rstrip('/')
    if not p or '..' in p.split('/'):
        raise Usage(f'--keep-tip-outside {value!r}: not a file path')
    if p == PART or p.startswith(PART + '/'):
        raise Usage(f'--keep-tip-outside {value}: under {PART}/, which the export itself writes')
    return p


def read_kept(package, names) -> dict:
    """The kept paths: --package DIR's summary.txt lines (bound to the entry the package recorded), then each
    --keep-tip-outside PATH not already there (KEPT_ANY)."""
    kept = {}
    if package is not None:
        s = Path(package) / PACKAGE_SUMMARY
        if not s.is_file():
            raise Usage(f'--package: no {PACKAGE_SUMMARY} in the folder (the export package tools/export/package.py made)')
        kept = {kept_path(p): v for p, v in parse_kept(s.read_text(encoding='utf-8', errors='replace')).items()}
    for n in names or []:
        kept.setdefault(kept_path(n), KEPT_ANY)
    return kept


def _rmtree(p: Path):
    """Remove a folder git wrote (its pack files are read-only on Windows)."""
    def unlock(func, path, _exc):
        try:
            os.chmod(path, stat.S_IWRITE)
            func(path)
        except OSError:
            pass
    shutil.rmtree(p, onerror=unlock)


def digest_sha256(asset: dict):
    d = asset.get('digest') or ''
    if d.startswith('sha256:') and SHA256_RE.match(d[7:].lower()):
        return d[7:].lower()
    return None


class Report:
    def __init__(self, out=None):
        self.rows = []
        self.noted = []
        self.out = out or sys.stdout

    def add(self, ok: bool, check: str, text: str):
        self.rows.append((ok, check, text))
        print(f'{"PASS" if ok else "FAIL"} {check}: {text}', file=self.out)

    def warn(self, check: str, text: str):
        print(f'WARN {check}: {text}', file=self.out)

    def note(self, check: str, text: str):
        """Ticket 5407: why a check passed by a named exception (kept paths, a PGO override, a release without PGO)."""
        self.noted.append(check)
        print(f'NOTE {check}: {text}', file=self.out)

    def passed(self) -> bool:
        return bool(self.rows) and all(ok for ok, _, _ in self.rows)


# ------------------------------------------------------------------------------------------------- the fork

class Fork:
    """The fork's refs and objects, read through a local clone. Online: refs from `git ls-remote <url>` and objects
    fetched into the clone under refs/publish-check/. Offline: the clone's own refs."""

    def __init__(self, clone: Path, url, offline: bool):
        self.clone, self.url, self.offline = clone, url, offline
        self.fetched = {}

    def git(self, *a, check=True):
        r = subprocess.run(['git', '-C', str(self.clone)] + [str(x) for x in a], capture_output=True, text=True,
                           encoding='utf-8', errors='replace')
        if check and r.returncode != 0:
            raise Usage(f'git {" ".join(str(x) for x in a[:2])} failed in the clone: {r.stderr.strip()[:300]}')
        return r

    def _remote_refs(self, *patterns) -> dict:
        r = subprocess.run(['git', 'ls-remote', str(self.url)] + list(patterns), capture_output=True, text=True,
                           encoding='utf-8', errors='replace')
        if r.returncode != 0:
            raise Usage(f'git ls-remote on the fork failed: {r.stderr.strip()[:300]}')
        refs = {}
        for line in r.stdout.splitlines():
            sha, _, ref = line.partition('\t')
            refs[ref.strip()] = sha.strip()
        return refs

    def commit_of(self, rev: str):
        r = self.git('rev-parse', '--verify', '-q', f'{rev}^{{commit}}', check=False)
        return r.stdout.strip() if r.returncode == 0 else None

    def tag(self, tag: str):
        """The commit the tag names on the fork, or None."""
        if self.offline:
            return self.commit_of(f'refs/tags/{tag}')
        refs = self._remote_refs(f'refs/tags/{tag}', f'refs/tags/{tag}^{{}}')
        remote = refs.get(f'refs/tags/{tag}^{{}}') or refs.get(f'refs/tags/{tag}')
        if not remote:
            return None
        self.git('fetch', '--no-tags', '--quiet', self.url, f'+refs/tags/{tag}:{REF_NS}/tags/{tag}')
        got = self.commit_of(f'{REF_NS}/tags/{tag}')
        if got != remote:
            raise Usage(f'the tag {tag} moved on the fork while it was fetched ({remote[:12]} -> {got})')
        return got

    def branch(self, branch: str):
        """The fork branch's tip commit, or None."""
        if self.offline:
            return self.commit_of(f'refs/remotes/origin/{branch}') or self.commit_of(f'refs/heads/{branch}')
        remote = self._remote_refs(f'refs/heads/{branch}').get(f'refs/heads/{branch}')
        if not remote:
            return None
        self.git('fetch', '--no-tags', '--quiet', self.url, f'+refs/heads/{branch}:{REF_NS}/heads/{branch}')
        got = self.commit_of(f'{REF_NS}/heads/{branch}')
        if got != remote:
            raise Usage(f'the branch {branch} moved on the fork while it was fetched ({remote[:12]} -> {got})')
        return got

    def pin_public(self, pin: str) -> tuple:
        """(on the fork, how it was decided). Online: a fetch of the commit alone (depth 1, no trees or blobs where the
        server filters) by its id from the fork into a NEW EMPTY repository, so the answer is the fork's: a fetch into
        the clone would succeed from the clone's own objects without asking the fork (found by the tests, 2026-11-30).
        GitHub serves a commit by id when the repository reaches it [I]. Offline: a fork ref of the clone
        (refs/remotes/origin/*, refs/tags/*) contains it. Then the pin is fetched into the clone (REF_NS/pin) when
        it lacks it, for the tree check."""
        if self.offline:
            if not self.commit_of(pin):
                return False, 'not in the clone'
            r = self.git('for-each-ref', '--format=%(refname)', '--contains', pin,
                         'refs/remotes/origin', 'refs/tags', check=False)
            refs = [x for x in r.stdout.split() if not x.endswith('/HEAD')]
            return bool(refs), (f'contained in {refs[0]}' if refs else 'no fork ref of the clone contains it')
        probe = Path(tempfile.mkdtemp(prefix='publish-check-probe-'))
        try:
            subprocess.run(['git', 'init', '-q', '--bare', str(probe)], capture_output=True, check=True)
            r = subprocess.run(['git', '-C', str(probe), 'fetch', '--no-tags', '--quiet', '--depth', '1',
                                '--filter=tree:0', str(self.url), pin], capture_output=True, text=True,
                               encoding='utf-8', errors='replace')
            on_fork = r.returncode == 0
            why = (r.stderr.strip().splitlines() or ['?'])[-1]
        finally:
            _rmtree(probe)
        if not on_fork:
            return False, f'the fork does not serve it by its id ({why[:200]})'
        if not self.commit_of(pin):
            self.git('fetch', '--no-tags', '--quiet', self.url, f'+{pin}:{REF_NS}/pin', check=False)
        return True, 'the fork serves it by its id'

    def is_ancestor(self, a: str, b: str) -> bool:
        return self.git('merge-base', '--is-ancestor', a, b, check=False).returncode == 0

    def top_tree(self, commit: str) -> dict:
        r = self.git('ls-tree', '-z', commit)
        out = {}
        for entry in r.stdout.split('\0'):
            if entry:
                meta, _, name = entry.partition('\t')
                out[name] = meta
        return out

    def diff_paths(self, a: str, b: str) -> list:
        """Every path (recursive, renames off) whose entry differs between the commits a and b."""
        r = self.git('-c', 'core.quotepath=false', 'diff-tree', '-r', '--no-renames', '--name-only', '-z', a, b)
        return [p for p in r.stdout.split('\0') if p]

    def entry(self, commit: str, path: str):
        """(mode, object id) of the path at the commit, or None when it has no such entry."""
        r = self.git('ls-tree', '-z', '--full-tree', commit, '--', path, check=False)
        for rec in r.stdout.split('\0'):
            meta, _, name = rec.partition('\t')
            if name == path:
                mode, _, sha = meta.split()
                return mode, sha
        return None

    def exists(self, commit: str, path: str) -> bool:
        return self.git('cat-file', '-e', f'{commit}:{path}', check=False).returncode == 0

    def show(self, commit: str, path: str):
        r = self.git('show', f'{commit}:{path}', check=False)
        return r.stdout if r.returncode == 0 else None


# ------------------------------------------------------------------------------------------------- the release

class Release:
    def __init__(self, tag_name, is_draft, body, assets, sums_text):
        self.tag_name, self.is_draft, self.body = tag_name, is_draft, body or ''
        self.assets = assets            # {name: {'size': int|None, 'sha256': str|None}}
        self.sums_text = sums_text      # None when SHA256SUMS.txt is not an asset or could not be read
        self.path_of = lambda name: None   # ticket 5725: an asset's file (read only), None when it cannot be had


def _assets_from_json(items, files_dir: Path = None) -> dict:
    out = {}
    for a in items or []:
        name = a.get('name')
        if not name:
            continue
        sha = None
        if files_dir is not None and (files_dir / name).is_file():
            sha = sha256_file(files_dir / name)
        out[name] = {'size': a.get('size'), 'sha256': sha or digest_sha256(a)}
    return out


def release_from_dir(d: Path, name: str) -> Release:
    j = d / 'release.json'
    if not j.is_file():
        raise Usage(f'--release-dir: no release.json in the folder (gh release view {name} --json '
                    'tagName,isDraft,body,assets > release.json)')
    try:
        rel = json.loads(j.read_text(encoding='utf-8'))
    except ValueError as e:
        raise Usage(f'--release-dir: release.json is not JSON ({e})')
    assets = _assets_from_json(rel.get('assets'), d)
    sums = (d / SUMS).read_text(encoding='utf-8', errors='replace') if (SUMS in assets and (d / SUMS).is_file()) else None
    r = Release(rel.get('tagName', name), bool(rel.get('isDraft')), rel.get('body'), assets, sums)
    r.path_of = lambda n: (d / n) if n in assets and (d / n).is_file() else None
    return r


def run_gh(gh: str, args: list) -> subprocess.CompletedProcess:
    return subprocess.run([gh] + args, capture_output=True, text=True, encoding='utf-8', errors='replace')


def release_from_gh(gh: str, repo: str, name: str, tmp: Path) -> Release:
    r = run_gh(gh, ['release', 'view', name, '--repo', repo, '--json', 'tagName,isDraft,body,assets'])
    if r.returncode != 0:
        raise Usage(f'gh release view {name} failed: {r.stderr.strip()[:300]}')
    try:
        rel = json.loads(r.stdout)
    except ValueError as e:
        raise Usage(f'gh release view {name}: no JSON ({e})')
    items = rel.get('assets') or []
    wanted = [a['name'] for a in items if a.get('name') and (a['name'] == SUMS or not digest_sha256(a))]
    for w in wanted:
        d = run_gh(gh, ['release', 'download', name, '--repo', repo, '--pattern', w, '--dir', str(tmp), '--clobber'])
        if d.returncode != 0:
            raise Usage(f'gh release download {name} --pattern {w} failed: {d.stderr.strip()[:300]}')
    assets = _assets_from_json(items, tmp)
    sums = (tmp / SUMS).read_text(encoding='utf-8', errors='replace') if (tmp / SUMS).is_file() else None
    r = Release(rel.get('tagName', name), bool(rel.get('isDraft')), rel.get('body'), assets, sums)

    def path_of(n):
        """Ticket 5725: the asset downloaded on demand (read only: gh release download into the temporary folder)."""
        if n not in assets:
            return None
        if not (tmp / n).is_file():
            d = run_gh(gh, ['release', 'download', name, '--repo', repo, '--pattern', n, '--dir', str(tmp), '--clobber'])
            if d.returncode != 0 or not (tmp / n).is_file():
                return None
        return tmp / n
    r.path_of = path_of
    return r


# ------------------------------------------------------------------------------------------------- the checks

def read_record(path: Path) -> dict:
    if not path.is_file():
        raise Usage(f'no build record at {path.name} beside the installer (give --record)')
    try:
        return json.loads(path.read_text(encoding='utf-8'))
    except ValueError as e:
        raise Usage(f'the build record is not JSON ({e})')


def check_record(rep: Report, name: str, installer: Path, inst_sha: str, record: dict):
    """(tag, pin, branch) from the record, or (None, None, None) after a FAIL line."""
    problems = []
    exe = record.get('exe') or {}
    if exe.get('sha256') != inst_sha:
        problems.append(f'its exe.sha256 {str(exe.get("sha256"))[:12]} is not the installer\'s {inst_sha[:12]}')
    if exe.get('file') and exe.get('file') != installer.name:
        problems.append(f'its exe.file {exe.get("file")} is not {installer.name}')
    if record.get('release') != name:
        problems.append(f'its release is {record.get("release")!r}, not {name!r}')
    src = record.get('source') or {}
    tag = src.get('tag')
    if not tag:
        problems.append('its source names no export tag (built with --source-commit or as a test build; a release '
                        'names --source-tag export/x64-<rev7>)')
    elif not EXPORT_TAG_RE.match(tag):
        problems.append(f'its source tag {tag!r} is not export/x64-<rev7>')
    np = record.get('notice_paths')
    if np is not None and not (isinstance(np, list) and all(isinstance(p, str) and p and '..' not in p for p in np)):
        problems.append(f'its notice_paths {np!r} is not a list of folder names')
    pins = {w.get('x64_commit') for w in (record.get('works') or {}).values() if isinstance(w, dict)} - {None}
    pin = src.get('dll_commit') or (next(iter(pins)) if len(pins) == 1 else None)
    if not pin or not SHA40_RE.match(pin):
        problems.append(f'no single x64 pin (source.dll_commit {src.get("dll_commit")!r}, works {sorted(pins)})')
    elif pins and pins != {pin}:
        problems.append(f'source.dll_commit {pin[:12]} differs from the works\' x64_commit {sorted(p[:12] for p in pins)}')
    if problems:
        rep.add(False, 'record', '; '.join(problems))
        return None, None, None
    branch = src.get('branch') or DEFAULT_BRANCH
    rep.add(True, 'record', f'{installer.name} {inst_sha[:12]}, release {name}, source tag {tag}, branch {branch}, '
                            f'pin {pin[:12]}')
    return tag, pin, branch


def part_paths(record: dict, record_path: Path) -> tuple:
    """(the paths 64bit/ must hold, {path: why} of folders only warned about) for this build record (ticket 0993).
    A record with `notice_paths` (built since 0993): REQUIRED_IN_PART and every folder the notice names. A record
    without it (built before 0993): REQUIRED_IN_PART less LEGACY_NOTICE_ONLY; each of those is warned about when the
    record's notice (notice.txt beside it, its SHA-256 the record's notice_sha256) names it or cannot be read."""
    np = record.get('notice_paths')
    if isinstance(np, list):
        return tuple(dict.fromkeys(list(REQUIRED_IN_PART) + [p.strip('/') for p in np])), {}
    need = tuple(p for p in REQUIRED_IN_PART if p not in LEGACY_NOTICE_ONLY)
    nf = record_path.parent / NOTICE_FILE
    text = None
    if nf.is_file() and record.get('notice_sha256') and sha256_file(nf) == record.get('notice_sha256'):
        text = nf.read_text(encoding='utf-8', errors='replace')
    warn = {}
    for p in LEGACY_NOTICE_ONLY:
        if text is None:
            warn[p] = (f'the record (built before ticket 0993) has no notice_paths and its {NOTICE_FILE} cannot be '
                       'read (missing, or not the notice_sha256 it names)')
        elif f'{p}/' in text:
            warn[p] = 'its notice names it (a build from before ticket 0993, which exported it)'
    return need, warn


def check_installer_asset(rep: Report, rel: Release, installer: Path, inst_sha: str):
    a = rel.assets.get(installer.name)
    if not a:
        rep.add(False, 'installer-asset', f'the release has no asset {installer.name}')
    elif a['sha256'] != inst_sha:
        rep.add(False, 'installer-asset', f'the asset {installer.name} is {str(a["sha256"])[:12]}, the installer given '
                                          f'is {inst_sha[:12]}')
    else:
        rep.add(True, 'installer-asset', f'{installer.name} attached, SHA-256 {inst_sha[:12]}')


def kept_differences(fork: Fork, tc: str, pin: str, kept: dict) -> tuple:
    """(paths outside 64bit/ where the tag differs from the pin and that no kept path covers, the kept paths among the
    differences, problems of those kept paths: the tag's entry is not the one the package recorded)."""
    differ = [p for p in fork.diff_paths(pin, tc) if p != PART and not p.startswith(PART + '/')]
    unkept = [p for p in differ if p not in kept]
    used = [p for p in differ if p in kept]
    bad = []
    for p in used:
        want, got = kept[p], fork.entry(tc, p)
        if want == KEPT_ANY:
            continue
        if want is None:
            if got is not None:
                bad.append(f'{p} is {got[1][:12]} at the tag, the package kept the tip\'s absence')
        elif got is None:
            bad.append(f'{p} is absent at the tag, the package kept {want[1][:12]}')
        elif not got[1].startswith(want[1]):
            bad.append(f'{p} is {got[1][:12]} at the tag, the package kept {want[1][:12]}')
        elif got[0] != want[0]:
            bad.append(f'{p} has mode {got[0]} at the tag, the package kept mode {want[0]}')
    return unkept, used, bad


def kept_text(p: str, want) -> str:
    if want == KEPT_ANY:
        return f'{p} (named by --keep-tip-outside)'
    return f'{p} (the tip\'s ' + (f'{want[1][:12]}, mode {want[0]}' if want else 'absence') + ')'


def check_fork(rep: Report, fork: Fork, tag: str, pin: str, branch: str, need=REQUIRED_IN_PART, warn=None,
               kept=None):
    """The checks of the build source on the fork; returns the tag's commit (None when the tag is missing). need and
    warn: part_paths(); kept: read_kept() (ticket 5407)."""
    warn = warn or {}
    kept = kept or {}
    used = []
    tc = fork.tag(tag)
    if not tc:
        rep.add(False, 'tag-on-fork', f'the tag {tag} is not on the fork (push the export commit and its tag first)')
    else:
        rep.add(True, 'tag-on-fork', f'{tag} -> {tc[:12]}')

    public, how = fork.pin_public(pin)
    rep.add(public, 'pin-on-fork', f'the x64 pin {pin[:12]}: {how}')

    if tc:
        problems = []
        tree = fork.top_tree(tc)
        if PART not in tree or ' tree ' not in tree[PART]:
            problems.append(f'no {PART}/ folder')
        else:
            missing = [p for p in need if not fork.exists(tc, f'{PART}/{p}')]
            if missing:
                problems.append(f'{PART}/ lacks {", ".join(missing)}')
        if DLL_SOURCE not in tree:
            problems.append(f'no DLL source folder {DLL_SOURCE}/')
        if fork.commit_of(pin):
            unkept, used, bad = kept_differences(fork, tc, pin, kept)
            if unkept:
                shown = ', '.join(unkept[:5]) + (f' (+{len(unkept) - 5})' if len(unkept) > 5 else '')
                problems.append(f'outside {PART}/ the tree is not the pin\'s: {shown}'
                                + (' (no kept path of the package covers it)' if kept else ''))
            problems += [f'a kept path: {b}' for b in bad]
        else:
            problems.append(f'the pin {pin[:12]} is not in the clone, so the DLL source cannot be compared')
        dll_lock = fork.show(tc, f'{PART}/{DLL_LOCK}')
        if dll_lock is not None:
            lc = parse_lock(dll_lock).get('commit')
            if lc != pin:
                problems.append(f'{PART}/{DLL_LOCK} pins {str(lc)[:12]}, the release names {pin[:12]}')
        for p, why in warn.items():
            if PART in tree and not fork.exists(tc, f'{PART}/{p}'):
                rep.warn('notice-paths', f'the tag has no {PART}/{p}/: {why}; not a failure for such a build '
                                         '(ticket 0993)')
        if problems:
            rep.add(False, 'tag-tree', '; '.join(problems))
        elif used:
            rep.add(True, 'tag-tree', f'{PART}/ with {len(need)} build paths; outside it the pin {pin[:12]}\'s tree '
                                      f'but for {len(used)} kept path(s) (NOTE); {DLL_LOCK} pins it')
            rep.note('tag-tree', f'outside {PART}/ the tag differs from the pin {pin[:12]} only in what the export '
                                 'package kept from the public tip (tools/export/package.py --keep-tip-outside: the '
                                 'fork\'s own files the pin lacks): '
                                 + ', '.join(kept_text(p, kept[p]) for p in used))
        else:
            rep.add(True, 'tag-tree', f'{PART}/ with {len(need)} build paths; outside it the pin '
                                      f'{pin[:12]}\'s tree exactly ({len(tree) - 1} entries); {DLL_LOCK} pins it')
    else:
        rep.add(False, 'tag-tree', 'not checked: the tag is missing')

    bc = fork.branch(branch)
    if not bc:
        rep.add(False, 'tag-on-branch', f'the branch {branch} is not on the fork')
    elif tc and fork.is_ancestor(tc, bc):
        rep.add(True, 'tag-on-branch', f'{branch} {bc[:12]} contains {tag}')
    elif tc:
        rep.add(False, 'tag-on-branch', f'{branch} {bc[:12]} does not contain {tag} {tc[:12]} (push the export to '
                                        f'{branch})')
    else:
        rep.add(False, 'tag-on-branch', f'{branch} {bc[:12]}: nothing to contain (the tag is missing)')
    return tc


def without_pgo(dll_lock_text):
    """Ticket 5407: why 64bit/deps/dll.lock at the tag declares a build without PGO (tools/release/stages/build.py
    x64_config: the lock's release-config, else release; release-pgo needs the lock's profile line), or None."""
    if dll_lock_text is None:
        return None
    lock = parse_lock(dll_lock_text)
    cfg = (lock.get('release-config') or '').strip()
    if cfg == 'release':
        return 'release-config = release'
    if not cfg and not lock.get('profile'):
        return 'no release-config and no profile line, so the build stage takes a plain release'
    return None


def vp_tag_of(record: dict):
    tags = {w.get('tag') for w in (record.get('works') or {}).values() if isinstance(w, dict)} - {None}
    return next(iter(tags)) if len(tags) == 1 else None


def tools_commit_of(record: dict):
    tcs = {w.get('tools_commit') for w in (record.get('works') or {}).values() if isinstance(w, dict)} - {None}
    return next(iter(tcs)) if len(tcs) == 1 else None


def repo_show(rev: str, path: str):
    """The file at a revision of this repository (ROOT), or None."""
    r = subprocess.run(['git', '-C', str(ROOT), 'show', f'{rev}:{path}'], capture_output=True, text=True,
                       encoding='utf-8', errors='replace')
    return r.stdout if r.returncode == 0 else None


def load_override(fork: Fork, tc: str, record: dict, descriptor) -> tuple:
    """(the descriptor's pgo_commit_override {commit, ruling} or None, where it was read, a problem or None). The
    descriptor: --descriptor FILE; else the one at the tag (64bit/tools/release/releases/<the works' VP tag>.json,
    when the export carries it); else the one in this repository at the works' tools_commit (the take's cut, which
    built the release: tools/release/releases/ is not exported, found on 0.1b8, 2026-12-10)."""
    if descriptor is not None:
        where = f'--descriptor {Path(descriptor).name}'
        try:
            text = Path(descriptor).read_text(encoding='utf-8')
        except OSError as e:
            return None, where, f'the descriptor {where} cannot be read ({e})'
    else:
        vp = vp_tag_of(record)
        if not vp:
            return None, None, None
        where = f'{PART}/{DESCRIPTORS}/{vp}.json at the tag'
        text = fork.show(tc, f'{PART}/{DESCRIPTORS}/{vp}.json')
        cut = tools_commit_of(record)
        if text is None and cut:
            where = f'{DESCRIPTORS}/{vp}.json at the take\'s cut {cut[:12]} (the record\'s tools_commit) here'
            text = repo_show(cut, f'{DESCRIPTORS}/{vp}.json')
        if text is None:
            return None, None, None
    try:
        ov = json.loads(text).get('pgo_commit_override')
    except (ValueError, AttributeError) as e:
        return None, where, f'the descriptor {where} is not JSON ({e})'
    if ov is None:
        return None, where, None
    if (not isinstance(ov, dict) or not HEX40_RE.match(str(ov.get('commit'))) or not isinstance(ov.get('ruling'), str)
            or not ov['ruling'].strip()):
        return None, where, f'the descriptor {where} has a pgo_commit_override that is not {{commit, ruling}}'
    return ov, where, None


def check_profile(rep: Report, fork: Fork, tc, pin, rel: Release, sums: dict, record=None, descriptor=None):
    if not tc:
        rep.add(False, 'profile', f'no tag, so no {PART}/{PGO_LOCK} to read')
        return
    text = fork.show(tc, f'{PART}/{PGO_LOCK}')
    dll_lock = fork.show(tc, f'{PART}/{DLL_LOCK}')
    off = without_pgo(dll_lock)
    if off:
        other = parse_lock(text).get('pin') if text is not None else None
        rep.add(True, 'profile', f'no profile needed: the x64 DLL is built without PGO (NOTE)')
        rep.note('profile', f'a release without PGO, as {PART}/{DLL_LOCK} at the tag declares ({off}; '
                            'tools/release/stages/build.py): no vp64-<pin9>.profdata asset is needed for the pin '
                            f'{pin[:12]}' + (f'; {PART}/{PGO_LOCK} at the tag belongs to another build (pgo.lock is '
                                             f'for {other[:12]})' if other and other != pin else ''))
        return
    if text is None:
        rep.add(False, 'profile', f'the tag has no {PART}/{PGO_LOCK}')
        return
    lock = parse_lock(text)
    lpin, lname, lsha, lbytes = lock.get('pin'), lock.get('profile'), (lock.get('sha256') or '').lower(), lock.get('bytes')
    problems, note = [], None
    if lpin != pin:
        ov, where, err = load_override(fork, tc, record or {}, descriptor)
        mismatch = f'pgo.lock is for {str(lpin)[:12]}, the release\'s pin is {pin[:12]}'
        if err:
            problems.append(f'{mismatch}; {err}')
        elif ov and ov['commit'] == pin:
            note = (f'PGO COMMIT OVERRIDE ({ov["ruling"]}): the profile trained on {str(lpin)[:9]} built the pin '
                    f'{pin[:9]}, as the descriptor\'s pgo_commit_override allows ({where}; release-builds.md 16)')
        elif ov:
            problems.append(f'{mismatch} (the descriptor\'s pgo_commit_override names {ov["commit"][:12]}, not the '
                            f'pin; {where})')
        else:
            problems.append(mismatch)
    if not lname or not SHA256_RE.match(lsha):
        rep.add(False, 'profile', '; '.join(problems + ['pgo.lock has no profile name and SHA-256']))
        return
    a = rel.assets.get(lname)
    if not a:
        problems.append(f'{lname} is not a release asset (D338: attach it)')
    else:
        if a['sha256'] != lsha:
            problems.append(f'the asset {lname} is {str(a["sha256"])[:12]}, pgo.lock says {lsha[:12]}')
        if lbytes and a.get('size') is not None and str(a['size']) != str(lbytes):
            problems.append(f'the asset {lname} has {a["size"]} bytes, pgo.lock says {lbytes}')
    if sums.get(lname) != lsha:
        problems.append(f'{SUMS} ' + (f'gives {lname} {sums[lname][:12]}' if lname in sums else f'has no line for {lname}'))
    prof = parse_lock(dll_lock).get('profile') if dll_lock else None
    if prof:
        p = parse_profile_line(prof)
        if (p.get('sha256') or '').lower() != lsha:
            problems.append(f'{DLL_LOCK}\'s profile line names {str(p.get("sha256"))[:12]}, pgo.lock {lsha[:12]}')
    if problems:
        rep.add(False, 'profile', '; '.join(problems))
    else:
        rep.add(True, 'profile', f'{lname} {lsha[:12]} ({lbytes} B) for '
                                 + (f'pin {pin[:12]}' if not note else f'{str(lpin)[:12]}, which built the pin '
                                    f'{pin[:12]} (NOTE)')
                                 + f': attached, in {SUMS}' + (f', {DLL_LOCK} agrees' if prof else ''))
        if note:
            rep.note('profile', note)


def check_sums(rep: Report, rel: Release) -> dict:
    if SUMS not in rel.assets:
        rep.add(False, 'sums', f'{SUMS} is not a release asset')
        return {}
    if rel.sums_text is None:
        rep.add(False, 'sums', f'{SUMS} could not be read')
        return {}
    sums, bad = parse_sums(rel.sums_text)
    problems = list(bad)
    others = sorted(n for n in rel.assets if n != SUMS)
    for n in others:
        sha = rel.assets[n]['sha256']
        if n not in sums:
            problems.append(f'no line for {n}')
        elif not sha:
            problems.append(f'{n}: no SHA-256 known for the asset (no digest, not downloaded)')
        elif sums[n] != sha:
            problems.append(f'{n}: {SUMS} says {sums[n][:12]}, the asset is {sha[:12]}')
    extra = sorted(set(sums) - set(rel.assets))
    if extra:
        problems.append(f'names {", ".join(extra)}, not an asset')
    if problems:
        rep.add(False, 'sums', '; '.join(problems))
    else:
        rep.add(True, 'sums', f'{len(others)} assets, each with its SHA-256 ({", ".join(others)})')
    return sums


def check_body(rep: Report, rel: Release, tag):
    if not tag:
        rep.add(False, 'body', 'no source tag known to look for')
    elif tag in rel.body:
        rep.add(True, 'body', f'the release body names {tag}')
    else:
        rep.add(False, 'body', f'the release body does not name the source tag {tag}')


def package_reader_mod():
    sys.path.insert(0, str(HERE))
    import package_reader  # noqa: E402 (tools/release/package_reader.py: the reader's json and zip checks, 5723)
    return package_reader


def check_package(rep: Report, label, assets: dict, path_of, sums_text, required: bool, out_folder: bool):
    """Ticket 5725: vp64-package.json, the package zips and the sums file(s) agree (module doc, check `package`).
    assets {name: {'size', 'sha256'}}; path_of(name) the asset's file or None; sums_text SHA256SUMS.txt's text or
    None."""
    if PACKAGE_JSON not in assets:
        if required:
            rep.add(False, 'package', f'no {PACKAGE_JSON} among the assets, and the package is required ('
                                      + ('--require-package' if not PACKAGE_REQUIRED else 'PACKAGE_REQUIRED') + ')')
        else:
            print(f'NOTE package: no {PACKAGE_JSON} among the assets: not checked, not counted (a FAIL once '
                  'PACKAGE_REQUIRED in tools/release/publish_check.py is True, or with --require-package)',
                  file=rep.out)
        return
    pr = package_reader_mod()
    p = path_of(PACKAGE_JSON)
    if p is None:
        rep.add(False, 'package', f'{PACKAGE_JSON} could not be read (not downloaded, not in the folder)')
        return
    raw = Path(p).read_bytes()
    json_sha = hashlib.sha256(raw).hexdigest()
    try:
        j = json.loads(raw.decode('utf-8'))
    except (UnicodeDecodeError, ValueError) as e:
        rep.add(False, 'package', f'{PACKAGE_JSON} is not UTF-8 JSON ({e})')
        return
    fmt = j.get('format') if isinstance(j, dict) else None
    if not isinstance(fmt, int) or isinstance(fmt, bool) or fmt != 1:
        rep.add(False, 'package', f'{PACKAGE_JSON}: format {fmt!r}, this check reads format 1')
        return
    variants = [x.get('variant') for x in j.get('packages') or [] if isinstance(x, dict)]
    ms, problems, notes = {}, [], []
    for v in variants or [None]:
        try:
            ms[v] = pr.load_manifest(raw, v)
        except pr.Refused as e:
            problems.append(e.text)
    if problems:
        rep.add(False, 'package', '; '.join(problems))
        return
    first = ms[variants[0]]
    if label and first['label'] != label:
        problems.append(f'{PACKAGE_JSON}: release.label {first["label"]}, the release is {label}')
    named = {PACKAGE_JSON: ('the file', json_sha)}   # name: (what says it, SHA-256) for the sums lines
    inst = j['release'].get('installer')
    exes = sorted(n for n in assets if EXE_ASSET_RE.match(n))
    if (not isinstance(inst, dict) or not isinstance(inst.get('asset'), str) or not pr.is_hex(inst.get('sha256'))
            or not pr.is_int(inst.get('size'))):
        problems.append(f'{PACKAGE_JSON}: release.installer {inst!r:.200} is not {{asset, sha256, size}}')
    else:
        if exes != [inst['asset']]:
            problems.append(f'{PACKAGE_JSON} names the installer {inst["asset"]}, the release\'s VP64-Patch-*.exe '
                            f'assets are {", ".join(exes) or "none"}')
        ia = assets.get(inst['asset'])
        if ia is not None and (ia['sha256'] != inst['sha256'] or (ia['size'] is not None and ia['size'] != inst['size'])):
            problems.append(f'{inst["asset"]}: {PACKAGE_JSON} names size {inst["size"]}, SHA-256 {inst["sha256"]}; '
                            f'the asset has size {ia["size"]}, SHA-256 {ia["sha256"]}')
        named[inst['asset']] = ('the json', inst['sha256'])
    profiles = {}
    for v, m in ms.items():
        pkg = m['pkg']
        name = pkg.get('asset')
        if not isinstance(name, str) or not pr.plain_name(name):
            problems.append(f'{PACKAGE_JSON}: package {v} has no asset name ({name!r})')
            continue
        a = assets.get(name)
        if a is None:
            problems.append(f'{name} ({v}): {PACKAGE_JSON} names it, it is not an asset')
        else:
            if a['sha256'] != pkg['sha256'] or (a['size'] is not None and a['size'] != pkg['size']):
                problems.append(f'{name}: {PACKAGE_JSON} names size {pkg["size"]}, SHA-256 {pkg["sha256"]}; the asset '
                                f'has size {a["size"]}, SHA-256 {a["sha256"]}')
            else:
                zp = path_of(name)
                if zp is None:
                    problems.append(f'{name}: could not be read to check its entries')
                else:
                    try:
                        pr.read_zip(str(zp), m)
                    except pr.Refused as e:
                        problems.append(f'{name}: {e.text.replace(str(zp), "the zip")}')
        named[name] = ('the json', pkg['sha256'])
        prof = pkg.get('profdata')
        if prof is None:
            continue
        if not isinstance(prof, dict) or not isinstance(prof.get('asset'), str) or not pr.is_hex(prof.get('sha256')):
            problems.append(f'{PACKAGE_JSON}: package {v} profdata {prof!r:.200} is not {{asset, sha256}} or null')
            continue
        if profiles.get(prof['asset'], prof['sha256']) != prof['sha256']:
            problems.append(f'{prof["asset"]}: the packages name two SHA-256 values for it')
        profiles[prof['asset']] = prof['sha256']
        pa = assets.get(prof['asset'])
        if pa is None:
            (notes if out_folder else problems).append(
                f'{prof["asset"]}: {PACKAGE_JSON} names it, it is not ' + ('in the folder (attached at publishing, '
                                                                          'D338)' if out_folder else 'an asset'))
        elif pa['sha256'] != prof['sha256']:
            problems.append(f'{prof["asset"]}: {PACKAGE_JSON} names SHA-256 {prof["sha256"]}, the asset has '
                            f'{pa["sha256"]}')
    # the sums: SHA256SUMS.txt, and the second file when it is an asset (37.1's first form)
    sums, form = {}, SUMS
    if sums_text is None:
        problems.append(f'{SUMS} is not there or could not be read')
    else:
        s, bad = parse_sums(sums_text)
        sums.update(s)
        problems += [f'{SUMS}: {b}' for b in bad]
    if PACKAGE_SUMS in assets:
        form = f'{SUMS} and {PACKAGE_SUMS}'
        sp = path_of(PACKAGE_SUMS)
        if sp is None:
            problems.append(f'{PACKAGE_SUMS} could not be read')
        else:
            s2, bad2 = parse_sums(Path(sp).read_text(encoding='utf-8', errors='replace'))
            problems += [f'{PACKAGE_SUMS}: {b}' for b in bad2]
            for n, h in s2.items():
                if n in sums and sums[n] != h:
                    problems.append(f'{n}: {SUMS} says {sums[n]}, {PACKAGE_SUMS} says {h}')
                sums.setdefault(n, h)
    for n, (who, h) in list(named.items()) + [(n, ('the json', h)) for n, h in profiles.items()]:
        if n not in sums:
            if n in profiles and out_folder:
                notes.append(f'{n}: no line in {form} yet (its line is added at publishing, D338)')
            else:
                problems.append(f'{n}: no line in {form}')
        elif sums[n] != h:
            problems.append(f'{n}: {form} says {sums[n]}, {who} {"is" if who == "the file" else "names"} {h}')
    if problems:
        rep.add(False, 'package', '; '.join(problems))
        return
    if j['release'].get('live_fields') is False:   # epic 5672 (MC #54422): build_installer --no-live-fields
        notes.append(f'{PACKAGE_JSON}: built with --no-live-fields ({j["release"].get("live_fields_why")!s:.200}): the '
                     'options carry no live and multiplayer fields')
    zips = ', '.join(v + ' ' + ms[v]['pkg']['asset'] for v in ms)
    rep.add(True, 'package', f'{PACKAGE_JSON} format 1 ({first["label"]}): {len(ms)} packages '
                             f'({zips}) with every zip entry, the '
                             f'installer {inst["asset"]}, and {len(named) + len(profiles)} lines of {form} agree')
    for n in notes:
        rep.note('package', n)


# ------------------------------------------------------------------------------------------------- main

def default_fork_url():
    sys.path.insert(0, str(HERE))
    try:
        import settings  # noqa: E402 (tools/release/settings.py: the setting fork_url, C5_FORK_URL)
        return settings.get('fork_url')
    except Exception:   # noqa: BLE001 (any failure is the same: no default)
        return None


def run(argv=None, out=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0],
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('release', help='the release\'s tag on the fork, e.g. 0.1b5h3')
    ap.add_argument('--installer', type=Path, help='the installer .exe that is (to be) attached (required except with '
                                                   '--package-out)')
    ap.add_argument('--record', type=Path, help='its build record (default: build-record.json beside the installer)')
    ap.add_argument('--fork', help='the fork\'s URL (default: the release setting fork_url)')
    ap.add_argument('--clone', type=Path, help='a local clone of the fork (online: objects are fetched into it under '
                                                f'{REF_NS}/; --offline: it stands for the fork)')
    ap.add_argument('--branch', help='the release branch that must contain the tag (default: the record\'s '
                                     f'source.branch, else {DEFAULT_BRANCH})')
    ap.add_argument('--release-dir', type=Path, help='release.json and the asset files instead of gh')
    ap.add_argument('--offline', action='store_true', help='no network: needs --clone and --release-dir')
    ap.add_argument('--gh', default='gh', help='the GitHub CLI (default gh)')
    ap.add_argument('--package', type=Path, help='the export package folder (tools/export/package.py --out): its '
                                                 'summary.txt names the kept paths (--keep-tip-outside) and their entries')
    ap.add_argument('--keep-tip-outside', action='append', default=[], metavar='PATH',
                    help='a file outside 64bit/ the export kept from the public tip (repeatable; without the '
                         'package\'s recorded entry)')
    ap.add_argument('--descriptor', type=Path, help='the release descriptor whose pgo_commit_override counts '
                                                    f'(default: {PART}/{DESCRIPTORS}/<the record\'s VP tag>.json at '
                                                    f'the tag, else {DESCRIPTORS}/<VP tag>.json here at the record\'s '
                                                    'tools_commit)')
    ap.add_argument('--package-out', type=Path, metavar='DIR',
                    help='ticket 5725: the package check alone, offline, on an installer --out folder')
    ap.add_argument('--require-package', action='store_true',
                    help=f'a release without {PACKAGE_JSON} fails the package check (as PACKAGE_REQUIRED does)')
    a = ap.parse_args(argv)
    out = out or sys.stdout
    try:
        if a.package_out is not None:
            return _run_package_out(a, out)
        return _run(a, out)
    except Usage as e:
        print(f'USAGE {e}', file=out)
        return 2


def _run_package_out(a, out) -> int:
    """Ticket 5725: the package check on an installer --out folder; its top-level files stand for the assets."""
    d = a.package_out
    if not d.is_dir():
        raise Usage(f'--package-out {d}: not a folder')
    files = {p.name: p for p in sorted(d.iterdir()) if p.is_file()}
    assets = {n: {'size': p.stat().st_size, 'sha256': sha256_file(p)} for n, p in files.items()}
    sums_text = files[SUMS].read_text(encoding='utf-8', errors='replace') if SUMS in files else None
    rep = Report(out)
    print(f'publish_check {a.release}: the package check alone, offline, on the installer --out folder {d}', file=out)
    check_package(rep, a.release, assets, files.get, sums_text, a.require_package or PACKAGE_REQUIRED, True)
    if not rep.rows:
        print(f'RESULT PASS: 0 checks (package: no {PACKAGE_JSON}, not checked)', file=out)
        return 0
    if rep.passed():
        print(f'RESULT PASS: 1 check (package)' + (' (with a note)' if rep.noted else '') + f'; {a.release}\'s '
              f'{PACKAGE_JSON}, package zips and sums agree', file=out)
        return 0
    print(f'RESULT FAIL: 1 of 1 checks failed (package); {a.release}\'s {PACKAGE_JSON}, package zips and sums '
          'disagree: do not attach them', file=out)
    return 1


def _run(a, out) -> int:
    if a.installer is None:
        raise Usage('--installer is required (except with --package-out)')
    if not a.installer.is_file():
        raise Usage(f'no installer file {a.installer.name}')
    if a.clone is None or not (a.clone / '.git').exists() and not (a.clone / 'HEAD').is_file():
        raise Usage('--clone: a local git clone of the fork is needed')
    if a.offline and a.release_dir is None:
        raise Usage('--offline needs --release-dir (release.json and the assets)')
    url = a.fork or default_fork_url()
    if not a.offline and not url:
        raise Usage('no --fork and the setting fork_url is not set (C5_FORK_URL)')
    kept = read_kept(a.package, a.keep_tip_outside)
    rep = Report(out)
    inst_sha = sha256_file(a.installer)
    record_path = a.record or a.installer.parent / 'build-record.json'
    record = read_record(record_path)
    print(f'publish_check {a.release}: {"offline (the clone stands for the fork)" if a.offline else "online"}',
          file=out)
    tag, pin, rbranch = check_record(rep, a.release, a.installer, inst_sha, record)
    need, warn = part_paths(record, record_path) if tag else (REQUIRED_IN_PART, {})
    branch = a.branch or rbranch or DEFAULT_BRANCH

    with tempfile.TemporaryDirectory(prefix='publish-check-') as tmp:
        if a.release_dir is not None:
            rel = release_from_dir(a.release_dir, a.release)
        else:
            m = GITHUB_RE.match(str(url))
            if not m:
                raise Usage('the fork is not a github.com address: give --release-dir')
            rel = release_from_gh(a.gh, f'{m.group(1)}/{m.group(2)}', a.release, Path(tmp))
        print(f'release {rel.tag_name}: {"DRAFT" if rel.is_draft else "published"}, {len(rel.assets)} assets',
              file=out)
        check_installer_asset(rep, rel, a.installer, inst_sha)
        fork = Fork(a.clone, url, a.offline)
        tc = check_fork(rep, fork, tag, pin, branch, need, warn, kept) if tag and pin else None
        if not (tag and pin):
            for c in ('tag-on-fork', 'pin-on-fork', 'tag-tree', 'tag-on-branch'):
                rep.add(False, c, 'not checked: the record gives no tag and pin')
        sums = check_sums(rep, rel)
        if pin:
            check_profile(rep, fork, tc, pin, rel, sums, record, a.descriptor)
        else:
            rep.add(False, 'profile', 'not checked: no pin')
        check_body(rep, rel, tag)
        check_package(rep, a.release, rel.assets, rel.path_of, rel.sums_text, a.require_package or PACKAGE_REQUIRED,
                      False)   # ticket 5725

    failed = sum(1 for ok, _, _ in rep.rows if not ok)
    failed_names = ', '.join(c for ok, c, _ in rep.rows if not ok)
    if rep.passed():
        n = len(set(rep.noted))
        print(f'RESULT PASS: {len(rep.rows)} checks'
              + (' including package' if any(c == 'package' for _, c, _ in rep.rows) else '')   # ticket 5725
              + ((' (1 with a note)' if n == 1 else f' ({n} with notes)') if n else '') + '; '
              + (f'{a.release} may be published' if rel.is_draft else f'{a.release} is complete on the fork'), file=out)
        return 0
    print(f'RESULT FAIL: {failed} of {len(rep.rows)} checks failed ({failed_names}); '
          + (f'keep {a.release} a draft' if rel.is_draft else f'{a.release} is already public: fix it on the fork'),
          file=out)
    return 1


if __name__ == '__main__':
    sys.exit(run())
