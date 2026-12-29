// render/src/minimap/draw.cpp - c5r::minimap's CPU raster: the layers of minimap-server.md 2.3 in the EXE's order, the
// cell polygons and curved edges of 2.4, the sprites of 2.5, the camera frame of 2.6 and the FR2 cache (ticket 5202,
// section 3). Own code from the knowledge base's description (D83).
#include "c5r/minimap/minimap.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace c5r { namespace minimap {

namespace {

const float kRowStep = 55.42562584220407f;
const float kHy = 36.950417f;
const Vec2 kCorner[6] = {{32.0f, -kHy / 2}, {32.0f, kHy / 2}, {0.0f, kHy}, {-32.0f, kHy / 2}, {-32.0f, -kHy / 2},
                         {0.0f, -kHy}};
// cube steps (dq, dr) of the six directions 0 NE, 1 W, 2 SE, 3 SW, 4 E, 5 NW (2.4)
const int kDir[6][2] = {{0, 1}, {-1, 0}, {1, -1}, {0, -1}, {1, 0}, {-1, 1}};
const int kEdge[6][2] = {{1, 2}, {3, 4}, {5, 0}, {4, 5}, {0, 1}, {2, 3}};   // the corners of each direction's edge
const int kFan[6] = {4, 0, 5, 1, 3, 2};                                    // E, NE, NW, W, SW, SE
const int kPrev[6] = {4, 5, 3, 1, 2, 0};
const int kNext[6] = {5, 3, 4, 2, 0, 1};
const int kQ1[6] = {2, 4, 0, 5, 1, 3};                                      // F(e): the quarter points' first corner
const int kQ2[6] = {1, 3, 5, 4, 0, 2};                                      // S(e)

float srgbToLinear(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }

struct Lut {
    float lin[256];
    Lut() { for (int i = 0; i < 256; ++i) lin[i] = srgbToLinear(i / 255.0f); }
};
const Lut& lut() { static Lut l; return l; }

float clamp01(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }

// ---- the target: RGBA8, blend source alpha / inverse source alpha on the stored (gamma-encoded) values ----
struct Target {
    std::vector<uint8_t>* px;
    int w, h;
    int clipX0, clipX1;   // the viewport's columns [x0, x1)
    void blend(int x, int y, const float c[3], float a)
    {
        uint8_t* d = &(*px)[4 * ((size_t)y * w + x)];
        a = clamp01(a);
        for (int k = 0; k < 3; ++k) {
            float v = clamp01(c[k]) * a + d[k] / 255.0f * (1.0f - a);
            d[k] = (uint8_t)std::lround(clamp01(v) * 255.0f);
        }
        d[3] = 255;
    }
};

// One triangle in pixel coordinates (y down), pixel centres, 1/256 sub-pixel snapping, a tie rule that gives a shared
// edge to exactly one of its two triangles. shade(x, y, b0, b1, b2) gets the pixel and its barycentrics.
template <class F>
void rasterTri(const Target& t, Vec2 a, Vec2 b, Vec2 c, F&& shade)
{
    long long ax = std::llround(a.x * 256.0), ay = std::llround(a.y * 256.0);
    long long bx = std::llround(b.x * 256.0), by = std::llround(b.y * 256.0);
    long long cx = std::llround(c.x * 256.0), cy = std::llround(c.y * 256.0);
    long long area = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
    if (area == 0) return;
    if (area < 0) { std::swap(bx, cx); std::swap(by, cy); area = -area; }
    long long mnx = std::min(ax, std::min(bx, cx)), mxx = std::max(ax, std::max(bx, cx));
    long long mny = std::min(ay, std::min(by, cy)), mxy = std::max(ay, std::max(by, cy));
    int x0 = std::max<int>(t.clipX0, (int)std::floor(mnx / 256.0 - 0.5)), x1 = std::min<int>(t.clipX1 - 1, (int)std::ceil(mxx / 256.0));
    int y0 = std::max<int>(0, (int)std::floor(mny / 256.0 - 0.5)), y1 = std::min<int>(t.h - 1, (int)std::ceil(mxy / 256.0));
    if (x0 > x1 || y0 > y1) return;
    auto inc = [](long long ex, long long ey, long long e) { return e > 0 || (e == 0 && (ey > 0 || (ey == 0 && ex < 0))); };
    for (int y = y0; y <= y1; ++y) {
        long long py = (long long)y * 256 + 128;
        for (int x = x0; x <= x1; ++x) {
            long long px = (long long)x * 256 + 128;
            long long e0 = (cx - bx) * (py - by) - (cy - by) * (px - bx);   // opposite a
            long long e1 = (ax - cx) * (py - cy) - (ay - cy) * (px - cx);   // opposite b
            long long e2 = (bx - ax) * (py - ay) - (by - ay) * (px - ax);   // opposite c
            if (!inc(cx - bx, cy - by, e0) || !inc(ax - cx, ay - cy, e1) || !inc(bx - ax, by - ay, e2)) continue;
            float w0 = (float)e0 / area, w1 = (float)e1 / area;
            shade(x, y, w0, w1, 1.0f - w0 - w1);
        }
    }
}

// ---- texture sampling: linear, wrap, mips (sampler state 2, 2.3) ----
void fetch(const Image& im, int x, int y, bool srgb, float out[4])
{
    x %= im.w; if (x < 0) x += im.w;
    y %= im.h; if (y < 0) y += im.h;
    const uint8_t* p = &im.rgba[4 * ((size_t)y * im.w + x)];
    for (int k = 0; k < 3; ++k) out[k] = srgb ? lut().lin[p[k]] : p[k] / 255.0f;
    out[3] = p[3] / 255.0f;
}

// The filter weights' precision: 0 exact float, else that many fraction bits (a GPU's fixed-point filter weights).
int g_weightBits = 0;
float snapWeight(float t)
{
    if (g_weightBits <= 0) return t;
    float s = (float)(1 << g_weightBits);
    return std::floor(t * s + 0.5f) / s;
}

void bilinear(const Image& im, float u, float v, bool srgb, float out[4])
{
    float x = u * im.w - 0.5f, y = v * im.h - 0.5f;
    float fx = std::floor(x), fy = std::floor(y);
    int ix = (int)fx, iy = (int)fy;
    float tx = snapWeight(x - fx), ty = snapWeight(y - fy);
    float a[4], b[4], c[4], d[4];
    fetch(im, ix, iy, srgb, a);
    fetch(im, ix + 1, iy, srgb, b);
    fetch(im, ix, iy + 1, srgb, c);
    fetch(im, ix + 1, iy + 1, srgb, d);
    for (int k = 0; k < 4; ++k)
        out[k] = (a[k] * (1 - tx) + b[k] * tx) * (1 - ty) + (c[k] * (1 - tx) + d[k] * tx) * ty;
}

// rho: texels of the top level per pixel along the larger axis
void sample(const Texture& t, float u, float v, float rho, bool srgb, float out[4])
{
    u -= std::floor(u);
    v -= std::floor(v);
    float lod = rho > 1 ? std::log2(rho) : 0.0f;
    float maxLod = (float)(t.mips.size() - 1);
    if (lod > maxLod) lod = maxLod;
    int l0 = (int)std::floor(lod);
    float f = snapWeight(lod - l0);
    bilinear(t.mips[(size_t)l0], u, v, srgb, out);
    if (f > 0 && l0 + 1 < (int)t.mips.size()) {
        float o2[4];
        bilinear(t.mips[(size_t)l0 + 1], u, v, srgb, o2);
        for (int k = 0; k < 4; ++k) out[k] = out[k] * (1 - f) + o2[k] * f;
    }
}

float gammaOut(float c) { return std::pow(std::max(0.0f, c), 1.0f / 2.2f); }

// ---- the view rectangle as a pixel mapping ----
struct Mapping {
    float xmin, ymin, xmax, ymax;
    float padX, drawn, h;
    Vec2 toPx(Vec2 w) const
    {
        return Vec2{padX + (w.x - xmin) / (xmax - xmin) * drawn, (ymax - w.y) / (ymax - ymin) * h};
    }
    Vec2 toWorld(int x, int y) const
    {
        return Vec2{xmin + ((float)x + 0.5f - padX) / drawn * (xmax - xmin), ymax - ((float)y + 0.5f) / h * (ymax - ymin)};
    }
    float worldPerPx() const { return (xmax - xmin) / drawn; }
};

Mapping mappingOf(const ViewRects& r, int i, const Panel& p)
{
    return Mapping{r.xmin[i], r.ymin[i], r.xmax[i], r.ymax[i], (float)p.paddingX, (float)p.drawnWidth, (float)p.height};
}

// ---- cells (2.1, 2.4) ----
struct Cell { int cls; bool explored; int owner; };   // cls 3 = the spare cell

struct Grid {
    const Inputs& in;
    Cell at(int col, int row) const
    {
        const MapInfo& m = in.map;
        if (row < 0 || row >= m.height) return Cell{3, false, -1};
        if (m.wrapX) { col %= m.width; if (col < 0) col += m.width; }
        else if (col < 0 || col >= m.width) return Cell{3, false, -1};
        const Plot& p = in.plots[(size_t)row * m.width + col];
        return Cell{p.terrainClass, (p.flags & kExplored) != 0, p.terrainClass == kLand ? p.owner : -1};
    }
};

// A list's key: two cells are of one region when their keys are equal.
enum ListKind { kListFog, kListCoast, kListLand, kListOwner };
int keyOf(ListKind k, const Cell& c)
{
    switch (k) {
    case kListFog: return c.explored ? 0 : 1;
    case kListCoast:
    case kListLand: return c.cls;
    default: return c.owner + 1;   // the owner byte; water and the spare cell 0
    }
}

struct PolyBuilder {
    const Inputs& in;
    Grid g;
    ListKind kind;
    int n;   // curve points
    const std::vector<int32_t>* shore;   // ticket 5946: plot * 3 + d (0..2) -> an index into in.shoreline, -1 none; null: no shoreline
    static void cellOf(int q, int r, int& col, int& row) { row = r; col = q + (r >> 1); }
    int key(int q, int r) const { int c, w; cellOf(q, r, c, w); return keyOf(kind, g.at(c, w)); }
    bool differs(int q, int r, int d) const { return key(q + kDir[d][0], r + kDir[d][1]) != key(q, r); }
    Vec2 centre(int q, int r) const { int c, w; cellOf(q, r, c, w); return plotCentre(in.map, c, w); }
    bool outside(int col, int row) const
    {
        return row < 0 || row >= in.map.height || (!in.map.wrapX && (col < 0 || col >= in.map.width));
    }
    // The shoreline's points of an edge (minimap-server.md 8.1): kept by the hex on its d = 0..2 side, so the other hex reads
    // its neighbour's entry with the two points swapped. The fog list never asks.
    bool shorePoints(int q, int r, int d, Vec2 out[2]) const
    {
        if (!shore || kind == kListFog) return false;
        const int oq = d < 3 ? q : q + kDir[d][0], orow = d < 3 ? r : r + kDir[d][1];
        int col, row;
        cellOf(oq, orow, col, row);
        if (outside(col, row)) return false;
        const int w = in.map.width, wrapped = ((col % w) + w) % w;
        const int32_t i = (*shore)[((size_t)row * w + wrapped) * 3 + d % 3];
        if (i < 0) return false;
        const ShoreEdge& e = in.shoreline[(size_t)i];
        const Vec2 c = centre(oq, orow);
        for (int k = 0; k < 2; ++k) out[d < 3 ? k : 1 - k] = Vec2{c.x + e.p[k].x, c.y + e.p[k].y};
        return true;
    }
    void quarter(int q, int r, int d, Vec2 out[2]) const
    {
        if (shorePoints(q, r, d, out)) return;
        Vec2 c = centre(q, r), a = kCorner[kQ1[d]], b = kCorner[kQ2[d]];
        out[0] = Vec2{c.x + 0.75f * a.x + 0.25f * b.x, c.y + 0.75f * a.y + 0.25f * b.y};
        out[1] = Vec2{c.x + 0.25f * a.x + 0.75f * b.x, c.y + 0.25f * a.y + 0.75f * b.y};
    }
    void curve(int q, int r, int d, std::vector<Vec2>& pts) const
    {
        int pd = kPrev[d], qa = q, ra = r;
        if (!differs(q, r, pd)) { qa = q + kDir[pd][0]; ra = r + kDir[pd][1]; pd = kPrev[(pd + 3) % 6]; }
        int nd = kNext[d], qb = q, rb = r;
        if (!differs(q, r, nd)) { qb = q + kDir[nd][0]; rb = r + kDir[nd][1]; nd = kNext[(nd + 3) % 6]; }
        Vec2 ch[6];
        quarter(qa, ra, pd, ch);
        quarter(q, r, d, ch + 2);
        quarter(qb, rb, nd, ch + 4);
        Vec2 sm[4];
        for (int i = 1; i < 5; ++i)
            sm[i - 1] = Vec2{0.25f * ch[i - 1].x + 0.5f * ch[i].x + 0.25f * ch[i + 1].x,
                             0.25f * ch[i - 1].y + 0.5f * ch[i].y + 0.25f * ch[i + 1].y};
        for (int j = 0; j < n; ++j) {
            float t = 2.0f * j / (float)(n - 1);
            int s = std::min((int)std::floor(t), 1);
            float f = t - s;
            float b0 = 0.5f * (1 - f) * (1 - f), b1 = 0.5f + f - f * f, b2 = 0.5f * f * f;
            pts.push_back(Vec2{b0 * sm[s].x + b1 * sm[s + 1].x + b2 * sm[s + 2].x,
                               b0 * sm[s].y + b1 * sm[s + 1].y + b2 * sm[s + 2].y});
        }
    }
    // the cell's polygon (boundary points in fan order) at the unwrapped column
    void polygon(int col, int row, std::vector<Vec2>& pts) const
    {
        pts.clear();
        int q = col - (row >> 1), r = row;
        Vec2 c = plotCentre(in.map, col, row);
        const bool plain = kind == kListFog && outside(col, row);   // ticket 5946: the spare cell has no edge bits
        for (int i = 0; i < 6; ++i) {
            int d = kFan[i];
            if (plain || !differs(q, r, d)) {
                pts.push_back(Vec2{c.x + kCorner[kEdge[d][0]].x, c.y + kCorner[kEdge[d][0]].y});
                pts.push_back(Vec2{c.x + kCorner[kEdge[d][1]].x, c.y + kCorner[kEdge[d][1]].y});
            } else {
                curve(q, r, d, pts);
            }
        }
    }
};

} // namespace

