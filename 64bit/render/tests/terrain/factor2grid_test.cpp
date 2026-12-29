// Ticket 5677 (VP64 fork issue #102, CIVITAS-John's idea): the factor-2 shared grid against the tessellated draw.
// - The grid's vertex IDs and triangle list (no device).
// - Stream-out: a pass-through geometry shader with stream output (Options::testGs) reads the primitives the rasteriser
//   gets from each path; the grid must hand it the tessellator's triangles patch by patch, every vertex attribute bit
//   for bit (terrain-surface.md 16.3). The order of the triangles inside a patch is the implementation's own (16.2):
//   the comparison does not depend on it. C5R_FACTOR2GRID_WARP=1 runs every test on the WARP device.
// - Pictures: real recorded fields and cameras (the ground truth of epic 3000, tiny and huge), the EXE's pixel shaders with
//   every input bound (caches t0 / t8, overlay, fog of war, shadow, distance fog and spec map from the install): the
//   colour and the world position of every pixel equal, over the EXE's LOD rule, fixed levels and a camera move.
// - Off, other factors and the Screen Overlay pass: unchanged.
// The device tests need C5R_EXE (the EXE's TerrainShader programs) and C5R_GAME_DIR; the recorded fields C5R_GT (default
// D:/c5-64bit-work/i2-ground-truth). Without them they skip or fail as terrain_test does.
#include <windows.h>
#include <d3dcompiler.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <vector>
#include "c5r/heightfield/heightfield.h"
#include "c5r/terrain/factor2grid.h"
#include "c5r/terrain/terrain.h"
#include "terrainshot_core.h"
#include "testkit.h"

using namespace c5r;
using namespace c5r::terrain;

namespace {

std::wstring wide(const std::string& s) { return std::wstring(s.begin(), s.end()); }

template <class T> void rel(T*& p) {
    if (p) p->Release();
    p = nullptr;
}

template <class F> heightfield::HeightGrid makeGrid(uint32_t mapW, uint32_t mapH, F f, bool wrap = false) {
    heightfield::HeightGrid g;
    g.mapW = mapW;
    g.mapH = mapH;
    g.samplesX = mapW * 64;
    g.samplesY = mapH * 64;
    g.wrapX = wrap;
    g.sx = 1.0f;
    g.sy = 0.866f;
    g.sz = 0.2f;
    g.ox = static_cast<float>(mapW * 32);
    g.oy = static_cast<float>(mapH) * 32 * 0.866f;
    g.waterZ = 10.117f;
    g.h.resize(static_cast<size_t>(g.samplesX) * g.samplesY);
    for (uint32_t r = 0; r < g.samplesY; ++r)
        for (uint32_t c = 0; c < g.samplesX; ++c) g.h[g.index(c, r)] = f(c, r);
    return g;
}

// rough hills with sharp steps (whole-byte cliffs, as coasts and mountains have)
uint16_t hills(uint32_t c, uint32_t r) {
    uint32_t h = (c * 2654435761u) ^ (r * 40503u + 0x9E37u);
    h ^= h >> 13;
    const double s = 9000.0 + 7000.0 * std::sin(c * 0.11) * std::cos(r * 0.07) + 3000.0 * std::sin((c + 2 * r) * 0.31);
    return static_cast<uint16_t>(std::min(65535.0, std::max(0.0, s + ((h & 7u) == 0 ? 2500.0 : 0.0))));
}

Camera downCamera(float cx, float cy, float height, uint32_t w, uint32_t h, float tilt = 0.0f) {
    Camera c;
    const float co = std::cos(tilt), s = std::sin(tilt);
    // eye at (cx, cy + height * tan(tilt), height) looking toward (cx, cy, 0): the view tilts toward -y
    const float ey = cy + height * std::tan(tilt);
    const float v[16] = {1, 0, 0, 0, 0, co, s, 0, 0, -s, co, 0, -cx, -ey * co + height * s, -ey * s - height * co, 1};
    std::memcpy(c.view, v, sizeof v);
    const float n = 1.0f, f = 3000.0f;
    const float ys = 1.0f / std::tan(15.0f * 3.14159265f / 180.0f), xs = ys * static_cast<float>(h) / static_cast<float>(w);
    const float p[16] = {xs, 0, 0, 0, 0, ys, 0, 0, 0, 0, f / (n - f), -1, 0, 0, n * f / (n - f), 0};
    std::memcpy(c.proj, p, sizeof p);
    c.width = w;
    c.height = h;
    return c;
}

// A noise texture (any format the inputs take), so that a uv off by a fraction of a texel changes the picture.
ID3D11ShaderResourceView* noiseTexture(ID3D11Device* dev, uint32_t w, uint32_t h, DXGI_FORMAT f, uint32_t seed) {
    const uint32_t bpp = f == DXGI_FORMAT_R16_UNORM ? 2 : 4;
    std::vector<uint8_t> px(static_cast<size_t>(w) * h * bpp);
    uint32_t s = seed;
    for (uint8_t& b : px) {
        s = s * 1664525u + 1013904223u;
        b = static_cast<uint8_t>(s >> 24);
    }
    if (f == DXGI_FORMAT_R8G8B8A8_UNORM && seed == 0x0F0Fu)   // the FOW mask: x and z both spread over [0, 1]
        for (size_t i = 3; i < px.size(); i += 4) px[i] = 255;
    D3D11_TEXTURE2D_DESC d = {};
    d.Width = w;
    d.Height = h;
    d.MipLevels = d.ArraySize = 1;
    d.Format = f;
    d.SampleDesc.Count = 1;
    d.Usage = D3D11_USAGE_IMMUTABLE;
    d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA sd = {px.data(), w * bpp, 0};
    ID3D11Texture2D* t = nullptr;
    ID3D11ShaderResourceView* v = nullptr;
    if (FAILED(dev->CreateTexture2D(&d, &sd, &t))) return nullptr;
    dev->CreateShaderResourceView(t, nullptr, &v);
    t->Release();
    return v;
}

struct Fixture {
    terrainshot::Device d;
    Renderer r;
    bool ok = false;
    explicit Fixture(bool withInstall) {
        const std::string exe = test::exePath();   // skips without C5R_EXE
        const std::string game = withInstall ? test::gameDir() : std::string();
        // C5R_FACTOR2GRID_WARP=1: the WARP device (another compiler and rasteriser for the same programs, 16.5's scope)
        const char* w = std::getenv("C5R_FACTOR2GRID_WARP");
        Status st = d.create(w && *w == '1');
        if (!st.ok()) {
            test::fail(__FILE__, __LINE__, "device: " + st.str());
            return;
        }
        std::printf("  adapter: %s\n", d.adapter.c_str());
        st = r.init(d.dev, wide(exe), wide(game));
        if (!st.ok()) {
            test::fail(__FILE__, __LINE__, "init: " + st.str());
            return;
        }
        ok = true;
    }
};

// The recorded field of epic 3000's ground truth (tiny or huge), or fail.
bool loadField(const char* which, heightfield::HeightGrid& g, std::string& dir) {
    const char* e = std::getenv("C5R_GT");
    dir = std::string(e && *e ? e : "D:/c5-64bit-work/i2-ground-truth") + "/" + which;
    if (GetFileAttributesA((dir + "/heightmap_info.json").c_str()) == INVALID_FILE_ATTRIBUTES) {
        test::fail(__FILE__, __LINE__, "ground truth missing: " + dir + " (set C5R_GT)");
        return false;
    }
    Status st = terrainshot::loadGroundTruth(wide(dir), g);
    if (!st.ok()) {
        test::fail(__FILE__, __LINE__, "loadGroundTruth: " + st.str());
        return false;
    }
    return true;
}

// ---- stream-out: what the rasteriser gets

const char* kSoGs = R"(
struct V { float4 pos : SV_POSITION; float3 n : NORMAL; float4 t0 : TEXCOORD0; float4 t1 : TEXCOORD1; float3 wp : TEXCOORD2;
           float2 t3 : TEXCOORD3; };
[maxvertexcount(3)] void main(triangle V i[3], inout TriangleStream<V> s) {
    s.Append(i[0]); s.Append(i[1]); s.Append(i[2]); s.RestartStrip();
}
)";
const uint32_t kSoFloats = 20;   // pos 4, n 3, t0 4, t1 4, wp 3, t3 2

