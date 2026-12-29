"""Ticket 5736 (epic 5669, D426): the in-game options screen in the pack. pack.py writes VP64OptionsMenu.lua and .xml, read
from git at the manifest's tools commit (proxy/ui/), with CRLF line ends, and names them with their SHA-256 in the manifest;
an older tools commit packs as before, one file without the other is refused. Then the installer's staging of both variants
(build_installer.Work.check_pack and stage_variant, the real code) holds them in VP64/. Everything is made in a temporary
folder: a small git repository stands in for this one; no build, no installer, nothing of the game.

    PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest -q -p no:cacheprovider tools/release/tests/test_pack_ui.py
"""
import contextlib
import hashlib
import io
import json
import re
import struct
import subprocess
import sys
import tempfile
import types
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
sys.path.insert(0, str(HERE.parent))
import pack  # noqa: E402
sys.path.insert(0, str(HERE))
import export_fixture as xf  # noqa: E402

sys.path.insert(0, str(HERE.parent.parent / 'installer'))
import build_installer  # noqa: E402

LUA, XML = 'VP64OptionsMenu.lua', 'VP64OptionsMenu.xml'
TEXT = {LUA: b'-- fixture\nlocal x = 1\n\nreturn x\n', XML: b'<?xml version="1.0" encoding="utf-8"?>\n<Context/>\n'}
BEFORE = ['CvGameCore_Expansion2_x64.dll', 'CvGameDatabase_x64.dll', 'CvLocalization_x64.dll', 'VP64Server.exe',
          'lua51_x64.dll', 'manifest.json', 'purity.tsv']   # a pack without the screen


def pe(machine, tail=b''):
    return b'MZ' + b'\0' * 0x3A + struct.pack('<I', 0x40) + b'PE\0\0' + struct.pack('<H', machine) + b'\0' * 64 + tail


def sha(b):
    return hashlib.sha256(b).hexdigest()


