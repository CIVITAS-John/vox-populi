"""The installer's options page, taken from the real code (one-off 9081).

build_installer.py runs the staged payload's VP64/server.exe (each variant's) with

    server.exe --write-options <ini> --write-options-schema <tsv>

(server/src/srv_write_options.h: the same Vp64Opt::DefaultFileText the proxy creates a missing VP64Options.ini with,
and the option table, one row per option). This module reads both, checks them against each other, and derives the
tree the installer's options page shows. Nothing here names an option, except [Renderer] ServerRenderer, which
`vp64helper on` owns (install.iss refuses it in a release's option set): the page shows it ticked and greyed.

Rules (installer-notes section 16):
  - the default file's option blocks: a block is the lines between blank lines; its option line is its LAST line, and
    only a line "; <Key> = <whole number>" with nothing after it counts (a help line such as "; ServerRenderer = 1)."
    does not); the block's other lines are the help, each "; " + one help line. Section headers repeat in the file
    ([Renderer] three times): the sections are grouped by name, in the order of their first appearance;
  - the blocks name exactly the table's keys, in the table's sections, with the table's defaults and help;
  - an option from 0 to 1 is a checkbox; every other option's help lists value lines "  <n> = ..." or
    "  <a> to <b> = ..." (continuation lines indented further; also the one-line form "  0 = off (default). 1 = on ...")
    that cover min..max exactly once: those are its radio buttons;
  - the tree: [Extras] switches (category 1) at the top of [Extras]; an extra (category 2, 3 or, since ticket 0787,
    4: a gameplay change, under EnableGameplayChanges) under the switch its
    help names ("needs <Switch> = 1"; every extra of one category must name the same switch), or under the extra its
    needsKey names; outside [Extras] an option whose help says "needs <Key> = 1", where <Key> is a checkbox option of
    the same section, under that option; dependents of other options stay at their section's top level;
  - starting values: the table's default, overlaid by the release's option set (VP64/release-options.txt);
    [Renderer] ServerRenderer: 1 when the configuration runs `vp64helper on` (i2, i3), else 0, and not changeable;
  - text options (ticket 0745, D255 G1; the schema's rows "t<n>", after the whole-number rows; the default file's block
    ends with '; <Key> = "<text>"'): each is one checkbox, kind T on the page: ticked (1, the start) = its text in
    force (the player's own, else the default), unticked (0) = the installer writes `<Key> = ""`. The release's option
    set holds whole numbers only, so it never names one;
  - offers (ticket 5388, D392): the release's option offers (the descriptor's "option_offers", the manifest's
    "option_offers") give an "a to b" radio button's number box the value it shows when the option's value lies
    outside that range (for example 0 = off); choosing the range then writes the box's value. An offer must lie in
    one "a to b" value line of a radio option (not a checkbox, a text option or [Renderer] ServerRenderer), else the
    build is refused;
  - presets (ticket 6121): the named sets of values of options/include/vp64_presets.h, read by option_presets.py, the
    same ones the game's options menu has. Each is a button of the page (set_presets). A preset that names a key the
    page does not have, an option the page does not let the player change, or a value outside the option's range
    refuses the build.
Python standard library only.
"""
from __future__ import annotations

import re
from dataclasses import dataclass, field