// ---------------------------------------------------------------------------------------------------------------------
Status Minimap::init(const Textures& tex, const Options& opt)
{
    for (int i = 0; i < kTexCount; ++i) {
        if (!tex.t[i].ok()) return Status::fail(Err::NotFound, std::string("texture ") + textureFile((Tex)i) + " not loaded");
        for (const Image& m : tex.t[i].mips)
            if (m.w < 1 || m.h < 1 || m.rgba.size() != (size_t)m.w * m.h * 4)
                return Status::fail(Err::BadLayout, std::string("texture ") + textureFile((Tex)i) + ": a mip's size");
    }
    tex_ = tex;
    opt_ = opt;
    inited_ = true;
    haveBase_ = false;
    return Status::Ok();
}

std::string Minimap::statsLine() const
{
    char b[160];
    std::snprintf(b, sizeof b, "minimap: seq %llu full %llu partial %llu frame-only %llu unchanged %llu",
                  (unsigned long long)seq_, (unsigned long long)counters_.fullRedraws,
                  (unsigned long long)counters_.partialRedraws, (unsigned long long)counters_.frameOnlyRedraws,
                  (unsigned long long)counters_.unchanged);
    return shoreNote_.empty() ? std::string(b) : b + ("; shoreline not drawn: " + shoreNote_);   // ticket 5946
}