class PackUi(unittest.TestCase):
    def setUp(self):
        self._td = tempfile.TemporaryDirectory()
        self.tmp = Path(self._td.name)
        bin_dir = self.tmp / 'layout' / 'bin'
        bin_dir.mkdir(parents=True)
        for f in pack.X64_FILES:
            (bin_dir / f).write_bytes(pe(0x8664, f.encode()))
        self.x86 = self.tmp / 'x86.dll'
        self.x86.write_bytes(pe(0x14C, b'the tag dll'))
        self.repo = self.tmp / 'repo'
        self.repo.mkdir()
        self.git('init', '-q')
        (self.repo / 'readme.txt').write_bytes(b'before the screen\n')
        self.old = self.commit()             # a tools commit without the screen
        self.real_repo, pack.REPO = pack.REPO, self.repo
        self.n = 0

    def tearDown(self):
        pack.REPO = self.real_repo
        self._td.cleanup()

    def git(self, *args):
        cp = subprocess.run(['git', '-C', str(self.repo), '-c', 'user.name=t', '-c', 'user.email=t@invalid', '-c',
                             'core.autocrlf=false', '-c', 'core.safecrlf=false', '-c', 'commit.gpgsign=false'] + list(args),
                            capture_output=True, text=True)
        self.assertEqual(cp.returncode, 0, cp.stderr)
        return cp.stdout.strip()

    def write(self, files):
        ui = self.repo / 'proxy' / 'ui'
        ui.mkdir(parents=True, exist_ok=True)
        for f, b in files.items():
            (ui / f).write_bytes(b)

    def commit(self, files=None):
        if files:
            self.write(files)
        self.git('add', '-A')
        self.git('commit', '-q', '-m', 'c')
        return self.git('rev-parse', 'HEAD')

    def run_pack(self, tools_commit, *extra):
        """(exit code, the pack's folder, what was printed)"""
        self.n += 1
        out, said = self.tmp / ('out%d' % self.n), io.StringIO()
        args = ['--layout', str(self.tmp / 'layout'), '--x86-dll', str(self.x86), '--release', 'Release-9.9.9',
                '--fork-commit', 'f' * 40, '--out', str(out)]
        if tools_commit:
            args += ['--tools-commit', tools_commit]
        with contextlib.redirect_stdout(said):
            rc = pack.main(args + list(extra))
        return rc, out / 'vp64pack', said.getvalue()

    def manifest(self, pk):
        return json.loads((pk / 'manifest.json').read_text(encoding='utf-8'))

    def refused(self, tools_commit, want):
        rc, pk, said = self.run_pack(tools_commit)
        self.assertEqual(rc, 1, said)
        self.assertIn('pack: FAILED: ', said)
        self.assertIn(want, said)
        self.assertFalse(pk.exists(), 'a refusal wrote a pack')

    # --- what is packed

    def test_both_files_with_crlf_and_their_hashes(self):
        c = self.commit(TEXT)
        rc, pk, said = self.run_pack(c)
        self.assertEqual(rc, 0, said)
        self.assertEqual(sorted(p.name for p in pk.iterdir()), sorted(BEFORE + [LUA, XML]))
        m = self.manifest(pk)
        self.assertEqual(m['built']['tools_commit'], c)
        for f in (LUA, XML):
            b = (pk / f).read_bytes()
            self.assertEqual(b, TEXT[f].replace(b'\n', b'\r\n'))
            self.assertEqual(m['files'][f], sha(b))
        self.assertNotIn('no in-game options screen', said)

    def test_the_bytes_do_not_depend_on_the_commits_line_ends(self):
        """Two machines (or an editor) that committed LF, CRLF or both give the same files."""
        got = []
        for form in (lambda b: b, lambda b: b.replace(b'\n', b'\r\n'), lambda b: b.replace(b'\n', b'\r\n', 1)):
            c = self.commit({f: form(b) for f, b in TEXT.items()})
            rc, pk, said = self.run_pack(c)
            self.assertEqual(rc, 0, said)
            got.append({f: (pk / f).read_bytes() for f in TEXT})
        self.assertEqual(got[0], got[1])
        self.assertEqual(got[0], got[2])

    def test_the_screen_is_the_named_commits_not_the_checkouts(self):
        c = self.commit(TEXT)
        self.commit({LUA: b'-- a later commit\n'})
        (self.repo / 'proxy' / 'ui' / LUA).write_bytes(b'-- and a later edit\n')
        rc, pk, said = self.run_pack(c)
        self.assertEqual(rc, 0, said)
        self.assertEqual((pk / LUA).read_bytes(), TEXT[LUA].replace(b'\n', b'\r\n'))

    def test_without_tools_commit_the_checked_out_commit(self):
        """The instance and hi_journey stages name no tools commit: HEAD, here with another file changed ("(dirty)")."""
        c = self.commit(TEXT)
        (self.repo / 'readme.txt').write_bytes(b'changed\n')
        rc, pk, said = self.run_pack(None)
        self.assertEqual(rc, 0, said)
        self.assertEqual(self.manifest(pk)['built']['tools_commit'], c + ' (dirty)')
        self.assertTrue((pk / LUA).is_file() and (pk / XML).is_file())

    def test_the_tools_in_a_subfolder_of_the_repository(self):
        """Vox Deorum: the DLL repository holds this folder as 64bit/, so its root is not where proxy/ui/ starts."""
        root, self.repo = self.repo, self.repo / '64bit'
        self.repo.mkdir()
        pack.REPO = self.repo
        c = self.commit(TEXT)
        rc, pk, said = self.run_pack(c)
        self.assertEqual(rc, 0, said)
        for f in (LUA, XML):
            self.assertEqual((pk / f).read_bytes(), TEXT[f].replace(b'\n', b'\r\n'))
        self.assertFalse((root / 'proxy').exists())

    # --- an older build

    def test_an_older_commit_packs_as_before_with_one_line(self):
        self.commit(TEXT)
        for commit, why in ((self.old, 'has no proxy/ui/' + LUA), ('t' * 40, 'is no commit id'), ('unknown', 'is no commit id')):
            rc, pk, said = self.run_pack(commit)
            self.assertEqual(rc, 0, said)
            self.assertEqual(sorted(p.name for p in pk.iterdir()), BEFORE)
            lines = [ln for ln in said.splitlines() if 'no in-game options screen' in ln]
            self.assertEqual(len(lines), 1, said)
            self.assertIn(why, lines[0])
            self.assertEqual(sorted(self.manifest(pk)['files']), ['CvGameDatabase_x64.dll', 'CvLocalization_x64.dll',
                                                                  'VP64Server.exe', 'lua51_x64.dll'])

    # --- refusals

    def test_one_file_without_the_other_is_refused(self):
        for f in (LUA, XML):
            for p in (self.repo / 'proxy' / 'ui').glob('*') if (self.repo / 'proxy' / 'ui').is_dir() else ():
                p.unlink()
            self.refused(self.commit({f: TEXT[f]}), 'has %s but not the other' % f)

    def test_an_empty_file_is_refused(self):
        self.refused(self.commit({LUA: TEXT[LUA], XML: b''}), 'is empty')

    def test_a_commit_this_repository_does_not_have_is_refused(self):
        self.commit(TEXT)
        self.refused('e' * 40, 'is not in the repository')

    def test_uncommitted_changes_in_the_screen_are_refused(self):
        c = self.commit(TEXT)
        self.write({LUA: TEXT[LUA] + b'-- not committed\n'})
        self.refused(c, 'uncommitted changes in proxy/ui')
        self.refused(None, 'uncommitted changes in proxy/ui')

    def test_a_screen_never_committed_is_refused(self):
        self.write(TEXT)
        self.refused(self.old, 'uncommitted changes in proxy/ui')

    # --- the installer's staging

    def test_both_variants_are_staged_with_the_screen(self):
        c = self.commit(TEXT)
        for major, variant in ((22, 'std'), (43, 'm43')):
            rc, pk, said = self.run_pack(c, '--major-civs', str(major))
            self.assertEqual(rc, 0, said)
            helper = self.tmp / 'vp64helper.exe'
            helper.write_bytes(pe(0x14C, b'helper'))
            mb = (pk / 'manifest.json').read_bytes()
            w = types.SimpleNamespace(manifest=json.loads(mb), manifest_bytes=mb, pack=pk, path=pk, proxy=self.x86,
                                      helper=helper, config='thin')
            build_installer.Work.check_pack(w)
            dst = self.tmp / 'payload' / variant
            build_installer.stage_variant(w, dst, b'notice')
            rows = {rel: h for v, rel, h, _size in build_installer.payload_files(self.tmp / 'payload') if v == variant}
            for f in (LUA, XML):
                self.assertEqual(rows['VP64\\' + f], w.manifest['files'][f])
            # negative: the installer's own check finds a changed and a missing screen file
            (pk / LUA).write_bytes(TEXT[LUA])
            with self.assertRaises(build_installer.Refused):
                build_installer.Work.check_pack(w)
            (pk / LUA).unlink()
            with self.assertRaises(build_installer.Refused):
                build_installer.Work.check_pack(w)


class ThisRepository(unittest.TestCase):
    def test_the_proxy_loads_the_files_the_pack_holds(self):
        h = (REPO / 'proxy' / 'src' / 'proxy_vp64_menu.h').read_text(encoding='utf-8')
        name = re.search(r'#define VP64MENU_FILE "([^"]+)"', h).group(1)
        self.assertEqual(sorted(pack.UI_FILES), [name + '.lua', name + '.xml'])

    def test_the_checked_out_commit_has_the_screen(self):
        if xf.IN_EXPORT:   # ticket 6054
            self.skipTest("an export: reads the two files from this repository's git history")
        ui, why = pack.ui_files(pack.git_head())
        self.assertEqual((sorted(ui), why), ([LUA, XML], ''))
        for f, b in ui.items():
            self.assertEqual(b.count(b'\n'), b.count(b'\r\n'), f)
            self.assertEqual(b.replace(b'\r\n', b'\n'), (REPO / pack.UI_DIR / f).read_bytes().replace(b'\r\n', b'\n'), f)


if __name__ == '__main__':
    unittest.main()
