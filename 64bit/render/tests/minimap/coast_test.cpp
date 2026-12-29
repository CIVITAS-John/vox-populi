// render/tests/minimap/coast_test.cpp - the minimap's coast from the live terrain's shoreline and the plain fog hexes
// outside the map (ticket 5946; research/05-graphics-composition/minimap-server.md section 8). The cases are recorded:
// server/evidence/5946/cases5946.py made coast_cases.inl. main 0de2b6899 failed all seven of the first test.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include "c5r/liveterrain/coastlines.h"
#include "c5r/minimap/minimap.h"
#include "testkit.h"

using namespace c5r;
using namespace c5r::minimap;

namespace {

struct CoastMap { const char* name; int w, h; bool wrap; uint32_t seed; const char* runs; };
struct CoastCase { const char* name; int map; int box[4]; int first, count, good; bool fog; };
#include "coast_cases.inl"

Textures solid()
{
    static const uint8_t col[kTexCount][4] = {{0, 0, 200, 255}, {0, 0, 255, 255}, {0, 200, 0, 255}, {255, 255, 255, 255},
                                              {240, 240, 250, 255}, {200, 0, 0, 255}, {255, 255, 255, 255}};
    Textures t;
    for (int i = 0; i < kTexCount; ++i) {
        std::vector<uint8_t> px(16 * 16 * 4);
        for (size_t k = 0; k < px.size(); k += 4) std::memcpy(&px[k], col[i], 4);
        t.t[i] = Textures::fromPixels(16, 16, px);
    }
    return t;
}

// The export's edges as the minimap's input (server/src/render/srv_minimap.cpp MinimapShoreline does the same).
Status giveShoreline(Inputs& in, const CoastMap& m, const std::vector<uint32_t>& flags)
{
    liveterrain::MapFrame fr = liveterrain::standardFrame(m.w, m.h, m.wrap);
    if (!m.wrap) {   // the live frame of a map that does not wrap (ticket 5850): two margin columns on each side
        fr.marginLeftCols = 2;
        fr.h2w[12] = 128;
        fr.G[12] = 1; fr.G[13] = 2; fr.G[14] = -3;
        fr.Ginv[12] = -1; fr.Ginv[13] = -2; fr.Ginv[14] = 3;
    }
    std::vector<liveterrain::CoastEdge> edges;
    C5R_TRY(liveterrain::coastEdgePoints(fr, flags, m.seed, edges));
    for (const liveterrain::CoastEdge& e : edges) {
        ShoreEdge s;
        s.plot = e.y * m.w + e.x;
        s.d = e.d;
        for (int k = 0; k < 2; ++k) s.p[k] = Vec2{e.p[k].x, e.p[k].y * 0.8660254f};
        in.shoreline.push_back(s);
    }
    return Status::Ok();
}

std::vector<uint8_t> picture(const Inputs& in, std::string* note = nullptr)
{
    Minimap mm;
    if (!mm.init(solid()).ok() || !mm.update(in).ok()) return {};
    if (note) *note = mm.shoreNote();
    if (mm.shoreNote().empty() != (mm.statsLine().find("shoreline not drawn") == std::string::npos)) return {};
    return mm.rgba();
}


Inputs inputsOf(const CoastMap& m, std::vector<uint32_t>& flags)
{
    Inputs in;
    in.map.width = m.w;
    in.map.height = m.h;
    in.map.wrapX = m.wrap;
    in.map.gridWorldW = 64.0f * (m.wrap ? m.w : m.w + 4);
    in.map.setDefaults();
    for (const char* p = m.runs; *p;) {
        char* e = nullptr;
        const long n = std::strtol(p, &e, 10);
        Plot pl;
        pl.flags = kExplored;
        pl.terrainClass = *e == 'c' ? kCoast : *e == 'o' ? kOcean : kLand;
        in.plots.insert(in.plots.end(), (size_t)n, pl);
        flags.insert(flags.end(), (size_t)n, *e == 'c' ? 0x2000u : *e == 'o' ? 0u : *e == 'm' ? 0x401u : 1u);
        p = e + 1;
    }
    return in;
}

int rightPixels(const Minimap& mm, const CoastCase& c)
{
    int right = 0;
    for (int i = c.first; i < c.first + c.count; ++i) {
        const int v = std::abs(kCoastPixels[i]);
        const uint8_t* t = &mm.rgba()[4 * (size_t)v];
        const bool is = c.fog ? !(t[0] > 100 && t[1] < 50) : (t[1] > 100 && t[2] < 50);
        right += is == (kCoastPixels[i] > 0);
    }
    return right;
}

} // namespace