Status Minimap::update(const Inputs& in, bool* changed)
{
    if (changed) *changed = false;
    if (!inited_) return Status::fail(Err::BadLayout, "minimap: update before init");
    C5R_TRY(validate(in));
    // the keys: the inputs' C5MM bytes without the ice (compared on its own: the huge save's mesh is 10 MB)
    Inputs k;
    k.panel = in.panel;
    k.map = in.map;
    k.box = in.box;
    k.plots = in.plots;
    std::memcpy(k.colours, in.colours, sizeof k.colours);
    k.cities = in.cities;
    k.dots = in.dots;
    k.frame = in.frame;
    std::vector<uint8_t> fk = encodeInputs(k);
    k.frame = Frame();
    std::vector<uint8_t> bk = encodeInputs(k);
    k.cities.clear();
    k.dots.clear();
    for (Plot& p : k.plots) p.flags &= (uint8_t)~kExplored;
    std::vector<uint8_t> uk = encodeInputs(k);
    // the meshes and ticket 5946's shoreline (ice, ticket 5207's river): by the caller's key when it gives one, else by content
    bool iceSame;
    if (in.meshKey != 0 || meshKey_ != 0) {
        iceSame = in.meshKey == meshKey_;
    } else {
        iceSame = ice_.size() == in.iceTriangles.size() &&
                  (ice_.empty() || std::memcmp(ice_.data(), in.iceTriangles.data(), ice_.size() * sizeof(Vec2)) == 0) &&
                  riverMesh_ == in.riverMesh && river_.size() == in.riverTriangles.size() &&
                  (river_.empty() || std::memcmp(river_.data(), in.riverTriangles.data(), river_.size() * sizeof(Vec2)) == 0) &&
                  shore_.size() == in.shoreline.size() &&
                  (shore_.empty() || std::memcmp(shore_.data(), in.shoreline.data(), shore_.size() * sizeof(ShoreEdge)) == 0);
    }
    bool under = !haveBase_ || !iceSame || uk != underKey_;
    bool base = under || bk != baseKey_;
    if (!base && fk == frameKey_) {
        ++counters_.unchanged;
        return Status::Ok();
    }
    w_ = in.panel.width;
    h_ = in.panel.height;
    if (base) {
        drawBase(in, under);
        if (under) {
            underKey_.swap(uk);
            meshKey_ = in.meshKey;
            if (in.meshKey == 0) {   // the content is the key only without the caller's key (no 10 MB copy per redraw)
                ice_ = in.iceTriangles;
                river_ = in.riverTriangles;
                riverMesh_ = in.riverMesh;
                shore_ = in.shoreline;
            } else {
                ice_.clear();
                river_.clear();
                shore_.clear();
                riverMesh_ = false;
            }
            ++counters_.fullRedraws;
        } else {
            ++counters_.partialRedraws;
        }
        baseKey_.swap(bk);
        haveBase_ = true;
    } else {
        ++counters_.frameOnlyRedraws;
    }
    out_ = base_;
    drawFrame(in);
    frameKey_.swap(fk);
    ++seq_;
    if (changed) *changed = true;
    return Status::Ok();
}

