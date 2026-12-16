// particles_tool.cpp - ticket 4789 (E4, epic 0042): one Fork emitter of the install simulated offline at given frame
// times (c5r/effects/particles.h), for the statistical check against 4788's records (particle_check.py, beside this
// file). Reads the .psb and the effect definitions from the install at run time (D83); writes only --out.
//
//   c5r_effects_particles --game INSTALL --psb NAME --emitter I --times FILE --out FILE
//       [--effect VISEFFECT] [--rec-scale S] [--start T] [--stop T] [--seeds N] [--seed0 S] [--preroll SECONDS]
//       [--gravity X,Y,Z] [--burst count|cap (default count)] [--motion-delay N] [--strict]
//       [--curve-lag 0|1] [--burst-update 0|1]
//
// --effect: the VisEffect whose Transform places the emitter (effects-formats.md 14.4, effectLocal of
// projectile_model.h); without it the identity. --rec-scale: the record's scale (5.11.1: lengths only). The placement
// is effectLocal x rec-scale; the system scale is the VisEffect's Scale x rec-scale. --times: one frame time per line
// (seconds from the start's mark). The emitter starts at --start (default 0) and stops at --stop (default never);
// --preroll runs that many seconds at 1/30 s before --start (a prewarm stand-in [I]: Fork's prewarm is not read).
// --gravity: overrides Fork's fixed vector G in the world (default (0, 0, 1), world up: effects-server.md 5.11.8).
// --curve-lag, --burst-update (5422, effects-server.md 5.30; default 0 = SimOptions' defaults): SimOptions::curveBeforeStep
// and SimOptions::burstBirthUpdate.
// Output CSV, one row per seed and frame: seed,t,count,mx,my,mz,spread,size,alpha (positions in world units relative
// to the start point; size = half the draw record's size x, the quad's TANGENT.x; alpha = rgba.a x 255, COLOR0.a).
// Prints `particles Ok ...` with the counters. Exit codes: 0 Ok; 2 usage; 4 inputs (install, .psb, emitter index,
// effect, the block refused); 5 the output could not be written; 6 the emitter refused (init or tick).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "c5models/effect_xml.h"
#include "c5models/psb.h"
#include "c5r/effects/particles.h"
#include "c5r/effects/projectile_model.h"
#include "c5r/gamefs/gamefiles.h"
#include "c5r/units/art.h"

using namespace c5r;
using namespace c5r::effects;

namespace {

int fail(int code, const std::string& why) {
    std::fprintf(stderr, "particles: %s\n", why.c_str());
    return code;
}

bool parseF(const std::string& s, float& v) {
    char* end = nullptr;
    v = std::strtof(s.c_str(), &end);
    return end && *end == 0 && !s.empty() && std::isfinite(v);
}

bool parseV3(const std::string& s, V3& v) {
    std::stringstream ss(s);
    std::string a, b, c;
    if (!std::getline(ss, a, ',') || !std::getline(ss, b, ',') || !std::getline(ss, c)) return false;
    return parseF(a, v.x) && parseF(b, v.y) && parseF(c, v.z);
}

struct Pop {
    size_t n = 0;
    double mx = 0, my = 0, mz = 0, spread = 0, size = 0, alpha = 0;
};

Pop population(const std::vector<ParticleDraw>& d) {
    Pop p;
    p.n = d.size();
    if (!p.n) return p;
    for (const ParticleDraw& q : d) {
        p.mx += q.pos.x;
        p.my += q.pos.y;
        p.mz += q.pos.z;
        p.size += 0.5 * q.size[0];
        p.alpha += q.rgba[3] * 255.0;
    }
    p.mx /= p.n;
    p.my /= p.n;
    p.mz /= p.n;
    p.size /= p.n;
    p.alpha /= p.n;
    double s = 0;
    for (const ParticleDraw& q : d) {
        const double dx = q.pos.x - p.mx, dy = q.pos.y - p.my, dz = q.pos.z - p.mz;
        s += dx * dx + dy * dy + dz * dz;
    }
    p.spread = std::sqrt(s / p.n);
    return p;
}

}  // namespace

