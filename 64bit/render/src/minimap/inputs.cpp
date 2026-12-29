// render/src/minimap/inputs.cpp - c5r::minimap inputs: checks, the view step, the camera corners, the dot clock and the
// 'C5MM' file form (ticket 5202; research/05-graphics-composition/minimap-server.md 2.2, 2.5, 2.6 and 3.4).
#include "c5r/minimap/minimap.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace c5r { namespace minimap {

namespace {
const float kSy = 0.8660254037844386f;
const float kRowStep = 64.0f * kSy;                 // 55.4256
const float kHexHalfW = 32.0f;
const float kHexHalfH = 36.950417f;                 // 64 / sqrt(3)
const float kPadPx = 20.0f;                         // R+0x120 (2.1)
const uint32_t kFixedBytes = 608;                   // header 16 + panel 16 + map 28 + box 16 + counts 20 + colours 512

bool finite(float v) { return std::isfinite(v) != 0; }
}

void MapInfo::setDefaults()
{
    if (gridWorldW == 0) gridWorldW = 64.0f * width;
    if (gridWorldH == 0) gridWorldH = kRowStep * (height + 2 * kGridMarginRows);   // 4.11: the grid's H + 4 rows
    if (ox == 0) ox = 32.0f * width;
    if (oy == 0) oy = kRowStep * height / 2.0f;
}

Vec2 plotCentre(const MapInfo& m, int col, int row)
{
    int q = col - (row >> 1);   // arithmetic shift: rows below 0 as the EXE's offset-to-cube
    Vec2 v;
    v.x = 64.0f * q + 32.0f * row + 32.0f - m.ox;
    v.y = kRowStep * row - m.oy;
    return v;
}

Status validate(const Inputs& in)
{
    const Panel& p = in.panel;
    if (p.width < 1 || p.width > 4096 || p.height < 1 || p.height > 4096)
        return Status::fail(Err::BadLayout, "panel size out of range");
    if (p.paddingX < 0 || p.drawnWidth < 1 || p.paddingX + p.drawnWidth > p.width)
        return Status::fail(Err::BadLayout, "panel paddingX / drawnWidth outside the panel");
    const MapInfo& m = in.map;
    if (m.width < 1 || m.width > 1024 || m.height < 1 || m.height > 1024)
        return Status::fail(Err::BadLayout, "map size out of range");
    if (!finite(m.gridWorldW) || !finite(m.gridWorldH) || m.gridWorldW <= 0 || m.gridWorldH <= 0 || !finite(m.ox) ||
        !finite(m.oy))
        return Status::fail(Err::BadLayout, "map world size or offsets not set (MapInfo::setDefaults)");
    if (in.plots.size() != (size_t)m.width * (size_t)m.height)
        return Status::fail(Err::BadLayout, "plots: count is not map width x height");
    const int lim = 4 * 1024;
    if (std::abs(in.box.lowCol) > lim || std::abs(in.box.highCol) > lim || std::abs(in.box.lowRow) > lim ||
        std::abs(in.box.highRow) > lim)
        return Status::fail(Err::BadLayout, "box out of range");
    for (size_t i = 0; i < in.plots.size(); ++i) {
        const Plot& pl = in.plots[i];
        if (pl.terrainClass > kOcean || pl.owner < -1 || pl.owner >= kMaxPlayers || (pl.flags & ~3u) ||
            (pl.riverEdges & ~7u))
            return Status::fail(Err::BadLayout, "plot " + std::to_string(i) + ": a field out of range");
    }
    for (size_t i = 0; i < in.cities.size(); ++i) {
        const City& c = in.cities[i];
        if (c.plot < 0 || (size_t)c.plot >= in.plots.size() || c.owner < 0 || c.owner >= kMaxPlayers)
            return Status::fail(Err::BadLayout, "city " + std::to_string(i) + ": plot or owner out of range");
    }
    for (size_t i = 0; i < in.dots.size(); ++i) {
        const Dot& d = in.dots[i];
        if (d.plot < 0 || (size_t)d.plot >= in.plots.size() || !finite(d.size) || d.size < 0 || d.size > 64)
            return Status::fail(Err::BadLayout, "dot " + std::to_string(i) + ": plot or size out of range");
    }
    if (in.iceTriangles.size() % 3)
        return Status::fail(Err::BadLayout, "iceTriangles: not a multiple of 3 points");
    for (const Vec2& v : in.iceTriangles)
        if (!finite(v.x) || !finite(v.y))
            return Status::fail(Err::BadLayout, "iceTriangles: a point is not finite");
    if (in.riverTriangles.size() % 3)
        return Status::fail(Err::BadLayout, "riverTriangles: not a multiple of 3 points");
    if (!in.riverMesh && !in.riverTriangles.empty())
        return Status::fail(Err::BadLayout, "riverTriangles: given while riverMesh is false");
    for (const Vec2& v : in.riverTriangles)
        if (!finite(v.x) || !finite(v.y))
            return Status::fail(Err::BadLayout, "riverTriangles: a point is not finite");
    if (in.frame.views < 0 || in.frame.views > kMaxViews)
        return Status::fail(Err::BadLayout, "frame: view count out of range");
    for (int v = 0; v < in.frame.views; ++v)
        for (int k = 0; k < 4; ++k)
            if (!finite(in.frame.corners[v][k].x) || !finite(in.frame.corners[v][k].y))
                return Status::fail(Err::BadLayout, "frame: a corner is not finite");
    return Status::Ok();
}

