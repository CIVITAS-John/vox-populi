"""Ticket 6022: EUI's CityView.lua as the committed table ships it for Vox Populi 5.5.1 (Highlight Building Bonuses and
upstream #13932's Courthouse) through the installer's install, repair, update from 0.1b9h3 and removal, on fake game
folders. Own code (GPL-3.0-or-later), impl-6022, 2026-12-23.

    C5_VP_CLONE=<clone> python -I -X utf8 tools/installer/tests/test_vpfix_courthouse.py -v

test_vpfix.py's fixture and driver (p64test.iss with the pinned Inno Setup, on a hidden desktop), but with the real texts
of this one file, made from the clone at test time (nothing of them is in the repository): Release-5.5.1's, the one
0.1b9h3 lays (05faef12...) and today's row. Each case runs for the 22 and the 43 civilization variant.
"""
import hashlib
import os
import subprocess
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import test_vpfix as tv  # noqa: E402
from test_install_removal import RELEASE_1, RELEASE_2, write  # noqa: E402
sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import vp_lua_fixes  # noqa: E402
import vp_own_fixes  # noqa: E402

setUpModule = tv.setUpModule
tearDownModule = tv.tearDownModule

CLONE = Path(os.environ.get('C5_VP_CLONE') or (Path(__file__).resolve().parent / 'C5_VP_CLONE-not-set'))   # 5625
RELEASE = 'Release-5.5.1'
KEY = tv.EUI + r'\LUA\CityView.lua'
ROW, = [r for r in vp_lua_fixes.read(Path(vp_lua_fixes.HERE) / 'vp_lua_fixes.tsv')['file']
        if r['release'] == RELEASE and r['mod'] == tv.EUI and r['path'] == 'LUA/CityView.lua']
FILE = [(tv.EUI, r'LUA\CityView.lua', ROW['ui'], 'own')]
VARIANTS = ('std', 'm43')
H3_SHA = '05faef126503b591fc11c6cda8810cff78d4e0ca14372429ad52517612ab823f'


def digest(b):
    return hashlib.sha256(b).hexdigest()


def _texts():
    r = subprocess.run(['git', '-C', str(CLONE), 'show', f"{RELEASE}:{ROW['mod']}/{ROW['path']}"], capture_output=True)
    if r.returncode != 0:
        raise AssertionError(f'the clone {CLONE} lacks the file (C5_VP_CLONE): {r.stderr[:200]!r}')
    made = [r.stdout] + [vp_own_fixes.apply(vp_own_fixes.by_id(i, RELEASE), r.stdout)
                         for i in ('highlight-bonuses-cityview', ROW['own'])]
    return [vp_lua_fixes.installed(b, 'x') for b in made]


STOCK, H3, NEW = _texts()


class Mods(unittest.TestCase):
    form, eui = 'mods', True

    def each(self):
        """One fresh fake game per variant, Vox Populi's own CityView.lua where the form has it."""
        for variant in VARIANTS:
            with self.subTest(variant=variant):
                f = tv.VpFixFixture(self.form, eui=self.eui)
                try:
                    self.files = [f.path(tv.EUI, r'LUA\CityView.lua')] if self.eui else []
                    if f.pack_ui is not None and self.eui:
                        self.files.append(f.pack_ui / 'CityView.lua')
                    self.put(STOCK)
                    yield f, variant
                finally:
                    f.close()

    def put(self, data):
        for p in self.files:
            write(p, data)

    def now(self):
        return {digest(p.read_bytes()) for p in self.files}

    def lay(self, f, variant, fixed, release=RELEASE_1):
        """One run of the installer whose CityView.lua row lays `fixed`."""
        saved = tv.ORIG[KEY], tv.FIXED[KEY]
        tv.ORIG[KEY], tv.FIXED[KEY] = STOCK, fixed
        try:
            fx = f.fixdir(files=FILE)
        finally:
            tv.ORIG[KEY], tv.FIXED[KEY] = saved
        return f.install(f.payload(release=release), variant=variant, release=release, vpfix=fx)[1]['vpfix']

    def back(self, f, snap):
        f.remove()
        self.assertEqual(f.snap(), snap, 'after the removal every file is as before, byte for byte')

    def test_the_three_files_are_the_named_ones(self):
        self.assertEqual((digest(STOCK), digest(H3), digest(NEW)), (ROW['sha_installed'], H3_SHA, ROW['sha_fixed']))
        self.assertEqual(len({STOCK, H3, NEW}), 3, 'the row lays another file than 0.1b9h3')

    def test_install_repair_remove(self):
        for f, v in self.each():
            s0 = f.snap()
            self.assertIn('1 of 1 files replaced', self.lay(f, v, NEW))
            self.assertEqual(self.now(), {digest(NEW)})
            self.assertIn('1 of 1 files replaced', self.lay(f, v, NEW))      # the same installer again
            self.assertEqual(self.now(), {digest(NEW)})
            self.put(STOCK)                                                  # Vox Populi's file put back by hand
            self.lay(f, v, NEW)
            self.assertEqual(self.now(), {digest(NEW)})
            self.back(f, s0)
            self.assertEqual(self.now(), {digest(STOCK)})

    def test_update_from_0_1b9h3(self):
        for f, v in self.each():
            s0 = f.snap()
            self.lay(f, v, H3)
            self.assertEqual(self.now(), {digest(H3)})
            self.assertIn('1 of 1 files replaced', self.lay(f, v, NEW, RELEASE_2))
            self.assertEqual(self.now(), {digest(NEW)})
            self.back(f, s0)
            self.assertEqual(self.now(), {digest(STOCK)})

    def test_another_file_is_left(self):
        for other in (STOCK + b'-- edited\r\n', STOCK.replace(b'\r\n', b'\n')):
            for f, v in self.each():
                self.put(other)
                s0 = f.snap()
                self.assertIn('1 left as they are', self.lay(f, v, NEW))
                self.assertEqual(self.now(), {digest(other)})
                self.back(f, s0)


class Modpack(Mods):
    form = 'modpack'


class ModsNoEui(Mods):
    """Without EUI there is no such file: none is made, nothing else changes."""
    eui = False
    test_install_repair_remove = test_update_from_0_1b9h3 = test_another_file_is_left = None

    def test_nothing_happens(self):
        for f, v in self.each():
            if f.pack_ui is not None:                    # a pack without EUI has Community Patch's CityView.lua there
                write(f.pack_ui / 'CityView.lua', b"-- another CityView.lua\r\n")
            s0 = f.snap()
            for fixed, release in ((H3, RELEASE_1), (NEW, RELEASE_2)):
                self.assertIn('1 not installed', self.lay(f, v, fixed, release))
                self.assertFalse((f.mods / tv.EUI).exists())
                if f.pack_ui is not None:
                    self.assertEqual((f.pack_ui / 'CityView.lua').read_bytes(), b"-- another CityView.lua\r\n")
                self.assertNotIn('\nvpfix\t', (f.mg / 'VP64' / 'install' / 'record.txt').read_text('utf-8-sig'))
            self.back(f, s0)


class ModpackNoEui(ModsNoEui):
    form = 'modpack'


if __name__ == '__main__':
    unittest.main()