// Two cached levels: under_ holds layers 0-6 (clear, water, coast, land, territory, ice, rivers), base_ = under_ plus
// layers 7-8 (sprites, fog). redrawUnder = false redraws only 7-8 over the kept under_ (a blink, a city, the fog).
void Minimap::drawBase(const Inputs& in, bool redrawUnder)
{
    const Panel& P = in.panel;
    if (redrawUnder) {
        under_.assign((size_t)P.width * P.height * 4, 0);
        for (size_t i = 3; i < under_.size(); i += 4) under_[i] = 255;   // ColorClear (0, 0, 0, 1)
    }
    Target tgt{&under_, P.width, P.height, P.paddingX, P.paddingX + P.drawnWidth};
    const ViewRects vr = viewStep(in);
    const Mapping m0 = mappingOf(vr, 0, P);
    const bool srgb = opt_.srgbTextures;
    g_weightBits = opt_.filterWeightBits;
    const float wpp = m0.worldPerPx();

    // a texture pass over world positions: uv = world x scale (the offsets 100, 211, 176, 48 are whole numbers: no shift)
    auto worldPass = [&](Tex t, float scale, int alphaMode, const float* tint) {
        const Texture& tx = tex_.t[t];
        float rho = scale * wpp * (float)tx.mips[0].w;
        return [&, t, scale, alphaMode, tint, rho](const Mapping& m, int x, int y) {
            Vec2 w = m.toWorld(x, y);
            float s[4];
            sample(tex_.t[t], w.x * scale, w.y * scale, rho, srgb, s);
            float c[3];
            for (int k = 0; k < 3; ++k) {
                float lin = s[k];
                if (tint) lin *= std::pow(tint[k], 2.2f);
                c[k] = gammaOut(lin);
            }
            tgt.blend(x, y, c, alphaMode ? s[3] : 1.0f);
        };
    };

    // layer 1: deep water over the whole rectangle (pass 7)
    if (redrawUnder) {
        auto sh = worldPass(kTexWater, 0.002f, 0, nullptr);
        Vec2 a = m0.toPx(Vec2{vr.xmin[0], vr.ymax[0]}), b = m0.toPx(Vec2{vr.xmax[0], vr.ymax[0]});
        Vec2 c = m0.toPx(Vec2{vr.xmax[0], vr.ymin[0]}), d = m0.toPx(Vec2{vr.xmin[0], vr.ymin[0]});
        auto f = [&](int x, int y, float, float, float) { sh(m0, x, y); };
        rasterTri(tgt, a, b, c, f);
        rasterTri(tgt, a, c, d, f);
    }

    // the hex range of rectangle 0 (one more column and row on each side)
    const MapInfo& M = in.map;
    int r0 = (int)std::floor((vr.ymin[0] + M.oy) / kRowStep) - 2, r1 = (int)std::ceil((vr.ymax[0] + M.oy) / kRowStep) + 2;
    int c0 = (int)std::floor((vr.xmin[0] + M.ox - 64.0f) / 64.0f) - 2, c1 = (int)std::ceil((vr.xmax[0] + M.ox) / 64.0f) + 2;
    Grid grid{in};
    // ticket 5946: the shoreline by plot and direction, for the layers below that ask it (none of them on a partial redraw)
    std::vector<int32_t> shoreAt;
    if (redrawUnder) {
        const Status st = checkShoreline(in);
        shoreNote_ = st.ok() ? std::string() : st.str();
        if (st.ok() && !in.shoreline.empty()) {
            shoreAt.assign(3 * in.plots.size(), -1);
            for (size_t i = 0; i < in.shoreline.size(); ++i)
                shoreAt[3 * (size_t)in.shoreline[i].plot + (size_t)in.shoreline[i].d] = (int32_t)i;
        }
    }
    const std::vector<int32_t>* shore = shoreAt.empty() ? nullptr : &shoreAt;
    std::vector<Vec2> poly;
    auto drawCells = [&](ListKind kind, int ownerSel, Tex t, float scale, int alphaMode, const float* tint) {
        auto sh = worldPass(t, scale, alphaMode, tint);
        PolyBuilder pb{in, grid, kind, vr.curvePoints, shore};
        for (int row = r0; row <= r1; ++row)
            for (int col = c0; col <= c1; ++col) {
                Cell c = grid.at(col, row);
                bool member = kind == kListFog ? !c.explored
                            : kind == kListCoast ? c.cls == kCoast
                            : kind == kListLand ? c.cls == kLand
                            : c.owner == ownerSel;
                if (!member) continue;
                pb.polygon(col, row, poly);
                Vec2 ctr = m0.toPx(plotCentre(M, col, row));
                auto f = [&](int x, int y, float, float, float) { sh(m0, x, y); };
                for (size_t i = 0; i < poly.size(); ++i)
                    rasterTri(tgt, ctr, m0.toPx(poly[i]), m0.toPx(poly[(i + 1) % poly.size()]), f);
            }
    };
    if (redrawUnder) {
        drawCells(kListCoast, 0, kTexShallow, 0.002f, 1, nullptr);   // layer 2 (pass 4)
        drawCells(kListLand, 0, kTexGrass, 0.002f, 1, nullptr);      // layer 3 (pass 1)
    }
    // layer 4: territory, per owner in the order owners are first met in the rectangle (pass 2, colour B)
    if (redrawUnder) {
        std::vector<int> order;
        bool seen[kMaxPlayers] = {};
        for (int row = r0; row <= r1; ++row)
            for (int col = c0; col <= c1; ++col) {
                Cell c = grid.at(col, row);
                if (c.owner >= 0 && !seen[c.owner]) { seen[c.owner] = true; order.push_back(c.owner); }
            }
        for (int o : order) {
            float tint[3];
            for (int k = 0; k < 3; ++k) tint[k] = in.colours[o].b[k] / 255.0f;
            drawCells(kListOwner, o, kTexCulture, 0.002f, 0, tint);
        }
    }
    // layer 5: polar ice (pass 9), each triangle at -W, 0, +W when it meets rectangle 0
    if (redrawUnder && !in.iceTriangles.empty()) {
        auto sh = worldPass(kTexIce, 0.01f, 0, nullptr);
        auto f = [&](int x, int y, float, float, float) { sh(m0, x, y); };
        for (int s = -1; s <= 1; ++s) {
            float dx = s * M.gridWorldW;
            for (size_t i = 0; i + 2 < in.iceTriangles.size(); i += 3) {
                Vec2 a = in.iceTriangles[i], b = in.iceTriangles[i + 1], c = in.iceTriangles[i + 2];
                float mnx = std::min(a.x, std::min(b.x, c.x)) + dx, mxx = std::max(a.x, std::max(b.x, c.x)) + dx;
                float mny = std::min(a.y, std::min(b.y, c.y)), mxy = std::max(a.y, std::max(b.y, c.y));
                if (mxx < vr.xmin[0] || mnx > vr.xmax[0] || mxy < vr.ymin[0] || mny > vr.ymax[0]) continue;
                // the shader's uv follows the shifted position
                rasterTri(tgt, m0.toPx(Vec2{a.x + dx, a.y}), m0.toPx(Vec2{b.x + dx, b.y}), m0.toPx(Vec2{c.x + dx, c.y}), f);
            }
        }
    }
    // layer 6 for each view rectangle, then layer 7 for each ([I] two loops: the rectangle-1 copies fall outside the
    // panel on every recorded state, so the interleaving was not checked)
    const float half = 0.5f * std::max(M.gridWorldW, M.gridWorldH) / (float)std::max(M.width, M.height);   // D+0x22C
    for (int ri = 0; ri < vr.count && redrawUnder; ++ri) {
        const Mapping m = mappingOf(vr, ri, P);
        // layer 6: rivers (pass 3). Ticket 5207: the River system's whole mesh (its world x, y; the EXE draws every
        // triangle and lets the viewport clip, 2.3); without it each river edge becomes a quad of riverWidth [I].
        if (opt_.drawRivers && in.riverMesh) {
            auto sh = worldPass(kTexShallow, 0.002f, 1, nullptr);
            auto f = [&](int x, int y, float, float, float) { sh(m, x, y); };
            for (size_t i = 0; i + 2 < in.riverTriangles.size(); i += 3) {
                const Vec2 a = in.riverTriangles[i], b = in.riverTriangles[i + 1], c = in.riverTriangles[i + 2];
                const float mnx = std::min(a.x, std::min(b.x, c.x)), mxx = std::max(a.x, std::max(b.x, c.x));
                const float mny = std::min(a.y, std::min(b.y, c.y)), mxy = std::max(a.y, std::max(b.y, c.y));
                if (mxx < m.xmin || mnx > m.xmax || mxy < m.ymin || mny > m.ymax) continue;   // outside: no pixel
                rasterTri(tgt, m.toPx(a), m.toPx(b), m.toPx(c), f);
            }
        } else if (opt_.drawRivers) {
            auto sh = worldPass(kTexShallow, 0.002f, 1, nullptr);
            auto f = [&](int x, int y, float, float, float) { sh(m, x, y); };
            const int edgeDir[3] = {4, 2, 3};   // E, SE, SW
            for (int row = 0; row < M.height; ++row)
                for (int col = 0; col < M.width; ++col) {
                    uint8_t re = in.plots[(size_t)row * M.width + col].riverEdges;
                    if (!re) continue;
                    Vec2 c = plotCentre(M, col, row);
                    for (int e = 0; e < 3; ++e) {
                        if (!(re & (1u << e))) continue;
                        Vec2 a{c.x + kCorner[kEdge[edgeDir[e]][0]].x, c.y + kCorner[kEdge[edgeDir[e]][0]].y};
                        Vec2 b{c.x + kCorner[kEdge[edgeDir[e]][1]].x, c.y + kCorner[kEdge[edgeDir[e]][1]].y};
                        float dx = b.x - a.x, dy = b.y - a.y, L = std::sqrt(dx * dx + dy * dy);
                        float nx = -dy / L * opt_.riverWidth * 0.5f, ny = dx / L * opt_.riverWidth * 0.5f;
                        Vec2 p0 = m.toPx(Vec2{a.x + nx, a.y + ny}), p1 = m.toPx(Vec2{b.x + nx, b.y + ny});
                        Vec2 p2 = m.toPx(Vec2{b.x - nx, b.y - ny}), p3 = m.toPx(Vec2{a.x - nx, a.y - ny});
                        rasterTri(tgt, p0, p1, p2, f);
                        rasterTri(tgt, p0, p2, p3, f);
                    }
                }
        }
    }
    base_ = under_;
    tgt.px = &base_;
    for (int ri = 0; ri < vr.count; ++ri) {
        const Mapping m = mappingOf(vr, ri, P);
        // layer 7: sprites: cities (colour A), dots, mountains (2.5)
        auto keep = [&](Vec2 c) {
            for (int k = 0; k < vr.count; ++k)
                if (c.x + 32.0f >= vr.xmin[k] && c.x - 32.0f <= vr.xmax[k] && c.y + kHy >= vr.ymin[k] && c.y - kHy <= vr.ymax[k])
                    return true;
            return false;
        };
        auto dot = [&](Vec2 c, float s, const uint8_t rgba[4]) {
            if (!keep(c)) return;
            Vec2 tl = m.toPx(Vec2{c.x - s, c.y + s}), tr = m.toPx(Vec2{c.x + s, c.y + s});
            Vec2 br = m.toPx(Vec2{c.x + s, c.y - s}), bl = m.toPx(Vec2{c.x - s, c.y - s});
            float col[3];
            for (int k = 0; k < 3; ++k) col[k] = gammaOut(std::pow(rgba[k] / 255.0f, 2.2f));
            auto f = [&](int x, int y, float, float, float) {
                Vec2 w = m.toWorld(x, y);
                float u = (w.x - (c.x - s)) / (2 * s), v = ((c.y + s) - w.y) / (2 * s);
                float d = 2.0f * std::sqrt((u - 0.5f) * (u - 0.5f) + (v - 0.5f) * (v - 0.5f));
                float t = clamp01((d - 0.8f) / 0.2f);
                float ss = t * t * (3 - 2 * t);
                tgt.blend(x, y, col, rgba[3] / 255.0f * (1.0f - ss));
            };
            rasterTri(tgt, tl, tr, br, f);
            rasterTri(tgt, tl, br, bl, f);
        };
        for (const City& ct : in.cities) {
            int col = ct.plot % M.width, row = ct.plot / M.width;
            dot(plotCentre(M, col, row), half, in.colours[ct.owner].a);
        }
        for (const Dot& d : in.dots) {
            int col = d.plot % M.width, row = d.plot / M.width;
            dot(plotCentre(M, col, row), half * d.size, d.rgba);
        }
        const Texture& mt = tex_.t[kTexMountain];
        float rho = m.worldPerPx() / (2 * half) * (float)mt.mips[0].w;
        for (int row = 0; row < M.height; ++row)
            for (int col = 0; col < M.width; ++col) {
                if (!(in.plots[(size_t)row * M.width + col].flags & kMountain)) continue;
                Vec2 c = plotCentre(M, col, row);
                if (!keep(c)) continue;
                float s = half;
                Vec2 tl = m.toPx(Vec2{c.x - s, c.y + s}), tr = m.toPx(Vec2{c.x + s, c.y + s});
                Vec2 br = m.toPx(Vec2{c.x + s, c.y - s}), bl = m.toPx(Vec2{c.x - s, c.y - s});
                auto f = [&](int x, int y, float, float, float) {
                    Vec2 w = m.toWorld(x, y);
                    float u = (w.x - (c.x - s)) / (2 * s), v = ((c.y + s) - w.y) / (2 * s);
                    float smp[4];
                    sample(mt, clamp01(u), clamp01(v), rho, srgb, smp);
                    float cc[3] = {gammaOut(smp[0]), gammaOut(smp[1]), gammaOut(smp[2])};
                    tgt.blend(x, y, cc, smp[3]);
                };
                rasterTri(tgt, tl, tr, br, f);
                rasterTri(tgt, tl, br, bl, f);
            }
    }
    // layer 8: unexplored cells (pass 0), the fog texture fixed to the panel (uv from the drawn area's position)
    {
        const Texture& ft = tex_.t[kTexFog];
        float rho = std::max((float)ft.mips[0].w / (float)P.drawnWidth, (float)ft.mips[0].h / (float)P.height);
        PolyBuilder pb{in, grid, kListFog, vr.curvePoints, nullptr};
        auto f = [&](int x, int y, float, float, float) {
            float u = ((float)x + 0.5f - (float)P.paddingX) / (float)P.drawnWidth, v = ((float)y + 0.5f) / (float)P.height;
            float s[4];
            sample(ft, u, v, rho, srgb, s);
            float c[3] = {gammaOut(s[0]), gammaOut(s[1]), gammaOut(s[2])};
            tgt.blend(x, y, c, 1.0f);
        };
        for (int row = r0; row <= r1; ++row)
            for (int col = c0; col <= c1; ++col) {
                if (grid.at(col, row).explored) continue;
                pb.polygon(col, row, poly);
                Vec2 ctr = m0.toPx(plotCentre(M, col, row));
                for (size_t i = 0; i < poly.size(); ++i)
                    rasterTri(tgt, ctr, m0.toPx(poly[i]), m0.toPx(poly[(i + 1) % poly.size()]), f);
            }
    }
}

