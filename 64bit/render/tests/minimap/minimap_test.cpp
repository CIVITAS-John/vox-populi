// render/tests/minimap/minimap_test.cpp - c5r::minimap unit tests on synthetic inputs (ticket 5202; minimap-server.md
// section 3). Every check has a negative test where one makes sense. The game-texture case reads C5R_GAME_DIR.
#include <cmath>
#include <cstdio>
#include <cstring>
#include "c5r/gamefs/gamefiles.h"
#include "c5r/minimap/minimap.h"
#include "testkit.h"

using namespace c5r;
using namespace c5r::minimap;

namespace {

bool approx(float a, float b, float eps) { return std::fabs(a - b) <= eps; }

// Solid synthetic textures: each layer its own colour, so a texel names the layer that drew it.
Textures solidTextures()
{
    static const uint8_t col[kTexCount][4] = {
        {0, 0, 200, 255},     // water
        {0, 160, 255, 255},   // shallow
        {0, 200, 0, 255},     // grass
        {255, 255, 255, 255}, // culture (white: the territory shows colour B exactly)
        {240, 240, 250, 255}, // ice
        {200, 190, 150, 255}, // fog
        {255, 255, 255, 255}, // mountain
    };
    Textures t;
    for (int i = 0; i < kTexCount; ++i) {
        std::vector<uint8_t> px(16 * 16 * 4);
        for (size_t k = 0; k < px.size(); k += 4) std::memcpy(&px[k], col[i], 4);
        t.t[i] = Textures::fromPixels(16, 16, px);
    }
    return t;
}

// A small wrapping map, all ocean and explored, box = the whole map.
Inputs oceanMap(int w, int h)
{
    Inputs in;
    in.map.width = w;
    in.map.height = h;
    in.map.wrapX = true;
    in.map.setDefaults();
    in.plots.assign((size_t)w * h, Plot());
    for (Plot& p : in.plots) { p.terrainClass = kOcean; p.flags = kExplored; }
    in.box = Box{0, 0, w - 1, h - 1};
    return in;
}

const uint8_t* texel(const Minimap& mm, int x, int y) { return &mm.rgba()[4 * ((size_t)y * mm.width() + x)]; }

// the panel pixel of a plot centre
void plotPixel(const Inputs& in, int col, int row, int& px, int& py)
{
    ViewRects r = viewStep(in);
    Vec2 c = plotCentre(in.map, col, row);
    px = (int)std::floor(in.panel.paddingX + (c.x - r.xmin[0]) / (r.xmax[0] - r.xmin[0]) * in.panel.drawnWidth);
    py = (int)std::floor((r.ymax[0] - c.y) / (r.ymax[0] - r.ymin[0]) * in.panel.height);
}

} // namespace

// 2.11 row 1: rectangle 0 of the huge save (box columns -1..126, rows 0..79, grid world 8192 x 4434.05).
C5R_TEST(view_step_huge)
{
    Inputs in = oceanMap(128, 80);
    in.box = Box{-1, 0, 126, 79};
    ViewRects r = viewStep(in);
    CHECK(approx(r.xmin[0], -4160.0f, 0.05f));
    CHECK(approx(r.xmax[0], 4064.0f, 0.05f));
    CHECK(approx((r.ymin[0] + r.ymax[0]) / 2, -27.71f, 0.05f));
    CHECK_EQ(r.count, 2);          // the view's left edge is left of the map rectangle's: a wrap copy
    CHECK_EQ(r.curvePoints, 2);
    CHECK(approx(r.xmin[1], -4160.0f + 8192.0f, 0.05f));
}