Status checkShoreline(const Inputs& in)
{
    if (!in.shoreError.empty()) return Status::fail(Err::BadLayout, in.shoreError);
    if (in.shoreline.size() > 3 * in.plots.size())
        return Status::fail(Err::BadLayout, "shoreline: " + std::to_string(in.shoreline.size()) + " edges for " +
                            std::to_string(in.plots.size()) + " plots");
    const float reach = 256.0f;   // four hexes: the smoothing and the jitter move a point by less than one
    for (size_t i = 0; i < in.shoreline.size(); ++i) {
        const ShoreEdge& e = in.shoreline[i];
        if (e.plot < 0 || (size_t)e.plot >= in.plots.size() || e.d < 0 || e.d > 2)
            return Status::fail(Err::BadLayout, "shoreline edge " + std::to_string(i) + ": plot or direction out of range");
        for (const Vec2& p : e.p)
            if (!(std::fabs(p.x) <= reach && std::fabs(p.y) <= reach))   // a NaN fails too
                return Status::fail(Err::BadLayout, "shoreline edge " + std::to_string(i) + ": a point is not near its plot");
    }
    return Status::Ok();
}

ViewRects viewStep(const Inputs& in)
{
    const MapInfo& m = in.map;
    const Panel& p = in.panel;
    Vec2 p0 = plotCentre(m, in.box.lowCol, in.box.lowRow);
    Vec2 p1 = plotCentre(m, in.box.highCol, in.box.highRow);
    float xmin = p0.x - kHexHalfW, xmax = p1.x + kHexHalfW;
    float ymin = p0.y - kHexHalfH, ymax = p1.y + kHexHalfH;
    float w = xmax - xmin, h = ymax - ymin;
    float cx = (xmin + xmax) * 0.5f, cy = (ymin + ymax) * 0.5f;
    const float aspect = (float)p.drawnWidth / (float)p.height;   // R+0x114
    const float mxmin = m.ox - m.gridWorldW * 0.5f, mxmax = m.ox + m.gridWorldW * 0.5f;
    // the map rectangle is centred on the grid's offsets (2.1); the grid's oy is the plot-centre offset oy plus its margin
    // rows (4.11: (H + 4) x 27.71 against H x 27.71)
    const float gridOy = m.oy + kGridMarginRows * kRowStep;
    const float mymin = gridOy - m.gridWorldH * 0.5f, mymax = gridOy + m.gridWorldH * 0.5f;
    if (h > 0 && w / h <= aspect) {
        float pad = h / (float)p.height * kPadPx;
        if (m.gridWorldH <= h + 2 * pad) pad = std::max(0.0f, (m.gridWorldH - h) * 0.5f);
        ymin -= pad;
        ymax += pad;
        float hw = (ymax - ymin) * aspect * 0.5f;
        xmin = cx - hw;
        xmax = cx + hw;
    } else {
        float pad = w / (float)p.drawnWidth * kPadPx;
        if (m.gridWorldW <= w + 2 * pad) pad = std::max(0.0f, (m.gridWorldW - w) * 0.5f);
        xmin -= pad;
        xmax += pad;
        float hh = (xmax - xmin) / aspect * 0.5f;
        ymin = cy - hh;
        ymax = cy + hh;
    }
    if (ymax >= mymax && ymin <= mymin) {   // step 3, the vertical alignment
        float s = (ymax - ymin) * 0.5f - m.gridWorldH * 0.5f;
        ymin -= s;
        ymax -= s;
    }
    ViewRects r;
    r.count = 1;
    r.xmin[0] = xmin; r.xmax[0] = xmax; r.ymin[0] = ymin; r.ymax[0] = ymax;
    float s = std::max((float)p.drawnWidth / (xmax - xmin), (float)p.height / (ymax - ymin));
    r.curvePoints = std::max(2, (int)std::ceil(kHexHalfH * s * 0.25f));
    if (m.wrapX) {
        float shift = 0;
        if (xmin < mxmin) shift = m.gridWorldW;
        else if (xmax > mxmax) shift = -m.gridWorldW;
        if (shift != 0) {
            r.count = 2;
            r.xmin[1] = xmin + shift; r.xmax[1] = xmax + shift; r.ymin[1] = ymin; r.ymax[1] = ymax;
        }
    }
    return r;
}