void Minimap::drawFrame(const Inputs& in)
{
    if (in.frame.views < 1) return;
    const Panel& P = in.panel;
    const ViewRects vr = viewStep(in);
    // the threshold (2.3 group 9): the rectangle larger than view 0's frame box on at least one axis
    float fx0 = 1e30f, fx1 = -1e30f, fy0 = 1e30f, fy1 = -1e30f;
    for (int k = 0; k < 4; ++k) {
        fx0 = std::min(fx0, in.frame.corners[0][k].x); fx1 = std::max(fx1, in.frame.corners[0][k].x);
        fy0 = std::min(fy0, in.frame.corners[0][k].y); fy1 = std::max(fy1, in.frame.corners[0][k].y);
    }
    float ratio = std::max((vr.xmax[0] - vr.xmin[0]) / std::max(fx1 - fx0, 1e-6f),
                           (vr.ymax[0] - vr.ymin[0]) / std::max(fy1 - fy0, 1e-6f));
    if (!(ratio > 1.0f)) return;
    Target tgt{&out_, P.width, P.height, P.paddingX, P.paddingX + P.drawnWidth};
    static const int idx[48] = {0, 1, 5, 0, 5, 4, 1, 3, 5, 3, 5, 7, 3, 7, 6, 3, 6, 2, 0, 4, 6, 0, 6, 2,
                                0, 9, 1, 0, 9, 8, 1, 11, 9, 1, 11, 3, 3, 10, 11, 3, 10, 2, 0, 2, 10, 0, 10, 8};
    for (int ri = 0; ri < vr.count; ++ri) {
        const Mapping m = mappingOf(vr, ri, P);
        for (int v = 0; v < in.frame.views; ++v) {
            Vec2 c[4];
            for (int k = 0; k < 4; ++k) c[k] = m.toPx(in.frame.corners[v][k]);
            auto unit5 = [](Vec2 p, Vec2 q) {
                float dx = q.x - p.x, dy = q.y - p.y, n = std::sqrt(dx * dx + dy * dy);
                return n > 0 ? Vec2{dx / n * 5.0f, dy / n * 5.0f} : Vec2{0, 0};
            };
            Vec2 A = unit5(c[0], c[3]), B = unit5(c[1], c[2]);
            Vec2 vx[12] = {c[0], c[1], c[2], c[3],
                           {c[0].x + A.x, c[0].y + A.y}, {c[1].x + B.x, c[1].y + B.y}, {c[2].x - B.x, c[2].y - B.y},
                           {c[3].x - A.x, c[3].y - A.y}, {c[0].x - A.x, c[0].y - A.y}, {c[1].x - B.x, c[1].y - B.y},
                           {c[2].x + B.x, c[2].y + B.y}, {c[3].x + A.x, c[3].y + A.y}};
            for (int t = 0; t < 48; t += 3) {
                float cv[3] = {idx[t] < 4 ? 1.0f : 0.0f, idx[t + 1] < 4 ? 1.0f : 0.0f, idx[t + 2] < 4 ? 1.0f : 0.0f};
                Vec2 a = vx[idx[t]], b = vx[idx[t + 1]], cc = vx[idx[t + 2]];
                // rasterTri may swap b and c for its winding: interpolate from the pixel itself instead
                auto f = [&](int x, int y, float, float, float) {
                    float px = x + 0.5f, py = y + 0.5f;
                    float den = (b.y - cc.y) * (a.x - cc.x) + (cc.x - b.x) * (a.y - cc.y);
                    if (den == 0) return;
                    float l0 = ((b.y - cc.y) * (px - cc.x) + (cc.x - b.x) * (py - cc.y)) / den;
                    float l1 = ((cc.y - a.y) * (px - cc.x) + (a.x - cc.x) * (py - cc.y)) / den;
                    float val = clamp01(l0 * cv[0] + l1 * cv[1] + (1 - l0 - l1) * cv[2]);
                    float col[3] = {val, val, val};
                    tgt.blend(x, y, col, std::sqrt(val));
                };
                rasterTri(tgt, a, b, cc, f);
            }
        }
    }
}

}} // namespace c5r::minimap
