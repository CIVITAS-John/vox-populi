// The camera test of the ice's chunks (ticket 5675, fork #100): on a wrapping map the module drew every chunk of all
// three map copies in the scene and in the water's reflection. With FrameInputs::cullToCamera (default on) a chunk of a
// copy whose bounds lie wholly outside one plane of the call's clip volume is skipped. These tests show that the bounds
// hold every vertex as the VS places it, that the plane test rules out only boxes wholly outside, that a skipped chunk
// drawn alone makes no pixel and no depth, and that the picture and the depth with the test on equal those with it off,
// byte for byte, at three cameras of the huge save (scene and reflection camera each), with the triangles per frame
// printed before and after. D137: offline, no game client. Own code; the EXE, the install and the reference sets are read
// at run time.
//
// Inputs: C5R_ICE_HUGE (default F:/c5-64bit-work/0169/4307/ref_huge: ice.c5ice, the tap's file form of the huge save
// C5H-VP8P-HUGE_0350's mesh, 8 chunks); C5R_ICE_REF (4301's set: t7-t10, ice_util.h); C5R_EXE and C5R_GAME_DIR. A missing
// reference set FAILS (never skips). The cameras are view 0 and the projection of 4311's captures of that save
// (F:/c5-64bit-work/0169/4309/captures/huge/final/<name>_camera.json, read 2026-12-17), written out below as numbers.
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "c5r/gamefs/gamefiles.h"
#include "c5r/ice/ice.h"
#include "c5r/shaders/shadersection.h"
#include "c5r/water/water.h"
#include "ice_util.h"
#include "testkit.h"

using namespace c5r;
using namespace c5r::ice;
using namespace c5r::itest;

namespace {

const uint32_t kHugeChunks = 8;
const float kHugeWorldWidth = 8191.0f;   // (128 * 64 - 1) * HexScale.x (ice_huge_test.cpp)

std::string hugeDir() {
    const char* e = std::getenv("C5R_ICE_HUGE");
    const std::string d = e && *e ? e : "F:/c5-64bit-work/0169/4307/ref_huge";
    if (GetFileAttributesW(wide(d + "/ice.c5ice").c_str()) == INVALID_FILE_ATTRIBUTES) {
        test::fail(__FILE__, __LINE__, "the huge ice set of task 4307 is not at " + d + " (no ice.c5ice): set C5R_ICE_HUGE to its "
                                       "folder (D137; never skipped)");
        return std::string();
    }
    return d;
}

uint32_t rd32(const std::vector<uint8_t>& b, size_t off) {
    uint32_t v = 0;
    std::memcpy(&v, b.data() + off, 4);
    return v;
}

// The huge mesh from the tap's file form (VPShellIceImage 112 B, VPShellIceChunk 32 B; as ice_huge_test.cpp reads it).
bool hugeMesh(Mesh& m) {
    m = Mesh();
    const std::string d = hugeDir();
    if (d.empty()) return false;
    std::vector<uint8_t> img;
    if (!readFile(d + "/ice.c5ice", img) || img.size() < 112) {
        test::fail(__FILE__, __LINE__, "cannot read " + d + "/ice.c5ice");
        return false;
    }
    const uint32_t chunks = rd32(img, 28), fieldsBytes = rd32(img, 36), vbBytes = rd32(img, 48), ibBytes = rd32(img, 52);
    const uint32_t fieldsOff = rd32(img, 56), chunkOff = rd32(img, 60), vbOff = rd32(img, 64), ibOff = rd32(img, 68);
    CHECK_EQ(rd32(img, 0), 0x43493543u);
    CHECK_EQ(chunks, kHugeChunks);
    CHECK_EQ(fieldsBytes, kFieldsSize);
    const bool inside = static_cast<uint64_t>(fieldsOff) + fieldsBytes <= img.size() &&
                        static_cast<uint64_t>(chunkOff) + static_cast<uint64_t>(chunks) * 32 <= img.size() &&
                        static_cast<uint64_t>(vbOff) + vbBytes <= img.size() && static_cast<uint64_t>(ibOff) + ibBytes <= img.size();
    CHECK(inside);
    if (!inside || chunks != kHugeChunks || fieldsBytes != kFieldsSize) return false;
    m.vb.assign(img.begin() + vbOff, img.begin() + vbOff + vbBytes);
    m.ib.assign(img.begin() + ibOff, img.begin() + ibOff + ibBytes);
    std::memcpy(m.fields.raw, img.data() + fieldsOff, kFieldsSize);
    m.fields.valid = true;
    for (uint32_t i = 0; i < chunks; ++i) {
        const size_t o = chunkOff + static_cast<size_t>(i) * 32;
        Chunk c;
        std::memcpy(c.box, img.data() + o, 16);
        c.triangles = rd32(img, o + 16);
        c.startIndex = rd32(img, o + 20);
        std::memcpy(&c.baseVertex, img.data() + o + 24, 4);
        m.chunks.push_back(c);
    }
    return true;
}

// ---- the cameras: view 0 and the projection of 4311's huge captures (row-major, D3DX) ----

struct Cam {
    const char* name;
    float view[16];
};
const float kProj[16] = {2.135113f, 0, 0, 0, 0, 3.86469078f, 0, 0, 0, 0, -1.01265824f, -1, 0, 0, -50.6329117f, 0};
const Cam kCams[3] = {
    {"p1_pole_74_76", {1, 0, 0, 0, 0, 0.707106829f, -0.707106829f, 0, 0, 0.707106829f, 0.707106829f, 0, -672.516846f, -1410.49609f, 810.496094f, 1}},
    {"x1_seam_127_73", {1, 0, 0, 0, 0, 0.707106829f, -0.707106829f, 0, 0, 0.707106829f, 0.707106829f, 0, -4095.07129f, -1293.45886f, 693.45874f, 1}},
    {"s00_start_101_25", {1, 0, 0, 0, 0, 0.707106829f, -0.707106829f, 0, 0, 0.707106829f, 0.707106829f, 0, -2432.3252f, 578.774292f, -1178.77429f, 1}},
};
const uint32_t kSceneW = 1277, kSceneH = 705;   // half of the captures' 2554 x 1411 back buffer (the same aspect)

// out = a * b, float, left to right (D3DXMatrixMultiply's order).
void mul44(const float* a, const float* b, float* out) {
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) {
            float s = a[i * 4] * b[j];
            for (int k = 1; k < 4; ++k) s += a[i * 4 + k] * b[k * 4 + j];
            out[i * 4 + j] = s;
        }
}

