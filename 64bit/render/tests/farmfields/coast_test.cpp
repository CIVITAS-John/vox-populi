// render/tests/farmfields/coast_test.cpp - the farm graph's coast lines (ticket 5660, fork #98 "farms slipping into the
// sea"; farm-fields-layout.md 20). The EXE's CreateTerrain inserts every land/coast line into the farm layout's graph
// before any farm, so a farm line stops at the shore and no field of a coastal farm reaches into the water; the server's
// layout had no coast at all. Inputs made by the tests (an island; no game files, D83).
//
// Cases: with the coast in the input no field centroid lies past the coast line and no corner more than 1 L past it (the
// face rings' collinear merge), while without it some fields reach 16 L and more over the water (the bug); every farm
// keeps fields and its building stands on the island's side; the class letters; the span text carries the coast and
// reads texts without it; the block cache lays a block out again when its coast runs change, and only then. The edge
// crossing counts are printed only (the merged rings cross the dense coast line by hundredths).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "c5r/farmfields/buildings.h"
#include "c5r/farmfields/farmfields.h"
#include "c5r/farmfields/layout.h"
#include "c5r/heightfield/heightfield.h"
#include "testkit.h"

using namespace c5r;
using namespace c5r::farmfields;

namespace {

FarmTypes vpTypes()
{   // VP's farm_types.xml shape (terrain-decals.md 8.3), as layout_test.cpp
    FarmTypes t;
    const uint32_t n[kCategoryCount] = {8, 8, 1, 1, 8, 1, 1, 1};
    for (uint32_t c = 0; c < kCategoryCount; ++c) t.hasSpec[c].assign(n[c], 0);
    return t;
}

int hexDist(int x, int y, int cx, int cy)
{
    const int q = x - (y >> 1), cq = cx - (cy >> 1);
    const int dq = q - cq, dr = y - cy;
    return (std::abs(dq) + std::abs(dr) + std::abs(dq + dr)) / 2;
}

// terrain as heightfield::patternCellFlags reads it: 0 grassland, 5 coast, 6 ocean; a mountain at the centre
std::string islandClasses(uint32_t w, uint32_t h, int cx, int cy, int landR, int coastR)
{
    std::string cls(static_cast<size_t>(w) * h, 'o');
    for (uint32_t y = 0; y < h; ++y)
        for (uint32_t x = 0; x < w; ++x) {
            const int d = hexDist(static_cast<int>(x), static_cast<int>(y), cx, cy);
            heightfield::PlotInfo p;
            p.terrain = d <= landR ? 0 : (d <= coastR ? 5 : 6);
            p.mountain = d == 0;
            cls[static_cast<size_t>(y) * w + x] = coastClassOf(heightfield::patternCellFlags(p));
        }
    return cls;
}

const uint32_t kW = 24, kH = 16;
const int kCx = 12, kCy = 8, kLandR = 4, kCoastR = 6;

// every land plot of the island but the mountain a farm
LayoutInput islandFarms(bool coast, uint32_t seed = 0x3DFC9816u)
{
    LayoutInput in;
    in.gameSeed = 4242;
    in.mapW = kW;
    in.mapH = kH;
    in.worldRect[2] = static_cast<float>(64 * kW - 1);
    in.worldRect[3] = static_cast<float>(64 * (kH + 4) - 1);
    in.types = vpTypes();
    for (uint32_t y = 0; y < kH; ++y)
        for (uint32_t x = 0; x < kW; ++x) {
            const int d = hexDist(static_cast<int>(x), static_cast<int>(y), kCx, kCy);
            if (d == 0 || d > kLandR) continue;
            FarmPlot p;
            p.x = static_cast<int32_t>(x);
            p.y = static_cast<int32_t>(y);
            p.artType = 4;
            in.plots.push_back(p);
        }
    if (coast) {
        in.coast.have = true;
        in.coast.seed = seed;
        in.coast.wrapX = false;
        in.coast.cls = islandClasses(kW, kH, kCx, kCy, kLandR, kCoastR);
    }
    return in;
}

bool properCross(double ax, double ay, double bx, double by, double cx, double cy, double dx, double dy)
{
    const double rx = bx - ax, ry = by - ay, qx = dx - cx, qy = dy - cy;
    const double den = rx * qy - ry * qx;
    if (std::fabs(den) < 1e-12) return false;
    const double wx = cx - ax, wy = cy - ay;
    const double t = (wx * qy - wy * qx) / den, s = (wx * ry - wy * rx) / den;
    const double e = 1e-6;
    return t > e && t < 1 - e && s > e && s < 1 - e;
}

// field edges (L) that properly cross a segment of the coast lines (L)
size_t crossings(const FarmLayout& lay, const std::vector<std::vector<double>>& walls)
{
    size_t n = 0;
    for (const FieldPolygon& f : lay.fields) {
        const size_t k = f.corners.size() / 2;
        for (size_t i = 0; i < k; ++i) {
            const size_t j = (i + 1) % k;
            const double ax = f.corners[2 * i], ay = f.corners[2 * i + 1] / kLayoutYScale;
            const double bx = f.corners[2 * j], by = f.corners[2 * j + 1] / kLayoutYScale;
            bool hit = false;
            for (const std::vector<double>& w : walls) {
                for (size_t m = 0; !hit && m + 3 < w.size(); m += 2)
                    hit = properCross(ax, ay, bx, by, w[m], w[m + 1], w[m + 2], w[m + 3]);
                if (hit) break;
            }
            n += hit ? 1 : 0;
        }
    }
    return n;
}

// inside the closed coast lines (even-odd over all of them), (x, y) in L
bool insideCoast(const std::vector<std::vector<double>>& walls, double x, double y)
{
    bool in = false;
    for (const std::vector<double>& w : walls) {
        const size_t n = w.size() / 2;
        for (size_t i = 0, j = n - 1; i < n; j = i++) {
            const double xi = w[2 * i], yi = w[2 * i + 1], xj = w[2 * j], yj = w[2 * j + 1];
            if (((yi > y) != (yj > y)) && (x < (xj - xi) * (y - yi) / (yj - yi) + xi)) in = !in;
        }
    }
    return in;
}

double distToWalls(const std::vector<std::vector<double>>& walls, double x, double y)
{
    double best = 1e30;
    for (const std::vector<double>& w : walls)
        for (size_t m = 0; m + 3 < w.size(); m += 2) {
            const double ax = w[m], ay = w[m + 1], dx = w[m + 2] - ax, dy = w[m + 3] - ay, l2 = dx * dx + dy * dy;
            double t = l2 > 0 ? ((x - ax) * dx + (y - ay) * dy) / l2 : 0;
            t = t < 0 ? 0 : (t > 1 ? 1 : t);
            const double qx = ax + t * dx - x, qy = ay + t * dy - y;
            best = (std::min)(best, qx * qx + qy * qy);
        }
    return std::sqrt(best);
}

// the farthest any field corner lies past the coast line (outside it), in L
double maxOvershoot(const FarmLayout& lay, const std::vector<std::vector<double>>& walls)
{
    double m = 0;
    for (const FieldPolygon& f : lay.fields)
        for (size_t i = 0; i + 1 < f.corners.size(); i += 2) {
            const double x = f.corners[i], y = f.corners[i + 1] / kLayoutYScale;
            if (!insideCoast(walls, x, y)) m = (std::max)(m, distToWalls(walls, x, y));
        }
    return m;
}

double centroidOutside(const FarmLayout& lay, const std::vector<std::vector<double>>& walls, size_t& outside)
{
    outside = 0;
    for (const FieldPolygon& f : lay.fields) {
        const size_t k = f.corners.size() / 2;
        double a2 = 0, cx = 0, cy = 0;
        for (size_t i = 0; i < k; ++i) {
            const size_t j = (i + 1) % k;
            const double xi = f.corners[2 * i], yi = f.corners[2 * i + 1] / kLayoutYScale;
            const double xj = f.corners[2 * j], yj = f.corners[2 * j + 1] / kLayoutYScale;
            const double c = xi * yj - xj * yi;
            a2 += c;
            cx += (xi + xj) * c;
            cy += (yi + yj) * c;
        }
        if (a2 == 0) continue;
        if (!insideCoast(walls, cx / (3 * a2), cy / (3 * a2))) ++outside;
    }
    return lay.fields.empty() ? 0.0 : static_cast<double>(outside) / static_cast<double>(lay.fields.size());
}

}  // namespace

