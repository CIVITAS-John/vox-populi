"""Inputs of the options screen's offline test (ticket 5735): the records of live-options.md 4.2 and the screen's XML, as Lua.

Records, two sets:
  real   every option the installer's page offers. The table is read from options/src/vp64_options.cpp (its two arrays, as
         text), written as the schema and the default file that `server.exe --write-options` gives, and turned into the page by
         tools/installer/options_schema.py itself: kinds, values, parents and order are the installer's rules. With
         clang++ at hand test_vp64_menu_ui.py compares both texts with what the real code writes.
  small  made up here: every kind, group, network word, category and depth, two ranges, a negative range, brackets in the
         texts, a group no one has defined yet. No key of it is an option, so a name in the screen would show.

Nothing is written but what the caller asks for; no options file of a player is opened. Python standard library only.
"""
from __future__ import annotations

import re
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
sys.path.insert(0, str(REPO / 'tools' / 'installer'))
import options_schema as osch  # noqa: E402

TABLE = REPO / 'options' / 'src' / 'vp64_options.cpp'
CATEGORY = {'kCatNone': 0, 'kCatSwitch': 1, 'kCatBugfix': 2, 'kCatVisual': 3, 'kCatGameplay': 4}
CATEGORY_NAME = {0: None, 1: 'switch', 2: 'bugfix', 3: 'visual', 4: 'gameplay'}
GROUP = {'kLiveAtOnce': 'A', 'kLiveRedraw': 'B', 'kLiveHandOver': 'C', 'kLiveNextLoad': 'D', 'kLiveNextStart': 'E'}
NETWORK = {'kMpMustMatch': 'match', 'kMpPictureOnly': 'picture', 'kMpUnknown': 'unknown'}
# as a release ships them (D375); only here to have shipped values that differ from the defaults
OPTION_SET = {('performance', 'hiddenembarks'): 1, ('performance', 'aiskipvisualdrain'): 1, ('performance', 'aidrainunordered'): 1}

TOKEN = re.compile(r'\s+|//[^\n]*|"((?:[^"\\]|\\.)*)"|(-?\w+)|([{},])')
ESCAPE = {'n': '\n', '"': '"', '\\': '\\'}


def rows(source: str, array: str) -> list:
    """The initialisers of one array as lists of fields: a str for a string (adjacent ones joined), else ('name', text)."""
    start = source.index(array)
    pos = source.index('{', start) + 1
    out, row, field = [], None, None
    while True:
        m = TOKEN.match(source, pos)
        if not m:
            raise ValueError(f'{array}: not understood: {source[pos:pos + 60]!r}')
        pos = m.end()
        if m.group(1) is not None:
            field = (field or '') + re.sub(r'\\(.)', lambda e: ESCAPE[e.group(1)], m.group(1))
        elif m.group(2) is not None:
            field = ('name', m.group(2))
        elif m.group(3) == '{':
            row, field = [], None
        elif m.group(3) == ',':
            if row is not None:
                row.append(field)
                field = None
        elif m.group(3) == '}':
            if row is None:
                return out
            if field is not None:
                row.append(field)
            out.append(row)
            row, field = None, None


def read_table(path=TABLE):
    """[dict] of the whole-number options and of the text options that the installer's page offers, with their ids."""
    source = path.read_text('utf-8')
    defs, texts = [], []
    for i, r in enumerate(rows(source, 'const Def kDefs[kCount] = ')):
        if r[1] == '':
            continue
        n = [f[1] if isinstance(f, tuple) else f for f in r]
        if n[11] != '0':   # a test value
            continue
        defs.append({'id': i, 'section': n[0], 'key': n[1], 'default': int(n[3]), 'min': int(n[4]), 'max': int(n[5]), 'help': n[6],
                     'category': CATEGORY[n[7]], 'needs': None if n[8] == 'NULL' else n[8], 'title': n[9],
                     'group': GROUP[n[12]], 'mp': NETWORK[n[13]]})
    for i, r in enumerate(rows(source, 'const TextDef kTextDefs[kTextCount] = ')):
        n = [f[1] if isinstance(f, tuple) else f for f in r]
        texts.append({'id': i, 'section': n[0], 'key': n[1], 'default': n[2], 'help': n[3], 'title': n[4], 'group': GROUP[n[5]],
                      'mp': NETWORK[n[6]]})
    return defs, texts


