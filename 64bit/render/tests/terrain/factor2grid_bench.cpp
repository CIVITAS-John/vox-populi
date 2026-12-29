// render/tests/terrain/factor2grid_bench.cpp - ticket 5677 (VP64 fork issue #102, CIVITAS-John's idea): the GPU time of
// the terrain draw with the tessellated path against the factor-2 grid (Options::factor2Grid), offline, on the recorded
// fields and cameras of epic 3000's ground truth, every input of the EXE's pixel shaders bound (noise caches, overlay,
// fog of war, shadow; the install's fog ramp and spec map with --game). Not a ctest test: a timing series for a quiet
// place (COMMON rule 23, docs/briefs/PERFORMANCE.md). Written 2026-12-17 by impl-5677 for this repository
// (GPL-3.0-or-later).
//
//   c5r_terrain_factor2grid_bench --exe EXE [--game DIR] [--gt DIR] [--fields tiny,huge] [--rounds 8] [--warm 3]
//                                 [--draws 20] [--width W --height H] [--csv FILE] [--warp] [--subdiv A,B]
//
// Each round draws every field's three recorded cameras (default view, zoomed in, second zoom) with both arms, the arm
// order turned every round; per camera and arm: --warm draws not counted, then --draws draws, each followed by a wait for
// its GPU timestamps (FrameStats' queries, Renderer::gpuTime) and an event (the draw's completion seen from the CPU).
// Times: gpu = the draw's timestamp difference; done = CPU time from the draw call to the event's completion. --width /
// --height draw at another window size (the LOD rule still takes the recorded back-buffer width). The summary per field,
// camera and metric: each arm's median over all its draws, and grid - tess as the median of the per-round differences of
// the arms' round medians with a bootstrap 95 % interval (2,000 resamples of the rounds). Exit 0 done; 1 a draw failed;
// 2 usage or input.
// Ticket 5676 (VP64 fork issue #101): --subdiv A,B compares two BicubicTerrainTessSubdiv values instead (Options::lodSubdiv
// A in arm 0, B in arm 1, both tessellated, the grid off): the arms are named sA / sB and each draw's own level and factor
// are printed (the EXE's rule picks them per arm, terrain-surface.md 17).
#include <windows.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "c5r/heightfield/heightfield.h"
#include "c5r/terrain/terrain.h"
#include "terrainshot_core.h"

using namespace c5r;
using namespace c5r::terrain;