C5R_TEST(coast_and_outer_fog_as_recorded)
{
    for (const CoastCase& c : kCoastCases) {
        const CoastMap& m = kCoastMaps[c.map];
        std::vector<uint32_t> flags;
        Inputs in = inputsOf(m, flags);
        in.box = Box{c.box[0], c.box[1], c.box[2], c.box[3]};
        CHECK_EQ(flags.size(), (size_t)m.w * m.h);
        CHECK_OK(giveShoreline(in, m, flags));
        Minimap mm;
        CHECK_OK(mm.init(solid()));
        CHECK_OK(mm.update(in));
        const int right = rightPixels(mm, c);
        std::printf("%s: %d of %d pixels right, wanted %d\n", c.name, right, c.count, c.good - c.count / 50);
        CHECK(right >= c.good - c.count / 50);   // 2 %: pixels on an outline, which two rasterisers may give either way
    }
}

namespace {
Inputs caseInputs(int i, bool shore)
{
    const CoastCase& c = kCoastCases[i];
    std::vector<uint32_t> flags;
    Inputs in = inputsOf(kCoastMaps[c.map], flags);
    in.box = Box{c.box[0], c.box[1], c.box[2], c.box[3]};
    if (shore && !giveShoreline(in, kCoastMaps[c.map], flags).ok()) in.shoreline.clear();
    return in;
}
const int kCaseCount = (int)(sizeof kCoastCases / sizeof kCoastCases[0]);
const int kFlatStart = 0;
}

// The rim gives no edge, every edge is kept once per hex pair, and every land / coast pair inside the map has one.
C5R_TEST(every_coast_edge_of_the_map_and_no_other)
{
    static const int kStep[3][2] = {{0, 1}, {-1, 0}, {1, -1}};
    for (const CoastMap& m : kCoastMaps) {
        std::vector<uint32_t> flags;
        Inputs in = inputsOf(m, flags);
        CHECK_OK(giveShoreline(in, m, flags));
        std::vector<int> have(3 * in.plots.size(), 0);
        for (const ShoreEdge& e : in.shoreline) have[3 * (size_t)e.plot + (size_t)e.d] = 1;
        int missing = 0, extra = 0, seam = 0;
        for (int y = 0; y < m.h; ++y)
            for (int x = 0; x < m.w; ++x)
                for (int d = 0; d < 3; ++d) {
                    const int q = x - (y >> 1) + kStep[d][0], r = y + kStep[d][1];
                    int nx = q + (r >> 1);
                    const bool across = nx < 0 || nx >= m.w;
                    if (m.wrap) nx = (nx + m.w) % m.w;
                    const bool in2 = r >= 0 && r < m.h && nx >= 0 && nx < m.w;
                    const int a = in.plots[(size_t)y * m.w + x].terrainClass, b = in2 ? in.plots[(size_t)r * m.w + nx].terrainClass : 9;
                    const bool want = in2 && ((a == kLand && b == kCoast) || (a == kCoast && b == kLand));
                    const bool got = have[3 * ((size_t)y * m.w + x) + d] != 0;
                    missing += want && !got;
                    extra += got && !want;
                    seam += want && got && across;
                }
        std::printf("%s: %zu edges, %d across the seam\n", m.name, in.shoreline.size(), seam);
        CHECK_EQ(missing, 0);
        CHECK_EQ(extra, 0);
        CHECK(in.shoreline.size() > 0);
        if (!std::strcmp(m.name, "ring")) CHECK(seam > 0);
        CHECK_OK(checkShoreline(in));
    }
}

// A shoreline that says the quarter points is the picture without one: the way through the shoreline changes nothing else.
C5R_TEST(quarter_points_as_a_shoreline_change_nothing)
{
    static const Vec2 k[6] = {{32, -18.475209f}, {32, 18.475209f}, {0, 36.950417f}, {-32, 18.475209f}, {-32, -18.475209f}, {0, -36.950417f}};
    static const int F[3] = {2, 4, 0}, S[3] = {1, 3, 5};
    for (int i = 0; i < kCaseCount; ++i) {
        Inputs in = caseInputs(i, true);
        for (ShoreEdge& e : in.shoreline) {
            const Vec2 a = k[F[e.d]], b = k[S[e.d]];
            e.p[0] = Vec2{0.75f * a.x + 0.25f * b.x, 0.75f * a.y + 0.25f * b.y};
            e.p[1] = Vec2{0.25f * a.x + 0.75f * b.x, 0.25f * a.y + 0.75f * b.y};
        }
        const std::vector<uint8_t> with = picture(in), without = picture(caseInputs(i, false));
        size_t n = 0;
        for (size_t t = 0; t < with.size() && t < without.size(); t += 4) n += std::memcmp(&with[t], &without[t], 4) != 0;
        CHECK_EQ(with.size(), without.size());
        CHECK(with.size() > 0);
        CHECK(n <= 2);   // an entry of d 3..5 is placed from the neighbour's centre: a last-digit float may move a pixel on an outline
        if (n) std::printf("%s: %zu pixels on an outline differ\n", kCoastCases[i].name, n);
    }
}