def schema_text(defs, texts) -> str:
    def esc(s):
        return s.replace('\\', '\\\\').replace('\n', '\\n').replace('\t', '\\t')
    out = ['\t'.join([str(d['id']), d['section'], d['key'], str(d['default']), str(d['min']), str(d['max']), str(d['category']),
                      d['needs'] or '-', esc(d['title']), esc(d['help'])]) for d in defs]
    out += ['\t'.join([f't{t["id"]}', t['section'], t['key'], esc(t['default']), '-', '-', '-', '-', esc(t['title']), esc(t['help'])])
            for t in texts]
    return '\n'.join(out) + '\n'


def ini_text(defs, texts) -> str:
    """The default file's sections and option blocks in DefaultFileText's order (its header lines left out)."""
    def road(d):
        return d['key'].startswith(('Road', 'Rail'))
    plain = [d for d in defs if d['section'] != 'Extras']
    extras = [d for c in (1, 2, 3, 4) for r in (False, True) for d in defs
              if d['section'] == 'Extras' and d['category'] == c and road(d) == r]
    out, last = [], None
    for d in plain + texts + extras:
        out.append('')
        if d['section'] != last:
            out.append(f'[{d["section"]}]')
            last = d['section']
        out += ['; ' + h for h in d['help'].split('\n')]
        out.append(f'; {d["key"]} = "{d["default"]}"' if isinstance(d['default'], str) else f'; {d["key"]} = {d["default"]}')
    return '\r\n'.join(out) + '\r\n'


def without_values(text: str) -> str:
    """The help without its value lines (the contract; the product's own text is 5734's)."""
    out, value = [], False
    for ln in text.split('\n'):
        if osch.VALUE_RE.match(ln):
            value = True
        elif not (value and ln.startswith('   ')):
            value = False
            out.append(ln.strip())
    return '\n'.join(out)


def real_records() -> list:
    defs, texts = read_table()
    page = osch.build_page(schema_text(defs, texts), ini_text(defs, texts), OPTION_SET, 'i3')
    live = {d['key']: d for d in defs + texts}
    out = []
    for it in page.items:
        if it[0] != 'O':
            continue
        o, src = page.opts[it[2]], live[page.opts[it[2]].key]
        r = {'key': o.key, 'section': o.section, 'title': o.title, 'help': without_values(o.help), 'parent': o.parent, 'depth': it[1] - 1,
             'group': src['group'], 'mp': src['mp'], 'changeable': not o.locked, 'category': CATEGORY_NAME[o.category]}
        if o.text is not None:
            r.update(kind='text', default=o.text, shipped=o.text, maxbytes=osch.TEXT_MAX_BYTES)
        else:
            values = osch.value_lines(o)
            if osch.covers(o, values):
                raise ValueError(f'{o.key}: {osch.covers(o, values)}')
            r.update(kind='check' if o.binary else 'choice', default=o.default, shipped=o.start, min=o.min, max=o.max,
                     choices=[{'from': lo, 'to': hi, 'text': cap, 'full': full} for lo, hi, cap, full in values])
        out.append(r)
    return out


