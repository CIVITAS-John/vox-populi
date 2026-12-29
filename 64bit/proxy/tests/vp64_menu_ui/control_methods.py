"""Which Lua methods the game's own screens call on which kind of control (ticket 5735).

    python -I -X utf8 proxy/tests/vp64_menu_ui/control_methods.py --assets "<game>/Assets"

Read only. Every Controls.<ID>:<Method> in a .lua is matched with the element of that ID in the .xml of the same name, and
the method names are counted per element type. Only names and counts are printed (D83); the stand-in controls of
standin.lua allow exactly the methods this shows for a type. Python standard library only.
"""
import argparse
import collections
import re
from pathlib import Path

ELEMENT = re.compile(r'<([A-Za-z]+)\b[^>]*?\bID="([A-Za-z0-9_]+)"')
CALL = re.compile(r'\bControls\.([A-Za-z0-9_]+):([A-Za-z]+)\s*\(')
COMMENT = re.compile(r'<!--.*?-->', re.S)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--assets', required=True, type=Path)
    a = ap.parse_args()
    count = collections.defaultdict(collections.Counter)
    for lua in sorted(a.assets.rglob('*.lua')):
        xml = lua.with_suffix('.xml')
        if not xml.is_file():
            continue
        kind = {i: t for t, i in ELEMENT.findall(COMMENT.sub('', xml.read_text('utf-8', 'replace')))}
        for i, m in CALL.findall(lua.read_text('utf-8', 'replace')):
            if i in kind:
                count[kind[i]][m] += 1
    for t in sorted(count):
        print(t + ': ' + ' '.join(f'{m}={n}' for m, n in count[t].most_common()))


if __name__ == '__main__':
    main()