HELPER_OWNED = ('Renderer', 'ServerRenderer')   # set by `vp64helper on`; install.iss refuses it in an option set
HELPER_CONFIGS = ('i2', 'i3')
EXTRAS = 'Extras'
CAT_NONE, CAT_SWITCH, CAT_BUGFIX, CAT_VISUAL, CAT_GAMEPLAY = 0, 1, 2, 3, 4   # 4: ticket 0787
CAT_EXTRAS = (CAT_BUGFIX, CAT_VISUAL, CAT_GAMEPLAY)   # the categories of an extra (each under its own switch)
NAME_RE = re.compile(r'^[A-Za-z][A-Za-z0-9_]{0,63}$')
INT_RE = re.compile(r'^-?\d{1,9}$')
OPTION_LINE_RE = re.compile(r'^; ([A-Za-z][A-Za-z0-9_]*) = (-?\d{1,9})$')
TEXT_LINE_RE = re.compile(r'^; ([A-Za-z][A-Za-z0-9_]*) = "([^"]*)"$')   # ticket 0745: a text option's default line
TEXT_ID_RE = re.compile(r'^t\d{1,4}$')
TEXT_MAX_BYTES = 64   # Vp64Opt::kMaxTextBytes
VALUE_RE = re.compile(r'^  (-?\d{1,9})(?: to (-?\d{1,9}))? = (.*)$')
ONE_LINE_NEXT_RE = re.compile(r'^(.*?\.) (-?\d{1,9})(?: to (-?\d{1,9}))? = (.*)$')
NEEDS_RE = re.compile(r'\bneeds ([A-Za-z][A-Za-z0-9_]*) = 1\b', re.IGNORECASE)
TITLE_BAD = '\t\r\n|'   # one-off 9081: a title holds none of these (the Pascal rows split at '|')


class SchemaError(ValueError):
    """The schema, the default file or the option set is not what the page can be made from (a refusal)."""


@dataclass
class Opt:
    id: int
    section: str
    key: str
    default: int
    min: int
    max: int
    category: int
    needs: str | None
    help: str
    title: str = ''                               # one-off 9081: the row's label (Def::title), 1-45 characters
    values: list = field(default_factory=list)   # [(lo, hi, caption, text)] for a radio option, [] for a checkbox
    parent: str | None = None                     # key of the option it sits under, None = its section's top level
    start: int = 0
    locked: bool = False
    text: str | None = None                       # ticket 0745: a text option's default text (None: a whole number)
    offer: int | None = None                      # ticket 5388: the number box's value when the start is outside its range

    @property
    def binary(self) -> bool:
        return self.min == 0 and self.max == 1


# ------------------------------------------------------------------------------------------------- reading

def unescape(s: str) -> str:
    out, i = [], 0
    while i < len(s):
        c = s[i]
        if c == '\\':
            if i + 1 >= len(s):
                raise SchemaError(f'a help text ends in a lone backslash: {s[-40:]!r}')
            n = s[i + 1]
            m = {'\\': '\\', 'n': '\n', 'r': '\r', 't': '\t'}.get(n)
            if m is None:
                raise SchemaError(f'a help text holds the unknown escape \\{n}')
            out.append(m)
            i += 2
        else:
            out.append(c)
            i += 1
    return ''.join(out)