struct StreamOut {
    ID3D11GeometryShader* gs = nullptr;
    ID3D11Query* stats = nullptr;
    bool ok = false;
    explicit StreamOut(ID3D11Device* dev) {
        ID3DBlob* b = nullptr;
        ID3DBlob* err = nullptr;
        if (FAILED(D3DCompile(kSoGs, std::strlen(kSoGs), "so_gs", nullptr, nullptr, "main", "gs_5_0", 0, 0, &b, &err))) {
            test::fail(__FILE__, __LINE__, std::string("so gs: ") +
                                               (err ? static_cast<const char*>(err->GetBufferPointer()) : "?"));
            rel(err);
            return;
        }
        rel(err);
        const D3D11_SO_DECLARATION_ENTRY decl[] = {{0, "SV_POSITION", 0, 0, 4, 0}, {0, "NORMAL", 0, 0, 3, 0},
                                                   {0, "TEXCOORD", 0, 0, 4, 0},    {0, "TEXCOORD", 1, 0, 4, 0},
                                                   {0, "TEXCOORD", 2, 0, 3, 0},    {0, "TEXCOORD", 3, 0, 2, 0}};
        const UINT stride = kSoFloats * 4;
        HRESULT h = dev->CreateGeometryShaderWithStreamOutput(b->GetBufferPointer(), b->GetBufferSize(), decl, 6, &stride, 1,
                                                              0, nullptr, &gs);
        rel(b);
        D3D11_QUERY_DESC q = {D3D11_QUERY_SO_STATISTICS, 0};
        if (SUCCEEDED(h)) h = dev->CreateQuery(&q, &stats);
        ok = SUCCEEDED(h);
        if (!ok) test::fail(__FILE__, __LINE__, "CreateGeometryShaderWithStreamOutput / query");
    }
    ~StreamOut() {
        rel(gs);
        rel(stats);
    }
    // One draw with the GS and a stream-out buffer of maxPrims triangles; the vertices in out (kSoFloats floats each).
    bool capture(terrainshot::Device& d, Renderer& r, const Camera& cam, Options o, uint64_t maxPrims,
                 std::vector<float>& out, FrameStats& st) {
        out.clear();
        const uint64_t bytes = maxPrims * 3 * kSoFloats * 4;
        if (bytes == 0 || bytes > 1536ull * 1024 * 1024) {
            test::fail(__FILE__, __LINE__, "stream-out buffer size " + std::to_string(bytes));
            return false;
        }
        D3D11_BUFFER_DESC bd = {};
        bd.ByteWidth = static_cast<UINT>(bytes);
        bd.Usage = D3D11_USAGE_DEFAULT;
        bd.BindFlags = D3D11_BIND_STREAM_OUTPUT;
        ID3D11Buffer* buf = nullptr;
        ID3D11Buffer* staging = nullptr;
        if (FAILED(d.dev->CreateBuffer(&bd, nullptr, &buf))) {
            test::fail(__FILE__, __LINE__, "stream-out buffer");
            return false;
        }
        bd.Usage = D3D11_USAGE_STAGING;
        bd.BindFlags = 0;
        bd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        if (FAILED(d.dev->CreateBuffer(&bd, nullptr, &staging))) {
            rel(buf);
            test::fail(__FILE__, __LINE__, "staging buffer");
            return false;
        }
        // a target of the camera's size for the draw (its picture is not read here)
        D3D11_TEXTURE2D_DESC td = {};
        td.Width = cam.width;
        td.Height = cam.height;
        td.MipLevels = td.ArraySize = 1;
        td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        td.SampleDesc.Count = 1;
        td.BindFlags = D3D11_BIND_RENDER_TARGET;
        ID3D11Texture2D* tex = nullptr;
        ID3D11RenderTargetView* rtv = nullptr;
        d.dev->CreateTexture2D(&td, nullptr, &tex);
        if (tex) d.dev->CreateRenderTargetView(tex, nullptr, &rtv);
        const UINT zero = 0;
        d.ctx->SOSetTargets(1, &buf, &zero);
        o.testGs = gs;
        o.water = false;
        d.ctx->Begin(stats);
        Status s = r.draw(d.ctx, rtv, nullptr, cam, o, &st);
        d.ctx->End(stats);
        ID3D11Buffer* none = nullptr;
        d.ctx->SOSetTargets(1, &none, &zero);
        D3D11_QUERY_DATA_SO_STATISTICS so = {};
        while (d.ctx->GetData(stats, &so, sizeof so, 0) == S_FALSE) Sleep(1);
        bool good = s.ok() && so.NumPrimitivesWritten == so.PrimitivesStorageNeeded;
        if (!s.ok()) test::fail(__FILE__, __LINE__, "draw: " + s.str());
        else if (!good) test::fail(__FILE__, __LINE__, "stream-out overflow: " + std::to_string(so.PrimitivesStorageNeeded));
        if (good) {
            d.ctx->CopyResource(staging, buf);
            D3D11_MAPPED_SUBRESOURCE m;
            if (SUCCEEDED(d.ctx->Map(staging, 0, D3D11_MAP_READ, 0, &m))) {
                const float* f = static_cast<const float*>(m.pData);
                out.assign(f, f + so.NumPrimitivesWritten * 3 * kSoFloats);
                d.ctx->Unmap(staging, 0);
            } else {
                good = false;
            }
        }
        rel(rtv);
        rel(tex);
        rel(staging);
        rel(buf);
        return good;
    }
};