// The scene call (pass 0) or the reflection call (pass 1) of a camera, as the server's scene and water make them.
bool cameraInputs(const Cam& c, int pass, FrameInputs& in) {
    in = FrameInputs();
    in.worldWidth = kHugeWorldWidth;
    in.wrapX = true;
    float vp[16];
    mul44(c.view, kProj, vp);
    if (pass == 0) {
        std::memcpy(in.cam.view, c.view, 64);
        std::memcpy(in.cam.proj, kProj, 64);
        in.cam.width = kSceneW;
        in.cam.height = kSceneH;
        return true;
    }
    water::ReflectionCamera rc;
    const Status s = water::reflectionCamera(vp, rc);
    CHECK_OK(s);
    if (!s.ok()) return false;
    std::memcpy(in.cam.view, rc.view, 64);
    std::memcpy(in.cam.proj, rc.proj, 64);
    in.cam.width = in.cam.height = water::kReflectionSize;
    // the scene camera's z (row 3 of view 0's inverse; the view's rotation is orthonormal)
    in.haveFogCamZ = true;
    in.fogCamZ = -(c.view[2] * c.view[12] + c.view[6] * c.view[13] + c.view[10] * c.view[14]);
    return true;
}

// ---- the device side ----

struct Inputs {
    shaders::ShaderSection sec;
    gamefs::GameFiles fs;
    bool ok = false;
};
Inputs& inputs() {
    static Inputs* in = nullptr;
    if (!in) {
        in = new Inputs();
        const std::string exe = test::exePath(), game = test::gameDir();
        if (exe.empty()) test::skip("C5R_EXE not set: the IceShader programs come from the EXE");
        if (game.empty()) test::skip("C5R_GAME_DIR not set: the ice's textures come from the install");
        Status a = in->sec.open(wide(exe)), b = in->fs.open(wide(game));
        CHECK_OK(a);
        CHECK_OK(b);
        in->ok = a.ok() && b.ok();
    }
    return *in;
}