// 2.11 row 9: 0552's revealed box on Small Continents (paddingX 3, drawn width 314).
C5R_TEST(view_step_small_wide_case)
{
    Inputs in = oceanMap(66, 42);
    // 4.11: the default grid world size has the grid's H + 4 rows (2549.6; the live grid 2549.5), the plot offset H x 27.71
    CHECK(approx(in.map.gridWorldH, 55.4256f * 46, 0.05f));
    CHECK(approx(in.map.oy, 27.7128f * 42, 0.05f));
    in.panel.paddingX = 3;
    in.panel.drawnWidth = 314;
    in.box = Box{11, 20, 49, 25};
    ViewRects r = viewStep(in);
    CHECK(approx(r.xmin[0], -1569.02f, 0.05f));
    CHECK(approx(r.xmax[0], 1281.02f, 0.05f));
    CHECK(approx(r.ymin[0], -779.13f, 0.05f));
    CHECK(approx(r.ymax[0], 945.41f, 0.05f));
    CHECK_EQ(r.curvePoints, 2);
    // a tall box takes the other branch: equal x and y scale either way
    in.box = Box{20, 5, 21, 8};
    r = viewStep(in);
    float sx = in.panel.drawnWidth / (r.xmax[0] - r.xmin[0]), sy = in.panel.height / (r.ymax[0] - r.ymin[0]);
    CHECK(approx(sx, sy, 1e-5f));
    CHECK(r.curvePoints > 2);
}

C5R_TEST(validate_rejects)
{
    Inputs in = oceanMap(8, 6);
    CHECK_OK(validate(in));
    Inputs b = in; b.plots.pop_back();
    CHECK_ERR(validate(b), Err::BadLayout);
    b = in; b.plots[3].terrainClass = 3;
    CHECK_ERR(validate(b), Err::BadLayout);
    b = in; b.plots[3].owner = 64;
    CHECK_ERR(validate(b), Err::BadLayout);
    b = in; b.cities.push_back(City{48, 0});
    CHECK_ERR(validate(b), Err::BadLayout);
    b = in; b.panel.paddingX = 3;   // 3 + 320 > 320
    CHECK_ERR(validate(b), Err::BadLayout);
    b = in; b.frame.views = 5;
    CHECK_ERR(validate(b), Err::BadLayout);
    b = in; b.iceTriangles.push_back(Vec2{0, 0});
    CHECK_ERR(validate(b), Err::BadLayout);
    b = in; b.map.gridWorldW = 0;
    CHECK_ERR(validate(b), Err::BadLayout);
    // ticket 5207: the river mesh
    b = in; b.riverMesh = true; b.riverTriangles = {Vec2{0, 0}, Vec2{1, 0}};
    CHECK_ERR(validate(b), Err::BadLayout);
    b = in; b.riverTriangles = {Vec2{0, 0}, Vec2{1, 0}, Vec2{0, 1}};   // triangles without the flag
    CHECK_ERR(validate(b), Err::BadLayout);
    b = in; b.riverMesh = true; b.riverTriangles = {Vec2{0, 0}, Vec2{1, 0}, Vec2{0, NAN}};
    CHECK_ERR(validate(b), Err::BadLayout);
    b = in; b.riverMesh = true;   // a map without rivers
    CHECK_OK(validate(b));
}