bool groundCorners(const float inv[16], float p00, float p11, float z, Vec2 out[4])
{
    static const float ndc[4][2] = {{-1, -1}, {-1, 1}, {1, -1}, {1, 1}};   // near-left, far-left, near-right, far-right
    if (p00 == 0 || p11 == 0) return false;
    const float ex = inv[12], ey = inv[13], ez = inv[14];
    for (int k = 0; k < 4; ++k) {
        float v[4] = {ndc[k][0] / p00, ndc[k][1] / p11, -1.0f, 0.0f};
        float d[3];
        for (int j = 0; j < 3; ++j) d[j] = v[0] * inv[j] + v[1] * inv[4 + j] + v[2] * inv[8 + j] + v[3] * inv[12 + j];
        if (d[2] == 0) return false;
        float t = (z - ez) / d[2];
        if (!(t > 0) || !std::isfinite(t)) return false;
        out[k].x = ex + t * d[0];
        out[k].y = ey + t * d[1];
    }
    return true;
}

// ---- the dot clock (2.5) ----
void DotList::set(int id, int plot, const uint8_t rgb[3], float period, float size, float length)
{
    for (Entry& e : entries_)
        if (e.id == id) {
            e.plot = plot;
            std::memcpy(e.rgb, rgb, 3);
            e.period = period;
            e.size = size;
            e.length = length != 0 ? e.age + length : 0;   // the end time
            return;
        }
    Entry e;
    e.id = id;
    e.plot = plot;
    std::memcpy(e.rgb, rgb, 3);
    e.period = period;
    e.size = size;
    e.age = 0;
    e.length = length;
    e.alpha = 255;
    entries_.push_back(e);
}

void DotList::ping(int id, int plot)
{
    const uint8_t yellow[3] = {255, 255, 0};
    set(id, plot, yellow, 0.2f, 1.0f, 5.0f);
}

void DotList::selectUnit(int plot)
{
    const uint8_t white[3] = {255, 255, 255};
    set(0, plot, white, 0.5f, 1.0f, 0.0f);
}

void DotList::remove(int id)
{
    for (size_t i = 0; i < entries_.size(); ++i)
        if (entries_[i].id == id) {
            entries_.erase(entries_.begin() + (ptrdiff_t)i);
            return;
        }
}