// One patch of a stream (24 vertices): its vertices by domain point (du, dv in half steps, read from t0) and its 8
// triangles, each as a code of its three points rotated to start at the smallest (winding kept), sorted. The order of
// the triangles inside a patch and the first vertex of each are the tessellator's own choice (the RTX 4080 and WARP
// differ, terrain-surface.md 16.2); the patches come in the input's order on every implementation.
struct PatchView {
    const float* at[3][3] = {};
    bool consistent = true;   // every copy of one domain point bit-equal
    int tris[8] = {};
};
bool viewPatch(const float* v, PatchView& pv) {
    float lo[2] = {v[7], v[8]}, hi[2] = {v[7], v[8]};
    for (size_t i = 1; i < kFactor2GridIndicesPerPatch; ++i)
        for (int c = 0; c < 2; ++c) {
            lo[c] = std::min(lo[c], v[i * kSoFloats + 7 + c]);
            hi[c] = std::max(hi[c], v[i * kSoFloats + 7 + c]);
        }
    if (!(hi[0] > lo[0] && hi[1] > lo[1])) return false;
    for (int t = 0; t < 8; ++t) {
        int pt[3];
        for (int k = 0; k < 3; ++k) {
            const float* x = v + (static_cast<size_t>(t) * 3 + k) * kSoFloats;
            const long du = std::lround(2.0 * (x[7] - lo[0]) / (hi[0] - lo[0]));
            const long dv = std::lround(2.0 * (x[8] - lo[1]) / (hi[1] - lo[1]));
            if (du < 0 || du > 2 || dv < 0 || dv > 2) return false;
            pt[k] = static_cast<int>(du + 3 * dv);
            const float*& slot = pv.at[du][dv];
            if (!slot)
                slot = x;
            else if (std::memcmp(slot, x, kSoFloats * 4) != 0)
                pv.consistent = false;
        }
        int r = 0;
        if (pt[1] < pt[r]) r = 1;
        if (pt[2] < pt[r]) r = 2;
        pv.tris[t] = pt[r] * 81 + pt[(r + 1) % 3] * 9 + pt[(r + 2) % 3];
    }
    std::sort(pv.tris, pv.tris + 8);
    for (const auto& row : pv.at)
        for (const float* p : row)
            if (!p) return false;
    return true;
}

struct SoDiff {
    size_t vertices = 0, patches = 0, differ = 0;   // differ: domain points (9 a patch) not bit-equal
    size_t unreadable = 0, inconsistent = 0, triangles = 0, sameOrder = 0;
    float worst[6] = {0, 0, 0, 0, 0, 0};   // per attribute: pos, n, t0, t1, wp, t3
    size_t byPoint[3][3] = {};             // differing points by domain point (du, dv) in half steps
    size_t zOnly = 0;                      // differing points whose height (wp.z) differs
};
// Patch by patch: the same 8 triangles (any order, any first vertex) and every domain point bit-equal.
SoDiff compareStreams(const std::vector<float>& a, const std::vector<float>& b) {
    SoDiff d;
    d.vertices = std::min(a.size(), b.size()) / kSoFloats;
    d.patches = d.vertices / kFactor2GridIndicesPerPatch;
    const int start[7] = {0, 4, 7, 11, 15, 18, 20};
    const size_t stride = kFactor2GridIndicesPerPatch * kSoFloats;
    for (size_t p = 0; p < d.patches; ++p) {
        if (std::memcmp(&a[p * stride], &b[p * stride], stride * 4) == 0) ++d.sameOrder;
        PatchView x, y;
        if (!viewPatch(&a[p * stride], x) || !viewPatch(&b[p * stride], y)) {
            ++d.unreadable;
            continue;
        }
        if (!x.consistent || !y.consistent) ++d.inconsistent;
        if (!std::equal(x.tris, x.tris + 8, y.tris)) ++d.triangles;
        for (int du = 0; du <= 2; ++du)
            for (int dv = 0; dv <= 2; ++dv) {
                const float* u = x.at[du][dv];
                const float* w = y.at[du][dv];
                if (std::memcmp(u, w, kSoFloats * 4) == 0) continue;
                ++d.differ;
                ++d.byPoint[du][dv];
                if (u[17] != w[17]) ++d.zOnly;
                for (int k = 0; k < 6; ++k)
                    for (int i = start[k]; i < start[k + 1]; ++i) d.worst[k] = std::max(d.worst[k], std::fabs(u[i] - w[i]));
            }
    }
    return d;
}

// One stream against itself: an edge point two neighbouring patches of one tile both evaluate (patch a at du 2 and
// patch a + 1 at du 0, the same for v): how often their heights (wp.z) differ. tiles x n x n patches of 24 vertices
// each, in the patch list's order.
size_t sharedEdgeMismatches(const std::vector<float>& a, uint32_t n, size_t* compared) {
    size_t bad = 0, cmp = 0;
    const size_t perTile = static_cast<size_t>(n) * n;
    const size_t stride = kFactor2GridIndicesPerPatch * kSoFloats;
    const size_t tiles = a.size() / stride / perTile;
    std::vector<PatchView> views(perTile);
    for (size_t t = 0; t < tiles; ++t) {
        bool readable = true;
        for (size_t i = 0; i < perTile; ++i) {
            views[i] = PatchView();
            readable = viewPatch(&a[(t * perTile + i) * stride], views[i]) && readable;
        }
        if (!readable) {
            ++bad;   // counted as a mismatch so the caller's check cannot pass on a stream it could not read
            continue;
        }
        auto at = [&](uint32_t pa, uint32_t pb, int du, int dv) { return views[static_cast<size_t>(pb) * n + pa].at[du][dv]; };
        for (uint32_t pb = 0; pb < n; ++pb)
            for (uint32_t pa = 0; pa < n; ++pa)
                for (int k = 0; k <= 2; ++k) {
                    if (pa + 1 < n) {
                        ++cmp;
                        if (at(pa, pb, 2, k)[17] != at(pa + 1, pb, 0, k)[17]) ++bad;
                    }
                    if (pb + 1 < n) {
                        ++cmp;
                        if (at(pa, pb, k, 2)[17] != at(pa, pb + 1, k, 0)[17]) ++bad;
                    }
                }
    }
    if (compared) *compared = cmp;
    return bad;
}

} // namespace