C5R_TEST(file_form_round_trip_and_refusals)
{
    Inputs in = oceanMap(10, 8);
    in.plots[12].terrainClass = kLand;
    in.plots[12].owner = 3;
    in.plots[12].riverEdges = kRiverE | kRiverSW;
    in.plots[13].flags = kMountain;
    in.colours[3].a[0] = 17;
    in.colours[3].b[2] = 99;
    in.cities.push_back(City{12, 3});
    Dot d; d.plot = 40; d.size = 1.5f;
    in.dots.push_back(d);
    in.frame.views = 1;
    for (int k = 0; k < 4; ++k) in.frame.corners[0][k] = Vec2{(float)k, (float)-k};
    in.iceTriangles = {Vec2{0, 0}, Vec2{10, 0}, Vec2{0, 10}};
    in.riverMesh = true;   // ticket 5207: version 2's river block
    in.riverTriangles = {Vec2{1, 2}, Vec2{3, 4}, Vec2{5, 6}, Vec2{7, 8}, Vec2{9, 10}, Vec2{11, 12}};
    in.meshKey = 77;       // not in the file form
    std::vector<uint8_t> b = encodeInputs(in);
    CHECK_EQ(b.size(), (size_t)(608 + 4 * 80 + 8 + 12 + 32 + 24 + 8 + 48));
    CHECK_EQ(b[4], (uint8_t)2);
    Inputs out;
    CHECK_OK(decodeInputs(b.data(), b.size(), out));
    CHECK(encodeInputs(out) == b);
    CHECK_EQ((int)out.plots[12].owner, 3);
    CHECK_EQ(out.colours[3].b[2], (uint8_t)99);
    CHECK(approx(out.dots[0].size, 1.5f, 0));
    CHECK(out.riverMesh && out.riverTriangles.size() == 6 && approx(out.riverTriangles[5].y, 12.0f, 0));
    CHECK_EQ(out.meshKey, (uint64_t)0);
    // a version-1 file (5202-5206's recorders): the bytes without the river block read as "no river mesh"
    {
        std::vector<uint8_t> v1(b.begin(), b.end() - 56);
        v1[4] = 1;
        CHECK_OK(decodeInputs(v1.data(), v1.size(), out));
        CHECK(!out.riverMesh && out.riverTriangles.empty() && out.iceTriangles.size() == 3);
        std::vector<uint8_t> v1x = v1; v1x.push_back(0);   // a version-1 file with bytes after its last record
        CHECK_ERR(decodeInputs(v1x.data(), v1x.size(), out), Err::BadLayout);
        std::vector<uint8_t> v2 = v1; v2[4] = 2;            // version 2 without its river block
        CHECK_ERR(decodeInputs(v2.data(), v2.size(), out), Err::Truncated);
    }
    // the river block's refusals
    std::vector<uint8_t> x = b;
    x[b.size() - 56] = 2;   // the river flags
    CHECK_ERR(decodeInputs(x.data(), x.size(), out), Err::BadLayout);
    x = b; x[b.size() - 56] = 0;   // triangles without the flag
    CHECK_ERR(decodeInputs(x.data(), x.size(), out), Err::BadLayout);
    x = b; x[b.size() - 52] = 3;   // a count the bytes do not hold
    CHECK_ERR(decodeInputs(x.data(), x.size(), out), Err::Truncated);
    x = b; x[b.size() - 49] = 0x7F;   // a count out of range
    CHECK_ERR(decodeInputs(x.data(), x.size(), out), Err::BadLayout);
    // refusals, each for its reason
    CHECK_ERR(decodeInputs(b.data(), 10, out), Err::Truncated);
    x = b; x[0] ^= 1;
    CHECK_ERR(decodeInputs(x.data(), x.size(), out), Err::BadMagic);
    x = b; x[4] = 4;   // ticket 5946: 3 is the form with a shoreline (coast_test.cpp)
    CHECK_ERR(decodeInputs(x.data(), x.size(), out), Err::BadVersion);
    x = b; x[12] = 1;
    CHECK_ERR(decodeInputs(x.data(), x.size(), out), Err::BadLayout);
    CHECK_ERR(decodeInputs(b.data(), b.size() - 1, out), Err::Truncated);
    x = b; x.push_back(0);
    CHECK_ERR(decodeInputs(x.data(), x.size(), out), Err::BadLayout);
    x = b; x[608 + 4 * 12] = 7;   // plot 12's class
    CHECK_ERR(decodeInputs(x.data(), x.size(), out), Err::BadLayout);
    // write and read back through a file
    std::string path = test::workDir() + "/minimap_roundtrip.c5mm";
    CHECK_OK(writeInputs(path, in));
    CHECK_OK(readInputs(path, out));
    CHECK(encodeInputs(out) == b);
    CHECK_ERR(readInputs(test::workDir() + "/no_such_file.c5mm", out), Err::Io);
}

