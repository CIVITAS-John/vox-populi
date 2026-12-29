"""Offline test of the in-game options screen (ticket 5735): proxy/ui/VP64OptionsMenu.lua and .xml against stand-in controls
made from that XML, in stock Lua 5.1.4. No game is started and no options file of a player is opened.

    python -I -X utf8 proxy/tests/vp64_menu_ui/test_vp64_menu_ui.py --scratch <new or empty dir>          the desk's run: compiles
    python -I -X utf8 proxy/tests/vp64_menu_ui/test_vp64_menu_ui.py --scratch <dir> --lua-dll <lua51_x64.dll>    no compile

1. table     (desk's run) the option table as fixture.py reads it equals what the real options code writes (the installer
             tests' stand-in server.exe, built with LLVM clang++): the schema byte for byte, the default file block by block.
2. xml       the XML is well formed; its styles, fonts and colour sets are names the game's own screens use.
3. screen    menu_test.lua passes. The desk's run builds lua.exe from the verified 5.1.4 source (tools/x64-dll/lua51/fetch.py).
4. negative  the same test fails for each copy of the screen with one fault put in.
Exit code 0 when every check passes, else 1. Expected: about 1 minute with the two compiles, seconds without.
Outputs only under --scratch. Python 3 standard library only.
"""
import argparse
import re
import shutil
import subprocess
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(REPO / 'tools' / 'x64-dll' / 'lua51'))
import fixture  # noqa: E402
import option_presets  # noqa: E402  (tools/installer: fixture put it on the path)

SCREEN = REPO / 'proxy' / 'ui' / 'VP64OptionsMenu.lua'
XML = REPO / 'proxy' / 'ui' / 'VP64OptionsMenu.xml'
LLVM = Path('C:/Program Files/LLVM/bin')
RESULTS = []

# names only, seen in the EXE's Assets on 2026-12-18 (D83: used by name, nothing copied)
NAMES = {'Style': {'ZoomButton', 'SmallButton', 'BoxButton', 'BGBlock', 'Grid9DetailFive140', 'GridBlackIndent8', 'VertSlider', 'ScrollBarUp',
                   'ScrollBarDown', 'Grid9FrameTurnsHL'},
         'Font': {'TwCenMT14', 'TwCenMT16', 'TwCenMT18', 'TwCenMT20', 'TwCenMT22', 'TwCenMT24'},
         'Texture': {'bar300x2.dds', 'Assets/UI/Art/Controls/ScrollBarRight.dds'},
         'ColorSet': {'Beige_Black', 'Beige_Black_Alpha'}, 'FontStyle': {'Shadow'}}

