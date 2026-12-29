"""Ticket 5907: tools/x64-dll/thirdparty.py's default cache is outside %TEMP%; $CV64_DEPS_CACHE still wins; the old
default (%LOCALAPPDATA%/Temp/claude/cv64-deps) is read only when the default lacks a file, and a hash-equal copy there
means no download. Offline and hermetic: a fake lock, fake archives, temporary folders, and a stand-in for the download
that fails the test if it is called where no download may happen.

    PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest tools/x64-dll/tests/test_thirdparty.py -q -p no:cacheprovider
"""
from __future__ import annotations

import contextlib
import hashlib
import importlib.util
import io
import os
import shutil
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

HERE = Path(__file__).resolve().parent
X64 = HERE.parent


def _load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


tp = _load('thirdparty_5907', X64 / 'thirdparty.py')

DATA = b'fake archive bytes for ticket 5907\n'
SHA = hashlib.sha256(DATA).hexdigest()


def _no_download(url, dest, attempts=4):
    raise AssertionError(f'download attempted: {url} -> {dest}')


class Base(unittest.TestCase):
    def setUp(self):
        self.d = Path(tempfile.mkdtemp(prefix='tp5907-'))
        self.addCleanup(shutil.rmtree, self.d, True)
        lock = self.d / 'third-party.lock'
        lock.write_text(f'[fake]\nversion = 1\nfile    = fake-1.tar.gz\nurl     = https://example.invalid/fake-1.tar.gz\n'
                        f'sha256  = {SHA}\n', encoding='utf-8')
        self.lad = self.d / 'LocalAppData'
        self.work = self.d / 'c5-64bit-work'
        self.old = self.lad / 'Temp' / 'claude' / 'cv64-deps'
        env = {k: v for k, v in os.environ.items() if k not in ('CV64_DEPS_CACHE', 'CV64_OFFLINE')}
        env['LOCALAPPDATA'] = str(self.lad)
        for p in (mock.patch.dict(os.environ, env, clear=True), mock.patch.object(tp, 'LOCK', lock),
                  mock.patch.object(tp, 'WORK_ROOT', self.work), mock.patch.object(tp, '_download', _no_download)):
            p.start()
            self.addCleanup(p.stop)
        self.err = io.StringIO()
        r = contextlib.redirect_stderr(self.err)
        r.__enter__()
        self.addCleanup(r.__exit__, None, None, None)

    def put(self, folder, data=DATA):
        folder.mkdir(parents=True, exist_ok=True)
        (folder / 'fake-1.tar.gz').write_bytes(data)
        return folder / 'fake-1.tar.gz'


class DefaultFolder(Base):
    def test_workstation_default_is_the_work_folder(self):
        self.work.mkdir()
        self.assertEqual(tp.cache_root(), self.work / 'cv64-deps')
        self.assertIn(str(self.work), tp.cache_root_reason())

    def test_other_machine_default_is_outside_temp_and_stated(self):
        root = tp.cache_root()
        self.assertEqual(root, self.lad / 'c5-64bit-patch' / 'cv64-deps')
        self.assertNotIn('temp', [p.lower() for p in root.relative_to(self.lad).parts])
        self.assertIn(str(root), tp.cache_root_reason())
        self.assertIn('no ', tp.cache_root_reason())

    def test_real_default_is_not_under_temp(self):
        self.assertNotIn('temp', [p.lower() for p in tp.DEFAULT_CACHE.parts])

    def test_env_wins(self):
        self.work.mkdir()
        mine = self.d / 'mine'
        os.environ['CV64_DEPS_CACHE'] = str(mine)
        self.assertEqual(tp.cache_root(), mine)
        self.assertIn('CV64_DEPS_CACHE', tp.cache_root_reason())