C5R_TEST(dot_clock)
{
    DotList dl;
    dl.ping(7, 100);
    std::vector<Dot> v;
    dl.fill(v);
    CHECK_EQ(v.size(), (size_t)1);
    CHECK_EQ(v[0].rgba[0], (uint8_t)255);
    CHECK_EQ(v[0].rgba[2], (uint8_t)0);
    CHECK_EQ(v[0].rgba[3], (uint8_t)255);
    CHECK(!dl.advance(0.1f));         // still on
    CHECK(dl.advance(0.15f));         // 0.25 s: off
    dl.fill(v);
    CHECK_EQ(v[0].rgba[3], (uint8_t)0);
    CHECK(dl.advance(0.2f));          // 0.45 s: on
    dl.selectUnit(55);
    CHECK_EQ(dl.size(), (size_t)2);
    for (int i = 0; i < 25; ++i) dl.advance(0.2f);   // 5.45 s: the ping ended
    CHECK_EQ(dl.size(), (size_t)1);
    dl.fill(v);
    CHECK_EQ(v[0].plot, 55);           // the selected-unit dot stays (length 0)
    dl.selectUnit(56);                 // id 0 moves
    CHECK_EQ(dl.size(), (size_t)1);
    dl.remove(0);
    CHECK_EQ(dl.size(), (size_t)0);
}

C5R_TEST(ground_corners)
{
    // the inverse view (D3DX row-major, row vectors: rows x, y, z axes and the eye); the ray of a clip corner is
    // (nx / p00, ny / p11, -1) in view space. A camera at height 100 looking straight down, north up.
    float inv[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 100, 1};
    Vec2 c[4];
    CHECK(groundCorners(inv, 1.0f, 2.0f, 0.0f, c));
    CHECK(approx(c[0].x, -100, 1e-3f) && approx(c[0].y, -50, 1e-3f));   // near-left
    CHECK(approx(c[1].x, -100, 1e-3f) && approx(c[1].y, 50, 1e-3f));    // far-left
    CHECK(approx(c[2].x, 100, 1e-3f) && approx(c[2].y, -50, 1e-3f));    // near-right
    CHECK(approx(c[3].x, 100, 1e-3f) && approx(c[3].y, 50, 1e-3f));     // far-right
    CHECK(groundCorners(inv, 1.0f, 2.0f, 10.0f, c));
    CHECK(approx(c[3].x, 90, 1e-3f));
    float up[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, -1, 0, 0, 0, 100, 1};   // looking up: no ground
    CHECK(!groundCorners(up, 1.0f, 1.0f, 0.0f, c));
}