C5R_TEST(class_letters)
{
    heightfield::PlotInfo p;
    p.terrain = 0;
    CHECK_EQ(coastClassOf(heightfield::patternCellFlags(p)), 'L');
    p.hills = true;
    CHECK_EQ(coastClassOf(heightfield::patternCellFlags(p)), 'L');
    p.mountain = true;
    CHECK_EQ(coastClassOf(heightfield::patternCellFlags(p)), 'M');
    p = heightfield::PlotInfo();
    p.terrain = 5;
    CHECK_EQ(coastClassOf(heightfield::patternCellFlags(p)), 'c');
    p.terrain = 6;
    CHECK_EQ(coastClassOf(heightfield::patternCellFlags(p)), 'o');
    // natural wonders by their own bit: the reef is coast, Krakatoa land, Gibraltar coast
    p.feature = 7;
    p.naturalWonder = true;
    p.featureType = "FEATURE_REEF";
    CHECK_EQ(coastClassOf(heightfield::patternCellFlags(p)), 'c');
    p.featureType = "FEATURE_VOLCANO";
    CHECK_EQ(coastClassOf(heightfield::patternCellFlags(p)), 'L');
    p.featureType = "FEATURE_GIBRALTAR";
    CHECK_EQ(coastClassOf(heightfield::patternCellFlags(p)), 'c');
    for (char c : std::string("LMco")) CHECK_EQ(coastClassOf(coastFlagsOf(c)), c);
    CHECK_EQ(coastFlagsOf('x'), 0u);
}