int main(int argc, char** argv) {
    std::string game, psb, times, out, effect, burst = "count", curveLag = "0", burstUpdate = "0";
    int emitter = -1, seeds = 4;
    unsigned long long seed0 = 100;
    float recScale = 1, start = 0, stop = INFINITY, preroll = 0;
    uint32_t motionDelay = 0;
    bool strict = false;
    V3 gravity{0, 0, 1};
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto val = [&](std::string& v) {
            if (i + 1 >= argc) return false;
            v = argv[++i];
            return true;
        };
        std::string v;
        if (a == "--strict") { strict = true; continue; }
        if (!val(v)) return fail(2, "usage: " + a + " needs a value (see the header of particles_tool.cpp)");
        if (a == "--game") game = v;
        else if (a == "--psb") psb = v;
        else if (a == "--emitter") emitter = std::atoi(v.c_str());
        else if (a == "--times") times = v;
        else if (a == "--out") out = v;
        else if (a == "--effect") effect = v;
        else if (a == "--rec-scale") { if (!parseF(v, recScale) || !(recScale > 0)) return fail(2, "usage: --rec-scale"); }
        else if (a == "--start") { if (!parseF(v, start)) return fail(2, "usage: --start"); }
        else if (a == "--stop") { if (!parseF(v, stop)) return fail(2, "usage: --stop"); }
        else if (a == "--preroll") { if (!parseF(v, preroll) || preroll < 0) return fail(2, "usage: --preroll"); }
        else if (a == "--seeds") seeds = std::atoi(v.c_str());
        else if (a == "--seed0") seed0 = std::strtoull(v.c_str(), nullptr, 10);
        else if (a == "--gravity") { if (!parseV3(v, gravity)) return fail(2, "usage: --gravity X,Y,Z"); }
        else if (a == "--burst") burst = v;
        else if (a == "--motion-delay") motionDelay = static_cast<uint32_t>(std::atoi(v.c_str()));
        else if (a == "--curve-lag") curveLag = v;
        else if (a == "--burst-update") burstUpdate = v;
        else return fail(2, "usage: unknown option " + a);
    }
    if (game.empty() || psb.empty() || emitter < 0 || times.empty() || out.empty() || seeds < 1 || seeds > 1000 ||
        (burst != "cap" && burst != "count") || (curveLag != "0" && curveLag != "1") ||
        (burstUpdate != "0" && burstUpdate != "1"))
        return fail(2, "usage: c5r_effects_particles --game INSTALL --psb NAME --emitter I --times FILE --out FILE ...");

    std::vector<float> ts;
    {
        std::ifstream f(times);
        if (!f) return fail(4, "times: cannot read " + times);
        std::string line;
        while (std::getline(f, line)) {
            if (line.empty() || line[0] == '#') continue;
            float t;
            if (!parseF(line, t)) return fail(4, "times: bad line '" + line + "'");
            if (!ts.empty() && t < ts.back()) return fail(4, "times: not in order");
            ts.push_back(t);
        }
        if (ts.empty()) return fail(4, "times: empty");
    }
    gamefs::GameFiles gf;
    Status s = gf.open(gamefs::fromUtf8(game));
    if (!s.ok()) return fail(4, "install: " + s.str());
    std::vector<uint8_t> bytes;
    s = gf.read(c5m::basename_lower(psb), bytes);
    if (!s.ok()) return fail(4, "psb: " + s.str());
    c5m::PsbFile pf;
    c5m::Error pe;
    if (!c5m::parse_psb(bytes, pf, &pe)) return fail(4, "psb: " + pe.what);
    if (static_cast<size_t>(emitter) >= pf.emitters.size()) return fail(4, "psb: no emitter " + std::to_string(emitter));
    const c5m::PsbEmitter& em = pf.emitters[static_cast<size_t>(emitter)];
    EmitterParams p;
    s = decodeEmitter(em.raw.data(), em.raw.size(), p);
    if (!s.ok()) return fail(4, "emitter: " + s.str());

    Placement pl;
    float visScale = 1;
    if (!effect.empty()) {
        units::GameFilesProvider files(gf);
        c5m::EffectLibrary lib;
        std::string err;
        if (!loadInstallEffects(gf, files, lib, err)) return fail(4, "effects: " + err);
        const c5m::VisEffectDef* def = lib.vis_effect(effect);
        if (!def) return fail(4, "effects: no VisEffect " + effect);
        pl.world = effectLocal(*def);
        if (def->has_transform) visScale = def->scale;
    }
    for (int k = 0; k < 16; ++k)
        if (k % 4 != 3) pl.world.m[k] *= recScale;   // lengths (and the translation) by the record's scale
    pl.systemScale = visScale * recScale;
    pl.gravity = gravity;
    SimOptions o;
    o.strict = strict;
    o.burst = burst == "cap" ? BurstRule::TopUpToCap : BurstRule::TopUpToCount;
    o.motionDelayTicks = motionDelay;
    o.curveBeforeStep = curveLag == "1";      // 5422 (effects-server.md 5.30)
    o.burstBirthUpdate = burstUpdate == "1";

    std::FILE* f = _wfopen(gamefs::fromUtf8(out).c_str(), L"wb");
    if (!f) return fail(5, "out: cannot write " + out);
    std::fprintf(f, "seed,t,count,mx,my,mz,spread,size,alpha\n");
    SimCounters total;
    std::vector<std::string> log;
    for (int k = 0; k < seeds; ++k) {
        ParticleEmitter e;
        s = e.init(p, pl, o, seed0 + static_cast<unsigned long long>(k));
        if (!s.ok()) {
            std::fclose(f);
            return fail(6, "init: " + s.str());
        }
        e.start();
        const float step = 1.0f / 30.0f;
        for (float pre = preroll; pre > 0; pre -= step) {
            s = e.tick(std::min(step, pre));
            if (!s.ok()) break;
        }
        float tPrev = start;
        bool started = false, stopped = false;
        for (float t : ts) {
            if (s.ok() && t >= start) {
                if (!started) started = true;
                if (!stopped && t > stop) {
                    if (stop > tPrev) s = e.tick(stop - tPrev);
                    e.stop();
                    stopped = true;
                    tPrev = std::max(tPrev, stop);
                }
                if (s.ok()) s = e.tick(t - tPrev);
                tPrev = t;
            }
            if (!s.ok()) break;
            const Pop q = started ? population(e.draws()) : Pop();
            if (q.n)
                std::fprintf(f, "%d,%.6f,%zu,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f\n", k, t, q.n, q.mx, q.my, q.mz, q.spread,
                             q.size, q.alpha);
            else
                std::fprintf(f, "%d,%.6f,0,,,,,,\n", k, t);
        }
        if (!s.ok()) {
            std::fclose(f);
            return fail(6, "tick: " + s.str());
        }
        const SimCounters& c = e.counters();
        total.births += c.births;
        total.deaths += c.deaths;
        total.killedAtStop += c.killedAtStop;
        total.capDropped += c.capDropped;
        total.bursts += c.bursts;
        total.shapeFallback += c.shapeFallback;
        total.pathShapeNotApplied += c.pathShapeNotApplied;
        total.forcesNotApplied += c.forcesNotApplied;
        total.pathNotApplied += c.pathNotApplied;
        if (k == 0) log = e.log();
    }
    if (std::fclose(f) != 0) return fail(5, "out: cannot write " + out);
    std::printf("particles Ok emitter %d shape %s seeds %d frames %zu births %llu deaths %llu killed_at_stop %llu "
                "cap_dropped %llu bursts %llu shape_fallback %llu path_shape_not_applied %llu forces_not_applied %llu "
                "path_not_applied %llu\n",
                emitter, shapeName(p.shape), seeds, ts.size(), static_cast<unsigned long long>(total.births),
                static_cast<unsigned long long>(total.deaths), static_cast<unsigned long long>(total.killedAtStop),
                static_cast<unsigned long long>(total.capDropped), static_cast<unsigned long long>(total.bursts),
                static_cast<unsigned long long>(total.shapeFallback),
                static_cast<unsigned long long>(total.pathShapeNotApplied),
                static_cast<unsigned long long>(total.forcesNotApplied),
                static_cast<unsigned long long>(total.pathNotApplied));
    for (const std::string& l : log) std::printf("  log: %s\n", l.c_str());
    return 0;
}
