"""Ticket 5185 (W242, epic 0042, 2026-12-04): trigger_scene's --product runs every fight switch as the server does, and
this test fails when a server fight default differs from what --product gives (research/05-graphics-composition/
unit-combat-server.md 18.91; 5184's keys5184.py found type2_phase2 differing on 2026-12-04, 18.90).

    python -I server/tests/effects/test_product_switches.py [--exe <trigger_scene.exe>] [--root <tree>]
    PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest -q -p no:cacheprovider server/tests/effects/test_product_switches.py
      (the runtime part with C5_TRIGGER_SCENE_EXE=<trigger_scene.exe>; without it that part is skipped, said loudly)

STATIC (always): for every `params.X = r_.m_Y;` at the server's one CombatParams site (srv_units_anim.cpp) it walks the
chain the product's value takes: AnimRunner::m_Y's default (srv_units_anim.h) <- its setter <- the UnitsOptions field F
srv_units_scene.cpp passes (`->setZ(m_opt.F)`) <- F's default (srv_units_scene.h) <- the host's `o.unitsOpt.F = g_W != 0`
and g_W's initial value and resets (srv_render_host.cpp), or the [Extras] row's default (options/src/vp64_options.cpp)
when the host reads g_W from an extra; a field in NO_HOST (a switch with no host key by design) ends the chain at its
UnitsOptions default and FAILs if the host sets it after all (ticket 5655). FAIL when the layers disagree (the
product's value is then not one value), when a link of the chain cannot be parsed (named), when a CombatParams bool
the server sets is not in the `r_.m_Y` form, when the
server has a second CombatParams site, or when trigger_scene.cpp lacks `player.params.X = L;` (or `sw.X = L;` in
its fillSwitches) with a --product line
`L = prod.F;` (the field the server uses). The switches whose trigger_scene default arm (the library's, combat.h) differs
from the product are listed, not failed: the default arms stay the library's on purpose (W129, 18.29.3).
RUNTIME (--exe or C5_TRIGGER_SCENE_EXE): trigger_scene --print-switches with no switch (each = the library default),
with --product (each = the product's), and with --product --no-type2-phase2 in both orders (type2_phase2 = 0: an explicit
switch wins over --product wherever it is written; the rest the product's).
--root reads the sources from another tree (a copy with one link changed, to see the test fail; 5185's evidence).
Exit 0 PASS, 1 FAIL. Python standard library. Own code (GPL-3.0-or-later)."""
import argparse
import os
import re
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
SERVER_CPP = 'server/src/units/srv_units_anim.cpp'
ANIM_H = 'server/src/units/srv_units_anim.h'
SCENE_CPP = 'server/src/units/srv_units_scene.cpp'
SCENE_H = 'server/src/units/srv_units_scene.h'
HOST = 'server/src/render/srv_render_host.cpp'
OPTS = 'options/src/vp64_options.cpp'
LIB = 'render/include/c5r/unitanim/combat.h'
TS = 'server/tests/effects/trigger_scene.cpp'
B = {'true': True, 'false': False}
# Ticket 5655 (2026-12-16): UnitsOptions fields with no host key by design; the product's value is the field's default.
# A field listed here that srv_render_host.cpp sets after all is a FAIL (take it out of the list; the full walk applies).
NO_HOST = {
    'strikerOwnTarget': '5596: no host key, bundle key or env var (srv_units_anim.h setStrikerOwnTarget)',
}


def read(rel):
    return (REPO / rel).read_text(encoding='utf-8')


def one(pattern, text, what, problems, flags=0):
    """The one distinct match of pattern's group 1 in text, or None with a problem named."""
    found = sorted(set(re.findall(pattern, text, flags)))
    if len(found) != 1:
        problems.append('%s: %s' % (what, 'not found' if not found else 'more than one: %s' % ', '.join(map(str, found))))
        return None
    return found[0]