C5R_TEST(coast_lines_ring_the_island)
{
    const LayoutInput in = islandFarms(true);
    std::vector<std::vector<double>> walls;
    CHECK_OK(coastWallLines(in.coast, in.mapW, in.mapH, walls));
    CHECK_EQ(walls.size(), size_t(1));   // one land/coast line around the island (its coast/ocean line gives none)
    if (walls.empty()) return;
    // closed: it ends on its first point
    const std::vector<double>& w = walls[0];
    CHECK(w.size() >= 20);
    CHECK_EQ(w[0], w[w.size() - 2]);
    CHECK_EQ(w[1], w[w.size() - 1]);
    // every land plot centre of the island inside it, every ocean plot centre outside
    size_t landIn = 0, land = 0, oceanOut = 0, ocean = 0;
    for (uint32_t y = 0; y < kH; ++y)
        for (uint32_t x = 0; x < kW; ++x) {
            double c[2];
            plotCentreLayout(static_cast<int32_t>(x), static_cast<int32_t>(y), c);
            const int d = hexDist(static_cast<int>(x), static_cast<int>(y), kCx, kCy);
            const bool inside = insideCoast(walls, c[0], c[1]);
            if (d <= kLandR) {
                ++land;
                landIn += inside ? 1 : 0;
            } else if (d > kCoastR) {
                ++ocean;
                oceanOut += inside ? 0 : 1;
            }
        }
    std::printf("coast_lines_ring_the_island: %zu points; land centres inside %zu of %zu, ocean centres outside %zu of %zu\n",
                w.size() / 2, landIn, land, oceanOut, ocean);
    CHECK_EQ(landIn, land);
    CHECK_EQ(oceanOut, ocean);
    // a refusal: letters for another map size, an unknown letter
    CoastInput bad = in.coast;
    bad.cls.pop_back();
    CHECK_ERR(coastWallLines(bad, in.mapW, in.mapH, walls), Err::BadLayout);
    bad = in.coast;
    bad.cls[3] = 'x';
    CHECK_ERR(coastWallLines(bad, in.mapW, in.mapH, walls), Err::BadLayout);
    CHECK_ERR(checkInput([&] { LayoutInput b = in; b.coast.cls[5] = '?'; return b; }()), Err::BadLayout);
}

C5R_TEST(fields_stop_at_the_shore)
{
    const LayoutInput withCoast = islandFarms(true), without = islandFarms(false);
    std::vector<std::vector<double>> walls;
    CHECK_OK(coastWallLines(withCoast.coast, withCoast.mapW, withCoast.mapH, walls));
    FarmLayout a, b;
    CHECK_OK(layoutFarms(withCoast, a));
    CHECK_OK(layoutFarms(without, b));
    CHECK_OK(checkLayout(withCoast, a));
    CHECK(!a.fields.empty());
    const size_t crossA = crossings(a, walls), crossB = crossings(b, walls);
    size_t outA = 0, outB = 0;
    const double fa = centroidOutside(a, walls, outA), fb = centroidOutside(b, walls, outB);
    const double overA = maxOvershoot(a, walls), overB = maxOvershoot(b, walls);
    std::printf("fields_stop_at_the_shore: with the coast %zu fields, %zu edges crossing it, %zu centroids past it (%.1f %%), "
                "corners at most %.2f L past it; without %zu fields, %zu edges crossing, %zu centroids past it (%.1f %%), "
                "corners at most %.2f L past it\n",
                a.fields.size(), crossA, outA, 100.0 * fa, overA, b.fields.size(), crossB, outB, 100.0 * fb, overB);
    CHECK_EQ(outA, size_t(0));     // no field past the coast line (stock shows none there [L])
    CHECK(overA < 1.0);            // its corners at most the merge's drift past it (the face rings merge collinear points)
    CHECK(outB > 0);               // the layout before 5660 had fields past it (the bug of fork #98)
    CHECK(overB > 16.0);
    // every farm still has fields (the coast cuts them, it does not empty the coastal farms)
    std::vector<int> per(withCoast.plots.size(), 0);
    for (const FieldPolygon& f : a.fields) per[f.plot]++;
    size_t bare = 0;
    for (int n : per) bare += n == 0 ? 1 : 0;
    std::printf("fields_stop_at_the_shore: farms without a field %zu of %zu\n", bare, per.size());
    CHECK(bare * 10 <= per.size());
    // the buildings stand on the island's side
    FarmRowChoice rows;
    rows.level[1] = {100, 101, 102};
    rows.farmHandlerRows = 6;
    std::vector<FarmBuilding> bl;
    CHECK_OK(placeBuildings(withCoast, a, BuildingFacts(), rows, nullptr, bl));
    CHECK_EQ(bl.size(), withCoast.plots.size());
    size_t inside = 0;
    for (const FarmBuilding& r : bl) inside += insideCoast(walls, r.pos[0], r.pos[1] / kLayoutYScale) ? 1 : 0;
    std::printf("fields_stop_at_the_shore: buildings on the island's side %zu of %zu\n", inside, bl.size());
    CHECK_EQ(inside, bl.size());
    // the same input, the same layout (deterministic)
    FarmLayout a2;
    CHECK_OK(layoutFarms(withCoast, a2));
    CHECK_EQ(a2.fields.size(), a.fields.size());
    bool same = a2.fields.size() == a.fields.size();
    for (size_t i = 0; same && i < a.fields.size(); ++i) same = a.fields[i].corners == a2.fields[i].corners;
    CHECK(same);
}