def parse_schema(text: str) -> list:
    """The rows of `server.exe --write-options-schema` (srv_write_options.h)."""
    if '\r' in text:
        raise SchemaError('the schema has a carriage return (LF line ends expected)')
    opts, keys = [], set()
    for n, ln in enumerate(text.split('\n'), 1):
        if ln == '':
            continue
        f = ln.split('\t')
        if len(f) != 10:
            raise SchemaError(f'schema line {n}: {len(f)} fields, 10 expected: {ln[:80]!r}')
        sid, sec, key, d, lo, hi, cat, needs, title, hlp = f
        if TEXT_ID_RE.match(sid):   # ticket 0745: a text option, one checkbox (module doc)
            if not NAME_RE.match(sec) or not NAME_RE.match(key) or (lo, hi, cat, needs) != ('-', '-', '-', '-'):
                raise SchemaError(f'schema line {n} is not t<id>, section, key, text, -, -, -, -, title, help: {ln[:80]!r}')
            txt = unescape(d)
            if len(txt.encode('utf-8')) > TEXT_MAX_BYTES or any(c in txt for c in '"|\t\r\n') or '{#' in txt or \
                    any(ord(c) < 0x20 or ord(c) == 0x7F for c in txt):
                raise SchemaError(f'{key}: its default text {txt!r} is not at most {TEXT_MAX_BYTES} bytes without a '
                                  'double quote, "|", "{#" or a control character')
            o = Opt(int(sid[1:]), sec, key, 1, 0, 1, CAT_NONE, None, unescape(hlp), unescape(title), text=txt)
        elif not sid.isdigit() or not NAME_RE.match(sec) or not NAME_RE.match(key) or \
                not all(INT_RE.match(x) for x in (d, lo, hi)) or cat not in ('0', '1', '2', '3', '4') or \
                (needs != '-' and not NAME_RE.match(needs)):
            raise SchemaError(f'schema line {n} is not id, section, key, default, min, max, category, needsKey, title, '
                              f'help: {ln[:80]!r}')
        else:
            if any(p.text is not None for p in opts):
                raise SchemaError(f'schema line {n}: a whole-number row after a text row (the text rows come last)')
            o = Opt(int(sid), sec, key, int(d), int(lo), int(hi), int(cat), None if needs == '-' else needs,
                    unescape(hlp), unescape(title))
        if not 1 <= len(o.title) <= 45 or o.title.endswith('.') or any(c in o.title for c in TITLE_BAD) or \
                '{#' in o.title:
            raise SchemaError(f'{key}: its title {o.title!r} is not 1-45 characters without a trailing period, tab, '
                              'line break or "|" (every option has a short title in the options table, Def::title)')
        if key.lower() in keys:
            raise SchemaError(f'schema line {n}: the key {key} is there twice')
        keys.add(key.lower())
        if not o.min <= o.default <= o.max:
            raise SchemaError(f'{key}: default {o.default} outside its range {o.min} to {o.max}')
        if (o.section == EXTRAS) != (o.category != CAT_NONE):
            raise SchemaError(f'{key}: category {o.category} in [{o.section}] (only [Extras] options have one)')
        opts.append(o)
    if not opts:
        raise SchemaError('the schema is empty')
    return opts


def parse_ini(text: str):
    """(section order, [(section, key, default, help)]) of the default file's option blocks (rules: module doc); default
    is an int, or for a text option (its last line '; <Key> = "<text>"', ticket 0745) the text, a str."""
    lines = text.split('\r\n')
    if any('\n' in ln or '\r' in ln for ln in lines):
        raise SchemaError('the default file has a line end other than CRLF')
    blocks, cur, section, order = [], [], None, []
    for ln in lines + ['']:
        if ln.strip() == '':
            if cur:
                blocks.append((section, cur))
                cur = []
            continue
        t = ln.strip()
        if t.startswith('[') and t.endswith(']') and not cur:
            section = t[1:-1].strip()
            if section not in order:
                order.append(section)
            continue
        if not ln.startswith(';'):
            raise SchemaError(f'the default file has a line that is not a comment: {ln[:80]!r}')
        cur.append(ln)
    out = []
    for sec, blk in blocks:
        m = OPTION_LINE_RE.match(blk[-1])
        tm = None if m else TEXT_LINE_RE.match(blk[-1])
        if not m and not tm:
            continue   # the header, the [Extras] comment
        name = (m or tm).group(1)
        if sec is None:
            raise SchemaError(f'the option {name} comes before any section')
        hl = []
        for h in blk[:-1]:
            if not (h.startswith('; ') or h == ';'):
                raise SchemaError(f'{name}: a help line without "; ": {h[:80]!r}')
            hl.append(h[2:])
        out.append((sec, name, int(m.group(2)) if m else tm.group(2), '\n'.join(hl)))
    return order, out