// A colour target and its D24S8 depth with readback of both.
struct Tgt {
    Target t;
    ID3D11Texture2D* depthStaging = nullptr;
    ~Tgt() {
        if (depthStaging) depthStaging->Release();
    }
    bool create(ID3D11Device* dev, uint32_t w, uint32_t h) {
        const Status s = t.create(dev, w, h);
        CHECK_OK(s);
        if (!s.ok()) return false;
        D3D11_TEXTURE2D_DESC d = {};
        t.depth->GetDesc(&d);
        d.Usage = D3D11_USAGE_STAGING;
        d.BindFlags = 0;
        d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        d.MiscFlags = 0;
        CHECK(SUCCEEDED(dev->CreateTexture2D(&d, nullptr, &depthStaging)));
        return depthStaging != nullptr;
    }
    // A colour no ice fragment is expected to leave as it is (the ice's colour and alpha come from its shading).
    void clear(ID3D11DeviceContext* ctx) {
        const float c[4] = {64.0f / 255.0f, 128.0f / 255.0f, 192.0f / 255.0f, 32.0f / 255.0f};   // bytes 64, 128, 192, 32
        ctx->ClearRenderTargetView(t.rtv, c);
        ctx->ClearDepthStencilView(t.dsv, D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
    }
    bool read(ID3D11DeviceContext* ctx, std::vector<uint8_t>& rgba, std::vector<uint8_t>& depth) {
        const Status s = t.read(ctx, rgba);
        CHECK_OK(s);
        if (!s.ok()) return false;
        ctx->CopyResource(depthStaging, t.depth);
        D3D11_MAPPED_SUBRESOURCE m;
        if (FAILED(ctx->Map(depthStaging, 0, D3D11_MAP_READ, 0, &m))) {
            test::fail(__FILE__, __LINE__, "Map (depth staging)");
            return false;
        }
        depth.resize(static_cast<size_t>(t.w) * t.h * 4);
        for (uint32_t y = 0; y < t.h; ++y)
            std::memcpy(depth.data() + static_cast<size_t>(y) * t.w * 4, static_cast<const uint8_t*>(m.pData) + static_cast<size_t>(y) * m.RowPitch,
                        static_cast<size_t>(t.w) * 4);
        ctx->Unmap(depthStaging, 0);
        return true;
    }
};

// Pixels whose colour is not the clear colour, and depth texels below 1.0 (D24 0xFFFFFF).
void touched(const std::vector<uint8_t>& rgba, const std::vector<uint8_t>& depth, uint32_t& colour, uint32_t& depthWritten) {
    colour = depthWritten = 0;
    for (size_t i = 0; i < rgba.size(); i += 4)
        if (rgba[i] != 64 || rgba[i + 1] != 128 || rgba[i + 2] != 192 || rgba[i + 3] != 32) ++colour;
    for (size_t i = 0; i < depth.size(); i += 4) {
        uint32_t v;
        std::memcpy(&v, depth.data() + i, 4);
        if ((v & 0xFFFFFFu) != 0xFFFFFFu) ++depthWritten;
    }
}

// FNV-1a 64 of a readback (printed, so a run's log carries the pictures' identity).
uint64_t fnv(const std::vector<uint8_t>& b) {
    uint64_t h = 1469598103934665603ull;
    for (uint8_t c : b) h = (h ^ c) * 1099511628211ull;
    return h;
}

struct Run {
    Device d;
    Renderer r;
    Shared sh;
    Mesh mesh;
    bool start() {
        Inputs& g = inputs();
        if (!g.ok || !hugeMesh(mesh)) return false;
        Status s = d.create();
        CHECK_OK(s);
        if (!s.ok()) return false;
        s = r.init(d.dev, g.sec, g.fs);
        CHECK_OK(s);
        if (!s.ok()) return false;
        s = r.setMesh(mesh);
        CHECK_OK(s);
        if (!s.ok()) return false;
        return sh.make(d.dev, d.ctx);
    }
    bool draw(Tgt& t, const FrameInputs& in, FrameStats& st, std::vector<uint8_t>& rgba, std::vector<uint8_t>& depth) {
        t.clear(d.ctx);
        const Status s = r.draw(d.ctx, t.t.rtv, t.t.dsv, in, &st);
        CHECK_OK(s);
        if (!s.ok()) return false;
        return t.read(d.ctx, rgba, depth);
    }
};

// The world position of vertex v as the VS places it (polar-ice.md 7), in float.
void vsPlace(const Mesh& m, uint32_t v, float out[3]) {
    const uint8_t* p = m.vb.data() + static_cast<size_t>(v) * kIceStride;
    int16_t sx, sy;
    std::memcpy(&sx, p, 2);
    std::memcpy(&sy, p + 2, 2);
    const float tx = std::fmax(sx / 32767.0f, -1.0f) * 0.5f + 0.5f, ty = std::fmax(sy / 32767.0f, -1.0f) * 0.5f + 0.5f;
    const float x0 = m.fields.get(field::kBox), y0 = m.fields.get(field::kBox + 4), x1 = m.fields.get(field::kBox + 8),
                y1 = m.fields.get(field::kBox + 12);
    out[0] = x0 + (x1 - x0) * tx;
    out[1] = y0 + (y1 - y0) * ty;
    const float r6 = m.fields.get(field::kHeightAbove) + m.fields.get(field::kDepthBelow);
    const float r7 = m.fields.get(field::kWaterHeight) - m.fields.get(field::kDepthBelow);
    out[2] = (p[7] / 255.0f) * r6 + r7;
}

} // namespace