// ---------------------------------------------------------------- no device

C5R_TEST(grid_vertex_ids) {
    // every grid vertex has its own ID; in x the last column is the last patch's far edge, in y each patch row has its
    // own three steps
    for (uint32_t n : {1u, 2u, 16u, 64u, 256u}) {
        std::set<uint32_t> ids;
        for (uint32_t b = 0; b < n; ++b)
            for (uint32_t dv = 0; dv <= 2; ++dv)
                for (uint32_t hx = 0; hx <= 2 * n; ++hx) {
                    const uint32_t id = factor2GridVertexId(hx, b, dv, n);
                    CHECK(id != 0xFFFFFFFFu);
                    const uint32_t cx = id & 1023u, cy = (id >> 10) & 1023u;
                    CHECK_EQ(2 * (cx >> 2) + (cx & 3u), hx);   // patch * 2 + domain step = the half step
                    CHECK_EQ(cy, (b << 2) | dv);
                    CHECK((cx >> 2) < n && (cx & 3u) <= 2u);
                    CHECK(((cx & 3u) == 2u) == (hx == 2 * n));   // domain 1 in x only on the tile's far edge
                    CHECK(id < (1u << 20));
                    ids.insert(id);
                }
        CHECK_EQ(ids.size(), static_cast<size_t>(2 * n + 1) * 3 * n);
    }
    CHECK_EQ(factor2GridVertexId(1, 0, 0, 1), 1u);                 // (patch 0, step 1) | (row 0, step 0) << 10
    CHECK_EQ(factor2GridVertexId(4, 1, 1, 2), (6u) | (5u << 10));  // x: patch 1 step 2; y: row 1 step 1
    CHECK_EQ(factor2GridVertexId(2, 1, 2, 3), (4u) | (6u << 10));  // x: patch 1 step 0 (shared); y: row 1 step 2
}

C5R_TEST(negative_grid_vertex_ids_and_indices) {
    CHECK_EQ(factor2GridVertexId(0, 0, 0, 0), 0xFFFFFFFFu);
    CHECK_EQ(factor2GridVertexId(0, 0, 0, 257), 0xFFFFFFFFu);
    CHECK_EQ(factor2GridVertexId(5, 0, 0, 2), 0xFFFFFFFFu);   // hx > 2n
    CHECK_EQ(factor2GridVertexId(0, 2, 0, 2), 0xFFFFFFFFu);   // b >= n
    CHECK_EQ(factor2GridVertexId(0, 0, 3, 2), 0xFFFFFFFFu);   // dv > 2
    std::vector<uint32_t> idx(3, 7u);
    CHECK_ERR(factor2GridIndices(0, idx), Err::BadLayout);
    CHECK_ERR(factor2GridIndices(257, idx), Err::BadLayout);
    CHECK(idx == std::vector<uint32_t>(3, 7u));   // unchanged after the failures
}

C5R_TEST(grid_indices_cover_each_patch_once) {
    for (uint32_t n : {1u, 3u, 64u, 256u}) {
        std::vector<uint32_t> idx;
        CHECK_OK(factor2GridIndices(n, idx));
        CHECK_EQ(idx.size(), static_cast<size_t>(n) * n * kFactor2GridIndicesPerPatch);
        std::set<uint32_t> used(idx.begin(), idx.end());
        CHECK_EQ(used.size(), static_cast<size_t>(2 * n + 1) * 3 * n);   // shared along each patch row
    }
    // the fan of one patch: 8 triangles of area 1/2 (half steps), one orientation, over the patch's 2 x 2 half steps,
    // every triangle with the centre (1, 1)
    double area = 0;
    int sign = 0;
    for (const auto& t : kFactor2GridFan) {
        const int ax = t[1][0] - t[0][0], ay = t[1][1] - t[0][1], bx = t[2][0] - t[0][0], by = t[2][1] - t[0][1];
        const int cr = ax * by - ay * bx;
        CHECK(cr == 1 || cr == -1);
        if (!sign) sign = cr;
        CHECK_EQ(cr, sign);
        area += 0.5 * std::abs(cr);
        bool centre = false;
        for (const auto& v : t) {
            CHECK(v[0] <= 2 && v[1] <= 2);
            centre = centre || (v[0] == 1 && v[1] == 1);
        }
        CHECK(centre);
    }
    CHECK_EQ(area, 4.0);
}

// ---------------------------------------------------------------- stream-out: the primitives

namespace {
// The tessellated and the grid draw of one camera through the stream-out GS; checks they hand the rasteriser the same
// triangles. Returns the number of vertices compared.
size_t soCompare(Fixture& fx, StreamOut& so, const Camera& cam, Options o, const char* what) {
    o.factor2Grid = false;
    FrameStats st;
    // a first draw for the tile count, then the capture with room for every patch of every drawn tile
    std::vector<float> a, b;
    terrainshot::ShotResult probe;
    fx.r.resetLod();
    if (!terrainshot::renderShot(fx.d, fx.r, cam, o, false, probe).ok()) return 0;
    uint32_t n = 0;
    exeLodGrid(fx.r.tileGrid().tileSamples + 1, probe.stats.lodLevel, &n, nullptr);
    const uint64_t maxPrims = static_cast<uint64_t>(probe.stats.tilesDrawn) * n * n * 8 + 8;
    fx.r.resetLod();
    if (!so.capture(fx.d, fx.r, cam, o, maxPrims, a, st)) return 0;
    CHECK(!st.factor2Grid);
    const uint32_t tiles = st.tilesDrawn;
    o.factor2Grid = true;
    fx.r.resetLod();
    if (!so.capture(fx.d, fx.r, cam, o, maxPrims, b, st)) return 0;
    CHECK(st.factor2Grid);
    CHECK_EQ(st.tilesDrawn, tiles);
    CHECK_EQ(a.size(), b.size());
    const SoDiff d = compareStreams(a, b);
    std::printf("  %s: L%d, %u tiles, %zu patches (%zu in the grid's own order), %zu points differ (%zu in z); other "
                "triangles %zu, unreadable %zu, inconsistent %zu; worst pos %.3g n %.3g t0 %.3g t1 %.3g wp %.3g t3 %.3g\n",
                what, st.lodLevel, tiles, d.patches, d.sameOrder, d.differ, d.zOnly, d.triangles, d.unreadable,
                d.inconsistent, d.worst[0], d.worst[1], d.worst[2], d.worst[3], d.worst[4], d.worst[5]);
    std::printf("    by domain point (du,dv): ");
    for (int dv = 0; dv <= 2; ++dv)
        for (int du = 0; du <= 2; ++du) std::printf("(%d,%d) %zu ", du, dv, d.byPoint[du][dv]);
    uint32_t n2 = 0;
    exeLodGrid(fx.r.tileGrid().tileSamples + 1, st.lodLevel, &n2, nullptr);
    size_t cmpA = 0, cmpB = 0;
    const size_t selfA = sharedEdgeMismatches(a, n2, &cmpA), selfB = sharedEdgeMismatches(b, n2, &cmpB);
    std::printf("\n    shared edge points with two heights: tessellated %zu of %zu, grid %zu of %zu\n", selfA, cmpA, selfB, cmpB);
    CHECK_EQ(selfA, selfB);   // the grid keeps the tessellated draw's own one-rounding steps between patch rows (16.3)
    CHECK_EQ(d.differ, size_t(0));
    CHECK_EQ(d.triangles, size_t(0));
    CHECK_EQ(d.unreadable, size_t(0));
    CHECK_EQ(d.inconsistent, size_t(0));
    CHECK(d.patches > 0);
    return d.vertices;
}
} // namespace