def value_lines(o: Opt) -> list:
    """[(lo, hi, caption, text)] of a radio option's help (module doc); text is the value's whole text (continuation
    lines joined), caption "<n> = <its first clause>" (first_clause)."""
    vals, last = [], None
    for ln in o.help.split('\n'):
        m = VALUE_RE.match(ln)
        if m:
            lo, hi, txt = int(m.group(1)), int(m.group(2) if m.group(2) is not None else m.group(1)), m.group(3)
            while True:   # the one-line form: "0 = off (default). 1 = on ..."
                n = ONE_LINE_NEXT_RE.match(txt)
                if not n:
                    break
                vals.append([lo, hi, n.group(1), n.group(1)])
                lo = int(n.group(2))
                hi = int(n.group(3) if n.group(3) is not None else n.group(2))
                txt = n.group(4)
            last = [lo, hi, txt, txt]
            vals.append(last)
        elif last is not None and ln.startswith('   ') and ln.strip():
            last[3] += ' ' + ln.strip()
        else:
            last = None
    out = []
    for lo, hi, _cap, txt in vals:
        if lo > hi:
            raise SchemaError(f'{o.key}: the value line "{lo} to {hi}" runs backwards')
        out.append((lo, hi, (f'{lo} to {hi}' if hi != lo else f'{lo}') + ' = ' + first_clause(txt), txt.strip()))
    return out


def first_clause(txt: str) -> str:
    """A radio button's caption: the value's text up to its first ': ' or '. ' (the whole text when it has none)."""
    t = ' '.join(txt.split())
    cut = [i for i in (t.find(': '), t.find('. ')) if i >= 0]
    t = t[:min(cut)] if cut else t
    return t.rstrip('.').strip()


def covers(o: Opt, vals) -> str:
    """'' when the value lines cover o.min..o.max exactly once, else why not."""
    if not vals:
        return 'its help lists no value lines ("  <n> = ..." or "  <a> to <b> = ...")'
    iv = sorted((lo, hi) for lo, hi, _c, _t in vals)
    nxt = o.min
    for lo, hi in iv:
        if lo < nxt:
            return f'the value {lo} is listed twice (or a range overlaps)'
        if lo > nxt:
            return f'the value {nxt} is not listed'
        nxt = hi + 1
    if nxt != o.max + 1:
        return f'the values end at {nxt - 1}, the range at {o.max}' if nxt <= o.max else \
            f'a value above the range\'s end {o.max} is listed'
    return ''


def parse_option_set(text: str) -> dict:
    """{(section, key): value} of VP64/release-options.txt ("Section<TAB>Key<TAB>Value", '#' lines skipped)."""
    out = {}
    for ln in text.replace('\r\n', '\n').split('\n'):
        t = ln.lstrip('﻿')
        if not t.strip() or t.strip().startswith('#'):
            continue
        f = [x.strip() for x in t.split('\t')]
        if len(f) != 3 or not NAME_RE.match(f[0]) or not NAME_RE.match(f[1]) or not INT_RE.match(f[2]):
            raise SchemaError(f'the option set has a row that is not "Section<TAB>Key<TAB>integer": {ln[:80]!r}')
        k = (f[0].lower(), f[1].lower())
        if k in out:
            raise SchemaError(f'the option set names [{f[0]}] {f[1]} twice')
        out[k] = int(f[2])
    return out


# ------------------------------------------------------------------------------------------------- checking

@dataclass
class Page:
    sections: list          # section names in the default file's order
    opts: list              # Opt, in the schema's (table's) order
    items: list             # [('S', section) | ('O', level, opt index)] in display order
    presets: list = field(default_factory=list)   # ticket 6121: [(id, name, text, {opt index: value})], set_presets

    def by_key(self, key):
        for i, o in enumerate(self.opts):
            if o.key.lower() == key.lower():
                return i, o
        return None, None


def offer_range(o: Opt):
    """(lo, hi) of the "a to b" value line that holds o.offer, or None (no offer)."""
    if o.offer is None:
        return None
    for lo, hi, _c, _t in o.values:
        if lo < hi and lo <= o.offer <= hi:
            return lo, hi
    return None