def small_records() -> list:
    on_off = [{'from': 1, 'to': 1, 'text': '1 = on (default)', 'full': 'on (default): as [shipped].'},
              {'from': 0, 'to': 0, 'text': '0 = off', 'full': 'off.'}]

    def rec(key, section, group, mp, kind='check', **more):
        r = {'key': key, 'section': section, 'title': 'Title of ' + key, 'help': 'What ' + key + ' does.\nA second paragraph.', 'kind': kind,
             'default': 1, 'shipped': 1, 'min': 0, 'max': 1, 'choices': on_off, 'depth': 0, 'group': group, 'mp': mp, 'changeable': True}
        r.update(more)
        return r
    ranged = [{'from': -1, 'to': -1, 'text': '-1 = all', 'full': 'all: every one.'},
              {'from': 0, 'to': 128, 'text': '0 to 128 = that many', 'full': 'that many: fewer.'}]
    two = [{'from': 0, 'to': 0, 'text': '0 = none', 'full': 'none'}, {'from': 1, 'to': 9, 'text': '1 to 9 = few', 'full': 'few'},
           {'from': 10, 'to': 10, 'text': '10 = ten', 'full': 'ten'}, {'from': 11, 'to': 1000, 'text': '11 to 1000 = many', 'full': 'many'}]
    looks = [{'from': n, 'to': n, 'text': f'{n} = look {n}', 'full': f'look {n}: in full.'} for n in range(4)]
    return [
        rec('AlphaFixed', 'One', 'E', 'unknown', changeable=False),
        rec('AlphaChild', 'One', 'C', 'picture', parent='AlphaFixed', depth=1),
        rec('AlphaGrandchild', 'One', 'C', 'unknown', parent='AlphaChild', depth=2),
        rec('BetaRange', 'One', 'B', 'picture', kind='choice', default=-1, shipped=-1, min=-1, max=128, choices=ranged),
        rec('GammaTwoRanges', 'Two', 'A', 'picture', kind='choice', default=0, shipped=60, min=0, max=1000, choices=two),
        rec('DeltaLoad', 'Two', 'D', 'picture', default=0),
        rec('DeltaLooks', 'Two', 'E', 'picture', kind='choice', default=0, shipped=2, min=0, max=3, choices=looks),
        rec('EpsilonText', 'Three', 'A', 'picture', kind='text', default='[VP] ', shipped='[VP] ', maxbytes=12, choices=None, min=None,
            max=None, title='Show [VP] in the title'),
        rec('SwitchFixes', 'More', 'B', 'unknown', category='switch'),
        rec('FixOne', 'More', 'A', 'picture', category='bugfix', parent='SwitchFixes', depth=1),
        rec('FixTwo', 'More', 'A', 'match', category='bugfix', parent='FixOne', depth=2),
        rec('SwitchLooks', 'More', 'B', 'unknown', category='switch', default=0, shipped=0),
        rec('LookOne', 'More', 'A', 'picture', category='visual', parent='SwitchLooks', depth=1, default=0),
        rec('SwitchPlay', 'More', 'A', 'match', category='switch', default=0, shipped=0),
        rec('PlayOne', 'More', 'A', 'match', category='gameplay', parent='SwitchPlay', depth=1, default=0, shipped=0),
        rec('NewGroup', 'More', 'Z', 'later', help=''),
    ]


def lua(v) -> str:
    if v is None:
        return 'nil'
    if isinstance(v, bool):
        return 'true' if v else 'false'
    if isinstance(v, int):
        return str(v)
    if isinstance(v, str):
        return '"' + ''.join(f'\\{b:03d}' if b < 32 or b > 126 or b in (34, 92) else chr(b) for b in v.encode('utf-8')) + '"'
    if isinstance(v, dict):
        return '{' + ', '.join(f'["{k}"] = {lua(x)}' for k, x in v.items() if x is not None) + '}'
    return '{' + ',\n'.join(lua(x) for x in v) + '}'


def xml_model(path: Path) -> dict:
    """{controls = elements, instances = {name = elements}}; an element is {kind, attr, kids}. The parts of a scroll bar and what a
    button shows only under the mouse are no controls of ours and are left out."""
    def element(e):
        return {'kind': e.tag, 'attr': dict(e.attrib), 'kids': [element(k) for k in e if k.tag not in ('ScrollBar', 'UpButton', 'DownButton',
                                                                                                      'ShowOnMouseOver')]}
    root = ET.parse(path).getroot()
    if root.tag != 'Context':
        raise ValueError(f'{path.name}: its root is {root.tag}, not Context')
    return {'controls': [element(e) for e in root if e.tag != 'Instance'],
            'instances': {e.attrib['Name']: [element(k) for k in e] for e in root if e.tag == 'Instance'}}