# (what the fault is, the screen's text, the text in its place): each must occur once, and each copy must fail the test
FAULTS = [
    ('a change shown before it is in force', "		SetCheck(c.Check, (Value(rec) or 0) ~= 0)\n",
     "		SetCheck(c.Check, (pending[rec.key] and pending[rec.key].want or Value(rec) or 0) ~= 0)\n"),
    ('no lock in a network game', 'if state and state.network and rec.mp ~= "picture" then', 'if state and state.network and rec.mp == "match" then'),
    ('no waiting text', 'if p.t >= WAIT_S and not p.slow then', 'if p.t >= 30 and not p.slow then'),
    ('a second button at a second attach', '		if not attached[name] then\n', '		if true then\n'),
    ('group D has the mark of group E', 'D = TEXT.next_load', 'D = TEXT.next_start'),
    ('set back to the default', '	Ask(rec, rec.shipped)\n', '	Ask(rec, rec.default)\n'),
    ('not greyed', 'state.off[rec.key] ~= nil or Lock(rec) ~= nil\n', 'Lock(rec) ~= nil\n'),
    ('the game\'s refusal not told', "	local no = state and state.refused[key]", "	local no = nil"),
    ('the value the game still uses not told', '	if state and state.waits[key] then\n', '	if false then\n'),
    ('an option without effect not told', '	local idle = state and state.ineffect[key]', '	local idle = nil'),
    ('"at the moment" said as "until the next start"', 'idle.ends == "itself" and TEXT.not_now or TEXT.not_this_start', 'TEXT.not_this_start'),
    ('the end of the state not seen', '(rev ~= revision or mark ~= effect)', 'rev ~= revision'),
    ('the mark beside "not in effect"', '		out[#out + 1] = Plain(idle.why)\n		return table.concat(out, "[NEWLINE]")\n', '		out[#out + 1] = Plain(idle.why)\n'),
    ('a refusal shown as waiting', '	if ok and done == true then\n', '	if ok then\n'),
    ('the state asked every frame', 'next(pending) ~= nil and sincePoll >= POLL_S', 'next(pending) ~= nil'),
    ('Esc closes the screen under the question', 'if confirmChanges then CloseConfirm() else Close() end', 'Close()'),
    ('a control the XML lacks', 'Controls.CloseText:SetText', 'Controls.CloseLabel:SetText'),
    ('brackets reach the interface', '	s = string.gsub(s, "%[", "(")\n', ''),
    ('our own tick taken for a click', '	quiet = true\n', ''),
    ('rows of 45 px', 'local MENU_ROW = 40 ', 'local MENU_ROW = 45 '),
    ('our entry below Retire', '		if c then c:ChangeParent(stack) end\n', ''),
    ('no sign on a row without a box', '		c.Field:SetHide(not field)\n', '		c.Field:SetHide(true)\n'),
    ('a preset that does not ask', '	OpenConfirm(changes, table.concat(out, "[NEWLINE]"), TEXT.preset_yes)\n', '	OpenConfirm(changes, "", TEXT.preset_yes)\n	ConfirmYes()\n'),
    ('a preset takes no notice of a lock', '			if CanChange(rec) then changes[#changes + 1]', '			if true then changes[#changes + 1]'),
]


def check(name, ok, detail=''):
    RESULTS.append(bool(ok))
    print(('ok   ' if ok else 'FAIL ') + name + (('  [' + str(detail)[-3000:] + ']') if detail and not ok else ''))
    return ok


def run(cmd, cwd, timeout=120):
    return subprocess.run([str(c) for c in cmd], cwd=str(cwd), capture_output=True, text=True, encoding='utf-8', errors='replace', timeout=timeout)


def test_table(scratch):
    import build_installer as bi   # tools/installer is on the path (fixture.py)
    import options_schema as osch
    exe = scratch / 'standin' / 'VP64' / 'VP64Server.exe'
    exe.parent.mkdir(parents=True, exist_ok=True)
    cp = run([LLVM / 'clang++.exe', '-O1', '-std=c++14', '-I', REPO / 'options' / 'include', '-I', REPO / 'server' / 'src',
              REPO / 'tools' / 'installer' / 'tests' / 'standin_server.cpp', REPO / 'server' / 'src' / 'srv_write_options.cpp',
              fixture.TABLE, '-o', exe], scratch)
    if not check('table: the options code compiled', cp.returncode == 0, cp.stdout + cp.stderr):
        return
    if (scratch / 'run').exists():
        shutil.rmtree(scratch / 'run')   # this script's own folder of an earlier run: run_options_verbs wants a new one
    ini, schema, _sha = bi.run_options_verbs(exe.parent.parent, scratch / 'run')
    defs, texts = fixture.read_table()
    check('table: the schema is the real one', schema == fixture.schema_text(defs, texts))
    check('table: the default file has the same sections, options and help',
          osch.parse_ini(ini) == osch.parse_ini(fixture.ini_text(defs, texts)))


def test_xml():
    try:
        root = ET.parse(XML).getroot()
    except ET.ParseError as e:
        return check('xml: well formed', False, e)
    check('xml: well formed', True)
    for attr, known in NAMES.items():
        unknown = {e.attrib[attr] for e in root.iter() if attr in e.attrib} - known
        check(f'xml: every {attr} is a name of the game\'s', not unknown, unknown)
    return True