def build_page(schema_text: str, ini_text: str, option_set: dict, config: str, offers: dict | None = None) -> Page:
    """Checks the two outputs of server.exe against each other and derives the page (module doc). SchemaError on any
    mismatch. offers (ticket 5388): {(section, key) lower case: int}, the release's option offers (module doc)."""
    opts = parse_schema(schema_text)
    order, blocks = parse_ini(ini_text)
    by = {o.key.lower(): o for o in opts}
    seen = set()
    for sec, key, d, hlp in blocks:
        o = by.get(key.lower())
        if o is None:
            raise SchemaError(f'the default file has an option line "; {key} = {d}" the schema does not name')
        if key.lower() in seen:
            raise SchemaError(f'the default file has the option {key} twice')
        seen.add(key.lower())
        want = o.default if o.text is None else o.text
        if o.key != key or o.section != sec or type(d) is not type(want) or d != want:
            raise SchemaError(f'the default file has [{sec}] {key} = {d!r}, the schema [{o.section}] {o.key} = {want!r}')
        if o.help != hlp:
            raise SchemaError(f'{key}: the default file\'s help differs from the schema\'s')
    missing = [o.key for o in opts if o.key.lower() not in seen]
    if missing:
        raise SchemaError(f'the default file has no option line for {", ".join(missing)}')
    # checkboxes and radio buttons
    for o in opts:
        if o.binary:
            continue
        o.values = value_lines(o)
        why = covers(o, o.values)
        if why:
            raise SchemaError(f'[{o.section}] {o.key} ({o.min} to {o.max}) is no checkbox and {why}')
        for _lo, _hi, cap, _t in o.values:
            if '|' in cap:
                raise SchemaError(f'{o.key}: a value line holds "|": {cap[:60]!r}')
    for o in opts:
        if '{#' in o.help:
            raise SchemaError(f'{o.key}: the help holds "{{#", which the installer\'s preprocessor would expand')
    # the tree
    switch_of = {}
    for o in opts:
        if o.category in CAT_EXTRAS:
            named = [m.group(1) for m in NEEDS_RE.finditer(' '.join(o.help.split()))
                     if by.get(m.group(1).lower()) is not None and by[m.group(1).lower()].category == CAT_SWITCH]
            if len(set(n.lower() for n in named)) != 1:
                raise SchemaError(f'the extra {o.key} names {len(set(named))} category switches in its help '
                                  '("needs <Switch> = 1"); one expected')
            sw = by[named[0].lower()].key
            if switch_of.setdefault(o.category, sw) != sw:
                raise SchemaError(f'the extras of category {o.category} name different switches: {switch_of[o.category]} '
                                  f'and {sw} ({o.key})')
    if len(set(switch_of.values())) != len(switch_of):
        raise SchemaError(f'two categories of extras name the same switch: {switch_of}')
    for o in opts:
        if o.category == CAT_SWITCH:
            if not o.binary:
                raise SchemaError(f'the category switch {o.key} is no checkbox')
            o.parent = None
        elif o.category in CAT_EXTRAS:
            if o.needs:
                n = by.get(o.needs.lower())
                if n is None or n.category not in CAT_EXTRAS:
                    raise SchemaError(f'the extra {o.key} needs {o.needs}, which is not an extra')
                o.parent = n.key
            else:
                o.parent = switch_of[o.category]
        else:
            o.parent = None
            for m in NEEDS_RE.finditer(' '.join(o.help.split())):
                n = by.get(m.group(1).lower())
                if n is not None and n is not o and n.binary and n.section == o.section:
                    o.parent = n.key
                    break
    for o in opts:   # no cycle
        seen_chain, p = {o.key}, o.parent
        while p:
            if p in seen_chain:
                raise SchemaError(f'the options {", ".join(sorted(seen_chain))} sit under each other in a circle')
            seen_chain.add(p)
            p = by[p.lower()].parent
        if o.parent and not by[o.parent.lower()].binary:
            raise SchemaError(f'{o.key} would sit under {o.parent}, which is no checkbox')
    # the starting values
    hs, hk = HELPER_OWNED
    helper = by.get(hk.lower())
    if helper is None or helper.section != hs or not helper.binary:
        raise SchemaError(f'[{hs}] {hk} (set by `vp64helper on`) is not a checkbox of the schema')
    for o in opts:
        o.start = o.default
    for (s, k), v in option_set.items():
        o = by.get(k)
        if o is None or o.section.lower() != s:
            raise SchemaError(f'the release\'s option set names [{s}] {k}, which the schema does not have')
        if o is helper:
            raise SchemaError(f'the release\'s option set names [{hs}] {hk}, which `vp64helper on` sets')
        if o.text is not None:
            raise SchemaError(f'the release\'s option set names the text option [{o.section}] {o.key} (whole numbers only)')
        if not o.min <= v <= o.max:
            raise SchemaError(f'the release\'s option set gives {o.key} = {v}, outside {o.min} to {o.max}')
        o.start = v
    for (s, k), v in (offers or {}).items():   # ticket 5388
        o = by.get(k)
        if o is None or o.section.lower() != s:
            raise SchemaError(f'the release\'s option offers name [{s}] {k}, which the schema does not have')
        if o is helper:
            raise SchemaError(f'the release\'s option offers name [{hs}] {hk}, which `vp64helper on` sets')
        if o.text is not None or o.binary:
            raise SchemaError(f'the release\'s option offers name [{o.section}] {o.key}, which is a '
                              f'{"text option" if o.text is not None else "checkbox"} (an offer fills an "a to b" '
                              'radio button\'s number box)')
        o.offer = v
        if offer_range(o) is None:
            rng = ', '.join(f'{lo} to {hi}' for lo, hi, _c, _t in o.values if lo < hi) or 'none'
            o.offer = None
            raise SchemaError(f'the release\'s option offers give {o.key} = {v}, which lies in none of its "a to b" '
                              f'value lines ({rng})')
    helper.locked = True
    helper.start = 1 if config in HELPER_CONFIGS else 0
    # display order: sections as the default file has them; in each, the options in the file's order, children after
    # their parent
    file_order = [by[k.lower()] for _s, k, _d, _h in blocks]
    idx = {o.key: i for i, o in enumerate(opts)}
    items = []

    def put(o, level):
        items.append(('O', level, idx[o.key]))
        for c in file_order:
            if c.parent == o.key:
                put(c, level + 1)

    for sec in order:
        tops = [o for o in file_order if o.section == sec and o.parent is None]
        if not tops:
            continue
        items.append(('S', sec))
        for o in tops:
            put(o, 1)
    if sum(1 for it in items if it[0] == 'O') != len(opts):
        raise SchemaError('an option sits under an option of another section (internal)')
    return Page([s for s in order if any(o.section == s for o in opts)], opts, items)


