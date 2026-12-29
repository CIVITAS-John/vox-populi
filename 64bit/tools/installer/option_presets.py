"""The presets of the options menu for Python tools (ticket 6111): reads options/include/vp64_presets.h, their one definition.

    python -I tools/installer/option_presets.py [--header FILE]     prints them as JSON

presets() gives them in the menu's order: [{"id", "name", "text", "values": {key: number}}]; a key that a preset leaves alone is not in
its "values". rows() gives {key: ((recommended, fixes, low), resource)} with None for "left alone". What the file cannot be read as raises
ValueError. Python standard library only.
"""
import argparse
import json
import re
from pathlib import Path

HEADER = Path(__file__).resolve().parents[2] / 'options' / 'include' / 'vp64_presets.h'
ROW = re.compile(r'^\t\{"(\w+)", \{([^{}]+)\}, ([01])\},$')
PRESET = re.compile(r'\{"(\w+)",\s*"((?:[^"\\]|\\.)*)",\s*((?:"(?:[^"\\]|\\.)*"\s*)+)\}')


def _body(text, name):
    m = re.search(r'\b%s\[\w*\] = \{\n(.*?)\n\};' % name, text, re.S)
    if not m:
        raise ValueError(f'no {name}')
    return m.group(1)


def _names(text):
    got = [(i, n, ''.join(re.findall(r'"((?:[^"\\]|\\.)*)"', t))) for i, n, t in PRESET.findall(_body(text, 'kPresets'))]
    if not got or len({i for i, _, _ in got}) != len(got):
        raise ValueError('kPresets')
    return got


def rows(header=HEADER):
    text = Path(header).read_text(encoding='ascii')
    n, out = len(_names(text)), {}
    for line in _body(text, 'kPresetRows').splitlines():
        if not line.strip() or line.strip().startswith('//'):
            continue
        m = ROW.match(line)
        if not m:
            raise ValueError(f'not a row: {line.strip()}')
        values = tuple(None if v == 'kKeep' else int(v) for v in m.group(2).split(', '))
        if len(values) != n or m.group(1) in out:
            raise ValueError(f'row {m.group(1)}: {len(values)} values for {n} presets, or a second row')
        out[m.group(1)] = (values, int(m.group(3)))
    return out


def presets(header=HEADER):
    table = rows(header)
    return [{'id': i, 'name': name, 'text': text, 'values': {k: v[n] for k, (v, _) in table.items() if v[n] is not None}}
            for n, (i, name, text) in enumerate(_names(Path(header).read_text(encoding='ascii')))]


if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--header', type=Path, default=HEADER)
    print(json.dumps(presets(ap.parse_args().header), indent=1))