def walk():
    """(rows, problems): a row per server switch {x, member, field, product, library, ts_local, ts_default}."""
    cpp, anim, scc, sch, host, opts, lib, ts = (read(p) for p in (SERVER_CPP, ANIM_H, SCENE_CPP, SCENE_H, HOST, OPTS,
                                                                    LIB, TS))
    problems = []
    sites = []
    for p in sorted((REPO / 'server' / 'src').rglob('*.cpp')) + sorted((REPO / 'server' / 'src').rglob('*.h')):
        for m in re.finditer(r'\bCombatParams\s+\w+\s*;', p.read_text(encoding='utf-8', errors='replace')):
            sites.append('%s: %s' % (p.relative_to(REPO).as_posix(), m.group(0)))
    if len(sites) != 1 or not sites[0].startswith(SERVER_CPP):
        problems.append('server CombatParams sites: expected one in %s, found %d (%s)' % (SERVER_CPP, len(sites),
                                                                                        '; '.join(sites)))
    lib_bools = dict((k, B[v]) for k, v in re.findall(r'\bbool\s+([a-z_0-9]+)\s*=\s*(true|false)\s*;', lib))
    pairs = re.findall(r'\bparams\.([a-z_0-9]+)\s*=\s*r_\.(m_[A-Za-z0-9_]+)\s*;', cpp)
    set_names = set(re.findall(r'\bparams\.([a-z_0-9]+)\s*=[^=]', cpp))
    for x in sorted(set_names - set(p[0] for p in pairs)):
        if x in lib_bools:
            problems.append('%s: the server sets CombatParams::%s not as `params.%s = r_.m_Y;` (the walk cannot follow it)'
                            % (SERVER_CPP, x, x))
    if not pairs:
        problems.append('%s: no `params.X = r_.m_Y;` line found' % SERVER_CPP)
    prod_lines = dict(re.findall(r'^\s*([A-Za-z0-9_]+)\s*=\s*prod\.([A-Za-z0-9_]+)\s*;', ts, re.M))
    rows = []
    for x, member in pairs:
        r = {'x': x, 'member': member, 'field': None, 'product': None, 'library': lib_bools.get(x), 'ts_local': None,
             'ts_default': None}
        rows.append(r)
        if x not in lib_bools:
            problems.append('%s: CombatParams::%s is not a `bool %s = true|false;` there' % (LIB, x, x))
        vals = {}
        d = one(r'\bbool\s+%s\s*=\s*(true|false)\s*;' % re.escape(member), anim, '%s %s default' % (ANIM_H, member),
                problems)
        if d is not None:
            vals['AnimRunner::%s' % member] = B[d]
        setter = one(r'void\s+(set[A-Za-z0-9_]+)\s*\(\s*bool\s+\w+\s*\)\s*\{\s*%s\s*=' % re.escape(member), anim,
                     '%s setter of %s' % (ANIM_H, member), problems)
        field = None
        if setter:
            field = one(r'->\s*%s\s*\(\s*m_opt\.([A-Za-z0-9_]+)\s*\)' % re.escape(setter), scc,
                        '%s ->%s(m_opt.F)' % (SCENE_CPP, setter), problems)
        r['field'] = field
        if field:
            d = one(r'\bbool\s+%s\s*=\s*(true|false)\s*;' % re.escape(field), sch, '%s UnitsOptions::%s default'
                    % (SCENE_H, field), problems)
            if d is not None:
                vals['UnitsOptions::%s' % field] = B[d]
        if field in NO_HOST:
            if re.search(r'\bunitsOpt\.%s\b' % re.escape(field), host):
                problems.append('%s: UnitsOptions::%s is in NO_HOST (%s) but the host sets it: take it out of NO_HOST'
                                % (HOST, field, NO_HOST[field]))
        elif field:
            g = one(r'\bo\.unitsOpt\.%s\s*=\s*(g_[A-Za-z0-9_]+)\s*!=\s*0\s*;' % re.escape(field), host,
                    '%s o.unitsOpt.%s = g_W != 0' % (HOST, field), problems)
            if g:
                init = one(r'^int\s+%s\s*=\s*(\d+)\s*;' % re.escape(g), host, '%s %s initial value' % (HOST, g),
                           problems, re.M)
                if init is not None:
                    vals['%s init' % g] = init != '0'
                for k, v in enumerate(re.findall(r'^\s+%s\s*=\s*(\d+)\s*;' % re.escape(g), host, re.M)):
                    vals['%s reset %d' % (g, k + 1)] = v != '0'
                for name in re.findall(r'\b%s\s*=\s*Vp64Opt::Extra\(\s*SrvOptions\(\)\s*,\s*Vp64Opt::k([A-Za-z0-9_]+)\)'
                                       % re.escape(g), host):
                    od = one(r'\{\s*"Extras"\s*,\s*"%s"\s*,\s*kTypeInt\s*,\s*(-?\d+)\s*,' % re.escape(name), opts,
                             '%s [Extras] %s default' % (OPTS, name), problems)
                    if od is not None:
                        vals['[Extras] %s' % name] = od != '0'
        if vals and len(set(vals.values())) == 1:
            r['product'] = next(iter(vals.values()))
        elif vals:
            problems.append('%s: the server layers disagree: %s' % (x, ', '.join('%s=%d' % (k, v)
                                                                                for k, v in sorted(vals.items()))))
        local = one(r'\b(?:player\.params|sw)\.%s\s*=\s*([A-Za-z0-9_]+)\s*;' % re.escape(x), ts,
                    '%s player.params.%s = L (or sw.%s = L in fillSwitches)' % (TS, x, x), problems)
        r['ts_local'] = local
        if local:
            dm = re.search(r'\bbool\s+%s\s*=\s*([^;]+);' % re.escape(local), ts)
            r['ts_default'] = dm.group(1).strip() if dm else '?'
            if field and prod_lines.get(local) != field:
                problems.append('%s: --product does not set %s from prod.%s (found %s)' % (
                    TS, local, field, 'prod.%s' % prod_lines[local] if local in prod_lines else 'no `%s = prod.F;` line'
                    % local))
    return rows, problems