// The bounds hold every vertex each chunk's index range reaches, as the VS places it, and are tight to the margin.
C5R_TEST(bounds_hold_every_vertex) {
    Mesh m;
    if (!hugeMesh(m)) return;
    std::vector<ChunkBounds> b;
    CHECK_OK(chunkBounds(m, b));
    CHECK_EQ(b.size(), static_cast<size_t>(kHugeChunks));
    if (b.size() != kHugeChunks) return;
    const uint16_t* idx = reinterpret_cast<const uint16_t*>(m.ib.data());
    for (size_t c = 0; c < m.chunks.size(); ++c) {
        const Chunk& k = m.chunks[c];
        float mn[3] = {INFINITY, INFINITY, INFINITY}, mx[3] = {-INFINITY, -INFINITY, -INFINITY};
        for (uint64_t i = k.startIndex; i < static_cast<uint64_t>(k.startIndex) + k.triangles * 3ull; ++i) {
            float w[3];
            vsPlace(m, static_cast<uint32_t>(idx[i] + k.baseVertex), w);
            for (int a = 0; a < 3; ++a) {
                mn[a] = std::fmin(mn[a], w[a]);
                mx[a] = std::fmax(mx[a], w[a]);
            }
        }
        for (int a = 0; a < 3; ++a) {
            CHECK(b[c].lo[a] <= mn[a] - 0.5f * kBoundsMargin);
            CHECK(b[c].hi[a] >= mx[a] + 0.5f * kBoundsMargin);
            CHECK(b[c].lo[a] >= mn[a] - kBoundsMargin - 0.01f);
            CHECK(b[c].hi[a] <= mx[a] + kBoundsMargin + 0.01f);
        }
        std::printf("chunk %zu: x %.2f..%.2f y %.2f..%.2f z %.3f..%.3f (record box x %.2f..%.2f y %.2f..%.2f)\n", c, mn[0], mx[0], mn[1],
                    mx[1], mn[2], mx[2], k.box[0], k.box[2], k.box[1], k.box[3]);
    }
    // a refused mesh gives no bounds
    Mesh bad = m;
    bad.chunks.back().triangles += 1;
    CHECK_ERR(chunkBounds(bad, b), Err::BadLayout);
    CHECK(b.empty());
    bad = m;
    bad.fields.valid = false;
    CHECK_ERR(chunkBounds(bad, b), Err::NotFound);
}