C5R_TEST(draw_layers_synthetic)
{
    Minimap mm;
    CHECK_ERR(mm.init(Textures()), Err::NotFound);
    CHECK_OK(mm.init(solidTextures()));
    Inputs in = oceanMap(32, 20);
    in.panel.paddingX = 3;
    in.panel.drawnWidth = 314;
    bool changed = false;
    CHECK_OK(mm.update(in, &changed));
    CHECK(changed);
    CHECK_EQ(mm.width(), 320);
    // the bars beside the drawn area keep the clear colour
    CHECK_EQ(texel(mm, 1, 95)[0], (uint8_t)0);
    CHECK_EQ(texel(mm, 318, 95)[2], (uint8_t)0);
    // deep water inside: gamma 1/2.2 of the sRGB-decoded texel gives the byte back (200 within 1)
    int px, py;
    plotPixel(in, 16, 10, px, py);
    CHECK(std::abs((int)texel(mm, px, py)[2] - 200) <= 1);
    // land, territory, a city, a mountain, fog
    in.plots[10 * 32 + 16].terrainClass = kLand;
    in.plots[10 * 32 + 8].terrainClass = kLand;
    in.plots[10 * 32 + 8].owner = 2;
    in.colours[2].a[0] = 10; in.colours[2].a[1] = 20; in.colours[2].a[2] = 30;
    in.colours[2].b[0] = 200; in.colours[2].b[1] = 50; in.colours[2].b[2] = 60;
    in.plots[5 * 32 + 24].terrainClass = kLand;
    in.plots[5 * 32 + 24].owner = 2;
    in.cities.push_back(City{5 * 32 + 24, 2});
    in.plots[15 * 32 + 4].flags = 0;   // unexplored
    CHECK_OK(mm.update(in, &changed));
    CHECK(changed);
    plotPixel(in, 16, 10, px, py);
    CHECK(std::abs((int)texel(mm, px, py)[1] - 200) <= 1);    // grass
    plotPixel(in, 8, 10, px, py);
    const uint8_t* t = texel(mm, px, py);
    CHECK(std::abs((int)t[0] - 200) <= 1 && std::abs((int)t[1] - 50) <= 1 && std::abs((int)t[2] - 60) <= 1);   // colour B
    plotPixel(in, 24, 5, px, py);
    t = texel(mm, px, py);
    CHECK(std::abs((int)t[0] - 10) <= 1 && std::abs((int)t[1] - 20) <= 1 && std::abs((int)t[2] - 30) <= 1);    // colour A
    plotPixel(in, 4, 15, px, py);
    t = texel(mm, px, py);
    CHECK(std::abs((int)t[0] - 200) <= 1 && std::abs((int)t[1] - 190) <= 1 && std::abs((int)t[2] - 150) <= 1); // fog
    // no ordinary unit dots: a picture with a dot differs, the same picture without it is the base again
    std::vector<uint8_t> before = mm.rgba();
    Dot d; d.plot = 10 * 32 + 20; d.rgba[0] = 255; d.rgba[1] = 0; d.rgba[2] = 255; d.rgba[3] = 255;
    in.dots.push_back(d);
    CHECK_OK(mm.update(in, &changed));
    plotPixel(in, 20, 10, px, py);
    t = texel(mm, px, py);
    CHECK(t[0] == 255 && t[1] == 0 && t[2] == 255);
    in.dots.back().rgba[3] = 0;   // blink off
    CHECK_OK(mm.update(in, &changed));
    CHECK(mm.rgba() == before);
    CHECK_EQ(mm.counters().partialRedraws, (uint64_t)2);   // the dot on and off: sprites and fog only
}

