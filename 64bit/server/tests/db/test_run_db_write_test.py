"""Issue 0152: run_db_write_test.py's stable defaults. Offline, no build, under a few seconds:

    python -I -m unittest discover -s server/tests/db -p "test_run_db_write_test.py"

--bin is the pinned layout's bin (deps/dll.lock `release`, its <pins_dir> the setting of that name); the database the
test makes has the integer-ID tables the C++ test needs; the import library's export list is read correctly from a PE32+
file: CvGameDatabase_x64.dll of the folder C5_DB_TEST_BIN names (stage servertests names the take's, ticket 5830), else
the pinned one when it is present (skipped otherwise)."""
import os
import re
import sqlite3
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
sys.path[:0] = [str(HERE), str(REPO / 'tools' / 'release')]
import run_db_write_test as t  # noqa: E402
import settings  # noqa: E402


class Defaults(unittest.TestCase):
    LOCK = REPO / 'deps' / 'dll.lock'

    def test_bin_is_the_dll_lock_release(self):
        """The lock's own line, read here without the script's reader: `release = <pins_dir>/dlls/<layout> (...`."""
        m = re.search(r'^release\s*=\s*<pins_dir>/(dlls/x64-[0-9a-f]{8}-p[0-9a-f]{7}(?:-[a-z]+)?)(?=\s)',
                      self.LOCK.read_text(encoding='utf-8'), re.M)
        self.assertIsNotNone(m, 'deps/dll.lock has no line "release = <pins_dir>/dlls/x64-<pin>-p<tools>[-<kind>]"')
        pins = settings.get('pins_dir')                                   # this machine's
        self.assertEqual(t.DEFAULT_BIN, pins / m.group(1) / 'bin' if pins else None)
        with tempfile.TemporaryDirectory() as d:
            none = {'C5_SETTINGS_FILE': str(Path(d) / 'no-such.ini')}
            self.assertEqual(t.lock_release_dir(self.LOCK, {**none, 'C5_PINS_DIR': 'D:/pins'}), Path('D:/pins') / m.group(1))
            self.assertIsNone(t.lock_release_dir(self.LOCK, none))        # no setting: no guess

    def test_lock_release_dir_forms(self):
        with tempfile.TemporaryDirectory() as d:
            lk = Path(d) / 'x.lock'
            self.assertIsNone(t.lock_release_dir(Path(d) / 'missing.lock'))
            lk.write_text('release = none\nnext = C:/a/b\n', encoding='utf-8')
            self.assertIsNone(t.lock_release_dir(lk))
            lk.write_text('# c\nrelease = SHA-256 ABC (1 B)\n   (C:/a/b-1/, built ...)\nnext = 1\n', encoding='utf-8')
            self.assertEqual(t.lock_release_dir(lk), Path('C:/a/b-1'))
            lk.write_text('release = %T5830_ROOT%/x64-1 (DLL ...)\n', encoding='utf-8')
            self.assertEqual(t.lock_release_dir(lk, {'T5830_ROOT': 'E:/root'}), Path('E:/root/x64-1'))
            self.assertIsNone(t.lock_release_dir(lk, {}))


class MadeDatabase(unittest.TestCase):
    def test_shape(self):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / 'made.db'
            t.make_db(p, 512)
            con = sqlite3.connect(str(p))
            try:
                self.assertEqual(con.execute('PRAGMA page_size').fetchone()[0], 1024)
                self.assertEqual(con.execute('PRAGMA journal_mode').fetchone()[0], 'delete')
                tables = [r[0] for r in con.execute("SELECT name FROM sqlite_master WHERE type = 'table' AND name NOT "
                                                    "LIKE 'sqlite_%' ORDER BY name")]
                rows = 0
                for name in tables:  # the rule of test_db_write_cost.cpp PickTargets
                    cols = con.execute(f'PRAGMA table_info("{name}")').fetchall()
                    if any(c[1] == 'ID' and c[2].lower() == 'integer' for c in cols):
                        rows += con.execute(f'SELECT count(*) FROM "{name}"').fetchone()[0]
                self.assertGreaterEqual(rows, 512 + t.DB_ROWS_PER_TABLE)
                self.assertGreater(p.stat().st_size, 5_000_000)
            finally:
                con.close()


class Exports(unittest.TestCase):
    def test_database_dll(self):
        named = os.environ.get('C5_DB_TEST_BIN')
        dll = Path(named or t.DEFAULT_BIN or '-') / (t.DB_LIB + '.dll')
        if not named and not dll.exists():
            self.skipTest(f'{dll} not present and C5_DB_TEST_BIN names no folder')
        name, exports = t.pe_exports(dll)
        self.assertEqual(name.lower(), (t.DB_LIB + '.dll').lower())
        names = {n for n, _ in exports}
        self.assertTrue(any(n.startswith('?Open@Connection@Database@@') for n in names), sorted(names)[:5])

    def test_not_pe(self):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / 'x.dll'
            p.write_bytes(b'MZ' + b'\0' * 0x40)
            with self.assertRaises(ValueError):
                t.pe_exports(p)


if __name__ == '__main__':
    unittest.main()