def build_lua(scratch):
    """lua.exe from the verified stock source, or None."""
    import fetch
    src = Path(fetch.ensure_lua(scratch / 'lua'))
    exe = scratch / 'lua.exe'
    cp = run([LLVM / 'clang.exe', '-O1', '-w', '-D_CRT_SECURE_NO_WARNINGS'] +
             sorted(p for p in src.glob('*.c') if p.name not in ('luac.c', 'print.c')) + ['-o', exe], scratch, 300)
    if not check('screen: stock Lua built', cp.returncode == 0 and exe.is_file(), cp.stdout + cp.stderr):
        return None
    cp = run([exe, '-v'], scratch)
    return [exe] if check('screen: it is Lua 5.1.4', 'Lua 5.1.4' in cp.stdout + cp.stderr, cp.stdout + cp.stderr) else None


def run_screen(lua, scratch, name, screen):
    """(exit code, output) of menu_test.lua over one screen file."""
    boot = scratch / f'{name}.lua'
    given = {'standin': str(HERE / 'standin.lua'), 'screen': str(screen), 'xml_file': str(XML), 'xml': fixture.xml_model(XML),
             'small': fixture.small_records(), 'real': fixture.real_records(),
             'presets': option_presets.presets()}
    boot.write_text('IN = ' + fixture.lua(given) + '\ndofile(' + fixture.lua(str(HERE / 'menu_test.lua')) + ')\n', 'utf-8')
    cp = run(lua + [boot], scratch)
    return cp.returncode, cp.stdout + cp.stderr


def test_screen(lua, scratch, verbose):
    rc, out = run_screen(lua, scratch, 'screen', SCREEN)
    m = re.search(r'menu_test: (\d+)/(\d+) checks passed in (\d+) tests', out)
    if verbose or rc:
        print('\n'.join('    ' + ln for ln in out.splitlines()[:80]))
    check('screen: ' + (m.group(0) if m else f'no summary line (exit {rc})'), rc == 0 and m and m.group(1) == m.group(2))
    good = SCREEN.read_text('utf-8')
    for i, (what, old, new) in enumerate(FAULTS):
        if not check(f'negative {i + 1}: the place of "{what}" is there once', good.count(old) == 1, good.count(old)):
            continue
        bad = scratch / f'fault{i + 1}' / SCREEN.name
        bad.parent.mkdir(parents=True, exist_ok=True)
        bad.write_bytes(good.replace(old, new).encode('utf-8'))
        rc, out = run_screen(lua, scratch, f'fault{i + 1}', bad)
        first = next((ln for ln in out.splitlines() if ln.startswith('FAIL')), '')
        check(f'negative {i + 1}: {what}: found', rc != 0 and first, f'exit {rc}')
        if verbose:
            print('    ' + first[:200])


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--scratch', required=True, type=Path)
    ap.add_argument('--lua-dll', type=Path, help='a ready-built lua51_x64.dll: nothing is compiled, check 1 is left out')
    ap.add_argument('-v', action='store_true')
    a = ap.parse_args()
    scratch = a.scratch.resolve()
    scratch.mkdir(parents=True, exist_ok=True)
    if a.lua_dll:
        print('not run: 1. table (it needs a compile)')
        lua = [sys.executable, '-I', '-X', 'utf8', HERE / 'luarun.py', a.lua_dll.resolve()]
    else:
        test_table(scratch)
        lua = build_lua(scratch)
    test_xml()
    if lua:
        test_screen(lua, scratch, a.v)
    print(f'test_vp64_menu_ui: {sum(RESULTS)}/{len(RESULTS)} passed')
    return 0 if RESULTS and all(RESULTS) else 1


if __name__ == '__main__':
    sys.exit(main())