def static_report(out=print):
    rows, problems = walk()
    out('%-30s %-28s %-7s %-7s %-22s %s' % ('switch', 'UnitsOptions field', 'product', 'library', 'trigger_scene local',
                                           'default arm'))
    for r in rows:
        f = lambda v: '?' if v is None else ('true' if v else 'false')
        mark = '' if r['product'] is None or r['library'] is None or r['product'] == r['library'] else \
            '  <- default arm differs from the product (--product gives it)'
        out('%-30s %-28s %-7s %-7s %-22s %s%s' % (r['x'], r['field'] or '?', f(r['product']), f(r['library']),
                                                 r['ts_local'] or '?', r['ts_default'] or '?', mark))
    diff = [r['x'] for r in rows if r['product'] is not None and r['library'] is not None and r['product'] != r['library']]
    out('server switches %d; default arm differs from the product in %d: %s' % (len(rows), len(diff),
                                                                                ', '.join(diff) or '-'))
    for p in problems:
        out('PROBLEM ' + p)
    out('STATIC %s (%d problems)' % ('PASS' if not problems else 'FAIL', len(problems)))
    return rows, problems


def print_switches(exe, args):
    p = subprocess.run([exe] + args + ['--print-switches'], capture_output=True, text=True, timeout=60)
    got = dict((k, v == '1') for k, v in re.findall(r'^switch ([a-z_0-9]+) ([01])\s*$', p.stdout, re.M))
    return p.returncode, got, p.stdout + p.stderr


def runtime_report(exe, rows, out=print):
    problems = []
    cases = [([], 'library', {}), (['--product'], 'product', {}),
             (['--product', '--no-type2-phase2'], 'product', {'type2_phase2': False}),
             (['--no-type2-phase2', '--product'], 'product', {'type2_phase2': False})]
    for args, base, over in cases:
        rc, got, text = print_switches(exe, args)
        name = ' '.join(args) or '(no switch)'
        bad = []
        if rc != 0:
            bad.append('exit %d: %s' % (rc, text.strip()[-300:]))
        for r in rows:
            want = over.get(r['x'], r[base])
            if r['x'] not in got:
                bad.append('%s not printed' % r['x'])
            elif want is not None and got[r['x']] != want:
                bad.append('%s=%d, want %d' % (r['x'], got[r['x']], want))
        out('runtime %-34s %s' % (name, 'ok (%d switches)' % len(rows) if not bad else 'FAIL: ' + '; '.join(bad)))
        problems += ['%s: %s' % (name, b) for b in bad]
    out('RUNTIME %s' % ('PASS' if not problems else 'FAIL'))
    return problems


def test_static():
    _, problems = static_report()
    assert not problems, problems


def test_runtime():
    exe = os.environ.get('C5_TRIGGER_SCENE_EXE')
    if not exe:
        import pytest
        pytest.skip('C5_TRIGGER_SCENE_EXE not set: the runtime part (trigger_scene --print-switches) did not run')
    rows, _ = walk()
    assert not runtime_report(exe, rows)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--exe', default=os.environ.get('C5_TRIGGER_SCENE_EXE'))
    ap.add_argument('--root', type=Path)
    a = ap.parse_args()
    if a.root:
        global REPO
        REPO = a.root.resolve()
    rows, problems = static_report()
    if a.exe:
        problems = problems + runtime_report(a.exe, rows)
    else:
        print('RUNTIME SKIPPED (no --exe and no C5_TRIGGER_SCENE_EXE)')
    print('RESULT %s' % ('PASS' if not problems else 'FAIL'))
    return 0 if not problems else 1


if __name__ == '__main__':
    sys.exit(main())