bool DotList::advance(float seconds)
{
    bool changed = false;
    for (size_t i = 0; i < entries_.size();) {
        Entry& e = entries_[i];
        e.age += seconds;
        if (e.period > 0) {
            uint8_t a = ((long long)std::floor(e.age / e.period) % 2 == 0) ? 255 : 0;
            if (a != e.alpha) { e.alpha = a; changed = true; }
        }
        if (e.length > 0 && e.age >= e.length) {
            entries_.erase(entries_.begin() + (ptrdiff_t)i);
            changed = true;
            continue;
        }
        ++i;
    }
    return changed;
}

void DotList::fill(std::vector<Dot>& out) const
{
    out.clear();
    for (const Entry& e : entries_) {
        Dot d;
        d.plot = e.plot;
        d.rgba[0] = e.rgb[0]; d.rgba[1] = e.rgb[1]; d.rgba[2] = e.rgb[2]; d.rgba[3] = e.alpha;
        d.size = e.size;
        out.push_back(d);
    }
}

// ---- the file form 'C5MM' version 1 (section 3.4) ----
namespace {
struct W {
    std::vector<uint8_t>& b;
    void u32(uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back((uint8_t)(v >> (8 * i))); }
    void i32(int32_t v) { u32((uint32_t)v); }
    void f32(float f) { uint32_t v; std::memcpy(&v, &f, 4); u32(v); }
    void u8(uint8_t v) { b.push_back(v); }
};
struct R {
    const uint8_t* p; size_t n; size_t o = 0;
    bool need(size_t k) const { return o + k <= n; }
    uint32_t u32() { uint32_t v = (uint32_t)p[o] | (uint32_t)p[o + 1] << 8 | (uint32_t)p[o + 2] << 16 | (uint32_t)p[o + 3] << 24; o += 4; return v; }
    int32_t i32() { return (int32_t)u32(); }
    float f32() { uint32_t v = u32(); float f; std::memcpy(&f, &v, 4); return f; }
    uint8_t u8() { return p[o++]; }
};
}

std::vector<uint8_t> encodeInputs(const Inputs& in)
{
    std::vector<uint8_t> b;
    b.reserve(kFixedBytes + 4 * in.plots.size() + 8 * in.cities.size() + 12 * in.dots.size() + 32 * (size_t)kMaxViews +
              8 * in.iceTriangles.size() + 8 + 8 * in.riverTriangles.size());
    W w{b};
    w.u32(kFileMagic); w.u32(in.shoreline.empty() ? kFileVersion : kFileVersionShore); w.u32(16); w.u32(0);
    w.i32(in.panel.width); w.i32(in.panel.height); w.i32(in.panel.paddingX); w.i32(in.panel.drawnWidth);
    w.i32(in.map.width); w.i32(in.map.height); w.u32(in.map.wrapX ? 1 : 0);
    w.f32(in.map.gridWorldW); w.f32(in.map.gridWorldH); w.f32(in.map.ox); w.f32(in.map.oy);
    w.i32(in.box.lowCol); w.i32(in.box.lowRow); w.i32(in.box.highCol); w.i32(in.box.highRow);
    w.u32((uint32_t)in.plots.size()); w.u32((uint32_t)in.cities.size()); w.u32((uint32_t)in.dots.size());
    w.u32((uint32_t)in.frame.views); w.u32((uint32_t)(in.iceTriangles.size() / 3));
    for (int i = 0; i < kMaxPlayers; ++i) {
        for (int k = 0; k < 4; ++k) w.u8(in.colours[i].a[k]);
        for (int k = 0; k < 4; ++k) w.u8(in.colours[i].b[k]);
    }
    for (const Plot& p : in.plots) { w.u8(p.terrainClass); w.u8(p.flags); w.u8((uint8_t)p.owner); w.u8(p.riverEdges); }
    for (const City& c : in.cities) { w.i32(c.plot); w.i32(c.owner); }
    for (const Dot& d : in.dots) { w.i32(d.plot); for (int k = 0; k < 4; ++k) w.u8(d.rgba[k]); w.f32(d.size); }
    for (int v = 0; v < in.frame.views; ++v)
        for (int k = 0; k < 4; ++k) { w.f32(in.frame.corners[v][k].x); w.f32(in.frame.corners[v][k].y); }
    for (const Vec2& v : in.iceTriangles) { w.f32(v.x); w.f32(v.y); }
    // version 2 (ticket 5207): flags (bit 0 the River mesh given), the river triangle count, then 24 B per triangle
    w.u32(in.riverMesh ? 1u : 0u); w.u32((uint32_t)(in.riverTriangles.size() / 3));
    for (const Vec2& v : in.riverTriangles) { w.f32(v.x); w.f32(v.y); }
    // version 3 (ticket 5946): the edge count, then 24 B per edge; without a shoreline the bytes stay version 2's
    if (!in.shoreline.empty()) {
        w.u32((uint32_t)in.shoreline.size());
        for (const ShoreEdge& e : in.shoreline) { w.i32(e.plot); w.i32(e.d); for (const Vec2& p : e.p) { w.f32(p.x); w.f32(p.y); } }
    }
    return b;
}