namespace {

std::wstring wide(const std::string& s) { return std::wstring(s.begin(), s.end()); }
template <class T> void rel(T*& p) {
    if (p) p->Release();
    p = nullptr;
}

ID3D11ShaderResourceView* noise(ID3D11Device* dev, uint32_t w, uint32_t h, DXGI_FORMAT f, uint32_t seed) {
    const uint32_t bpp = f == DXGI_FORMAT_R16_UNORM ? 2 : 4;
    std::vector<uint8_t> px(static_cast<size_t>(w) * h * bpp);
    uint32_t s = seed;
    for (uint8_t& b : px) {
        s = s * 1664525u + 1013904223u;
        b = static_cast<uint8_t>(s >> 24);
    }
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

double median(std::vector<double> v) {
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    const size_t n = v.size();
    return n % 2 ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
}

struct Cell {   // one field x camera: per arm, per round, the draws' times
    std::string name;
    std::vector<std::vector<double>> gpu[2], done[2];
    uint32_t tiles[2] = {0, 0};
    int level[2] = {0, 0};
    float tess[2] = {0, 0};
};
std::string g_arm[2] = {"tess", "grid"};   // ticket 5676: sA / sB with --subdiv

void summary(const Cell& c, int metric) {
    const char* mname = metric == 0 ? "gpu" : "done";
    std::vector<double> all[2], diff;
    const size_t rounds = c.gpu[0].size();
    for (size_t r = 0; r < rounds; ++r) {
        double m[2];
        for (int a = 0; a < 2; ++a) {
            const std::vector<double>& v = metric == 0 ? c.gpu[a][r] : c.done[a][r];
            all[a].insert(all[a].end(), v.begin(), v.end());
            m[a] = median(v);
        }
        diff.push_back(m[1] - m[0]);
    }
    // bootstrap of the rounds' differences
    std::vector<double> boot;
    uint32_t s = 0x5677u;
    for (int b = 0; b < 2000 && !diff.empty(); ++b) {
        std::vector<double> x;
        for (size_t i = 0; i < diff.size(); ++i) {
            s = s * 1664525u + 1013904223u;
            x.push_back(diff[(s >> 8) % diff.size()]);
        }
        boot.push_back(median(x));
    }
    std::sort(boot.begin(), boot.end());
    const double lo = boot.empty() ? 0 : boot[boot.size() * 25 / 1000], hi = boot.empty() ? 0 : boot[boot.size() * 975 / 1000];
    const double t = median(all[0]), g = median(all[1]), d = median(diff);
    std::printf("%-34s %-4s L%d/%d tess %g/%g %3u/%u tiles  %s %8.3f ms  %s %8.3f ms  %s-%s %+8.3f ms [%+.3f, %+.3f] (%+.1f %%)  "
                "rounds %zu, draws %zu/%zu\n", c.name.c_str(), mname, c.level[0], c.level[1], c.tess[0], c.tess[1], c.tiles[0],
                c.tiles[1], g_arm[0].c_str(), t, g_arm[1].c_str(), g, g_arm[1].c_str(), g_arm[0].c_str(), d, lo, hi,
                t > 0 ? 100.0 * d / t : 0.0, rounds, all[0].size(), all[1].size());
}

} // namespace

int main(int argc, char** argv) {
    std::string exe, game, gt = "D:/c5-64bit-work/i2-ground-truth", csvPath, fieldList = "tiny,huge";
    int rounds = 8, warm = 3, draws = 20;
    uint32_t width = 0, height = 0;
    bool warp = false;
    std::string subdivArms;
    int subdiv[2] = {0, 0};
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&](std::string& v) { if (i + 1 < argc) v = argv[++i]; };
        std::string v;
        if (a == "--exe") next(exe);
        else if (a == "--game") next(game);
        else if (a == "--gt") next(gt);
        else if (a == "--fields") next(fieldList);
        else if (a == "--csv") next(csvPath);
        else if (a == "--rounds") { next(v); rounds = std::atoi(v.c_str()); }
        else if (a == "--warm") { next(v); warm = std::atoi(v.c_str()); }
        else if (a == "--draws") { next(v); draws = std::atoi(v.c_str()); }
        else if (a == "--width") { next(v); width = static_cast<uint32_t>(std::atoi(v.c_str())); }
        else if (a == "--height") { next(v); height = static_cast<uint32_t>(std::atoi(v.c_str())); }
        else if (a == "--warp") warp = true;
        else if (a == "--subdiv") next(subdivArms);
        else {
            std::fprintf(stderr, "unknown argument %s\n", a.c_str());
            return 2;
        }
    }
    if (!subdivArms.empty()) {
        const size_t c = subdivArms.find(',');
        subdiv[0] = std::atoi(subdivArms.substr(0, c).c_str());
        subdiv[1] = c == std::string::npos ? 0 : std::atoi(subdivArms.substr(c + 1).c_str());
        g_arm[0] = "s" + std::to_string(subdiv[0]);
        g_arm[1] = "s" + std::to_string(subdiv[1]);
    }
    const bool subdivBad = !subdivArms.empty() && (subdiv[0] < 1 || subdiv[0] > kMaxTessSubdiv || subdiv[1] < 1 ||
                                                   subdiv[1] > kMaxTessSubdiv);
    if (exe.empty() || rounds < 1 || warm < 0 || draws < 1 || (width == 0) != (height == 0) || subdivBad) {
        std::fprintf(stderr, "usage: --exe EXE [--game DIR] [--gt DIR] [--fields tiny,huge] [--rounds N >= 1] [--warm N]"
                             " [--draws N >= 1] [--width W --height H] [--csv FILE] [--warp] [--subdiv A,B (1..64)]\n");
        return 2;
    }
    terrainshot::Device d;
    Status st = d.create(warp);
    if (!st.ok()) {
        std::fprintf(stderr, "device: %s\n", st.str().c_str());
        return 2;
    }
    std::printf("adapter: %s\n", d.adapter.c_str());
    Renderer r;
    st = r.init(d.dev, wide(exe), wide(game));
    if (!st.ok()) {
        std::fprintf(stderr, "init: %s\n", st.str().c_str());
        return 2;
    }
    ID3D11ShaderResourceView* cache = noise(d.dev, 64, 64, DXGI_FORMAT_R8G8B8A8_UNORM, 0x5677u);
    ID3D11ShaderResourceView* second = noise(d.dev, 64, 64, DXGI_FORMAT_R8G8B8A8_UNORM, 0x0102u);
    ID3D11ShaderResourceView* overlay = noise(d.dev, 512, 512, DXGI_FORMAT_R8G8B8A8_UNORM, 0x3704u);
    ID3D11ShaderResourceView* mask = noise(d.dev, 512, 512, DXGI_FORMAT_R8G8B8A8_UNORM, 0x0F0Fu);
    ID3D11ShaderResourceView* cloud = noise(d.dev, 256, 256, DXGI_FORMAT_R8G8B8A8_UNORM, 0x3953u);
    ID3D11ShaderResourceView* shadow = noise(d.dev, 512, 512, DXGI_FORMAT_R16_UNORM, 0x0190u);
    if (!cache || !second || !overlay || !mask || !cloud || !shadow) {
        std::fprintf(stderr, "input textures\n");
        return 2;
    }
    FILE* csv = csvPath.empty() ? nullptr : std::fopen(csvPath.c_str(), "w");
    if (!csvPath.empty() && !csv) {
        std::fprintf(stderr, "cannot write %s\n", csvPath.c_str());
        return 2;
    }
    if (csv) std::fprintf(csv, "field,camera,round,arm,draw,gpu_ms,done_ms,cpu_ms,tiles,level\n");
    D3D11_QUERY_DESC qd = {D3D11_QUERY_EVENT, 0};
    ID3D11Query* ev = nullptr;
    d.dev->CreateQuery(&qd, &ev);
    std::vector<Cell> cells;
    int failed = 0;
    std::vector<std::string> fields;
    for (size_t p = 0; p <= fieldList.size();) {
        const size_t c = std::min(fieldList.find(',', p), fieldList.size());
        if (c > p) fields.push_back(fieldList.substr(p, c - p));
        p = c + 1;
    }
    const char* camNames[3] = {"camera_v1_city_default_after.json", "camera_v2_city_zoomin_after.json",
                               "camera_v3_second_zoomin_after.json"};
    for (const std::string& f : fields) {
        heightfield::HeightGrid g;
        const std::string dir = gt + "/" + f;
        st = terrainshot::loadGroundTruth(wide(dir), g);
        if (st.ok()) st = r.setHeightField(g, 1);
        if (!st.ok()) {
            std::fprintf(stderr, "%s: %s\n", dir.c_str(), st.str().c_str());
            return 2;
        }
        const TileGrid tg = r.tileGrid();
        for (uint32_t ty = 0; ty < tg.tilesY; ++ty)
            for (uint32_t tx = 0; tx < tg.tilesX; ++tx) {
                TileCache tc;
                tc.color = cache;
                tc.second = (tx + ty) % 3 == 0 ? second : nullptr;
                r.setTileCache(tx, ty, tc);
            }
        Options o;
        o.color = ColorSource::Caches;
        o.fallback = ColorSource::Constant;
        o.water = false;
        o.clearRgba = 0xFF545454u;
        const float wx = static_cast<float>(g.samplesX) * g.sx, wy = static_cast<float>(g.samplesY) * g.sy;
        const float ov[16] = {2.0f / wx, 0, 0, 0, 0, 2.0f / wy, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        const float sh[16] = {16.0f / wx, 0, 0, 0, 0, 16.0f / wy, 0, 0, 0, 0, 1, 0, 0.3f, 0.1f, 0, 1};
        o.overlay.srv = overlay;
        o.shadow.srv = shadow;
        o.shadow.strength = 0.8f;
        for (int k = 0; k < 3; ++k) {
            std::memcpy(o.overlay.proj[k], ov, sizeof ov);
            std::memcpy(o.shadow.matrix[k], sh, sizeof sh);
        }
        o.fow.enabled = true;
        o.fow.mask = mask;
        o.fow.cloudBase = cloud;
        const float anim[4] = {1.0f / 97, 1.0f / 89, 13.5f, 7.25f};
        std::memcpy(o.fow.anim, anim, sizeof anim);
        for (int ci = 0; ci < 3; ++ci) {
            Camera cam;
            st = terrainshot::loadCamera(wide(dir + "/" + camNames[ci]), 0, cam);
            if (!st.ok()) {
                std::fprintf(stderr, "%s: %s\n", camNames[ci], st.str().c_str());
                return 2;
            }
            o.lodWidth = cam.width;
            if (width) {
                cam.width = width;
                cam.height = height;
            }
            D3D11_TEXTURE2D_DESC td = {};
            td.Width = cam.width;
            td.Height = cam.height;
            td.MipLevels = td.ArraySize = 1;
            td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            td.SampleDesc.Count = 1;
            td.BindFlags = D3D11_BIND_RENDER_TARGET;
            ID3D11Texture2D* tex = nullptr;
            ID3D11RenderTargetView* rtv = nullptr;
            if (FAILED(d.dev->CreateTexture2D(&td, nullptr, &tex)) || FAILED(d.dev->CreateRenderTargetView(tex, nullptr, &rtv))) {
                std::fprintf(stderr, "target\n");
                return 2;
            }
            Cell cell;
            cell.name = f + " " + std::string(camNames[ci]).substr(7, std::string(camNames[ci]).size() - 18);
            for (int a = 0; a < 2; ++a) {
                cell.gpu[a].resize(static_cast<size_t>(rounds));
                cell.done[a].resize(static_cast<size_t>(rounds));
            }
            for (int rd = 0; rd < rounds; ++rd)
                for (int k = 0; k < 2; ++k) {
                    const int arm = (rd % 2 == 0) ? k : 1 - k;   // 0 tess, 1 grid; order turned each round
                    Options oa = o;
                    oa.factor2Grid = subdivArms.empty() && arm == 1;
                    if (!subdivArms.empty()) oa.lodSubdiv = subdiv[arm];
                    for (int i = 0; i < warm + draws; ++i) {
                        r.resetLod();   // the EXE rule from the same state every draw: the same level in both arms
                        FrameStats fs;
                        const auto t0 = std::chrono::steady_clock::now();
                        st = r.draw(d.ctx, rtv, nullptr, cam, oa, &fs);
                        d.ctx->End(ev);
                        d.ctx->Flush();
                        while (d.ctx->GetData(ev, nullptr, 0, 0) == S_FALSE) {
                        }
                        const double done = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
                        double gpu = -1;
                        if (st.ok()) st = r.gpuTime(d.ctx, true, &gpu);
                        if (!st.ok() || fs.factor2Grid != (oa.factor2Grid && fs.tessFactorUsed == 2.0f)) {
                            std::fprintf(stderr, "%s arm %d: %s\n", cell.name.c_str(), arm, st.ok() ? "grid flag" : st.str().c_str());
                            ++failed;
                            break;
                        }
                        cell.tiles[arm] = fs.tilesDrawn;
                        cell.level[arm] = fs.lodLevel;
                        cell.tess[arm] = fs.tessFactorUsed;
                        if (i < warm) continue;
                        cell.gpu[arm][static_cast<size_t>(rd)].push_back(gpu);
                        cell.done[arm][static_cast<size_t>(rd)].push_back(done);
                        if (csv)
                            std::fprintf(csv, "%s,%s,%d,%s,%d,%.4f,%.4f,%.4f,%u,%d\n", f.c_str(), camNames[ci], rd,
                                         g_arm[arm].c_str(), i - warm, gpu, done, fs.cpuMs, fs.tilesDrawn, fs.lodLevel);
                    }
                }
            rel(rtv);
            rel(tex);
            cells.push_back(cell);
        }
    }
    for (const Cell& c : cells) {
        summary(c, 0);
        summary(c, 1);
    }
    if (csv) std::fclose(csv);
    rel(ev);
    rel(cache);
    rel(second);
    rel(overlay);
    rel(mask);
    rel(cloud);
    rel(shadow);
    return failed ? 1 : 0;
}