// Ticket 5207: layer 6 from the River mesh (riverMesh true) instead of the stand-in quads; the mesh key.
C5R_TEST(river_mesh_layer)
{
    Minimap mm;
    CHECK_OK(mm.init(solidTextures()));
    Inputs in = oceanMap(32, 20);
    for (Plot& p : in.plots) p.terrainClass = kLand;   // all land: the river's shallow-water colour stands out
    in.plots[10 * 32 + 16].riverEdges = kRiverE;        // a stand-in edge at plot (16, 10)
    CHECK_OK(mm.update(in));
    const std::vector<uint8_t> standIn = mm.rgba();
    int px, py;
    plotPixel(in, 16, 10, px, py);
    // the mesh: one triangle of 3 x 3 plots around plot (8, 5), nothing at the stand-in's edge
    Vec2 c = plotCentre(in.map, 8, 5);
    in.riverMesh = true;
    in.riverTriangles = {Vec2{c.x - 96, c.y - 80}, Vec2{c.x + 96, c.y - 80}, Vec2{c.x, c.y + 80}};
    bool ch = false;
    CHECK_OK(mm.update(in, &ch));
    CHECK(ch);
    CHECK_EQ(mm.counters().fullRedraws, (uint64_t)2);
    int qx, qy;
    plotPixel(in, 8, 5, qx, qy);
    const uint8_t* t = texel(mm, qx, qy);
    CHECK(std::abs((int)t[1] - 160) <= 1 && std::abs((int)t[2] - 255) <= 1);   // shallow water at the mesh
    // the stand-in quad is gone: the edge's pixel is grass again (the edge lies between the plot centre and the next
    // column: look at every pixel within 2 px of it)
    bool shallowNearEdge = false;
    for (int dy = -2; dy <= 2; ++dy)
        for (int dx = 0; dx <= 8; ++dx) {
            const uint8_t* e = texel(mm, px + dx, py + dy);
            shallowNearEdge = shallowNearEdge || (e[2] > 200 && e[1] > 120 && e[1] < 200);
        }
    CHECK(!shallowNearEdge);
    bool standInHadIt = false;
    for (int dy = -2; dy <= 2; ++dy)
        for (int dx = 0; dx <= 8; ++dx) {
            const uint8_t* e = &standIn[4 * ((size_t)(py + dy) * 320 + px + dx)];
            standInHadIt = standInHadIt || (e[2] > 200 && e[1] > 120 && e[1] < 200);
        }
    CHECK(standInHadIt);   // the negative: without the mesh the stand-in draws there
    // riverMesh true with no triangles: no river at all
    in.riverTriangles.clear();
    CHECK_OK(mm.update(in, &ch));
    t = texel(mm, qx, qy);
    CHECK(std::abs((int)t[1] - 200) <= 1 && t[2] <= 1);   // grass
    // the key: with a caller's key the triangles are not compared; the same key = no redraw, a new key = a redraw
    in.meshKey = 5;
    CHECK_OK(mm.update(in, &ch));
    CHECK(ch);
    const uint64_t full = mm.counters().fullRedraws;
    in.riverTriangles = {Vec2{c.x - 96, c.y - 80}, Vec2{c.x + 96, c.y - 80}, Vec2{c.x, c.y + 80}};   // same key: kept
    CHECK_OK(mm.update(in, &ch));
    CHECK(!ch);
    in.meshKey = 6;
    CHECK_OK(mm.update(in, &ch));
    CHECK(ch);
    CHECK_EQ(mm.counters().fullRedraws, full + 1);
    t = texel(mm, qx, qy);
    CHECK(std::abs((int)t[1] - 160) <= 1);
    {   // equal to a fresh draw without a key
        Minimap fresh;
        CHECK_OK(fresh.init(solidTextures()));
        Inputs k = in;
        k.meshKey = 0;
        CHECK_OK(fresh.update(k));
        CHECK(fresh.rgba() == mm.rgba());
    }
    // back to no key: compared by content again (a redraw, then none)
    in.meshKey = 0;
    CHECK_OK(mm.update(in, &ch));
    CHECK(ch);
    CHECK_OK(mm.update(in, &ch));
    CHECK(!ch);
}