Status decodeInputs(const uint8_t* data, size_t size, Inputs& out)
{
    R r{data, size};
    if (!r.need(16)) return Status::fail(Err::Truncated, "C5MM: shorter than the 16-byte header");
    if (r.u32() != kFileMagic) return Status::fail(Err::BadMagic, "C5MM: magic");
    uint32_t ver = r.u32();
    if (ver != 1 && ver != kFileVersion && ver != kFileVersionShore)
        return Status::fail(Err::BadVersion, "C5MM: file form version " + std::to_string(ver) + ", this reader reads 1 to 3");
    if (r.u32() != 16 || r.u32() != 0) return Status::fail(Err::BadLayout, "C5MM: header bytes or reserved word");
    if (!r.need(kFixedBytes - 16)) return Status::fail(Err::Truncated, "C5MM: fixed block");
    Inputs in;
    in.panel.width = r.i32(); in.panel.height = r.i32(); in.panel.paddingX = r.i32(); in.panel.drawnWidth = r.i32();
    in.map.width = r.i32(); in.map.height = r.i32();
    uint32_t wrap = r.u32();
    if (wrap > 1) return Status::fail(Err::BadLayout, "C5MM: wrap flag not 0 or 1");
    in.map.wrapX = wrap == 1;
    in.map.gridWorldW = r.f32(); in.map.gridWorldH = r.f32(); in.map.ox = r.f32(); in.map.oy = r.f32();
    in.box.lowCol = r.i32(); in.box.lowRow = r.i32(); in.box.highCol = r.i32(); in.box.highRow = r.i32();
    uint32_t nPlots = r.u32(), nCities = r.u32(), nDots = r.u32(), nViews = r.u32(), nIce = r.u32();
    if (nPlots > 1024u * 1024u || nCities > 65536 || nDots > 65536 || nViews > (uint32_t)kMaxViews || nIce > (1u << 22))
        return Status::fail(Err::BadLayout, "C5MM: a count out of range");
    for (int i = 0; i < kMaxPlayers; ++i) {
        for (int k = 0; k < 4; ++k) in.colours[i].a[k] = r.u8();
        for (int k = 0; k < 4; ++k) in.colours[i].b[k] = r.u8();
    }
    uint64_t want = (uint64_t)kFixedBytes + 4ull * nPlots + 8ull * nCities + 12ull * nDots + 32ull * nViews + 24ull * nIce;
    uint32_t riverFlags = 0, nRiver = 0;
    if (ver >= 2) {   // the version-2 tail after the ice records (ticket 5207)
        if (size < want + 8) return Status::fail(Err::Truncated, "C5MM: version 2 without its river block");
        R t{data, size, (size_t)want};
        riverFlags = t.u32();
        nRiver = t.u32();
        if (riverFlags > 1) return Status::fail(Err::BadLayout, "C5MM: river flags not 0 or 1");
        if (nRiver > (1u << 22)) return Status::fail(Err::BadLayout, "C5MM: a count out of range");
        if (riverFlags == 0 && nRiver != 0) return Status::fail(Err::BadLayout, "C5MM: river triangles without the river flag");
        want += 8ull + 24ull * nRiver;
    }
    if (size < want) return Status::fail(Err::Truncated, "C5MM: " + std::to_string(size) + " bytes, the counts need " + std::to_string(want));
    // version 3's tail: a tail that does not hold together costs the shoreline only (ticket 5946; Inputs::shoreError)
    uint32_t nShore = 0;
    if (ver >= 3) {
        const uint64_t have = size - want;
        if (have >= 4) { R t{data, size, (size_t)want}; nShore = t.u32(); }
        if (have < 4 || nShore == 0 || have - 4 != 24ull * nShore) {
            in.shoreError = "C5MM: the shoreline's " + std::to_string(have) + " bytes do not hold its " + std::to_string(nShore) + " edges";
            nShore = 0;
        }
        want = size;
    }
    if (size > want) return Status::fail(Err::BadLayout, "C5MM: " + std::to_string(size - want) + " bytes after the last record");
    in.plots.resize(nPlots);
    for (Plot& p : in.plots) { p.terrainClass = r.u8(); p.flags = r.u8(); p.owner = (int8_t)r.u8(); p.riverEdges = r.u8(); }
    in.cities.resize(nCities);
    for (City& c : in.cities) { c.plot = r.i32(); c.owner = r.i32(); }
    in.dots.resize(nDots);
    for (Dot& d : in.dots) { d.plot = r.i32(); for (int k = 0; k < 4; ++k) d.rgba[k] = r.u8(); d.size = r.f32(); }
    in.frame.views = (int)nViews;
    for (uint32_t v = 0; v < nViews; ++v)
        for (int k = 0; k < 4; ++k) { in.frame.corners[v][k].x = r.f32(); in.frame.corners[v][k].y = r.f32(); }
    in.iceTriangles.resize(3ull * nIce);
    for (Vec2& v : in.iceTriangles) { v.x = r.f32(); v.y = r.f32(); }
    if (ver >= 2) {
        r.o += 8;   // the flags and the count, read above
        in.riverMesh = riverFlags == 1;
        in.riverTriangles.resize(3ull * nRiver);
        for (Vec2& v : in.riverTriangles) { v.x = r.f32(); v.y = r.f32(); }
    }
    if (nShore) {
        r.o += 4;   // the count, read above
        in.shoreline.resize(nShore);
        for (ShoreEdge& e : in.shoreline) { e.plot = r.i32(); e.d = r.i32(); for (Vec2& p : e.p) { p.x = r.f32(); p.y = r.f32(); } }
        const Status s = checkShoreline(in);
        if (!s.ok()) { in.shoreline.clear(); in.shoreError = s.str(); }
    }
    C5R_TRY(validate(in));
    out = std::move(in);
    return Status::Ok();
}

Status writeInputs(const std::string& path, const Inputs& in)
{
    C5R_TRY(validate(in));
    std::vector<uint8_t> b = encodeInputs(in);
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return Status::fail(Err::Io, "cannot create " + path);
    size_t n = std::fwrite(b.data(), 1, b.size(), f);
    int rc = std::fclose(f);
    if (n != b.size() || rc != 0) return Status::fail(Err::Io, "cannot write " + path);
    return Status::Ok();
}

Status readInputs(const std::string& path, Inputs& out)
{
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return Status::fail(Err::Io, "cannot open " + path);
    std::vector<uint8_t> b;
    uint8_t buf[65536];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) b.insert(b.end(), buf, buf + n);
    std::fclose(f);
    return decodeInputs(b.data(), b.size(), out);
}

}} // namespace c5r::minimap