// The tessellator's 8 triangles of a factor-2 patch, read from the stream (one patch, LodStep 1): the grid's fan table
// must be the same triangles with the same winding. Their order and first vertices are the implementation's: the RTX
// 4080 gives the fan table's order exactly, WARP another (printed, not checked; terrain-surface.md 16.2).
C5R_TEST(stream_tessellator_triangles_are_the_fan_table) {
    Fixture fx(false);
    if (!fx.ok) return;
    StreamOut so(fx.d.dev);
    if (!so.ok) return;
    CHECK_OK(fx.r.setHeightField(makeGrid(1, 1, hills), 1));
    Options o;
    o.color = ColorSource::Constant;
    o.lodLevel = 0;
    o.tessFactor = 2;
    Camera cam = downCamera(0, 0, 200, 128, 128);
    std::vector<float> a;
    FrameStats st;
    if (!so.capture(fx.d, fx.r, cam, o, 64 * 64 * 8 + 8, a, st)) return;
    CHECK_EQ(a.size(), static_cast<size_t>(64 * 64 * 8 * 3 * kSoFloats));
    if (a.size() < 24 * kSoFloats) return;
    // patch (0, 0): local = t0.xy / InvGridSize - 2 (InvGridSize 1/66 for the 64-sample tile)
    int inOrder = 0;
    auto code = [](const int (&pt)[3]) {
        int r = 0;
        if (pt[1] < pt[r]) r = 1;
        if (pt[2] < pt[r]) r = 2;
        return pt[r] * 81 + pt[(r + 1) % 3] * 9 + pt[(r + 2) % 3];
    };
    std::vector<int> got, want;
    for (int t = 0; t < 8; ++t) {
        std::printf("  tri %d:", t);
        int pt[3], ft[3];
        for (int v = 0; v < 3; ++v) {
            const float* x = &a[(static_cast<size_t>(t) * 3 + v) * kSoFloats];
            const double lx = x[7] * 66.0 - 2.0, ly = x[8] * 66.0 - 2.0;
            const int hx = static_cast<int>(std::lround(lx * 2)), hy = static_cast<int>(std::lround(ly * 2));
            std::printf(" (%d,%d)", hx, hy);
            CHECK(hx >= 0 && hx <= 2 && hy >= 0 && hy <= 2);
            pt[v] = hx + 3 * hy;
            ft[v] = kFactor2GridFan[t][v][0] + 3 * kFactor2GridFan[t][v][1];
            if (hx == kFactor2GridFan[t][v][0] && hy == kFactor2GridFan[t][v][1]) ++inOrder;
        }
        std::printf("\n");
        got.push_back(code(pt));
        want.push_back(code(ft));
    }
    std::printf("  order: %s\n", inOrder == 24 ? "the fan table's" : "the implementation's own");
    std::sort(got.begin(), got.end());
    std::sort(want.begin(), want.end());
    CHECK(got == want);
}

// Synthetic hills, every level and both passes' tiles: the same primitives.
C5R_TEST(stream_grid_equals_tessellated_synthetic) {
    Fixture fx(false);
    if (!fx.ok) return;
    StreamOut so(fx.d.dev);
    if (!so.ok) return;
    CHECK_OK(fx.r.setHeightField(makeGrid(4, 3, hills, true), 1));
    Options o;
    o.color = ColorSource::Height;
    for (int level = 0; level <= kMaxLodLevel; ++level) {
        o.lodLevel = level;
        const std::string what = "hills level " + std::to_string(level);
        CHECK(soCompare(fx, so, downCamera(30, -20, 260, 320, 200, 0.6f), o, what.c_str()) > 0);
    }
    o.lodLevel = kLodExe;
    CHECK(soCompare(fx, so, downCamera(120, 10, 160, 320, 200, 0.9f), o, "hills EXE rule, wrap seam") > 0);
}

// The recorded fields at their recorded cameras.
C5R_TEST(stream_grid_equals_tessellated_recorded) {
    Fixture fx(false);
    if (!fx.ok) return;
    StreamOut so(fx.d.dev);
    if (!so.ok) return;
    for (const char* which : {"tiny", "huge"}) {
        heightfield::HeightGrid g;
        std::string dir;
        if (!loadField(which, g, dir)) return;
        CHECK_OK(fx.r.setHeightField(g, 1));
        for (const char* camName : {"camera_v2_city_zoomin_after.json", "camera_v3_second_zoomin_after.json"}) {
            Camera cam;
            CHECK_OK(terrainshot::loadCamera(wide(dir + "/" + camName), 0, cam));
            // a quarter of the window keeps the stream small; the camera and its projection are the recorded ones
            Options o;
            o.color = ColorSource::Height;
            o.lodWidth = cam.width;
            cam.width /= 2;
            cam.height /= 2;
            const std::string what = std::string(which) + " " + camName;
            CHECK(soCompare(fx, so, cam, o, what.c_str()) > 0);
        }
    }
}

// ---------------------------------------------------------------- pictures