// FR2: the base is redrawn only on a base input change; a camera move recomposes the frame alone.
C5R_TEST(fr2_counters)
{
    Minimap mm;
    CHECK_OK(mm.init(solidTextures()));
    Inputs in = oceanMap(40, 24);
    in.frame.views = 1;
    Vec2 c0 = plotCentre(in.map, 10, 8), c1 = plotCentre(in.map, 14, 12);
    in.frame.corners[0][0] = Vec2{c0.x, c0.y};
    in.frame.corners[0][1] = Vec2{c0.x - 50, c1.y};
    in.frame.corners[0][2] = Vec2{c1.x, c0.y};
    in.frame.corners[0][3] = Vec2{c1.x + 50, c1.y};
    bool ch = false;
    CHECK_OK(mm.update(in, &ch));
    CHECK(ch);
    CHECK_OK(mm.update(in, &ch));
    CHECK(!ch);
    CHECK_EQ(mm.counters().fullRedraws, (uint64_t)1);
    CHECK_EQ(mm.counters().unchanged, (uint64_t)1);
    CHECK_EQ(mm.sequence(), (uint64_t)1);
    std::vector<uint8_t> a = mm.rgba();
    for (int k = 0; k < 4; ++k) in.frame.corners[0][k].x += 300;   // a camera move
    CHECK_OK(mm.update(in, &ch));
    CHECK(ch);
    CHECK_EQ(mm.counters().frameOnlyRedraws, (uint64_t)1);
    CHECK_EQ(mm.counters().fullRedraws, (uint64_t)1);
    CHECK(mm.rgba() != a);
    // the frame is white on the ocean: some texel brighter than the water
    bool white = false;
    for (size_t i = 0; i < mm.rgba().size(); i += 4) white = white || mm.rgba()[i] > 200;
    CHECK(white);
    in.plots[100].flags = 0;   // a fog change: the sprites and the fog over the cached lower layers
    CHECK_OK(mm.update(in, &ch));
    CHECK(ch);
    CHECK_EQ(mm.counters().partialRedraws, (uint64_t)1);
    CHECK_EQ(mm.counters().fullRedraws, (uint64_t)1);
    {   // the partial picture equals a fresh full draw of the same inputs
        Minimap fresh;
        CHECK_OK(fresh.init(solidTextures()));
        CHECK_OK(fresh.update(in));
        CHECK(fresh.rgba() == mm.rgba());
    }
    in.plots[101].owner = 1;   // a new owned land plot: every layer
    in.plots[101].terrainClass = kLand;
    CHECK_OK(mm.update(in, &ch));
    CHECK_EQ(mm.counters().fullRedraws, (uint64_t)2);
    in.iceTriangles = {Vec2{0, 0}, Vec2{200, 0}, Vec2{0, 200}};   // the ice: every layer
    CHECK_OK(mm.update(in, &ch));
    CHECK_EQ(mm.counters().fullRedraws, (uint64_t)3);
    CHECK_OK(mm.update(in, &ch));
    CHECK(!ch);
    CHECK_EQ(mm.sequence(), (uint64_t)5);
    // the frame threshold: a frame box larger than the rectangle draws no frame
    Inputs big = in;
    for (int k = 0; k < 4; ++k) { big.frame.corners[0][k].x *= 100; big.frame.corners[0][k].y *= 100; }
    Minimap m2;
    CHECK_OK(m2.init(solidTextures()));
    in.frame.views = 0;
    CHECK_OK(m2.update(in, &ch));
    std::vector<uint8_t> noFrame = m2.rgba();
    CHECK_OK(m2.update(big, &ch));
    CHECK(m2.rgba() == noFrame);
    CHECK_EQ(m2.counters().frameOnlyRedraws, (uint64_t)1);
    // a failed validate changes nothing
    Inputs bad = in; bad.plots.clear();
    CHECK_ERR(m2.update(bad, &ch), Err::BadLayout);
    CHECK(!ch);
    CHECK(m2.statsLine().find("full 1 partial 0 frame-only 1") != std::string::npos);
}

C5R_TEST(game_textures)
{
    std::string dir = test::gameDir();
    gamefs::GameFiles fs;
    CHECK_OK(fs.open(gamefs::fromUtf8(dir)));
    Textures t;
    CHECK_OK(t.load(fs));
    for (int i = 0; i < kTexCount; ++i) {
        std::printf("  %s: %d x %d, %zu mips\n", textureFile((Tex)i), t.t[i].mips[0].w, t.t[i].mips[0].h, t.t[i].mips.size());
        CHECK(t.t[i].mips[0].w >= 16);
    }
    Minimap mm;
    CHECK_OK(mm.init(t));
    Inputs in = oceanMap(20, 12);
    CHECK_OK(mm.update(in));
    // negative: a DDS that is not one
    Texture bad;
    uint8_t junk[200] = {'D', 'D', 'S', ' '};
    CHECK(!decodeDds(junk, sizeof junk, bad).ok());
}

C5R_TEST_MAIN
