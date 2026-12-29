// render/tests/extras/roads_test.cpp - FixRoadLayout's generator (epic 0454 X3, ticket 4933; docs/extras/roads.md):
// the band rule, the ring rule on hand-made and random networks (positive and negative), every route plot drawn, dead
// ends ending at their centre, no crossings, determinism, the local re-lay of a one-plot change, the empty and invalid
// inputs (E6: the caller keeps the tap's set), composing with a tap set (route curves out, ours in, walk and area kept)
// and every error path. Inputs are made by the tests (no game files).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <set>
#include <string>
#include <vector>

#include "c5r/bake/grid.h"
#include "c5r/decal/decal.h"
#include "c5r/extras/roads.h"
#include "testkit.h"

using namespace c5r;
using namespace c5r::extras::roads;

namespace {

const Style kStyles[4] = {Style::Straight, Style::Spline, Style::SplineJitter, Style::Line};

MapIn blank(uint32_t w, uint32_t h, bool wrap = false)
{
    MapIn m;
    m.width = w;
    m.height = h;
    m.wrapX = wrap;
    m.plots.assign(static_cast<size_t>(w) * h, PlotIn());
    return m;
}

void setBand(MapIn& m, int x, int y, Band b) { m.plots[static_cast<size_t>(y) * m.width + x].band = b; }

int edgeCount(const Network& n)
{
    int c = 0;
    for (uint8_t e : n.edges)
        for (int d = 0; d < 6; ++d) c += (e >> d) & 1;
    return c / 2;
}

// hex distance between two plots (offset rows, odd rows shifted right), no wrap
int hexDist(int x0, int y0, int x1, int y1)
{
    auto cube = [](int x, int y, int& q, int& r) {
        q = x - (y - (y & 1)) / 2;
        r = y;
    };
    int q0, r0, q1, r1;
    cube(x0, y0, q0, r0);
    cube(x1, y1, q1, r1);
    const int dq = q1 - q0, dr = r1 - r0;
    return (std::abs(dq) + std::abs(dr) + std::abs(dq + dr)) / 2;
}

// every plot within `r` of (cx, cy) set to the band
void disc(MapIn& m, int cx, int cy, int r, Band b)
{
    for (int y = 0; y < static_cast<int>(m.height); ++y)
        for (int x = 0; x < static_cast<int>(m.width); ++x)
            if (hexDist(cx, cy, x, y) <= r) setBand(m, x, y, b);
}

// random walks of routes (a fixed LCG): chains, junctions, corners and some thick clusters
MapIn randomMap(uint32_t w, uint32_t h, uint32_t seed, int walks, int steps)
{
    MapIn m = blank(w, h);
    uint32_t s = seed;
    auto rnd = [&]() {
        s = s * 1664525u + 1013904223u;
        return s >> 8;
    };
    for (int k = 0; k < walks; ++k) {
        int x = static_cast<int>(rnd() % w), y = static_cast<int>(rnd() % h);
        const Band b = (rnd() % 3 == 0) ? kBandRail : kBandRoad;
        int d = static_cast<int>(rnd() % 6);
        for (int i = 0; i < steps; ++i) {
            setBand(m, x, y, b);
            if (rnd() % 4 == 0) d = (d + (rnd() % 2 ? 1 : 5)) % 6;
            int nx, ny;
            if (!neighbour(m, x, y, d, nx, ny)) {
                d = (d + 3) % 6;
                continue;
            }
            x = nx;
            y = ny;
        }
    }
    // a few thick blobs (dense railroad yards)
    for (int k = 0; k < 4; ++k) disc(m, static_cast<int>(rnd() % w), static_cast<int>(rnd() % h), 1 + static_cast<int>(rnd() % 2), kBandRail);
    for (int k = 0; k < 6; ++k) m.plots[(rnd() % (w * h))].city = 1;
    for (size_t i = 0; i < m.plots.size(); ++i)
        if (m.plots[i].city && m.plots[i].band == kBandNone) m.plots[i].city = 0;
    return m;
}

bool sameDecals(const RoadDecals& a, const RoadDecals& b)
{
    if (a.decals.size() != b.decals.size() || a.vertices.size() != b.vertices.size() || a.owner != b.owner) return false;
    if (std::memcmp(a.vertices.data(), b.vertices.data(), a.vertices.size() * sizeof(decal::DecalVertex))) return false;
    for (size_t i = 0; i < a.decals.size(); ++i)
        if (a.decals[i].hash != b.decals[i].hash || std::memcmp(a.decals[i].rect, b.decals[i].rect, 16)) return false;
    return true;
}

}  // namespace

C5R_TEST(band_from_feed)
{
    CHECK_EQ(bandFromFeed(-1, 0, 0), kBandNone);
    CHECK_EQ(bandFromFeed(0, 0, 0), kBandRoad);
    CHECK_EQ(bandFromFeed(1, 1, 0), kBandRail);
    CHECK_EQ(bandFromFeed(0, 2, 0), kBandRoadPillaged);
    CHECK_EQ(bandFromFeed(1, 3, 0), kBandRailPillaged);
    CHECK_EQ(bandFromFeed(0, 4, 0), kBandNone);
    CHECK_EQ(bandFromFeed(1, 5, 0), kBandNone);
    CHECK_EQ(bandFromFeed(0, 6, 0), kBandRoadTrade);
    CHECK_EQ(bandFromFeed(1, 7, 0), kBandRailTrade);
    CHECK_EQ(bandFromFeed(0, 8, 0), kBandNone);
    CHECK_EQ(bandFromFeed(0, -1, 0), kBandRoad);
    CHECK_EQ(bandFromFeed(1, -1, 4), kBandRailPillaged);
    CHECK_EQ(bandFromFeed(0, 0, 4), kBandRoadPillaged);
}

C5R_TEST(grid_neighbours)
{
    // odd rows shifted right: (2,1)'s NE is (3,2), (2,2)'s NE is (2,3); every direction and its opposite agree
    MapIn m = blank(8, 6);
    int nx, ny;
    CHECK(neighbour(m, 2, 1, 1, nx, ny) && nx == 3 && ny == 2);
    CHECK(neighbour(m, 2, 2, 1, nx, ny) && nx == 2 && ny == 3);
    for (int y = 0; y < 6; ++y)
        for (int x = 0; x < 8; ++x)
            for (int d = 0; d < 6; ++d) {
                int bx, by;
                if (!neighbour(m, x, y, d, nx, ny)) continue;
                CHECK(neighbour(m, nx, ny, (d + 3) % 6, bx, by) && bx == x && by == y);
                float ax, ay, cx, cy;
                plotCentre(x, y, ax, ay);
                plotCentre(nx, ny, cx, cy);
                const float dist = std::sqrt((cx - ax) * (cx - ax) + (cy - ay) * (cy - ay) * kIsoY * kIsoY);
                CHECK(std::fabs(dist - 64.0f) < 0.05f);
            }
    CHECK(!neighbour(m, 7, 3, 0, nx, ny));   // no wrap
    MapIn w = blank(8, 6, true);
    CHECK(neighbour(w, 7, 3, 0, nx, ny) && nx == 0 && ny == 3);
    CHECK(!neighbour(w, 3, 0, 4, nx, ny));   // off the bottom row
}

C5R_TEST(triangle_is_not_a_ring)
{
    MapIn m = blank(10, 10);
    setBand(m, 4, 4, kBandRoad);
    setBand(m, 5, 4, kBandRoad);
    setBand(m, 4, 5, kBandRoad);   // (4,4)'s NE is (4,5): a triangle of three route plots
    Network n;
    CHECK_OK(buildNetwork(m, n));
    CHECK_EQ(n.candidateEdges, 3u);
    CHECK_EQ(edgeCount(n), 2);
    CHECK_EQ(n.rejected, 1u);
    CHECK_EQ(countEmptyFaces(m, n), 0u);
}

C5R_TEST(ring_around_a_plot_without_route_is_kept)
{
    MapIn m = blank(12, 12);
    for (int d = 0; d < 6; ++d) {
        int nx, ny;
        CHECK(neighbour(m, 6, 6, d, nx, ny));
        setBand(m, nx, ny, kBandRoad);
    }
    Network n;
    CHECK_OK(buildNetwork(m, n));
    CHECK_EQ(edgeCount(n), 6);   // the honest ring around (6,6), which has no route
    CHECK_EQ(n.rejected, 0u);
    CHECK_EQ(countEmptyFaces(m, n), 0u);
    // with the centre a route plot too, the flower becomes a tree (no ring around a route plot)
    setBand(m, 6, 6, kBandRoad);
    CHECK_OK(buildNetwork(m, n));
    CHECK_EQ(edgeCount(n), 6);
    CHECK_EQ(countEmptyFaces(m, n), 0u);
    // a city in the middle: the six spokes (a star) win
    m.plots[6 * 12 + 6].city = 1;
    CHECK_OK(buildNetwork(m, n));
    CHECK_EQ(n.edges[6 * 12 + 6], 0x3F);
}

C5R_TEST(filled_disc_is_a_tree)
{
    for (int r = 1; r <= 5; ++r) {
        MapIn m = blank(24, 24);
        disc(m, 11, 11, r, kBandRail);
        int routes = 0;
        for (const PlotIn& p : m.plots) routes += p.band != kBandNone;
        Network n;
        CHECK_OK(buildNetwork(m, n));
        CHECK_EQ(edgeCount(n), routes - 1);   // connected and ring free: a spanning tree
        CHECK_EQ(countEmptyFaces(m, n), 0u);
        for (size_t i = 0; i < m.plots.size(); ++i) CHECK((m.plots[i].band != kBandNone) == (n.edges[i] != 0));
    }
}

C5R_TEST(ring_check_negative)
{
    // the checker must see a ring that the rule forbids: a hand-made network with the triangle closed
    MapIn m = blank(10, 10);
    setBand(m, 4, 4, kBandRoad);
    setBand(m, 5, 4, kBandRoad);
    setBand(m, 4, 5, kBandRoad);
    Network n;
    CHECK_OK(buildNetwork(m, n));
    n.edges[4 * 10 + 4] = static_cast<uint8_t>((1 << 0) | (1 << 1));
    n.edges[4 * 10 + 5] = static_cast<uint8_t>((1 << 3) | (1 << 2));
    n.edges[5 * 10 + 4] = static_cast<uint8_t>((1 << 4) | (1 << 5));
    std::vector<uint32_t> where;
    CHECK_EQ(countEmptyFaces(m, n, &where), 1u);
    CHECK_EQ(where.size(), 3u);
    // and a rhombus of two triangles with only its rim drawn (four plots, a ring around nothing)
    MapIn r = blank(10, 10);
    setBand(r, 4, 4, kBandRoad);
    setBand(r, 5, 4, kBandRoad);
    setBand(r, 4, 5, kBandRoad);
    setBand(r, 5, 5, kBandRoad);   // (4,4) E (5,4), NE (4,5); (5,4) NE (5,5); (4,5) E (5,5): (4,5)-(5,4) is the diagonal
    Network nr;
    CHECK_OK(buildNetwork(r, nr));
    CHECK_EQ(countEmptyFaces(r, nr), 0u);
    CHECK_EQ(edgeCount(nr), 3);
    Network rim = nr;
    std::fill(rim.edges.begin(), rim.edges.end(), static_cast<uint8_t>(0));
    auto join = [&](int x, int y, int d) {
        int nx, ny;
        neighbour(r, x, y, d, nx, ny);
        rim.edges[static_cast<size_t>(y) * 10 + x] |= static_cast<uint8_t>(1 << d);
        rim.edges[static_cast<size_t>(ny) * 10 + nx] |= static_cast<uint8_t>(1 << ((d + 3) % 6));
    };
    join(4, 4, 0);
    join(4, 4, 1);
    join(5, 4, 1);
    join(4, 5, 0);
    CHECK_EQ(countEmptyFaces(r, rim), 1u);
}

C5R_TEST(random_maps_ring_free_and_complete)
{
    for (uint32_t seed = 1; seed <= 12; ++seed) {
        MapIn m = randomMap(60, 40, seed, 30, 40);
        m.wrapX = (seed % 2) == 0;
        Network n;
        CHECK_OK(buildNetwork(m, n));
        CHECK_EQ(countEmptyFaces(m, n), 0u);
        // every route plot with a route neighbour is joined to one
        for (int y = 0; y < 40; ++y)
            for (int x = 0; x < 60; ++x) {
                if (m.plots[static_cast<size_t>(y) * 60 + x].band == kBandNone) continue;
                bool hasNb = false;
                for (int d = 0; d < 6; ++d) {
                    int nx, ny;
                    if (neighbour(m, x, y, d, nx, ny) && m.plots[static_cast<size_t>(ny) * 60 + nx].band != kBandNone) hasNb = true;
                }
                CHECK(hasNb == (n.edges[static_cast<size_t>(y) * 60 + x] != 0));
            }
        for (Style s : kStyles) {
            LayoutOptions o;
            o.style = s;
            RoadDecals r;
            CHECK_OK(layOut(m, n, o, r));
            const LineCheck lc = checkLines(m, r);
            if (lc.crossings || lc.overshoots)
            {
                const uint32_t i = lc.firstOvershootPlot;
                float cx, cy;
                plotCentre(static_cast<int>(i % 60), static_cast<int>(i / 60), cx, cy);
                std::printf("  seed %u style %s: %u crossings, %u overshoots; first at %.2f,%.2f, plot %u,%u (centre %.2f,%.2f, "
                            "edges 0x%02x)\n", seed, styleName(s), lc.crossings, lc.overshoots, lc.firstOvershoot[0],
                            lc.firstOvershoot[1], i % 60, i / 60, cx, cy * kIsoY, n.edges[i]);
                for (size_t k = 0; k < r.decals.size(); ++k) {
                    const uint32_t ow = r.owner[k];
                    if (ow / 60 != i / 60 || (ow % 60 + 1 < i % 60) || ow % 60 > i % 60 + 1) continue;
                    const uint32_t s0 = r.lineStart[k], s1 = r.lineStart[k + 1];
                    std::printf("    decal %zu plot %u,%u: %u points, first %.3f,%.3f last %.3f,%.3f\n", k, ow % 60, ow / 60,
                                s1 - s0, r.lines[2 * s0], r.lines[2 * s0 + 1], r.lines[2 * (s1 - 2)], r.lines[2 * (s1 - 2) + 1]);
                }
            }
            CHECK_EQ(lc.crossings, 0u);
            CHECK_EQ(lc.overshoots, 0u);
            if (s == Style::Line) {
                // the straight-first rule: no run stops straight inside a cluster, no long curve
                const LineCheck lr = checkLines(m, r, 1.0f, &n, 40.0f);
                if (lr.abruptEnds || lr.longCurves)
                    std::printf("  seed %u line: %u abrupt ends, %u long curves (longest %.1f)\n", seed, lr.abruptEnds,
                                lr.longCurves, lr.maxCurve);
                CHECK_EQ(lr.abruptEnds, 0u);
                CHECK_EQ(lr.longCurves, 0u);
                CHECK_EQ(lr.crossings, 0u);
                CHECK_EQ(lr.overshoots, 0u);
            }
            // every route plot owns at least one decal (one per piece), and no other plot does
            std::set<uint32_t> owners(r.owner.begin(), r.owner.end());
            for (uint32_t i = 0; i < m.plots.size(); ++i) CHECK((m.plots[i].band != kBandNone) == (owners.count(i) == 1));
            for (const decal::Decal& d : r.decals) {
                CHECK(d.vertexCount > 0 && d.vertexCount % 3 == 0);
                CHECK(d.rect[0] < d.rect[2] && d.rect[1] < d.rect[3]);
                CHECK(std::fabs(d.priority - 0.7f) < 1e-6f);
            }
        }
    }
}

C5R_TEST(line_check_negative)
{
    // the checker must see a crossing and loose ends: two pieces of two plots crossing in an X far from any centre
    MapIn m = blank(4, 4);
    RoadDecals r;
    r.decals.resize(2);
    r.owner = {0, 1};
    const float nan = std::nanf("");
    r.lines = {300, 300, 340, 340, nan, nan, 300, 340, 340, 300, nan, nan};
    r.lineStart = {0, 3, 6};
    const LineCheck lc = checkLines(m, r);
    CHECK(lc.crossings >= 1);
    CHECK_EQ(lc.overshoots, 4u);
    CHECK_EQ(lc.pieces, 2u);
    // the same two pieces meeting end to end, away from the centres: no crossing, and the shared ends are not loose
    RoadDecals s = r;
    s.lines = {300, 300, 340, 340, nan, nan, 340, 340, 380, 300, nan, nan};
    const LineCheck ls = checkLines(m, s);
    CHECK_EQ(ls.crossings, 0u);
    CHECK_EQ(ls.overshoots, 2u);
    CHECK(ls.maxTurnDeg < 1.0f);   // each piece is straight; turns are measured within a piece
}

C5R_TEST(straight_first_rule)
{
    // a corner of three route plots: the ring rule keeps two edges, so two plots end with a route neighbour left out.
    // Style (a) stops both runs straight (the checker must count them: the negative); style Line ends them in curves.
    MapIn m = blank(10, 10);
    setBand(m, 4, 4, kBandRail);
    setBand(m, 5, 4, kBandRail);
    setBand(m, 4, 5, kBandRail);
    Network n;
    CHECK_OK(buildNetwork(m, n));
    LayoutOptions o;
    o.style = Style::Straight;
    RoadDecals r;
    CHECK_OK(layOut(m, n, o, r));
    CHECK_EQ(checkLines(m, r, 1.0f, &n).abruptEnds, 2u);
    o.style = Style::Line;
    CHECK_OK(layOut(m, n, o, r));
    LineCheck lc = checkLines(m, r, 1.0f, &n);
    CHECK_EQ(lc.abruptEnds, 0u);
    CHECK_EQ(lc.overshoots, 0u);
    CHECK_EQ(lc.crossings, 0u);
    // a long sweeping spline is a long curve for the checker (negative), the Line style's fillets are short
    MapIn s = blank(30, 20);
    int x = 3, y = 3;
    for (int k = 0; k < 24; ++k) {   // a zig-zag of 60-degree turns at every plot
        setBand(s, x, y, kBandRoad);
        int nx, ny;
        neighbour(s, x, y, k % 2 == 0 ? 0 : 1, nx, ny);
        x = nx;
        y = ny;
    }
    Network ns;
    CHECK_OK(buildNetwork(s, ns));
    o.style = Style::Spline;
    o.tension = 1.6f;
    CHECK_OK(layOut(s, ns, o, r));
    lc = checkLines(s, r, 1.0f, &ns, 40.0f);
    std::printf("  straight_first_rule: spline tension 1.6: %u long curves (longest %.1f), straight share %.2f\n", lc.longCurves,
                lc.maxCurve, lc.straightShare);
    CHECK(lc.longCurves > 0);
    o = LayoutOptions();
    o.style = Style::Line;
    CHECK_OK(layOut(s, ns, o, r));
    lc = checkLines(s, r, 1.0f, &ns, 40.0f);
    CHECK_EQ(lc.longCurves, 0u);
    CHECK(lc.straightShare > 0.6f);
    // a straight run through a cluster continues (the straight-first rank): a row of 7 with a parallel row of 7 above
    MapIn rows = blank(20, 10);
    for (int i = 0; i < 7; ++i) {
        setBand(rows, 5 + i, 4, kBandRail);
        setBand(rows, 5 + i, 5, kBandRoad);
    }
    Network nr;
    CHECK_OK(buildNetwork(rows, nr));
    for (int i = 0; i < 6; ++i) CHECK((nr.edges[4 * 20 + 5 + i] & 1u) != 0);   // the whole lower row joined east to west
    CHECK_EQ(countEmptyFaces(rows, nr), 0u);
}

C5R_TEST(footprint_of_the_roads)
{
    // a west-east road of six plots on row 3: the cells along its centre line are set, cells 12 samples off are not;
    // every style gives a footprint; empty input gives none; bad inputs are refused with the mask empty
    MapIn m = blank(12, 8);
    for (int x = 2; x <= 7; ++x) setBand(m, x, 3, kBandRoad);
    const float world[4] = {0, 0, 64.0f * 12 - 1, 64.0f * 12 - 1};
    for (Style s : kStyles) {
        LayoutOptions o;
        o.style = s;
        Network n;
        RoadDecals r;
        CHECK_OK(produce(m, o, n, r));
        RoadFootprint fp;
        CHECK_OK(fp.build(m, r, world, 3.0f));
        float cx, cy;
        plotCentre(4, 3, cx, cy);   // 64 * 4 + 32 + 32, 64 * 3 + 128 (row 3 is odd)
        const int32_t row = static_cast<int32_t>(cy) / 2;
        for (int32_t col = static_cast<int32_t>(cx - 40) / 2; col <= static_cast<int32_t>(cx + 40) / 2; ++col) {
            CHECK(fp.cell(col, row));
            CHECK(!fp.cell(col, row + 7));   // 14 samples (12.1 iso) off the line
        }
        CHECK(fp.cellsSet() > 0);
        // bitsAt through the cut rule (ox, oy as the field's): the centre's world point is cut
        fp.setFrame(400.0f, 300.0f);
        CHECK_EQ(fp.bitsAt(cx - 400.0f, cy * kIsoY - 300.0f), kRoadFootprintBit);
        CHECK_EQ(fp.bitsAt(cx - 400.0f, (cy + 30) * kIsoY - 300.0f), static_cast<uint8_t>(0));
    }
    Network n;
    RoadDecals empty;
    RoadFootprint fp;
    CHECK_OK(fp.build(blank(12, 8), empty, world, 3.0f));
    CHECK_EQ(fp.cellsSet(), 0u);
    const float bad[4] = {0, 0, std::nanf(""), 10};
    CHECK_ERR(fp.build(m, empty, bad, 3.0f), Err::BadLayout);
    CHECK_EQ(fp.width(), 0u);
    RoadDecals r;
    CHECK_OK(produce(m, LayoutOptions(), n, r));
    RoadDecals broken = r;
    broken.owner.pop_back();
    CHECK_ERR(fp.build(m, broken, world, 3.0f), Err::BadLayout);
    CHECK_ERR(fp.build(m, r, world, 20.0f), Err::BadLayout);
    // the mask moves with the layout only: the same input gives the same hash
    RoadFootprint a, b;
    CHECK_OK(a.build(m, r, world, 3.0f));
    CHECK_OK(b.build(m, r, world, 3.0f));
    CHECK_EQ(a.hash(), b.hash());
}

C5R_TEST(dead_end_stops_at_its_centre)
{
    MapIn m = blank(12, 8);
    for (int x = 2; x <= 7; ++x) setBand(m, x, 3, kBandRoad);
    for (Style s : kStyles) {
        LayoutOptions o;
        o.style = s;
        Network n;
        RoadDecals r;
        CHECK_OK(produce(m, o, n, r));
        // the last plot's piece ends at its pass point: its line's last point within the jitter of the centre
        for (size_t k = 0; k < r.decals.size(); ++k) {
            const uint32_t i = r.owner[k];
            if (i != 3 * 12 + 7 && i != 3 * 12 + 2) continue;
            float cx, cy;
            plotCentre(static_cast<int>(i % 12), 3, cx, cy);
            const uint32_t last = r.lineStart[k + 1] - 2;   // the point before the closing NaN pair
            const float dx = r.lines[2 * last] - cx, dy = r.lines[2 * last + 1] - cy * kIsoY;
            CHECK(std::sqrt(dx * dx + dy * dy) <= o.jitter + 0.01f);
            // and nothing of the strip lies beyond the centre by more than the half width (no overshoot to the far edge)
            const decal::Decal& d = r.decals[k];
            if (i == 3 * 12 + 7) CHECK(d.rect[2] <= cx + bandLook(kBandRoad).halfWidth + o.jitter + 0.5f);
            else CHECK(d.rect[0] >= cx - bandLook(kBandRoad).halfWidth - o.jitter - 0.5f);
        }
        CHECK_EQ(checkLines(m, r).overshoots, 0u);
    }
}

C5R_TEST(deterministic)
{
    MapIn m = randomMap(80, 52, 99, 40, 50);
    for (Style s : kStyles) {
        LayoutOptions o;
        o.style = s;
        Network n1, n2;
        RoadDecals a, b;
        CHECK_OK(produce(m, o, n1, a));
        CHECK_OK(produce(m, o, n2, b));
        CHECK(n1.edges == n2.edges);
        CHECK(sameDecals(a, b));
        // the same map handed over in another order of construction (a copy) gives the same bytes
        MapIn c = m;
        RoadDecals cc;
        Network nc;
        CHECK_OK(produce(c, o, nc, cc));
        CHECK(sameDecals(a, cc));
    }
}

C5R_TEST(local_relay)
{
    // a one-plot change re-lays only plots near it: within two plots when no route triangle is near (chains), within
    // the triangle cluster's reach otherwise; the largest reach is printed (the hand-back's figure)
    MapIn m = randomMap(70, 46, 7, 36, 45);
    LayoutOptions o;
    o.style = Style::SplineJitter;
    Network n;
    RoadDecals base;
    CHECK_OK(produce(m, o, n, base));
    int worst = 0, worstChain = 0, changes = 0;
    for (uint32_t k = 0; k < 400; ++k) {
        const uint32_t i = (k * 2654435761u) % static_cast<uint32_t>(m.plots.size());
        const int x = static_cast<int>(i % m.width), y = static_cast<int>(i / m.width);
        // near a route? only changes where something is drawn nearby are interesting
        bool near2 = false, tri = false;
        for (int yy = y - 3; yy <= y + 3; ++yy)
            for (int xx = x - 3; xx <= x + 3; ++xx) {
                if (yy < 0 || xx < 0 || yy >= static_cast<int>(m.height) || xx >= static_cast<int>(m.width)) continue;
                if (hexDist(x, y, xx, yy) > 3 || m.plots[static_cast<size_t>(yy) * m.width + xx].band == kBandNone) continue;
                near2 = true;
                for (int d = 0; d < 2; ++d) {
                    int ax, ay, bx, by;
                    if (neighbour(m, xx, yy, d, ax, ay) && neighbour(m, xx, yy, d + 1, bx, by) &&
                        m.plots[static_cast<size_t>(ay) * m.width + ax].band != kBandNone &&
                        m.plots[static_cast<size_t>(by) * m.width + bx].band != kBandNone)
                        tri = true;
                }
            }
        if (!near2) continue;
        MapIn m2 = m;
        PlotIn& p = m2.plots[i];
        p.band = p.band == kBandNone ? kBandRoad : kBandNone;
        p.city = 0;
        // the changed plot's own triangles count too
        Network n2;
        RoadDecals r2;
        CHECK_OK(produce(m2, o, n2, r2));
        CHECK_EQ(countEmptyFaces(m2, n2), 0u);
        RoadChange ch;
        CHECK_OK(roadChange(base, r2, ch));
        int reach = 0;
        for (uint32_t q : ch.plots) reach = (std::max)(reach, hexDist(x, y, static_cast<int>(q % m.width), static_cast<int>(q / m.width)));
        ++changes;
        worst = (std::max)(worst, reach);
        if (!tri) {
            worstChain = (std::max)(worstChain, reach);
            CHECK(reach <= 2);
        }
        CHECK(!ch.plots.empty() || p.band == kBandNone);
    }
    std::printf("  local_relay: %d changes, reach at most %d plots (%d where no route triangle is within 3)\n", changes, worst, worstChain);
    CHECK(changes > 50);
}

C5R_TEST(empty_and_invalid_input)
{
    // no route: nothing drawn, and composing nothing with the tap's routes kept leaves the tap's set as it was (E6)
    MapIn m = blank(16, 10);
    Network n;
    RoadDecals r;
    CHECK_OK(produce(m, LayoutOptions(), n, r));
    CHECK(r.empty());
    decal::DecalSet tap;
    tap.worldRect[2] = 64 * 16 - 1;
    tap.worldRect[3] = 64 * 14 - 1;
    tap.textures = {"RoadsandRails_new_D.dds", "other_d.dds"};
    tap.vertices.resize(6);
    decal::Decal d;
    d.rect[0] = 10;
    d.rect[1] = 10;
    d.rect[2] = 50;
    d.rect[3] = 50;
    d.priority = 0.7f;
    d.texture[0] = 0;
    d.vertexCount = 3;
    tap.decals.push_back(d);
    d.priority = 0.5f;
    d.texture[0] = 1;
    d.firstVertex = 3;
    d.listOrder = 1;
    tap.decals.push_back(d);
    decal::buildIndex(tap);
    decal::DecalSet out;
    CHECK_OK(composeRoadSet(tap, false, r, out));
    CHECK_EQ(out.decals.size(), 2u);
    // invalid inputs: refused, output empty (the caller then keeps the tap's set: E6)
    MapIn bad = blank(16, 10);
    bad.plots.pop_back();
    CHECK_ERR(produce(bad, LayoutOptions(), n, r), Err::BadLayout);
    CHECK(r.empty());
    MapIn bad2 = blank(16, 10);
    bad2.plots[3].band = 9;
    CHECK_ERR(produce(bad2, LayoutOptions(), n, r), Err::BadLayout);
    MapIn bad3 = blank(0, 10);
    CHECK_ERR(produce(bad3, LayoutOptions(), n, r), Err::BadLayout);
    MapIn bad4 = blank(2000, 2);
    CHECK_ERR(buildNetwork(bad4, n), Err::BadLayout);
    // a network of another map, or with one half of an edge, is refused by layOut
    MapIn ok = blank(16, 10);
    setBand(ok, 3, 3, kBandRoad);
    setBand(ok, 4, 3, kBandRoad);
    CHECK_OK(buildNetwork(ok, n));
    Network half = n;
    half.edges[3 * 16 + 4] = 0;
    CHECK_ERR(layOut(ok, half, LayoutOptions(), r), Err::BadLayout);
    Network other = n;
    other.width = 17;
    CHECK_ERR(layOut(ok, other, LayoutOptions(), r), Err::BadLayout);
    LayoutOptions badOpt;
    badOpt.subStep = 0;
    CHECK_ERR(layOut(ok, n, badOpt, r), Err::BadLayout);
    badOpt = LayoutOptions();
    badOpt.jitter = std::nanf("");
    CHECK_ERR(layOut(ok, n, badOpt, r), Err::BadLayout);
    // an isolated route plot gets a stub
    MapIn one = blank(8, 8);
    setBand(one, 3, 3, kBandRail);
    CHECK_OK(produce(one, LayoutOptions(), n, r));
    CHECK_EQ(r.decals.size(), 1u);
}

C5R_TEST(compose_with_tap)
{
    MapIn m = randomMap(40, 30, 5, 14, 30);
    Network n;
    RoadDecals r;
    CHECK_OK(produce(m, LayoutOptions(), n, r));
    CHECK(!r.empty());
    // a tap set: two route curves, a field, with a walk (one cell per 256 samples) and an area block
    decal::DecalSet tap;
    tap.worldRect[2] = 64.0f * 40 - 1;
    tap.worldRect[3] = 64.0f * 34 - 1;
    tap.textures = {"other_d.dds", "roadsandrails_new_d.dds"};
    tap.vertices.resize(9);
    for (int k = 0; k < 3; ++k) {
        decal::Decal d;
        d.rect[0] = 100.0f + 300 * k;
        d.rect[1] = 200;
        d.rect[2] = d.rect[0] + 50;
        d.rect[3] = 260;
        d.priority = k == 1 ? 0.5f : 0.7f;
        d.texture[0] = k == 1 ? 0 : 1;
        d.firstVertex = 3 * k;
        d.vertexCount = 3;
        d.listOrder = static_cast<uint32_t>(k);
        tap.decals.push_back(d);
    }
    tap.walk.origin[0] = 0;
    tap.walk.origin[1] = 0;
    tap.walk.cols = 10;
    tap.walk.rows = 9;
    tap.walk.inverse[0] = 10.0f / tap.worldRect[2];
    tap.walk.inverse[1] = 9.0f / tap.worldRect[3];
    for (int k = 0; k < 3; ++k) {
        const float px = (tap.decals[k].rect[0] + tap.decals[k].rect[2]) / 2, py = 230;
        tap.walk.cell.push_back(static_cast<uint32_t>(py * tap.walk.inverse[1]) * 10 + static_cast<uint32_t>(px * tap.walk.inverse[0]));
        tap.walk.rank.push_back(0);
        tap.walk.point.push_back(px);
        tap.walk.point.push_back(py);
    }
    tap.areaTilesX = 40;
    tap.areaTilesY = 34;
    tap.areaChanged.assign(40 * 34, 0);
    decal::buildIndex(tap);
    CHECK(decal::hasWalk(tap));
    decal::DecalSet out;
    ComposeStats st;
    CHECK_OK(composeRoadSet(tap, true, r, out, &st));
    CHECK_EQ(st.tapRemoved, 2u);
    CHECK_EQ(st.roadDecals, static_cast<uint32_t>(r.decals.size()));
    CHECK_EQ(out.decals.size(), 1 + r.decals.size());
    CHECK(st.walk && decal::hasWalk(out));
    CHECK(st.area && st.areaBitsSet > 0);
    CHECK_EQ(out.textures.size(), 5u);   // the tap's two names plus our three (the D name differs in case)
    for (size_t i = 1; i < out.decals.size(); ++i) CHECK(isTapRouteCurve(out, out.decals[i]));
    CHECK(!isTapRouteCurve(out, out.decals[0]));
    // every tile query works and lists our decals in the tiles they cover
    size_t listed = 0;
    for (int ty = 0; ty < 34; ++ty)
        for (int tx = 0; tx < 40; ++tx) listed += decal::decalsForTile(out, tx * 64, ty * 64).indices.size();
    CHECK(listed >= r.decals.size());
    // without removing, the tap's route curves stay
    CHECK_OK(composeRoadSet(tap, false, r, out, &st));
    CHECK_EQ(st.tapRemoved, 0u);
    CHECK_EQ(out.decals.size(), 3 + r.decals.size());
    // negatives: a road decal outside the world, a bad vertex run, a bad texture index
    RoadDecals b = r;
    b.decals[0].rect[2] = 1e7f;
    CHECK_ERR(composeRoadSet(tap, true, b, out), Err::BadLayout);
    CHECK(out.decals.empty());
    b = r;
    b.decals[0].vertexCount = 4;
    CHECK_ERR(composeRoadSet(tap, true, b, out), Err::BadLayout);
    b = r;
    b.decals[0].texture[1] = 7;
    CHECK_ERR(composeRoadSet(tap, true, b, out), Err::BadLayout);
    b = r;
    b.owner.pop_back();
    CHECK_ERR(composeRoadSet(tap, true, b, out), Err::BadLayout);
    decal::DecalSet badTap = tap;
    badTap.worldRect[2] = std::nanf("");
    CHECK_ERR(composeRoadSet(badTap, true, r, out), Err::BadLayout);
}

C5R_TEST(styles_differ_and_strip_look)
{
    MapIn m = randomMap(30, 20, 3, 8, 20);
    Network n;
    CHECK_OK(buildNetwork(m, n));
    RoadDecals a, b, c;
    LayoutOptions o;
    o.style = Style::Straight;
    CHECK_OK(layOut(m, n, o, a));
    o.style = Style::Spline;
    CHECK_OK(layOut(m, n, o, b));
    o.style = Style::SplineJitter;
    CHECK_OK(layOut(m, n, o, c));
    CHECK(!sameDecals(a, b) && !sameDecals(b, c));
    // the strip's v values are the band's three rows only; u inside the band's span
    for (const RoadDecals* r : {&a, &b, &c})
        for (size_t k = 0; k < r->decals.size(); ++k) {
            const Band band = static_cast<Band>(m.plots[r->owner[k]].band);
            const BandLook& lk = bandLook(band);
            const decal::Decal& d = r->decals[k];
            for (uint32_t v = d.firstVertex; v < d.firstVertex + d.vertexCount; v += 7) {
                const decal::DecalVertex& dv = r->vertices[v];
                bool hit = false;
                // decode the half v
                const uint16_t h = dv.v;
                const int e = (h >> 10) & 31, man = h & 1023;
                const float vv = e ? std::ldexp(1.0f + man / 1024.0f, e - 15) : std::ldexp(man / 1024.0f, -14);
                for (int q = 0; q < 3; ++q)
                    if (std::fabs(vv - lk.v[q]) < 2e-3f) hit = true;
                CHECK(hit);
                const uint16_t hu = dv.u;
                const int eu = (hu >> 10) & 31, mu = hu & 1023;
                const float uu = eu ? std::ldexp(1.0f + mu / 1024.0f, eu - 15) : std::ldexp(mu / 1024.0f, -14);
                CHECK(uu >= lk.u0 - 1e-3f && uu <= lk.u1 + 1e-3f);
            }
        }
}

// ---- all connections and the junction treatments (ticket 4940) ----

namespace {

const Junction kJunctions[4] = {Junction::Through, Junction::Cross, Junction::Ring, Junction::Rosette};

LayoutOptions variantE()
{
    LayoutOptions o;   // variant (e): FixRoadLayout 1's style (docs/extras/roads.md 4c)
    o.style = Style::Line;
    o.filletRadius = 22;
    o.mergeLength = 22;
    return o;
}

uint32_t decalsOf(const RoadDecals& r, uint32_t plot)
{
    uint32_t c = 0;
    for (uint32_t o : r.owner) c += o == plot;
    return c;
}

}  // namespace

C5R_TEST(names_of_connect_and_junction)
{
    for (Junction j : kJunctions) {
        Junction back = Junction::Through;
        CHECK(junctionFromName(junctionName(j), back) && back == j);
    }
    Connect c = Connect::Tidy;
    CHECK(connectFromName("all", c) && c == Connect::All && std::string(connectName(c)) == "all");
    CHECK(connectFromName("tidy", c) && c == Connect::Tidy && std::string(connectName(c)) == "tidy");
    Junction j;
    CHECK(!junctionFromName("star", j));
    CHECK(!connectFromName("some", c));
}

C5R_TEST(all_connections_keep_every_candidate)
{
    // the triangle the ring rule cuts: all three edges
    MapIn t = blank(10, 10);
    setBand(t, 4, 4, kBandRoad);
    setBand(t, 5, 4, kBandRoad);
    setBand(t, 4, 5, kBandRoad);
    Network n;
    CHECK_OK(buildNetwork(t, n, Connect::All));
    CHECK_EQ(n.candidateEdges, 3u);
    CHECK_EQ(edgeCount(n), 3);
    CHECK_EQ(n.rejected, 0u);
    CHECK_EQ(countEmptyFaces(t, n), 1u);   // the triangle is an empty face: expected under all connections
    // a filled disc: every interior plot joined to all six neighbours
    MapIn d = blank(20, 20);
    disc(d, 10, 10, 3, kBandRoad);
    CHECK_OK(buildNetwork(d, n, Connect::All));
    CHECK_EQ(n.edges[10 * 20 + 10], 0x3F);
    CHECK_EQ(static_cast<uint32_t>(edgeCount(n)), n.candidateEdges);
    // random maps, plain and wrapped: every pair of neighbouring route plots joined, both halves, nothing else
    for (uint32_t seed = 1; seed <= 6; ++seed) {
        MapIn m = randomMap(30, 22, seed, 10, 25);
        if (seed % 2 == 0) m.wrapX = true;
        CHECK_OK(buildNetwork(m, n, Connect::All));
        CHECK_EQ(n.rejected, 0u);
        CHECK_EQ(static_cast<uint32_t>(edgeCount(n)), n.candidateEdges);
        for (int y = 0; y < static_cast<int>(m.height); ++y)
            for (int x = 0; x < static_cast<int>(m.width); ++x) {
                const size_t i = static_cast<size_t>(y) * m.width + x;
                for (int dd = 0; dd < 6; ++dd) {
                    int nx, ny;
                    const bool both = m.plots[i].band != kBandNone && neighbour(m, x, y, dd, nx, ny) &&
                                      m.plots[static_cast<size_t>(ny) * m.width + nx].band != kBandNone && !(nx == x && ny == y);
                    CHECK_EQ(((n.edges[i] >> dd) & 1) != 0, both);
                }
            }
        // the tidy network is a subset
        Network tidy;
        CHECK_OK(buildNetwork(m, tidy));
        for (size_t i = 0; i < m.plots.size(); ++i) CHECK_EQ(tidy.edges[i] & ~n.edges[i], 0);
    }
    CHECK_ERR(buildNetwork(d, n, static_cast<Connect>(7)), Err::BadLayout);
    CHECK(n.edges.empty());
}

C5R_TEST(junction_treatments_at_a_six_link_plot)
{
    MapIn m = blank(20, 20);
    disc(m, 10, 10, 3, kBandRoad);
    const uint32_t centre = 10 * 20 + 10;
    // decals of the centre plot per treatment: through 1 (two edges) + 4 spurs; cross 3 lines; ring 6 spokes + the ring;
    // rosette 6 curves
    const uint32_t want[4] = {5, 3, 7, 6};
    for (int k = 0; k < 4; ++k) {
        LayoutOptions o = variantE();
        o.connect = Connect::All;
        o.junction = kJunctions[k];
        Network n;
        RoadDecals r;
        CHECK_OK(produce(m, o, n, r));
        CHECK_EQ(decalsOf(r, centre), want[k]);
        // every route plot drawn; no crossing between plots, no loose end (a ring's spokes end on the ring)
        for (uint32_t i = 0; i < m.plots.size(); ++i)
            if (m.plots[i].band != kBandNone) CHECK(decalsOf(r, i) > 0);
        const LineCheck lc = checkLines(m, r, 1.0f, &n);
        CHECK_EQ(lc.crossings, 0u);
        CHECK_EQ(lc.overshoots, 0u);
        CHECK_EQ(lc.abruptEnds, 0u);
        // a city stays a hub: six spokes whatever the treatment
        MapIn mc = m;
        mc.plots[centre].city = 1;
        CHECK_OK(produce(mc, o, n, r));
        CHECK_EQ(decalsOf(r, centre), 6u);
    }
    // the cross's lines pass through the centre; the rosette's curves stay off it
    {
        LayoutOptions o = variantE();
        o.connect = Connect::All;
        float cx, cy;
        plotCentre(10, 10, cx, cy);
        const float px = cx, py = cy * kIsoY;
        for (Junction j : {Junction::Cross, Junction::Rosette, Junction::Ring}) {
            o.junction = j;
            Network n;
            RoadDecals r;
            CHECK_OK(produce(m, o, n, r));
            float nearest = 1e9f;
            for (size_t k = 0; k < r.decals.size(); ++k) {
                if (r.owner[k] != centre) continue;
                for (uint32_t q = r.lineStart[k]; q < r.lineStart[k + 1]; ++q) {
                    const float x = r.lines[2 * q], y = r.lines[2 * q + 1];
                    if (std::isnan(x)) continue;
                    nearest = (std::min)(nearest, std::sqrt((x - px) * (x - px) + (y - py) * (y - py)));
                }
            }
            if (j == Junction::Cross) CHECK(nearest < 0.01f);
            if (j == Junction::Rosette) CHECK(nearest > 4.0f);
            if (j == Junction::Ring) CHECK(std::fabs(nearest - o.ringRadius) < 0.01f);
        }
    }
}

C5R_TEST(junction_only_where_enough_links)
{
    // a straight line and a T: no plot has four links, so every treatment draws what Through draws
    MapIn m = blank(20, 12);
    for (int x = 2; x < 18; ++x) setBand(m, x, 5, kBandRoad);
    int px = 9, py = 5;
    for (int k = 0; k < 4; ++k) {
        int nx, ny;
        CHECK(neighbour(m, px, py, 1, nx, ny));
        setBand(m, nx, ny, kBandRail);
        px = nx;
        py = ny;
    }
    LayoutOptions o = variantE();
    o.connect = Connect::All;
    Network n;
    RoadDecals base, other;
    CHECK_OK(produce(m, o, n, base));
    for (Junction j : kJunctions) {
        o.junction = j;
        CHECK_OK(produce(m, o, n, other));
        CHECK(sameDecals(base, other));
    }
    // junctionMin 3 makes the T's plot a junction under cross: its three edges as one line and a spoke
    o.junction = Junction::Cross;
    o.junctionMin = 3;
    CHECK_OK(produce(m, o, n, other));
    CHECK(!sameDecals(base, other));
    CHECK_EQ(decalsOf(other, 5 * 20 + 9), 2u);
}

C5R_TEST(all_connections_random_maps_clean_and_deterministic)
{
    for (uint32_t seed = 11; seed <= 16; ++seed) {
        MapIn m = randomMap(32, 24, seed, 12, 30);
        if (seed % 2) m.wrapX = true;
        for (Junction j : kJunctions) {
            LayoutOptions o = variantE();
            o.connect = Connect::All;
            o.junction = j;
            Network n1, n2;
            RoadDecals a, b;
            CHECK_OK(produce(m, o, n1, a));
            CHECK_OK(produce(m, o, n2, b));
            CHECK(sameDecals(a, b));
            CHECK(n1.edges == n2.edges);
            const LineCheck lc = checkLines(m, a, 1.0f, &n1);
            CHECK_EQ(lc.crossings, 0u);
            CHECK_EQ(lc.overshoots, 0u);
            CHECK_EQ(lc.abruptEnds, 0u);
            for (uint32_t i = 0; i < m.plots.size(); ++i)
                if (m.plots[i].band != kBandNone) CHECK(decalsOf(a, i) > 0);
        }
    }
}

// ---- the line jitter (ticket 4940 part 1b) ----

C5R_TEST(line_jitter_zero_is_unchanged_and_style_c_ignores_it)
{
    MapIn m = randomMap(30, 22, 21, 10, 25);
    for (Connect cn : {Connect::Tidy, Connect::All})
        for (Junction j : kJunctions) {
            LayoutOptions o = variantE();
            o.connect = cn;
            o.junction = j;
            Network n;
            RoadDecals a, b;
            CHECK_OK(produce(m, o, n, a));
            o.lineJitter = 0.0f;   // explicit 0: the same bytes
            CHECK_OK(produce(m, o, n, b));
            CHECK(sameDecals(a, b));
            o.lineJitter = 4.0f;   // and a jitter moves them
            CHECK_OK(produce(m, o, n, b));
            CHECK(!sameDecals(a, b));
        }
    // style (c) reads its own jitter only
    LayoutOptions c;
    c.style = Style::SplineJitter;
    Network n;
    RoadDecals a, b;
    CHECK_OK(produce(m, c, n, a));
    c.lineJitter = 6.0f;
    CHECK_OK(produce(m, c, n, b));
    CHECK(sameDecals(a, b));
}

C5R_TEST(line_jitter_clean_and_deterministic)
{
    // every amount the previews use and the range's top, on plain and wrapped random maps and a filled disc: no crossing
    // between pieces, no loose or abrupt end, every route plot drawn, the turn per centre-line step no larger than
    // without the jitter on the same map, the same bytes twice
    const float amounts[5] = {2.0f, 3.0f, 5.0f, 6.0f, 7.0f};
    for (uint32_t seed = 31; seed <= 34; ++seed) {
        MapIn m = randomMap(32, 24, seed, 12, 30);
        if (seed % 2) m.wrapX = true;
        if (seed == 34) disc(m, 16, 12, 4, kBandRoad);
        for (Junction j : kJunctions) {
            LayoutOptions o = variantE();
            o.connect = Connect::All;
            o.junction = j;
            Network n0;
            RoadDecals r0;
            CHECK_OK(produce(m, o, n0, r0));
            const float turn0 = checkLines(m, r0, 1.0f, &n0).maxTurnDeg;
            for (float amt : amounts) {
                o.lineJitter = amt;
                Network n1, n2;
                RoadDecals a, b;
                CHECK_OK(produce(m, o, n1, a));
                CHECK_OK(produce(m, o, n2, b));
                CHECK(sameDecals(a, b));
                const LineCheck lc = checkLines(m, a, 1.0f, &n1);
                if (lc.crossings || lc.overshoots || lc.maxTurnDeg > turn0 + 0.05f)
                    std::printf("  line_jitter: seed %u, %s, jitter %.0f: %u crossings, %u overshoots, turn %.1f (%.1f at 0)\n",
                                seed, junctionName(j), amt, lc.crossings, lc.overshoots, lc.maxTurnDeg, turn0);
                CHECK_EQ(lc.crossings, 0u);
                CHECK_EQ(lc.overshoots, 0u);
                CHECK_EQ(lc.abruptEnds, 0u);
                CHECK(lc.maxTurnDeg <= turn0 + 0.05f);
                for (uint32_t i = 0; i < m.plots.size(); ++i)
                    if (m.plots[i].band != kBandNone) CHECK(decalsOf(a, i) > 0);
            }
        }
    }
}

C5R_TEST(line_jitter_cross_still_meets_in_one_point)
{
    // the jittered centre plot of a disc under cross: its three lines share one point (the moved pass point), off the
    // plot centre, and the lines bend there smoothly (no step turning more than 12.4 degrees)
    MapIn m = blank(20, 20);
    disc(m, 10, 10, 3, kBandRoad);
    LayoutOptions o = variantE();
    o.connect = Connect::All;
    o.junction = Junction::Cross;
    o.lineJitter = 7.0f;
    Network n;
    RoadDecals r;
    CHECK_OK(produce(m, o, n, r));
    const uint32_t centre = 10 * 20 + 10;
    std::vector<std::vector<std::pair<float, float>>> lines;
    for (size_t k = 0; k < r.decals.size(); ++k) {
        if (r.owner[k] != centre) continue;
        lines.push_back({});
        for (uint32_t q = r.lineStart[k]; q < r.lineStart[k + 1]; ++q)
            if (!std::isnan(r.lines[2 * q])) lines.back().push_back({r.lines[2 * q], r.lines[2 * q + 1]});
    }
    CHECK_EQ(lines.size(), 3u);
    bool shared = false;
    float sx = 0, sy = 0;
    for (const auto& p : lines[0]) {
        bool inAll = true;
        for (size_t l = 1; l < lines.size() && inAll; ++l)
            inAll = std::find(lines[l].begin(), lines[l].end(), p) != lines[l].end();
        if (inAll) {
            shared = true;
            sx = p.first;
            sy = p.second;
        }
    }
    CHECK(shared);
    float cx, cy;
    plotCentre(10, 10, cx, cy);
    const float off = std::sqrt((sx - cx) * (sx - cx) + (sy - cy * kIsoY) * (sy - cy * kIsoY));
    CHECK(off > 0.01f && off <= 7.0f + 1e-3f);
    CHECK(checkLines(m, r, 1.0f, &n).maxTurnDeg <= 12.4f);
}

C5R_TEST(junction_options_checked)
{
    MapIn m = blank(12, 12);
    disc(m, 6, 6, 2, kBandRoad);
    Network n;
    CHECK_OK(buildNetwork(m, n, Connect::All));
    RoadDecals r;
    LayoutOptions o = variantE();
    o.junction = Junction::Ring;
    o.ringRadius = 2.0f;
    CHECK_ERR(layOut(m, n, o, r), Err::BadLayout);
    CHECK(r.empty());
    o.ringRadius = 30.0f;
    CHECK_ERR(layOut(m, n, o, r), Err::BadLayout);
    o.ringRadius = 9.0f;
    o.lineJitter = -1.0f;
    CHECK_ERR(layOut(m, n, o, r), Err::BadLayout);
    o.lineJitter = 8.0f;   // above the range (7): a merge can cross its bent line there
    CHECK_ERR(layOut(m, n, o, r), Err::BadLayout);
    o.lineJitter = 0.0f;
    o.junctionMin = 2;
    CHECK_ERR(layOut(m, n, o, r), Err::BadLayout);
    o.junctionMin = 7;
    CHECK_ERR(layOut(m, n, o, r), Err::BadLayout);
    o.junctionMin = 4;
    o.junction = static_cast<Junction>(9);
    CHECK_ERR(layOut(m, n, o, r), Err::BadLayout);
    o.junction = Junction::Ring;
    o.connect = static_cast<Connect>(5);
    CHECK_ERR(produce(m, o, n, r), Err::BadLayout);
    o.connect = Connect::All;
    CHECK_OK(produce(m, o, n, r));
    CHECK(!r.empty());
}

// ---- bridges (ticket 0808) ----

// A bridge-like mesh: a box of 11.6 x 3.7 (deck z 9.5 .. 13.4) turned by `deg` about z and centred on (cx, cy), as the
// EXE's CPU-built bridge holds it (stride 20: half POSITION, NORMAL, TEXCOORD; stride 32: float POSITION, NORMAL, UV).
std::vector<uint8_t> bridgeMesh(float deg, float cx, float cy, uint32_t stride)
{
    const float a = deg * 3.14159265f / 180.0f, c = std::cos(a), s = std::sin(a);
    std::vector<uint8_t> b;
    for (int i = 0; i <= 10; ++i)
        for (int j = 0; j <= 2; ++j)
            for (int k = 0; k <= 1; ++k) {
                const float x = -5.8f + 1.16f * i, y = -1.85f + 1.85f * j, z = k ? 13.4f : 9.5f;
                const float p[3] = {cx + x * c - y * s, cy + x * s + y * c, z};
                std::vector<uint8_t> v(stride, 0);
                if (stride == 20) {
                    for (int q = 0; q < 3; ++q) {
                        const uint16_t h = bake::floatToHalf(p[q]);
                        std::memcpy(v.data() + 2 * q, &h, 2);
                    }
                } else {
                    std::memcpy(v.data(), p, 12);
                }
                b.insert(b.end(), v.begin(), v.end());
            }
    return b;
}

void applyRows(const float* r, float x, float y, float z, float& wx, float& wy, float& wz)
{
    wx = x * r[0] + y * r[4] + z * r[8] + r[12];
    wy = x * r[1] + y * r[5] + z * r[9] + r[13];
    wz = x * r[2] + y * r[6] + z * r[10] + r[14];
}

void identityAt(float* r, float tx, float ty)
{
    for (int k = 0; k < 16; ++k) r[k] = (k % 5 == 0) ? 1.0f : 0.0f;
    r[12] = tx;
    r[13] = ty;
}

C5R_TEST(bridge_mesh_fit)
{
    for (uint32_t stride : {20u, 32u}) {
        for (float deg : {0.0f, 30.0f, 90.0f, 145.0f}) {
            const std::vector<uint8_t> vb = bridgeMesh(deg, 1.0f, -2.0f, stride);
            BridgeFit f;
            CHECK_OK(fitBridgeMesh(vb.data(), vb.size(), stride, f));
            CHECK(f.vertices == 66);
            CHECK(std::fabs(f.cx - 1.0f) < 0.02f && std::fabs(f.cy + 2.0f) < 0.02f);
            CHECK(std::fabs(f.cz - 11.45f) < 0.02f);
            CHECK(std::fabs(f.length - 11.6f) < 0.05f && std::fabs(f.width - 3.7f) < 0.05f);
            const float a = deg * 3.14159265f / 180.0f;
            CHECK(std::fabs(std::fabs(f.ax * std::cos(a) + f.ay * std::sin(a)) - 1.0f) < 1e-3f);   // parallel, either sign
            CHECK(f.ax >= 0.0f);
        }
    }
    BridgeFit f;
    const std::vector<uint8_t> vb = bridgeMesh(0, 0, 0, 20);
    CHECK_ERR(fitBridgeMesh(nullptr, 100, 20, f), Err::BadLayout);
    CHECK_ERR(fitBridgeMesh(vb.data(), vb.size(), 24, f), Err::BadLayout);
    CHECK_ERR(fitBridgeMesh(vb.data(), vb.size() - 1, 20, f), Err::BadLayout);
    std::vector<uint8_t> sq(20 * 4, 0);   // a square: no long axis
    const float pts[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
    for (int i = 0; i < 4; ++i)
        for (int q = 0; q < 2; ++q) {
            const uint16_t h = bake::floatToHalf(pts[i][q]);
            std::memcpy(sq.data() + 20 * i + 2 * q, &h, 2);
        }
    CHECK_ERR(fitBridgeMesh(sq.data(), sq.size(), 20, f), Err::BadLayout);
    std::vector<uint8_t> nan = vb;
    const uint16_t inf = 0x7C00;
    std::memcpy(nan.data(), &inf, 2);
    CHECK_ERR(fitBridgeMesh(nan.data(), nan.size(), 20, f), Err::BadLayout);
}

C5R_TEST(bridge_moves_onto_our_crossing)
{
    // a road along row 4 from (2,4) to (7,4); the EXE's bridge over the edge (4,4)-(5,4) turned 35 degrees and 3 off the
    // edge's middle, in a frame with an offset (iso = world + (ox, oy))
    MapIn m = blank(12, 10);
    for (int x = 2; x <= 7; ++x) setBand(m, x, 4, kBandRail);
    Network n;
    CHECK_OK(buildNetwork(m, n));
    const LayoutOptions o = variantE();
    const float ox = 100.0f, oy = 250.0f;
    float sx, sy;
    plotCentre(4, 4, sx, sy);
    const float midX = sx + 32.0f, midY = sy * kIsoY;   // the edge's middle (iso)
    const std::vector<uint8_t> vb = bridgeMesh(35.0f, 0.0f, 0.0f, 20);
    BridgeFit f;
    CHECK_OK(fitBridgeMesh(vb.data(), vb.size(), 20, f));
    float rows[16];
    identityAt(rows, midX - ox + 2.0f, midY - oy - 2.2f);
    rows[14] = 0.0f;
    const BridgePlacement p = placeBridge(m, n, o, rows, f, ox, oy);
    CHECK(p.action == BridgeAction::Move);
    CHECK(std::fabs(p.turnDeg + 35.0f) < 0.5f);
    CHECK(p.edgeDist > 2.9f && p.edgeDist < 3.1f && std::fabs(p.shift - p.edgeDist) < 1e-3f);
    CHECK(p.plot == 4 * 12 + 4 && p.dir == 0 && p.edgeKey == (4u * 12 + 4) * 6 + 1);
    // the mesh's centre lands on our crossing, its long axis along our heading (east), the deck height kept
    float wx, wy, wz;
    applyRows(p.rows, f.cx, f.cy, f.cz, wx, wy, wz);
    CHECK(std::fabs(wx + ox - midX) < 1e-3f && std::fabs(wy + oy - midY) < 1e-3f);
    CHECK(std::fabs(wz - f.cz) < 1e-4f);
    float ex, ey, ez;
    applyRows(p.rows, f.cx + f.ax, f.cy + f.ay, f.cz, ex, ey, ez);
    CHECK(std::fabs(std::fabs(ex - wx) - 1.0f) < 1e-3f && std::fabs(ey - wy) < 1e-3f);
    CHECK(p.rows[3] == 0 && p.rows[7] == 0 && p.rows[11] == 0 && p.rows[15] == 1);
    // the same bridge seen from the other plot of the edge (its centre just across the edge): the same edge, the same place
    identityAt(rows, midX - ox + 4.0f, midY - oy + 1.0f);
    const BridgePlacement q = placeBridge(m, n, o, rows, f, ox, oy);
    CHECK(q.action == BridgeAction::Move && q.edgeKey == p.edgeKey);
    applyRows(q.rows, f.cx, f.cy, f.cz, wx, wy, wz);
    CHECK(std::fabs(wx + ox - midX) < 1e-3f && std::fabs(wy + oy - midY) < 1e-3f);
    // a mesh already along the road: no turn, only the shift
    const std::vector<uint8_t> vb0 = bridgeMesh(180.0f, 0.0f, 0.0f, 32);
    BridgeFit f0;
    CHECK_OK(fitBridgeMesh(vb0.data(), vb0.size(), 32, f0));
    identityAt(rows, midX - ox, midY - oy + 1.5f);
    const BridgePlacement z = placeBridge(m, n, o, rows, f0, ox, oy);
    CHECK(z.action == BridgeAction::Move && std::fabs(z.turnDeg) < 0.05f && std::fabs(z.shift - 1.5f) < 1e-3f);
}

C5R_TEST(bridge_dropped_or_kept)
{
    MapIn m = blank(12, 10);
    for (int x = 2; x <= 7; ++x) setBand(m, x, 4, kBandRoad);
    Network n;
    CHECK_OK(buildNetwork(m, n));
    const LayoutOptions o = variantE();
    const std::vector<uint8_t> vb = bridgeMesh(80.0f, 0.0f, 0.0f, 20);
    BridgeFit f;
    CHECK_OK(fitBridgeMesh(vb.data(), vb.size(), 20, f));
    float sx, sy, rows[16];
    // the edge (4,4)-(4,5): (4,5) has no route, so our layout draws no road there: no bridge
    plotCentre(4, 4, sx, sy);
    identityAt(rows, sx + 16.0f, sy * kIsoY + 27.7f);
    BridgePlacement p = placeBridge(m, n, o, rows, f, 0, 0);
    CHECK(p.action == BridgeAction::Drop && p.edgeKey != 0);
    for (int k = 0; k < 16; ++k) CHECK(p.rows[k] == rows[k]);
    CHECK(!p.byEnds);
    // at a plot's centre (no edge within reach) with both deck ends on that plot: dropped (ticket 0913; was kept as it is)
    identityAt(rows, sx, sy * kIsoY);
    p = placeBridge(m, n, o, rows, f, 0, 0);
    CHECK(p.action == BridgeAction::Drop && p.byEnds && p.edgeKey == 0 && p.edgeDist > kBridgeEdgeReach);
    for (int k = 0; k < 16; ++k) CHECK(p.rows[k] == rows[k]);
    // off the map, non-finite rows, a network of another map: kept
    identityAt(rows, -500.0f, -500.0f);
    CHECK(placeBridge(m, n, o, rows, f, 0, 0).action == BridgeAction::Keep);
    identityAt(rows, sx + 32.0f, sy * kIsoY);
    rows[5] = std::numeric_limits<float>::quiet_NaN();
    CHECK(placeBridge(m, n, o, rows, f, 0, 0).action == BridgeAction::Keep);
    identityAt(rows, sx + 32.0f, sy * kIsoY);
    CHECK(placeBridge(m, n, o, rows, f, 0, 0).action == BridgeAction::Move);
    Network other;
    CHECK_OK(buildNetwork(blank(6, 6), other));
    CHECK(placeBridge(m, other, o, rows, f, 0, 0).action == BridgeAction::Keep);
    // edgeCrossing: not joined, off the map
    float X, Y, dx, dy;
    CHECK(!edgeCrossing(m, n, o, 4, 4, sx, sy * kIsoY, 1, X, Y, dx, dy));
    CHECK(!edgeCrossing(m, n, o, 4, 4, sx, sy * kIsoY, 7, X, Y, dx, dy));
    CHECK(edgeCrossing(m, n, o, 4, 4, sx, sy * kIsoY, 0, X, Y, dx, dy));
    CHECK(std::fabs(X - sx - 32.0f) < 1e-3f && std::fabs(dx - 1.0f) < 1e-4f);
}

C5R_TEST(bridge_far_from_every_edge_middle)
{
    // ticket 0913: the EXE's random layout can put a deck whose centre lies inside a plot, more than kBridgeEdgeReach from
    // every edge middle (0893's kept bridge at (102,56)). It is never kept at the EXE's place: fitted by its two deck ends
    // when they lie on two neighbouring plots (then moved onto our crossing of that edge, or dropped where our layout does
    // not join it), dropped otherwise.
    MapIn m = blank(12, 10);
    for (int x = 2; x <= 7; ++x) setBand(m, x, 4, kBandRoad);
    Network n;
    CHECK_OK(buildNetwork(m, n));
    const LayoutOptions o = variantE();
    const float ox = 100.0f, oy = 250.0f;
    const std::vector<uint8_t> vb = bridgeMesh(0.0f, 0.0f, 0.0f, 20);   // 11.6 long along x
    BridgeFit f;
    CHECK_OK(fitBridgeMesh(vb.data(), vb.size(), 20, f));
    float sx, sy, rows[16];
    plotCentre(4, 4, sx, sy);
    const float cX = sx, cY = sy * kIsoY;   // the centre of plot (4,4) (iso)
    // (a) a long deck (x scaled by 5: 58 long) centred 11 east of (4,4)'s centre: 21 from the E edge's middle, farther from
    // the others; its ends (11 -+ 29) lie on (4,4) and (5,4): the edge (4,4)-(5,4), which our road crosses: moved there
    identityAt(rows, cX + 11.0f - ox, cY - oy);
    rows[0] = 5.0f;
    BridgePlacement p = placeBridge(m, n, o, rows, f, ox, oy);
    CHECK(p.action == BridgeAction::Move && p.byEnds);
    CHECK(p.plot == 4 * 12 + 4 && p.dir == 0 && p.edgeKey == (4u * 12 + 4) * 6 + 1);
    CHECK(std::fabs(p.edgeDist - 21.0f) < 0.05f && p.edgeDist > kBridgeEdgeReach);
    float X, Y, dx, dy;
    CHECK(edgeCrossing(m, n, o, 4, 4, cX, cY, 0, X, Y, dx, dy));
    float wx, wy, wz;
    applyRows(p.rows, f.cx, f.cy, f.cz, wx, wy, wz);
    CHECK(std::fabs(wx + ox - X) < 1e-3f && std::fabs(wy + oy - Y) < 1e-3f && std::fabs(wz - f.cz) < 1e-4f);
    CHECK(std::fabs(p.shift - 21.0f) < 0.05f && std::fabs(p.turnDeg) < 0.05f);
    // the same deck mirrored, 11 west of (5,4)'s centre: the same edge from the other plot
    identityAt(rows, cX + 64.0f - 11.0f - ox, cY - oy);
    rows[0] = 5.0f;
    const BridgePlacement q = placeBridge(m, n, o, rows, f, ox, oy);
    CHECK(q.action == BridgeAction::Move && q.byEnds && q.edgeKey == p.edgeKey);
    applyRows(q.rows, f.cx, f.cy, f.cz, wx, wy, wz);
    CHECK(std::fabs(wx + ox - X) < 1e-3f && std::fabs(wy + oy - Y) < 1e-3f);
    // (b) the same long deck turned along the edge (north-south), centred where (a) was: both ends on (4,4): dropped
    const std::vector<uint8_t> vbn = bridgeMesh(90.0f, 0.0f, 0.0f, 20);
    BridgeFit fn;
    CHECK_OK(fitBridgeMesh(vbn.data(), vbn.size(), 20, fn));
    identityAt(rows, cX + 11.0f - ox, cY - oy);
    rows[5] = 5.0f;
    p = placeBridge(m, n, o, rows, fn, ox, oy);
    CHECK(p.action == BridgeAction::Drop && p.byEnds && p.edgeKey == 0 && p.edgeDist > kBridgeEdgeReach);
    for (int k = 0; k < 16; ++k) CHECK(p.rows[k] == rows[k]);
    // (c) a long deck spanning the edge (7,4)-(8,4), where our road ends at (7,4): the edge by its ends, not joined: dropped
    float ex, ey;
    plotCentre(7, 4, ex, ey);
    identityAt(rows, ex + 11.0f - ox, ey * kIsoY - oy);
    rows[0] = 5.0f;
    p = placeBridge(m, n, o, rows, f, ox, oy);
    CHECK(p.action == BridgeAction::Drop && p.byEnds && p.edgeKey == (4u * 12 + 7) * 6 + 1);
    for (int k = 0; k < 16; ++k) CHECK(p.rows[k] == rows[k]);
    // (d) ends on two plots that are not neighbours (a deck 116 long, centred on (4,4)): dropped
    identityAt(rows, cX - ox, cY - oy);
    rows[0] = 10.0f;
    p = placeBridge(m, n, o, rows, f, ox, oy);
    CHECK(p.action == BridgeAction::Drop && p.byEnds && p.edgeKey == 0);
    // (e) within reach the centre still decides, as before: a short deck 3 off the E edge's middle is moved, not by its ends
    identityAt(rows, cX + 29.0f - ox, cY - oy);
    p = placeBridge(m, n, o, rows, f, ox, oy);
    CHECK(p.action == BridgeAction::Move && !p.byEnds && std::fabs(p.edgeDist - 3.0f) < 1e-3f);
    // (f) a far deck at the west edge of a map without wrap, one end past the edge (no plot there): both ends fall to (0,4):
    // dropped; a deck off the map entirely: kept as before
    plotCentre(0, 4, ex, ey);
    identityAt(rows, ex - 20.0f - ox, ey * kIsoY - oy);
    rows[0] = 5.0f;
    p = placeBridge(m, n, o, rows, f, ox, oy);
    CHECK(p.action == BridgeAction::Drop && p.byEnds);
    identityAt(rows, -5000.0f, -5000.0f);
    CHECK(placeBridge(m, n, o, rows, f, ox, oy).action == BridgeAction::Keep);
}

C5R_TEST(bridge_on_every_edge_direction_and_the_seam)
{
    // a star of road around (5,5) on a wrapped map: one bridge per hex edge direction, each placed on our crossing
    MapIn m = blank(10, 10, true);
    setBand(m, 5, 5, kBandRoad);
    for (int d = 0; d < 6; ++d) {
        int nx, ny;
        CHECK(neighbour(m, 5, 5, d, nx, ny));
        setBand(m, nx, ny, kBandRoad);
    }
    Network n;
    CHECK_OK(buildNetwork(m, n, Connect::All));
    const LayoutOptions o = variantE();
    const std::vector<uint8_t> vb = bridgeMesh(10.0f, 0.0f, 0.0f, 20);
    BridgeFit f;
    CHECK_OK(fitBridgeMesh(vb.data(), vb.size(), 20, f));
    float sx, sy;
    plotCentre(5, 5, sx, sy);
    const float off[6][2] = {{64, 0}, {32, 55.424f}, {-32, 55.424f}, {-64, 0}, {-32, -55.424f}, {32, -55.424f}};
    std::set<uint64_t> keys;
    for (int d = 0; d < 6; ++d) {
        float rows[16];
        const float mx = sx + off[d][0] * 0.5f, my = sy * kIsoY + off[d][1] * 0.5f;
        identityAt(rows, mx + 1.0f, my - 1.0f);
        const BridgePlacement p = placeBridge(m, n, o, rows, f, 0, 0);
        CHECK(p.action == BridgeAction::Move);
        keys.insert(p.edgeKey);
        float wx, wy, wz, ex, ey, ez;
        applyRows(p.rows, f.cx, f.cy, f.cz, wx, wy, wz);
        CHECK(std::fabs(wx - mx) < 1e-2f && std::fabs(wy - my) < 1e-2f);
        applyRows(p.rows, f.cx + f.ax, f.cy + f.ay, f.cz, ex, ey, ez);
        const float hx = off[d][0] / 64.0f, hy = off[d][1] / 64.0f;   // our heading: centre to centre
        CHECK(std::fabs(std::fabs((ex - wx) * hx + (ey - wy) * hy) - 1.0f) < 1e-3f);
    }
    CHECK(keys.size() == 6);
    // the seam: a road from (9,3) east to (0,3); the bridge's own wrap copy (x past the map's width) stays where it is
    MapIn w = blank(10, 10, true);
    setBand(w, 8, 3, kBandRoad);
    setBand(w, 9, 3, kBandRoad);
    setBand(w, 0, 3, kBandRoad);
    Network nw;
    CHECK_OK(buildNetwork(w, nw));
    plotCentre(9, 3, sx, sy);
    float rows[16];
    identityAt(rows, sx + 32.0f + 0.5f, sy * kIsoY + 2.0f);
    const BridgePlacement p = placeBridge(w, nw, o, rows, f, 0, 0);
    CHECK(p.action == BridgeAction::Move);
    float wx, wy, wz;
    applyRows(p.rows, f.cx, f.cy, f.cz, wx, wy, wz);
    CHECK(std::fabs(wx - sx - 32.0f) < 1e-2f && std::fabs(wy - sy * kIsoY) < 1e-2f);
    identityAt(rows, 32.0f - 0.5f, sy * kIsoY + 2.0f);   // the same edge in the copy one map width (640) to the west
    const BridgePlacement q = placeBridge(w, nw, o, rows, f, 0, 0);
    CHECK(q.action == BridgeAction::Move && q.edgeKey == p.edgeKey);
    applyRows(q.rows, f.cx, f.cy, f.cz, wx, wy, wz);
    CHECK(std::fabs(wx - 32.0f) < 1e-2f && std::fabs(wy - sy * kIsoY) < 1e-2f);   // its own copy, not moved across the seam
}

C5R_TEST(bridge_follows_the_jitter)
{
    // all connections with jitter: the crossing is the middle of the two moved pass points, not the edge's middle
    MapIn m = blank(12, 10);
    for (int x = 2; x <= 7; ++x) setBand(m, x, 4, kBandRoad);
    LayoutOptions o = variantE();
    o.connect = Connect::All;
    o.lineJitter = 7.0f;
    Network n;
    CHECK_OK(buildNetwork(m, n, o.connect));
    const std::vector<uint8_t> vb = bridgeMesh(0.0f, 0.0f, 0.0f, 20);
    BridgeFit f;
    CHECK_OK(fitBridgeMesh(vb.data(), vb.size(), 20, f));
    float sx, sy, rows[16];
    plotCentre(4, 4, sx, sy);
    identityAt(rows, sx + 32.0f, sy * kIsoY);
    const BridgePlacement p = placeBridge(m, n, o, rows, f, 0, 0);
    CHECK(p.action == BridgeAction::Move);
    float X, Y, dx, dy;
    CHECK(edgeCrossing(m, n, o, 4, 4, sx, sy * kIsoY, 0, X, Y, dx, dy));
    float wx, wy, wz;
    applyRows(p.rows, f.cx, f.cy, f.cz, wx, wy, wz);
    CHECK(std::fabs(wx - X) < 1e-3f && std::fabs(wy - Y) < 1e-3f);
    CHECK(p.shift > 0.01f);   // the jitter moved the crossing off the edge's middle
    // and the drawn road passes there: a piece of plot (4,4) ends at the crossing
    RoadDecals r;
    CHECK_OK(layOut(m, n, o, r));
    bool found = false;
    for (size_t i = 0; i + 1 < r.lines.size(); i += 2)
        if (std::fabs(r.lines[i] - X) < 1e-3f && std::fabs(r.lines[i + 1] - Y) < 1e-3f) found = true;
    CHECK(found);
}

C5R_TEST(bridge_deck_follows_the_connection_width)
{
    // ticket 0807: a railroad connection along row 4 ((2,4) .. (7,4)) and the EXE's bridge over the edge (4,4)-(5,4), turned
    // 35 degrees: under the defaults the rows are the plain placement's bit for bit (deckScale 1); with the connection drawn
    // 1.75x (or as two lanes at 1.75x) the deck is 1.75 times as wide across our heading, as long along it, still centred on
    // our crossing, its height kept; a plain railroad's bridge is not scaled by a connection look
    for (Band band : {kBandRailTrade, kBandRail}) {
        MapIn m = blank(12, 10);
        for (int x = 2; x <= 7; ++x) setBand(m, x, 4, band);
        Network n;
        CHECK_OK(buildNetwork(m, n));
        const LayoutOptions base = variantE();
        const float ox = 100.0f, oy = 250.0f;
        float sx, sy;
        plotCentre(4, 4, sx, sy);
        const float midX = sx + 32.0f, midY = sy * kIsoY;
        const std::vector<uint8_t> vb = bridgeMesh(35.0f, 0.0f, 0.0f, 20);
        BridgeFit f;
        CHECK_OK(fitBridgeMesh(vb.data(), vb.size(), 20, f));
        float rows[16];
        identityAt(rows, midX - ox + 2.0f, midY - oy - 2.2f);
        const BridgePlacement p0 = placeBridge(m, n, base, rows, f, ox, oy);
        CHECK(p0.action == BridgeAction::Move && p0.deckScale == 1.0f);
        for (int lanes = 0; lanes < 2; ++lanes) {
            LayoutOptions wide = base;
            wide.connectionWidth[1] = 1.75f;
            wide.connectionLanes[1] = lanes == 1;
            const BridgePlacement p = placeBridge(m, n, wide, rows, f, ox, oy);
            CHECK(p.action == BridgeAction::Move && p.edgeKey == p0.edgeKey && p.turnDeg == p0.turnDeg);
            const float want = band == kBandRailTrade ? 1.75f : 1.0f;
            CHECK(std::fabs(p.deckScale - want) < 1e-5f);
            if (band == kBandRail) {
                for (int k = 0; k < 16; ++k) CHECK(p.rows[k] == p0.rows[k]);
                continue;
            }
            float cx0, cy0, cz0, cx1, cy1, cz1;
            applyRows(p0.rows, f.cx, f.cy, f.cz, cx0, cy0, cz0);
            applyRows(p.rows, f.cx, f.cy, f.cz, cx1, cy1, cz1);
            CHECK(std::fabs(cx1 - cx0) < 1e-3f && std::fabs(cy1 - cy0) < 1e-3f && std::fabs(cz1 - cz0) < 1e-4f);
            // along: a unit step on the mesh's long axis stays a unit step (east); across: its normal is 1.75 times as long
            float ax, ay, az, nx, ny, nz;
            applyRows(p.rows, f.cx + f.ax, f.cy + f.ay, f.cz, ax, ay, az);
            CHECK(std::fabs(std::fabs(ax - cx1) - 1.0f) < 1e-3f && std::fabs(ay - cy1) < 1e-3f);
            applyRows(p.rows, f.cx - f.ay, f.cy + f.ax, f.cz, nx, ny, nz);
            CHECK(std::fabs(nx - cx1) < 1e-3f && std::fabs(std::fabs(ny - cy1) - 1.75f) < 1e-3f && std::fabs(nz - cz1) < 1e-4f);
        }
    }
}

// ---- city connections drawn wider or as two lanes (ticket 0807, docs/extras/roads.md 4i) ----

namespace {

float halfPos(uint16_t h)   // a non-negative half float (the vertices' positions, normalised to the rectangle)
{
    const int e = (h >> 10) & 31, man = h & 1023;
    return e ? std::ldexp(1.0f + man / 1024.0f, e - 15) : std::ldexp(man / 1024.0f, -14);
}

// the vertices' distances (iso) from the straight centre line y = cyIso of the decals of `plot`: the largest and smallest
void spread(const RoadDecals& r, uint32_t plot, float cyIso, float& lo, float& hi)
{
    lo = 1e9f;
    hi = 0;
    for (size_t k = 0; k < r.decals.size(); ++k) {
        if (r.owner[k] != plot) continue;
        const decal::Decal& d = r.decals[k];
        for (uint32_t v = d.firstVertex; v < d.firstVertex + d.vertexCount; ++v) {
            const float y = d.rect[1] + halfPos(r.vertices[v].py) * (d.rect[3] - d.rect[1]);
            const float dist = std::fabs(y * kIsoY - cyIso);
            lo = (std::min)(lo, dist);
            hi = (std::max)(hi, dist);
        }
    }
}

}  // namespace

C5R_TEST(connection_width_and_lanes)
{
    // a west-east connection road on row 3 (plots 2..7, route state 6), a plain railroad on row 6 (plots 2..7), a
    // connection railroad on row 9: each drawn width is the band's times the option; lanes leave a gap round the centre
    MapIn m = blank(12, 12);
    for (int x = 2; x <= 7; ++x) {
        setBand(m, x, 3, kBandRoadTrade);
        setBand(m, x, 6, kBandRail);
        setBand(m, x, 9, kBandRailTrade);
    }
    const uint32_t roadPlot = 3 * 12 + 4, plainPlot = 6 * 12 + 4, railPlot = 9 * 12 + 4;
    float cx, cyRoad, cyPlain, cyRail;
    plotCentre(4, 3, cx, cyRoad);
    plotCentre(4, 6, cx, cyPlain);
    plotCentre(4, 9, cx, cyRail);
    LayoutOptions base = variantE();
    Network n;
    RoadDecals ref;
    CHECK_OK(produce(m, base, n, ref));
    // the defaults give the output byte for byte as before: the explicit 1x / one strip is the same
    LayoutOptions same = base;
    same.connectionWidth[0] = same.connectionWidth[1] = 1.0f;
    same.connectionLanes[0] = same.connectionLanes[1] = false;
    RoadDecals r1;
    CHECK_OK(layOut(m, n, same, r1));
    CHECK(sameDecals(ref, r1));
    float lo, hi;
    spread(ref, roadPlot, cyRoad * kIsoY, lo, hi);
    CHECK(std::fabs(hi - bandLook(kBandRoadTrade).halfWidth) < 0.05f && lo < 0.05f);
    const float scales[4] = {1.0f, 1.25f, 1.5f, 1.75f};
    for (float s : scales)
        for (int lanes = 0; lanes < 2; ++lanes) {
            LayoutOptions o = base;
            o.connectionWidth[0] = s;            // roads
            o.connectionWidth[1] = 2.75f - s;    // railroads another width: the two are separate
            o.connectionLanes[0] = lanes == 1;
            o.connectionLanes[1] = lanes == 0;
            RoadDecals r;
            CHECK_OK(layOut(m, n, o, r));
            CHECK_EQ(r.decals.size(), ref.decals.size());   // one decal per piece, lanes or not
            const float wRoad = bandLook(kBandRoadTrade).halfWidth * s, wRail = bandLook(kBandRailTrade).halfWidth * (2.75f - s);
            CHECK(std::fabs(drawnHalfWidth(kBandRoadTrade, o) - wRoad) < 1e-5f && drawnLanes(kBandRoadTrade, o) == (lanes == 1));
            CHECK(std::fabs(drawnHalfWidth(kBandRailTrade, o) - wRail) < 1e-5f && drawnLanes(kBandRailTrade, o) == (lanes == 0));
            CHECK(drawnHalfWidth(kBandRoad, o) == bandLook(kBandRoad).halfWidth && !drawnLanes(kBandRail, o));
            spread(r, roadPlot, cyRoad * kIsoY, lo, hi);
            CHECK(std::fabs(hi - wRoad) < 0.06f);
            if (lanes) CHECK(std::fabs(lo - (kLaneCentre - kLaneHalf) * wRoad) < 0.06f);   // the gap
            else CHECK(lo < 0.06f);
            spread(r, railPlot, cyRail * kIsoY, lo, hi);
            CHECK(std::fabs(hi - wRail) < 0.06f);
            if (!lanes) CHECK(std::fabs(lo - (kLaneCentre - kLaneHalf) * wRail) < 0.06f);
            else CHECK(lo < 0.06f);
            // the plain railroad is not a connection: its decals are the reference's, byte for byte
            for (size_t k = 0; k < r.decals.size(); ++k)
                if (r.owner[k] / 12 == 6) CHECK_EQ(r.decals[k].hash, ref.decals[k].hash);
            spread(r, plainPlot, cyPlain * kIsoY, lo, hi);
            CHECK(std::fabs(hi - bandLook(kBandRail).halfWidth) < 0.05f);
            // the centre lines do not move with the width (the bridges' and the neighbours' rule, roads.md 4h)
            CHECK_EQ(r.lines.size(), ref.lines.size());
            CHECK(std::equal(r.lines.begin(), r.lines.end(), ref.lines.begin(),
                             [](float a, float b) { return (std::isnan(a) && std::isnan(b)) || a == b; }));
        }
    // the trees' cut follows the drawn width: 8 samples (6.9 iso) off the centre line is under a 1.75x road + 3 only
    const float world[4] = {0, 0, 64.0f * 12 - 1, 64.0f * 16 - 1};
    LayoutOptions wide = base;
    wide.connectionWidth[0] = 1.75f;
    RoadDecals rw;
    CHECK_OK(layOut(m, n, wide, rw));
    RoadFootprint narrow, broad;
    CHECK_OK(narrow.build(m, rw, world, 3.0f));
    CHECK_OK(broad.build(m, rw, world, 3.0f, &wide));
    const int32_t col = static_cast<int32_t>(cx) / 2, row = static_cast<int32_t>(cyRoad) / 2 + 4;
    CHECK(!narrow.cell(col, row) && broad.cell(col, row));
    CHECK(broad.cellsSet() > narrow.cellsSet());
    // the bridges (roads.md 4h) are placed the same at every width and with lanes: the crossing and the heading of every
    // joined edge of the connection road are the base style's
    LayoutOptions lanesWide = base;
    lanesWide.connectionWidth[0] = lanesWide.connectionWidth[1] = 1.75f;
    lanesWide.connectionLanes[0] = lanesWide.connectionLanes[1] = true;
    for (int x = 2; x <= 7; ++x)
        for (int d = 0; d < kDirs; ++d) {
            float px, py;
            plotCentre(x, 3, px, py);
            float X0, Y0, dx0, dy0, X1, Y1, dx1, dy1;
            const bool j0 = edgeCrossing(m, n, base, x, 3, px, py * kIsoY, d, X0, Y0, dx0, dy0);
            const bool j1 = edgeCrossing(m, n, lanesWide, x, 3, px, py * kIsoY, d, X1, Y1, dx1, dy1);
            CHECK_EQ(j0, j1);
            if (j0) CHECK(X0 == X1 && Y0 == Y1 && dx0 == dx1 && dy0 == dy1);
        }
    // out of range is refused (E6: the caller keeps the roads in force)
    const float badWidths[4] = {0.99f, 2.01f, std::nanf(""), -1.0f};
    for (float b : badWidths)
        for (int kind = 0; kind < 2; ++kind) {
            LayoutOptions o = base;
            o.connectionWidth[kind] = b;
            RoadDecals r;
            CHECK_ERR(layOut(m, n, o, r), Err::BadLayout);
            CHECK(r.empty());
        }
}

C5R_TEST(connection_lanes_narrow_gap_5853)
{
    // ticket 5853 (fork #119): RoadConnectionLook / RailConnectionLook 7, two lanes each as wide as look 5's with the gap of
    // look 4 (srvextras::ConnectionLookOf: width 1.4, lane half 3/7 and centre 4/7 of the drawn half width). The same map
    // as connection_width_and_lanes: a road connection on row 3, a plain railroad on row 6, a railroad connection on row 9.
    MapIn m = blank(12, 12);
    for (int x = 2; x <= 7; ++x) {
        setBand(m, x, 3, kBandRoadTrade);
        setBand(m, x, 6, kBandRail);
        setBand(m, x, 9, kBandRailTrade);
    }
    const uint32_t roadPlot = 3 * 12 + 4, railPlot = 9 * 12 + 4;
    float cx, cyRoad, cyRail;
    plotCentre(4, 3, cx, cyRoad);
    plotCentre(4, 9, cx, cyRail);
    const LayoutOptions base = variantE();
    Network n;
    RoadDecals ref;
    CHECK_OK(produce(m, base, n, ref));
    // the looks 4, 5 and 7 of both kinds (ConnectionLookOf's table)
    auto look = [&](int v) {
        LayoutOptions o = base;
        for (int k = 0; k < 2; ++k) {
            o.connectionWidth[k] = v == 4 ? 1.0f : v == 5 ? 1.5f : 1.4f;
            o.connectionLanes[k] = true;
            o.connectionLaneHalf[k] = v == 7 ? 3.0f / 7.0f : kLaneHalf;
            o.connectionLaneCentre[k] = v == 7 ? 4.0f / 7.0f : kLaneCentre;
        }
        return o;
    };
    // the lanes' inner edge (half the gap) and outer edge, iso samples from the centre line, per look and kind
    float lo[8][2] = {}, hi[8][2] = {};
    RoadDecals r5;
    for (int v : {4, 5, 7}) {
        const LayoutOptions o = look(v);
        RoadDecals r;
        CHECK_OK(layOut(m, n, o, r));
        CHECK_EQ(r.decals.size(), ref.decals.size());   // one decal per piece, as every look
        spread(r, roadPlot, cyRoad * kIsoY, lo[v][0], hi[v][0]);
        spread(r, railPlot, cyRail * kIsoY, lo[v][1], hi[v][1]);
        for (int k = 0; k < 2; ++k) {
            const Band b = k ? kBandRailTrade : kBandRoadTrade;
            const float w = drawnHalfWidth(b, o);
            CHECK(drawnLanes(b, o) && std::fabs(drawnLaneHalf(b, o) - o.connectionLaneHalf[k]) == 0.0f);
            CHECK(std::fabs(hi[v][k] - w) < 0.06f);                                                         // the outer edge
            CHECK(std::fabs(lo[v][k] - (drawnLaneCentre(b, o) - drawnLaneHalf(b, o)) * w) < 0.06f);        // the gap
        }
        // the plain railroad is not a connection: byte for byte the reference's
        for (size_t k = 0; k < r.decals.size(); ++k)
            if (r.owner[k] / 12 == 6) CHECK_EQ(r.decals[k].hash, ref.decals[k].hash);
        if (v == 5) r5 = r;
    }
    for (int k = 0; k < 2; ++k) {
        const float hw = bandLook(k ? kBandRailTrade : kBandRoadTrade).halfWidth;
        // each lane as wide as look 5's (2 x 0.6 x the band's half width), the gap as look 4's (2 x 0.2 x it), 1.4x in all
        CHECK(std::fabs((hi[7][k] - lo[7][k]) - (hi[5][k] - lo[5][k])) < 0.08f);
        CHECK(std::fabs(lo[7][k] - lo[4][k]) < 0.06f);
        CHECK(std::fabs((hi[7][k] - lo[7][k]) - 1.2f * hw) < 0.08f && std::fabs(lo[7][k] - 0.2f * hw) < 0.06f);
        CHECK(std::fabs(hi[7][k] - 1.4f * hw) < 0.06f);
        CHECK(lo[7][k] < lo[5][k] - 0.2f && hi[7][k] < hi[5][k] - 0.2f);   // narrower gap, narrower overall than 5
    }
    // the lanes' shape at its defaults is 0807's: explicit kLaneHalf / kLaneCentre give look 5 byte for byte
    {
        LayoutOptions o = look(5);
        LayoutOptions d = base;
        d.connectionWidth[0] = d.connectionWidth[1] = 1.5f;
        d.connectionLanes[0] = d.connectionLanes[1] = true;   // the shape fields left at their defaults
        RoadDecals rd, ro;
        CHECK_OK(layOut(m, n, d, rd));
        CHECK_OK(layOut(m, n, o, ro));
        CHECK(sameDecals(rd, r5) && sameDecals(ro, r5));
    }
    // a shape that leaves the drawn half width, overlaps the lanes or is no number is refused (E6)
    const float bad[5][2] = {{0.0f, 0.6f}, {0.5f, 0.4f}, {0.45f, 0.6f}, {std::nanf(""), 0.6f}, {0.4f, std::nanf("")}};
    for (const auto& b : bad)
        for (int kind = 0; kind < 2; ++kind) {
            LayoutOptions o = look(7);
            o.connectionLaneHalf[kind] = b[0];
            o.connectionLaneCentre[kind] = b[1];
            RoadDecals r;
            CHECK_ERR(layOut(m, n, o, r), Err::BadLayout);
            CHECK(r.empty());
        }
}

// ---- the pillaged look (ticket 0892) ----

namespace {

struct PillageCount {
    uint32_t vertices = 0, trail = 0, rubble = 0, other = 0;
    float trailReach = 0, rubbleReach = 0;   // largest distance of a trail / rubble vertex from the row's centre line (iso)
};

// Every vertex of the plot's decals sorted into the pillaged band's trail rows, its rubble region, or neither.
PillageCount countPillaged(const RoadDecals& r, uint32_t plot, Band band, float cyIso)
{
    PillageCount c;
    const BandLook& lk = bandLook(band);
    const RubbleLook* rb = rubbleLook(band);
    for (size_t k = 0; k < r.decals.size(); ++k) {
        if (r.owner[k] != plot) continue;
        const decal::Decal& d = r.decals[k];
        for (uint32_t v = d.firstVertex; v < d.firstVertex + d.vertexCount; ++v) {
            const decal::DecalVertex& dv = r.vertices[v];
            const float uu = bake::halfToFloat(dv.u), vv = bake::halfToFloat(dv.v);
            const float y = d.rect[1] + bake::halfToFloat(dv.py) * (d.rect[3] - d.rect[1]);
            const float dist = std::fabs(y * kIsoY - cyIso);
            c.vertices++;
            bool row = false;
            for (int q = 0; q < 3; ++q) row = row || std::fabs(vv - lk.v[q]) < 2e-3f;
            if (row && uu >= lk.u0 - 1e-3f && uu <= lk.u1 + 1e-3f) {
                c.trail++;
                c.trailReach = (std::max)(c.trailReach, dist);
            } else if (rb && uu >= rb->u0 - 1e-3f && uu <= rb->u1 + 1e-3f && vv >= rb->v0 - 1e-3f && vv <= rb->v1 + 1e-3f) {
                c.rubble++;
                c.rubbleReach = (std::max)(c.rubbleReach, dist);
            } else {
                c.other++;
            }
        }
    }
    return c;
}

}  // namespace

C5R_TEST(pillaged_look)
{
    // the band helpers
    CHECK(isPillaged(kBandRoadPillaged) && isPillaged(kBandRailPillaged) && !isPillaged(kBandRoad) && !isPillaged(kBandNone));
    CHECK_EQ(intactBand(kBandRoadPillaged), kBandRoad);
    CHECK_EQ(intactBand(kBandRailPillaged), kBandRail);
    CHECK_EQ(intactBand(kBandRoadTrade), kBandRoadTrade);
    CHECK_EQ(pillagedBand(kBandRoad), kBandRoadPillaged);
    CHECK_EQ(pillagedBand(kBandRoadTrade), kBandRoadPillaged);
    CHECK_EQ(pillagedBand(kBandRailTrade), kBandRailPillaged);
    CHECK_EQ(pillagedBand(kBandNone), kBandNone);
    CHECK(rubbleLook(kBandRoadPillaged) && rubbleLook(kBandRailPillaged) && !rubbleLook(kBandRoad) && !rubbleLook(kBandRailTrade));
    // a west-east road on row 3 and a railroad on row 6 (plots 2..7), plot 4 of each pillaged; a lone pillaged road on (9,9)
    MapIn intact = blank(12, 12);
    for (int x = 2; x <= 7; ++x) {
        setBand(intact, x, 3, kBandRoad);
        setBand(intact, x, 6, kBandRail);
    }
    setBand(intact, 9, 9, kBandRoad);
    MapIn m = intact;
    setBand(m, 4, 3, kBandRoadPillaged);
    setBand(m, 4, 6, kBandRailPillaged);
    setBand(m, 9, 9, kBandRoadPillaged);
    const LayoutOptions o = variantE();
    Network ni, n;
    RoadDecals ri, r;
    CHECK_OK(produce(intact, o, ni, ri));
    CHECK_OK(produce(m, o, n, r));
    // the network and the centre lines do not change with a pillage; one decal per piece as before
    CHECK(ni.edges == n.edges);
    CHECK_EQ(r.decals.size(), ri.decals.size());
    CHECK(r.owner == ri.owner);
    CHECK(std::equal(r.lines.begin(), r.lines.end(), ri.lines.begin(),
                     [](float a, float b) { return (std::isnan(a) && std::isnan(b)) || a == b; }));
    // the other plots' decals are the intact layout's, byte for byte
    for (size_t k = 0; k < r.decals.size(); ++k) {
        const uint32_t pl = r.owner[k];
        const bool pill = pl == 3 * 12 + 4 || pl == 6 * 12 + 4 || pl == 9 * 12 + 9;
        CHECK((r.decals[k].hash == ri.decals[k].hash) == !pill);
    }
    float cx, cy3, cy6, cy9;
    plotCentre(4, 3, cx, cy3);
    plotCentre(4, 6, cx, cy6);
    plotCentre(9, 9, cx, cy9);
    // the pillaged road: the trail's rows and the rubble only; the trail as narrow as the band, the stamps wider
    const PillageCount road = countPillaged(r, 3 * 12 + 4, kBandRoadPillaged, cy3 * kIsoY);
    CHECK(road.vertices > 0 && road.other == 0 && road.trail > 0 && road.rubble > 0);
    CHECK(std::fabs(road.trailReach - bandLook(kBandRoadPillaged).halfWidth) < 0.06f);
    CHECK(std::fabs(road.rubbleReach - rubbleLook(kBandRoadPillaged)->halfWidth) < 0.06f);
    // two stamps on the through piece (one per edge end), each one strip of 3 rows: the rubble vertices are twice one's
    const PillageCount lone = countPillaged(r, 9 * 12 + 9, kBandRoadPillaged, cy9 * kIsoY);
    CHECK(lone.rubble > 0 && lone.other == 0);
    CHECK(road.rubble > lone.rubble);   // the stub: one stamp over its whole length (16 samples, shorter than a stamp)
    // the pillaged railroad: its own rows and rubble
    const PillageCount rail = countPillaged(r, 6 * 12 + 4, kBandRailPillaged, cy6 * kIsoY);
    CHECK(rail.vertices > 0 && rail.other == 0 && rail.trail > 0 && rail.rubble > 0);
    CHECK(std::fabs(rail.trailReach - bandLook(kBandRailPillaged).halfWidth) < 0.06f);
    // (the railroad's keep-outs take both edge rows of its box: its stamp reaches 0.94 of its half width, 2026-11-30)
    CHECK(rail.rubbleReach < rubbleLook(kBandRailPillaged)->halfWidth + 0.06f &&
          rail.rubbleReach > 0.9f * rubbleLook(kBandRailPillaged)->halfWidth);
    // negative: the intact road's plot has no rubble and other rows (sorted by the pillaged band's look, it is all "other")
    const PillageCount none = countPillaged(ri, 3 * 12 + 4, kBandRoadPillaged, cy3 * kIsoY);
    CHECK(none.vertices > 0 && none.rubble == 0 && none.trail == 0 && none.other == none.vertices);
    // the stamps lie at the edge ends: no rubble vertex within 5 iso samples of the plot's centre along the row (the
    // through piece's stamps span 0.05 .. 20.95 from each edge middle, 32 from the centre)
    for (size_t k = 0; k < r.decals.size(); ++k) {
        if (r.owner[k] != 3 * 12 + 4) continue;
        const decal::Decal& d = r.decals[k];
        const RubbleLook* rb = rubbleLook(kBandRoadPillaged);
        for (uint32_t v = d.firstVertex; v < d.firstVertex + d.vertexCount; ++v) {
            const decal::DecalVertex& dv = r.vertices[v];
            const float uu = bake::halfToFloat(dv.u), vv = bake::halfToFloat(dv.v);
            if (!(uu >= rb->u0 - 1e-3f && vv >= rb->v0 - 1e-3f && vv <= rb->v1 + 1e-3f)) continue;
            const float x = d.rect[0] + bake::halfToFloat(dv.px) * (d.rect[2] - d.rect[0]);
            CHECK(std::fabs(x - cx) > 5.0f);
        }
    }
    // the keep-outs (2026-11-30): no rubble triangle lies inside one (each triangle's uv centroid), and every keep-out
    // edge inside the box is a grid line (some triangle has a vertex on it), on both bands
    for (const std::pair<uint32_t, Band> pb : {std::make_pair(3u * 12 + 4, kBandRoadPillaged),
                                                std::make_pair(6u * 12 + 4, kBandRailPillaged)}) {
        const RubbleLook* rb = rubbleLook(pb.second);
        CHECK(rb->keepOuts > 0 && rb->keepOuts <= kRubbleKeepOutMax);
        uint32_t tris = 0, inside = 0;
        for (size_t k = 0; k < r.decals.size(); ++k) {
            if (r.owner[k] != pb.first) continue;
            const decal::Decal& d = r.decals[k];
            CHECK_EQ(d.vertexCount % 3, 0u);
            for (uint32_t v = d.firstVertex; v + 2 < d.firstVertex + d.vertexCount; v += 3) {
                float uc = 0, vc = 0;
                for (uint32_t e = 0; e < 3; ++e) {
                    uc += bake::halfToFloat(r.vertices[v + e].u) / 3;
                    vc += bake::halfToFloat(r.vertices[v + e].v) / 3;
                }
                if (!(uc > rb->u0 && uc < rb->u1 && vc > rb->v0 && vc < rb->v1)) continue;
                tris++;
                for (int q = 0; q < rb->keepOuts; ++q)
                    if (uc > rb->keepOut[q][0] + 2e-3f && uc < rb->keepOut[q][1] - 2e-3f && vc > rb->keepOut[q][2] + 2e-3f &&
                        vc < rb->keepOut[q][3] - 2e-3f)
                        inside++;
            }
        }
        CHECK(tris > 0);
        CHECK_EQ(inside, 0u);
    }
    // the trees' cut: a pillaged plot cuts as its intact band (the same mask as the intact layout's)
    const float world[4] = {0, 0, 64.0f * 12 - 1, 64.0f * 16 - 1};
    RoadFootprint fi, fpil;
    CHECK_OK(fi.build(intact, ri, world, 3.0f, &o));
    CHECK_OK(fpil.build(m, r, world, 3.0f, &o));
    CHECK_EQ(fi.hash(), fpil.hash());
    // deterministic
    RoadDecals again;
    CHECK_OK(layOut(m, n, o, again));
    CHECK(sameDecals(r, again));
}

// ---- the rubble silhouette (ticket 0979) ----

namespace {

const uint32_t kTw = 512, kTh = 256;   // the size of the player's route albedo (a synthetic one here: no game file, D83)

// a clear texture with an opaque rectangle (texels x0 .. x1 - 1, y0 .. y1 - 1)
void opaqueRect(std::vector<uint8_t>& a, uint32_t x0, uint32_t x1, uint32_t y0, uint32_t y1)
{
    for (uint32_t y = y0; y < y1; ++y)
        for (uint32_t x = x0; x < x1; ++x) a[static_cast<size_t>(y) * kTw + x] = 255;
}

void put32(std::vector<uint8_t>& b, size_t off, uint32_t v) { std::memcpy(b.data() + off, &v, 4); }

// a legacy-header DDS of the alpha (0 or 255 texels only): kind "DXT1", "DXT3", "DXT5" or "ARGB" (A8R8G8B8)
std::vector<uint8_t> makeDds(const std::vector<uint8_t>& a, const std::string& kind)
{
    std::vector<uint8_t> b(128, 0);
    std::memcpy(b.data(), "DDS ", 4);
    put32(b, 4, 124);
    put32(b, 12, kTh);
    put32(b, 16, kTw);
    put32(b, 76, 32);
    if (kind == "ARGB") {
        put32(b, 80, 0x41);
        put32(b, 88, 32);
        put32(b, 92, 0x00FF0000u);
        put32(b, 96, 0x0000FF00u);
        put32(b, 100, 0x000000FFu);
        put32(b, 104, 0xFF000000u);
        for (uint8_t v : a) {
            b.push_back(0x40);
            b.push_back(0x80);
            b.push_back(0xC0);
            b.push_back(v);
        }
        return b;
    }
    put32(b, 80, 0x4);
    std::memcpy(b.data() + 84, kind.data(), 4);
    for (uint32_t by = 0; by < kTh / 4; ++by)
        for (uint32_t bx = 0; bx < kTw / 4; ++bx) {
            uint8_t blk[16] = {0};
            for (int i = 0; i < 16; ++i) {
                const bool on = a[static_cast<size_t>(by * 4 + (i >> 2)) * kTw + bx * 4 + (i & 3)] != 0;
                if (kind == "DXT1") {   // colour 0 = colour 1 = 0: index 3 is transparent
                    if (!on) blk[4 + i / 4] |= static_cast<uint8_t>(3 << (2 * (i & 3)));
                } else if (kind == "DXT3") {
                    if (on) blk[i / 2] |= static_cast<uint8_t>(15 << (4 * (i & 1)));
                } else {   // DXT5: end points 255 and 0, index 0 = 255, index 1 = 0
                    blk[0] = 255;
                    blk[1] = 0;
                    if (!on) {
                        const int bit = 16 + 3 * i;
                        blk[bit / 8] |= static_cast<uint8_t>(1 << (bit % 8));
                    }
                }
            }
            b.insert(b.end(), blk, blk + (kind == "DXT1" ? 8 : 16));
        }
    return b;
}

// The uv area and count of a plot's rubble triangles (uv centroid inside the band's rubble box), and whether every one lies
// inside the silhouette and outside the keep-outs.
struct RubbleTris {
    uint32_t tris = 0, outside = 0;
    double area = 0;
};
RubbleTris rubbleTris(const RoadDecals& r, uint32_t plot, Band band, const RubbleSilhouette* sil)
{
    RubbleTris t;
    const RubbleLook* rb = rubbleLook(band);
    for (size_t k = 0; k < r.decals.size(); ++k) {
        if (r.owner[k] != plot) continue;
        const decal::Decal& d = r.decals[k];
        for (uint32_t v = d.firstVertex; v + 2 < d.firstVertex + d.vertexCount; v += 3) {
            float u[3], w[3];
            for (uint32_t e = 0; e < 3; ++e) {
                u[e] = bake::halfToFloat(r.vertices[v + e].u);
                w[e] = bake::halfToFloat(r.vertices[v + e].v);
            }
            const float uc = (u[0] + u[1] + u[2]) / 3, vc = (w[0] + w[1] + w[2]) / 3;
            if (!(uc > rb->u0 && uc < rb->u1 && vc > rb->v0 && vc < rb->v1)) continue;
            t.tris++;
            t.area += 0.5 * std::fabs((u[1] - u[0]) * (w[2] - w[0]) - (u[2] - u[0]) * (w[1] - w[0]));
            if (sil && !sil->filled(uc, vc)) t.outside++;
        }
    }
    return t;
}

}  // namespace

C5R_TEST(rubble_silhouette)
{
    // the regions' texels (roads.cpp kRubble): road x 315 .. 505, y 144 .. 256; railroad x 139 .. 328, y 110 .. 224
    std::vector<uint8_t> a(static_cast<size_t>(kTw) * kTh, 0);
    opaqueRect(a, 200, 260, 150, 190);   // in the railroad's box, clear of its keep-outs
    opaqueRect(a, 400, 440, 200, 220);   // in the road's box, clear of its keep-outs
    a[static_cast<size_t>(120) * kTw + 300] = 8;   // below the threshold of 9 used here: not filled
    a[static_cast<size_t>(212) * kTw + 160] = 9;   // at it: its cell filled
    // the defaults (2-texel cells, alpha >= 68): the lone texels are under the threshold; the railroad's cells x 138 .. 327
    // (95), y 110 .. 223 (57)
    CHECK_EQ(kRubbleCellTexels, 2u);
    CHECK_EQ(kRubbleAlphaMin, 68);
    RubbleSilhouettes s;
    CHECK_OK(rubbleSilhouettesFromAlpha(a.data(), kTw, kTh, s));
    CHECK_EQ(s.band[1].cols, 95u);
    CHECK_EQ(s.band[1].rows, 57u);
    CHECK(!s.band[1].filled(160.5f / kTw, 212.5f / kTh) && s.band[1].filled(230.5f / kTw, 170.5f / kTh));
    CHECK(!s.band[1].filled(230.5f / kTw, 149.5f / kTh));   // 2-texel cells: row 149 lies in the cell 148 .. 149, clear
    a[static_cast<size_t>(212) * kTw + 160] = 67;
    CHECK_OK(rubbleSilhouettesFromAlpha(a.data(), kTw, kTh, s));
    CHECK(!s.band[1].filled(160.5f / kTw, 212.5f / kTh));
    a[static_cast<size_t>(212) * kTw + 160] = 68;
    CHECK_OK(rubbleSilhouettesFromAlpha(a.data(), kTw, kTh, s));
    CHECK(s.band[1].filled(160.5f / kTw, 212.5f / kTh) && s.band[1].filled(161.5f / kTw, 213.5f / kTh));
    CHECK(!s.band[1].filled(162.5f / kTw, 212.5f / kTh));
    a[static_cast<size_t>(212) * kTw + 160] = 9;
    // the rest with 4-texel cells and alpha >= 9
    CHECK_OK(rubbleSilhouettesFromAlpha(a.data(), kTw, kTh, s, 4, 9));
    CHECK_EQ(s.width, kTw);
    const RubbleSilhouette& rail = s.band[1];
    const RubbleSilhouette& road = s.band[0];
    // the cells on the texture's own grid of 4 texels: railroad texels x 139 .. 327, y 110 .. 223, so cells x 136 .. 327 (48),
    // y 108 .. 223 (29)
    CHECK_EQ(rail.cols, 48u);
    CHECK_EQ(rail.rows, 29u);
    CHECK(std::fabs(rail.su0 - 136.0f / kTw) < 1e-6f && std::fabs(rail.sv0 - 108.0f / kTh) < 1e-6f);
    CHECK(std::fabs(rail.sdu - 4.0f / kTw) < 1e-7f && std::fabs(rail.sdv - 4.0f / kTh) < 1e-7f);
    auto at = [](const RubbleSilhouette& sh, float x, float y) { return sh.filled((x + 0.5f) / kTw, (y + 0.5f) / kTh); };
    CHECK(at(rail, 200, 150) && at(rail, 259, 189) && at(rail, 230, 170));
    CHECK(at(rail, 230, 148));    // the cell 148 .. 151 holds row 150
    CHECK(!at(rail, 196, 170) && !at(rail, 260, 170) && !at(rail, 230, 147) && !at(rail, 230, 192));
    CHECK(!at(rail, 300, 120));   // alpha 8
    CHECK(at(rail, 160, 212));    // alpha 9
    CHECK(at(road, 400, 200) && at(road, 439, 219) && !at(road, 396, 210) && !at(road, 440, 210));
    // the lines: exactly the rectangles' cell edges and the lone texels' (railroad: u 200, 260, 160, 164; v 148, 192, 212, 216)
    std::vector<float> ul = rail.uLines, vl = rail.vLines;
    CHECK_EQ(ul.size(), 4u);
    CHECK_EQ(vl.size(), 4u);
    std::sort(ul.begin(), ul.end());
    std::sort(vl.begin(), vl.end());
    const float ue[4] = {160, 164, 200, 260}, ve[4] = {148, 192, 212, 216};
    for (int i = 0; i < 4 && ul.size() == 4 && vl.size() == 4; ++i) {
        CHECK(std::fabs(ul[i] - ue[i] / kTw) < 1e-6f);
        CHECK(std::fabs(vl[i] - ve[i] / kTh) < 1e-6f);
    }
    // the DDS forms give the same bits (the lone texels are left out: BC1 has 1-bit alpha, BC2 4-bit)
    a[static_cast<size_t>(120) * kTw + 300] = 0;
    a[static_cast<size_t>(212) * kTw + 160] = 0;
    RubbleSilhouettes ref;
    CHECK_OK(rubbleSilhouettesFromAlpha(a.data(), kTw, kTh, ref));
    for (const char* kind : {"DXT1", "DXT3", "DXT5", "ARGB"}) {
        const std::vector<uint8_t> dds = makeDds(a, kind);
        RubbleSilhouettes d;
        CHECK_OK(rubbleSilhouettesFromDds(dds.data(), dds.size(), d));
        for (int b = 0; b < 2; ++b) {
            CHECK(d.band[b].fill == ref.band[b].fill);
            CHECK(d.band[b].uLines == ref.band[b].uLines && d.band[b].vLines == ref.band[b].vLines);
        }
        CHECK(!d.format.empty());
        // cut short, a wrong magic, an unknown format
        RubbleSilhouettes bad;
        CHECK(!rubbleSilhouettesFromDds(dds.data(), dds.size() - 1, bad).ok());
        CHECK(bad.band[0].fill.empty());
        std::vector<uint8_t> wrong = dds;
        wrong[0] = 'X';
        CHECK(!rubbleSilhouettesFromDds(wrong.data(), wrong.size(), bad).ok());
    }
    {
        std::vector<uint8_t> ati = makeDds(a, "DXT5");
        std::memcpy(ati.data() + 84, "ATI2", 4);
        RubbleSilhouettes bad;
        const Status st = rubbleSilhouettesFromDds(ati.data(), ati.size(), bad);
        CHECK(!st.ok() && st.code == Err::Unsupported);
        CHECK(!rubbleSilhouettesFromDds(ati.data(), 100, bad).ok());
        CHECK(!rubbleSilhouettesFromAlpha(a.data(), 4, 4, bad).ok());
        CHECK(!rubbleSilhouettesFromAlpha(a.data(), kTw, kTh, bad, 0).ok());
    }

    // the layout: the pillaged plots of pillaged_look's map, with no silhouette, a fully opaque one, a clear one and the
    // rectangles'
    MapIn m = blank(12, 12);
    for (int x = 2; x <= 7; ++x) {
        setBand(m, x, 3, kBandRoad);
        setBand(m, x, 6, kBandRail);
    }
    setBand(m, 4, 3, kBandRoadPillaged);
    setBand(m, 4, 6, kBandRailPillaged);
    setBand(m, 9, 9, kBandRoadPillaged);
    LayoutOptions o = variantE();
    Network n;
    RoadDecals plain, full, clear, rect;
    CHECK_OK(produce(m, o, n, plain));
    std::vector<uint8_t> all(a.size(), 255), none(a.size(), 0);
    std::shared_ptr<RubbleSilhouettes> sFull(new RubbleSilhouettes()), sClear(new RubbleSilhouettes()), sRect(new RubbleSilhouettes());
    CHECK_OK(rubbleSilhouettesFromAlpha(all.data(), kTw, kTh, *sFull, 4, 9));
    CHECK_OK(rubbleSilhouettesFromAlpha(none.data(), kTw, kTh, *sClear, 4, 9));
    CHECK_OK(rubbleSilhouettesFromAlpha(a.data(), kTw, kTh, *sRect, 4, 9));
    CHECK(sFull->band[1].uLines.empty() && sClear->band[1].vLines.empty());
    o.rubble = sFull;
    CHECK_OK(produce(m, o, n, full));
    o.rubble = sClear;
    CHECK_OK(produce(m, o, n, clear));
    o.rubble = sRect;
    CHECK_OK(produce(m, o, n, rect));
    // a fully opaque albedo draws what no silhouette draws, byte for byte
    CHECK(sameDecals(plain, full));
    const uint32_t railPlot = 6 * 12 + 4, roadPlot = 3 * 12 + 4;
    // a clear one: no rubble at all, the trail and every other decal unchanged
    CHECK_EQ(rubbleTris(clear, railPlot, kBandRailPillaged, nullptr).tris, 0u);
    CHECK_EQ(rubbleTris(clear, roadPlot, kBandRoadPillaged, nullptr).tris, 0u);
    CHECK_EQ(clear.decals.size(), plain.decals.size());
    for (size_t k = 0; k < plain.decals.size(); ++k) {
        const uint32_t pl = plain.owner[k];
        if (pl != railPlot && pl != roadPlot && pl != 9 * 12 + 9) CHECK_EQ(clear.decals[k].hash, plain.decals[k].hash);
    }
    // the rectangles: every rubble triangle inside the silhouette, and the uv area the rectangle's per stamp
    for (const std::pair<uint32_t, Band> pb : {std::make_pair(railPlot, kBandRailPillaged), std::make_pair(roadPlot, kBandRoadPillaged)}) {
        const RubbleSilhouette& sh = sRect->band[pb.second == kBandRoadPillaged ? 0 : 1];
        const RubbleTris p = rubbleTris(plain, pb.first, pb.second, &sh);
        const RubbleTris q = rubbleTris(rect, pb.first, pb.second, &sh);
        CHECK(p.tris > 0 && p.outside > 0);   // negative: without the silhouette the stamp covers the clear texels
        CHECK(q.tris > 0);
        CHECK_EQ(q.outside, 0u);
        // per stamp: the box less its keep-outs (sampled), and the rectangle's cells
        const RubbleLook* rb = rubbleLook(pb.second);
        double boxArea = 0;
        const int N = 600;
        for (int i = 0; i < N; ++i)
            for (int j = 0; j < N; ++j) {
                const float u = rb->u0 + (rb->u1 - rb->u0) * (i + 0.5f) / N, v = rb->v0 + (rb->v1 - rb->v0) * (j + 0.5f) / N;
                bool out = false;
                for (int k = 0; k < rb->keepOuts; ++k)
                    out = out || (u > rb->keepOut[k][0] && u < rb->keepOut[k][1] && v > rb->keepOut[k][2] && v < rb->keepOut[k][3]);
                if (!out) boxArea += 1.0;
            }
        boxArea *= double(rb->u1 - rb->u0) * (rb->v1 - rb->v0) / (double(N) * N);
        const double stamps = p.area / boxArea;
        CHECK(stamps > 0.5 && std::fabs(stamps - std::floor(stamps + 0.5)) < 0.03);
        const double rectArea = pb.second == kBandRoadPillaged ? (40.0 / kTw) * (20.0 / kTh) : (60.0 / kTw) * (44.0 / kTh);
        CHECK(std::fabs(q.area / std::floor(stamps + 0.5) - rectArea) < 0.03 * rectArea);
        // merged: two triangles per rectangle per stamp segment run, far fewer than the cells
        CHECK(q.tris <= p.tris);
    }
    // every decal within one draw's vertex count, deterministic
    for (const decal::Decal& d : rect.decals) CHECK(d.vertexCount <= 0xFFFEu);
    RoadDecals again;
    CHECK_OK(layOut(m, n, o, again));
    CHECK(sameDecals(rect, again));
}

// ---- ticket 4936: FixRoadClearance (the clearance rule) ----
namespace {

// the product's style (srv_extra_roads.cpp ProductRoadStyle: variant (e))
LayoutOptions productStyle()
{
    LayoutOptions o;
    o.style = Style::Line;
    o.filletRadius = 22.0f;
    o.mergeLength = 22.0f;
    return o;
}

void isoCentreOf(int x, int y, float& ix, float& iy)
{
    plotCentre(x, y, ix, iy);
    iy *= kIsoY;
}

// a box footprint of plot (px, py), centred (dx, dy) iso samples from its centre, half sizes hw x hh, as four corners
FootprintIn boxAt(const MapIn& m, int px, int py, float dx, float dy, float hw, float hh)
{
    float cx, cy;
    isoCentreOf(px, py, cx, cy);
    FootprintIn f;
    f.plot = static_cast<uint32_t>(py) * m.width + static_cast<uint32_t>(px);
    const float xs[4] = {-hw, hw, hw, -hw}, ys[4] = {-hh, -hh, hh, hh};
    for (int k = 0; k < 4; ++k) {
        f.points.push_back(cx + dx + xs[k]);
        f.points.push_back(cy + dy + ys[k]);
    }
    return f;
}

std::shared_ptr<const Clearance> tableOf(const MapIn& m, const std::vector<FootprintIn>& in)
{
    std::shared_ptr<Clearance> c = std::make_shared<Clearance>();
    const Status st = buildClearance(m.width, m.height, in, *c);
    if (!st.ok()) std::printf("  buildClearance: %s\n", st.str().c_str());
    return c;
}

// an independent check (not the generator's code): the least signed distance between every drawn centre line and a
// convex polygon given as x, y pairs (any orientation): negative when a line runs inside it
float pointPoly(float px, float py, const std::vector<float>& h)
{
    const size_t n = h.size() / 2;
    double area = 0;
    for (size_t i = 0; i < n; ++i) area += h[2 * i] * h[2 * ((i + 1) % n) + 1] - h[2 * ((i + 1) % n)] * h[2 * i + 1];
    const float sgn = area >= 0 ? 1.0f : -1.0f;
    bool inside = true;
    float best = std::numeric_limits<float>::max();
    for (size_t i = 0; i < n; ++i) {
        const float ax = h[2 * i], ay = h[2 * i + 1], bx = h[2 * ((i + 1) % n)], by = h[2 * ((i + 1) % n) + 1];
        if (sgn * ((bx - ax) * (py - ay) - (by - ay) * (px - ax)) < 0) inside = false;
        const float ex = bx - ax, ey = by - ay, l2 = ex * ex + ey * ey;
        float t = l2 > 0 ? ((px - ax) * ex + (py - ay) * ey) / l2 : 0.0f;
        t = (std::max)(0.0f, (std::min)(1.0f, t));
        best = (std::min)(best, std::hypot(px - (ax + ex * t), py - (ay + ey * t)));
    }
    return inside ? -best : best;
}

float lineDistance(const RoadDecals& r, const std::vector<float>& hull)
{
    float best = std::numeric_limits<float>::max();
    for (size_t k = 0; k + 1 < r.lineStart.size(); ++k) {
        bool have = false;
        float lx = 0, ly = 0;
        for (uint32_t j = r.lineStart[k]; j < r.lineStart[k + 1]; ++j) {
            const float x = r.lines[2 * j], y = r.lines[2 * j + 1];
            if (std::isnan(x)) {
                have = false;
                continue;
            }
            // sampled every 0.25 iso samples along each segment (a check, not the rule's exact distance)
            const int steps = have ? (std::max)(1, static_cast<int>(std::hypot(x - lx, y - ly) / 0.25f)) : 0;
            for (int s = 1; s <= steps; ++s) {
                const float t = static_cast<float>(s) / steps;
                best = (std::min)(best, pointPoly(lx + (x - lx) * t, ly + (y - ly) * t, hull));
            }
            if (!have) best = (std::min)(best, pointPoly(x, y, hull));
            lx = x;
            ly = y;
            have = true;
        }
    }
    return best;
}

// the decals of plots other than `except` are the same (by owner and content) in both productions
bool sameExcept(const RoadDecals& a, const RoadDecals& b, const std::set<uint32_t>& except)
{
    std::vector<std::pair<uint32_t, uint64_t>> x, y;
    for (size_t k = 0; k < a.decals.size(); ++k)
        if (!except.count(a.owner[k])) x.push_back(std::make_pair(a.owner[k], a.decals[k].hash));
    for (size_t k = 0; k < b.decals.size(); ++k)
        if (!except.count(b.owner[k])) y.push_back(std::make_pair(b.owner[k], b.decals[k].hash));
    return x == y;
}

struct ClearCase {
    RoadDecals before, after;
    float distBefore = 0, distAfter = 0;
};

// lays m out in the product style without and with the footprints; the distances to `probe` (the box's corners)
ClearCase runCase(const MapIn& m, const std::vector<FootprintIn>& fps, const std::vector<float>& probe)
{
    ClearCase c;
    LayoutOptions o = productStyle();
    Network n;
    CHECK_OK(produce(m, o, n, c.before));
    o.clearance = tableOf(m, fps);
    CHECK_OK(layOut(m, n, o, c.after));
    c.distBefore = lineDistance(c.before, probe);
    c.distAfter = lineDistance(c.after, probe);
    const LineCheck lc = checkLines(m, c.after, 1.0f, &n);
    CHECK_EQ(lc.crossings, 0u);
    CHECK_EQ(lc.overshoots, 0u);
    return c;
}

}  // namespace

C5R_TEST(clearance_hull_and_table)
{
    // the hull of a square with points inside and on its edges: its four corners, counter-clockwise
    const float sq[] = {0, 0, 4, 0, 4, 4, 0, 4, 2, 2, 2, 0, 1, 3, 4, 2};
    std::vector<float> h;
    convexHull(sq, sizeof(sq) / sizeof(sq[0]) / 2, h);
    CHECK_EQ(h.size(), 8u);
    double area = 0;
    for (size_t i = 0; i < 4; ++i) area += h[2 * i] * h[2 * ((i + 1) % 4) + 1] - h[2 * ((i + 1) % 4)] * h[2 * i + 1];
    CHECK(std::fabs(area / 2 - 16.0) < 1e-6);   // positive: counter-clockwise
    // the table: the same for every order of its input, a footprint of fewer than 3 points or no area left out, a hull of
    // more than kMaxHullPoints points thinned, exact duplicates kept once
    MapIn m = blank(10, 6);
    std::vector<FootprintIn> in;
    in.push_back(boxAt(m, 3, 2, 0, 0, 4, 3));
    in.push_back(boxAt(m, 1, 1, 5, 0, 2, 2));
    in.push_back(boxAt(m, 3, 2, 10, 5, 1, 1));
    in.push_back(boxAt(m, 3, 2, 0, 0, 4, 3));   // a duplicate
    FootprintIn line;
    line.plot = 7;
    line.points = {0, 0, 1, 1, 2, 2};   // no area
    in.push_back(line);
    FootprintIn circle;
    circle.plot = 20;
    for (int k = 0; k < 200; ++k) {
        circle.points.push_back(100.0f + 10.0f * std::cos(k * 0.0314159f));
        circle.points.push_back(200.0f + 10.0f * std::sin(k * 0.0314159f));
    }
    in.push_back(circle);
    Clearance a, b;
    CHECK_OK(buildClearance(10, 6, in, a));
    std::vector<FootprintIn> rev(in.rbegin(), in.rend());
    CHECK_OK(buildClearance(10, 6, rev, b));
    CHECK_EQ(a.hash(), b.hash());
    CHECK_EQ(a.hulls(), 4u);   // the duplicate once, the line out
    CHECK_EQ(a.plots.size(), 3u);   // plots 11, 20, 23
    uint32_t h0, h1;
    CHECK(a.hullsOf(2 * 10 + 3, h0, h1));
    CHECK_EQ(h1 - h0, 2u);
    CHECK(!a.hullsOf(7, h0, h1));
    CHECK(a.hullsOf(20, h0, h1));
    CHECK(a.hullStart[h0 + 1] - a.hullStart[h0] <= kMaxHullPoints);
    CHECK(a.hullStart[h0 + 1] - a.hullStart[h0] >= 32u);
    // refused: a plot outside the map, a point not finite, half a point, a map size of 0
    std::vector<FootprintIn> bad(1, boxAt(m, 3, 2, 0, 0, 4, 3));
    bad[0].plot = 60;
    CHECK(!buildClearance(10, 6, bad, a).ok());
    CHECK(a.plots.empty() && a.points.empty());
    bad[0] = boxAt(m, 3, 2, 0, 0, 4, 3);
    bad[0].points[3] = std::numeric_limits<float>::quiet_NaN();
    CHECK(!buildClearance(10, 6, bad, a).ok());
    bad[0] = boxAt(m, 3, 2, 0, 0, 4, 3);
    bad[0].points.push_back(1.0f);
    CHECK(!buildClearance(10, 6, bad, a).ok());
    CHECK(!buildClearance(0, 6, std::vector<FootprintIn>(), a).ok());
    // an empty input gives an empty table of the map, which layOut takes
    CHECK_OK(buildClearance(10, 6, std::vector<FootprintIn>(), a));
    CHECK(a.plots.empty() && a.hulls() == 0);
}

C5R_TEST(clearance_on_the_through_curve)
{
    MapIn m = blank(12, 8);
    for (int x = 2; x <= 9; ++x) setBand(m, x, 3, kBandRoad);
    const FootprintIn f = boxAt(m, 5, 3, 0.0f, 0.0f, 5.0f, 4.0f);   // a farm building at the centre of a road plot
    const ClearCase c = runCase(m, {f}, f.points);
    const float w = drawnHalfWidth(kBandRoad, productStyle()) + productStyle().clearanceMargin;
    std::printf("  through curve: line to the model %.2f -> %.2f iso samples (half width + margin %.2f), moved %.2f\n", c.distBefore,
                c.distAfter, w, c.after.clearance.maxShift);
    CHECK(c.distBefore < 0);   // negative: without the rule the road runs through the model
    CHECK(c.distAfter >= w - 0.05f);
    CHECK_EQ(c.after.clearance.plots, 1u);
    CHECK_EQ(c.after.clearance.hit, 1u);
    CHECK_EQ(c.after.clearance.moved, 1u);
    CHECK_EQ(c.after.clearance.unresolved, 0u);
    CHECK(c.after.movedPlots == std::vector<uint32_t>(1, 3 * 12 + 5));
    // only the plot itself is laid out again: the neighbours' halves end on the same edge middles
    CHECK(sameExcept(c.before, c.after, {3 * 12 + 5}));
    RoadChange ch;
    CHECK_OK(roadChange(c.before, c.after, ch));
    CHECK(ch.plots == std::vector<uint32_t>(1, 3 * 12 + 5));
    // the moved pass point stays inside the plot's hexagon (every line point within its circumradius)
    float cx, cy;
    isoCentreOf(5, 3, cx, cy);
    for (size_t k = 0; k < c.after.decals.size(); ++k) {
        if (c.after.owner[k] != 3 * 12 + 5) continue;
        for (uint32_t j = c.after.lineStart[k]; j < c.after.lineStart[k + 1]; ++j)
            if (!std::isnan(c.after.lines[2 * j])) CHECK(std::hypot(c.after.lines[2 * j] - cx, c.after.lines[2 * j + 1] - cy) <= 37.0f);
    }
}

C5R_TEST(clearance_on_a_spur)
{
    MapIn m = blank(12, 8);
    for (int x = 2; x <= 9; ++x) setBand(m, x, 3, kBandRoad);
    int x = 5, y = 3;
    for (int k = 0; k < 3; ++k) {   // a branch to the north east
        int nx, ny;
        CHECK(neighbour(m, x, y, 1, nx, ny));
        x = nx;
        y = ny;
        setBand(m, x, y, kBandRail);
    }
    // the model on the spur's leg, 18 out towards the edge of direction 1 (NE, 60 degrees in iso)
    const FootprintIn f = boxAt(m, 5, 3, 18.0f * 0.5f, 18.0f * 0.8660254f, 3.0f, 3.0f);
    const ClearCase c = runCase(m, {f}, f.points);
    const float w = drawnHalfWidth(kBandRoad, productStyle()) + productStyle().clearanceMargin;
    std::printf("  spur: line to the model %.2f -> %.2f (half width + margin %.2f), moved %.2f\n", c.distBefore, c.distAfter, w,
                c.after.clearance.maxShift);
    CHECK(c.distBefore < 0);
    CHECK(c.distAfter >= w - 0.05f);
    CHECK_EQ(c.after.clearance.moved, 1u);
    CHECK_EQ(c.after.clearance.unresolved, 0u);
    CHECK(sameExcept(c.before, c.after, {3 * 12 + 5}));
}

C5R_TEST(clearance_on_a_dead_end)
{
    MapIn m = blank(12, 8);
    for (int x = 2; x <= 7; ++x) setBand(m, x, 3, kBandRail);
    const FootprintIn f = boxAt(m, 7, 3, 2.0f, 1.0f, 4.0f, 4.0f);   // a model at the end of the line
    const ClearCase c = runCase(m, {f}, f.points);
    const float w = drawnHalfWidth(kBandRail, productStyle()) + productStyle().clearanceMargin;
    std::printf("  dead end: line to the model %.2f -> %.2f (half width + margin %.2f), moved %.2f\n", c.distBefore, c.distAfter, w,
                c.after.clearance.maxShift);
    CHECK(c.distBefore < 0);
    CHECK(c.distAfter >= w - 0.05f);
    CHECK_EQ(c.after.clearance.moved, 1u);
    CHECK(sameExcept(c.before, c.after, {3 * 12 + 7}));
}

C5R_TEST(clearance_on_an_edge_middle_is_the_nearest)
{
    // a model on the middle of the edge two route plots share cannot be cleared by a pass point (both halves end there):
    // the rule keeps the least reach, counts it unresolved, and the layout stays clean
    MapIn m = blank(12, 8);
    for (int x = 2; x <= 9; ++x) setBand(m, x, 3, kBandRoad);
    const FootprintIn f = boxAt(m, 5, 3, -32.0f, 0.0f, 3.0f, 3.0f);
    const ClearCase c = runCase(m, {f}, f.points);
    CHECK(c.after.clearance.unresolved >= 1u);
    CHECK(c.distAfter >= c.distBefore - 1e-3f);
    // deterministic
    LayoutOptions o = productStyle();
    o.clearance = tableOf(m, {f});
    Network n;
    RoadDecals again;
    CHECK_OK(produce(m, o, n, again));
    CHECK(sameDecals(c.after, again));
}

C5R_TEST(clearance_without_effect_is_byte_equal)
{
    MapIn m = randomMap(60, 40, 4936, 30, 40);
    LayoutOptions o = productStyle();
    Network n;
    RoadDecals base;
    CHECK_OK(produce(m, o, n, base));
    // (a) an empty table; (b) footprints only on plots without a route and away from every route plot; (c) a footprint on
    // a route plot that the strips clear (a small box in a corner of a plot with a single straight run)
    std::vector<std::vector<FootprintIn>> cases(2);
    for (uint32_t y = 0; y < m.height; ++y)
        for (uint32_t x = 0; x < m.width; ++x) {
            if (m.plots[y * m.width + x].band != kBandNone) continue;
            bool nearRoute = false;
            for (int d = 0; d < kDirs; ++d) {
                int nx, ny;
                if (neighbour(m, static_cast<int>(x), static_cast<int>(y), d, nx, ny) &&
                    m.plots[static_cast<size_t>(ny) * m.width + nx].band != kBandNone)
                    nearRoute = true;
            }
            if (!nearRoute) cases[1].push_back(boxAt(m, static_cast<int>(x), static_cast<int>(y), 0, 0, 8, 8));
        }
    MapIn line = blank(12, 8);
    for (int x = 2; x <= 9; ++x) setBand(line, x, 3, kBandRoad);
    for (size_t k = 0; k < 2; ++k) {
        LayoutOptions oc = o;
        oc.clearance = tableOf(m, cases[k]);
        RoadDecals r;
        CHECK_OK(layOut(m, n, oc, r));
        CHECK(sameDecals(base, r));
        CHECK(r.movedPlots.empty());
        CHECK_EQ(r.clearance.hit, 0u);
    }
    {
        Network nl;
        RoadDecals lb, lr;
        CHECK_OK(produce(line, o, nl, lb));
        LayoutOptions oc = o;
        oc.clearance = tableOf(line, {boxAt(line, 5, 3, 0.0f, 20.0f, 3.0f, 3.0f)});
        CHECK_OK(layOut(line, nl, oc, lr));
        CHECK(sameDecals(lb, lr));
        CHECK_EQ(lr.clearance.plots, 1u);
        CHECK_EQ(lr.clearance.hit, 0u);
    }
    // a city plot is left alone (the feed's mark); a spline style is not acted in
    MapIn city = line;
    city.plots[3 * 12 + 5].city = 1;
    const std::vector<FootprintIn> centre(1, boxAt(city, 5, 3, 0.0f, 0.0f, 5.0f, 4.0f));
    for (int k = 0; k < 2; ++k) {
        const MapIn& mm = k == 0 ? city : line;
        LayoutOptions plain = productStyle();
        if (k == 1) plain.style = Style::Spline;
        Network nn;
        RoadDecals a, b;
        CHECK_OK(produce(mm, plain, nn, a));
        LayoutOptions oc = plain;
        oc.clearance = tableOf(mm, centre);
        CHECK_OK(layOut(mm, nn, oc, b));
        CHECK(sameDecals(a, b));
        CHECK_EQ(k == 0 ? b.clearance.skippedCity : b.clearance.skippedStyle, 1u);
    }
}

C5R_TEST(clearance_city_models_never_move_and_are_not_entered)
{
    MapIn m = blank(12, 8);
    for (int x = 2; x <= 9; ++x) setBand(m, x, 3, kBandRoad);
    // city blocks alone on a road plot: no move (the feed has no city mark; city plots are left alone)
    FootprintIn blocks = boxAt(m, 5, 3, 0.0f, 0.0f, 6.0f, 6.0f);
    blocks.kind = kHullCity;
    {
        LayoutOptions o = productStyle();
        Network n;
        RoadDecals a, b;
        CHECK_OK(produce(m, o, n, a));
        o.clearance = tableOf(m, {blocks});
        CHECK_OK(layOut(m, n, o, b));
        CHECK(sameDecals(a, b));
        CHECK(b.movedPlots.empty() && b.clearance.plots == 0 && b.clearance.hit == 0);
    }
    // a farm building at the centre and city blocks filling the plot's upper half: the pass point moves down, away from
    // both; the strips come no nearer to the blocks than without the rule
    const FootprintIn farm = boxAt(m, 5, 3, 0.0f, 0.0f, 4.0f, 3.0f);
    FootprintIn upper = boxAt(m, 5, 3, 0.0f, 14.0f, 14.0f, 8.0f);
    upper.kind = kHullCity;
    const ClearCase c = runCase(m, {farm, upper}, farm.points);
    const float cityBefore = lineDistance(c.before, upper.points), cityAfter = lineDistance(c.after, upper.points);
    std::printf("  farm and city blocks: line to the farm %.2f -> %.2f, to the blocks %.2f -> %.2f, move (%.1f, %.1f)\n", c.distBefore,
                c.distAfter, cityBefore, cityAfter, c.after.moves.empty() ? 0.0f : c.after.moves[0],
                c.after.moves.empty() ? 0.0f : c.after.moves[1]);
    CHECK(c.distBefore < 0 && c.distAfter >= drawnHalfWidth(kBandRoad, productStyle()) + productStyle().clearanceMargin - 0.05f);
    CHECK(c.after.moves.size() == 2 && c.after.moves[1] < 0.0f);
    CHECK(cityAfter >= cityBefore - 1e-3f);
    // the same blocks below instead: the move goes up (a negative of the direction)
    FootprintIn lower = boxAt(m, 5, 3, 0.0f, -14.0f, 14.0f, 8.0f);
    lower.kind = kHullCity;
    const ClearCase d = runCase(m, {farm, lower}, farm.points);
    CHECK(d.after.moves.size() == 2 && d.after.moves[1] > 0.0f);
    // a table's kinds go into its hash (the same points as a model would be another table)
    Clearance t1, t2;
    FootprintIn asModel = upper;
    asModel.kind = kHullModel;
    CHECK_OK(buildClearance(12, 8, {farm, upper}, t1));
    CHECK_OK(buildClearance(12, 8, {farm, asModel}, t2));
    CHECK(t1.hash() != t2.hash() && t1.hullKind.size() == 2);
}

C5R_TEST(clearance_random_maps_clean_local_deterministic)
{
    // random maps with a model on many route plots (anywhere in the plot, any size up to a farm building's): every layout
    // clean (no crossings, no loose ends), only plots with a footprint on or beside them change, every moved plot's lines
    // inside its hexagon, the same bytes for every order of the footprints; most hit plots cleared
    uint32_t hit = 0, unresolved = 0, moved = 0;
    for (uint32_t seed = 1; seed <= 8; ++seed) {
        for (int conn = 0; conn < 2; ++conn) {
            MapIn m = randomMap(50, 34, seed * 31u, 24, 36);
            if (seed & 1) m.wrapX = true;
            LayoutOptions o = productStyle();
            if (conn) o.connect = Connect::All;
            uint32_t s = seed * 7919u;
            auto rnd = [&]() {
                s = s * 1664525u + 1013904223u;
                return (s >> 8) & 0xFFFFu;
            };
            std::vector<FootprintIn> fps;
            std::set<uint32_t> withHull;
            for (uint32_t i = 0; i < m.plots.size(); ++i) {
                if (m.plots[i].band == kBandNone || rnd() % 3) continue;
                const float dx = (rnd() % 400) / 10.0f - 20.0f, dy = (rnd() % 400) / 10.0f - 20.0f;
                fps.push_back(boxAt(m, static_cast<int>(i % m.width), static_cast<int>(i / m.width), dx, dy, 1.0f + (rnd() % 50) / 10.0f,
                                    1.0f + (rnd() % 50) / 10.0f));
                withHull.insert(i);
            }
            Network n;
            RoadDecals base;
            CHECK_OK(produce(m, o, n, base));
            LayoutOptions oc = o;
            oc.clearance = tableOf(m, fps);
            RoadDecals r;
            CHECK_OK(layOut(m, n, oc, r));
            const LineCheck lc = checkLines(m, r, 1.0f, &n);
            CHECK_EQ(lc.crossings, 0u);
            CHECK_EQ(lc.overshoots, 0u);
            // the changed plots: each has a footprint itself or a neighbour that has one
            RoadChange ch;
            CHECK_OK(roadChange(base, r, ch));
            for (uint32_t q : ch.plots) {
                bool besideHull = withHull.count(q) > 0;
                for (int d = 0; d < kDirs && !besideHull; ++d) {
                    int nx, ny;
                    if (neighbour(m, static_cast<int>(q % m.width), static_cast<int>(q / m.width), d, nx, ny))
                        besideHull = withHull.count(static_cast<uint32_t>(ny) * m.width + nx) > 0;
                }
                CHECK(besideHull);
                CHECK(std::binary_search(r.movedPlots.begin(), r.movedPlots.end(), q));
            }
            for (size_t k = 0; k < r.decals.size(); ++k) {
                const uint32_t q = r.owner[k];
                if (!std::binary_search(r.movedPlots.begin(), r.movedPlots.end(), q)) continue;
                float cx, cy;
                isoCentreOf(static_cast<int>(q % m.width), static_cast<int>(q / m.width), cx, cy);
                for (uint32_t j = r.lineStart[k]; j < r.lineStart[k + 1]; ++j)
                    if (!std::isnan(r.lines[2 * j])) {
                        // inside the hexagon: no farther than 32 (+ 0.05) past the centre towards any of the six edges
                        float out = -1e9f;
                        for (int d = 0; d < 6; ++d)
                            out = (std::max)(out, (r.lines[2 * j] - cx) * std::cos(d * 1.0471976f) +
                                                      (r.lines[2 * j + 1] - cy) * std::sin(d * 1.0471976f));
                        CHECK(out <= 32.05f);
                    }
            }
            // the same for the footprints in reverse order
            LayoutOptions orev = o;
            orev.clearance = tableOf(m, std::vector<FootprintIn>(fps.rbegin(), fps.rend()));
            RoadDecals rr;
            CHECK_OK(layOut(m, n, orev, rr));
            CHECK(sameDecals(r, rr));
            // the memo: the same bytes and stats again without a search; then one plot's footprint moved: only the plots that
            // see it are searched again, and the output is the one without the memo
            LayoutOptions om = oc;
            om.clearanceMemo = std::make_shared<ClearanceMemo>();
            RoadDecals m1, m2;
            CHECK_OK(layOut(m, n, om, m1));
            CHECK(sameDecals(r, m1) && m1.movedPlots == r.movedPlots && m1.moves == r.moves && m1.clearance.memoHits == 0);
            CHECK_OK(layOut(m, n, om, m2));
            CHECK(sameDecals(r, m2) && m2.movedPlots == r.movedPlots && m2.moves == r.moves);
            CHECK(m2.clearance.memoHits == m2.clearance.plots && m2.clearance.candidates == 0 && m2.clearance.hit == r.clearance.hit &&
                  m2.clearance.moved == r.clearance.moved && m2.clearance.unresolved == r.clearance.unresolved);
            if (!fps.empty()) {
                std::vector<FootprintIn> fps2 = fps;
                for (size_t k = 0; k + 1 < fps2[0].points.size(); k += 2) fps2[0].points[k] += 3.0f;
                LayoutOptions plain2 = o, memo2 = om;
                plain2.clearance = memo2.clearance = tableOf(m, fps2);
                RoadDecals p3, m3;
                CHECK_OK(layOut(m, n, plain2, p3));
                CHECK_OK(layOut(m, n, memo2, m3));
                CHECK(sameDecals(p3, m3) && p3.moves == m3.moves);
                CHECK(m3.clearance.memoHits + 7 >= m3.clearance.plots);   // at most the plot and its six neighbours searched
            }
            hit += r.clearance.hit;
            unresolved += r.clearance.unresolved;
            moved += r.clearance.moved;
        }
    }
    std::printf("  random maps: %u plots hit, %u moved, %u left within reach (the nearest kept)\n", hit, moved, unresolved);
    CHECK(hit > 100);
    CHECK(moved > 0);
    CHECK(unresolved * 4 < hit);
}

C5R_TEST(clearance_refusals)
{
    MapIn m = blank(12, 8);
    for (int x = 2; x <= 9; ++x) setBand(m, x, 3, kBandRoad);
    LayoutOptions o = productStyle();
    Network n;
    RoadDecals r;
    CHECK_OK(buildNetwork(m, n));
    // a table of another map
    MapIn other = blank(13, 8);
    o.clearance = tableOf(other, {boxAt(other, 5, 3, 0, 0, 3, 3)});
    CHECK(!layOut(m, n, o, r).ok());
    CHECK(r.empty());
    // a malformed table
    std::shared_ptr<Clearance> bad = std::make_shared<Clearance>(*tableOf(m, {boxAt(m, 5, 3, 0, 0, 3, 3)}));
    bad->points[1] = std::numeric_limits<float>::infinity();
    o.clearance = bad;
    CHECK(!layOut(m, n, o, r).ok());
    bad = std::make_shared<Clearance>(*tableOf(m, {boxAt(m, 5, 3, 0, 0, 3, 3)}));
    bad->hullStart.back() = 2;   // a hull of two points
    o.clearance = bad;
    CHECK(!layOut(m, n, o, r).ok());
    bad = std::make_shared<Clearance>(*tableOf(m, {boxAt(m, 5, 3, 0, 0, 3, 3)}));
    bad->hullKind[0] = 2;   // no such kind
    o.clearance = bad;
    CHECK(!layOut(m, n, o, r).ok());
    bad = std::make_shared<Clearance>(*tableOf(m, {boxAt(m, 5, 3, 0, 0, 3, 3)}));
    bad->hullKind.clear();   // a kind per hull missing
    o.clearance = bad;
    CHECK(!layOut(m, n, o, r).ok());
    o.clearance = std::make_shared<Clearance>();   // not made by buildClearance: no map
    CHECK(!layOut(m, n, o, r).ok());
    // the options' ranges
    o.clearance.reset();
    const float margins[2] = {-0.5f, 8.5f}, shifts[2] = {1.5f, 24.5f};
    for (int k = 0; k < 2; ++k) {
        LayoutOptions a = productStyle(), b = productStyle();
        a.clearanceMargin = margins[k];
        b.clearanceMaxShift = shifts[k];
        CHECK(!layOut(m, n, a, r).ok());
        CHECK(!layOut(m, n, b, r).ok());
    }
}

// ---- ticket 5169: a branch off a city connection drawn plain (fork #41's second report) ----

namespace {

// decal k's centre line (iso, the NaN pair left out)
std::vector<float> lineOf(const RoadDecals& r, size_t k)
{
    std::vector<float> p;
    for (uint32_t j = r.lineStart[k]; j < r.lineStart[k + 1]; ++j)
        if (!std::isnan(r.lines[2 * j])) {
            p.push_back(r.lines[2 * j]);
            p.push_back(r.lines[2 * j + 1]);
        }
    return p;
}

// the vertices' largest and smallest distance (iso) from decal k's own centre line. Ticket 5698: endZone > 0 leaves out
// the vertices whose nearest point on the line lies within endZone along it of a CLOSED end: an end where a vertex within
// one sample of it lies nearer the line than closedBelow (two lanes closed into one track there); closedBelow < 0: both
// ends count as closed.
void pieceSpread(const RoadDecals& r, size_t k, float& lo, float& hi, float endZone = 0.0f, float closedBelow = -1.0f)
{
    const std::vector<float> p = lineOf(r, k);
    const decal::Decal& d = r.decals[k];
    float total = 0;
    for (size_t i = 0; i + 3 < p.size(); i += 2) total += std::hypot(p[i + 2] - p[i], p[i + 3] - p[i + 1]);
    std::vector<float> dist, arc;
    lo = 1e9f;
    hi = 0;
    for (uint32_t v = d.firstVertex; v < d.firstVertex + d.vertexCount; ++v) {
        const float x = d.rect[0] + halfPos(r.vertices[v].px) * (d.rect[2] - d.rect[0]);
        const float y = (d.rect[1] + halfPos(r.vertices[v].py) * (d.rect[3] - d.rect[1])) * kIsoY;
        float best = 1e9f, bestArc = 0, acc = 0;
        for (size_t i = 0; i + 3 < p.size(); i += 2) {
            const float ax = p[i], ay = p[i + 1], bx = p[i + 2], by = p[i + 3];
            const float ex = bx - ax, ey = by - ay, l2 = ex * ex + ey * ey;
            const float t = l2 > 1e-12f ? (std::max)(0.0f, (std::min)(1.0f, ((x - ax) * ex + (y - ay) * ey) / l2)) : 0.0f;
            const float dx = x - (ax + ex * t), dy = y - (ay + ey * t);
            const float away = std::sqrt(dx * dx + dy * dy);
            if (away < best) {
                best = away;
                bestArc = acc + t * std::sqrt(l2);
            }
            acc += std::sqrt(l2);
        }
        dist.push_back(best);
        arc.push_back(bestArc);
    }
    bool closed[2] = {closedBelow < 0, closedBelow < 0};
    if (endZone > 0 && closedBelow >= 0)
        for (size_t v = 0; v < dist.size(); ++v) {
            if (dist[v] >= closedBelow) continue;
            if (arc[v] <= 1.0f) closed[0] = true;
            if (arc[v] >= total - 1.0f) closed[1] = true;
        }
    for (size_t v = 0; v < dist.size(); ++v) {
        if (endZone > 0 && ((closed[0] && arc[v] <= endZone) || (closed[1] && arc[v] >= total - endZone))) continue;
        lo = (std::min)(lo, dist[v]);
        hi = (std::max)(hi, dist[v]);
    }
}

// whether decal k (of a plot in connection band `trade`) is drawn in the connection look of `o` (wider, or two lanes)
// rather than in the plain band of its kind. Ticket 5698: two lanes close into one track over the last kLaneMergeHold +
// kLaneMergeLength of an end on a seam with a one-strip neighbour (as at a river bank), so with lanes the test reads the
// piece away from its closed ends (the vertices more than that and half a sample along it from an end where the lanes
// meet on the line, pieceSpread), and over all of it as before when no vertex is left. Reading only some of the vertices
// can only raise lo: a piece in the look stays in it, and a one-strip piece (both ends "closed") keeps its centre row in
// the middle or is read whole. (The first form, 14:5x, skipped both ends and only on pieces longer than 34: a short
// two-lane turn narrowed into a road-band city, 5244's map P of railroads in connection_rungs_drawn_plain at looks 4-6,
// then read plain; 2026-12-17 16:2x, impl-5698b.)
bool inConnectionLook(const RoadDecals& r, size_t k, Band trade, const LayoutOptions& o)
{
    float lo, hi;
    pieceSpread(r, k, lo, hi);
    const float w = drawnHalfWidth(trade, o), plain = bandLook(trade == kBandRoadTrade ? kBandRoad : kBandRail).halfWidth;
    if (drawnLanes(trade, o)) {
        const float limit = 0.5f * (drawnLaneCentre(trade, o) - drawnLaneHalf(trade, o)) * w;   // 5853: the look's gap
        float midLo, midHi;
        pieceSpread(r, k, midLo, midHi, kLaneMergeHold + kLaneMergeLength + 0.5f, limit);
        if (midLo < 1e8f) lo = midLo;
        return lo > limit;
    }
    return hi > 0.5f * (w + plain);
}

struct Pt2 {
    float x, y;
};

Pt2 edgeMiddle(const MapIn& m, int x, int y, int d)
{
    int nx, ny;
    neighbour(m, x, y, d, nx, ny);
    float ax, ay, bx, by;
    plotCentre(x, y, ax, ay);
    plotCentre(nx, ny, bx, by);
    return Pt2{(ax + bx) / 2, (ay + by) / 2 * kIsoY};
}

// The rule of ticket 5169 on every decal of every connection plot of m under o: a piece that ends on an edge along the
// connection (to a connection plot or a city) is in the look, a piece that ends only on edges leaving it (a branch) is
// plain; a stub, and every piece of a connection plot with no edge along the connection, in the look. A connection plot
// with two edges along the connection has a piece joining two of them (the through-line follows the connection).
// Returns the count of pieces found plain; *bad the pieces against the rule.
int checkBranchRule(const MapIn& m, const Network& n, const LayoutOptions& o, const RoadDecals& r, int* bad, const char* what)
{
    int plain = 0;
    *bad = 0;
    std::vector<uint8_t> joined(m.plots.size(), 0);
    for (size_t k = 0; k < r.decals.size(); ++k) {
        const uint32_t i = r.owner[k];
        const Band band = static_cast<Band>(m.plots[i].band);
        if (band != kBandRoadTrade && band != kBandRailTrade) continue;
        const int x = static_cast<int>(i % m.width), y = static_cast<int>(i / m.width);
        const std::vector<float> p = lineOf(r, k);
        uint8_t dirs = 0, ce = 0;
        for (int d = 0; d < kDirs; ++d) {
            if (!(n.edges[i] & (1u << d))) continue;
            int nx, ny;
            neighbour(m, x, y, d, nx, ny);
            const PlotIn& q = m.plots[static_cast<size_t>(ny) * m.width + nx];
            // ticket 5192: a city ends a connection, a fort or citadel (a hub too) does not
            if (q.band == kBandRoadTrade || q.band == kBandRailTrade || q.city == kHubCity) ce = static_cast<uint8_t>(ce | (1u << d));
            const Pt2 mid = edgeMiddle(m, x, y, d);
            const size_t e = p.size() - 2;
            if ((std::fabs(p[0] - mid.x) < 0.5f && std::fabs(p[1] - mid.y) < 0.5f) ||
                (std::fabs(p[e] - mid.x) < 0.5f && std::fabs(p[e + 1] - mid.y) < 0.5f))
                dirs = static_cast<uint8_t>(dirs | (1u << d));
        }
        int along = 0;
        for (int d = 0; d < kDirs; ++d) along += ((dirs & ce) >> d) & 1;
        if (along >= 2) joined[i] = 1;
        const bool want = !ce || !dirs || (dirs & ce);
        const bool got = inConnectionLook(r, k, band, o);
        if (!got) ++plain;
        if (want != got) {
            ++*bad;
            std::printf("  %s: plot (%d,%d) piece %zu (edges 0x%02x, along the connection 0x%02x) drawn %s, want %s\n", what, x,
                        y, k, dirs, ce, got ? "in the look" : "plain", want ? "in the look" : "plain");
        }
    }
    for (uint32_t i = 0; i < m.plots.size(); ++i) {
        const Band band = static_cast<Band>(m.plots[i].band);
        if ((band != kBandRoadTrade && band != kBandRailTrade) || m.plots[i].city) continue;
        int nce = 0;
        for (int d = 0; d < kDirs; ++d) {
            int nx, ny;
            if (!(n.edges[i] & (1u << d))) continue;
            neighbour(m, static_cast<int>(i % m.width), static_cast<int>(i / m.width), d, nx, ny);
            const PlotIn& q = m.plots[static_cast<size_t>(ny) * m.width + nx];
            nce += (q.band == kBandRoadTrade || q.band == kBandRailTrade || q.city == kHubCity) ? 1 : 0;
        }
        if (nce >= 2 && !joined[i]) {
            ++*bad;
            std::printf("  %s: plot (%u,%u) has %d edges along the connection and no piece joining two\n", what, i % m.width,
                        i / m.width, nce);
        }
    }
    return plain;
}

// walk `steps` plots from (x, y) in direction d, setting each to band b; the last plot in (x, y)
void walkBand(MapIn& m, int& x, int& y, int d, int steps, Band b)
{
    for (int s = 0; s < steps; ++s) {
        int nx, ny;
        neighbour(m, x, y, d, nx, ny);
        x = nx;
        y = ny;
        setBand(m, x, y, b);
    }
}

// the look of RoadConnectionLook / RailConnectionLook value v (server/src/extras/srv_extra_roads.cpp ConnectionLookOf)
void lookOf(int v, float& w, bool& lanes)
{
    const float kW[7] = {1.0f, 1.25f, 1.5f, 1.75f, 1.0f, 1.5f, 1.75f};
    w = kW[v];
    lanes = v >= 4;
}
// the same for kind `kind` of `o`, with the lanes' shape: 0..6 as above (0807's lanes), ticket 5853's 7 two lanes as wide
// as 5's with 4's gap (width 1.4, lane half 3/7 and centre 4/7 of the drawn half width)
void lookOf(int v, LayoutOptions& o, int kind)
{
    if (v == 7) {
        o.connectionWidth[kind] = 1.4f;
        o.connectionLanes[kind] = true;
        o.connectionLaneHalf[kind] = 3.0f / 7.0f;
        o.connectionLaneCentre[kind] = 4.0f / 7.0f;
        return;
    }
    lookOf(v, o.connectionWidth[kind], o.connectionLanes[kind]);
    o.connectionLaneHalf[kind] = kLaneHalf;
    o.connectionLaneCentre[kind] = kLaneCentre;
}

}  // namespace

C5R_TEST(connection_branch_drawn_plain)
{
    // fork #41 (2026-12-03, Tidy, a two-lane road connection): a branch that is not part of the connection was drawn in the
    // connection's look up to the middle of its first edge, as the plot it leaves. Maps, for each kind (the connection a
    // road, then a railroad):
    //   A: a straight connection on row 4 (2..9) and a plain branch of three plots off (5,4) towards the north-east;
    //   B: a connection turning at (5,4) (from the west, on to the south-east) and a plain road going straight on east:
    //      before, the through-line took the straight pair (west, east) and the branch's half was drawn in the look;
    //   C: a connection ending at (5,4) where a plain road crosses it (north-west and south-east);
    //   D: a connection into a city at (8,4) with a plain branch off (6,4); E: a lone connection plot between plain ones
    //      (no edge along the connection: drawn in the look as before).
    for (int kind = 0; kind < 2; ++kind) {
        const Band trade = kind ? kBandRailTrade : kBandRoadTrade, plain = kind ? kBandRail : kBandRoad;
        std::vector<MapIn> maps;
        std::vector<int> wantPlain;   // the plain pieces each map must have at a look other than the default
        {
            MapIn m = blank(14, 12);
            for (int x = 2; x <= 9; ++x) setBand(m, x, 4, trade);
            int x = 5, y = 4;
            walkBand(m, x, y, 1, 3, plain);
            maps.push_back(m);
            wantPlain.push_back(1);
        }
        {
            MapIn m = blank(14, 12);
            for (int x = 2; x <= 5; ++x) setBand(m, x, 4, trade);
            int x = 5, y = 4;
            walkBand(m, x, y, 5, 3, trade);
            x = 5;
            y = 4;
            walkBand(m, x, y, 0, 3, plain);
            maps.push_back(m);
            wantPlain.push_back(1);
        }
        {
            MapIn m = blank(14, 12);
            for (int x = 2; x <= 5; ++x) setBand(m, x, 4, trade);
            int x = 5, y = 4;
            walkBand(m, x, y, 2, 3, plain);
            x = 5;
            y = 4;
            walkBand(m, x, y, 5, 3, plain);
            maps.push_back(m);
            wantPlain.push_back(1);   // the plain through-line north-west / south-east across (5,4)
        }
        {
            MapIn m = blank(14, 12);
            for (int x = 2; x <= 7; ++x) setBand(m, x, 4, trade);
            setBand(m, 8, 4, plain);
            m.plots[4 * 14 + 8].city = 1;
            int x = 6, y = 4;
            walkBand(m, x, y, 2, 2, plain);
            maps.push_back(m);
            wantPlain.push_back(1);
        }
        {
            MapIn m = blank(14, 12);
            for (int x = 2; x <= 8; ++x) setBand(m, x, 4, x == 5 ? trade : plain);
            maps.push_back(m);
            wantPlain.push_back(0);
        }
        for (size_t mi = 0; mi < maps.size(); ++mi) {
            const MapIn& m = maps[mi];
            Network n;
            CHECK_OK(buildNetwork(m, n));
            for (int v = 1; v <= 6; ++v) {
                LayoutOptions o = variantE();
                lookOf(v, o.connectionWidth[kind], o.connectionLanes[kind]);
                RoadDecals r;
                CHECK_OK(layOut(m, n, o, r));
                char what[64];
                std::snprintf(what, sizeof(what), "kind %d map %c look %d", kind, static_cast<char>('A' + mi), v);
                int bad = 0;
                const int plainPieces = checkBranchRule(m, n, o, r, &bad, what);
                CHECK_EQ(bad, 0);
                if (plainPieces != wantPlain[mi])
                    std::printf("  %s: %d plain pieces on connection plots, want %d\n", what, plainPieces, wantPlain[mi]);
                CHECK_EQ(plainPieces, wantPlain[mi]);
                // the other kind's look changes nothing here: the plots of the other kind are not on a connection
                LayoutOptions other = variantE();
                lookOf(v, other.connectionWidth[1 - kind], other.connectionLanes[1 - kind]);
                RoadDecals r0, r1;
                CHECK_OK(layOut(m, n, variantE(), r0));
                CHECK_OK(layOut(m, n, other, r1));
                CHECK(sameDecals(r0, r1));
            }
        }
    }
}

C5R_TEST(connection_branch_bridge_deck_plain)
{
    // ticket 5169: map B above (a road connection turning at (5,4), a plain road straight on east): a bridge over the
    // branch's edge (5,4)-(6,4) keeps the plain deck (both its halves are drawn plain), one over the connection's edge
    // (4,4)-(5,4) is as wide as the look (0807's rule)
    MapIn m = blank(14, 12);
    for (int x = 2; x <= 5; ++x) setBand(m, x, 4, kBandRoadTrade);
    int x = 5, y = 4;
    walkBand(m, x, y, 5, 3, kBandRoadTrade);
    x = 5;
    y = 4;
    walkBand(m, x, y, 0, 3, kBandRoad);
    Network n;
    CHECK_OK(buildNetwork(m, n));
    LayoutOptions wide = variantE();
    wide.connectionWidth[0] = 1.75f;
    const float ox = 100.0f, oy = 250.0f;
    const std::vector<uint8_t> vb = bridgeMesh(35.0f, 0.0f, 0.0f, 20);
    BridgeFit f;
    CHECK_OK(fitBridgeMesh(vb.data(), vb.size(), 20, f));
    for (int west = 4; west <= 5; ++west) {
        float sx, sy;
        plotCentre(west, 4, sx, sy);
        float rows[16];
        identityAt(rows, sx + 32.0f - ox + 2.0f, sy * kIsoY - oy - 2.2f);
        const BridgePlacement p = placeBridge(m, n, wide, rows, f, ox, oy);
        CHECK(p.action == BridgeAction::Move);
        const float want = west == 4 ? 1.75f : 1.0f;
        if (std::fabs(p.deckScale - want) > 1e-5f)
            std::printf("  bridge over (%d,4)-(%d,4): deck scale %.3f, want %.3f\n", west, west + 1, p.deckScale, want);
        CHECK(std::fabs(p.deckScale - want) < 1e-5f);
    }
}

// ---- ticket 5173: a road next to a city is drawn joined to it (fork #44) ----

namespace {

// The checks of 5173 on one network: every route plot next to a city has its edge to the city (the spoke), the network
// keeps the ring rule (no empty face), every route plot with a route neighbour is joined, and each connected group of
// route plots stays connected. Prints the first failures; returns the number of plots next to a city without a spoke.
int citySpokeFailures(const MapIn& m, const Network& n, const char* what)
{
    int missing = 0, printed = 0;
    const int W = static_cast<int>(m.width), H = static_cast<int>(m.height);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const size_t i = static_cast<size_t>(y) * W + x;
            if (m.plots[i].band == kBandNone) continue;
            bool anyRouteNb = false;
            for (int d = 0; d < 6; ++d) {
                int qx, qy;
                if (!neighbour(m, x, y, d, qx, qy)) continue;
                const PlotIn& q = m.plots[static_cast<size_t>(qy) * W + qx];
                if (q.band == kBandNone) continue;
                anyRouteNb = true;
                if (!q.city || m.plots[i].city) continue;
                if (!(n.edges[i] & (1u << d))) {
                    ++missing;
                    if (printed++ < 4)
                        std::printf("  %s: plot (%d,%d) next to the city (%d,%d) has no spoke (edges 0x%02X)\n", what, x, y, qx, qy,
                                    n.edges[i]);
                }
            }
            if (anyRouteNb && !n.edges[i]) std::printf("  %s: plot (%d,%d) has route neighbours and no edge\n", what, x, y);
            CHECK(!anyRouteNb || n.edges[i]);
        }
    std::vector<uint32_t> where;
    const uint32_t empty = countEmptyFaces(m, n, &where);
    if (empty) std::printf("  %s: %u empty faces (first at plot %u)\n", what, empty, where.empty() ? 0u : where[0]);
    CHECK_EQ(empty, 0u);
    // connectivity: the drawn network joins every pair of route plots that the candidate graph joins
    std::vector<int> compAll(m.plots.size(), -1), compNet(m.plots.size(), -1);
    for (int pass = 0; pass < 2; ++pass) {
        std::vector<int>& comp = pass == 0 ? compAll : compNet;
        int next = 0;
        for (size_t s = 0; s < m.plots.size(); ++s) {
            if (m.plots[s].band == kBandNone || comp[s] >= 0) continue;
            std::vector<size_t> stack(1, s);
            comp[s] = next;
            while (!stack.empty()) {
                const size_t i = stack.back();
                stack.pop_back();
                const int x = static_cast<int>(i % W), y = static_cast<int>(i / W);
                for (int d = 0; d < 6; ++d) {
                    int qx, qy;
                    if (!neighbour(m, x, y, d, qx, qy)) continue;
                    const size_t j = static_cast<size_t>(qy) * W + qx;
                    if (m.plots[j].band == kBandNone || comp[j] >= 0) continue;
                    if (pass == 1 && !(n.edges[i] & (1u << d))) continue;
                    comp[j] = next;
                    stack.push_back(j);
                }
            }
            ++next;
        }
    }
    std::vector<int> netOf(m.plots.size(), -1);   // per candidate component, the network component it maps to
    bool connected = true;
    for (size_t i = 0; i < m.plots.size(); ++i) {
        if (compAll[i] < 0) continue;
        int& want = netOf[static_cast<size_t>(compAll[i])];
        if (want < 0) want = compNet[i];
        else connected = connected && want == compNet[i];
    }
    if (!connected) std::printf("  %s: a group of route plots is split\n", what);
    CHECK(connected);
    CHECK_EQ(missing, 0);
    return missing;
}

void ringAt(MapIn& m, int cx, int cy, int r, Band b)
{
    for (int y = 0; y < static_cast<int>(m.height); ++y)
        for (int x = 0; x < static_cast<int>(m.width); ++x)
            if (hexDist(cx, cy, x, y) == r) setBand(m, x, y, b);
}

// a straight road of `len` plots from (x, y) in direction d (the start included)
void lineFrom(MapIn& m, int x, int y, int d, int len, Band b)
{
    for (int k = 0; k < len; ++k) {
        setBand(m, x, y, b);
        int nx, ny;
        if (!neighbour(m, x, y, d, nx, ny)) return;
        x = nx;
        y = ny;
    }
}

// The 5173 maps: a city at (8,8) on an 18 x 18 map with roads built around it for mobility.
//   0 ring: the six plots next to the city;  1 disc: every plot within 2 (rings 1 and 2);  2 spokes out: the disc and a
//   straight road out of it in each of the six directions;  3 tangent: the city on a west-east road and a second
//   straight road passing along its north side through two of its neighbours;  4 half ring: three neighbours on the
//   north side and a road through them west to east one row up;  5 rail ring: a railroad ring 1 and road ring 2 around a
//   road city;  6 ring and road: ring 1 and a long road along ring 2's north edge.
MapIn cityMap(int k)
{
    MapIn m = blank(18, 18);
    const int cx = 8, cy = 8;
    setBand(m, cx, cy, kBandRoad);
    switch (k) {
    case 0: ringAt(m, cx, cy, 1, kBandRoad); break;
    case 1: disc(m, cx, cy, 2, kBandRoad); break;
    case 2:
        disc(m, cx, cy, 2, kBandRoad);
        for (int d = 0; d < 6; ++d) {
            int x = cx, y = cy;
            for (int s = 0; s < 2; ++s) {
                int nx, ny;
                neighbour(m, x, y, d, nx, ny);
                x = nx;
                y = ny;
            }
            lineFrom(m, x, y, d, 4, kBandRoad);
        }
        break;
    case 3: {
        lineFrom(m, 1, cy, 0, 16, kBandRoad);   // west to east through the city
        int nx, ny;
        neighbour(m, cx, cy, 2, nx, ny);         // the city's north-west neighbour, then east along that row
        lineFrom(m, 1, ny, 0, 16, kBandRoad);
        break;
    }
    case 4: {
        for (int d = 1; d <= 2; ++d) {
            int nx, ny;
            neighbour(m, cx, cy, d, nx, ny);
            setBand(m, nx, ny, kBandRoad);
        }
        int nx, ny;
        neighbour(m, cx, cy, 2, nx, ny);
        lineFrom(m, 1, ny - 1, 0, 16, kBandRoad);
        lineFrom(m, 1, ny, 0, 3, kBandRoad);
        break;
    }
    case 5:
        ringAt(m, cx, cy, 1, kBandRail);
        ringAt(m, cx, cy, 2, kBandRoad);
        break;
    case 6:
        ringAt(m, cx, cy, 1, kBandRoad);
        lineFrom(m, 1, cy - 2, 0, 16, kBandRoad);
        break;
    }
    m.plots[static_cast<size_t>(cy) * m.width + cx].city = 1;
    return m;
}

const char* const kCityMapNames[7] = {"ring", "disc", "spokes out", "tangent", "half ring", "rail ring", "ring and road"};

}  // namespace

C5R_TEST(city_neighbours_join_the_city)
{
    // Tidy (RoadLayout 1): every road plot next to a city is drawn joined to it, the ring rule kept (no ring around a
    // plot that has a route, so the links between two neighbours of the city give way to their spokes)
    for (int k = 0; k < 7; ++k) {
        const MapIn m = cityMap(k);
        Network n;
        CHECK_OK(buildNetwork(m, n));
        char what[64];
        std::snprintf(what, sizeof(what), "tidy %s", kCityMapNames[k]);
        citySpokeFailures(m, n, what);
        CHECK_EQ(n.edges[8 * 18 + 8], 0x3F & n.edges[8 * 18 + 8]);
        // the city plot has a spoke to every route neighbour
        uint8_t want = 0;
        for (int d = 0; d < 6; ++d) {
            int qx, qy;
            if (neighbour(m, 8, 8, d, qx, qy) && m.plots[static_cast<size_t>(qy) * 18 + qx].band != kBandNone)
                want = static_cast<uint8_t>(want | (1u << d));
        }
        if (n.edges[8 * 18 + 8] != want)
            std::printf("  tidy %s: city edges 0x%02X, want 0x%02X\n", kCityMapNames[k], n.edges[8 * 18 + 8], want);
        CHECK_EQ(n.edges[8 * 18 + 8], want);
        // all connections (RoadLayout 2) keeps every candidate: the spokes were always there
        Network all;
        CHECK_OK(buildNetwork(m, all, Connect::All));
        CHECK_EQ(all.edges[8 * 18 + 8], want);
        // the disc is filled: the drawn network is a spanning tree (as filled_disc_is_a_tree)
        if (k == 1) {
            int routes = 0;
            for (const PlotIn& p : m.plots) routes += p.band != kBandNone;
            CHECK_EQ(edgeCount(n), routes - 1);
        }
        // every style lays it out
        for (const Style s : kStyles) {
            LayoutOptions o;
            o.style = s;
            RoadDecals out;
            CHECK_OK(layOut(m, n, o, out));
            CHECK(!out.decals.empty());
        }
        // the connection looks and RoadConnectionAnyOwner: the same plots in the connection bands (a city connection, or
        // plain plots the feed marked under RoadConnectionAnyOwner, which RoadMapFromTable turns into these bands) keep
        // every edge of the network (the rank reads the kind, road or railroad, not the band), and every look 1-6 lays it
        // out. Ticket 5759: what the connection adds are only edges the ring rule left out (connection plots that ended
        // beside the connection; its own cases check where)
        MapIn conn = m;
        for (PlotIn& p : conn.plots)
            p.band = p.band == kBandRoad ? kBandRoadTrade : p.band == kBandRail ? kBandRailTrade : p.band;
        Network nc;
        CHECK_OK(buildNetwork(conn, nc));
        for (size_t i = 0; i < n.edges.size(); ++i) CHECK((n.edges[i] & ~nc.edges[i]) == 0);
        CHECK_EQ(static_cast<uint32_t>(edgeCount(nc)), static_cast<uint32_t>(edgeCount(n)) + nc.reopened);
        for (int look = 1; look <= 6; ++look) {
            static const float kW[7] = {1.0f, 1.25f, 1.5f, 1.75f, 1.0f, 1.5f, 1.75f};
            LayoutOptions o;
            o.style = Style::Line;
            o.connectionWidth[0] = o.connectionWidth[1] = kW[look];
            o.connectionLanes[0] = o.connectionLanes[1] = look >= 4;
            RoadDecals out;
            CHECK_OK(layOut(conn, nc, o, out));
            CHECK(!out.decals.empty());
        }
    }
    // without the city mark the same plots are an ordinary flower: the rule of 5173 does not act (a route plot in the middle)
    MapIn plain = cityMap(1);
    plain.plots[8 * 18 + 8].city = 0;
    Network np;
    CHECK_OK(buildNetwork(plain, np));
    CHECK_EQ(countEmptyFaces(plain, np), 0u);
    // the random maps (six cities each): every neighbour of a city joined, no empty face, nothing split
    for (uint32_t seed = 1; seed <= 12; ++seed) {
        MapIn m = randomMap(60, 40, seed * 7919u, 30, 40);
        m.wrapX = (seed & 1) != 0;
        Network n;
        CHECK_OK(buildNetwork(m, n));
        char what[64];
        std::snprintf(what, sizeof(what), "random map %u", seed);
        citySpokeFailures(m, n, what);
    }
}

// ---- ticket 5236 (fork #54): RoadClearance's bent roads meet their neighbours on the hex seams ----
namespace {

// One end of a drawn piece on a hex edge: the point, the direction into its own plot over the strip's first subStep (as
// strip() cuts the strip's end square to it), the plot.
struct SeamEnd {
    float x, y, dx, dy;
    uint32_t plot;
};

void seamEnds(const MapIn& m, const RoadDecals& r, float subStep, std::vector<SeamEnd>& out)
{
    out.clear();
    for (size_t k = 0; k + 1 < r.lineStart.size(); ++k) {
        std::vector<std::pair<float, float>> pts;
        auto flush = [&]() {
            if (pts.size() >= 2) {
                float cx, cy;
                isoCentreOf(static_cast<int>(r.owner[k] % m.width), static_cast<int>(r.owner[k] / m.width), cx, cy);
                for (int side = 0; side < 2; ++side) {
                    std::vector<std::pair<float, float>> q = pts;
                    if (side) std::reverse(q.begin(), q.end());
                    if (std::hypot(q[0].first - cx, q[0].second - cy) <= 23.0f) continue;   // a pass point or a stub's end
                    float left = subStep, px = q.back().first, py = q.back().second;
                    for (size_t i = 1; i < q.size(); ++i) {
                        const float l = std::hypot(q[i].first - q[i - 1].first, q[i].second - q[i - 1].second);
                        if (l >= left && l > 0) {
                            px = q[i - 1].first + (q[i].first - q[i - 1].first) * (left / l);
                            py = q[i - 1].second + (q[i].second - q[i - 1].second) * (left / l);
                            break;
                        }
                        left -= l;
                    }
                    const float l = std::hypot(px - q[0].first, py - q[0].second);
                    out.push_back(SeamEnd{q[0].first, q[0].second, (px - q[0].first) / l, (py - q[0].second) / l, r.owner[k]});
                }
            }
            pts.clear();
        };
        for (uint32_t j = r.lineStart[k]; j < r.lineStart[k + 1]; ++j) {
            if (std::isnan(r.lines[2 * j])) flush();
            else pts.push_back(std::make_pair(r.lines[2 * j], r.lines[2 * j + 1]));
        }
        flush();
    }
}

struct SeamCheck {
    uint32_t seams = 0, movedSeams = 0, unmet = 0;
    float worstDeg = 0, worstLane = 0, worstEdge = 0;   // over the seams with a moved side
};

// Every seam (two ends of different plots within 0.5) with a moved plot on one side: the angle between the two ends'
// directions, and the jump of the strips' outer edges and of the two lanes' centres there (hw: the drawn half width).
SeamCheck checkSeams(const MapIn& m, const RoadDecals& r, float subStep, float hw)
{
    std::vector<SeamEnd> e;
    seamEnds(m, r, subStep, e);
    SeamCheck sc;
    std::vector<bool> used(e.size(), false);
    for (size_t i = 0; i < e.size(); ++i) {
        if (used[i]) continue;
        size_t j = e.size();
        for (size_t k = i + 1; k < e.size() && j == e.size(); ++k)
            if (!used[k] && e[k].plot != e[i].plot && std::hypot(e[k].x - e[i].x, e[k].y - e[i].y) <= 0.5f) j = k;
        if (j == e.size()) continue;
        used[i] = used[j] = true;
        ++sc.seams;
        const bool moved = std::binary_search(r.movedPlots.begin(), r.movedPlots.end(), e[i].plot) ||
                           std::binary_search(r.movedPlots.begin(), r.movedPlots.end(), e[j].plot);
        if (!moved) continue;
        ++sc.movedSeams;
        const float dot = -(e[i].dx * e[j].dx + e[i].dy * e[j].dy);
        const float deg = std::acos((std::max)(-1.0f, (std::min)(1.0f, dot))) * 57.29578f;
        // the strips' end rows: the end point +- the normal x (half width, lane centre); i's left meets j's right
        const float s = 2.0f * std::sin(deg / 2 / 57.29578f);
        sc.worstDeg = (std::max)(sc.worstDeg, deg);
        sc.worstEdge = (std::max)(sc.worstEdge, s * hw);
        sc.worstLane = (std::max)(sc.worstLane, s * kLaneCentre * hw);
        if (deg > 0.5f) ++sc.unmet;
    }
    return sc;
}

}  // namespace

C5R_TEST(clearance_bent_roads_meet_on_the_seams)
{
    // fork #54 (2026-12-05, RoadClearance with the two-lane connection look): a road the rule bends around a model kept its
    // edge middles, but its straight legs left them at the new angle, while the neighbours' legs kept the old one; the strips
    // are cut square to each leg, so at the seam the two ends turned against each other (the lanes jumped sideways). Now
    // every end of a moved plot leaves its edge's middle along the line its neighbour arrives on. Maps: a straight
    // connection and one with a 60 degree turn at the model's plot; road and railroad connections; one strip and two lanes
    // at 1.75x; tidy and all connections. Each: the plot moved, both seams of it met (within 0.5 degree), the other plots'
    // decals byte for byte as without the rule.
    const Band kinds[2] = {kBandRoadTrade, kBandRailTrade};
    for (int bent = 0; bent < 2; ++bent)
        for (int k = 0; k < 2; ++k)
            for (int lanes = 0; lanes < 2; ++lanes)
                for (int conn = 0; conn < 2; ++conn) {
                    MapIn m = blank(14, 10);
                    int x = 1, y = 4;
                    setBand(m, x, y, kinds[k]);
                    walkBand(m, x, y, 0, 4, kinds[k]);   // to (5, 4), the model's plot
                    walkBand(m, x, y, bent ? 1 : 0, 4, kinds[k]);
                    LayoutOptions o = productStyle();
                    if (conn) o.connect = Connect::All;
                    o.connectionWidth[0] = o.connectionWidth[1] = 1.75f;
                    o.connectionLanes[0] = o.connectionLanes[1] = lanes != 0;
                    Network n;
                    RoadDecals before, after;
                    CHECK_OK(produce(m, o, n, before));
                    o.clearance = tableOf(m, {boxAt(m, 5, 4, -3.0f, 2.0f, 5.0f, 4.0f)});
                    CHECK_OK(layOut(m, n, o, after));
                    CHECK(after.movedPlots == std::vector<uint32_t>(1, 4 * 14 + 5));
                    CHECK(sameExcept(before, after, {4 * 14 + 5}));
                    const float hw = drawnHalfWidth(kinds[k], o);
                    const SeamCheck sb = checkSeams(m, before, o.subStep, hw);
                    const SeamCheck sc = checkSeams(m, after, o.subStep, hw);
                    std::printf("  %s %s %s %s: seams %u, at the moved plot %u, unmet %u, worst %.2f deg (outer edge %.2f, lane "
                                "centre %.2f iso samples)\n", bent ? "bent" : "straight", k ? "railroad" : "road",
                                lanes ? "two lanes" : "one strip", conn ? "all" : "tidy", sc.seams, sc.movedSeams, sc.unmet,
                                sc.worstDeg, sc.worstEdge, sc.worstLane);
                    CHECK_EQ(sb.movedSeams, 0u);
                    CHECK_EQ(sc.movedSeams, 2u);
                    CHECK_EQ(sc.unmet, 0u);
                    CHECK(sc.worstLane < 0.1f);
                    const LineCheck lc = checkLines(m, after, 1.0f, &n);
                    CHECK_EQ(lc.crossings, 0u);
                    CHECK_EQ(lc.overshoots, 0u);
                }
    // random maps (as clearance_random_maps_clean_local_deterministic, jitter 0, so an edge's line joins the plots'
    // centres): every end of a moved plot's piece on an edge leaves along that line (within 0.5 degree). On main this found
    // 6,104 of 6,261 such ends off the line; with the leads alone 227 were left, all branches merging into a through-line
    // whose moved hub lay so near an edge that the merge ran off the line's end onto the seam (now capped at half the way)
    uint32_t ends = 0, off = 0;
    float worst = 0;
    for (uint32_t seed = 1; seed <= 8; ++seed)
        for (int conn = 0; conn < 2; ++conn) {
            MapIn m = randomMap(50, 34, seed * 31u, 24, 36);
            if (seed & 1) m.wrapX = true;
            LayoutOptions o = productStyle();
            if (conn) o.connect = Connect::All;
            uint32_t s = seed * 7919u;
            auto rnd = [&]() {
                s = s * 1664525u + 1013904223u;
                return (s >> 8) & 0xFFFFu;
            };
            std::vector<FootprintIn> fps;
            for (uint32_t i = 0; i < m.plots.size(); ++i) {
                if (m.plots[i].band == kBandNone || rnd() % 3) continue;
                const float dx = (rnd() % 400) / 10.0f - 20.0f, dy = (rnd() % 400) / 10.0f - 20.0f;
                fps.push_back(boxAt(m, static_cast<int>(i % m.width), static_cast<int>(i / m.width), dx, dy, 1.0f + (rnd() % 50) / 10.0f,
                                    1.0f + (rnd() % 50) / 10.0f));
            }
            Network n;
            CHECK_OK(buildNetwork(m, n, o.connect));
            o.clearance = tableOf(m, fps);
            RoadDecals r;
            CHECK_OK(layOut(m, n, o, r));
            std::vector<SeamEnd> e;
            seamEnds(m, r, o.subStep, e);
            // a seam end has another plot's end within 0.5 (a branch's end merging into its own plot's through-line far
            // from the centre is no seam end); across a wrapped map's seam a period away
            std::vector<size_t> byX(e.size());
            for (size_t i = 0; i < e.size(); ++i) byX[i] = i;
            std::sort(byX.begin(), byX.end(), [&](size_t a, size_t b) { return e[a].x < e[b].x; });
            auto partnered = [&](size_t i) {
                const float period = 64.0f * static_cast<float>(m.width);
                for (int w = m.wrapX ? -1 : 0; w <= (m.wrapX ? 1 : 0); ++w) {
                    const float qx = e[i].x + w * period;
                    auto lo = std::lower_bound(byX.begin(), byX.end(), qx - 0.5f, [&](size_t a, float v) { return e[a].x < v; });
                    for (auto it = lo; it != byX.end() && e[*it].x <= qx + 0.5f; ++it)
                        if (e[*it].plot != e[i].plot && std::hypot(e[*it].x - qx, e[*it].y - e[i].y) <= 0.5f) return true;
                }
                return false;
            };
            for (size_t i = 0; i < e.size(); ++i) {
                const SeamEnd& se = e[i];
                if (!std::binary_search(r.movedPlots.begin(), r.movedPlots.end(), se.plot) || !partnered(i)) continue;
                float cx, cy;
                isoCentreOf(static_cast<int>(se.plot % m.width), static_cast<int>(se.plot / m.width), cx, cy);
                // the edge's line runs from its middle through the plot's centre (jitter 0)
                const float lx = cx - se.x, ly = cy - se.y, l = std::hypot(lx, ly);
                const float deg = std::acos((std::max)(-1.0f, (std::min)(1.0f, (se.dx * lx + se.dy * ly) / l))) * 57.29578f;
                ++ends;
                worst = (std::max)(worst, deg);
                if (deg > 0.5f) {
                    if (off < 5)
                        std::printf("  seed %u %s: plot (%u,%u) leaves an edge %.2f deg off its line\n", seed, conn ? "all" : "tidy",
                                    se.plot % m.width, se.plot / m.width, deg);
                    ++off;
                }
            }
        }
    std::printf("  random maps: %u seam ends of moved plots, %u leave off their edge's line, worst %.2f deg\n", ends, off, worst);
    CHECK(ends > 100);
    CHECK_EQ(off, 0u);
}

C5R_TEST(fort_and_citadel_neighbours_join_it)
{
    // Ticket 5192 (fork #44, the player's "Yes, probably" of 2026-12-04): a fort or citadel on a road (PlotIn::city =
    // kHubFort, set by RoadMapFromTable from the revealed improvement) is a hub as a city is: every road plot next to it is
    // drawn joined to it. (1) The seven maps of 5173 with the hub a fort: the same spokes, the same network and the same
    // decals as with a city at the defaults (no cityStop, no connection look, no footprints).
    for (int k = 0; k < 7; ++k) {
        const MapIn city = cityMap(k);
        MapIn fort = city;
        fort.plots[8 * 18 + 8].city = kHubFort;
        char what[64];
        std::snprintf(what, sizeof(what), "tidy fort %s", kCityMapNames[k]);
        Network n, nCity;
        const Status st = buildNetwork(fort, n);
        if (!st.ok()) std::printf("  %s: buildNetwork refused the fort mark: %s\n", what, st.str().c_str());
        CHECK_OK(st);
        if (!st.ok()) continue;
        CHECK_OK(buildNetwork(city, nCity));
        citySpokeFailures(fort, n, what);
        uint8_t want = 0;
        for (int d = 0; d < 6; ++d) {
            int qx, qy;
            if (neighbour(fort, 8, 8, d, qx, qy) && fort.plots[static_cast<size_t>(qy) * 18 + qx].band != kBandNone)
                want = static_cast<uint8_t>(want | (1u << d));
        }
        if (n.edges[8 * 18 + 8] != want)
            std::printf("  %s: fort edges 0x%02X, want 0x%02X\n", what, n.edges[8 * 18 + 8], want);
        CHECK_EQ(n.edges[8 * 18 + 8], want);
        CHECK(n.edges == nCity.edges);
        Network all;
        CHECK_OK(buildNetwork(fort, all, Connect::All));
        CHECK_EQ(all.edges[8 * 18 + 8], want);
        for (const Style s : kStyles) {
            LayoutOptions o;
            o.style = s;
            RoadDecals a, b;
            CHECK_OK(layOut(fort, n, o, a));
            CHECK_OK(layOut(city, nCity, o, b));
            CHECK(!a.decals.empty());
            CHECK(sameDecals(a, b));
        }
    }
    // (2) the random maps with six forts each: every neighbour of a fort joined, no empty face, nothing split
    for (uint32_t seed = 1; seed <= 12; ++seed) {
        MapIn m = randomMap(60, 40, seed * 7919u, 30, 40);
        m.wrapX = (seed & 1) != 0;
        for (PlotIn& p : m.plots)
            if (p.city) p.city = kHubFort;
        Network n;
        const Status st = buildNetwork(m, n);
        CHECK_OK(st);
        if (!st.ok()) continue;   // (against a generator that refuses the mark: no network to check)
        char what[64];
        std::snprintf(what, sizeof(what), "random map %u, forts", seed);
        citySpokeFailures(m, n, what);
    }
    // (3) not a connection end (ticket 5169's rule is for cities only): map B of connection_branch_drawn_plain with the
    // plain road east of the turn replaced by one hub plot. A connection from the west turning south-east at (5,4), a hub
    // on a plain road at (6,4), next to both (5,4) and the connection's next plot. Under Tidy the hub's edges rank first
    // and the ring rule drops the connection's edge between those two, so the connection runs through the hub (as a road
    // along a city's side does since 5173), with either mark. Under all connections every edge is kept: with a city the
    // city is along the connection (5169), the through-lines go into it and nothing is plain; with a fort the through-lines
    // follow the connection and the two spokes into the fort are drawn plain (branches off the connection).
    for (int kind = 0; kind < 2; ++kind) {
        const Band trade = kind ? kBandRailTrade : kBandRoadTrade, plain = kind ? kBandRail : kBandRoad;
        MapIn m = blank(14, 12);
        for (int x = 2; x <= 5; ++x) setBand(m, x, 4, trade);
        int x = 5, y = 4;
        walkBand(m, x, y, 5, 3, trade);
        setBand(m, 6, 4, plain);
        for (int hub = kHubCity; hub <= kHubFort; ++hub) {
            m.plots[4 * 14 + 6].city = static_cast<uint8_t>(hub);
            for (int all = 0; all < 2; ++all) {
                Network n;
                const Status st = buildNetwork(m, n, all ? Connect::All : Connect::Tidy);
                CHECK_OK(st);
                if (!st.ok()) continue;
                CHECK((n.edges[4 * 14 + 5] & 1u) != 0);   // the spoke from (5,4) east into the hub
                for (int v = 1; v <= 6; ++v) {
                    LayoutOptions o = variantE();
                    lookOf(v, o.connectionWidth[kind], o.connectionLanes[kind]);
                    RoadDecals r;
                    CHECK_OK(layOut(m, n, o, r));
                    char what[64];
                    std::snprintf(what, sizeof(what), "kind %d %s %s look %d", kind, hub == kHubFort ? "fort" : "city",
                                  all ? "all" : "tidy", v);
                    int bad = 0;
                    const int plainPieces = checkBranchRule(m, n, o, r, &bad, what);
                    CHECK_EQ(bad, 0);
                    const int wantPlain = (all && hub == kHubFort) ? 2 : 0;
                    if (plainPieces != wantPlain) std::printf("  %s: %d plain pieces, want %d\n", what, plainPieces, wantPlain);
                    CHECK_EQ(plainPieces, wantPlain);
                }
            }
        }
    }
    // (4) a fort on the connection itself (its plot in the connection band, as the DLL's set holds it): a hub on the line,
    // every piece in the look, the line joined through it
    {
        MapIn m = blank(14, 12);
        for (int x = 2; x <= 9; ++x) setBand(m, x, 4, kBandRoadTrade);
        m.plots[4 * 14 + 5].city = kHubFort;
        Network n;
        const Status st = buildNetwork(m, n);
        CHECK_OK(st);
        if (st.ok()) {
            CHECK_EQ(n.edges[4 * 14 + 5], 0x09);   // east and west
            LayoutOptions o = variantE();
            lookOf(5, o.connectionWidth[0], o.connectionLanes[0]);
            RoadDecals r;
            CHECK_OK(layOut(m, n, o, r));
            int bad = 0;
            CHECK_EQ(checkBranchRule(m, n, o, r, &bad, "fort on the connection"), 0);
            CHECK_EQ(bad, 0);
        }
    }
    // (5) cityStop rings a city's blocks only: with cityStop the fort's spokes reach its centre, the city's stop short
    {
        MapIn fort = cityMap(0), city = cityMap(0);
        fort.plots[8 * 18 + 8].city = kHubFort;
        Network nf, nc;
        const Status st = buildNetwork(fort, nf);
        CHECK_OK(st);
        CHECK_OK(buildNetwork(city, nc));
        if (st.ok()) {
            LayoutOptions o = productStyle(), stop = productStyle();
            stop.cityStop = 10.0f;
            RoadDecals f0, f1, c0, c1;
            CHECK_OK(layOut(fort, nf, o, f0));
            CHECK_OK(layOut(fort, nf, stop, f1));
            CHECK_OK(layOut(city, nc, o, c0));
            CHECK_OK(layOut(city, nc, stop, c1));
            CHECK(sameDecals(f0, f1));
            CHECK(!sameDecals(c0, c1));
        }
    }
    // (6) the clearance rule: a model on a city plot is left alone (its blocks), on a fort's plot it is counted as any
    // improvement (the fort's or citadel's own model is kept clear of as before 5192)
    {
        MapIn m = blank(12, 8);
        for (int x = 2; x <= 9; ++x) setBand(m, x, 3, kBandRoad);
        const FootprintIn model = boxAt(m, 5, 3, 0.0f, 0.0f, 4.0f, 3.0f);
        for (int hub = kHubCity; hub <= kHubFort; ++hub) {
            m.plots[3 * 12 + 5].city = static_cast<uint8_t>(hub);
            LayoutOptions o = productStyle();
            o.clearance = tableOf(m, {model});
            Network n;
            RoadDecals r;
            const Status st = buildNetwork(m, n);
            CHECK_OK(st);
            if (!st.ok()) continue;
            CHECK_OK(layOut(m, n, o, r));
            std::printf("  clearance on a %s: plots %u, skipped as a city %u\n", hub == kHubFort ? "fort" : "city", r.clearance.plots,
                        r.clearance.skippedCity);
            CHECK_EQ(r.clearance.skippedCity, hub == kHubCity ? 1u : 0u);
        }
    }
    // (7) a mark above kHubFort is refused (E6: the caller keeps the roads in force)
    {
        MapIn m = cityMap(0);
        m.plots[8 * 18 + 8].city = 3;
        Network n;
        CHECK_ERR(buildNetwork(m, n), Err::BadLayout);
    }
}

// ---- river crossings (ticket 5241, fork #57) ----

namespace {

struct BedCheck {
    int inBed = 0;           // vertices within the river bed (closer to the crossing's middle than riverGap, along it)
    int nearSides = 0;       // sides of the crossing (0 .. 2) whose strip reaches the bank (a vertex within 3 of the cut)
    int wideAtBank = 0;      // vertices at the bank (within kLaneMergeHold of the cut) farther out than the deck's half
    float maxBankOff = 0;    // the farthest of those from the crossing's line
    float maxOpenOff = 0;    // the farthest vertex off the line well away from the crossing (the lanes open again)
};

// the vertices of every decal against the crossing at middle (mx, my) (iso) with unit axis (ux, uy) (from plot A to B)
BedCheck bedCheck(const RoadDecals& r, float mx, float my, float ux, float uy, float gap, float deckHalf)
{
    BedCheck b;
    bool side[2] = {false, false};
    for (size_t k = 0; k < r.decals.size(); ++k) {
        const decal::Decal& d = r.decals[k];
        for (uint32_t v = d.firstVertex; v < d.firstVertex + d.vertexCount; ++v) {
            const float x = d.rect[0] + halfPos(r.vertices[v].px) * (d.rect[2] - d.rect[0]);
            const float y = (d.rect[1] + halfPos(r.vertices[v].py) * (d.rect[3] - d.rect[1])) * kIsoY;
            const float along = (x - mx) * ux + (y - my) * uy, off = std::fabs(-(x - mx) * uy + (y - my) * ux);
            if (off > 20.0f) continue;   // another stretch of the route
            const float a = std::fabs(along);
            if (gap > 0 && a < gap - 0.15f) ++b.inBed;
            if (a < gap + 3.0f && a >= gap - 0.15f) side[along > 0 ? 1 : 0] = true;
            if (a < gap + kLaneMergeHold - 0.2f && a >= gap - 0.15f) {
                b.maxBankOff = (std::max)(b.maxBankOff, off);
                if (off > deckHalf + 0.15f) ++b.wideAtBank;
            }
            if (a > gap + kLaneMergeHold + kLaneMergeLength + 2.0f && a < 24.0f) b.maxOpenOff = (std::max)(b.maxOpenOff, off);
        }
    }
    b.nearSides = (side[0] ? 1 : 0) + (side[1] ? 1 : 0);
    return b;
}

}  // namespace

C5R_TEST(river_crossing_leaves_the_bed_clear)
{
    // A route of eight plots: three steps in direction d, a crossing over a river edge, then on in d (straight) or turned
    // by 60 degrees after the crossing (bent); roads and railroads, as city connections in the looks 0 (stock's connection
    // band), 3 (1.75x), 4 (two lanes) and 6 (two lanes at 1.75x), and as plain routes. The product's style. Stock lays its
    // curve through the river bed (extras.md X4c); ours stops riverGap short of the middle on both banks, two lanes close
    // into one track no wider than the bridge's deck there, the bridge still lands on the same crossing, nothing else
    // changes, and without a river (or with riverGap 0) the layout is byte for byte as before.
    int maps = 0;
    for (int d = 0; d < 3; ++d)
        for (int bent = 0; bent < 2; ++bent)
            for (int kind = 0; kind < 2; ++kind)
                for (int look : {-1, 0, 3, 4, 6, 7}) {   // 7: ticket 5853
                    const Band band = look < 0 ? (kind ? kBandRail : kBandRoad) : (kind ? kBandRailTrade : kBandRoadTrade);
                    MapIn m = blank(20, 16);
                    const int ax = 6, ay = 6;   // plot A of the crossing; B its neighbour in direction d
                    int x = ax, y = ay;
                    setBand(m, x, y, band);
                    walkBand(m, x, y, (d + 3) % 6, 3, band);   // three plots back from A
                    x = ax;
                    y = ay;
                    walkBand(m, x, y, d, 1, band);
                    const int bx = x, by = y;
                    walkBand(m, x, y, bent ? (d + 1) % 6 : d, 3, band);
                    LayoutOptions o = productStyle();
                    if (look >= 0) lookOf(look, o, kind);
                    const bool lanes = o.connectionLanes[kind];
                    Network n;
                    CHECK_OK(buildNetwork(m, n));
                    CHECK(n.edges[static_cast<size_t>(ay) * m.width + ax] & (1u << d));
                    RoadDecals plain, plainGap0, river, riverGap0;
                    CHECK_OK(layOut(m, n, o, plain));
                    MapIn mr = m;
                    // the bit on one plot only (either side may carry it; riverOn reads both)
                    if (bent) mr.plots[static_cast<size_t>(by) * m.width + bx].river = static_cast<uint8_t>(1u << ((d + 3) % 6));
                    else mr.plots[static_cast<size_t>(ay) * m.width + ax].river = static_cast<uint8_t>(1u << d);
                    CHECK(riverOn(mr, ax, ay, d) && riverOn(mr, bx, by, (d + 3) % 6) && !riverOn(m, ax, ay, d));
                    CHECK_OK(layOut(mr, n, o, river));
                    LayoutOptions o0 = o;
                    o0.riverGap = 0.0f;
                    CHECK_OK(layOut(mr, n, o0, riverGap0));
                    CHECK_OK(layOut(m, n, o0, plainGap0));
                    char what[96];
                    std::snprintf(what, sizeof what, "dir %d %s %s look %d", d, bent ? "bent" : "straight", kind ? "railroad" : "road", look);
                    // (a) no river, or riverGap 0: as before, byte for byte
                    CHECK(sameDecals(plain, plainGap0) && sameDecals(plain, riverGap0));
                    // (b) only the crossing's two plots change, and they do
                    const uint32_t ia = static_cast<uint32_t>(ay) * m.width + ax, ib = static_cast<uint32_t>(by) * m.width + bx;
                    CHECK(sameExcept(plain, river, {ia, ib}));
                    if (sameDecals(plain, river)) std::printf("  %s: the river changed nothing\n", what);
                    CHECK(!sameDecals(plain, river));
                    // (c) the bed is clear, both banks are reached, two lanes are one track at the bank
                    float cax, cay, cbx, cby;
                    isoCentreOf(ax, ay, cax, cay);
                    isoCentreOf(bx, by, cbx, cby);
                    const float L = std::sqrt((cbx - cax) * (cbx - cax) + (cby - cay) * (cby - cay));
                    const float ux = (cbx - cax) / L, uy = (cby - cay) / L, mx = (cax + cbx) / 2, my = (cay + cby) / 2;
                    const float k = drawnHalfWidth(band, o) / bandLook(band).halfWidth;
                    const float deckHalf = 1.85f * k;   // the EXE's deck (+-1.85 across) scaled by placeBridge's deckScale
                    const BedCheck before = bedCheck(plain, mx, my, ux, uy, o.riverGap, deckHalf);
                    const BedCheck after = bedCheck(river, mx, my, ux, uy, o.riverGap, deckHalf);
                    if (after.inBed || after.nearSides != 2 || (lanes && after.wideAtBank))
                        std::printf("  %s: in the bed %d (without the river %d), banks reached %d, at the bank %d wider than the "
                                    "deck's %.2f (farthest %.2f)\n",
                                    what, after.inBed, before.inBed, after.nearSides, after.wideAtBank, deckHalf, after.maxBankOff);
                    CHECK(before.inBed > 0);   // a real crossing: without the river the strips run through the bed
                    CHECK_EQ(after.inBed, 0);
                    CHECK_EQ(after.nearSides, 2);
                    if (lanes) {
                        CHECK_EQ(after.wideAtBank, 0);
                        // and the lanes open again away from the crossing: the outer edge where the one strip's is
                        CHECK(after.maxOpenOff > 0.9f * drawnHalfWidth(band, o));
                    }
                    // (d) the line check: no new overshoot, the two bank ends counted as such
                    const LineCheck lcb = checkLines(m, plain, 1.0f, &n), lca = checkLines(mr, river, 1.0f, &n);
                    CHECK_EQ(lca.overshoots, lcb.overshoots);
                    CHECK_EQ(lca.riverEnds, 2u);
                    CHECK_EQ(lca.crossings, lcb.crossings);
                    // (e) the bridge: the same crossing and heading as without the river
                    float X0, Y0, dx0, dy0, X1, Y1, dx1, dy1;
                    CHECK(edgeCrossing(m, n, o, ax, ay, cax, cay, d, X0, Y0, dx0, dy0));
                    CHECK(edgeCrossing(mr, n, o, ax, ay, cax, cay, d, X1, Y1, dx1, dy1));
                    CHECK(X0 == X1 && Y0 == Y1 && dx0 == dx1 && dy0 == dy1);
                    ++maps;
                }
    std::printf("  %d crossings\n", maps);
    CHECK_EQ(maps, 72);   // 60 before ticket 5853 added look 7
    // a river on an edge the network does not join: nothing changes; riverGap out of range and a seventh bit are refused
    {
        MapIn m = blank(12, 8);
        for (int x = 2; x <= 8; ++x) setBand(m, x, 3, kBandRoad);
        Network n;
        CHECK_OK(buildNetwork(m, n));
        const LayoutOptions o = productStyle();
        RoadDecals a, b;
        CHECK_OK(layOut(m, n, o, a));
        MapIn mr = m;
        mr.plots[3 * 12 + 5].river = static_cast<uint8_t>((1u << 1) | (1u << 5));   // NE and SE: no road there
        CHECK_OK(layOut(mr, n, o, b));
        CHECK(sameDecals(a, b));
        LayoutOptions bad = o;
        bad.riverGap = 16.5f;
        CHECK_ERR(layOut(m, n, bad, b), Err::BadLayout);
        bad.riverGap = -1.0f;
        CHECK_ERR(layOut(m, n, bad, b), Err::BadLayout);
        mr.plots[3 * 12 + 5].river = 0x40;
        CHECK_ERR(layOut(mr, n, o, b), Err::BadLayout);
    }
    // random maps with a river on about a third of the drawn edges, every route a connection in two lanes at 1.75x:
    // deterministic, no new crossing or overshoot, the river ends counted
    {
        int ends = 0;
        for (uint32_t seed = 1; seed <= 8; ++seed) {
            MapIn m = randomMap(40, 30, seed, 12, 30);
            for (PlotIn& p : m.plots)
                if (p.band == kBandRoad) p.band = kBandRoadTrade;
                else if (p.band == kBandRail) p.band = kBandRailTrade;
            Network n;
            CHECK_OK(buildNetwork(m, n));
            for (uint32_t i = 0; i < m.plots.size(); ++i)
                for (int d = 0; d < 3; ++d)
                    if ((n.edges[i] & (1u << d)) && (i * 7 + static_cast<uint32_t>(d) * 3 + seed) % 3 == 0)
                        m.plots[i].river = static_cast<uint8_t>(m.plots[i].river | (1u << d));
            LayoutOptions o = productStyle();
            o.connectionLanes[0] = o.connectionLanes[1] = true;
            o.connectionWidth[0] = o.connectionWidth[1] = 1.75f;
            RoadDecals a, b, plain;
            CHECK_OK(layOut(m, n, o, a));
            CHECK_OK(layOut(m, n, o, b));
            CHECK(sameDecals(a, b));
            MapIn m0 = m;
            for (PlotIn& p : m0.plots) p.river = 0;
            CHECK_OK(layOut(m0, n, o, plain));
            const LineCheck l0 = checkLines(m0, plain, 1.0f, &n), l1 = checkLines(m, a, 1.0f, &n);
            CHECK(l1.crossings <= l0.crossings);
            CHECK(l1.overshoots <= l0.overshoots);
            ends += static_cast<int>(l1.riverEnds);
        }
        std::printf("  random maps: %d river ends\n", ends);
        CHECK(ends > 100);
    }
}

// ---- ticket 5244 (fork #58): two-lane junctions, rungs between parallel connections, spurs on the seams ----

namespace {

// decal k's vertices (iso)
std::vector<Pt2> vertsOf(const RoadDecals& r, size_t k)
{
    std::vector<Pt2> out;
    const decal::Decal& d = r.decals[k];
    for (uint32_t v = d.firstVertex; v < d.firstVertex + d.vertexCount; ++v)
        out.push_back(Pt2{d.rect[0] + halfPos(r.vertices[v].px) * (d.rect[2] - d.rect[0]),
                          (d.rect[1] + halfPos(r.vertices[v].py) * (d.rect[3] - d.rect[1])) * kIsoY});
    return out;
}

// the signed distance (iso) of q from the polyline p (flat x, y): + left of its direction, - right
float signedDistTo(const std::vector<float>& p, Pt2 q)
{
    float best = 1e9f, sgn = 1.0f;
    for (size_t i = 0; i + 3 < p.size(); i += 2) {
        const float ax = p[i], ay = p[i + 1], ex = p[i + 2] - ax, ey = p[i + 3] - ay, l2 = ex * ex + ey * ey;
        if (l2 < 1e-10f) continue;
        const float t = (std::max)(0.0f, (std::min)(1.0f, ((q.x - ax) * ex + (q.y - ay) * ey) / l2));
        const float dist = std::hypot(q.x - (ax + ex * t), q.y - (ay + ey * t));
        if (dist < best) {
            best = dist;
            sgn = (ex * (q.y - ay) - ey * (q.x - ax)) >= 0 ? 1.0f : -1.0f;
        }
    }
    return sgn * best;
}

// The pairs of decal ends of two plots that meet on a seam (within 0.5 iso). An end is 2 k (decal k's line's first point)
// or 2 k + 1 (its last point); found by a sweep over the ends sorted by x.
std::vector<std::pair<uint32_t, uint32_t>> seamPairs(const RoadDecals& r)
{
    const size_t nd = r.decals.size();
    std::vector<Pt2> pt(2 * nd);
    for (size_t k = 0; k < nd; ++k) {
        const std::vector<float> p = lineOf(r, k);
        pt[2 * k] = Pt2{p[0], p[1]};
        pt[2 * k + 1] = Pt2{p[p.size() - 2], p[p.size() - 1]};
    }
    std::vector<uint32_t> byX(pt.size());
    for (uint32_t j = 0; j < byX.size(); ++j) byX[j] = j;
    std::sort(byX.begin(), byX.end(), [&](uint32_t a, uint32_t b) { return pt[a].x < pt[b].x; });
    std::vector<std::pair<uint32_t, uint32_t>> out;
    for (size_t a = 0; a < byX.size(); ++a)
        for (size_t b = a + 1; b < byX.size() && pt[byX[b]].x - pt[byX[a]].x < 0.5f; ++b) {
            const uint32_t ea = byX[a], eb = byX[b];
            if (r.owner[ea / 2] == r.owner[eb / 2]) continue;
            if (std::hypot(pt[ea].x - pt[eb].x, pt[ea].y - pt[eb].y) < 0.5f) out.push_back({ea, eb});
        }
    return out;
}

// per decal: bit 0 when its line's first point, bit 1 when its last point, lies on an end of another plot's decal (within
// 0.5 iso: the two meet on a seam)
std::vector<uint8_t> seamEnds(const RoadDecals& r)
{
    std::vector<uint8_t> out(r.decals.size(), 0);
    for (const auto& pr : seamPairs(r)) {
        out[pr.first / 2] = static_cast<uint8_t>(out[pr.first / 2] | (1u << (pr.first & 1)));
        out[pr.second / 2] = static_cast<uint8_t>(out[pr.second / 2] | (1u << (pr.second & 1)));
    }
    return out;
}

// whether decal k is drawn with two lanes (a connection plot's piece in the look, the look with lanes)
bool inLanes(const MapIn& m, const LayoutOptions& o, const RoadDecals& r, size_t k)
{
    const Band band = static_cast<Band>(m.plots[r.owner[k]].band);
    return (band == kBandRoadTrade || band == kBandRailTrade) && drawnLanes(band, o) && inConnectionLook(r, k, band, o);
}

// Ticket 5244's junction rule on one layout: on every plot whose through piece (its decal with both ends on seams) is drawn
// with two lanes, each other piece of the plot ending on a seam (a spur: a branch, a rung, a crossing road) stays on its own
// side of the through-line and out of the gap between the lanes (no vertex nearer the through's centre line than the gap's
// edge, (kLaneCentre - kLaneHalf) x the half width, none on the far side) and reaches the near lane (its junction end no
// farther out than the through's outer edge). Returns the spurs checked; *bad those against the rule (the first printed).
int checkSpurEnds(const MapIn& m, const LayoutOptions& o, const RoadDecals& r, int* bad, const char* what)
{
    *bad = 0;
    const std::vector<uint8_t> se = seamEnds(r);
    int checked = 0, printed = 0;
    for (size_t k0 = 0, k1 = 0; k0 < r.decals.size(); k0 = k1) {
        k1 = k0;
        while (k1 < r.decals.size() && r.owner[k1] == r.owner[k0]) ++k1;   // layOut emits a plot's decals together
        long through = -1;
        for (size_t k = k0; k < k1 && through < 0; ++k)
            if (se[k] == 3) through = static_cast<long>(k);
        if (through < 0 || !inLanes(m, o, r, static_cast<size_t>(through))) continue;
        const uint32_t i = r.owner[k0];
        const Band tb = static_cast<Band>(m.plots[i].band);
        const float hw = drawnHalfWidth(tb, o);
        const float gapEdge = (drawnLaneCentre(tb, o) - drawnLaneHalf(tb, o)) * hw;   // 5853: the look's gap
        const std::vector<float> tl = lineOf(r, static_cast<size_t>(through));
        for (size_t k = k0; k < k1; ++k) {
            if (static_cast<long>(k) == through || (se[k] != 1 && se[k] != 2)) continue;
            ++checked;
            const std::vector<float> sl = lineOf(r, k);
            const size_t e = sl.size() - 2;
            const Pt2 seam = se[k] == 1 ? Pt2{sl[0], sl[1]} : Pt2{sl[e], sl[e + 1]};
            const Pt2 tip = se[k] == 1 ? Pt2{sl[e], sl[e + 1]} : Pt2{sl[0], sl[1]};
            const float side = signedDistTo(tl, seam) >= 0 ? 1.0f : -1.0f;
            float lo = 1e9f;
            for (const Pt2& v : vertsOf(r, k)) lo = (std::min)(lo, side * signedDistTo(tl, v));
            const float tipD = side * signedDistTo(tl, tip);
            if (lo < gapEdge - 0.1f || tipD > hw + 0.1f) {
                ++*bad;
                if (printed++ < 6)
                    std::printf("  %s: plot (%u,%u) spur %zu: nearest vertex %.2f from the through's centre (gap edge %.2f), "
                                "junction end %.2f (outer edge %.2f)\n",
                                what, i % m.width, i / m.width, k, lo, gapEdge, tipD, hw);
            }
        }
    }
    return checked;
}

// the direction (unit, iso) of polyline p leaving its end `back` (false: its first point), over `ahead` along it
Pt2 leaving(const std::vector<float>& p, bool back, float ahead)
{
    const size_t n = p.size() / 2;
    auto at = [&](size_t j) { return back ? Pt2{p[2 * (n - 1 - j)], p[2 * (n - 1 - j) + 1]} : Pt2{p[2 * j], p[2 * j + 1]}; };
    const Pt2 s = at(0);
    float left = ahead;
    Pt2 q = at(n - 1);
    for (size_t j = 1; j < n; ++j) {
        const Pt2 a = at(j - 1), b = at(j);
        const float l = std::hypot(b.x - a.x, b.y - a.y);
        if (l >= left && l > 1e-6f) {
            q = Pt2{a.x + (b.x - a.x) * (left / l), a.y + (b.y - a.y) * (left / l)};
            break;
        }
        left -= l;
    }
    const float l = std::hypot(q.x - s.x, q.y - s.y);
    return l > 1e-6f ? Pt2{(q.x - s.x) / l, (q.y - s.y) / l} : Pt2{0, 0};
}

// every seam where both pieces are drawn with two lanes: the two pieces' directions there (over 2.5 iso samples, the
// strip's subStep) turned by at most maxDeg, so the lanes run on across it. Returns the seams checked.
int checkLaneSeams(const MapIn& m, const LayoutOptions& o, const RoadDecals& r, float maxDeg, int* bad, float* worst,
                   const char* what)
{
    *bad = 0;
    *worst = 0;
    int checked = 0, printed = 0;
    const size_t nd = r.decals.size();
    std::vector<std::vector<float>> lines(nd);
    std::vector<char> lanes(nd);
    for (size_t k = 0; k < nd; ++k) {
        lines[k] = lineOf(r, k);
        lanes[k] = inLanes(m, o, r, k) ? 1 : 0;
    }
    for (const auto& pr : seamPairs(r)) {
        const size_t k = pr.first / 2, j = pr.second / 2;
        if (!lanes[k] || !lanes[j]) continue;
        ++checked;
        const Pt2 u = leaving(lines[k], (pr.first & 1) != 0, 2.5f), v = leaving(lines[j], (pr.second & 1) != 0, 2.5f);
        // leaving the seam the two run opposite ways: the turn is the angle between u and -v
        const float dot = (std::max)(-1.0f, (std::min)(1.0f, -(u.x * v.x + u.y * v.y)));
        const float deg = std::acos(dot) * 57.29578f;
        *worst = (std::max)(*worst, deg);
        if (deg > maxDeg) {
            ++*bad;
            if (printed++ < 6)
                std::printf("  %s: seam of plots (%u,%u) and (%u,%u): the lanes turn %.2f deg\n", what, r.owner[k] % m.width,
                            r.owner[k] / m.width, r.owner[j] % m.width, r.owner[j] / m.width, deg);
        }
    }
    return checked;
}

// the look of plot (x, y)'s piece ending on the middle of its edge d (no jitter): 1 in the connection look, 0 plain, -1
// none ends there
int halfLook(const MapIn& m, const LayoutOptions& o, const RoadDecals& r, int x, int y, int d)
{
    const uint32_t i = static_cast<uint32_t>(y) * m.width + static_cast<uint32_t>(x);
    const Pt2 mid = edgeMiddle(m, x, y, d);
    int out = -1;
    for (size_t k = 0; k < r.decals.size(); ++k) {
        if (r.owner[k] != i) continue;
        const std::vector<float> p = lineOf(r, k);
        const size_t e = p.size() - 2;
        if (std::hypot(p[0] - mid.x, p[1] - mid.y) < 0.5f || std::hypot(p[e] - mid.x, p[e + 1] - mid.y) < 0.5f) {
            const int look = inConnectionLook(r, k, static_cast<Band>(m.plots[i].band), o) ? 1 : 0;
            out = (std::max)(out, look);
        }
    }
    return out;
}

// the direction from (x0, y0) to its neighbour (x1, y1), -1 if they are not neighbours
int dirTo(const MapIn& m, int x0, int y0, int x1, int y1)
{
    for (int d = 0; d < kDirs; ++d) {
        int nx, ny;
        if (neighbour(m, x0, y0, d, nx, ny) && nx == x1 && ny == y1) return d;
    }
    return -1;
}

// The junction maps (16 x 12), one kind's connection band `trade` and plain band `plain`:
//   0: a connection on row 4 (1..14) with a connection branch north-east off (6,4), a plain branch south-east off (10,4)
//      (alone on its side: it merges in style Line) and a plain road crossing at (3,4) (north-west and south-east);
//   1: a connection plot (6,4) where three connections meet at 120 degrees (west, north-east, south-east): its through-line
//      bends, the third a two-lane spur whose hub lies on the through's arc.
MapIn junctionMap(int which, Band trade, Band plain)
{
    MapIn m = blank(16, 12);
    if (which == 0) {
        for (int x = 1; x <= 14; ++x) setBand(m, x, 4, trade);
        int x = 6, y = 4;
        walkBand(m, x, y, 1, 3, trade);
        x = 10;
        y = 4;
        walkBand(m, x, y, 5, 3, plain);
        x = 3;
        y = 4;
        walkBand(m, x, y, 2, 2, plain);
        x = 3;
        y = 4;
        walkBand(m, x, y, 5, 2, plain);
    } else {
        setBand(m, 6, 4, trade);
        const int dirs[3] = {3, 1, 5};
        for (int d : dirs) {
            int x = 6, y = 4;
            walkBand(m, x, y, d, 4, trade);
        }
    }
    return m;
}

}  // namespace

C5R_TEST(two_lane_spur_ends_in_the_near_lane)
{
    // fork #58 (2026-12-05, All Connections + Through, and on Tidy too): with the two-lane connection look, a branch meeting
    // a two-lane through-line ended on its centre line (in the gap between its lanes) or merged into it with its lanes
    // crossing the near lane: "they draw over each other and end too late so they stick out". Each spur now ends in the
    // near lane, on its own side, with nothing in the gap: per kind, both junction maps, tidy and all connections
    // (junction Through), the looks with lanes (4: 1x, 5: 1.5x, 6: 1.75x), lineJitter 0 and 3.
    int total = 0;
    for (int kind = 0; kind < 2; ++kind) {
        const Band trade = kind ? kBandRailTrade : kBandRoadTrade, plain = kind ? kBandRail : kBandRoad;
        for (int which = 0; which < 2; ++which) {
            const MapIn m = junctionMap(which, trade, plain);
            for (int conn = 0; conn < 2; ++conn) {
                Network n;
                CHECK_OK(buildNetwork(m, n, conn ? Connect::All : Connect::Tidy));
                for (int v = 4; v <= 7; ++v)   // 7: ticket 5853
                    for (int jit = 0; jit <= 3; jit += 3) {
                        LayoutOptions o = productStyle();
                        o.lineJitter = static_cast<float>(jit);
                        lookOf(v, o, kind);
                        RoadDecals r;
                        CHECK_OK(layOut(m, n, o, r));
                        char what[96];
                        std::snprintf(what, sizeof(what), "kind %d map %d %s look %d jitter %d", kind, which,
                                      conn ? "all" : "tidy", v, jit);
                        int bad = 0;
                        const int checked = checkSpurEnds(m, o, r, &bad, what);
                        CHECK(checked > 0);
                        CHECK_EQ(bad, 0);
                        total += checked;
                        // the line check still finds every end joined (an end in the near lane is within reach of its
                        // plot's pass point)
                        const LineCheck lc = checkLines(m, r, 1.0f, &n);
                        CHECK_EQ(lc.overshoots, 0u);
                    }
            }
        }
    }
    std::printf("  spurs checked: %d\n", total);
}

C5R_TEST(connection_rungs_drawn_plain)
{
    // fork #58: "incorrect two lane connections between the upper and lower roads". Two connections on neighbouring rows
    // are joined by every rung under all connections (and by some under tidy); a rung was drawn in the connection look
    // because both its plots are connection plots. Now an edge between two connection plots is along the connection only
    // where it continues one of them (its through pair, or a plot with two or fewer such edges) or ends on a city.
    //   H: a hairpin: row 4 (1..10) and row 5 (3..10) joined at the east end (10,4)-(10,5): one connection; the rungs
    //      between the rows' inner plots plain, the turn and the rows in the look;
    //   P: two connections, row 4 from the city (1,4) to the city (12,4) and row 5 from the city (3,5) to the city (10,5):
    //      the rungs between their inner plots plain, the rows in the look.
    // And map 0 of the junction maps: the connection branch off (6,4) stays in the look.
    for (int kind = 0; kind < 2; ++kind) {
        const Band trade = kind ? kBandRailTrade : kBandRoadTrade;
        for (int which = 0; which < 2; ++which) {
            MapIn m = blank(16, 10);
            int x4a, x4b, x5a, x5b;   // the rows' inner plots (no city or row end next to them)
            if (which == 0) {
                for (int x = 1; x <= 10; ++x) setBand(m, x, 4, trade);
                for (int x = 3; x <= 10; ++x) setBand(m, x, 5, trade);
                x4a = 4, x4b = 9, x5a = 4, x5b = 9;
            } else {
                for (int x = 1; x <= 12; ++x) setBand(m, x, 4, x == 1 || x == 12 ? kBandRoad : trade);
                for (int x = 3; x <= 10; ++x) setBand(m, x, 5, x == 3 || x == 10 ? kBandRoad : trade);
                m.plots[4 * 16 + 1].city = m.plots[4 * 16 + 12].city = kHubCity;
                m.plots[5 * 16 + 3].city = m.plots[5 * 16 + 10].city = kHubCity;
                x4a = 5, x4b = 9, x5a = 5, x5b = 8;
            }
            for (int conn = 0; conn < 2; ++conn) {
                Network n;
                CHECK_OK(buildNetwork(m, n, conn ? Connect::All : Connect::Tidy));
                for (int v = 1; v <= 6; ++v) {
                    LayoutOptions o = productStyle();
                    lookOf(v, o.connectionWidth[kind], o.connectionLanes[kind]);
                    RoadDecals r;
                    CHECK_OK(layOut(m, n, o, r));
                    char what[96];
                    std::snprintf(what, sizeof(what), "kind %d map %c %s look %d", kind, which ? 'P' : 'H', conn ? "all" : "tidy", v);
                    int rungs = 0, badRungs = 0, rowHalves = 0, badRows = 0;
                    for (int y = 4; y <= 5; ++y)
                        for (int x = 0; x < 16; ++x) {
                            const uint32_t i = static_cast<uint32_t>(y) * 16 + x;
                            if (m.plots[i].band != trade) continue;
                            for (int d = 0; d < kDirs; ++d) {
                                if (!(n.edges[i] & (1u << d))) continue;
                                int nx, ny;
                                neighbour(m, x, y, d, nx, ny);
                                const PlotIn& q = m.plots[static_cast<size_t>(ny) * 16 + nx];
                                const int look = halfLook(m, o, r, x, y, d);
                                if (ny == y || q.city) {   // along a row, or into a city: the look
                                    ++rowHalves;
                                    if (look != 1) {
                                        ++badRows;
                                        std::printf("  %s: (%d,%d) edge %d along the connection drawn %d\n", what, x, y, d, look);
                                    }
                                    continue;
                                }
                                const int xl = y == 4 ? x : nx, xu = y == 4 ? nx : x;
                                if (xl >= x4a && xl <= x4b && xu >= x5a && xu <= x5b && q.band == trade) {
                                    ++rungs;
                                    if (look != 0) {
                                        ++badRungs;
                                        std::printf("  %s: rung (%d,%d)-(%d,%d) half on (%d,%d) drawn %s\n", what, x, y, nx, ny, x,
                                                    y, look == 1 ? "in the look" : "nowhere");
                                    }
                                }
                            }
                        }
                    if (conn) CHECK(rungs > 0);
                    CHECK_EQ(badRungs, 0);
                    CHECK(rowHalves > 0);
                    CHECK_EQ(badRows, 0);
                    // the hairpin's turn stays in the look on both halves
                    if (which == 0 && (n.edges[4 * 16 + 10] & (1u << dirTo(m, 10, 4, 10, 5)))) {
                        CHECK_EQ(halfLook(m, o, r, 10, 4, dirTo(m, 10, 4, 10, 5)), 1);
                        CHECK_EQ(halfLook(m, o, r, 10, 5, dirTo(m, 10, 5, 10, 4)), 1);
                    }
                    // the plain rungs end in the rows' near lanes like any spur
                    int bad = 0;
                    checkSpurEnds(m, o, r, &bad, what);
                    CHECK_EQ(bad, 0);
                }
            }
        }
        // a connection branch keeps the look (map 0: off (6,4) north-east, all three of its edges along it)
        const MapIn m = junctionMap(0, trade, kind ? kBandRail : kBandRoad);
        for (int conn = 0; conn < 2; ++conn) {
            Network n;
            CHECK_OK(buildNetwork(m, n, conn ? Connect::All : Connect::Tidy));
            LayoutOptions o = productStyle();
            lookOf(6, o.connectionWidth[kind], o.connectionLanes[kind]);
            RoadDecals r;
            CHECK_OK(layOut(m, n, o, r));
            const int d = dirTo(m, 6, 4, 6, 5);
            CHECK_EQ(halfLook(m, o, r, 6, 4, d), 1);
            CHECK_EQ(halfLook(m, o, r, 6, 5, (d + 3) % 6), 1);
        }
    }
}

C5R_TEST(two_lane_spurs_meet_on_the_seams)
{
    // ticket 5236's note (extras.md X4b.3): a spur of a plot whose through-line bends runs from its edge's middle to the
    // hub on the through's arc, not along the edge's line. A guard, not a failing-first case: on main every seam between
    // two two-lane pieces already turns by at most 0.5 degree here (a plot with three edges and none opposite has its spur
    // on the bend's bisector, where the hub moves along the spur; lineJitter's bends are small), and the 5244 cut of a
    // spur's junction end must not change that: at most 1 degree. Junction map 1 (a bent through-line by construction),
    // map 0 with lineJitter 3 (every through-line bends a little), tidy and all, looks 4-6.
    float worstAll = 0;
    for (int kind = 0; kind < 2; ++kind) {
        const Band trade = kind ? kBandRailTrade : kBandRoadTrade, plain = kind ? kBandRail : kBandRoad;
        for (int which = 0; which < 2; ++which) {
            const MapIn m = junctionMap(which, trade, plain);
            for (int conn = 0; conn < 2; ++conn) {
                Network n;
                CHECK_OK(buildNetwork(m, n, conn ? Connect::All : Connect::Tidy));
                for (int v = 4; v <= 7; ++v) {   // 7: ticket 5853
                    LayoutOptions o = productStyle();
                    o.lineJitter = which == 0 ? 3.0f : 0.0f;
                    lookOf(v, o, kind);
                    RoadDecals r;
                    CHECK_OK(layOut(m, n, o, r));
                    char what[96];
                    std::snprintf(what, sizeof(what), "kind %d map %d %s look %d", kind, which, conn ? "all" : "tidy", v);
                    int bad = 0;
                    float worst = 0;
                    CHECK(checkLaneSeams(m, o, r, 1.0f, &bad, &worst, what) > 0);
                    CHECK_EQ(bad, 0);
                    worstAll = (std::max)(worstAll, worst);
                }
            }
        }
    }
    std::printf("  worst turn on a two-lane seam: %.2f deg\n", worstAll);
}

C5R_TEST(two_lane_junctions_on_random_maps)
{
    // the junction and seam rules on random networks: random walks with every road plot a road connection and every
    // railroad a railroad connection on the odd seeds (on the even ones about a third of the plots, by a hash, so plain
    // and connection plots meet), tidy and all, looks 4 and 6 for both kinds, lineJitter 0 and 3; every end still joined
    int spurs = 0, seams = 0;
    uint32_t crossings = 0;
    float worstAll = 0;
    for (uint32_t seed = 1; seed <= 8; ++seed) {
        MapIn m = randomMap(24, 18, seed * 7919u, 7, 18);
        for (size_t i = 0; i < m.plots.size(); ++i) {
            if (m.plots[i].city) continue;
            if ((seed & 1) == 0 && (i * 2654435761u >> 7) % 3 != 0) continue;
            if (m.plots[i].band == kBandRoad) m.plots[i].band = kBandRoadTrade;
            else if (m.plots[i].band == kBandRail) m.plots[i].band = kBandRailTrade;
        }
        for (int conn = 0; conn < 2; ++conn) {
            Network n;
            CHECK_OK(buildNetwork(m, n, conn ? Connect::All : Connect::Tidy));
            for (int v : {4, 6, 7})   // 7: ticket 5853
                for (int jit = 0; jit <= 3; jit += 3) {
                    LayoutOptions o = productStyle();
                    o.lineJitter = static_cast<float>(jit);
                    lookOf(v, o, 0);
                    lookOf(v, o, 1);
                    RoadDecals r;
                    CHECK_OK(layOut(m, n, o, r));
                    char what[96];
                    std::snprintf(what, sizeof(what), "seed %u %s look %d jitter %d", seed, conn ? "all" : "tidy", v, jit);
                    int bad = 0;
                    spurs += checkSpurEnds(m, o, r, &bad, what);
                    CHECK_EQ(bad, 0);
                    float worst = 0;
                    seams += checkLaneSeams(m, o, r, 1.0f, &bad, &worst, what);
                    CHECK_EQ(bad, 0);
                    worstAll = (std::max)(worstAll, worst);
                    const LineCheck lc = checkLines(m, r, 1.0f, &n);
                    CHECK_EQ(lc.overshoots, 0u);
                    crossings += lc.crossings;   // reported, not judged: jitter and all connections have their own (4f)
                }
        }
    }
    std::printf("  random maps: %d spurs, %d two-lane seams checked, worst turn %.2f deg, centre-line crossings %u\n", spurs,
                seams, worstAll, crossings);
    CHECK(spurs > 100);
    CHECK(seams > 100);
}

C5R_TEST(connection_road_runs_on_to_the_river)
{
    // fork #58's follow-up (2026-12-05 11:24): "the city connection road ending in the middle of nowhere ... city
    // connections that go from road to river could have the road go up to the river itself and then stop". A connection
    // that goes on by river has its last route plot a dead end next to the river; the road stopped at that plot's centre.
    // Now, under a connection look, the dead end of a connection plot with no other route neighbour and a river on one of
    // its edges runs on to the river edge most nearly ahead and stops riverGap short of that edge's middle (on the bank,
    // as 5241's crossings do). Map: a road (or railroad) connection from a city at (1,4) along row 4 to (6,4); river
    // edges of (6,4): case 0 east (straight ahead), case 1 north-east only (a 60-degree turn), case 2 east and north-east
    // (east wins), case 3 none (the end as before). Each at looks 1-6 (the rule) and 0 (as before, byte for byte), tidy
    // and all; and a plain road (no connection) with the same river edges ends as before.
    const int wantTo[4] = {0, 1, 0, -1};
    const uint8_t rivers[4] = {1u << 0, 1u << 1, (1u << 0) | (1u << 1), 0};
    for (int kind = 0; kind < 2; ++kind) {
        const Band trade = kind ? kBandRailTrade : kBandRoadTrade, plain = kind ? kBandRail : kBandRoad;
        for (int cs = 0; cs < 4; ++cs)
            for (int conn = 0; conn < 2; ++conn)
                for (int plainRoad = 0; plainRoad < 2; ++plainRoad) {
                    MapIn m = blank(12, 9);
                    for (int x = 1; x <= 6; ++x) setBand(m, x, 4, plainRoad ? plain : trade);
                    setBand(m, 1, 4, plain);
                    m.plots[4 * 12 + 1].city = kHubCity;
                    m.plots[4 * 12 + 6].river = rivers[cs];
                    MapIn dry = m;
                    dry.plots[4 * 12 + 6].river = 0;
                    Network n;
                    CHECK_OK(buildNetwork(m, n, conn ? Connect::All : Connect::Tidy));
                    for (int v = 0; v <= 6; ++v) {
                        LayoutOptions o = productStyle();
                        lookOf(v, o.connectionWidth[kind], o.connectionLanes[kind]);
                        RoadDecals r, r0;
                        CHECK_OK(layOut(m, n, o, r));
                        CHECK_OK(layOut(dry, n, o, r0));
                        const int to = (v == 0 || plainRoad) ? -1 : wantTo[cs];
                        char what[96];
                        std::snprintf(what, sizeof(what), "kind %d case %d %s %s look %d", kind, cs, conn ? "all" : "tidy",
                                      plainRoad ? "plain" : "connection", v);
                        if (to < 0) {   // as without the river
                            if (!sameDecals(r, r0)) std::printf("  %s: the layout changed\n", what);
                            CHECK(sameDecals(r, r0));
                            continue;
                        }
                        // the dead end's piece: its free end riverGap short of the middle of edge `to`
                        const Pt2 mid = edgeMiddle(m, 6, 4, to);
                        const Pt2 back = edgeMiddle(m, 6, 4, 3);
                        float best = 1e9f;
                        int pieces = 0;
                        for (size_t k = 0; k < r.decals.size(); ++k) {
                            if (r.owner[k] != 4 * 12 + 6) continue;
                            ++pieces;
                            const std::vector<float> p = lineOf(r, k);
                            const size_t e = p.size() - 2;
                            for (size_t at : {static_cast<size_t>(0), e})
                                if (std::hypot(p[at] - back.x, p[at + 1] - back.y) > 0.5f)
                                    best = (std::min)(best, std::hypot(p[at] - mid.x, p[at + 1] - mid.y));
                        }
                        if (std::fabs(best - o.riverGap) > 0.1f)
                            std::printf("  %s: the free end %.2f from the river edge's middle (want riverGap %.2f)\n", what,
                                        best, o.riverGap);
                        CHECK_EQ(pieces, 1);
                        CHECK(std::fabs(best - o.riverGap) <= 0.1f);
                        // every end joined or on a bank (5241's line check)
                        const LineCheck lc = checkLines(m, r, 1.0f, &n);
                        CHECK_EQ(lc.overshoots, 0u);
                        // and the rest of the layout as without the river
                        size_t same = 0;
                        for (size_t k = 0; k < r.decals.size() && k < r0.decals.size(); ++k)
                            same += (r.owner[k] != 4 * 12 + 6 && r.decals[k].hash == r0.decals[k].hash) ? 1 : 0;
                        CHECK_EQ(same + 1, r0.decals.size());
                    }
                }
    }
}

// ---- ticket 5354 (fork #58's follow-up of 2026-12-07): the roads on a city's own plot ----
namespace {

// The connection band of the kind of plot band b (a road city's spokes are roads, a railroad city's railroads), or
// kBandNone for a band without one.
Band tradeOfKind(Band b)
{
    return b == kBandRoad ? kBandRoadTrade : b == kBandRail ? kBandRailTrade : kBandNone;
}

// The decal of plot (x, y) with an end within `tol` of the middle of its edge d (the centres' midpoint; lineJitter moves
// the drawn middle by at most its amount), or -1.
long endingNear(const MapIn& m, const RoadDecals& r, int x, int y, int d, float tol)
{
    const uint32_t i = static_cast<uint32_t>(y) * m.width + static_cast<uint32_t>(x);
    const Pt2 mid = edgeMiddle(m, x, y, d);
    for (size_t k = 0; k < r.decals.size(); ++k) {
        if (r.owner[k] != i) continue;
        const std::vector<float> p = lineOf(r, k);
        const size_t e = p.size() - 2;
        if (std::hypot(p[0] - mid.x, p[1] - mid.y) < tol || std::hypot(p[e] - mid.x, p[e + 1] - mid.y) < tol)
            return static_cast<long>(k);
    }
    return -1;
}

// The city plot (x, y)'s pieces, one per drawn edge (the hub's spokes; cityStop 0): per edge d the decal ending on its
// middle (within tol; -1 none), and the decal's other end's distance from the plot's centre.
void citySpokes(const MapIn& m, const RoadDecals& r, int x, int y, float tol, long spoke[6], float inner[6])
{
    const uint32_t i = static_cast<uint32_t>(y) * m.width + static_cast<uint32_t>(x);
    float cx, cy;
    plotCentre(x, y, cx, cy);
    cy *= kIsoY;
    for (int d = 0; d < kDirs; ++d) {
        spoke[d] = -1;
        inner[d] = 1e9f;
    }
    for (size_t k = 0; k < r.decals.size(); ++k) {
        if (r.owner[k] != i) continue;
        const std::vector<float> p = lineOf(r, k);
        const size_t e = p.size() - 2;
        for (int d = 0; d < kDirs; ++d) {
            int nx, ny;
            if (!neighbour(m, x, y, d, nx, ny)) continue;
            const Pt2 mid = edgeMiddle(m, x, y, d);
            if (std::hypot(p[0] - mid.x, p[1] - mid.y) < tol) {
                spoke[d] = static_cast<long>(k);
                inner[d] = std::hypot(p[e] - cx, p[e + 1] - cy);
            } else if (std::hypot(p[e] - mid.x, p[e + 1] - mid.y) < tol) {
                spoke[d] = static_cast<long>(k);
                inner[d] = std::hypot(p[0] - cx, p[1] - cy);
            }
        }
    }
}

// Ticket 5354's rule on every city plot of m under o (its band a plain road or railroad, the hub mark kHubCity): each
// drawn edge has one spoke from its middle to the centre (within `reach` of it); a spoke to a connection plot whose look is
// on and whose own piece on that edge is drawn in it is drawn in the connection look of the city's kind, wherever that look
// is on; every other spoke is plain and byte for byte the spoke of look 0 (`r0`, the same map and network at looks 0).
// Ends are matched to an edge's middle within 0.5 + lineJitter.
// Returns the spokes checked; *inLook those drawn in the look; *bad those against the rule (the first printed).
int checkCitySpokes(const MapIn& m, const Network& n, const LayoutOptions& o, const RoadDecals& r, const RoadDecals& r0,
                    float reach, int* inLook, int* bad, const char* what)
{
    *bad = 0;
    *inLook = 0;
    int checked = 0, printed = 0;
    for (int y = 0; y < static_cast<int>(m.height); ++y)
        for (int x = 0; x < static_cast<int>(m.width); ++x) {
            const uint32_t i = static_cast<uint32_t>(y) * m.width + static_cast<uint32_t>(x);
            const Band trade = tradeOfKind(static_cast<Band>(m.plots[i].band));
            if (m.plots[i].city != kHubCity || trade == kBandNone || !n.edges[i]) continue;
            long spoke[6], spoke0[6];
            float inner[6], inner0[6];
            const float tol = 0.5f + o.lineJitter;
            citySpokes(m, r, x, y, tol, spoke, inner);
            citySpokes(m, r0, x, y, tol, spoke0, inner0);
            const bool lookOn = trade == kBandRoadTrade ? (o.connectionWidth[0] != 1.0f || o.connectionLanes[0])
                                                        : (o.connectionWidth[1] != 1.0f || o.connectionLanes[1]);
            for (int d = 0; d < kDirs; ++d) {
                if (!(n.edges[i] & (1u << d))) continue;
                ++checked;
                int nx, ny;
                neighbour(m, x, y, d, nx, ny);
                const Band nb = static_cast<Band>(m.plots[static_cast<size_t>(ny) * m.width + nx].band);
                const bool nTrade = nb == kBandRoadTrade || nb == kBandRailTrade;
                const bool nLookOn = nb == kBandRoadTrade ? (o.connectionWidth[0] != 1.0f || o.connectionLanes[0])
                                                          : (o.connectionWidth[1] != 1.0f || o.connectionLanes[1]);
                const long kq = nTrade ? endingNear(m, r, nx, ny, (d + 3) % 6, tol) : -1;
                const bool want = lookOn && nTrade && nLookOn && kq >= 0 && inConnectionLook(r, static_cast<size_t>(kq), nb, o);
                bool got = false, ok = spoke[d] >= 0 && inner[d] <= reach;
                if (spoke[d] >= 0) {
                    got = inConnectionLook(r, static_cast<size_t>(spoke[d]), trade, o);
                    // a plain spoke is the spoke of looks 0, byte for byte
                    if (!got && (spoke0[d] < 0 || r.decals[spoke[d]].hash != r0.decals[spoke0[d]].hash)) ok = false;
                }
                if (got) ++*inLook;
                if (!ok || got != want) {
                    ++*bad;
                    if (printed++ < 6)
                        std::printf("  %s: city (%d,%d) spoke %d to (%d,%d) (band %d): %s, inner end %.2f from the centre, "
                                    "drawn %s, want %s\n",
                                    what, x, y, d, nx, ny, static_cast<int>(nb), spoke[d] < 0 ? "missing" : "found", inner[d],
                                    got ? "in the look" : "plain", want ? "in the look" : "plain");
                }
            }
        }
    return checked;
}

// The city maps of 5354 (16 x 12, a city at (7,5) whose own plot carries the plain band of the kind):
//   0: one connection from the west (4 plots);  1: two, west and east;  2: four, east, north-west, west and south-east;
//   3: a connection from the west and a plain road from the north-west beside it (both neighbours of the city and of each
//   other).
MapIn cityConnMap(int which, Band trade, Band plain)
{
    MapIn m = blank(16, 12);
    setBand(m, 7, 5, plain);
    m.plots[5 * 16 + 7].city = kHubCity;
    const int dirs[4][4] = {{3, -1, -1, -1}, {3, 0, -1, -1}, {0, 2, 3, 5}, {3, -1, -1, -1}};
    for (int k = 0; k < 4; ++k) {
        if (dirs[which][k] < 0) continue;
        int x = 7, y = 5;
        walkBand(m, x, y, dirs[which][k], 4, trade);
    }
    if (which == 3) {
        int x = 7, y = 5;
        walkBand(m, x, y, 2, 4, plain);
    }
    return m;
}

}  // namespace

C5R_TEST(city_tile_spokes_continue_the_connection_look)
{
    // fork #58's follow-up (2026-12-07 15:42, after 5244): with the two-lane connection look the road pieces on a city's
    // own plot were still drawn single lane, and some could be seen under or beside the city. The DLL's connection set
    // holds no city plot (CvCityConnections.cpp 586-600) and its route state is the plain one (CvPlot::updateLayout), so
    // every spoke of a city was drawn in the plain band: as stock does, where the plain band is as wide as the connection's
    // and its spoke runs on under the city's blocks to the centre. Now a spoke to a connection plot whose piece on that
    // edge is in the look runs on in the look of the city's kind up to the centre; a plain road beside it stays plain.
    // Per kind, the four city maps, tidy and all, looks 0-6, lineJitter 0 and 3.
    int checked = 0, inLook = 0;
    for (int kind = 0; kind < 2; ++kind) {
        const Band trade = kind ? kBandRailTrade : kBandRoadTrade, plain = kind ? kBandRail : kBandRoad;
        for (int which = 0; which < 4; ++which) {
            const MapIn m = cityConnMap(which, trade, plain);
            for (int conn = 0; conn < 2; ++conn) {
                Network n;
                CHECK_OK(buildNetwork(m, n, conn ? Connect::All : Connect::Tidy));
                for (int jit = 0; jit <= 3; jit += 3) {
                    LayoutOptions o0 = productStyle();
                    o0.lineJitter = static_cast<float>(jit);
                    RoadDecals r0;
                    CHECK_OK(layOut(m, n, o0, r0));
                    for (int v = 0; v <= 6; ++v) {
                        LayoutOptions o = o0;
                        lookOf(v, o.connectionWidth[kind], o.connectionLanes[kind]);
                        RoadDecals r;
                        CHECK_OK(layOut(m, n, o, r));
                        char what[96];
                        std::snprintf(what, sizeof(what), "kind %d map %d %s jitter %d look %d", kind, which,
                                      conn ? "all" : "tidy", jit, v);
                        int bad = 0, look = 0;
                        const int c = checkCitySpokes(m, n, o, r, r0, 0.5f + o.lineJitter, &look, &bad, what);
                        CHECK(c > 0);
                        CHECK_EQ(bad, 0);
                        // every connection reaching the city is in the look at looks 1-6: one spoke per connection
                        const int conns[4] = {1, 2, 4, 1};
                        if (v > 0) CHECK_EQ(look, conns[which]);
                        else CHECK_EQ(look, 0);
                        if (v == 0) CHECK(sameDecals(r, r0));
                        checked += c;
                        inLook += look;
                        // every end still joined
                        const LineCheck lc = checkLines(m, r, 1.0f, &n);
                        CHECK_EQ(lc.overshoots, 0u);
                    }
                }
            }
        }
    }
    std::printf("  city spokes checked: %d, in the look: %d\n", checked, inLook);
}

C5R_TEST(city_tile_spokes_on_random_maps)
{
    // the same rule on random networks with six cities each: every road a road connection and every railroad a railroad
    // connection on the odd seeds, about a third of them on the even ones (by a hash), so a city meets connections and
    // plain roads of both kinds; tidy and all, both looks at 1, 3, 4 and 6 (and one kind's look alone), jitter 0 and 3
    int checked = 0, inLook = 0;
    for (uint32_t seed = 1; seed <= 8; ++seed) {
        MapIn m = randomMap(24, 18, seed * 7919u, 7, 18);
        for (size_t i = 0; i < m.plots.size(); ++i) {
            if (m.plots[i].city) continue;
            if ((seed & 1) == 0 && (i * 2654435761u >> 7) % 3 != 0) continue;
            if (m.plots[i].band == kBandRoad) m.plots[i].band = kBandRoadTrade;
            else if (m.plots[i].band == kBandRail) m.plots[i].band = kBandRailTrade;
        }
        for (int conn = 0; conn < 2; ++conn) {
            Network n;
            CHECK_OK(buildNetwork(m, n, conn ? Connect::All : Connect::Tidy));
            for (int jit = 0; jit <= 3; jit += 3) {
                LayoutOptions o0 = productStyle();
                o0.lineJitter = static_cast<float>(jit);
                RoadDecals r0;
                CHECK_OK(layOut(m, n, o0, r0));
                const int looks[6][2] = {{1, 1}, {3, 3}, {4, 4}, {6, 6}, {6, 0}, {0, 6}};
                for (const auto& lk : looks) {
                    LayoutOptions o = o0;
                    lookOf(lk[0], o.connectionWidth[0], o.connectionLanes[0]);
                    lookOf(lk[1], o.connectionWidth[1], o.connectionLanes[1]);
                    RoadDecals r;
                    CHECK_OK(layOut(m, n, o, r));
                    char what[96];
                    std::snprintf(what, sizeof(what), "seed %u %s jitter %d looks %d/%d", seed, conn ? "all" : "tidy", jit,
                                  lk[0], lk[1]);
                    int bad = 0, look = 0;
                    checked += checkCitySpokes(m, n, o, r, r0, 0.5f + o.lineJitter, &look, &bad, what);
                    CHECK_EQ(bad, 0);
                    inLook += look;
                    const LineCheck lc = checkLines(m, r, 1.0f, &n);
                    CHECK_EQ(lc.overshoots, 0u);
                }
            }
        }
    }
    std::printf("  random maps: %d city spokes checked, %d in the look\n", checked, inLook);
    CHECK(checked > 100);
    CHECK(inLook > 20);
}

// ---- ticket 5698 (fork #103, 2026-12-17, 0.1b9, Tidy with the two-lane connection look) ----
// (1) "The 2-lane to 1-lane connection does not yet merge and just ends (however it is correctly merging over bridges)";
// (2) "The sudden turn inside the fort is not correctly joined (looks a bit like #54, but there isn't RoadClearance)".
namespace {

// whether every vertex of decal k carries one of band b's three v rows (the band the piece is drawn in)
bool drawnInBand(const RoadDecals& r, size_t k, Band b)
{
    const BandLook& lk = bandLook(b);
    const decal::Decal& d = r.decals[k];
    for (uint32_t v = d.firstVertex; v < d.firstVertex + d.vertexCount; ++v) {
        const float vv = halfPos(r.vertices[v].v);
        if (std::fabs(vv - lk.v[0]) > 2e-3f && std::fabs(vv - lk.v[1]) > 2e-3f && std::fabs(vv - lk.v[2]) > 2e-3f) return false;
    }
    return d.vertexCount > 0;
}

// The vertices of decal k on its end row at the end of its line nearest `at` (within 0.6 iso along the end's direction):
// their smallest and largest distance across the line there. False when the decal has no such vertex.
bool endRow(const RoadDecals& r, size_t k, Pt2 at, float& lo, float& hi)
{
    const std::vector<float> p = lineOf(r, k);
    const size_t e = p.size() - 2;
    const bool back = std::hypot(p[e] - at.x, p[e + 1] - at.y) < std::hypot(p[0] - at.x, p[1] - at.y);
    const Pt2 end = back ? Pt2{p[e], p[e + 1]} : Pt2{p[0], p[1]};
    const Pt2 dir = leaving(p, back, 2.5f);
    lo = 1e9f;
    hi = -1.0f;
    for (const Pt2& v : vertsOf(r, k)) {
        const float along = (v.x - end.x) * dir.x + (v.y - end.y) * dir.y;
        if (std::fabs(along) > 0.6f) continue;
        const float across = std::fabs((v.x - end.x) * dir.y - (v.y - end.y) * dir.x);
        lo = (std::min)(lo, across);
        hi = (std::max)(hi, across);
    }
    return hi >= 0;
}

// The merge maps (16 x 12) of one kind (`trade`, `plain`; `other` the other kind's plain band):
//   0: a connection on row 4 (2..6) going on straight as a plain road (7..11): a connection across land nobody owns;
//   1: the connection (2..6) and a plain road turning north-east at (6,4);
//   2: the connection (2..6) ending at a plain road that crosses at (7,4) (north-west and south-east);
//   3: one connection plot (6,4) between plain roads (2..5, 7..10);
//   4: the connection (2..6) into a city at (7,4) whose own route is the other kind (its look off: a plain spoke).
MapIn mergeMap(int which, Band trade, Band plain, Band other)
{
    MapIn m = blank(16, 12);
    if (which == 3) {
        for (int x = 2; x <= 10; ++x) setBand(m, x, 4, x == 6 ? trade : plain);
        return m;
    }
    for (int x = 2; x <= 6; ++x) setBand(m, x, 4, trade);
    int x = 6, y = 4;
    if (which == 0) walkBand(m, x, y, 0, 5, plain);
    if (which == 1) walkBand(m, x, y, 1, 4, plain);
    if (which == 2) {
        setBand(m, 7, 4, plain);
        x = 7;
        walkBand(m, x, y, 2, 3, plain);
        x = 7, y = 4;
        walkBand(m, x, y, 5, 3, plain);
    }
    if (which == 4) {
        setBand(m, 7, 4, other);
        m.plots[4 * 16 + 7].city = kHubCity;
    }
    return m;
}

// Ticket 5698's merge rule on one layout: at every drawn edge between a plot of the connection band `trade` whose piece
// there is drawn in that band (its v rows) and a neighbour that draws its half as one strip (not a connection with lanes),
// the connection piece's end row is one track (a row on the centre line, within tol) as wide as the neighbour's strip
// (drawnHalfWidth, kept within kLaneHalf .. 1 x the connection's half width); at every edge where both halves are lanes the
// end rows keep the gap. Returns the seams checked; *narrowed those of the first kind; *bad those against the rule.
int checkLaneMerges(const MapIn& m, const Network& n, const LayoutOptions& o, const RoadDecals& r, Band trade, int* narrowed,
                    int* bad, const char* what)
{
    *bad = 0;
    *narrowed = 0;
    int checked = 0, printed = 0;
    const float hw = drawnHalfWidth(trade, o);
    for (int y = 0; y < static_cast<int>(m.height); ++y)
        for (int x = 0; x < static_cast<int>(m.width); ++x) {
            const uint32_t i = static_cast<uint32_t>(y) * m.width + static_cast<uint32_t>(x);
            if (m.plots[i].band != trade) continue;
            for (int d = 0; d < kDirs; ++d) {
                int nx, ny;
                if (!(n.edges[i] & (1u << d)) || !neighbour(m, x, y, d, nx, ny)) continue;
                const long k = endingNear(m, r, x, y, d, 0.5f + o.lineJitter);
                if (k < 0 || !drawnInBand(r, static_cast<size_t>(k), trade)) continue;
                const PlotIn& q = m.plots[static_cast<size_t>(ny) * m.width + nx];
                const Band nb = static_cast<Band>(q.band);
                bool nLanes = (nb == kBandRoadTrade || nb == kBandRailTrade) && drawnLanes(nb, o);
                if (q.city == kHubCity) {   // ticket 5354: a city's spoke takes the look of its kind where a connection arrives
                    const Band qt = tradeOfKind(nb);
                    const long kq = endingNear(m, r, nx, ny, (d + 3) % 6, 0.5f + o.lineJitter);
                    nLanes = qt != kBandNone && drawnLanes(qt, o) && kq >= 0 && drawnInBand(r, static_cast<size_t>(kq), qt);
                }
                const Pt2 mid = edgeMiddle(m, x, y, d);
                float lo, hi;
                if (!endRow(r, static_cast<size_t>(k), mid, lo, hi)) continue;
                ++checked;
                bool ok;
                float want;
                if (!nLanes) {
                    ++*narrowed;
                    want = (std::max)(drawnLaneHalf(trade, o) * hw, (std::min)(hw, drawnHalfWidth(nb, o)));   // 5853
                    ok = lo <= 0.15f && std::fabs(hi - want) <= 0.15f;
                } else {
                    want = hw;
                    ok = lo >= (drawnLaneCentre(trade, o) - drawnLaneHalf(trade, o)) * hw - 0.15f && std::fabs(hi - hw) <= 0.15f;
                }
                if (!ok) {
                    ++*bad;
                    if (printed++ < 6)
                        std::printf("  %s: (%d,%d) edge %d to (%d,%d) (band %d): end row %.2f .. %.2f across, want %s %.2f\n", what,
                                    x, y, d, nx, ny, static_cast<int>(nb), lo, hi, nLanes ? "two lanes to" : "one track of",
                                    want);
                }
            }
        }
    return checked;
}

}  // namespace

C5R_TEST(two_lane_connection_narrows_into_a_one_lane_road)
{
    // (1): where a two-lane connection's piece ends on the middle of an edge whose other half is one strip, its two lanes
    // ended square there, beside the one-lane road. At a river bank (5241) they close into one track, which the reporter
    // finds right. Now the same close at such a seam, the one track as wide as the neighbour's strip. Per kind, the five
    // merge maps, tidy and all, lineJitter 0 and 3, the two-lane looks 4-6: every such seam narrowed, every two-lane seam
    // still two lanes, the piece's middle still two lanes; looks 0-3 draw no lanes, so nothing there narrows (the end row
    // keeps the connection's whole width).
    int seams = 0, narrowedAll = 0;
    for (int kind = 0; kind < 2; ++kind) {
        const Band trade = kind ? kBandRailTrade : kBandRoadTrade, plain = kind ? kBandRail : kBandRoad,
                   other = kind ? kBandRoad : kBandRail;
        for (int which = 0; which < 5; ++which) {
            const MapIn m = mergeMap(which, trade, plain, other);
            for (int conn = 0; conn < 2; ++conn) {
                Network n;
                CHECK_OK(buildNetwork(m, n, conn ? Connect::All : Connect::Tidy));
                for (int jit = 0; jit <= 3; jit += 3) {
                    for (int v = 0; v <= 7; ++v) {   // 7: ticket 5853
                        LayoutOptions o = productStyle();
                        o.lineJitter = static_cast<float>(jit);
                        lookOf(v, o, kind);
                        RoadDecals r;
                        CHECK_OK(layOut(m, n, o, r));
                        char what[96];
                        std::snprintf(what, sizeof(what), "kind %d map %d %s jitter %d look %d", kind, which,
                                      conn ? "all" : "tidy", jit, v);
                        const LineCheck lc = checkLines(m, r, 1.0f, &n);
                        CHECK_EQ(lc.overshoots, 0u);
                        if (v < 4) {
                            // no lanes: every end row of a connection piece on a seam keeps the drawn half width
                            const float hw = drawnHalfWidth(trade, o);
                            int bad = 0;
                            for (int d = 0; d < kDirs; ++d) {
                                int nx, ny;
                                if (!(n.edges[4 * 16 + 6] & (1u << d)) || !neighbour(m, 6, 4, d, nx, ny)) continue;
                                const long k = endingNear(m, r, 6, 4, d, 0.5f + o.lineJitter);
                                float lo, hi;
                                if (k >= 0 && drawnInBand(r, static_cast<size_t>(k), trade) &&
                                    endRow(r, static_cast<size_t>(k), edgeMiddle(m, 6, 4, d), lo, hi) && std::fabs(hi - hw) > 0.15f)
                                    ++bad;
                            }
                            if (bad) std::printf("  %s: %d one-strip ends changed width\n", what, bad);
                            CHECK_EQ(bad, 0);
                            continue;
                        }
                        int narrowed = 0, bad = 0;
                        const int c = checkLaneMerges(m, n, o, r, trade, &narrowed, &bad, what);
                        CHECK(c > 0);
                        CHECK(narrowed >= (which == 3 ? 2 : 1));
                        CHECK_EQ(bad, 0);
                        seams += c;
                        narrowedAll += narrowed;
                        // the lanes open again: a connection piece long enough is in the look away from its ends
                        for (size_t k = 0; k < r.decals.size(); ++k) {
                            if (m.plots[r.owner[k]].band != trade || !drawnInBand(r, k, trade)) continue;
                            const std::vector<float> p = lineOf(r, k);
                            float total = 0;
                            for (size_t j = 0; j + 3 < p.size(); j += 2) total += std::hypot(p[j + 2] - p[j], p[j + 3] - p[j + 1]);
                            if (total < 40.0f) continue;
                            if (!inConnectionLook(r, k, trade, o)) {
                                std::printf("  %s: piece %zu of (%u,%u) (%.1f long) not two lanes in its middle\n", what, k,
                                            r.owner[k] % 16, r.owner[k] / 16, total);
                                CHECK(false);
                            }
                        }
                    }
                }
            }
        }
    }
    std::printf("  seams checked: %d, narrowed into one strip: %d\n", seams, narrowedAll);
    CHECK(narrowedAll > 100);
}

C5R_TEST(two_lane_merges_on_random_maps)
{
    // the rule on 5244's random maps (all or about a third of the plots connections, so connections meet plain roads of
    // both kinds everywhere), tidy and all, jitter 0 and 3, both kinds at looks 4 and 6 and one kind alone
    int seams = 0, narrowedAll = 0;
    for (uint32_t seed = 1; seed <= 8; ++seed) {
        MapIn m = randomMap(24, 18, seed * 7919u, 7, 18);
        for (size_t i = 0; i < m.plots.size(); ++i) {
            if (m.plots[i].city) continue;
            if ((seed & 1) == 0 && (i * 2654435761u >> 7) % 3 != 0) continue;
            if (m.plots[i].band == kBandRoad) m.plots[i].band = kBandRoadTrade;
            else if (m.plots[i].band == kBandRail) m.plots[i].band = kBandRailTrade;
        }
        for (int conn = 0; conn < 2; ++conn) {
            Network n;
            CHECK_OK(buildNetwork(m, n, conn ? Connect::All : Connect::Tidy));
            for (int jit = 0; jit <= 3; jit += 3) {
                const int looks[6][2] = {{4, 4}, {6, 6}, {6, 0}, {0, 5}, {7, 7}, {0, 7}};   // 7: ticket 5853
                for (const auto& lk : looks) {
                    LayoutOptions o = productStyle();
                    o.lineJitter = static_cast<float>(jit);
                    lookOf(lk[0], o, 0);
                    lookOf(lk[1], o, 1);
                    RoadDecals r;
                    CHECK_OK(layOut(m, n, o, r));
                    char what[96];
                    std::snprintf(what, sizeof(what), "seed %u %s jitter %d looks %d/%d", seed, conn ? "all" : "tidy", jit, lk[0],
                                  lk[1]);
                    for (int kind = 0; kind < 2; ++kind) {
                        if (!lk[kind]) continue;
                        int narrowed = 0, bad = 0;
                        seams += checkLaneMerges(m, n, o, r, kind ? kBandRailTrade : kBandRoadTrade, &narrowed, &bad, what);
                        CHECK_EQ(bad, 0);
                        narrowedAll += narrowed;
                    }
                    const LineCheck lc = checkLines(m, r, 1.0f, &n);
                    CHECK_EQ(lc.overshoots, 0u);
                }
            }
        }
    }
    std::printf("  random maps: %d seams checked, %d narrowed into one strip\n", seams, narrowedAll);
    CHECK(seams > 200);
    CHECK(narrowedAll > 50);
}

namespace {

// The fort maps (16 x 12) of one kind: a connection from the west (2..5 on row 4) through a fort or citadel at (6,4) (its
// plot in the connection band, as the DLL's set holds it; the hub mark `hub`), leaving it in direction `out` for 4 plots
// (2 north-west: the sudden turn, the two edges next to each other; 1 north-east; 0 east, straight on); `spur`: a plain
// road leaving the fort south-east (3 plots).
MapIn fortMap(Band trade, Band plain, int out, bool spur, uint8_t hub, Band fortBand)
{
    MapIn m = blank(16, 12);
    for (int x = 2; x <= 5; ++x) setBand(m, x, 4, trade);
    setBand(m, 6, 4, fortBand);
    m.plots[4 * 16 + 6].city = hub;
    int x = 6, y = 4;
    walkBand(m, x, y, out, 4, fortBand == trade ? trade : plain);
    if (spur) {
        x = 6, y = 4;
        walkBand(m, x, y, 5, 3, plain);
    }
    return m;
}

}  // namespace

C5R_TEST(connection_turns_inside_a_fort_joined)
{
    // (2): a fort or citadel is a hub (5192): every edge a spoke to its centre. Under Tidy its edges rank first, so where a
    // connection turns through it by 120 degrees the ring rule drops the corner's own edge and both spokes stay; the two
    // spokes ended square at the centre, unjoined (with two lanes four lane ends). Now a fort or citadel on a connection
    // drawn in a look of its own is drawn as any road plot: one through piece from edge to edge with its turn rounded, a
    // plain road off it a spur ending in the near lane. Per kind, the three turns with and without the plain spur, tidy and
    // all, jitter 0 and 3, looks 0-6:
    //   looks 1-6: one fort piece joins the connection's two edges, drawn in the connection band, turning at most 20 degrees
    //   per step of its line, no spur into the gap, no lanes narrowed; looks 0: byte for byte the layout with a city's mark
    //   on the same plot (5192's hub spokes); the same roads all plain through a fort: byte for byte a city's (still a hub).
    int joined = 0;
    for (int kind = 0; kind < 2; ++kind) {
        const Band trade = kind ? kBandRailTrade : kBandRoadTrade, plain = kind ? kBandRail : kBandRoad;
        const int outs[3] = {2, 1, 0};
        for (const int out : outs)
            for (int spur = 0; spur < 2; ++spur) {
                const MapIn m = fortMap(trade, plain, out, spur != 0, kHubFort, trade);
                const MapIn mc = fortMap(trade, plain, out, spur != 0, kHubCity, trade);
                const MapIn pf = fortMap(plain, plain, out, spur != 0, kHubFort, plain);   // plain roads only
                const MapIn pc = fortMap(plain, plain, out, spur != 0, kHubCity, plain);
                for (int conn = 0; conn < 2; ++conn) {
                    Network n, nc, npf, npc;
                    CHECK_OK(buildNetwork(m, n, conn ? Connect::All : Connect::Tidy));
                    CHECK_OK(buildNetwork(mc, nc, conn ? Connect::All : Connect::Tidy));
                    CHECK_OK(buildNetwork(pf, npf, conn ? Connect::All : Connect::Tidy));
                    CHECK_OK(buildNetwork(pc, npc, conn ? Connect::All : Connect::Tidy));
                    const uint8_t fe = n.edges[4 * 16 + 6];
                    CHECK((fe & (1u << 3)) && (fe & (1u << out)));   // the hub keeps both of the connection's edges
                    for (int jit = 0; jit <= 3; jit += 3)
                        for (int v = 0; v <= 6; ++v) {
                            LayoutOptions o = productStyle();
                            o.lineJitter = static_cast<float>(jit);
                            lookOf(v, o.connectionWidth[kind], o.connectionLanes[kind]);
                            RoadDecals r, rc, rpf, rpc;
                            CHECK_OK(layOut(m, n, o, r));
                            CHECK_OK(layOut(pf, npf, o, rpf));
                            CHECK_OK(layOut(pc, npc, o, rpc));
                            char what[96];
                            std::snprintf(what, sizeof(what), "kind %d out %d spur %d %s jitter %d look %d", kind, out, spur,
                                          conn ? "all" : "tidy", jit, v);
                            CHECK(sameDecals(rpf, rpc));   // a plain fort stays a hub
                            const LineCheck lc = checkLines(m, r, 1.0f, &n);
                            CHECK_EQ(lc.overshoots, 0u);
                            if (v == 0) {
                                CHECK_OK(layOut(mc, nc, o, rc));
                                CHECK(sameDecals(r, rc));   // the defaults: 5192's spokes
                                continue;
                            }
                            // one fort piece ending on both of the connection's edges
                            const Pt2 a = edgeMiddle(m, 6, 4, 3), b = edgeMiddle(m, 6, 4, out);
                            const float tol = 0.5f + o.lineJitter;
                            long piece = -1;
                            for (size_t k = 0; k < r.decals.size(); ++k) {
                                if (r.owner[k] != 4 * 16 + 6) continue;
                                const std::vector<float> p = lineOf(r, k);
                                const size_t e = p.size() - 2;
                                const bool fa = std::hypot(p[0] - a.x, p[1] - a.y) < tol || std::hypot(p[e] - a.x, p[e + 1] - a.y) < tol;
                                const bool fb = std::hypot(p[0] - b.x, p[1] - b.y) < tol || std::hypot(p[e] - b.x, p[e + 1] - b.y) < tol;
                                if (fa && fb) piece = static_cast<long>(k);
                            }
                            if (piece < 0) {
                                std::printf("  %s: no fort piece joins its edges 3 and %d (%u decals on the fort)\n", what, out,
                                            decalsOf(r, 4 * 16 + 6));
                                CHECK(false);
                                continue;
                            }
                            ++joined;
                            CHECK(drawnInBand(r, static_cast<size_t>(piece), trade));
                            // the turn rounded: no corner in its line
                            const std::vector<float> p = lineOf(r, static_cast<size_t>(piece));
                            float worst = 0;
                            for (size_t j = 2; j + 3 < p.size(); j += 2) {
                                const float ux = p[j] - p[j - 2], uy = p[j + 1] - p[j - 1], wx = p[j + 2] - p[j], wy = p[j + 3] - p[j + 1];
                                const float lu = std::hypot(ux, uy), lw = std::hypot(wx, wy);
                                if (lu < 1e-4f || lw < 1e-4f) continue;
                                const float cs = (std::max)(-1.0f, (std::min)(1.0f, (ux * wx + uy * wy) / (lu * lw)));
                                worst = (std::max)(worst, std::acos(cs) * 57.29578f);
                            }
                            if (worst > 20.0f) std::printf("  %s: the fort's line turns %.1f degrees in one step\n", what, worst);
                            CHECK(worst <= 20.0f);
                            // a plain road off it ends in the near lane (5244's rule), out of the gap
                            int bad = 0;
                            checkSpurEnds(m, o, r, &bad, what);
                            CHECK_EQ(bad, 0);
                            // its seams with the connection: two lanes on both sides keep the gap (no narrowing)
                            if (drawnLanes(trade, o)) {
                                int narrowed = 0;
                                checkLaneMerges(m, n, o, r, trade, &narrowed, &bad, what);
                                CHECK_EQ(bad, 0);
                                CHECK_EQ(narrowed, 0);
                            }
                        }
                }
            }
    }
    std::printf("  fort turns joined: %d\n", joined);
    CHECK(joined > 100);
}

// ---- ticket 5759 (fork #103, 2026-12-18, 0.1b9h1, Tidy): a city connection never ends mid-way ----
// "I don't think a City-Connection should ever end like this, even on Tidy settings. I guess here the two tiles are
// equidistant, and both get city-connection status, but only 1 route is drawn due to Tidy"; "when the connection is
// completed to the east it corrects". Rebuilt from these words; the reporter's pictures were not opened.
namespace {

bool isTrade(const PlotIn& p) { return p.band == kBandRoadTrade || p.band == kBandRailTrade; }
bool onConn(const PlotIn& p) { return isTrade(p) || p.city != kHubNone; }
size_t at(const MapIn& m, int x, int y) { return static_cast<size_t>(y) * m.width + x; }

// The same roads with no connection: the network of Tidy before 5759 (the ring rule and its rank read road or railroad and
// the hubs, never the connection).
MapIn withoutConnections(MapIn m)
{
    for (PlotIn& p : m.plots) p.band = p.band == kBandRoadTrade ? kBandRoad : p.band == kBandRailTrade ? kBandRail : p.band;
    return m;
}

// The connection plots where the drawn connection ends mid-way: fewer than two drawn edges to plots that carry one, though
// two of the neighbours that do are not next to each other (a path can run through the plot); or one drawn edge in all and
// a left-out one to a plot that carries one, or to a plain route plot not next to the drawn neighbour.
std::set<uint32_t> midwayEnds(const MapIn& m, const Network& n)
{
    std::set<uint32_t> out;
    for (uint32_t i = 0; i < m.plots.size(); ++i) {
        if (!isTrade(m.plots[i]) || m.plots[i].city == kHubCity) continue;
        std::vector<int> conn, plain;
        int drawn = 0, drawnConn = 0, last = -1;
        for (int d = 0; d < kDirs; ++d) {
            int nx, ny;
            if (!neighbour(m, static_cast<int>(i % m.width), static_cast<int>(i / m.width), d, nx, ny)) continue;
            const PlotIn& q = m.plots[at(m, nx, ny)];
            if (q.band == kBandNone) continue;
            (onConn(q) ? conn : plain).push_back(d);
            if (!(n.edges[i] & (1u << d))) continue;
            ++drawn;
            last = d;
            if (onConn(q)) ++drawnConn;
        }
        auto apart = [](int a, int b) { return (a - b + 6) % 6 >= 2 && (b - a + 6) % 6 >= 2; };
        bool through = false, leftOut = false;
        for (int a : conn)
            for (int b : conn) through = through || apart(a, b);
        for (int a : conn) leftOut = leftOut || !(n.edges[i] & (1u << a));
        for (int a : plain) leftOut = leftOut || (!(n.edges[i] & (1u << a)) && last >= 0 && apart(a, last));
        if (drawnConn < 2 && (through || (drawn == 1 && leftOut))) out.insert(i);
    }
    return out;
}

// per plot that carries a connection, its group along the drawn edges between such plots (-1 elsewhere)
std::vector<int> drawnGroups(const MapIn& m, const Network& n)
{
    std::vector<int> g(m.plots.size(), -1);
    int next = 0;
    for (size_t s = 0; s < m.plots.size(); ++s) {
        if (g[s] >= 0 || m.plots[s].band == kBandNone || !onConn(m.plots[s])) continue;
        std::vector<size_t> stack(1, s);
        g[s] = next;
        while (!stack.empty()) {
            const size_t i = stack.back();
            stack.pop_back();
            for (int d = 0; d < kDirs; ++d) {
                int nx, ny;
                if (!(n.edges[i] & (1u << d)) || !neighbour(m, static_cast<int>(i % m.width), static_cast<int>(i / m.width), d, nx, ny)) continue;
                const size_t j = at(m, nx, ny);
                if (g[j] >= 0 || !onConn(m.plots[j])) continue;
                g[j] = next;
                stack.push_back(j);
            }
        }
        ++next;
    }
    return g;
}

// neighbouring plots on a connection (one of them a connection plot) in two drawn groups
int splitPairs(const MapIn& m, const Network& n)
{
    const std::vector<int> g = drawnGroups(m, n);
    int c = 0;
    for (size_t i = 0; i < m.plots.size(); ++i)
        for (int d = 0; d < 3; ++d) {
            int nx, ny;
            if (g[i] < 0 || !neighbour(m, static_cast<int>(i % m.width), static_cast<int>(i / m.width), d, nx, ny)) continue;
            const size_t j = at(m, nx, ny);
            if (g[j] >= 0 && g[j] != g[i] && (isTrade(m.plots[i]) || isTrade(m.plots[j]))) ++c;
        }
    return c;
}

// The network with connections against the one before 5759: no edge gone, and each new edge at a plot where the connection
// ended mid-way before, or between two groups the drawn connection had fallen into. Returns the new edges.
int checkOnlyMended(const MapIn& m, const Network& before, const Network& n, int* bad, const char* what)
{
    *bad = 0;
    const std::set<uint32_t> ends = midwayEnds(m, before);
    const std::vector<int> g = drawnGroups(m, before);
    int added = 0;
    for (uint32_t i = 0; i < m.plots.size(); ++i) {
        if (before.edges[i] & ~n.edges[i]) ++*bad;
        for (int d = 0; d < 3; ++d) {
            int nx, ny;
            if (!(n.edges[i] & ~before.edges[i] & (1u << d)) || !neighbour(m, static_cast<int>(i % m.width), static_cast<int>(i / m.width), d, nx, ny)) continue;
            ++added;
            const uint32_t j = static_cast<uint32_t>(at(m, nx, ny));
            if (ends.count(i) || ends.count(j) || (g[i] >= 0 && g[j] >= 0 && g[i] != g[j])) continue;
            ++*bad;
            std::printf("  %s: edge (%u,%u)-(%d,%d) drawn anew where no connection ended\n", what, i % m.width, i / m.width, nx, ny);
        }
    }
    return added;
}

// the layout of network n is clean at looks 0, 1 and 6: no crossing, no loose end, no straight stop; 5169's piece rule
void checkDrawn(const MapIn& m, const Network& n, const char* what)
{
    for (int v : {0, 1, 6}) {
        LayoutOptions o = variantE();
        lookOf(v, o.connectionWidth[0], o.connectionLanes[0]);
        lookOf(v, o.connectionWidth[1], o.connectionLanes[1]);
        RoadDecals r;
        CHECK_OK(layOut(m, n, o, r));
        const LineCheck lc = checkLines(m, r, 1.0f, &n);
        if (lc.crossings || lc.overshoots || lc.abruptEnds)
            std::printf("  %s look %d: %u crossings, %u overshoots, %u abrupt ends\n", what, v, lc.crossings, lc.overshoots, lc.abruptEnds);
        CHECK_EQ(lc.crossings, 0u);
        CHECK_EQ(lc.overshoots, 0u);
        CHECK_EQ(lc.abruptEnds, 0u);
    }
}

// Two equally long ways round, both in the connection set: from A, `len` + 1 steps in direction d and one in d + 1, in two
// rows. Way 1 turns at the end (A, lower row, B), way 2 at the start (A, upper row, B); len 1 is the reporter's "two tiles
// equidistant": the rhombus A, X1, X2, B. `ends`: 0 the connection arrives from a city three plots behind A and goes on
// from B to a city; 1 B is the city; 2 A is the city; 3 B and the road on from it are plain (plots nobody owns).
struct TwoWays {
    MapIn m;
    std::vector<int> ring;   // the plots of both ways in order around (x, y pairs)
};

TwoWays twoWays(int d, int len, int ends, Band trade, Band plain)
{
    TwoWays t;
    t.m = blank(30, 26);
    MapIn& m = t.m;
    const int up = (d + 1) % 6, back = (d + 3) % 6, down = (d + 4) % 6;
    int x = 14, y = 12;
    auto go = [&](int dir, Band b) {
        walkBand(m, x, y, dir, 1, b);
        t.ring.push_back(x);
        t.ring.push_back(y);
    };
    setBand(m, x, y, trade);
    t.ring = {x, y};
    for (int k = 0; k < len; ++k) go(d, trade);
    go(up, ends == 3 ? plain : trade);   // B
    const int bx = x, by = y;
    for (int k = 0; k < len; ++k) go(back, trade);
    walkBand(m, x, y, down, 1, trade);   // back on A
    CHECK(x == 14 && y == 12);
    auto city = [&](int cx, int cy) {
        setBand(m, cx, cy, plain);
        m.plots[at(m, cx, cy)].city = kHubCity;
    };
    if (ends == 2) city(14, 12);
    else {
        walkBand(m, x, y, back, 3, trade);
        walkBand(m, x, y, back, 1, plain);
        city(x, y);
    }
    if (ends == 1) city(bx, by);
    else {
        x = bx;
        y = by;
        walkBand(m, x, y, d, 3, ends == 3 ? plain : trade);
        walkBand(m, x, y, d, 1, plain);
        city(x, y);
    }
    return t;
}

// A random network with the connection set as the DLL fills it (CvCityConnections.cpp): randomMap's roads and cities, and
// for every two cities the roads join one shortest path over route plots, its plots but the cities in their kind's
// connection band. Ties between equally long paths fall by the order the directions are tried in, another one per pair.
// `dense`: many roads and cities, else few (most paths then have no second way).
MapIn connectedMap(uint32_t w, uint32_t h, uint32_t seed, bool wrap, bool dense, std::vector<std::vector<uint32_t>>& paths)
{
    MapIn m = randomMap(w, h, seed * 7919u, dense ? 10 : 4, 22);
    m.wrapX = wrap;
    for (uint32_t k = 0; k < (dense ? 24u : 4u); ++k) {   // some more cities, so that several paths share the roads
        PlotIn& p = m.plots[((seed * 131u + k) * 2654435761u >> 5) % m.plots.size()];
        if (p.band != kBandNone) p.city = kHubCity;
    }
    paths.clear();
    std::vector<uint32_t> cities;
    for (uint32_t i = 0; i < m.plots.size(); ++i)
        if (m.plots[i].city) cities.push_back(i);
    for (size_t a = 0; a < cities.size(); ++a)
        for (size_t b = a + 1; b < cities.size(); ++b) {
            const uint32_t turn = seed * 31u + static_cast<uint32_t>(a * 7 + b * 3);
            std::vector<int64_t> from(m.plots.size(), -1);
            std::vector<uint32_t> queue(1, cities[a]);
            from[cities[a]] = cities[a];
            for (size_t q = 0; q < queue.size() && from[cities[b]] < 0; ++q)
                for (int k = 0; k < kDirs; ++k) {
                    const int d = static_cast<int>((turn % 6u + static_cast<uint32_t>((turn / 6u) % 2u ? k : 6 - k)) % 6u);
                    int nx, ny;
                    if (!neighbour(m, static_cast<int>(queue[q] % w), static_cast<int>(queue[q] / w), d, nx, ny)) continue;
                    const size_t j = at(m, nx, ny);
                    if (m.plots[j].band == kBandNone || from[j] >= 0) continue;
                    from[j] = queue[q];
                    queue.push_back(static_cast<uint32_t>(j));
                }
            if (from[cities[b]] < 0) continue;
            std::vector<uint32_t> p(1, cities[b]);
            while (p.back() != cities[a]) p.push_back(static_cast<uint32_t>(from[p.back()]));
            paths.push_back(p);
        }
    for (const std::vector<uint32_t>& p : paths)
        for (uint32_t i : p) {
            PlotIn& q = m.plots[i];
            if (!q.city) q.band = isRail(static_cast<Band>(q.band)) ? kBandRailTrade : kBandRoadTrade;
        }
    return m;
}

}  // namespace

C5R_TEST(connection_by_two_equal_ways_never_ends_midway)
{
    // Before, the ring rule dropped one of the two ways' edges (the ring encloses no plot without a route), so one way
    // stopped at its last plot's centre: the plot X1 or X2 of the rhombus, the end of a row for longer ways. Now that edge
    // is drawn again and both ways run through; nothing else of the network moves. All six directions, ways of 1 to 4
    // steps, the four kinds of ends, roads and railroads.
    int mended = 0;
    for (int kind = 0; kind < 2; ++kind) {
        const Band trade = kind ? kBandRailTrade : kBandRoadTrade, plain = kind ? kBandRail : kBandRoad;
        for (int d = 0; d < kDirs; ++d)
            for (int len = 1; len <= 4; ++len)
                for (int ends = 0; ends < 4; ++ends) {
                    const TwoWays t = twoWays(d, len, ends, trade, plain);
                    const MapIn& m = t.m;
                    char what[96];
                    std::snprintf(what, sizeof(what), "kind %d direction %d length %d ends %d", kind, d, len, ends);
                    Network before, n;
                    CHECK_OK(buildNetwork(withoutConnections(m), before));
                    CHECK_OK(buildNetwork(m, n));
                    const std::set<uint32_t> was = midwayEnds(m, before), is = midwayEnds(m, n);
                    // the reported fault, on the network of before (ends 3: the upper row's last plot too, below)
                    CHECK_EQ(was.size(), ends == 3 && len > 1 ? 2u : 1u);
                    if (!is.empty())
                        std::printf("  %s: the connection ends mid-way at (%u,%u) (edges 0x%02x)\n", what, *is.begin() % m.width,
                                    *is.begin() / m.width, n.edges[*is.begin()]);
                    CHECK_EQ(is.size(), 0u);
                    CHECK_EQ(splitPairs(m, n), 0);
                    int bad = 0;
                    const int added = checkOnlyMended(m, before, n, &bad, what);
                    CHECK_EQ(bad, 0);
                    CHECK_EQ(n.reopened, static_cast<uint32_t>(added));
                    CHECK_EQ(n.candidateEdges - n.rejected, static_cast<uint32_t>(edgeCount(n)));
                    checkDrawn(m, n, what);
                    mended += added;
                    if (ends == 3 && len > 1) {
                        // two rows reaching plain plots: the upper row's last plot runs on over the plain B, but the map
                        // cannot tell B from a plain branch off a connection that ends there, so it counts as an end and
                        // gets a rung to the lower row (with RoadConnectionAnyOwner 1 B is marked: ends 0)
                        CHECK(added == 1 || added == 2);
                        continue;
                    }
                    // both ways drawn all round, no rung between them
                    int gaps = 0, inRing = 0;
                    const size_t np = t.ring.size() / 2;
                    std::set<uint32_t> ring;
                    for (size_t k = 0; k < np; ++k) ring.insert(static_cast<uint32_t>(at(m, t.ring[2 * k], t.ring[2 * k + 1])));
                    for (size_t k = 0; k < np; ++k) {
                        const int x = t.ring[2 * k], y = t.ring[2 * k + 1];
                        const size_t j = (k + 1) % np;
                        const int to = dirTo(m, x, y, t.ring[2 * j], t.ring[2 * j + 1]);
                        CHECK(to >= 0);
                        if (!(n.edges[at(m, x, y)] & (1u << to))) ++gaps;
                        for (int e = 0; e < kDirs; ++e) {
                            int nx, ny;
                            if ((n.edges[at(m, x, y)] & (1u << e)) && neighbour(m, x, y, e, nx, ny) && ring.count(static_cast<uint32_t>(at(m, nx, ny)))) ++inRing;
                        }
                    }
                    CHECK_EQ(gaps, 0);
                    CHECK_EQ(inRing, static_cast<int>(2 * np));
                    CHECK_EQ(added, 1);
                    // the drawn pieces: at looks 1-6 every plot of both ways but the cities has a piece joining two edges
                    // of the connection, in its look (5169's rule)
                    for (int v = 1; v <= 6 && ends != 3; ++v) {
                        LayoutOptions o = variantE();
                        lookOf(v, o.connectionWidth[kind], o.connectionLanes[kind]);
                        RoadDecals r;
                        CHECK_OK(layOut(m, n, o, r));
                        checkBranchRule(m, n, o, r, &bad, what);
                        CHECK_EQ(bad, 0);
                    }
                    // all connections draws every edge as before
                    Network all, allPlain;
                    CHECK_OK(buildNetwork(m, all, Connect::All));
                    CHECK_OK(buildNetwork(withoutConnections(m), allPlain, Connect::All));
                    CHECK(all.edges == allPlain.edges);
                    CHECK_EQ(all.reopened, 0u);
                }
    }
    std::printf("  two equal ways: %d left-out edges drawn again\n", mended);
}

C5R_TEST(connection_completed_at_the_end_is_as_before)
{
    // The reporter's second picture: with the connection led on from the tile where it ended (here a road of three plots to
    // another city, away from the two ways), it came right by itself. So it does here on the network of before, and the
    // rule of 5759 then changes nothing: the rhombus is drawn as one line through all four plots (the two middle tiles
    // joined to each other), the branch leaving from the tile that had been the end.
    for (int kind = 0; kind < 2; ++kind) {
        const Band trade = kind ? kBandRailTrade : kBandRoadTrade, plain = kind ? kBandRail : kBandRoad;
        for (int d = 0; d < kDirs; ++d) {
            TwoWays t = twoWays(d, 1, 0, trade, plain);
            Network before, n;
            CHECK_OK(buildNetwork(withoutConnections(t.m), before));
            const std::set<uint32_t> was = midwayEnds(t.m, before);
            CHECK_EQ(was.size(), 1u);
            if (was.size() != 1) continue;
            int x = static_cast<int>(*was.begin() % t.m.width), y = static_cast<int>(*was.begin() / t.m.width);
            const bool lower = x == t.ring[2] && y == t.ring[3];   // X1, else X2
            const int out = (d + (lower ? 5 : 2)) % 6;
            walkBand(t.m, x, y, out, 3, trade);
            walkBand(t.m, x, y, out, 1, plain);
            t.m.plots[at(t.m, x, y)].city = kHubCity;
            CHECK_OK(buildNetwork(withoutConnections(t.m), before));
            CHECK_OK(buildNetwork(t.m, n));
            CHECK_EQ(midwayEnds(t.m, before).size(), 0u);
            CHECK(n.edges == before.edges);
            CHECK_EQ(n.reopened, 0u);
            const int x1 = t.ring[2], y1 = t.ring[3], x2 = t.ring[6], y2 = t.ring[7];
            CHECK((n.edges[at(t.m, x1, y1)] & (1u << dirTo(t.m, x1, y1, x2, y2))) != 0);
            checkDrawn(t.m, n, "completed");
        }
    }
}

C5R_TEST(tidy_never_breaks_a_connection_on_random_maps)
{
    // The property on random road networks with the connection set as the DLL fills it (a shortest path per pair of
    // cities), and on the same roads with a third, or all, of the plots marked: no connection ends mid-way, every two
    // neighbours on a path are joined along the connection, each path plot has two drawn edges of it; and against the
    // network before 5759 no edge is gone, every new one mends such a place, and a map without one keeps its decals.
    int maps = 0, changed = 0, pathPlots = 0, endsBefore = 0, splitsBefore = 0, added = 0, addedDll = 0;
    for (uint32_t seed = 1; seed <= 120; ++seed) {
        std::vector<std::vector<uint32_t>> paths;
        const MapIn dll = connectedMap(26, 20, seed, (seed & 1) != 0, seed <= 60, paths);
        for (int marks = 0; marks < (seed <= 24 ? 3 : 1); ++marks) {
            MapIn m = dll;
            if (marks) {   // not a set of paths: every plot (2) or a third of them (1)
                m = withoutConnections(dll);
                for (size_t i = 0; i < m.plots.size(); ++i) {
                    PlotIn& p = m.plots[i];
                    if (p.city || (marks == 1 && (i * 2654435761u >> 7) % 3 != 0)) continue;
                    p.band = p.band == kBandRoad ? kBandRoadTrade : p.band == kBandRail ? kBandRailTrade : p.band;
                }
            }
            char what[64];
            std::snprintf(what, sizeof(what), "seed %u marks %d", seed, marks);
            Network before, n, again;
            CHECK_OK(buildNetwork(withoutConnections(m), before));
            CHECK_OK(buildNetwork(m, n));
            CHECK_OK(buildNetwork(m, again));
            CHECK(n.edges == again.edges);
            ++maps;
            const std::set<uint32_t> was = midwayEnds(m, before), is = midwayEnds(m, n);
            const int splitWas = splitPairs(m, before), splitIs = splitPairs(m, n);
            endsBefore += static_cast<int>(was.size());
            splitsBefore += splitWas;
            if (!is.empty() || splitIs)
                std::printf("  %s: %zu ends mid-way (first plot %u), %d split pairs\n", what, is.size(), is.empty() ? 0u : *is.begin(), splitIs);
            CHECK_EQ(is.size(), 0u);
            CHECK_EQ(splitIs, 0);
            int bad = 0;
            const int add = checkOnlyMended(m, before, n, &bad, what);
            CHECK_EQ(bad, 0);
            CHECK_EQ(n.reopened, static_cast<uint32_t>(add));
            CHECK_EQ(n.rejected + n.reopened, before.rejected);
            CHECK(countEmptyFaces(m, n) <= n.reopened);
            added += add;
            if (!marks) addedDll += add;
            changed += add ? 1 : 0;
            if (was.empty() && !splitWas) CHECK(n.edges == before.edges);
            if (!marks) {
                const std::vector<int> g = drawnGroups(m, n);
                for (const std::vector<uint32_t>& p : paths)
                    for (size_t k = 1; k < p.size(); ++k) {
                        if (!isTrade(m.plots[p[k]]) && !isTrade(m.plots[p[k - 1]])) continue;   // two cities side by side
                        CHECK(g[p[k]] >= 0 && g[p[k]] == g[p[k - 1]]);
                        if (!isTrade(m.plots[p[k]])) continue;
                        ++pathPlots;
                        int along = 0;
                        for (int d = 0; d < kDirs; ++d) {
                            int nx, ny;
                            if ((n.edges[p[k]] & (1u << d)) && neighbour(m, static_cast<int>(p[k] % m.width), static_cast<int>(p[k] / m.width), d, nx, ny) &&
                                onConn(m.plots[at(m, nx, ny)]))
                                ++along;
                        }
                        if (along < 2) std::printf("  %s: path plot (%u,%u) has %d drawn edges along the connection\n", what, p[k] % m.width, p[k] / m.width, along);
                        CHECK(along >= 2);
                    }
            }
            if (seed <= 24) checkDrawn(m, n, what);
        }
    }
    std::printf("  random maps: %d, of them %d changed; before: %d mid-way ends, %d split pairs; edges drawn again %d (%d on the "
                "%d maps of shortest paths); path plots checked %d\n",
                maps, changed, endsBefore, splitsBefore, added, addedDll, 120, pathPlots);
    CHECK(pathPlots > 1000);
    CHECK(endsBefore > 20);   // the maps do hold the case
    CHECK(changed < maps);    // and maps without it
}

// ---- ticket 5763 (fork #103, 2026-12-18 11:25 and 11:33, 0.1b9h1, Tidy): river ends beside another route, his three shapes ----
namespace {

int bitsOf(uint8_t v)
{
    int c = 0;
    for (; v; v = static_cast<uint8_t>(v & (v - 1))) ++c;
    return c;
}

uint32_t mix2(uint32_t a, uint32_t b)
{
    uint32_t h = a * 2654435761u ^ (b + 0x9E3779B9u) * 2246822519u;
    h ^= h >> 15;
    h *= 3266489917u;
    return h ^ (h >> 13);
}

// The river edges of plot i towards plots without a route: how near one of its pieces' ends comes to riverGap short of the
// middle of one (|distance - riverGap|, iso samples; 1e9 without such an edge or piece).
float offTheBank(const MapIn& m, const RoadDecals& r, const LayoutOptions& o, uint32_t i)
{
    const int x = static_cast<int>(i % m.width), y = static_cast<int>(i / m.width);
    float best = 1e9f;
    for (int d = 0; d < kDirs; ++d) {
        int nx, ny;
        if (!riverOn(m, x, y, d) || !neighbour(m, x, y, d, nx, ny) || m.plots[at(m, nx, ny)].band != kBandNone) continue;
        float cx, cy;
        isoCentreOf(x, y, cx, cy);
        static const float kX[6] = {32, 16, -16, -32, -16, 16}, kY[6] = {0, 32, 32, 0, -32, -32};
        const float mx = cx + kX[d], my = cy + kY[d] * kIsoY;   // not edgeMiddle: right across the wrapped seam too
        for (size_t k = 0; k < r.decals.size(); ++k) {
            if (r.owner[k] != i) continue;
            const std::vector<float> p = lineOf(r, k);
            for (size_t e : {static_cast<size_t>(0), p.size() - 2})
                best = (std::min)(best, std::fabs(std::hypot(p[e] - mx, p[e + 1] - my) - o.riverGap));
        }
    }
    return best;
}

int drawnAlong(const MapIn& m, const Network& n, uint32_t i)
{
    int c = 0;
    for (int d = 0; d < kDirs; ++d) {
        int nx, ny;
        if ((n.edges[i] & (1u << d)) && neighbour(m, static_cast<int>(i % m.width), static_cast<int>(i / m.width), d, nx, ny) && onConn(m.plots[at(m, nx, ny)])) ++c;
    }
    return c;
}

// The river on the edge of (x, y) in direction d, marked as the producer does (on the plots of the edge with a route).
void riverEdge(MapIn& m, int x, int y, int d)
{
    if (m.plots[at(m, x, y)].band != kBandNone) m.plots[at(m, x, y)].river |= static_cast<uint8_t>(1u << d);
    int nx, ny;
    if (neighbour(m, x, y, d, nx, ny) && m.plots[at(m, nx, ny)].band != kBandNone)
        m.plots[at(m, nx, ny)].river |= static_cast<uint8_t>(1u << ((d + 3) % 6));
}

LayoutOptions looks(int road, int rail)
{
    LayoutOptions o = productStyle();
    lookOf(road, o.connectionWidth[0], o.connectionLanes[0]);
    lookOf(rail, o.connectionWidth[1], o.connectionLanes[1]);
    return o;
}

// randomMap's roads and cities with two rivers across the map and the connection set as the DLL fills it: per pair of
// cities one shortest path over route plots, and where there is none one that may also step along a river, between two route
// plots on the same river two or more plots apart (CvAStar.cpp AddCityConnectionRiverConnections). hop: per plot whether a
// path leaves or enters it by river.
MapIn riverMap(uint32_t w, uint32_t h, uint32_t seed, std::vector<std::vector<uint32_t>>& paths, std::vector<uint8_t>& hop)
{
    MapIn m = randomMap(w, h, seed * 6271u + 5u, 30, 3);   // many short roads: most pairs of cities need the river
    for (uint32_t k = 0; k < 60; ++k) {
        PlotIn& p = m.plots[((seed * 97u + k) * 2654435761u >> 6) % m.plots.size()];
        if (p.band != kBandNone) p.city = kHubCity;
    }
    // a river runs between rows y and y + 1 from column a to column b: the north-east and north-west edges of the row below
    std::vector<uint8_t> onRiver[2];
    for (int k = 0; k < 2; ++k) {
        onRiver[k].assign(m.plots.size(), 0);
        const int y = static_cast<int>(3 + k * (h / 2) + mix2(seed, static_cast<uint32_t>(k)) % (h / 2 - 5));
        const int a = static_cast<int>(mix2(seed, 7u + k) % (w / 3)), b = static_cast<int>(w - 1 - mix2(seed, 9u + k) % (w / 3));
        for (int x = a; x <= b; ++x)
            for (int d = 1; d <= 2; ++d) {
                int nx, ny;
                if (!neighbour(m, x, y, d, nx, ny)) continue;
                riverEdge(m, x, y, d);
                onRiver[k][at(m, x, y)] = onRiver[k][at(m, nx, ny)] = 1;
            }
    }
    paths.clear();
    hop.assign(m.plots.size(), 0);
    std::vector<uint32_t> cities;
    for (uint32_t i = 0; i < m.plots.size(); ++i)
        if (m.plots[i].city) cities.push_back(i);
    for (size_t a = 0; a < cities.size(); ++a)
        for (size_t b = a + 1; b < cities.size(); ++b)
            for (int byRiver = 0; byRiver < 2; ++byRiver) {
                const uint32_t turn = seed * 31u + static_cast<uint32_t>(a * 7 + b * 3);
                std::vector<int64_t> from(m.plots.size(), -1);
                std::vector<uint32_t> queue(1, cities[a]);
                from[cities[a]] = cities[a];
                for (size_t q = 0; q < queue.size() && from[cities[b]] < 0; ++q) {
                    const int x = static_cast<int>(queue[q] % w), y = static_cast<int>(queue[q] / w);
                    auto visit = [&](size_t j) {
                        if (m.plots[j].band == kBandNone || from[j] >= 0) return;
                        from[j] = queue[q];
                        queue.push_back(static_cast<uint32_t>(j));
                    };
                    for (int k = 0; k < kDirs; ++k) {
                        int nx, ny;
                        if (neighbour(m, x, y, static_cast<int>((turn + (turn & 64u ? k : 6 - k)) % 6u), nx, ny)) visit(at(m, nx, ny));
                    }
                    for (int k = 0; k < 2 && byRiver; ++k) {
                        if (!onRiver[k][queue[q]]) continue;
                        for (size_t j = 0; j < m.plots.size(); ++j) {
                            const size_t jj = turn & 1u ? j : m.plots.size() - 1 - j;
                            if (onRiver[k][jj] && hexDist(x, y, static_cast<int>(jj % w), static_cast<int>(jj / w)) >= 2) visit(jj);
                        }
                    }
                }
                if (from[cities[b]] < 0) continue;
                std::vector<uint32_t> p(1, cities[b]);
                while (p.back() != cities[a]) {
                    const uint32_t i = p.back(), j = static_cast<uint32_t>(from[i]);
                    if (hexDist(static_cast<int>(i % w), static_cast<int>(i / w), static_cast<int>(j % w), static_cast<int>(j / w)) >= 2)
                        hop[i] = hop[j] = 1;
                    p.push_back(j);
                }
                paths.push_back(p);
                break;
            }
    for (const std::vector<uint32_t>& p : paths)
        for (uint32_t i : p) {
            PlotIn& q = m.plots[i];
            if (!q.city) q.band = isRail(static_cast<Band>(q.band)) ? kBandRailTrade : kBandRoadTrade;
        }
    return m;
}

}  // namespace

C5R_TEST(connection_by_river_with_another_route_beside_it_reaches_the_river)
{
    // The reporter's first picture (Marrakech): a road leaves a city, and at its second plot K it parts into two ends side by
    // side, E1 straight on and E2 on one side, both next to a river that runs past them. Both are in the DLL's set (two
    // equally near ways to the river). 5244's rule led a dead end on to the river only without any other route neighbour,
    // and since 5759 the two ends were joined to each other, a triangle with nothing in it and no road to the river.
    // Cases: 0 both at the river; 1 E2 not at the river (it is joined to E1, which still reaches the river); 2 E2 a plain
    // road (a side road next to both). 3 only the river between E1 and E2: a crossing, joined, no road along it; 4 a plot at
    // the river that no road reaches (the connection arrives and leaves by river).
    int reached = 0;
    for (int kind = 0; kind < 2; ++kind) {
        const Band trade = kind ? kBandRailTrade : kBandRoadTrade, plain = kind ? kBandRail : kBandRoad;
        for (int d = 0; d < kDirs; ++d)
            for (int side : {1, 5})
                for (int cs = 0; cs < 5; ++cs)
                    for (int v : {0, 1, 4, 6}) {
                        MapIn m = blank(20, 18);
                        int x = 9, y = 8;
                        if (cs == 4) setBand(m, x, y, trade);
                        else {
                            setBand(m, x, y, plain);
                            m.plots[at(m, x, y)].city = kHubCity;
                            walkBand(m, x, y, d, 1, trade);   // K
                        }
                        const int kx = x, ky = y;
                        int x2 = x, y2 = y;
                        if (cs != 4) {
                            walkBand(m, x, y, d, 1, trade);   // E1
                            walkBand(m, x2, y2, (d + side) % 6, 1, cs == 2 ? plain : trade);   // E2
                        }
                        const int e12 = cs == 4 ? -1 : dirTo(m, x, y, x2, y2);
                        if (cs == 3) riverEdge(m, x, y, e12);
                        else riverEdge(m, x, y, d);
                        if (cs == 0) riverEdge(m, x2, y2, d);
                        const uint32_t i1 = static_cast<uint32_t>(at(m, x, y)), i2 = static_cast<uint32_t>(at(m, x2, y2));
                        const LayoutOptions o = looks(kind ? 0 : v, kind ? v : 0);
                        Network n, n0;
                        RoadDecals r, r0;
                        CHECK_OK(produce(m, o, n, r));
                        CHECK_OK(buildNetwork(m, n0));
                        char what[96];
                        std::snprintf(what, sizeof(what), "kind %d direction %d side %d case %d look %d", kind, d, side, cs, v);
                        if (v == 0) {   // the network and the layout as without this ticket's rule
                            CHECK(n.edges == n0.edges);
                            MapIn dry = m;
                            if (cs != 3)
                                for (PlotIn& p : dry.plots) p.river = 0;
                            CHECK_OK(layOut(dry, n0, o, r0));
                            CHECK(sameDecals(r, r0));
                            continue;
                        }
                        const bool want1 = cs != 3, want2 = cs == 0;
                        const float off1 = offTheBank(m, r, o, i1), off2 = offTheBank(m, r, o, i2);
                        if ((off1 < 0.1f) != want1 || (i2 != i1 && (off2 < 0.1f) != want2))
                            std::printf("  %s: E1 (%d,%d) %.2f, E2 (%d,%d) %.2f from where the river's bank is\n", what, x, y, off1, x2, y2, off2);
                        CHECK((off1 < 0.1f) == want1);
                        if (i2 != i1) CHECK((off2 < 0.1f) == want2);
                        reached += off1 < 0.1f;
                        if (cs == 0) {   // both reached over two edges, never the closed triangle K, E1, E2
                            const uint8_t ek = n.edges[at(m, kx, ky)];
                            CHECK_EQ(((ek >> d) & 1) + ((ek >> ((d + side) % 6)) & 1) + ((n.edges[i1] >> e12) & 1), 2);
                        }
                        if (cs == 1 || cs == 3) CHECK((n.edges[i1] & (1u << e12)) != 0);
                        const LineCheck lc = checkLines(m, r, 1.0f, &n);
                        if (lc.crossings || lc.overshoots || lc.abruptEnds)
                            std::printf("  %s: %u crossings, %u overshoots, %u abrupt ends\n", what, lc.crossings, lc.overshoots, lc.abruptEnds);
                        CHECK_EQ(lc.crossings, 0u);
                        CHECK_EQ(lc.overshoots, 0u);
                        CHECK_EQ(lc.abruptEnds, 0u);
                        // the splines keep their network and their ends
                        LayoutOptions sp = o;
                        sp.style = Style::Spline;
                        CHECK_OK(produce(m, sp, n, r));
                        CHECK(n.edges == n0.edges);
                    }
    }
    std::printf("  river ends beside another route: %d reach the river\n", reached);
}

C5R_TEST(connections_by_river_on_random_maps)
{
    // The property behind the reporter's pictures, on random roads with two rivers and the connection set as the DLL fills
    // it, river steps included: every connection plot is drawn through (two edges along the connection), or its road is led
    // to the river's bank. The rule leads a road to the river exactly where a path does step along it.
    int plots = 0, hops = 0, led = 0, beside = 0, ends0 = 0, crossOnly = 0;
    for (uint32_t seed = 1; seed <= 240; ++seed) {
        std::vector<std::vector<uint32_t>> paths;
        std::vector<uint8_t> hop;
        const MapIn m = riverMap(24, 20, seed, paths, hop);
        const LayoutOptions o = looks(seed & 1 ? 4 : 1, seed & 2 ? 6 : 3);
        Network n, again, plainNet, n0;
        RoadDecals r, r2, rPlain;
        CHECK_OK(produce(m, o, n, r));
        CHECK_OK(produce(m, o, again, r2));
        CHECK(n.edges == again.edges && sameDecals(r, r2));
        CHECK_OK(buildNetwork(m, n0));
        CHECK_OK(buildNetwork(withoutConnections(m), plainNet));
        CHECK_EQ(splitPairs(m, n), 0);
        CHECK_EQ(n.candidateEdges - n.rejected, static_cast<uint32_t>(edgeCount(n)));
        const std::set<uint32_t> ends = midwayEnds(m, n);
        for (uint32_t i = 0; i < m.plots.size(); ++i) {
            CHECK((plainNet.edges[i] & ~n.edges[i]) == 0);   // the ring rule's edges all stay
            if (!isTrade(m.plots[i])) continue;
            ++plots;
            hops += hop[i];
            const bool bank = offTheBank(m, r, o, i) < 0.1f;
            const int along = drawnAlong(m, n, i);
            led += bank;
            if (bank) {
                int others = 0;
                for (int d = 0; d < kDirs; ++d) {
                    int nx, ny;
                    others += neighbour(m, static_cast<int>(i % m.width), static_cast<int>(i / m.width), d, nx, ny) && m.plots[at(m, nx, ny)].band != kBandNone;
                }
                beside += others > 1;
                if (!hop[i]) std::printf("  seed %u: (%u,%u) led to a river its connection does not go by\n", seed, i % m.width, i / m.width);
                CHECK(hop[i]);
                continue;
            }
            CHECK(!ends.count(i));
            if (along >= 2) continue;
            // neither: only a step along a river whose edges here all face route plots (a crossing is drawn there instead)
            bool open = false;
            for (int d = 0; d < kDirs; ++d) {
                int nx, ny;
                open = open || (riverOn(m, static_cast<int>(i % m.width), static_cast<int>(i / m.width), d) &&
                                neighbour(m, static_cast<int>(i % m.width), static_cast<int>(i / m.width), d, nx, ny) && m.plots[at(m, nx, ny)].band == kBandNone);
            }
            ++crossOnly;
            // or the road goes on over a plain plot that is drawn (the rule cannot tell it from land nobody owns)
            const bool goesOn = bitsOf(n.edges[i]) >= 2;
            if (!hop[i] || (open && !goesOn))
                std::printf("  seed %u: (%u,%u) ends with %d edges along its connection, no road to the river\n", seed, i % m.width, i / m.width, along);
            CHECK(hop[i]);
            CHECK(!open || goesOn);
        }
        ends0 += static_cast<int>(ends.size());
        const LineCheck lc = checkLines(m, r, 1.0f, &n);
        if (lc.crossings || lc.overshoots || lc.abruptEnds)
            std::printf("  seed %u: %u crossings, %u overshoots, %u abrupt ends\n", seed, lc.crossings, lc.overshoots, lc.abruptEnds);
        CHECK_EQ(lc.crossings, 0u);
        CHECK_EQ(lc.overshoots, 0u);
        CHECK_EQ(lc.abruptEnds, 0u);
        // looks 0: the network of 5759 and the roads of a map without these rivers' open edges
        Network z;
        RoadDecals rz, rz0;
        CHECK_OK(produce(m, looks(0, 0), z, rz));
        CHECK(z.edges == n0.edges);
        MapIn cross = m;
        for (uint32_t i = 0; i < m.plots.size(); ++i)
            for (int d = 0; d < kDirs; ++d) {
                int nx, ny;
                if (neighbour(m, static_cast<int>(i % m.width), static_cast<int>(i / m.width), d, nx, ny) && m.plots[at(m, nx, ny)].band == kBandNone)
                    cross.plots[i].river = static_cast<uint8_t>(cross.plots[i].river & ~(1u << d));
            }
        CHECK_OK(layOut(cross, n0, looks(0, 0), rz0));
        CHECK(sameDecals(rz, rz0));
    }
    std::printf("  random maps with rivers: %d connection plots, %d where a path steps along a river, %d led to the bank (%d of them "
                "with another route neighbour), %d other ends at a river, %d mid-way ends left to the rule\n",
                plots, hops, led, beside, crossOnly, ends0);
    CHECK(led > 50);
    CHECK(beside > 15);   // the maps do hold the reporter's case
}

C5R_TEST(connection_ends_between_three_cities_stay_mended)
{
    // The reporter's second and third picture (a city in the south-west, one in the middle, one in the north-west), read off
    // plot by plot; the roads around them, which the picture does not name, are searched so that the ring rule of 0.1b9h1
    // leaves out exactly the edges missing in the picture. # a city, c a connection road, = a plain road; row 0 is the
    // southernmost. 5759 mended both; this holds them. Second picture: S1 (9,8), joined to its city and to nothing else,
    // and H (9,7), the triangle that did not join. Third: N (13,5), whose connection came from the west and stopped beside Z1
    // (14,5), and L (11,5), which hung on G alone.
    static const char* kRows[15] = {"......=..===.==.....", ".......===.===..=...", ".......=.==.==..==..", "......======.c=.=...",
                                    ".........#cc.c====..", ".......==.ccccc..=..", ".......=...c=.c..=..", "......=.=ccc.c..=...",
                                    ".........ccc#c==.=..", "......=.#=.==.==.=..", "........==.==.==....", "......=....===.=.=..",
                                    ".......=..====..=...", "....................", "...................."};
    MapIn m = blank(20, 15);
    for (int y = 0; y < 15; ++y)
        for (int x = 0; x < 20; ++x) {
            const char c = kRows[y][x];
            if (c != '.') setBand(m, x, y, c == 'c' ? kBandRoadTrade : kBandRoad);
            if (c == '#') m.plots[at(m, x, y)].city = kHubCity;
        }
    Network before, n;
    CHECK_OK(buildNetwork(withoutConnections(m), before));
    const std::set<uint32_t> ends = midwayEnds(m, before);
    const int kOpen[4][4] = {{9, 7, 9, 8}, {9, 8, 10, 8}, {13, 5, 14, 5}, {11, 5, 11, 6}};   // H-S1, S1-T2, N-Z1, L-C
    for (const int* e : kOpen) {
        const int d = dirTo(m, e[0], e[1], e[2], e[3]);
        CHECK(d >= 0 && (before.edges[at(m, e[0], e[1])] & (1u << d)) == 0);   // left out in the picture
        CHECK(ends.count(static_cast<uint32_t>(at(m, e[0], e[1]))) != 0);
    }
    for (int v : {0, 1, 4, 6}) {
        RoadDecals r;
        CHECK_OK(produce(m, looks(v, 0), n, r));
        CHECK_EQ(midwayEnds(m, n).size(), static_cast<size_t>(0));
        CHECK_EQ(splitPairs(m, n), 0);
        for (const int* e : kOpen) CHECK((n.edges[at(m, e[0], e[1])] & (1u << dirTo(m, e[0], e[1], e[2], e[3]))) != 0);
        checkDrawn(m, n, "three cities");
    }
}

// ---- ticket 5840 (fork #117, 2026-12-19): a piece of road between two connection plots that no connection takes ----
namespace {

// Worked out here on its own (by the lengths of the ways, pair by pair, not by roads.cpp's walk): per plot the steps (bit d)
// that lie on a shortest way between two cities, over all route plots or over the connection plots and cities alone.
std::vector<uint8_t> stepsBetweenCities(const MapIn& m)
{
    const size_t N = m.plots.size();
    std::vector<uint8_t> out(N, 0);
    std::vector<uint32_t> cities;
    for (uint32_t i = 0; i < N; ++i)
        if (m.plots[i].city == kHubCity && m.plots[i].band != kBandNone) cities.push_back(i);
    for (int marked = 0; marked < 2; ++marked) {
        auto open = [&](size_t i) {
            const PlotIn& p = m.plots[i];
            if (p.city == kHubCity) return p.band != kBandNone;   // a city on a pillaged road is a city all the same
            return p.band != kBandNone && !isPillaged(static_cast<Band>(p.band)) && (!marked || isTrade(p));
        };
        std::vector<std::vector<int>> dist;
        for (uint32_t c : cities) {
            std::vector<int> dc(N, 1 << 20);
            std::vector<uint32_t> queue(1, c);
            dc[c] = 0;
            for (size_t q = 0; q < queue.size(); ++q)
                for (int d = 0; d < kDirs; ++d) {
                    int nx, ny;
                    if (!neighbour(m, static_cast<int>(queue[q] % m.width), static_cast<int>(queue[q] / m.width), d, nx, ny)) continue;
                    const size_t j = at(m, nx, ny);
                    if (!open(j) || dc[j] < (1 << 20)) continue;
                    dc[j] = dc[queue[q]] + 1;
                    queue.push_back(static_cast<uint32_t>(j));
                }
            dist.push_back(dc);
        }
        for (size_t i = 0; i < N; ++i)
            for (int d = 0; d < kDirs && open(i); ++d) {
                int nx, ny;
                if (!neighbour(m, static_cast<int>(i % m.width), static_cast<int>(i / m.width), d, nx, ny) || !open(at(m, nx, ny))) continue;
                for (size_t a = 0; a < cities.size(); ++a)
                    for (size_t b = 0; b < cities.size(); ++b)
                        if (a != b && dist[a][cities[b]] < (1 << 20) && dist[a][i] + 1 + dist[b][at(m, nx, ny)] == dist[a][cities[b]])
                            out[i] = static_cast<uint8_t>(out[i] | (1u << d));
            }
    }
    return out;
}

// The drawn edges (bit d per plot) from a connection plot to another or to a city that no shortest way takes, both plots
// having two drawn steps of one to such plots without it (a city needs none).
std::vector<uint8_t> piecesAside(const MapIn& m, const Network& n)
{
    const std::vector<uint8_t> step = stepsBetweenCities(m);
    auto toConn = [&](size_t i) {
        uint8_t c = 0;
        for (int d = 0; d < kDirs; ++d) {
            int nx, ny;
            if ((n.edges[i] & (1u << d)) && neighbour(m, static_cast<int>(i % m.width), static_cast<int>(i / m.width), d, nx, ny) &&
                (isTrade(m.plots[at(m, nx, ny)]) || m.plots[at(m, nx, ny)].city == kHubCity))
                c = static_cast<uint8_t>(c | (1u << d));
        }
        return c;
    };
    auto accounted = [&](size_t i) { return m.plots[i].city == kHubCity || bitsOf(static_cast<uint8_t>(step[i] & toConn(i))) >= 2; };
    std::vector<uint8_t> out(m.plots.size(), 0);
    for (size_t i = 0; i < m.plots.size(); ++i) {
        if (!isTrade(m.plots[i]) || m.plots[i].city == kHubCity || !accounted(i)) continue;
        const uint8_t off = static_cast<uint8_t>(toConn(i) & ~step[i]);
        for (int d = 0; d < kDirs; ++d) {
            int nx, ny;
            if (!(off & (1u << d)) || !neighbour(m, static_cast<int>(i % m.width), static_cast<int>(i / m.width), d, nx, ny) || !accounted(at(m, nx, ny))) continue;
            out[i] = static_cast<uint8_t>(out[i] | (1u << d));
            out[at(m, nx, ny)] = static_cast<uint8_t>(out[at(m, nx, ny)] | (1u << ((d + 3) % 6)));
        }
    }
    return out;
}

// the half of plot (x, y) towards its neighbour (x1, y1): 1 in the connection look, 0 plain, -1 no road there
int halfTo(const MapIn& m, const Network& n, const LayoutOptions& o, const RoadDecals& r, int x, int y, int x1, int y1)
{
    const int d = dirTo(m, x, y, x1, y1);
    if (d < 0 || !(n.edges[at(m, x, y)] & (1u << d))) return -1;
    return halfLook(m, o, r, x, y, d);
}

}  // namespace

C5R_TEST(spur_between_two_connections_is_drawn_plain)
{
    // The reporter's map round his capital M (8,6), plot by plot from his save (row 0 the southernmost): # a city, c a plot of
    // his connection set, = a plain road. The road from the city in the north (8,10) comes down over (8,8) and A (8,7) into
    // M; the road to the city in the east (12,6) leaves M over B (9,6). A and B are neighbours and both in the set, for two
    // different connections; A-B lies straight ahead of the road from the north, so A took it for the connection's way on.
    static const char* kRows[14] = {"................", "......cc#c=ccc..", "......c.......#.", ".#...#.......c..",
                                    "..c.==c......c..", ".c....c.....c...", "..c....c#ccc#...", "..#cccc.c..c....",
                                    ".......cc..c....", ".......c..c.....", "........#cc.....", "........=.......",
                                    ".........=......", "........=......."};
    MapIn m = blank(16, 14);
    for (int y = 0; y < 14; ++y)
        for (int x = 0; x < 16; ++x) {
            const char c = kRows[y][x];
            if (c != '.') setBand(m, x, y, c == 'c' ? kBandRoadTrade : kBandRoad);
            if (c == '#') m.plots[at(m, x, y)].city = kHubCity;
        }
    // the plots the two connections pass, city to city, and the pieces no connection takes: the reported one, the one beside
    // the city in the east ("drawn correctly") and one on the road from the north
    const std::vector<std::vector<int>> kWays = {{8, 10, 7, 9, 8, 8, 8, 7, 8, 6}, {8, 6, 9, 6, 10, 6, 11, 6, 12, 6}};
    const int kOff[3][4] = {{8, 7, 9, 6}, {11, 6, 11, 7}, {7, 8, 8, 8}};
    for (int all = 0; all < 2; ++all)
        for (int v : {0, 1, 4, 6}) {
            LayoutOptions o = looks(v, 0);
            o.connect = all ? Connect::All : Connect::Tidy;
            Network n;
            RoadDecals r;
            CHECK_OK(produce(m, o, n, r));
            char what[64];
            std::snprintf(what, sizeof(what), "the capital's map, %s, look %d", all ? "all connections" : "tidy", v);
            for (const int* e : kOff) {
                const int one = halfTo(m, n, o, r, e[0], e[1], e[2], e[3]), two = halfTo(m, n, o, r, e[2], e[3], e[0], e[1]);
                if (v && (one == 1 || two == 1)) std::printf("  %s: (%d,%d)-(%d,%d) drawn in the connection look\n", what, e[0], e[1], e[2], e[3]);
                if (all) CHECK(one >= 0 && two >= 0);   // drawn
                if (v) CHECK(one < 1 && two < 1);       // and plain
            }
            for (const std::vector<int>& w : kWays)
                for (size_t k = 0; k + 3 < w.size() && v; k += 2)
                    for (int back = 0; back < 2; ++back) {
                        const int x = w[back ? k + 2 : k], y = w[back ? k + 3 : k + 1], x1 = w[back ? k : k + 2], y1 = w[back ? k + 1 : k + 3];
                        if (m.plots[at(m, x, y)].city) continue;   // a city's spokes: checkCitySpokes
                        const int h = halfTo(m, n, o, r, x, y, x1, y1);
                        if (h != 1) std::printf("  %s: (%d,%d) to (%d,%d) is on a connection and drawn %s\n", what, x, y, x1, y1, h ? "not at all" : "plain");
                        CHECK_EQ(h, 1);
                    }
            Network n0;
            RoadDecals r0;
            LayoutOptions o0 = looks(0, 0);
            o0.connect = o.connect;
            CHECK_OK(produce(m, o0, n0, r0));
            if (v) {
                int inLook = 0, bad = 0;
                checkCitySpokes(m, n, o, r, r0, 20.0f, &inLook, &bad, what);
                CHECK_EQ(bad, 0);
                CHECK(inLook >= 8);
            } else {   // looks 0: as without the table
                n.aside.clear();
                RoadDecals r1;
                CHECK_OK(layOut(m, n, o, r1));
                CHECK(sameDecals(r, r1));
            }
        }
}

C5R_TEST(spur_is_plain_only_where_no_connection_can_take_it)
{
    // The same shape in every direction, both sides, road and railroad: C a city, A and B its neighbours next to each other, a
    // road from a city N over A into C (A-B straight ahead of it), one from C over B to a city E, and a third from N to E that
    // is one step shorter than the way over A and B. Cases: 0 as that: A-B plain;
    // 1 a road goes on from B, straight on, to another city: A-B is the short way between the two, in the look; 2 the first
    // road ends at a plot without a city (not revealed beyond): A is not accounted for, all stays as it was; 3 as 0, the two
    // plots before A plain (land nobody owns): the way is still seen, but A has one step to a connection plot: as it was.
    int plainDrawn = 0, kept = 0;
    for (int kind = 0; kind < 2; ++kind) {
        const Band trade = kind ? kBandRailTrade : kBandRoadTrade, plain = kind ? kBandRail : kBandRoad;
        for (int d = 0; d < kDirs; ++d)
            for (int side : {1, 5})
                for (int cs = 0; cs < 4; ++cs)
                    for (int v : {1, 4, 6}) {
                        MapIn m = blank(24, 22);
                        const int cx = 11, cy = 10;
                        auto city = [&](int x, int y) {
                            setBand(m, x, y, plain);
                            m.plots[at(m, x, y)].city = kHubCity;
                        };
                        // B in direction d from the city, A in direction d + side; A to B runs in direction d - side, the
                        // road comes to A from d + 2 side
                        const int dA = (d + side) % 6, along = (d + 6 - side) % 6, from = (along + 3) % 6;
                        int ax = cx, ay = cy, bx = cx, by = cy;
                        walkBand(m, ax, ay, dA, 1, trade);
                        walkBand(m, bx, by, d, 1, trade);
                        int x = ax, y = ay;
                        walkBand(m, x, y, from, 2, cs == 3 ? plain : trade);
                        walkBand(m, x, y, dA, 1, trade);
                        const int xn = x, yn = y;
                        walkBand(m, x, y, d, 2, trade);
                        walkBand(m, x, y, along, 4, trade);
                        const int xe = x, ye = y;
                        x = bx;
                        y = by;
                        walkBand(m, x, y, d, 3, trade);
                        CHECK(x == xe && y == ye);
                        if (cs != 2) city(xn, yn);
                        city(xe, ye);
                        if (cs == 1) {
                            x = bx;
                            y = by;
                            walkBand(m, x, y, along, 3, trade);
                            city(x, y);
                        }
                        city(cx, cy);
                        LayoutOptions o = looks(kind ? 0 : v, kind ? v : 0);
                        o.connect = Connect::All;
                        Network n;
                        RoadDecals r;
                        CHECK_OK(produce(m, o, n, r));
                        CHECK_EQ(dirTo(m, ax, ay, bx, by), along);
                        const int one = halfTo(m, n, o, r, ax, ay, bx, by), two = halfTo(m, n, o, r, bx, by, ax, ay);
                        const int want = cs == 0 ? 0 : 1;
                        if (one != want || two != want)
                            std::printf("  kind %d direction %d side %d case %d look %d: A's half %d, B's %d, want %d\n", kind, d, side, cs, v, one, two, want);
                        CHECK_EQ(one, want);
                        CHECK_EQ(two, want);
                        CHECK_EQ(halfTo(m, n, o, r, ax, ay, cx, cy), 1);   // the two connections themselves
                        CHECK_EQ(halfTo(m, n, o, r, bx, by, cx, cy), 1);
                        (want ? kept : plainDrawn) += 1;
                    }
    }
    std::printf("  pieces between two connections: %d plain, %d on a connection or unknown kept in the look\n", plainDrawn, kept);
}

C5R_TEST(no_step_of_a_connection_is_drawn_plain_for_the_spur_rule)
{
    // Random roads with the connection set as the DLL fills it (one shortest path per pair of cities; the second half with
    // rivers, where a path may also step along one): the pieces drawn plain by the rule are those worked out here, no step of a
    // path the set was filled from is among them, and the network is the one of before.
    int aside = 0, steps = 0, maps = 0, inLookBefore = 0, byRiver = 0;
    for (uint32_t seed = 1; seed <= 120; ++seed) {
        std::vector<std::vector<uint32_t>> paths;
        std::vector<uint8_t> hop;
        const bool rivers = seed > 80;
        const MapIn m = rivers ? riverMap(24, 20, seed, paths, hop) : connectedMap(26, 20, seed, false, seed <= 40, paths);
        for (int all = 0; all < 2; ++all) {
            LayoutOptions o = looks(seed & 1 ? 4 : 1, seed & 2 ? 6 : 3);
            o.connect = all ? Connect::All : Connect::Tidy;
            if (rivers) o.riverGap = 0.0f;   // the halves end on the seams (halfLook)
            Network n, bare;
            RoadDecals r, r0;
            CHECK_OK(produce(m, o, n, r));
            bare = n;
            bare.aside.clear();
            CHECK_OK(layOut(m, bare, o, r0));
            const std::vector<uint8_t> want = piecesAside(m, n);
            ++maps;
            int shown = 0;
            for (uint32_t i = 0; i < m.plots.size(); ++i) {
                const uint8_t got = n.aside.empty() ? static_cast<uint8_t>(0) : n.aside[i];
                if (got != want[i] && shown++ < 3) std::printf("  seed %u all %d: (%u,%u) aside 0x%02x, want 0x%02x\n", seed, all, i % m.width, i / m.width, got, want[i]);
                CHECK_EQ(static_cast<int>(got), static_cast<int>(want[i]));
                if (!isTrade(m.plots[i])) continue;
                for (int d = 0; d < kDirs; ++d) {
                    if (!(want[i] & (1u << d))) continue;
                    ++aside;
                    const int x = static_cast<int>(i % m.width), y = static_cast<int>(i / m.width);
                    inLookBefore += halfLook(m, o, r0, x, y, d) == 1;
                    CHECK(halfLook(m, o, r, x, y, d) < 1);
                }
            }
            for (const std::vector<uint32_t>& p : paths)
                for (size_t k = 0; k + 1 < p.size(); ++k) {
                    const int d = dirTo(m, static_cast<int>(p[k] % m.width), static_cast<int>(p[k] / m.width), static_cast<int>(p[k + 1] % m.width), static_cast<int>(p[k + 1] / m.width));
                    if (d < 0) continue;   // a step along a river
                    ++steps;
                    if (!(want[p[k]] & (1u << d))) continue;
                    ++byRiver;
                    if (!rivers) std::printf("  seed %u all %d: a connection's step (%u,%u) %d is left out\n", seed, all, p[k] % m.width, p[k] / m.width, d);
                    CHECK(rivers);
                }
            const LineCheck lc = checkLines(m, r, 1.0f, &n), lc0 = checkLines(m, r0, 1.0f, &bare);
            CHECK(lc.crossings <= lc0.crossings && lc.overshoots <= lc0.overshoots && lc.abruptEnds <= lc0.abruptEnds);
        }
    }
    std::printf("  spur rule on random maps: %d maps, %d halves of pieces no connection takes (%d in the look without the rule), %d steps "
                "of connections, %d of them left out (all on ways that go on by river)\n", maps, aside, inLookBefore, steps, byRiver);
    CHECK(inLookBefore > 50);
}

C5R_TEST(connections_of_every_kind_stay_whole_under_the_spur_rule)
{
    // The ways the DLL can take that are not one plain shortest road: 0 a ring of two equally long ways; 1 through a third
    // city; 2 a road that ends at the coast (no city there) beside another connection; 3 a railroad over part of the way; 4 a
    // plot two players' connections cross on; 5 a marked way longer than a road the player may not use. Every step of every
    // way is in the look, on both its halves, as it was.
    static const char* kNames[6] = {"two equal ways", "through a city", "ending at the coast", "part railroad", "crossing", "longer way"};
    for (int cs = 0; cs < 6; ++cs)
        for (int v : {1, 4, 6})
            for (int all = 0; all < 2; ++all) {
                MapIn m = blank(20, 17);
                std::vector<std::vector<int>> ways;
                auto way = [&](int x, int y, std::vector<int> dirs, Band b) {
                    std::vector<int> w = {x, y};
                    for (int d : dirs) {
                        walkBand(m, x, y, d, 1, b);
                        w.push_back(x);
                        w.push_back(y);
                    }
                    if (b != kBandRoad) ways.push_back(w);
                };
                auto city = [&](int x, int y) {
                    setBand(m, x, y, kBandRoad);
                    m.plots[at(m, x, y)].city = kHubCity;
                };
                const Band c = kBandRoadTrade;
                if (cs == 0) {
                    way(6, 8, {0, 0, 0, 1, 0, 5, 0, 0, 0}, c);
                    way(9, 8, {5, 0, 1}, c);
                    city(6, 8), city(14, 8);
                } else if (cs == 1) {
                    way(4, 8, {0, 0, 0, 0, 0, 0, 0, 0}, c);
                    city(4, 8), city(8, 8), city(12, 8);
                } else if (cs == 2) {
                    way(2, 9, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, c);
                    way(4, 8, {0, 0, 0, 0}, c);
                    city(2, 9), city(12, 9), city(4, 8);
                } else if (cs == 3) {
                    way(4, 8, {0, 0}, c);
                    way(6, 8, {0, 0, 0}, kBandRailTrade);
                    city(4, 8), city(9, 8);
                } else if (cs == 4) {
                    way(6, 8, {0, 0, 0, 0, 0, 0, 0, 0}, c);
                    way(8, 4, {1, 1, 1, 1, 1, 1, 1, 1}, c);
                    city(6, 8), city(14, 8), city(8, 4), city(12, 12);
                    CHECK(isTrade(m.plots[at(m, 10, 8)]));
                } else {
                    way(4, 8, {0, 0, 0, 0}, kBandRoad);
                    way(4, 8, {1, 1, 0, 0, 5, 5}, c);
                    city(4, 8), city(8, 8);
                }
                LayoutOptions o = looks(v, v);
                o.connect = all ? Connect::All : Connect::Tidy;
                Network n;
                RoadDecals r, r0;
                CHECK_OK(produce(m, o, n, r));
                Network bare = n;
                bare.aside.clear();
                CHECK_OK(layOut(m, bare, o, r0));
                CHECK(sameDecals(r, r0));
                for (const std::vector<int>& w : ways)
                    for (size_t k = 0; k + 3 < w.size(); k += 2)
                        for (int back = 0; back < 2; ++back) {
                            const int x = w[back ? k + 2 : k], y = w[back ? k + 3 : k + 1], x1 = w[back ? k : k + 2], y1 = w[back ? k + 1 : k + 3];
                            if (m.plots[at(m, x, y)].city) continue;
                            const int h = halfTo(m, n, o, r, x, y, x1, y1);
                            if (h < 0 && !all) continue;   // tidy's ring rule may lead the connection round (5759 holds it whole)
                            if (h != 1) std::printf("  %s, look %d, all %d: (%d,%d) to (%d,%d) %s\n", kNames[cs], v, all, x, y, x1, y1, h ? "not drawn" : "plain");
                            CHECK_EQ(h, 1);
                        }
            }
}

C5R_TEST(spur_rule_does_not_depend_on_where_the_map_begins)
{
    // The pieces left out are a property of the roads alone: a wrapped map turned by any number of columns (so every plot is
    // met in another order) gives the same pieces, and the same map twice the same bytes.
    uint32_t pieces = 0;
    for (uint32_t seed = 1; seed <= 24; ++seed) {
        std::vector<std::vector<uint32_t>> paths;
        const MapIn m = connectedMap(26, 20, seed, true, true, paths);
        Network n, n2;
        RoadDecals r, r2;
        LayoutOptions o = looks(4, 4);
        o.connect = Connect::All;
        CHECK_OK(produce(m, o, n, r));
        CHECK_OK(produce(m, o, n2, r2));
        CHECK(n.aside == n2.aside && sameDecals(r, r2));
        pieces += n.asideEdges;
        for (int by : {1, 7, 13}) {
            MapIn t = m;
            for (int y = 0; y < 20; ++y)
                for (int x = 0; x < 26; ++x) t.plots[at(m, (x + by) % 26, y)] = m.plots[at(m, x, y)];
            Network nt;
            CHECK_OK(buildNetwork(t, nt, Connect::All));
            bool same = nt.aside.size() == n.aside.size();
            for (int y = 0; y < 20 && same; ++y)
                for (int x = 0; x < 26 && same; ++x) same = nt.aside[at(m, (x + by) % 26, y)] == n.aside[at(m, x, y)];
            CHECK(same);
        }
    }
    CHECK(pieces > 20);
}

C5R_TEST(a_city_on_a_pillaged_road_is_a_city_for_the_spur_rule)
{
    // FixPillageAtOnce 0 keeps the pillaged band a road had at the load, also after a city is founded on it
    // (srv_extra_roads.cpp latchPillage), and the DLL's path ends in that city all the same. A connection P runs through
    // between two cities, with such a city C beside it: the spoke P-C is part of the ways to C, no piece is left out, and
    // the rule works as with C's road whole. Mark 1: a pillaged fort there instead, which no connection uses. The first
    // version of the rule had no node for C and read before the start of a table (seen under ASan: asan_5840.py).
    for (int d = 0; d < kDirs; ++d)
        for (int side = 0; side < 2; ++side)
            for (int mark = 0; mark < 3; ++mark)   // 0 the city, 1 a fort, 2 the city here and a fort on the other side
                for (int rail = 0; rail < 2; ++rail)
                    for (int all = 0; all < 2; ++all) {
                        MapIn m = blank(16, 15);
                        const int px = 7, py = 7, back = (d + 3) % 6, u = (d + (side ? 1 : 5)) % 6, v = (d + (side ? 5 : 1)) % 6;
                        const Band trade = rail ? kBandRailTrade : kBandRoadTrade, broken = rail ? kBandRailPillaged : kBandRoadPillaged;
                        setBand(m, px, py, trade);
                        for (int way : {d, back}) {
                            int x = px, y = py;
                            walkBand(m, x, y, way, 3, trade);
                            m.plots[at(m, x, y)].city = kHubCity;
                        }
                        int cx = 0, cy = 0, fx = 0, fy = 0;
                        CHECK(neighbour(m, px, py, u, cx, cy) && neighbour(m, px, py, v, fx, fy));
                        setBand(m, cx, cy, broken);
                        m.plots[at(m, cx, cy)].city = mark == 1 ? kHubFort : kHubCity;
                        if (mark == 2) {
                            setBand(m, fx, fy, broken);
                            m.plots[at(m, fx, fy)].city = kHubFort;
                        }
                        MapIn whole = m;
                        whole.plots[at(m, cx, cy)].band = trade;
                        LayoutOptions o = looks(4, 4);
                        o.connect = all ? Connect::All : Connect::Tidy;
                        Network n, nw;
                        RoadDecals r, r0;
                        CHECK_OK(produce(m, o, n, r));
                        CHECK_EQ(n.asideEdges, 0u);
                        CHECK(n.aside == piecesAside(m, n));
                        // the spoke is drawn; tidy keeps one way round the two triangles with a hub on each side, so there P may reach C over P + d
                        CHECK((n.edges[at(m, px, py)] & (1u << u)) || (mark == 2 && !all));
                        if (mark != 1) {
                            CHECK_OK(buildNetwork(whole, nw, o.connect));
                            CHECK(nw.aside == n.aside);
                        }
                        Network bare = n;
                        bare.aside.clear();
                        CHECK_OK(layOut(m, bare, o, r0));
                        CHECK(sameDecals(r, r0));   // the spoke keeps the look it had
                    }
}

C5R_TEST(spur_rule_holds_on_maps_with_any_band_and_mark)
{
    // Random roads on which cities, forts and other plots have any band, the pillaged ones too, with no regard to what a game
    // can hold: the pieces left out are those worked out here, the same on both sides of every edge, and only drawn edges.
    int aside = 0, nearBroken = 0, brokenForts = 0;
    for (uint32_t seed = 1; seed <= 60; ++seed) {
        std::vector<std::vector<uint32_t>> paths;
        MapIn m = connectedMap(26, 20, seed + 500u, (seed & 1) != 0, seed <= 40, paths);
        for (uint32_t i = 0; i < m.plots.size(); ++i) {
            PlotIn& p = m.plots[i];
            if (p.band == kBandNone) continue;
            const uint32_t k = mix2(seed, i);
            if (p.city ? k % 2 == 0 : k % 5 == 0) p.band = static_cast<uint8_t>(1 + (k >> 8) % (kBandCount - 1));
            if (!p.city && (k >> 16) % 9 == 0) p.city = kHubFort;
            else if (!p.city && (k >> 16) % 40 == 1) p.city = kHubCity;
        }
        for (int all = 0; all < 2; ++all) {
            LayoutOptions o = looks(4, 6);
            o.connect = all ? Connect::All : Connect::Tidy;
            Network n;
            RoadDecals r;
            CHECK_OK(produce(m, o, n, r));
            const std::vector<uint8_t> want = piecesAside(m, n);
            const std::vector<uint8_t> step = stepsBetweenCities(m);
            int shown = 0;
            for (uint32_t i = 0; i < m.plots.size(); ++i) {
                const uint8_t got = n.aside.empty() ? static_cast<uint8_t>(0) : n.aside[i];
                if (got != want[i] && shown++ < 3) std::printf("  seed %u all %d: (%u,%u) aside 0x%02x, want 0x%02x\n", seed, all, i % m.width, i / m.width, got, want[i]);
                CHECK_EQ(static_cast<int>(got), static_cast<int>(want[i]));
                CHECK_EQ(got & ~n.edges[i], 0);
                aside += bitsOf(got);
                if (!isTrade(m.plots[i]) || bitsOf(step[i]) < 2) continue;
                for (int d = 0; d < kDirs; ++d) {
                    int nx, ny;
                    if (!(n.edges[i] & (1u << d)) || !neighbour(m, static_cast<int>(i % m.width), static_cast<int>(i / m.width), d, nx, ny)) continue;
                    const PlotIn& q = m.plots[at(m, nx, ny)];
                    if (!isPillaged(static_cast<Band>(q.band))) continue;
                    nearBroken += q.city == kHubCity;
                    brokenForts += q.city == kHubFort;
                }
            }
        }
    }
    std::printf("  spur rule with any band: %d halves left out; %d spokes to a city on a pillaged road, %d edges to a pillaged fort\n", aside, nearBroken, brokenForts);
    CHECK(aside > 50 && nearBroken > 50 && brokenForts > 50);
}

// ---- ticket 5852 (VP64 fork #103, 2026-12-19): a road plot next to a city and to a fort that is next to the city ----

namespace {

// Whether the drawn network joins every pair of route plots that the candidate graph (route plots and their route
// neighbours) joins.
bool groupsKept(const MapIn& m, const Network& n)
{
    const int W = static_cast<int>(m.width);
    std::vector<int> compAll(m.plots.size(), -1), compNet(m.plots.size(), -1);
    for (int pass = 0; pass < 2; ++pass) {
        std::vector<int>& comp = pass == 0 ? compAll : compNet;
        int next = 0;
        for (size_t s = 0; s < m.plots.size(); ++s) {
            if (m.plots[s].band == kBandNone || comp[s] >= 0) continue;
            std::vector<size_t> stack(1, s);
            comp[s] = next;
            while (!stack.empty()) {
                const size_t i = stack.back();
                stack.pop_back();
                for (int d = 0; d < kDirs; ++d) {
                    int qx, qy;
                    if (!neighbour(m, static_cast<int>(i % W), static_cast<int>(i / W), d, qx, qy)) continue;
                    const size_t j = at(m, qx, qy);
                    if (m.plots[j].band == kBandNone || comp[j] >= 0) continue;
                    if (pass == 1 && !(n.edges[i] & (1u << d))) continue;
                    comp[j] = next;
                    stack.push_back(j);
                }
            }
            ++next;
        }
    }
    std::vector<int> netOf(m.plots.size(), -1);
    for (size_t i = 0; i < m.plots.size(); ++i) {
        if (compAll[i] < 0) continue;
        int& want = netOf[static_cast<size_t>(compAll[i])];
        if (want < 0) want = compNet[i];
        else if (want != compNet[i]) return false;
    }
    return true;
}

// The checks of 5852 on one Tidy network: every route plot next to a city that is not a city itself (a fort's plot
// included) has its edge into the city (the spoke); a route plot without a hub mark next to a fort and without its edge
// to the fort has a city next to both (the one case where the fort's spoke gives way: *conflicts counts them); no empty
// face; every group of route plots stays joined. Returns the failures (the first printed).
int cityFirstFailures(const MapIn& m, const Network& n, const char* what, int* conflicts)
{
    int bad = 0, printed = 0;
    const int W = static_cast<int>(m.width), H = static_cast<int>(m.height);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const size_t i = at(m, x, y);
            const PlotIn& p = m.plots[i];
            if (p.band == kBandNone || p.city == kHubCity) continue;
            for (int d = 0; d < kDirs; ++d) {
                int qx, qy;
                if (!neighbour(m, x, y, d, qx, qy)) continue;
                const PlotIn& q = m.plots[at(m, qx, qy)];
                if (q.band == kBandNone || (n.edges[i] & (1u << d))) continue;
                if (q.city == kHubCity) {
                    ++bad;
                    if (printed++ < 4)
                        std::printf("  %s: plot (%d,%d)%s next to the city (%d,%d) has no spoke (edges 0x%02X)\n", what, x, y,
                                    p.city == kHubFort ? " (a fort)" : "", qx, qy, n.edges[i]);
                } else if (q.city == kHubFort && p.city == kHubNone) {
                    bool shared = false;
                    for (int e = 0; e < kDirs && !shared; ++e) {
                        int cx, cy;
                        if (!neighbour(m, x, y, e, cx, cy) || m.plots[at(m, cx, cy)].city != kHubCity ||
                            m.plots[at(m, cx, cy)].band == kBandNone)
                            continue;
                        for (int f = 0; f < kDirs; ++f) {
                            int fx, fy;
                            if (neighbour(m, cx, cy, f, fx, fy) && fx == qx && fy == qy) shared = true;
                        }
                    }
                    if (shared) {
                        ++*conflicts;
                    } else {
                        ++bad;
                        if (printed++ < 4)
                            std::printf("  %s: plot (%d,%d) next to the fort (%d,%d) has no spoke and no city beside both\n", what,
                                        x, y, qx, qy);
                    }
                }
            }
        }
    std::vector<uint32_t> where;
    const uint32_t empty = countEmptyFaces(m, n, &where);
    if (empty) {
        ++bad;
        std::printf("  %s: %u empty faces (first at plot %u)\n", what, empty, where.empty() ? 0u : where[0]);
    }
    if (!groupsKept(m, n)) {
        ++bad;
        std::printf("  %s: a group of route plots is split\n", what);
    }
    return bad;
}

// The case of the picture on fork #103 (2026-12-19, 0.1b9h2, Marseille on a coast): a city C at (8,8) of an 18 x 18 map,
// the cattle pasture's road plot P on C's neighbour in direction r and a fort F on C's neighbour in direction r + 1
// (mirrored r + 5), so C, P and F are one triangle. The fort is a crossing: a road through F along C -> F, on 3 plots away
// from the city, and one along P -> F, on 3 plots away from P. The city's own road leaves it in direction r + 5 (mirrored
// r + 1), 4 plots to a second fort (the one with the cannon); its first plot is next to P too, and the link between the two
// gives way to their spokes as since 5173. The sea west of the city: no other road. bare: only C, P and
// F. band: 0 plain roads; 1 the fort's line through the city and the city's road a city connection (the fort on it in the
// connection band, the city and P plain); 2 railroads.
struct Marseille {
    MapIn m;
    int cx = 8, cy = 8, px = 0, py = 0, fx = 0, fy = 0;
};

Marseille marseilleMap(int r, bool mirror, int band, bool bare)
{
    Marseille s;
    s.m = blank(18, 18);
    MapIn& m = s.m;
    const Band plain = band == 2 ? kBandRail : kBandRoad, trade = band == 1 ? kBandRoadTrade : plain;
    const int dp = r % 6, df = (r + (mirror ? 5 : 1)) % 6, dc = (r + (mirror ? 1 : 5)) % 6;
    neighbour(m, s.cx, s.cy, dp, s.px, s.py);
    neighbour(m, s.cx, s.cy, df, s.fx, s.fy);
    setBand(m, s.cx, s.cy, plain);
    setBand(m, s.px, s.py, plain);
    setBand(m, s.fx, s.fy, trade);
    if (!bare) {
        int x = s.fx, y = s.fy;
        walkBand(m, x, y, df, 3, trade);                          // on along C -> F
        x = s.fx;
        y = s.fy;
        walkBand(m, x, y, dirTo(m, s.px, s.py, s.fx, s.fy), 3, plain);   // on along P -> F
        x = s.cx;
        y = s.cy;
        walkBand(m, x, y, dc, 4, trade);                          // the city's road to the second fort
        m.plots[at(m, x, y)].city = kHubFort;
    }
    m.plots[at(m, s.cx, s.cy)].city = kHubCity;
    m.plots[at(m, s.fx, s.fy)].city = kHubFort;
    return s;
}

}  // namespace

C5R_TEST(road_next_to_a_city_and_its_fort_joins_the_city)
{
    // Fork #103 (2026-12-19): beside Marseille a road plot (a cattle pasture) ended on its own centre instead of joining the
    // city. The plot is next to the city and to a fort (a hub since 5192) that is next to the city. The three edges of that
    // triangle all had the one hub bit, the straight runs through the fort's crossing decided, and the ring rule dropped the
    // city's spoke to the plot. Since 5852 a city's edges rank above a fort's: the plot keeps its spoke into the city, the
    // fort keeps its spoke into the city, and the fort's edge to the plot gives way.
    int cases = 0;
    for (int r = 0; r < kDirs; ++r)
        for (int mirror = 0; mirror < 2; ++mirror)
            for (int band = 0; band < 3; ++band)
                for (int bare = 0; bare < 2; ++bare) {
                    const Marseille s = marseilleMap(r, mirror != 0, band, bare != 0);
                    const MapIn& m = s.m;
                    char what[96];
                    std::snprintf(what, sizeof(what), "marseille r%d%s band %d%s", r, mirror ? " mirrored" : "", band,
                                  bare ? " bare" : "");
                    const int toC = dirTo(m, s.px, s.py, s.cx, s.cy), toF = dirTo(m, s.px, s.py, s.fx, s.fy);
                    const int fToC = dirTo(m, s.fx, s.fy, s.cx, s.cy);
                    Network n;
                    CHECK_OK(buildNetwork(m, n));
                    int conflicts = 0;
                    CHECK_EQ(cityFirstFailures(m, n, what, &conflicts), 0);
                    const uint8_t pe = n.edges[at(m, s.px, s.py)], fe = n.edges[at(m, s.fx, s.fy)];
                    if (!(pe & (1u << toC)) || !(fe & (1u << fToC)) || (pe & (1u << toF)))
                        std::printf("  %s: P edges 0x%02X, F edges 0x%02X (want P -> C %d, F -> C %d, not P -> F %d)\n", what, pe,
                                    fe, toC, fToC, toF);
                    CHECK((pe & (1u << toC)) != 0);    // the pasture's spoke into the city
                    CHECK((fe & (1u << fToC)) != 0);   // the fort's spoke into the city
                    CHECK((pe & (1u << toF)) == 0);    // the fort's edge to the pasture gave way
                    CHECK_EQ(conflicts, 1);
                    // all connections (RoadLayout 2) keeps every candidate: the three edges of the triangle
                    Network all;
                    CHECK_OK(buildNetwork(m, all, Connect::All));
                    CHECK_EQ(static_cast<int>(all.edges[at(m, s.px, s.py)] & ((1 << toC) | (1 << toF))), (1 << toC) | (1 << toF));
                    CHECK_EQ(static_cast<int>(all.edges[at(m, s.fx, s.fy)] & (1 << fToC)), 1 << fToC);
                    // drawn: P's piece ends on the middle of its edge to the city and the city's spoke runs from there to its
                    // centre, at looks 0 (the default) and at the two-lane looks
                    for (int look = 0; look < 2; ++look) {
                        LayoutOptions o = look ? looks(4, 4) : productStyle();
                        Network np;
                        RoadDecals out;
                        CHECK_OK(produce(m, o, np, out));
                        CHECK(np.edges == n.edges);
                        CHECK(endingNear(m, out, s.px, s.py, toC, 0.5f) >= 0);
                        long spoke[6];
                        float inner[6];
                        citySpokes(m, out, s.cx, s.cy, 0.5f, spoke, inner);
                        const int cToP = (toC + 3) % 6;
                        if (spoke[cToP] < 0 || inner[cToP] > 0.5f)
                            std::printf("  %s look %d: the city's spoke to P %s, inner end %.2f\n", what, look,
                                        spoke[cToP] < 0 ? "missing" : "found", inner[cToP]);
                        CHECK(spoke[cToP] >= 0 && inner[cToP] <= 0.5f);
                    }
                    ++cases;
                }
    CHECK_EQ(cases, 72);
    // a ring of roads around a city with one of the six a fort: every other ring plot keeps its spoke into the city, the
    // fort too; the two ring plots beside the fort lose their edge to it, nothing else
    for (int d = 0; d < kDirs; ++d) {
        MapIn m = cityMap(0);
        int fx, fy;
        neighbour(m, 8, 8, d, fx, fy);
        m.plots[at(m, fx, fy)].city = kHubFort;
        Network n;
        CHECK_OK(buildNetwork(m, n));
        int conflicts = 0;
        char what[64];
        std::snprintf(what, sizeof(what), "ring with a fort at %d", d);
        CHECK_EQ(cityFirstFailures(m, n, what, &conflicts), 0);
        CHECK_EQ(conflicts, 2);
        CHECK_EQ(static_cast<int>(n.edges[at(m, 8, 8)]), 0x3F);
        CHECK_EQ(static_cast<int>(n.edges[at(m, fx, fy)]), 1 << ((d + 3) % 6));
    }
    // random maps (six cities each) with a fort put on one road neighbour of each city: every neighbour of a city joined to
    // it, a fort's spoke missing only where a city is beside both, no empty face, nothing split
    int conflicts = 0;
    for (uint32_t seed = 1; seed <= 24; ++seed) {
        MapIn m = randomMap(60, 40, seed * 7919u, 30, 40);
        m.wrapX = (seed & 1) != 0;
        for (int y = 0; y < 40; ++y)
            for (int x = 0; x < 60; ++x) {
                if (m.plots[at(m, x, y)].city != kHubCity) continue;
                for (int k = 0; k < kDirs; ++k) {
                    int qx, qy;
                    if (!neighbour(m, x, y, (k + static_cast<int>(seed)) % 6, qx, qy)) continue;
                    PlotIn& q = m.plots[at(m, qx, qy)];
                    if (q.band == kBandNone || q.city) continue;
                    bool nearFort = false;   // no two forts side by side (their own triangle is not this rule's)
                    for (int e = 0; e < kDirs; ++e) {
                        int ex, ey;
                        if (neighbour(m, qx, qy, e, ex, ey) && m.plots[at(m, ex, ey)].city == kHubFort) nearFort = true;
                    }
                    if (nearFort) continue;
                    q.city = kHubFort;
                    break;
                }
            }
        Network n;
        CHECK_OK(buildNetwork(m, n));
        char what[64];
        std::snprintf(what, sizeof(what), "random map %u with forts", seed);
        CHECK_EQ(cityFirstFailures(m, n, what, &conflicts), 0);
    }
    std::printf("  5852: %d fort edges gave way to a city's spoke on the random maps\n", conflicts);
    CHECK(conflicts > 20);
    // one hub kind only: the order of every edge is as before 5852, so a map's network is the same with its hubs all cities
    // or all forts (5192's seven maps check this at the defaults; here the random maps)
    for (uint32_t seed = 1; seed <= 12; ++seed) {
        MapIn m = randomMap(60, 40, seed * 7919u, 30, 40);
        m.wrapX = (seed & 1) != 0;
        MapIn f = m;
        for (PlotIn& p : f.plots)
            if (p.city) p.city = kHubFort;
        Network nc, nf;
        CHECK_OK(buildNetwork(m, nc));
        CHECK_OK(buildNetwork(f, nf));
        CHECK(nc.edges == nf.edges);
    }
}

// ---- ticket 5851 (fork #103, 2026-12-19, the owner's Babylon game and Hokath): a connection goes on along a lake ----
namespace {

// How near an end of plot i's pieces comes to riverGap short of the middle of one of the edges in `mask` (|distance -
// riverGap|, iso samples; 1e9 without such an edge or piece): offTheBank for a lake's shore.
float offTheShore(const MapIn& m, const RoadDecals& r, const LayoutOptions& o, uint32_t i, uint8_t mask)
{
    const int x = static_cast<int>(i % m.width), y = static_cast<int>(i / m.width);
    float best = 1e9f;
    for (int d = 0; d < kDirs; ++d) {
        if (!(mask & (1u << d))) continue;
        float cx, cy;
        isoCentreOf(x, y, cx, cy);
        static const float kX[6] = {32, 16, -16, -32, -16, 16}, kY[6] = {0, 32, 32, 0, -32, -32};
        const float mx = cx + kX[d], my = cy + kY[d] * kIsoY;
        for (size_t k = 0; k < r.decals.size(); ++k) {
            if (r.owner[k] != i) continue;
            const std::vector<float> p = lineOf(r, k);
            for (size_t e : {static_cast<size_t>(0), p.size() - 2})
                best = (std::min)(best, std::fabs(std::hypot(p[e] - mx, p[e + 1] - my) - o.riverGap));
        }
    }
    return best;
}

// The lake beside plot (x, y) in direction d, marked as the producer does (on the route plot only: a lake has no route).
void lakeEdge(MapIn& m, int x, int y, int d) { m.plots[at(m, x, y)].lake |= static_cast<uint8_t>(1u << d); }

}  // namespace

C5R_TEST(connection_along_a_lake_reaches_the_shore)
{
    // The DLL's river network takes a lake in as a node (CvMap::CreateRiverFrom: every side of a lake plot, and the shore
    // side of each land plot next to it, get one river id), so a connection runs from a route plot on a lake's shore to
    // another two or more plots away, across the lake, as along a river. Its last route plot on the shore is then a dead
    // end, and under a connection look its road is led on to the shore, as 5244 / 5763 do at a river bank.
    // Cases: 0 a road from a city, two plots long, its end E at a lake (the lake across E's edges d and d + 1); 1 E1 and E2
    // side by side at the lake (5763's first shape at a lake); 2 the same as 0 at the sea (no lake mark: the producer marks
    // only lakes, a harbour connection starts in the city): the end stays at the plot's centre.
    int reached = 0;
    for (int kind = 0; kind < 2; ++kind) {
        const Band trade = kind ? kBandRailTrade : kBandRoadTrade, plain = kind ? kBandRail : kBandRoad;
        for (int d = 0; d < kDirs; ++d)
            for (int cs = 0; cs < 3; ++cs)
                for (int v : {0, 1, 4, 6}) {
                    MapIn m = blank(20, 18);
                    int x = 9, y = 8;
                    setBand(m, x, y, plain);
                    m.plots[at(m, x, y)].city = kHubCity;
                    walkBand(m, x, y, d, 1, trade);   // K
                    int x2 = x, y2 = y;
                    walkBand(m, x, y, d, 1, trade);   // E (E1)
                    if (cs == 1) walkBand(m, x2, y2, (d + 1) % 6, 1, trade);   // E2, beside E1
                    const uint8_t shore = static_cast<uint8_t>((1u << d) | (1u << ((d + 1) % 6)));
                    if (cs != 2) {
                        lakeEdge(m, x, y, d);
                        lakeEdge(m, x, y, (d + 1) % 6);
                        if (cs == 1) {
                            lakeEdge(m, x2, y2, d);
                            lakeEdge(m, x2, y2, (d + 1) % 6);
                        }
                    }
                    const uint32_t i1 = static_cast<uint32_t>(at(m, x, y)), i2 = static_cast<uint32_t>(at(m, x2, y2));
                    const LayoutOptions o = looks(kind ? 0 : v, kind ? v : 0);
                    Network n, n0;
                    RoadDecals r, r0;
                    CHECK_OK(produce(m, o, n, r));
                    CHECK_OK(buildNetwork(m, n0));
                    char what[96];
                    std::snprintf(what, sizeof(what), "5851 kind %d direction %d case %d look %d", kind, d, cs, v);
                    MapIn dry = m;
                    for (PlotIn& p : dry.plots) p.lake = 0;
                    if (v == 0) {   // nothing changes at looks 0: the network and the layout as without the lake marks
                        CHECK(n.edges == n0.edges);
                        CHECK_OK(layOut(dry, n0, o, r0));
                        CHECK(sameDecals(r, r0));
                        continue;
                    }
                    const bool want = cs != 2;
                    const float off1 = offTheShore(m, r, o, i1, shore);
                    const float off2 = cs == 1 ? offTheShore(m, r, o, i2, shore) : 0.0f;
                    if ((off1 < 0.1f) != want || (cs == 1 && off2 >= 0.1f))
                        std::printf("  %s: E1 (%d,%d) %.2f, E2 (%d,%d) %.2f from the lake's shore\n", what, x, y, off1, x2, y2, off2);
                    CHECK((off1 < 0.1f) == want);
                    if (cs == 1) CHECK(off2 < 0.1f);
                    reached += off1 < 0.1f;
                    if (cs == 2) {   // at the sea: the layout of the same map without marks, byte for byte
                        Network nd;
                        RoadDecals rd;
                        CHECK_OK(produce(dry, o, nd, rd));
                        CHECK(sameDecals(r, rd));
                    }
                    const LineCheck lc = checkLines(m, r, 1.0f, &n);
                    if (lc.crossings || lc.overshoots || lc.abruptEnds)
                        std::printf("  %s: %u crossings, %u overshoots, %u abrupt ends\n", what, lc.crossings, lc.overshoots, lc.abruptEnds);
                    CHECK_EQ(lc.crossings, 0u);
                    CHECK_EQ(lc.overshoots, 0u);
                    CHECK_EQ(lc.abruptEnds, 0u);
                    LayoutOptions sp = o;   // the splines keep their network and their ends
                    sp.style = Style::Spline;
                    CHECK_OK(produce(m, sp, n, r));
                    CHECK(n.edges == n0.edges);
                }
    }
    std::printf("  5851: %d connection ends at a lake reach its shore\n", reached);
    CHECK_EQ(reached, 2 * 6 * 2 * 3);
}

C5R_TEST(lake_marks_are_checked)
{
    MapIn m = blank(6, 6);
    setBand(m, 2, 2, kBandRoad);
    m.plots[at(m, 2, 2)].lake = 0x40;   // a seventh edge
    Network n;
    CHECK(!buildNetwork(m, n).ok());
    m.plots[at(m, 2, 2)].lake = 0x21;
    CHECK_OK(buildNetwork(m, n));
    CHECK(!riverOn(m, 2, 2, 0));   // a lake is no river crossing (riverCuts, bridges): lakeOn is its own (roads.h)
}

C5R_TEST_MAIN