namespace {
struct Inputs {
    ID3D11ShaderResourceView* cache = nullptr;
    ID3D11ShaderResourceView* second = nullptr;
    ID3D11ShaderResourceView* overlay = nullptr;
    ID3D11ShaderResourceView* mask = nullptr;
    ID3D11ShaderResourceView* cloud = nullptr;
    ID3D11ShaderResourceView* shadow = nullptr;
    explicit Inputs(ID3D11Device* dev) {
        cache = noiseTexture(dev, 64, 64, DXGI_FORMAT_R8G8B8A8_UNORM, 0x5677u);
        second = noiseTexture(dev, 64, 64, DXGI_FORMAT_R8G8B8A8_UNORM, 0x0102u);
        overlay = noiseTexture(dev, 512, 512, DXGI_FORMAT_R8G8B8A8_UNORM, 0x3704u);
        mask = noiseTexture(dev, 512, 512, DXGI_FORMAT_R8G8B8A8_UNORM, 0x0F0Fu);
        cloud = noiseTexture(dev, 256, 256, DXGI_FORMAT_R8G8B8A8_UNORM, 0x3953u);
        shadow = noiseTexture(dev, 512, 512, DXGI_FORMAT_R16_UNORM, 0x0190u);
    }
    ~Inputs() {
        rel(cache);
        rel(second);
        rel(overlay);
        rel(mask);
        rel(cloud);
        rel(shadow);
    }
    bool ok() const { return cache && second && overlay && mask && cloud && shadow; }
};

// Every tile gets the noise cache; every third also a t8 (pass 0). Options with every input of the EXE's pixel shaders.
Options fullOptions(Renderer& r, const heightfield::HeightGrid& g, const Inputs& in) {
    const TileGrid tg = r.tileGrid();
    for (uint32_t ty = 0; ty < tg.tilesY; ++ty)
        for (uint32_t tx = 0; tx < tg.tilesX; ++tx) {
            TileCache tc;
            tc.color = in.cache;
            tc.second = (tx + ty) % 3 == 0 ? in.second : nullptr;
            r.setTileCache(tx, ty, tc);
        }
    Options o;
    o.color = ColorSource::Caches;
    o.fallback = ColorSource::Constant;
    o.water = false;
    o.clearRgba = 0xFF545454u;
    const float wx = static_cast<float>(g.samplesX) * g.sx, wy = static_cast<float>(g.samplesY) * g.sy;
    // world -> a window over the map (overlay and mask); the shadow over a smaller window, so its texels are fine
    const float ov[16] = {2.0f / wx, 0, 0, 0, 0, 2.0f / wy, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    const float sh[16] = {16.0f / wx, 0, 0, 0, 0, 16.0f / wy, 0, 0, 0, 0, 1, 0, 0.3f, 0.1f, 0, 1};
    o.overlay.srv = in.overlay;
    o.shadow.srv = in.shadow;
    o.shadow.strength = 0.8f;
    for (int k = 0; k < 3; ++k) {
        std::memcpy(o.overlay.proj[k], ov, sizeof ov);
        std::memcpy(o.shadow.matrix[k], sh, sizeof sh);
    }
    o.fow.enabled = true;
    o.fow.mask = in.mask;
    o.fow.cloudBase = in.cloud;
    const float anim[4] = {1.0f / 97, 1.0f / 89, 13.5f, 7.25f};
    std::memcpy(o.fow.anim, anim, sizeof anim);
    return o;
}

struct PicDiff {
    size_t px = 0, rgbaDiffer = 0, worldDiffer = 0;
};
// Draws the camera sequence with both paths (the LOD state reset before each sequence) and compares every frame.
PicDiff comparePictures(Fixture& fx, const std::vector<Camera>& cams, const Options& o0, const char* what) {
    PicDiff pd;
    std::vector<terrainshot::ShotResult> tess(cams.size()), grid(cams.size());
    for (int path = 0; path < 2; ++path) {
        Options o = o0;
        o.factor2Grid = path == 1;
        fx.r.resetLod();
        for (size_t i = 0; i < cams.size(); ++i) {
            terrainshot::ShotResult& res = path ? grid[i] : tess[i];
            Status st = terrainshot::renderShot(fx.d, fx.r, cams[i], o, true, res);
            if (!st.ok()) {
                test::fail(__FILE__, __LINE__, std::string(what) + ": " + st.str());
                return pd;
            }
        }
    }
    for (size_t i = 0; i < cams.size(); ++i) {
        const terrainshot::ShotResult& a = tess[i];
        const terrainshot::ShotResult& b = grid[i];
        CHECK(!a.stats.factor2Grid);
        CHECK_EQ(b.stats.factor2Grid, b.stats.tessFactorUsed == 2.0f);
        CHECK_EQ(a.stats.tilesDrawn, b.stats.tilesDrawn);
        CHECK_EQ(a.stats.drawnOrderHash, b.stats.drawnOrderHash);
        CHECK_EQ(a.stats.lodLevel, b.stats.lodLevel);
        const size_t n = static_cast<size_t>(a.width) * a.height;
        size_t rd = 0, wd = 0;
        for (size_t p = 0; p < n && a.rgba.size() == b.rgba.size(); ++p)
            if (std::memcmp(&a.rgba[p * 4], &b.rgba[p * 4], 4) != 0) ++rd;
        for (size_t p = 0; p < n && a.world.size() == b.world.size(); ++p)
            if (std::memcmp(&a.world[p * 4], &b.world[p * 4], 16) != 0) ++wd;
        std::printf("  %s frame %zu: L%d tess %.0f grid %d, %u tiles (%u pass 0), %zu px: colour differs %zu, world %zu\n", what,
                    i, b.stats.lodLevel, b.stats.tessFactorUsed, b.stats.factor2Grid ? 1 : 0, b.stats.tilesDrawn,
                    b.stats.tilesPass0, n, rd, wd);
        pd.px += n;
        pd.rgbaDiffer += rd;
        pd.worldDiffer += wd;
    }
    return pd;
}

Camera lerpCamera(const Camera& a, const Camera& b, float t) {
    Camera c = a;
    for (int i = 0; i < 16; ++i) c.view[i] = a.view[i] + (b.view[i] - a.view[i]) * t;
    return c;
}
} // namespace

// The recorded fields at the recorded cameras and a move between them, every input of the EXE's PSs bound: the colour and
// world position of every pixel equal.
C5R_TEST(pictures_grid_equals_tessellated_recorded) {
    Fixture fx(true);
    if (!fx.ok) return;
    Inputs in(fx.d.dev);
    CHECK(in.ok());
    if (!in.ok()) return;
    for (const char* which : {"tiny", "huge"}) {
        heightfield::HeightGrid g;
        std::string dir;
        if (!loadField(which, g, dir)) return;
        CHECK_OK(fx.r.setHeightField(g, 1));
        std::vector<Camera> cams;
        for (const char* camName : {"camera_v1_city_default_after.json", "camera_v2_city_zoomin_after.json",
                                    "camera_v3_second_zoomin_after.json"}) {
            Camera cam;
            CHECK_OK(terrainshot::loadCamera(wide(dir + "/" + camName), 0, cam));
            cams.push_back(cam);
        }
        if (cams.size() != 3) return;
        Options o = fullOptions(fx.r, g, in);
        // the EXE's LOD rule over the three recorded views, then a move from the default view to the zoomed one
        std::vector<Camera> seq = cams;
        for (int i = 1; i <= 6; ++i) seq.push_back(lerpCamera(cams[0], cams[1], i / 6.0f));
        const std::string what = std::string(which) + " EXE rule";
        PicDiff pd = comparePictures(fx, seq, o, what.c_str());
        CHECK(pd.px > 0);
        CHECK_EQ(pd.rgbaDiffer, size_t(0));
        CHECK_EQ(pd.worldDiffer, size_t(0));
        // fixed levels 0..2 at the default view
        for (int level = 0; level <= 2; ++level) {
            Options f = o;
            f.lodLevel = level;
            const std::string w2 = std::string(which) + " level " + std::to_string(level);
            pd = comparePictures(fx, std::vector<Camera>{cams[0]}, f, w2.c_str());
            CHECK_EQ(pd.rgbaDiffer, size_t(0));
            CHECK_EQ(pd.worldDiffer, size_t(0));
        }
    }
}

// Why the grid is faster (terrain-surface.md 16.6): the pipeline statistics of one frame per path at the recorded
// cameras. The pixel work must be the same (equal pixel shader invocations; the pictures are bit-equal anyway); the
// geometry work moves from 16 VS + 1 HS + 9 DS invocations a patch to the grid's VS invocations.
C5R_TEST(pipeline_statistics_recorded) {
    Fixture fx(true);
    if (!fx.ok) return;
    Inputs in(fx.d.dev);
    CHECK(in.ok());
    if (!in.ok()) return;
    D3D11_QUERY_DESC qd = {D3D11_QUERY_PIPELINE_STATISTICS, 0};
    ID3D11Query* q = nullptr;
    CHECK(SUCCEEDED(fx.d.dev->CreateQuery(&qd, &q)));
    if (!q) return;
    for (const char* which : {"tiny", "huge"}) {
        heightfield::HeightGrid g;
        std::string dir;
        if (!loadField(which, g, dir)) break;
        CHECK_OK(fx.r.setHeightField(g, 1));
        const Options o0 = fullOptions(fx.r, g, in);
        for (const char* camName : {"camera_v1_city_default_after.json", "camera_v2_city_zoomin_after.json",
                                    "camera_v3_second_zoomin_after.json"}) {
            Camera cam;
            CHECK_OK(terrainshot::loadCamera(wide(dir + "/" + camName), 0, cam));
            D3D11_QUERY_DATA_PIPELINE_STATISTICS s[2] = {};
            uint32_t patches = 0;
            for (int path = 0; path < 2; ++path) {
                Options o = o0;
                o.factor2Grid = path == 1;
                terrainshot::ShotResult res;
                fx.r.resetLod();
                CHECK_OK(terrainshot::renderShot(fx.d, fx.r, cam, o, false, res));   // LOD state and first use
                fx.r.resetLod();
                fx.d.ctx->Begin(q);
                CHECK_OK(terrainshot::renderShot(fx.d, fx.r, cam, o, false, res));
                fx.d.ctx->End(q);
                while (fx.d.ctx->GetData(q, &s[path], sizeof s[path], 0) == S_FALSE) Sleep(0);
                uint32_t n = 0;
                exeLodGrid(fx.r.tileGrid().tileSamples + 1, res.stats.lodLevel, &n, nullptr);
                patches = res.stats.tilesDrawn * n * n;
            }
            std::printf("  %s %.9s (%u patches): tess VS %llu HS %llu DS %llu prims %llu PS %llu | grid VS %llu (%.2f a "
                        "patch) prims %llu PS %llu\n", which, camName, patches, s[0].VSInvocations, s[0].HSInvocations,
                        s[0].DSInvocations, s[0].CPrimitives, s[0].PSInvocations, s[1].VSInvocations,
                        patches ? double(s[1].VSInvocations) / patches : 0.0, s[1].CPrimitives, s[1].PSInvocations);
            CHECK_EQ(s[1].HSInvocations, 0ull);
            CHECK_EQ(s[1].DSInvocations, 0ull);
            CHECK_EQ(s[0].CPrimitives, s[1].CPrimitives);
            CHECK_EQ(s[0].PSInvocations, s[1].PSInvocations);
            CHECK(s[1].VSInvocations < s[0].VSInvocations);
        }
    }
    q->Release();
}

// Ticket 5676 (VP64 fork issue #101): BicubicTerrainTessSubdiv 1 against the shipped 2 at the recorded cameras by the
// EXE's LOD rule, tessellated (terrain-surface.md 17.3): the level each takes, the factor and the pipeline statistics. At
// Subdiv 1 the rule's value falls by 1, so a view at level L >= 1 draws level L - 1 (4 x the patches) at factor 1 (2
// triangles a patch against 8): the same triangles where both levels are >= 0, more hull and domain shader work; a view
// at level 0 stays at level 0 at factor 1: a quarter of the triangles. Counts only (no timing: the bench's --subdiv).
C5R_TEST(pipeline_statistics_subdiv_recorded) {
    Fixture fx(true);
    if (!fx.ok) return;
    Inputs in(fx.d.dev);
    CHECK(in.ok());
    if (!in.ok()) return;
    D3D11_QUERY_DESC qd = {D3D11_QUERY_PIPELINE_STATISTICS, 0};
    ID3D11Query* q = nullptr;
    CHECK(SUCCEEDED(fx.d.dev->CreateQuery(&qd, &q)));
    if (!q) return;
    for (const char* which : {"tiny", "huge"}) {
        heightfield::HeightGrid g;
        std::string dir;
        if (!loadField(which, g, dir)) break;
        CHECK_OK(fx.r.setHeightField(g, 1));
        const Options o0 = fullOptions(fx.r, g, in);
        for (const char* camName : {"camera_v1_city_default_after.json", "camera_v2_city_zoomin_after.json",
                                    "camera_v3_second_zoomin_after.json"}) {
            Camera cam;
            CHECK_OK(terrainshot::loadCamera(wide(dir + "/" + camName), 0, cam));
            D3D11_QUERY_DATA_PIPELINE_STATISTICS s[2] = {};
            FrameStats fs[2];
            for (int arm = 0; arm < 2; ++arm) {
                Options o = o0;
                o.lodSubdiv = arm == 0 ? 2 : 1;
                terrainshot::ShotResult res;
                fx.r.resetLod();
                fx.d.ctx->Begin(q);
                CHECK_OK(terrainshot::renderShot(fx.d, fx.r, cam, o, false, res));
                fx.d.ctx->End(q);
                while (fx.d.ctx->GetData(q, &s[arm], sizeof s[arm], 0) == S_FALSE) Sleep(0);
                fs[arm] = res.stats;
            }
            std::printf("  %s %.9s: subdiv 2 M %.3f L%d tess %.0f, %u tiles: VS %llu HS %llu DS %llu tris %llu PS %llu | "
                        "subdiv 1 M %.3f L%d tess %.0f, %u tiles: VS %llu HS %llu DS %llu tris %llu PS %llu\n",
                        which, camName, fs[0].lodValue, fs[0].lodLevel, fs[0].tessFactorUsed, fs[0].tilesDrawn,
                        s[0].VSInvocations, s[0].HSInvocations, s[0].DSInvocations, s[0].CInvocations, s[0].PSInvocations,
                        fs[1].lodValue, fs[1].lodLevel, fs[1].tessFactorUsed, fs[1].tilesDrawn, s[1].VSInvocations,
                        s[1].HSInvocations, s[1].DSInvocations, s[1].CInvocations, s[1].PSInvocations);
            CHECK(std::fabs((fs[0].lodValue - fs[1].lodValue) - 1.0f) < 1e-4f);
            CHECK_EQ(fs[0].tessFactorUsed, 2.0f);   // the recorded views are at L >= 0 (terrain-surface.md 16.6)
            CHECK_EQ(fs[1].tessFactorUsed, 1.0f);
            CHECK_EQ(fs[1].lodLevel, std::max(fs[0].lodLevel - 1, 0));
            CHECK_EQ(fs[0].tilesDrawn, fs[1].tilesDrawn);   // the visible list does not depend on Subdiv
            CHECK_EQ(s[1].HSInvocations, s[0].HSInvocations * (fs[0].lodLevel >= 1 ? 4ull : 1ull));
            if (fs[0].lodLevel >= 1) CHECK_EQ(s[1].CInvocations, s[0].CInvocations);
            else CHECK_EQ(s[1].CInvocations * 4, s[0].CInvocations);
        }
    }
    q->Release();
}

// Off by default; on, other factors and the Screen Overlay pass are drawn as before (bit-equal) and not with the grid.
C5R_TEST(grid_off_other_factors_and_screen_overlay_unchanged) {
    CHECK(!Options().factor2Grid);
    CHECK(Options().testGs == nullptr);
    Fixture fx(false);
    if (!fx.ok) return;
    CHECK_OK(fx.r.setHeightField(makeGrid(4, 3, hills, true), 1));
    Camera cam = downCamera(10, 5, 220, 200, 150, 0.7f);
    for (float factor : {1.0f, 4.0f, 8.0f}) {
        Options o;
        o.color = ColorSource::Height;
        o.lodLevel = 1;
        o.tessFactor = factor;
        terrainshot::ShotResult a, b;
        CHECK_OK(terrainshot::renderShot(fx.d, fx.r, cam, o, true, a));
        o.factor2Grid = true;
        CHECK_OK(terrainshot::renderShot(fx.d, fx.r, cam, o, true, b));
        CHECK(!a.stats.factor2Grid && !b.stats.factor2Grid);
        CHECK(a.rgba == b.rgba);
        CHECK(a.world == b.world);
    }
    // the Screen Overlay pass: grid asked for, not used, picture bit-equal
    ID3D11ShaderResourceView* ovl = noiseTexture(fx.d.dev, 256, 256, DXGI_FORMAT_R8G8B8A8_UNORM, 0x4551u);
    CHECK(ovl != nullptr);
    if (!ovl) return;
    D3D11_TEXTURE2D_DESC td = {};
    td.Width = cam.width;
    td.Height = cam.height;
    td.MipLevels = td.ArraySize = 1;
    td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.BindFlags = D3D11_BIND_RENDER_TARGET;
    td.Usage = D3D11_USAGE_DEFAULT;
    std::vector<uint8_t> pics[2];
    for (int path = 0; path < 2; ++path) {
        ID3D11Texture2D* tex = nullptr;
        ID3D11RenderTargetView* rtv = nullptr;
        CHECK(SUCCEEDED(fx.d.dev->CreateTexture2D(&td, nullptr, &tex)));
        if (!tex) break;
        fx.d.dev->CreateRenderTargetView(tex, nullptr, &rtv);
        Options o;
        o.lodLevel = 1;
        o.overlay.srv = ovl;
        o.factor2Grid = path == 1;
        FrameStats st;
        CHECK_OK(fx.r.drawScreenOverlay(fx.d.ctx, rtv, cam, o, &st));
        CHECK(!st.factor2Grid);
        D3D11_TEXTURE2D_DESC sd = td;
        sd.Usage = D3D11_USAGE_STAGING;
        sd.BindFlags = 0;
        sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        ID3D11Texture2D* stg = nullptr;
        fx.d.dev->CreateTexture2D(&sd, nullptr, &stg);
        if (stg) {
            fx.d.ctx->CopyResource(stg, tex);
            D3D11_MAPPED_SUBRESOURCE m;
            if (SUCCEEDED(fx.d.ctx->Map(stg, 0, D3D11_MAP_READ, 0, &m))) {
                for (uint32_t y = 0; y < td.Height; ++y) {
                    const uint8_t* row = static_cast<const uint8_t*>(m.pData) + static_cast<size_t>(y) * m.RowPitch;
                    pics[path].insert(pics[path].end(), row, row + td.Width * 4);
                }
                fx.d.ctx->Unmap(stg, 0);
            }
        }
        rel(stg);
        rel(rtv);
        rel(tex);
    }
    CHECK(!pics[0].empty() && pics[0] == pics[1]);
    rel(ovl);
}

// A failed draw with the grid asked for changes nothing (the LOD state) and returns the check's error, as without it.
C5R_TEST(negative_grid_draw_checks_first) {
    Fixture fx(false);
    if (!fx.ok) return;
    CHECK_OK(fx.r.setHeightField(makeGrid(2, 2, hills), 1));
    Camera cam = downCamera(0, 0, 150, 64, 48);
    terrainshot::ShotResult res;
    Options o;
    o.factor2Grid = true;
    o.pass = 3;
    CHECK_ERR(terrainshot::renderShot(fx.d, fx.r, cam, o, false, res), Err::BadLayout);
    o.pass = -1;
    o.tessFactor = std::nanf("");
    CHECK_ERR(terrainshot::renderShot(fx.d, fx.r, cam, o, false, res), Err::BadLayout);
    CHECK_EQ(fx.r.lodState().value, 0.0f);
    o.tessFactor = 0;
    CHECK_OK(terrainshot::renderShot(fx.d, fx.r, cam, o, false, res));
    CHECK(res.stats.factor2Grid && res.stats.tilesDrawn > 0);
}

C5R_TEST_MAIN