// The plane test on hand-made boxes: identity clip (w = 1): inside, straddling, outside each plane, the tolerance, a
// perspective camera with a box behind it, non-finite products.
C5R_TEST(bounds_on_camera_planes) {
    const float id[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    auto box = [](float x0, float y0, float z0, float x1, float y1, float z1) {
        ChunkBounds b;
        b.lo[0] = x0, b.lo[1] = y0, b.lo[2] = z0, b.hi[0] = x1, b.hi[1] = y1, b.hi[2] = z1;
        return b;
    };
    CHECK(boundsOnCamera(box(-0.5f, -0.5f, 0.2f, 0.5f, 0.5f, 0.8f), id));
    CHECK(boundsOnCamera(box(0.5f, -0.5f, 0.2f, 1.5f, 0.5f, 0.8f), id));      // straddles x = w
    CHECK(boundsOnCamera(box(-5, -5, -5, 5, 5, 5), id));                      // holds the whole volume
    CHECK(!boundsOnCamera(box(1.5f, -0.5f, 0.2f, 2.5f, 0.5f, 0.8f), id));     // x > w
    CHECK(!boundsOnCamera(box(-2.5f, -0.5f, 0.2f, -1.5f, 0.5f, 0.8f), id));   // x < -w
    CHECK(!boundsOnCamera(box(-0.5f, 1.5f, 0.2f, 0.5f, 2.5f, 0.8f), id));     // y > w
    CHECK(!boundsOnCamera(box(-0.5f, -2.5f, 0.2f, 0.5f, -1.5f, 0.8f), id));   // y < -w
    CHECK(!boundsOnCamera(box(-0.5f, -0.5f, -0.8f, 0.5f, 0.5f, -0.2f), id));  // z < 0
    CHECK(!boundsOnCamera(box(-0.5f, -0.5f, 1.2f, 0.5f, 0.5f, 1.8f), id));    // z > w
    CHECK(boundsOnCamera(box(1.0f, -0.5f, 0.2f, 2.0f, 0.5f, 0.8f), id));      // touches x = w: kept
    CHECK(boundsOnCamera(box(1.0000001f, -0.5f, 0.2f, 2.0f, 0.5f, 0.8f), id)); // within the tolerance: kept
    CHECK(!boundsOnCamera(box(1.5f, 1.5f, 0.2f, 2.5f, 2.5f, 0.8f), id));
    // the huge pole camera (eye (672.5, 1570.3, 424.3), 45 degrees down, so the look-at point on z = 0 is y 1994.6): a box
    // there is in; one behind the eye, one beyond the far plane (4000) and one far right of the frustum are out
    float vp[16];
    mul44(kCams[0].view, kProj, vp);
    const float ex = 672.516846f;
    CHECK(boundsOnCamera(box(ex - 50, 1950, 0, ex + 50, 2050, 30), vp));
    CHECK(!boundsOnCamera(box(ex - 50, -9000, 0, ex + 50, -8900, 30), vp));   // behind the camera
    CHECK(!boundsOnCamera(box(ex - 50, 9000, 0, ex + 50, 9100, 30), vp));     // beyond the far plane (4000)
    CHECK(!boundsOnCamera(box(ex + 3000, 1950, 0, ex + 3100, 2050, 30), vp)); // right of the frustum
    float nan[16];
    std::memcpy(nan, id, sizeof nan);
    nan[0] = NAN;
    CHECK(boundsOnCamera(box(1.5f, -0.5f, 0.2f, 2.5f, 0.5f, 0.8f), nan));
}

// The picture and the depth with the camera test equal those without it, byte for byte, at three cameras of the huge
// save, scene and reflection call, three map copies; every chunk the test skips draws, alone, no pixel and no depth.
// Prints the triangles drawn per call before and after.
C5R_TEST(cull_keeps_the_picture_huge) {
    Run run;
    if (!run.start()) return;
    std::vector<ChunkBounds> bounds;
    CHECK_OK(chunkBounds(run.mesh, bounds));
    uint64_t meshTris = 0;
    for (const Chunk& c : run.mesh.chunks) meshTris += c.triangles;
    uint64_t sumOff = 0, sumOn = 0;
    uint32_t skippedTotal = 0;
    for (const Cam& cam : kCams) {
        for (int pass = 0; pass < 2; ++pass) {
            FrameInputs in;
            if (!cameraInputs(cam, pass, in)) return;
            run.sh.into(in);
            Tgt t;
            if (!t.create(run.d.dev, in.cam.width, in.cam.height)) return;
            std::vector<uint8_t> rgbaOff, depthOff, rgbaOn, depthOn;
            FrameStats off, on;
            in.cullToCamera = false;
            if (!run.draw(t, in, off, rgbaOff, depthOff)) return;
            const std::vector<std::vector<uint8_t>> frames = run.r.frames();
            in.cullToCamera = true;
            if (!run.draw(t, in, on, rgbaOn, depthOn)) return;
            CHECK_EQ(off.draws, 3 * kHugeChunks);
            CHECK_EQ(off.chunksOffCamera, 0u);
            CHECK_EQ(on.copies, 3u);
            CHECK_EQ(on.draws + on.chunksOffCamera, 3 * kHugeChunks);
            CHECK_EQ(on.chunksCulled, 0u);
            CHECK(run.r.frames() == frames);   // the IceFrames are the same; only draws are skipped
            CHECK(rgbaOn == rgbaOff);
            CHECK(depthOn == depthOff);
            uint32_t colour = 0, depthWritten = 0;
            touched(rgbaOn, depthOn, colour, depthWritten);
            std::printf("%s %s %ux%u: triangles %llu -> %llu (%u of 24 chunk draws skipped), %u px coloured, %u depth written, "
                        "picture %s (fnv %016llx / %016llx), depth %s (fnv %016llx / %016llx)\n",
                        cam.name, pass ? "reflection" : "scene", in.cam.width, in.cam.height,
                        static_cast<unsigned long long>(off.indices / 3), static_cast<unsigned long long>(on.indices / 3),
                        on.chunksOffCamera, colour, depthWritten, rgbaOn == rgbaOff ? "equal" : "DIFFERENT",
                        static_cast<unsigned long long>(fnv(rgbaOff)), static_cast<unsigned long long>(fnv(rgbaOn)),
                        depthOn == depthOff ? "equal" : "DIFFERENT", static_cast<unsigned long long>(fnv(depthOff)),
                        static_cast<unsigned long long>(fnv(depthOn)));
            sumOff += off.indices / 3;
            sumOn += on.indices / 3;
            CHECK_EQ(off.indices / 3, 3 * meshTris);
            // the skipped chunks: the module's own test, then each alone (the copy's shift folded into the view, one copy)
            Mesh solo = run.mesh;
            for (uint32_t k = 0; k < 3; ++k) {
                for (uint32_t c = 0; c < kHugeChunks; ++c) {
                    float clip[16];
                    std::memcpy(clip, frames[k].data(), 64);
                    if (boundsOnCamera(bounds[c], clip)) continue;
                    ++skippedTotal;
                    solo.chunks.assign(1, run.mesh.chunks[c]);
                    CHECK_OK(run.r.setMesh(solo));
                    FrameInputs one = in;
                    one.wrapX = false;
                    one.cullToCamera = false;
                    const float shift = k == 1 ? kHugeWorldWidth : (k == 2 ? -kHugeWorldWidth : 0.0f);
                    const float tk[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, shift, 0, 0, 1};
                    mul44(tk, in.cam.view, one.cam.view);
                    std::vector<uint8_t> rgba, depth;
                    FrameStats st;
                    if (!run.draw(t, one, st, rgba, depth)) return;
                    CHECK_EQ(st.draws, 1u);
                    uint32_t px = 0, dw = 0;
                    touched(rgba, depth, px, dw);
                    if (px || dw)
                        test::fail(__FILE__, __LINE__, std::string(cam.name) + (pass ? " reflection" : " scene") + ": skipped chunk " +
                                                           std::to_string(c) + " of copy " + std::to_string(k) + " draws " +
                                                           std::to_string(px) + " px and " + std::to_string(dw) + " depth texels alone");
                }
            }
            CHECK_OK(run.r.setMesh(run.mesh));
        }
    }
    std::printf("six calls: triangles %llu -> %llu; %u skipped chunk draws each checked alone\n", static_cast<unsigned long long>(sumOff),
                static_cast<unsigned long long>(sumOn), skippedTotal);
    // the wrap copies away from the seam are off camera: at least the two shifted copies of most chunks go
    CHECK(sumOn * 2 < sumOff);
}

// The pictures the seam G ice tests already draw, with three map copies, test off against on: 4301's four captured stock
// calls on Tiny (load 1 draws 171 scene / 86 reflection, load 2 draws 191 / 88; the capture's view-projection, the
// draws' own target sizes as ice_draw_test uses them) and ice_huge_test's top-down camera over the whole huge mesh.
// Colour and depth byte-equal (hashes printed).
C5R_TEST(cull_keeps_the_existing_pictures) {
    Inputs& g = inputs();
    if (!g.ok) return;
    Device d;
    Status s = d.create();
    CHECK_OK(s);
    if (!s.ok()) return;
    Renderer r;
    s = r.init(d.dev, g.sec, g.fs);
    CHECK_OK(s);
    if (!s.ok()) return;
    Shared sh;
    if (!sh.make(d.dev, d.ctx)) return;
    struct Case {
        std::string name;
        Mesh mesh;
        FrameInputs in;
    };
    std::vector<Case> cases;
    size_t n = 0;
    const CapturedDraw* cd = capturedDraws(&n);
    std::vector<uint8_t> vb, ib;
    if (!readRef(kVbFile, vb, 489112) || !readRef(kIbFile, ib, 580710)) return;
    for (size_t i = 0; i < n; ++i) {
        std::vector<uint8_t> frame, scene;
        const char* sceneFile = cd[cd[i].scene ? i : i - 1].frame;   // each reflection call follows its load's scene call
        if (!readRef(cd[i].frame, frame, kIceFrameBytes) || !readRef(sceneFile, scene, kIceFrameBytes)) return;
        Case c;
        c.name = cd[i].name;
        c.mesh.vb = vb;
        c.mesh.ib = ib;
        if (!tinyFields(scene, c.mesh.fields)) {
            test::fail(__FILE__, __LINE__, "tinyFields failed for " + c.name);
            return;
        }
        Chunk ch;
        for (int k = 0; k < 4; ++k) ch.box[k] = c.mesh.fields.get(field::kBox + 4 * k);
        ch.triangles = kTinyTriangles;
        c.mesh.chunks.assign(1, ch);
        c.in = capturedInputs(frame, scene);
        c.in.cam.width = cd[i].scene ? 1277u : 1024u;
        c.in.cam.height = cd[i].scene ? 706u : 1024u;
        c.in.worldWidth = kTinyWorldWidth;
        c.in.wrapX = true;
        cases.push_back(c);
    }
    {
        Case c;
        c.name = "huge top-down (ice_huge_test)";
        if (!hugeMesh(c.mesh)) return;
        const Mesh& m = c.mesh;
        const float x0 = m.fields.get(field::kBox), y0 = m.fields.get(field::kBox + 4), x1 = m.fields.get(field::kBox + 8),
                    y1 = m.fields.get(field::kBox + 12);
        const float sx = 1.96f / (x1 - x0), sy = 1.96f / (y1 - y0);
        const float v[16] = {sx, 0, 0, 0, 0, sy, 0, 0, 0, 0, -0.001f, 0, -0.5f * (x0 + x1) * sx, -0.5f * (y0 + y1) * sy, 0.5f, 1};
        for (int i = 0; i < 16; ++i) {
            c.in.cam.view[i] = v[i];
            c.in.cam.proj[i] = (i % 5 == 0) ? 1.0f : 0.0f;
        }
        c.in.cam.width = 1200;
        c.in.cam.height = 668;
        c.in.worldWidth = kHugeWorldWidth;
        c.in.wrapX = true;
        cases.push_back(c);
    }
    for (Case& c : cases) {
        CHECK_OK(r.setMesh(c.mesh));
        sh.into(c.in);
        Tgt t;
        if (!t.create(d.dev, c.in.cam.width, c.in.cam.height)) return;
        std::vector<uint8_t> rgbaOff, depthOff, rgbaOn, depthOn;
        FrameStats off, on;
        c.in.cullToCamera = false;
        t.clear(d.ctx);
        CHECK_OK(r.draw(d.ctx, t.t.rtv, t.t.dsv, c.in, &off));
        if (!t.read(d.ctx, rgbaOff, depthOff)) return;
        c.in.cullToCamera = true;
        t.clear(d.ctx);
        CHECK_OK(r.draw(d.ctx, t.t.rtv, t.t.dsv, c.in, &on));
        if (!t.read(d.ctx, rgbaOn, depthOn)) return;
        CHECK(rgbaOn == rgbaOff);
        CHECK(depthOn == depthOff);
        CHECK(on.indices <= off.indices);
        uint32_t px = 0, dw = 0;
        touched(rgbaOn, depthOn, px, dw);
        CHECK(px > 0);
        std::printf("%s %ux%u: triangles %llu -> %llu (%u of %u chunk draws skipped), %u px coloured, picture %s (fnv %016llx / "
                    "%016llx), depth %s (fnv %016llx / %016llx)\n",
                    c.name.c_str(), c.in.cam.width, c.in.cam.height, static_cast<unsigned long long>(off.indices / 3),
                    static_cast<unsigned long long>(on.indices / 3), on.chunksOffCamera, off.draws, px,
                    rgbaOn == rgbaOff ? "equal" : "DIFFERENT", static_cast<unsigned long long>(fnv(rgbaOff)),
                    static_cast<unsigned long long>(fnv(rgbaOn)), depthOn == depthOff ? "equal" : "DIFFERENT",
                    static_cast<unsigned long long>(fnv(depthOff)), static_cast<unsigned long long>(fnv(depthOn)));
    }
}

C5R_TEST_MAIN
