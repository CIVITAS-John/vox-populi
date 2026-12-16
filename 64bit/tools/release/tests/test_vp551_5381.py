"""Ticket 5381 (D396, 2026-12-08): a take of Release-5.5.1 is a VP 5.5.1 take, not a 5.4.x one.

Before 5381, stages/instance.py VP_OF_TAG_RE gave None for 'Release-5.5.1' (impl-5384 #36770), so the take's tier fell
back to the 5.4.8 defaults (Tiny save, modpack548, mods548, the 5.4.8 kit). Now: vp_of_tag -> '5.5.1'; the 5.5.1 take
plays the 5.5 saves (instance.SAVES_OF_VP) on its own profiles (modpack551, mods551). Checked for 5.5, 5.5.1, 5.4.8 and
tags that name no release. Own code (GPL-3.0-or-later), impl-5381a.
"""
import os
import sys
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
sys.path.insert(0, str(HERE.parent / 'tiers'))
import take_release as tr  # noqa: E402
from stages import instance as I  # noqa: E402
sys.path.insert(0, str(HERE))
import export_fixture as xf  # noqa: E402  (ticket 0857: skips in an export)

TIER_STAGES = HERE.parent / 'tiers' / 'stages'
SHA55 = '6d1f3a1016624dc97bdd48f8f2a54e180ebb2237599e3119b653b19e968c0f57'


def ctx(tag):
    return type('C', (), {'tag': tag, 'who': 't'})()


class VpOfTag(unittest.TestCase):
    def test_55(self):
        for tag in ('Release-5.5', 'Release-5.5.0', 'Release-5.5-beta5'):
            self.assertEqual(I.vp_of_tag(tag), '5.5', tag)

    def test_551(self):
        for tag in ('Release-5.5.1', 'Release-5.5.1-beta2'):
            self.assertEqual(I.vp_of_tag(tag), '5.5.1', tag)

    def test_548_and_non_matches(self):
        # 5.4.8 has no TINY_SAVES_BY_VP row: None (TINY_SAVE); unknown releases and names: None
        for tag in ('Release-5.4.8', 'Release-5.4.8-beta4', 'Release-5.5.2', 'Release-5.5.05', 'Release-5.5.1.1',
                    'Release-5.6', 'master', 'beta5-cand', 'xRelease-5.5.1', '', None):
            self.assertIsNone(I.vp_of_tag(tag), tag)

    def test_saves_release(self):
        self.assertEqual(I.saves_release('5.5.1'), '5.5')
        self.assertEqual(I.saves_release('5.5'), '5.5')
        self.assertIsNone(I.saves_release(None))

    def test_tiny_save_of_551_is_the_55_save(self):
        p, h = I.tiny_save(ctx('Release-5.5.1'), {})
        self.assertEqual((p.name, h), ('REL55-TINY_0008.Civ5Save', SHA55))
        self.assertEqual(I.tiny_checklist_skip(ctx('Release-5.5.1')), ('leader_screen',))
        self.assertEqual(I.tiny_save(ctx('Release-5.4.8'), {}), (I.TINY_SAVE, I.TINY_SHA256))


class TierStages(unittest.TestCase):
    def setUp(self):
        # the take's suites (2026-12-09): in an export the tier stages are absent and these failed instead of skipping
        xf.skip_without(TIER_STAGES, 'the release tiers')   # ticket 0857: the tier module is not exported

    def test_modpack(self):
        m = tr.load_stage_module('modpack', TIER_STAGES)
        self.assertEqual(m.vp_defaults(ctx('Release-5.5.1')),
                         ('5.5.1', 'modpack551', 'Saves\\single\\MPK55-STD-T0019.Civ5Save'))
        self.assertEqual(m.vp_defaults(ctx('Release-5.5'))[:2], ('5.5', 'modpack55'))
        self.assertEqual(m.vp_defaults(ctx('Release-5.4.8')), (None, 'modpack548', m.SAVE_DEFAULT))
        self.assertEqual(m.vp_defaults(ctx('master')), (None, 'modpack548', m.SAVE_DEFAULT))

    def test_liveterrain(self):
        m = tr.load_stage_module('liveterrain', TIER_STAGES)
        saved = os.environ.pop('C5_RELEASE_LIVETERRAIN_SAVE', None)
        prof = os.environ.pop('C5_RELEASE_LIVETERRAIN_PROFILE', None)
        try:
            p, sha, why = m.save_of(ctx('Release-5.5.1'), 22)
            self.assertEqual((p.name, sha, why), ('REL55-TINY_0008.Civ5Save', SHA55, None))
            p, sha, why = m.save_of(ctx('Release-5.5.1'), 43)
            self.assertEqual((p.name, why), ('HI-0766-BASIC55-M43-T0.Civ5Save', None))
            self.assertEqual(m.settings(ctx('Release-5.5.1'))['profile'], 'mods551')
            self.assertEqual(m.settings(ctx('Release-5.5'))['profile'], 'mods55')
            self.assertEqual(m.settings(ctx('Release-5.4.8'))['profile'], 'mods548')
        finally:
            for k, v in (('C5_RELEASE_LIVETERRAIN_SAVE', saved), ('C5_RELEASE_LIVETERRAIN_PROFILE', prof)):
                if v is not None:
                    os.environ[k] = v

    def test_sweep_kit(self):
        import importlib.util
        name = 'tier_sweep_stage_under_test_5381'
        spec = importlib.util.spec_from_file_location(name, str(TIER_STAGES / 'sweep.py'))
        S = importlib.util.module_from_spec(spec)
        sys.modules[name] = S
        spec.loader.exec_module(S)
        saved = {k: os.environ.pop(k, None) for k in ('C5_RELEASE_SWEEP_KIT', 'C5_RELEASE_HI_VP')}
        try:
            ss = S.settings(ctx('x'))
            k = S.kit_choice(ctx('Release-5.5.1'), ss)
            self.assertEqual(Path(k['kit']), HERE.parents[2] / 'tools' / 'hi' / 'kit' / 'kit-55.json')
            self.assertEqual((k['vp'], k['kit_vp'], k['profile'], k['error']), ('5.5.1', '5.5', 'mods551', None))
            k = S.kit_choice(ctx('Release-5.5'), ss)
            self.assertEqual((k['vp'], k['kit_vp'], k['profile'], k['error']), ('5.5', '5.5', 'mods55', None))
            k = S.kit_choice(ctx('Release-5.4.8'), ss)
            self.assertEqual((k['kit_vp'], k['profile'], k['error']), ('5.4.8', 'mods548', None))
        finally:
            for kk, v in saved.items():
                if v is not None:
                    os.environ[kk] = v


if __name__ == '__main__':
    unittest.main()