def set_presets(page: Page, presets: list) -> None:
    """Ticket 6121: the page's preset buttons from option_presets.presets() (module doc). SchemaError on a preset the page
    cannot apply as the game's menu does."""
    out = []
    for p in presets:
        for what in ('id', 'name', 'text'):
            s = p[what]
            if not s or any(c in s for c in '|\\\t\r\n') or '{#' in s:
                raise SchemaError(f'the preset {p["id"]!r}: its {what} {s!r} is empty or holds "|", "{{#", a backslash, a '
                                  'tab or a line break')
        values = {}
        for key, v in p['values'].items():
            i, o = page.by_key(key)
            if o is None:
                raise SchemaError(f'the preset "{p["name"]}" names {key}, which the page does not have')
            if o.locked or o.text is not None:
                raise SchemaError(f'the preset "{p["name"]}" names {key}, which '
                                  + ('the player cannot change on the page' if o.locked else 'is a text option'))
            if not o.min <= v <= o.max:
                raise SchemaError(f'the preset "{p["name"]}" gives {key} = {v}, outside {o.min} to {o.max}')
            values[i] = v
        out.append((p['id'], p['name'], p['text'], values))
    page.presets = out


# ------------------------------------------------------------------------------------------------- Pascal

def _pas(s: str) -> str:
    """A Pascal string expression: quotes doubled, line breaks as #13#10."""
    parts = s.split('\n')
    return '#13#10'.join("'" + p.replace("'", "''") + "'" for p in parts)