C5R_TEST(span_text_carries_the_coast)
{
    const LayoutInput in = islandFarms(true);
    const std::string t = spanText(in, 9, 3);
    CHECK(t.find(" coast=1039964182,0,") != std::string::npos);
    LayoutInput back;
    int farm = -1, wheat = -1;
    CHECK_OK(parseSpanText(t, back, farm, wheat));
    CHECK_EQ(farm, 9);
    CHECK_EQ(wheat, 3);
    back.types = in.types;
    CHECK(sameInput(in, back));
    // a text without the coast (every text before 5660): no coast
    const LayoutInput old = islandFarms(false);
    const std::string t0 = spanText(old, 9, 3);
    CHECK(t0.find("coast") == std::string::npos);
    LayoutInput back0;
    CHECK_OK(parseSpanText(t0, back0, farm, wheat));
    CHECK(!back0.coast.have);
    back0.types = old.types;
    CHECK(sameInput(old, back0));
    CHECK(!sameInput(in, back0));
    // malformed coast fields
    CHECK_ERR(parseSpanText(t0 + " coast=1,2,LL", back0, farm, wheat), Err::BadLayout);   // wrap 2
    CHECK_ERR(parseSpanText(t0 + " coast=1,0,LL", back0, farm, wheat), Err::BadLayout);   // not W x H letters
    CHECK_ERR(parseSpanText(t0 + " coastal", back0, farm, wheat), Err::BadLayout);
}

C5R_TEST(cache_follows_the_coast)
{
    BlockCache cache;
    cache.threads = 2;
    const LayoutInput a = islandFarms(true), b = islandFarms(true, 777u), none = islandFarms(false);
    FarmLayout la, la2, lb, ln;
    CHECK_OK(layoutFarms(a, la, &cache));
    const uint64_t m1 = cache.misses;
    CHECK(m1 > 0);
    CHECK_OK(layoutFarms(a, la2, &cache));   // the same coast: every block from the cache
    CHECK_EQ(cache.misses, m1);
    CHECK_EQ(la2.fields.size(), la.fields.size());
    CHECK_OK(layoutFarms(b, lb, &cache));    // another jitter: the blocks the coast passes are laid out again
    const uint64_t m2 = cache.misses;
    CHECK(m2 > m1);
    CHECK_OK(layoutFarms(none, ln, &cache)); // no coast: laid out again without it, equal to a layout without a cache
    FarmLayout lnFresh;
    CHECK_OK(layoutFarms(none, lnFresh));
    CHECK_EQ(ln.fields.size(), lnFresh.fields.size());
    bool same = ln.fields.size() == lnFresh.fields.size();
    for (size_t i = 0; same && i < ln.fields.size(); ++i) same = ln.fields[i].corners == lnFresh.fields[i].corners;
    CHECK(same);
    // and the coast again equals a fresh layout with the coast
    FarmLayout la3, laFresh;
    CHECK_OK(layoutFarms(a, la3, &cache));
    CHECK_OK(layoutFarms(a, laFresh));
    same = la3.fields.size() == laFresh.fields.size();
    for (size_t i = 0; same && i < la3.fields.size(); ++i) same = la3.fields[i].corners == laFresh.fields[i].corners;
    CHECK(same);
}

C5R_TEST_MAIN
