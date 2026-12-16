"""Ticket 4790 stage 2 (epic 0042, route S stage B, E5; research/05-graphics-composition/effects-server.md 5.13.1): the
render_particles key's chain, read from the sources (D255: default 0, and OFF = main's frame and bundle byte for byte).

    python -I server/tests/effects/test_particles_key.py [--root <tree>]

Checks, each named on a FAIL line:
  host     srv_render_host.cpp: `int g_renderParticles = 0;`, read as "0 or 1" only, into a bundle's render_config only
           `if(g_renderParticles)`, and `o.unitsOpt.particles = g_renderParticles != 0;`
  options  srv_units_scene.h: `bool particles = false;` in UnitsOptions; srv_units_scene.cpp: `tc.particles =
           m_opt.particles;`, the tick only under `m_opt.particles`
  stream   srv_trigger_stream.h: `bool particles = false;` in TriggerStreamConfig; srv_trigger_stream.cpp: the divert
           made only when cfg.particles (`if(!particles) return s;` in the chain's front); stage 4 (W284, 2026-12-07):
           particlesFrame's counters line `units particles (4790): diverted ...` (at most every 10 s, only on change),
           said by srv_units_scene.cpp from the tick under `m_opt.particles` only; 5422: SimOptions' curveBeforeStep and
           burstBirthUpdate default false (particles.h) and are set true only where pscene_ is made (setSimOptions once);
           5424: SrvParticleScene's testSwitches defaults false, is true only for pscene_, and gates every environment read
  scene    srv_render_scene.cpp: the one drawParticles call, under `m_units && m_opt.unitsOpt.particles`, after the
           units' drawScene and before the cloud planes' drawEnd
--root reads another tree (main's, to see the checks fail: 4790's failing-first evidence).
Exit 0 PASS, 1 FAIL. Python standard library. Own code (GPL-3.0-or-later)."""
import argparse
import re
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--root', type=Path, default=REPO)
    a = ap.parse_args()
    root = a.root.resolve()

    def src(rel):
        p = root / rel
        return p.read_text(encoding='utf-8', errors='replace') if p.exists() else ''

    fails = []

    def check(name, ok):
        print(f'{"ok  " if ok else "FAIL"} {name}')
        if not ok:
            fails.append(name)

    host = src('server/src/render/srv_render_host.cpp')
    check('host: g_renderParticles defaults to 0', re.search(r'^int g_renderParticles = 0;', host, re.M) is not None)
    check('host: only "0" or "1" is read', re.search(
        r'get\("render_particles"\).*?if\(v != "1" && v != "0"\)\s*return bad\("render_particles"', host, re.S) is not None)
    check('host: into a bundle only when on', re.search(
        r'if\(g_renderParticles\)[^\n]*\n\s*m\["render_particles"\] = "1";', host) is not None and
        len(re.findall(r'm\["render_particles"\]', host)) == 1)
    check('host: unitsOpt.particles from the key', 'o.unitsOpt.particles = g_renderParticles != 0;' in host)

    sh = src('server/src/units/srv_units_scene.h')
    so = sh[sh.find('struct UnitsOptions'):]
    so = so[:so.find('};')]
    check('options: UnitsOptions::particles defaults to false', re.search(r'\bbool particles = false;', so) is not None)
    sc = src('server/src/units/srv_units_scene.cpp')
    check('options: the stream takes the option', 'tc.particles = m_opt.particles;' in sc)
    check('options: the tick only with the option', re.search(
        r'if\(m_trig && m_opt\.particles\)[^\n]*\n\s*m_trig->particlesFrame\(', sc) is not None)

    th = src('server/src/effects/srv_trigger_stream.h')
    tcfg = th[th.find('struct TriggerStreamConfig'):]
    tcfg = tcfg[:tcfg.find('};')]
    check('stream: TriggerStreamConfig::particles defaults to false', re.search(r'\bbool particles = false;', tcfg) is not None)
    tc = src('server/src/effects/srv_trigger_stream.cpp')
    check('stream: the divert only when on', 'const bool particles = cfg.particles && cfg.provider;' in tc and
          re.search(r'if\(!particles\)\s*return s;', tc) is not None and tc.count('new ParticleDivert(') == 1)
    # 5422 (effects-server.md 5.30): the two SimOptions default false and are set true only for pscene_
    sop = src('render/include/c5r/effects/particles.h')
    sop = sop[sop.find('struct SimOptions'):]
    sop = sop[:sop.find('};')]
    check('stream: 5422 options default false, on only in the pscene_ block', all(
        re.search(r'\bbool %s = false;' % n, sop) is not None for n in ('curveBeforeStep', 'burstBirthUpdate')) and
        re.search(r'if\(particles\)\s*\{\s*pscene_\.reset\(new SrvParticleScene\([^\n]*\n(?:\s*//[^\n]*\n)?'
                  r'\s*c5r::effects::SimOptions so;\s*so\.curveBeforeStep = true;\s*so\.burstBirthUpdate = true;'
                  r'\s*pscene_->setSimOptions\(so\);\s*\}', tc) is not None and tc.count('setSimOptions(') == 1)
    # 5424 (effects-server.md 7.3): 4794's TEST ONLY environment switches are read only by a scene made with testSwitches
    # (default false), and only pscene_ is: 4989's xscene_ neither opens the stats file nor takes NODRAW
    ph = src('server/src/effects/srv_particle_scene.h')
    pc = src('server/src/effects/srv_particle_scene.cpp')
    check('stream: 5424 testSwitches defaults to false, true only for pscene_', re.search(
        r'SrvParticleScene\(c5m::FileProvider& files, const c5m::EffectLibrary& lib, bool testSwitches = false\);',
        ph) is not None and
        re.findall(r'(\w+)\.reset\(new SrvParticleScene\(([^;]*)\)\);', tc) == [
            ('pscene_', '*cfg.provider, fxlib_, true'), ('xscene_', '*cfg.provider, fxlib_')])
    gate = pc.find('if (!testSwitches)\n\t\treturn;')
    reads = [m.start() for m in re.finditer(r'GetEnvironmentVariable|getenv', pc)]
    check('stream: 5424 the scene reads the environment only after the testSwitches gate',
          gate >= 0 and len(reads) == 2 and all(r > gate for r in reads))
    pf = tc[tc.find('void TriggerStream::particlesFrame('):]
    pf = pf[:pf.find('\n}\n')]
    check('stream: the counters line (stage 4), every 10 s at most and only on change', all(x in pf for x in (
        'std::vector<std::string>* lines', 'nowMs - particleLineMs_ < 10000.0', 'if(sum == particleLineSum_)',
        '"units particles (4790): diverted %llu', 'aux missing %llu', 'hidden by FOWMask %llu', 'live %zu', 'lines->push_back(b);')))
    check('options: the counters line said, from the tick under the option only', re.search(
        r'if\(m_trig && m_opt\.particles\)[^\n]*\n\s*m_trig->particlesFrame\(t, &particleLines\);\n'
        r'\s*for\(const std::string& l : particleLines\)\n\s*say\(l \+ "; host draw calls "', sc) is not None)

    rs = src('server/src/render/srv_render_scene.cpp')
    calls = [m.start() for m in re.finditer(r'->drawParticles\(', rs)]
    check('scene: one drawParticles call', len(calls) == 1)
    if len(calls) == 1:
        i = calls[0]
        before = rs[:i]
        # ticket 4989: or while an attached unit extra draws its own particles (m_units->extraParticles(), false
        # without such an extra: the call as before)
        check('scene: under m_units && (m_opt.unitsOpt.particles || m_units->extraParticles())',
              re.search(r'if\(m_units && \(m_opt\.unitsOpt\.particles \|\| m_units->extraParticles\(\)\)\)\s*m_units$',
                        before) is not None)
        d = before.rfind('m_units->drawScene(')
        e = rs.find('drawEnd(ctx', i)
        check('scene: after the units, before the cloud planes', d >= 0 and e > i and before.rfind('drawEnd(ctx') < d)
    print(f'test_particles_key: {"PASS" if not fails else "FAIL"} ({len(fails)} failing)')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