def pascal(page: Page) -> list:
    """The lines of procedure P64OptData (patch64.iss's options page reads them):
       Opts:  'section|key|default|min|max|kind|start|locked|parent|title'   kind B (checkbox) or R (radio); parent =
              the index of the option it sits under, -1 at the section's top; title = the row's label (Def::title);
              one row per option, in the table's order; ticket 0745: a text option is kind T (a checkbox, default
              1, min 0, max 1) with an eleventh field, its default text: '...|title|text'
       Help:  the option's help (line breaks CRLF), same index
       Vals:  'option index|lo|hi|caption' per radio button; ticket 5388: the "a to b" button that holds the option's
              offer has a fifth field, the offer: 'option index|lo|hi|caption|offer' (its number box starts at it when
              the option's value lies outside lo..hi)
       Items: 'S|section' or 'O|level|option index', in display order."""
    idx = {o.key: i for i, o in enumerate(page.opts)}
    out = ['procedure P64OptData(Opts, Help, Vals, Items: TStringList);', 'begin']
    for o in page.opts:
        par = idx[o.parent] if o.parent else -1
        kind = 'T' if o.text is not None else 'B' if o.binary else 'R'
        row = f"{o.section}|{o.key}|{o.default}|{o.min}|{o.max}|{kind}|{o.start}|" \
              f"{int(o.locked)}|{par}|{o.title}" + (f'|{o.text}' if o.text is not None else '')
        out.append(f'  Opts.Add({_pas(row)});')
        out.append(f'  Help.Add({_pas(o.help)});')
    for i, o in enumerate(page.opts):
        orng = offer_range(o)
        for lo, hi, cap, _t in o.values:
            extra = f'|{o.offer}' if orng == (lo, hi) else ''   # ticket 5388
            out.append(f'  Vals.Add({_pas(f"{i}|{lo}|{hi}|{cap}{extra}")});')
    for it in page.items:
        out.append(f"  Items.Add({_pas('S|' + it[1] if it[0] == 'S' else f'O|{it[1]}|{it[2]}')});")
    out.append('end;')
    return out


def pascal_presets(page: Page) -> list:
    """The lines of procedure P64PresetData (ticket 6121): 'P|id|name|text' per preset, in the menu's order, each followed by its
       values, 'V|option index|value'. A procedure of its own, after P64OptData: released launchers read that one's rows out
       of the .exe and stop at the first text after its Items (release-builds.md 37.6)."""
    out = ['procedure P64PresetData(Presets: TStringList);', 'begin']
    for pid, name, text, values in page.presets:
        out.append(f"  Presets.Add({_pas(f'P|{pid}|{name}|{text}')});")
        out += [f"  Presets.Add('V|{i}|{v}');" for i, v in values.items()]
    out.append('end;')
    return out


def summary(page: Page) -> list:
    """One line per tree item (for the build record and the tests): '[Section]' or '<indent>Key = start (kind)'."""
    out = []
    for it in page.items:
        if it[0] == 'S':
            out.append(f'[{it[1]}]')
        else:
            o = page.opts[it[2]]
            kind = f'text checkbox: "{o.text}" or ""' if o.text is not None else 'checkbox' if o.binary else 'radio ' + ', '.join(
                (f'{lo}..{hi}' if hi != lo else str(lo)) for lo, hi, _c, _t in o.values)
            if o.offer is not None:   # ticket 5388
                kind += f', box offers {o.offer}'
            out.append('  ' * it[1] + f'{o.key} = {o.start} ({kind}{", locked" if o.locked else ""})')
    return out
