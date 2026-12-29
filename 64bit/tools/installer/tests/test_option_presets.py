"""Ticket 6111: tools/installer/option_presets.py reads options/include/vp64_presets.h, and refuses what it cannot read.

    python -I tools/installer/tests/test_option_presets.py          exit 0 = passed

The values themselves are checked against the option table by options/tests/test_options.cpp (TestPresets), and against what the
game's menu gets by proxy/tests/vp64_menu/test_vp64_menu.py. Standard library only; writes only into a temporary folder.
"""
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import option_presets as op  # noqa: E402


class Presets(unittest.TestCase):
    def test_order_and_names(self):
        self.assertEqual([p['name'] for p in op.presets()], ["Vern's Recommended", 'Fixes Only', 'Low Spec Mode'])

    def test_low_spec_differs_only_in_its_marked_rows(self):
        rows = op.rows()
        self.assertGreater(len(rows), 40)
        for key, ((_, fixes, low), resource) in rows.items():
            self.assertEqual(fixes != low, bool(resource), key)
        self.assertEqual(op.presets()[2]['values']['MaxFrameRate'], 60)

    def test_left_alone(self):
        for p in op.presets():
            self.assertNotIn('ServerRenderer', p['values'])
        self.assertIn('RoadLayout', op.presets()[0]['values'])
        self.assertNotIn('RoadLayout', op.presets()[1]['values'])

    def test_refusals(self):
        text = op.HEADER.read_text(encoding='ascii')
        row = '\t{"WhiteFogMask", {1, 1, 1}, 0},\n'
        self.assertIn(row, text)
        changed = {'a second row': text.replace(row, row * 2), 'two values': text.replace(row, row.replace('1, 1, 1', '1, 1')),
                   'no mark': text.replace(row, row.replace(', 0}', '}')), 'a word for a value': text.replace(row, row.replace('{1,', '{kOn,')),
                   'no table': text.replace('kPresetRows[]', 'kOther[]')}
        with tempfile.TemporaryDirectory() as d:
            f = Path(d) / 'h.h'
            for name, bad in changed.items():
                f.write_text(bad, encoding='ascii')
                with self.subTest(name), self.assertRaises(ValueError):
                    op.presets(f)


if __name__ == '__main__':
    unittest.main()