// A list that does not hold together: the quarter points' picture, one reason, no refusal.
C5R_TEST(a_bad_shoreline_costs_the_shoreline_only)
{
    const Inputs good = caseInputs(kFlatStart, true);
    const std::vector<uint8_t> none = picture(caseInputs(kFlatStart, false));
    std::string note = "x";
    CHECK(picture(good, &note) != none);
    CHECK(note.empty());
    picture(caseInputs(kFlatStart, false), &note);
    CHECK(note.empty());   // no shoreline given is no fault
    const float inf = std::numeric_limits<float>::infinity(), nan = std::numeric_limits<float>::quiet_NaN();
    for (int k = 0; k < 9; ++k) {
        Inputs b = good;
        ShoreEdge& e = b.shoreline[b.shoreline.size() / 2];
        if (k == 0) e.plot = -1;
        if (k == 1) e.plot = (int)b.plots.size();
        if (k == 2) e.d = 3;
        if (k == 3) e.d = -1;
        if (k == 4) e.p[1].x = nan;
        if (k == 5) e.p[0].y = inf;
        if (k == 6) e.p[0].x = 300.0f;
        if (k == 7) b.shoreline.resize(3 * b.plots.size() + 1, e);
        if (k == 8) b.shoreError = "a reason";
        CHECK_ERR(checkShoreline(b), Err::BadLayout);
        note.clear();
        CHECK(picture(b, &note) == none);
        CHECK(!note.empty());
    }
}

C5R_TEST(file_form_with_a_shoreline)
{
    const Inputs in = caseInputs(kFlatStart, true), bare = caseInputs(kFlatStart, false);
    const std::vector<uint8_t> v2 = encodeInputs(bare), v3 = encodeInputs(in);
    CHECK_EQ((int)v2[4], 2);   // without a shoreline the file is version 2's, byte for byte (minimap_test.cpp has its sizes)
    CHECK_EQ((int)v3[4], 3);
    CHECK_EQ(v3.size(), v2.size() + 4 + 24 * in.shoreline.size());
    CHECK(std::memcmp(&v3[5], &v2[5], v2.size() - 5) == 0);
    Inputs out;
    CHECK_OK(decodeInputs(v3.data(), v3.size(), out));
    CHECK(out.shoreError.empty());
    CHECK(encodeInputs(out) == v3);
    CHECK(picture(out) == picture(in));
    CHECK_OK(decodeInputs(v2.data(), v2.size(), out));
    CHECK(out.shoreline.empty() && out.shoreError.empty());
    const std::vector<uint8_t> none = picture(bare);
    for (int k = 0; k < 7; ++k) {
        std::vector<uint8_t> x = v3;
        const size_t at = v2.size();
        if (k == 0) x.resize(at);           // cut before the count
        if (k == 1) x.resize(at + 2);       // in the count
        if (k == 2) x.resize(x.size() - 1); // in the last edge
        if (k == 3) x[at] ^= 1;             // a count the bytes do not hold
        if (k == 4) x[at + 3] = 0xFF;       // a count of billions
        if (k == 5) x[at + 7] = 0x7F;       // an edge's plot out of range
        if (k == 6) x.push_back(0);         // bytes after the last edge
        CHECK_OK(decodeInputs(x.data(), x.size(), out));
        CHECK(out.shoreline.empty() && !out.shoreError.empty());
        std::string note;
        CHECK(picture(out, &note) == none);
        CHECK(!note.empty());
    }
    std::vector<uint8_t> x = v3;            // cut in the part every version has: refused as before
    x.resize(v2.size() - 1);
    CHECK_ERR(decodeInputs(x.data(), x.size(), out), Err::Truncated);
}

// A shoreline that comes or changes redraws, by the caller's key and by content; the same one does not.
C5R_TEST(a_new_shoreline_redraws)
{
    for (int keyed = 0; keyed < 2; ++keyed) {
        const Inputs in = caseInputs(kFlatStart, true);
        Inputs cur = caseInputs(kFlatStart, false);
        cur.meshKey = keyed ? 1 : 0;
        Minimap mm;
        CHECK_OK(mm.init(solid()));
        bool ch = false;
        CHECK_OK(mm.update(cur, &ch));
        CHECK(ch);
        CHECK_OK(mm.update(cur, &ch));
        CHECK(!ch);
        cur.shoreline = in.shoreline;
        if (keyed) cur.meshKey = 2;
        CHECK_OK(mm.update(cur, &ch));
        CHECK(ch && mm.rgba() == picture(in));
        CHECK_OK(mm.update(cur, &ch));
        CHECK(!ch);
        cur.shoreline.clear();
        if (keyed) cur.meshKey = 3;
        CHECK_OK(mm.update(cur, &ch));
        CHECK(ch);
    }
}

C5R_TEST_MAIN