class Lookup(Base):
    def setUp(self):
        super().setUp()
        self.work.mkdir()
        self.new = self.work / 'cv64-deps'

    def test_default_hit_does_not_read_old(self):
        p = self.put(self.new)
        self.put(self.old, b'other bytes')
        self.assertEqual(tp.ensure('fake', offline=False), p)
        self.assertNotIn('old default', self.err.getvalue())

    def test_old_hash_equal_copy_is_used_without_download(self):
        self.put(self.old)
        got = tp.ensure('fake', offline=False)          # a download would raise in _no_download
        self.assertEqual(got, self.new / 'fake-1.tar.gz')
        self.assertEqual(got.read_bytes(), DATA)
        self.assertTrue((self.old / 'fake-1.tar.gz').is_file())   # the old copy is left as it was
        self.assertFalse((self.new / 'fake-1.tar.gz.part').exists())
        self.assertIn('copied', self.err.getvalue())

    def test_old_copy_used_offline_too(self):
        self.put(self.old)
        self.assertEqual(tp.ensure('fake', offline=True), self.new / 'fake-1.tar.gz')

    def test_old_copy_returned_when_copy_fails(self):
        self.put(self.old)
        with mock.patch.object(tp.shutil, 'copyfile', side_effect=OSError('disk full')):
            got = tp.ensure('fake', offline=True)
        self.assertEqual(got, self.old / 'fake-1.tar.gz')
        self.assertFalse((self.new / 'fake-1.tar.gz').exists())
        self.assertIn('failed', self.err.getvalue())

    def test_old_bad_hash_is_ignored_offline_error(self):
        self.put(self.old, b'tampered')
        with self.assertRaises(tp.ThirdPartyError) as cm:
            tp.ensure('fake', offline=True)
        self.assertIn('missing and offline', str(cm.exception))
        self.assertIn(str(self.new), str(cm.exception))            # the message states the folder
        self.assertIn('ignored', self.err.getvalue())
        self.assertFalse((self.new / 'fake-1.tar.gz').exists())

    def test_old_bad_hash_then_download_into_new(self):
        self.put(self.old, b'tampered')

        def fake_download(url, dest, attempts=4):
            dest.write_bytes(DATA)
        with mock.patch.object(tp, '_download', fake_download):
            got = tp.ensure('fake', offline=False)
        self.assertEqual(got, self.new / 'fake-1.tar.gz')

    def test_nothing_anywhere_offline_error(self):
        with self.assertRaises(tp.ThirdPartyError):
            tp.ensure('fake', offline=True)
        self.assertFalse(self.new.exists())

    def test_env_set_never_reads_old(self):
        self.put(self.old)
        mine = self.d / 'mine'
        os.environ['CV64_DEPS_CACHE'] = str(mine)
        with self.assertRaises(tp.ThirdPartyError) as cm:
            tp.ensure('fake', offline=True)
        self.assertIn(str(mine), str(cm.exception))
        self.assertFalse(mine.exists())

    def test_default_bad_hash_still_an_error(self):
        self.put(self.new, b'tampered')
        self.put(self.old)
        with self.assertRaises(tp.ThirdPartyError) as cm:
            tp.ensure('fake', offline=True)
        self.assertIn('delete it to re-download', str(cm.exception))
        self.assertEqual((self.new / 'fake-1.tar.gz').read_bytes(), b'tampered')

    def test_explicit_path_wins(self):
        p = self.put(self.d / 'explicit')
        self.put(self.new, b'tampered')
        self.assertEqual(tp.ensure('fake', explicit=p, offline=True), p)


class Script(Base):
    def run_main(self, *args):
        out = io.StringIO()
        with mock.patch.object(sys, 'argv', ['thirdparty.py', *args]), contextlib.redirect_stdout(out):
            with self.assertRaises(SystemExit) as cm:
                tp.main()
        return cm.exception.code, out.getvalue()

    def test_main_states_root_and_fails_offline(self):
        rc, out = self.run_main('fake', '--offline')
        self.assertEqual(rc, 1)
        self.assertEqual(out, '')
        first = self.err.getvalue().splitlines()[0]
        self.assertTrue(first.startswith('cache root '), first)
        self.assertIn(str(self.lad / 'c5-64bit-patch' / 'cv64-deps'), first)

    def test_main_ok_from_old_copy(self):
        self.work.mkdir()
        self.put(self.old)
        rc, out = self.run_main('fake', '--offline')
        self.assertEqual(rc, 0)
        self.assertEqual(out.strip(), f'fake: {self.work / "cv64-deps" / "fake-1.tar.gz"}')


if __name__ == '__main__':
    unittest.main()
