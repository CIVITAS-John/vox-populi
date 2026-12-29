// roads.cpp - FixRoadLayout's road and railroad generator (epic 0454 X3, ticket 4933). Interface and frames:
// c5r/extras/roads.h; design: docs/extras/roads.md. Written 2026-11-19 for this repository (GPL-3.0-or-later).
#include "c5r/extras/roads.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <limits>
#include <numeric>
#include <unordered_map>
#include "c5r/bake/grid.h"   // floatToHalf

namespace c5r {
namespace extras {
namespace roads {

namespace {

const float kRowRise = 64.0f * kIsoY;         // a row's height (iso)
// direction offsets (iso): 0 E, 1 NE, 2 NW, 3 W, 4 SW, 5 SE
const float kOffX[kDirs] = {64.0f, 32.0f, -32.0f, -64.0f, -32.0f, 32.0f};
const float kOffY[kDirs] = {0.0f, kRowRise, kRowRise, 0.0f, -kRowRise, -kRowRise};

const uint64_t kFnvBasis = 1469598103934665603ull;
const uint64_t kFnvPrime = 1099511628211ull;
uint64_t fnvAdd(uint64_t h, const void* p, size_t n)
{
    const uint8_t* b = static_cast<const uint8_t*>(p);
    for (size_t i = 0; i < n; ++i) {
        h ^= b[i];
        h *= kFnvPrime;
    }
    return h;
}

// a fixed 32-bit mix of a plot (and a salt): the layout's only source of variety, the same on every load
uint32_t mix(uint32_t a, uint32_t b, uint32_t salt)
{
    uint32_t h = 0x9E3779B9u ^ salt;
    h ^= a + 0x7F4A7C15u + (h << 6) + (h >> 2);
    h ^= b + 0x165667B1u + (h << 6) + (h >> 2);
    h ^= h >> 16;
    h *= 0x85EBCA6Bu;
    h ^= h >> 13;
    h *= 0xC2B2AE35u;
    h ^= h >> 16;
    return h;
}

bool finite4(const float* r)
{
    return std::isfinite(r[0]) && std::isfinite(r[1]) && std::isfinite(r[2]) && std::isfinite(r[3]);
}

struct Pt {
    float x, y;
};
Pt operator+(Pt a, Pt b) { return Pt{a.x + b.x, a.y + b.y}; }
Pt operator-(Pt a, Pt b) { return Pt{a.x - b.x, a.y - b.y}; }
Pt operator*(Pt a, float s) { return Pt{a.x * s, a.y * s}; }
float len(Pt a) { return std::sqrt(a.x * a.x + a.y * a.y); }
Pt unit(Pt a)
{
    const float l = len(a);
    return l > 1e-6f ? Pt{a.x / l, a.y / l} : Pt{1.0f, 0.0f};
}

int wrapX(const MapIn& m, int x)
{
    const int w = static_cast<int>(m.width);
    return ((x % w) + w) % w;
}

}  // namespace

// ---------------------------------------------------------------------------------------------------------------------
// bands and their look

bool isRail(Band b) { return b == kBandRail || b == kBandRailTrade || b == kBandRailPillaged; }

Band bandFromFeed(int route, int routeState, unsigned flags)
{
    if (route < 0) return kBandNone;
    const bool pillagedBit = (flags & 4u) != 0;
    switch (routeState) {
    case 0: return pillagedBit ? kBandRoadPillaged : kBandRoad;
    case 1: return pillagedBit ? kBandRailPillaged : kBandRail;
    case 2: return kBandRoadPillaged;
    case 3: return kBandRailPillaged;
    case 4:
    case 5:
    case 8: return kBandNone;   // under construction or none: stock draws no curve (extras.md X0.1)
    case 6: return kBandRoadTrade;
    case 7: return kBandRailTrade;
    default: break;
    }
    if (route == 0) return pillagedBit ? kBandRoadPillaged : kBandRoad;
    return pillagedBit ? kBandRailPillaged : kBandRail;
}

// Measured on the huge bundle C5H-0301-HUGE_0350_20261119-140930_workstation's 1,376 recorded route curves
// (render/evidence/0454/4933/stockbands.py, 2026-11-19; roads.md 1): v rows per route state, the u span of one texture
// repeat, the median repeat length and the median half width (iso samples).
const BandLook kLooks[kBandCount] = {
    {{0.0f, 0.0f, 0.0f}, 0.0f, 0.0f, 1.0f, 0.0f},                   // none
    {{0.2844f, 0.3518f, 0.4192f}, 0.6772f, 0.9268f, 20.3f, 2.27f},  // road (state 0)
    {{0.4294f, 0.4929f, 0.5566f}, 0.6777f, 0.9268f, 15.9f, 2.23f},  // railroad (state 1)
    {{0.5459f, 0.6660f, 0.7856f}, 0.0103f, 0.2598f, 12.7f, 3.19f},  // road with a trade route (state 6)
    {{0.2896f, 0.4116f, 0.5337f}, 0.0105f, 0.2598f, 15.2f, 4.30f},  // railroad with a trade route (state 7)
    // Ticket 0892: the pillaged strips, from stock's 89 pillaged route curves of the same bundle
    // (server/evidence/0892/pillagefit.py, 2026-11-29): the broken road / broken track region, two v rows (the centre row
    // their middle), u spans 0.2854 - 0.6597 (road) and 0.0103 - 0.3843 (railroad) per repeat (stock runs them upwards;
    // drawn as every band, from u1 down to u0: the strip reads the same either way), the median arc of the whole-repeat
    // records 17.6 / 18.4, full width median 2.40 / 3.29 (stock draws a pillaged route about half as wide as an intact one).
    {{0.2896f, 0.35365f, 0.4177f}, 0.2854f, 0.6597f, 17.6f, 1.20f},  // road pillaged
    {{0.8633f, 0.9302f, 0.9971f}, 0.0103f, 0.3843f, 18.4f, 1.64f},   // railroad pillaged
};
const BandLook& bandLook(Band b) { return kLooks[b < kBandCount ? b : 0]; }

Band intactBand(Band b)
{
    if (b == kBandRoadPillaged) return kBandRoad;
    if (b == kBandRailPillaged) return kBandRail;
    return b;
}

Band pillagedBand(Band b)
{
    if (b == kBandRoad || b == kBandRoadTrade) return kBandRoadPillaged;
    if (b == kBandRail || b == kBandRailTrade) return kBandRailPillaged;
    return b;
}

// Ticket 0892: the rubble regions and their size on the ground (pillagefit.py: the uv box of the records' rubble
// triangles; length = the u span x the median scale along u, width = the v span x the median scale along v, single-stamp
// records only: road 23, railroad 14).
// The keep-outs (2026-11-30, keepout.py on RoadsandRails_new_D.dds, 512 x 256): road, the box's top rows (texels 144-147,
// clear; the picture starts at row 149) and a bit of track at its left end (texels 315-327 x 152-181: the railroad
// region's right end, the two boxes overlap there); railroad, the top rows (110-113; the picture starts at 116), the
// bottom rows (220-223: two rows of the light band below lie inside the box, and the picture's dark scorch ends by row
// 221; added after the second offline round, where they showed as a light rectangle), the left
// column (139-141, a dark edge), a dark bar at the top right (321-327 x 112-140) and a bit of road at the right (313-327 x
// 186-214: the road region's left end). Margins of 2-4 texels where the picture leaves room (a sampler's coarser levels
// reach that far; one texel left a faint line in the offline harness). None of them removes any of the road rubble
// picture; on the railroad they remove the 3-texel dark column at its left end only.
const RubbleLook kRubble[2] = {
    {0.6162f, 0.9854f, 0.5645f, 0.9971f, 20.9f, 4.67f, 2,   // road: u span 0.3692 x 56.5, v span 0.4326 x 21.6
     {{0.6162f, 0.9854f, 0.5645f, 0.5781f}, {0.6162f, 0.6484f, 0.5781f, 0.7188f}}},
    {0.2715f, 0.6406f, 0.4299f, 0.8721f, 22.1f, 5.52f, 5,   // railroad: 0.3691 x 59.95, 0.4422 x 24.95
     {{0.2715f, 0.6406f, 0.4299f, 0.4453f},
      {0.2715f, 0.6406f, 0.8594f, 0.8721f},
      {0.2715f, 0.2793f, 0.4453f, 0.8594f},
      {0.6211f, 0.6406f, 0.4453f, 0.5586f},
      {0.6035f, 0.6406f, 0.7148f, 0.8477f}}},
};
const RubbleLook* rubbleLook(Band b)
{
    if (b == kBandRoadPillaged) return &kRubble[0];
    if (b == kBandRailPillaged) return &kRubble[1];
    return nullptr;
}

// ---- ticket 0979: the rubble pictures' silhouettes from the albedo's alpha ----

bool RubbleSilhouette::filled(float u, float v) const
{
    if (!cols || !rows || fill.size() != static_cast<size_t>(cols) * rows) return true;
    const float fc = std::floor((u - su0) / sdu), fr = std::floor((v - sv0) / sdv);
    const uint32_t c = fc <= 0 ? 0u : (std::min)(cols - 1, static_cast<uint32_t>(fc));
    const uint32_t r = fr <= 0 ? 0u : (std::min)(rows - 1, static_cast<uint32_t>(fr));
    return fill[static_cast<size_t>(r) * cols + c] != 0;
}

Status rubbleSilhouettesFromAlpha(const uint8_t* alpha, uint32_t width, uint32_t height, RubbleSilhouettes& out,
                                  uint32_t cellTexels, uint8_t alphaMin)
{
    out = RubbleSilhouettes();
    if (!alpha || width < 8 || height < 8 || width > 16384 || height > 16384)
        return Status::fail(Err::BadLayout, "rubble silhouette: the texture is not 8 .. 16384 texels on each side");
    if (cellTexels == 0 || cellTexels > 64) return Status::fail(Err::BadLayout, "rubble silhouette: cell size outside 1 .. 64");
    const uint32_t c = cellTexels;
    RubbleSilhouettes s;
    s.width = width;
    s.height = height;
    for (int b = 0; b < 2; ++b) {
        const RubbleLook& rb = kRubble[b];
        // the texels the box overlaps, then the cells (on the texture's own grid of c) that hold them
        const uint32_t tx0 = static_cast<uint32_t>(std::floor(rb.u0 * width));
        const uint32_t tx1 = (std::min)(width, static_cast<uint32_t>(std::ceil(rb.u1 * width)));
        const uint32_t ty0 = static_cast<uint32_t>(std::floor(rb.v0 * height));
        const uint32_t ty1 = (std::min)(height, static_cast<uint32_t>(std::ceil(rb.v1 * height)));
        const uint32_t cx0 = tx0 / c, cx1 = (tx1 + c - 1) / c, cy0 = ty0 / c, cy1 = (ty1 + c - 1) / c;
        RubbleSilhouette& sh = s.band[b];
        sh.cols = cx1 - cx0;
        sh.rows = cy1 - cy0;
        sh.su0 = static_cast<float>(cx0 * c) / width;
        sh.sv0 = static_cast<float>(cy0 * c) / height;
        sh.sdu = static_cast<float>(c) / width;
        sh.sdv = static_cast<float>(c) / height;
        sh.fill.assign(static_cast<size_t>(sh.cols) * sh.rows, 0);
        for (uint32_t r = 0; r < sh.rows; ++r)
            for (uint32_t k = 0; k < sh.cols; ++k) {
                const uint32_t x0 = (std::max)(tx0, (cx0 + k) * c), x1 = (std::min)(tx1, (cx0 + k + 1) * c);
                const uint32_t y0 = (std::max)(ty0, (cy0 + r) * c), y1 = (std::min)(ty1, (cy0 + r + 1) * c);
                bool any = false;
                for (uint32_t y = y0; y < y1 && !any; ++y)
                    for (uint32_t x = x0; x < x1 && !any; ++x) any = alpha[static_cast<size_t>(y) * width + x] >= alphaMin;
                sh.fill[static_cast<size_t>(r) * sh.cols + k] = any ? 1 : 0;
            }
        // the grid lines: the cell edges inside the box across which the fill changes somewhere
        for (uint32_t k = 1; k < sh.cols; ++k) {
            const float u = sh.su0 + sh.sdu * k;
            if (!(u > rb.u0 + 1e-5f && u < rb.u1 - 1e-5f)) continue;
            bool change = false;
            for (uint32_t r = 0; r < sh.rows && !change; ++r)
                change = sh.fill[static_cast<size_t>(r) * sh.cols + k] != sh.fill[static_cast<size_t>(r) * sh.cols + k - 1];
            if (change) sh.uLines.push_back(u);
        }
        for (uint32_t r = 1; r < sh.rows; ++r) {
            const float v = sh.sv0 + sh.sdv * r;
            if (!(v > rb.v0 + 1e-5f && v < rb.v1 - 1e-5f)) continue;
            bool change = false;
            for (uint32_t k = 0; k < sh.cols && !change; ++k)
                change = sh.fill[static_cast<size_t>(r) * sh.cols + k] != sh.fill[static_cast<size_t>(r - 1) * sh.cols + k];
            if (change) sh.vLines.push_back(v);
        }
    }
    out = std::move(s);
    return Status::Ok();
}

namespace {

uint32_t rd32(const uint8_t* p)
{
    uint32_t v;
    std::memcpy(&v, p, 4);
    return v;
}

// The top mip's alpha of a block-compressed image (kind 1 = BC1, 2 = BC2, 3 = BC3) into a (width x height bytes).
void decodeBlockAlpha(const uint8_t* src, uint32_t width, uint32_t height, int kind, std::vector<uint8_t>& a)
{
    const uint32_t bw = (width + 3) / 4, bh = (height + 3) / 4, bytes = kind == 1 ? 8 : 16;
    a.assign(static_cast<size_t>(width) * height, 0);
    for (uint32_t by = 0; by < bh; ++by)
        for (uint32_t bx = 0; bx < bw; ++bx) {
            const uint8_t* blk = src + (static_cast<size_t>(by) * bw + bx) * bytes;
            uint8_t px[16];
            if (kind == 1) {   // BC1: index 3 is transparent when colour 0 <= colour 1
                const uint16_t c0 = static_cast<uint16_t>(blk[0] | (blk[1] << 8)), c1 = static_cast<uint16_t>(blk[2] | (blk[3] << 8));
                const uint32_t idx = rd32(blk + 4);
                for (int i = 0; i < 16; ++i) px[i] = (c0 <= c1 && ((idx >> (2 * i)) & 3) == 3) ? 0 : 255;
            } else if (kind == 2) {   // BC2: 4 bits per texel, row major
                for (int i = 0; i < 16; ++i) px[i] = static_cast<uint8_t>(((blk[i / 2] >> (4 * (i & 1))) & 15) * 17);
            } else {   // BC3: two end points and 3-bit indices
                const int a0 = blk[0], a1 = blk[1];
                int pal[8];
                pal[0] = a0;
                pal[1] = a1;
                if (a0 > a1)
                    for (int i = 1; i <= 6; ++i) pal[i + 1] = ((7 - i) * a0 + i * a1) / 7;
                else {
                    for (int i = 1; i <= 4; ++i) pal[i + 1] = ((5 - i) * a0 + i * a1) / 5;
                    pal[6] = 0;
                    pal[7] = 255;
                }
                uint64_t bits = 0;
                for (int i = 0; i < 6; ++i) bits |= static_cast<uint64_t>(blk[2 + i]) << (8 * i);
                for (int i = 0; i < 16; ++i) px[i] = static_cast<uint8_t>(pal[(bits >> (3 * i)) & 7]);
            }
            for (int i = 0; i < 16; ++i) {
                const uint32_t x = bx * 4 + (i & 3), y = by * 4 + (i >> 2);
                if (x < width && y < height) a[static_cast<size_t>(y) * width + x] = px[i];
            }
        }
}

}  // namespace

Status rubbleSilhouettesFromDds(const uint8_t* data, size_t size, RubbleSilhouettes& out, uint32_t cellTexels, uint8_t alphaMin)
{
    out = RubbleSilhouettes();
    if (!data || size < 128) return Status::fail(Err::Truncated, "rubble silhouette: shorter than a DDS header");
    if (std::memcmp(data, "DDS ", 4) != 0) return Status::fail(Err::BadMagic, "rubble silhouette: not a DDS file");
    if (rd32(data + 4) != 124 || rd32(data + 76) != 32) return Status::fail(Err::BadLayout, "rubble silhouette: a DDS header of the wrong size");
    const uint32_t height = rd32(data + 12), width = rd32(data + 16), pfFlags = rd32(data + 80);
    if (!width || !height || width > 16384 || height > 16384)
        return Status::fail(Err::BadLayout, "rubble silhouette: the DDS size is 0 or above 16384");
    size_t off = 128;
    int kind = 0;   // 1 BC1, 2 BC2, 3 BC3, 4 32-bit with the alpha at aShift
    uint32_t aShift = 24;
    std::string fmt;
    if (pfFlags & 0x4) {   // DDPF_FOURCC
        const std::string cc(reinterpret_cast<const char*>(data + 84), 4);
        fmt = cc;
        if (cc == "DXT1") kind = 1;
        else if (cc == "DXT2" || cc == "DXT3") kind = 2;
        else if (cc == "DXT4" || cc == "DXT5") kind = 3;
        else if (cc == "DX10") {
            if (size < 148) return Status::fail(Err::Truncated, "rubble silhouette: shorter than a DX10 header");
            const uint32_t f = rd32(data + 128);
            off = 148;
            if (f == 71 || f == 72) kind = 1, fmt = "DX10 BC1";
            else if (f == 74 || f == 75) kind = 2, fmt = "DX10 BC2";
            else if (f == 77 || f == 78) kind = 3, fmt = "DX10 BC3";
            else if (f == 28 || f == 29) kind = 4, aShift = 24, fmt = "DX10 R8G8B8A8";
            else if (f == 87 || f == 91) kind = 4, aShift = 24, fmt = "DX10 B8G8R8A8";
            else return Status::fail(Err::Unsupported, "rubble silhouette: DX10 format " + std::to_string(f) + " has no alpha read here");
        } else
            return Status::fail(Err::Unsupported, "rubble silhouette: FourCC '" + cc + "' has no alpha read here");
    } else if ((pfFlags & 0x40) && (pfFlags & 0x1) && rd32(data + 88) == 32) {   // DDPF_RGB | DDPF_ALPHAPIXELS, 32 bits
        const uint32_t am = rd32(data + 104);
        if (am != 0xFF000000u && am != 0x000000FFu)
            return Status::fail(Err::Unsupported, "rubble silhouette: a 32-bit alpha mask other than one byte");
        kind = 4;
        aShift = am == 0xFF000000u ? 24 : 0;
        fmt = "RGBA32";
    } else
        return Status::fail(Err::Unsupported, "rubble silhouette: a DDS pixel format without an alpha read here");
    std::vector<uint8_t> a;
    if (kind <= 3) {
        const size_t need = static_cast<size_t>((width + 3) / 4) * ((height + 3) / 4) * (kind == 1 ? 8 : 16);
        if (size - off < need) return Status::fail(Err::Truncated, "rubble silhouette: the top mip is cut short");
        decodeBlockAlpha(data + off, width, height, kind, a);
    } else {
        const size_t need = static_cast<size_t>(width) * height * 4;
        if (size - off < need) return Status::fail(Err::Truncated, "rubble silhouette: the top mip is cut short");
        a.resize(static_cast<size_t>(width) * height);
        for (size_t i = 0; i < a.size(); ++i) a[i] = static_cast<uint8_t>(rd32(data + off + 4 * i) >> aShift);
    }
    C5R_TRY(rubbleSilhouettesFromAlpha(a.data(), width, height, out, cellTexels, alphaMin));
    out.format = fmt;
    return Status::Ok();
}

// Ticket 0807: [0] roads, [1] railroads; only the two connection bands (route states 6 and 7) are changed.
float drawnHalfWidth(Band b, const LayoutOptions& o)
{
    const float hw = bandLook(b).halfWidth;
    if (b == kBandRoadTrade) return hw * o.connectionWidth[0];
    if (b == kBandRailTrade) return hw * o.connectionWidth[1];
    return hw;
}
bool drawnLanes(Band b, const LayoutOptions& o)
{
    return (b == kBandRoadTrade && o.connectionLanes[0]) || (b == kBandRailTrade && o.connectionLanes[1]);
}
// Ticket 5853 (fork #119): the lanes' shape per kind (kLaneHalf / kLaneCentre unless a look sets its own)
float drawnLaneHalf(Band b, const LayoutOptions& o)
{
    if (b == kBandRoadTrade) return o.connectionLaneHalf[0];
    if (b == kBandRailTrade) return o.connectionLaneHalf[1];
    return kLaneHalf;
}
float drawnLaneCentre(Band b, const LayoutOptions& o)
{
    if (b == kBandRoadTrade) return o.connectionLaneCentre[0];
    if (b == kBandRailTrade) return o.connectionLaneCentre[1];
    return kLaneCentre;
}

const char* const kRouteTextures[3] = {"RoadsandRails_new_D.dds", "RoadsandRails_new_H.dds", "RoadsandRails_new_SREF.dds"};

const char* styleName(Style s)
{
    switch (s) {
    case Style::Straight: return "straight";
    case Style::Spline: return "spline";
    case Style::SplineJitter: return "jitter";
    case Style::Line: return "line";
    }
    return "?";
}

bool styleFromName(const std::string& n, Style& out)
{
    if (n == "straight" || n == "a") out = Style::Straight;
    else if (n == "spline" || n == "b") out = Style::Spline;
    else if (n == "jitter" || n == "c") out = Style::SplineJitter;
    else if (n == "line") out = Style::Line;
    else return false;
    return true;
}

const char* connectName(Connect c) { return c == Connect::All ? "all" : "tidy"; }

bool connectFromName(const std::string& n, Connect& out)
{
    if (n == "tidy") out = Connect::Tidy;
    else if (n == "all") out = Connect::All;
    else return false;
    return true;
}

const char* junctionName(Junction j)
{
    switch (j) {
    case Junction::Through: return "through";
    case Junction::Cross: return "cross";
    case Junction::Ring: return "ring";
    case Junction::Rosette: return "rosette";
    }
    return "?";
}

bool junctionFromName(const std::string& n, Junction& out)
{
    if (n == "through") out = Junction::Through;
    else if (n == "cross") out = Junction::Cross;
    else if (n == "ring") out = Junction::Ring;
    else if (n == "rosette") out = Junction::Rosette;
    else return false;
    return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// the grid

void plotCentre(int x, int y, float& sx, float& sy)
{
    sx = 64.0f * static_cast<float>(x) + 32.0f + 32.0f * static_cast<float>(y & 1);
    sy = 64.0f * static_cast<float>(y) + 128.0f;
}

void plotCentre(const MapIn& m, int x, int y, float& sx, float& sy)
{
    plotCentre(x, y, sx, sy);
    sx += columnShift(m);   // ticket 5850: the field's margin columns on a map that does not wrap
}

bool neighbourRaw(int x, int y, int d, int height, int& nx, int& ny)
{
    const int o = y & 1;
    switch (d) {
    case 0: nx = x + 1; ny = y; break;
    case 1: nx = x + o; ny = y + 1; break;
    case 2: nx = x - 1 + o; ny = y + 1; break;
    case 3: nx = x - 1; ny = y; break;
    case 4: nx = x - 1 + o; ny = y - 1; break;
    case 5: nx = x + o; ny = y - 1; break;
    default: return false;
    }
    return ny >= 0 && ny < height;
}

bool neighbour(const MapIn& m, int x, int y, int d, int& nx, int& ny)
{
    if (!neighbourRaw(x, y, d, static_cast<int>(m.height), nx, ny)) return false;
    if (m.wrapX) nx = wrapX(m, nx);
    return nx >= 0 && nx < static_cast<int>(m.width);
}

bool riverOn(const MapIn& m, int x, int y, int d)
{
    if (d < 0 || d >= kDirs || x < 0 || y < 0 || static_cast<uint32_t>(x) >= m.width || static_cast<uint32_t>(y) >= m.height ||
        m.plots.size() != static_cast<size_t>(m.width) * m.height)
        return false;
    if (m.plots[static_cast<size_t>(y) * m.width + x].river & (1u << d)) return true;
    int nx, ny;
    if (!neighbour(m, x, y, d, nx, ny)) return false;
    return (m.plots[static_cast<size_t>(ny) * m.width + nx].river & (1u << ((d + 3) % 6))) != 0;
}

bool lakeOn(const MapIn& m, int x, int y, int d)
{
    if (d < 0 || d >= kDirs || x < 0 || y < 0 || static_cast<uint32_t>(x) >= m.width || static_cast<uint32_t>(y) >= m.height ||
        m.plots.size() != static_cast<size_t>(m.width) * m.height)
        return false;
    return (m.plots[static_cast<size_t>(y) * m.width + x].lake & (1u << d)) != 0;
}

bool waterwayOn(const MapIn& m, int x, int y, int d) { return riverOn(m, x, y, d) || lakeOn(m, x, y, d); }

namespace {

Status checkMap(const MapIn& m, const char* who)
{
    if (!m.width || !m.height || m.width > kMaxPlotsPerAxis || m.height > kMaxPlotsPerAxis)
        return Status::fail(Err::BadLayout, std::string(who) + ": map size " + std::to_string(m.width) + " x " +
                                                std::to_string(m.height) + " outside 1 .. " + std::to_string(kMaxPlotsPerAxis));
    if (m.plots.size() != static_cast<size_t>(m.width) * m.height)
        return Status::fail(Err::BadLayout, std::string(who) + ": " + std::to_string(m.plots.size()) + " plots for a " +
                                                std::to_string(m.width) + " x " + std::to_string(m.height) + " map");
    for (size_t i = 0; i < m.plots.size(); ++i)
        if (m.plots[i].band >= kBandCount || m.plots[i].city > kHubFort || (m.plots[i].river & 0xC0u) ||
            (m.plots[i].lake & 0xC0u))   // 5241, 5851: six edges
            return Status::fail(Err::BadLayout, std::string(who) + ": plot " + std::to_string(i) + " has band " +
                                                    std::to_string(m.plots[i].band) + ", city " + std::to_string(m.plots[i].city) +
                                                    ", river " + std::to_string(m.plots[i].river) + ", lake " +
                                                    std::to_string(m.plots[i].lake));
    return Status::Ok();
}

bool isRoute(const MapIn& m, int x, int y) { return m.plots[static_cast<size_t>(y) * m.width + x].band != kBandNone; }

// The faces of the drawn graph. A face is walked by turning as far left as possible at every plot (the first edge
// clockwise from the way back), so a bounded face is walked counter-clockwise (positive area in iso, y up).
struct FaceWalk {
    std::vector<Pt> pts;         // iso, unwrapped from the start
    std::vector<int> px, py;     // the plots (wrapped)
    bool closed = false;         // came back to the start half-edge at the start position (not around the cylinder)
    bool sawReverse = false;     // walked the start edge the other way too (the edge is a bridge of this face)
    bool tooLong = false;
};

const int kMaxFaceSteps = 4096;

void walkFace(const MapIn& m, const std::vector<uint8_t>& edges, int x0, int y0, int d0, FaceWalk& f)
{
    f = FaceWalk();
    float sx, sy;
    plotCentre(m, x0, y0, sx, sy);
    Pt pos{sx, sy * kIsoY};
    const Pt start = pos;
    int x = x0, y = y0, d = d0;
    int rx = 0, ry = 0;
    neighbour(m, x0, y0, d0, rx, ry);
    const int rd = (d0 + 3) % 6;
    for (int step = 0; step < kMaxFaceSteps; ++step) {
        f.pts.push_back(pos);
        f.px.push_back(x);
        f.py.push_back(y);
        int nx, ny;
        if (!neighbour(m, x, y, d, nx, ny)) return;   // cannot happen for a drawn edge
        pos = pos + Pt{kOffX[d], kOffY[d]};
        const int back = (d + 3) % 6;
        const uint8_t e = edges[static_cast<size_t>(ny) * m.width + nx];
        int nd = back;
        for (int k = 1; k <= 6; ++k) {
            const int c = (back - k + 12) % 6;
            if (e & (1u << c)) {
                nd = c;
                break;
            }
        }
        x = nx;
        y = ny;
        d = nd;
        if (x == rx && y == ry && d == rd) f.sawReverse = true;
        if (x == x0 && y == y0 && d == d0) {
            f.closed = std::fabs(pos.x - start.x) < 1.0f && std::fabs(pos.y - start.y) < 1.0f;
            return;
        }
    }
    f.tooLong = true;
}

double signedArea(const std::vector<Pt>& p)
{
    double a = 0;
    for (size_t i = 0; i < p.size(); ++i) {
        const Pt& u = p[i];
        const Pt& v = p[(i + 1) % p.size()];
        a += static_cast<double>(u.x) * v.y - static_cast<double>(v.x) * u.y;
    }
    return a / 2;
}

bool insidePoly(const std::vector<Pt>& poly, float x, float y)
{
    bool c = false;
    for (size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++) {
        const Pt& a = poly[i];
        const Pt& b = poly[j];
        if ((a.y > y) != (b.y > y) && x < (b.x - a.x) * (y - a.y) / (b.y - a.y) + a.x) c = !c;
    }
    return c;
}

// A bounded face (positive area) is empty when no plot without a route lies strictly inside its walk.
bool faceIsEmpty(const MapIn& m, const FaceWalk& f)
{
    if (!f.closed || f.tooLong || f.pts.size() < 3) return false;
    if (signedArea(f.pts) <= 1.0) return false;   // the outer face (or a spur-only walk)
    float x0 = f.pts[0].x, x1 = x0, y0 = f.pts[0].y, y1 = y0;
    for (const Pt& p : f.pts) {
        x0 = (std::min)(x0, p.x);
        x1 = (std::max)(x1, p.x);
        y0 = (std::min)(y0, p.y);
        y1 = (std::max)(y1, p.y);
    }
    const int r0 = static_cast<int>(std::floor((y0 / kIsoY - 128.0f) / 64.0f)) - 1;
    const int r1 = static_cast<int>(std::ceil((y1 / kIsoY - 128.0f) / 64.0f)) + 1;
    for (int y = r0; y <= r1; ++y) {
        if (y < 0 || y >= static_cast<int>(m.height)) continue;
        const float py = (64.0f * y + 128.0f) * kIsoY;
        if (py <= y0 || py >= y1) continue;
        const float cs = columnShift(m);   // ticket 5850
        const int c0 = static_cast<int>(std::floor((x0 - cs - 32.0f - 32.0f * (y & 1)) / 64.0f)) - 1;
        const int c1 = static_cast<int>(std::ceil((x1 - cs - 32.0f - 32.0f * (y & 1)) / 64.0f)) + 1;
        for (int xu = c0; xu <= c1; ++xu) {
            const float px = 64.0f * xu + 32.0f + 32.0f * (y & 1) + cs;
            if (px <= x0 || px >= x1) continue;
            bool onWalk = false;
            for (const Pt& p : f.pts)
                if (std::fabs(p.x - px) < 1.0f && std::fabs(p.y - py) < 1.0f) {
                    onWalk = true;
                    break;
                }
            if (onWalk || !insidePoly(f.pts, px, py)) continue;
            int x = xu;
            if (m.wrapX) x = wrapX(m, x);
            else if (x < 0 || x >= static_cast<int>(m.width)) return false;   // off the map: not empty
            if (!isRoute(m, x, y)) return false;
        }
    }
    return true;
}

const int kRunLook = 4;   // plots looked at beyond each end of an edge for its straight run (the rank)

struct Cand {
    uint32_t p;       // plot index
    int d;            // direction 0..2 (each undirected edge once)
    uint32_t q;
    int t;            // route triangles on the edge (0..2)
    uint64_t key;     // rank (larger first)
};

int bitCount(uint8_t v)
{
    int n = 0;
    for (; v; v = static_cast<uint8_t>(v & (v - 1))) ++n;
    return n;
}

// ---- ticket 5759 (fork #103, 2026-12-18): a city connection never ends mid-way under Tidy ----
// The ring rule leaves every region of route plots a tree. Where the DLL's connection set holds both of two equally long
// ways round (two cities' paths pick different ones: the rhombus A, X1, X2, B with X1 and X2 both next to A and B, or two
// rows side by side), the tree must drop an edge of one of them, and that way ended at its last plot's centre although the
// connection runs on. After the ring rule, connectionEnd names for such a plot the left-out edge to draw again.

bool isConnection(const PlotIn& p) { return p.band == kBandRoadTrade || p.band == kBandRailTrade; }

// A plot a connection can be drawn on through: a connection plot, or a hub (a city ends or passes it on and is never in the
// DLL's set; every road next to a fort joins it, 5192).
bool carriesConnection(const PlotIn& p) { return isConnection(p) || p.city != kHubNone; }

int dirSep(int a, int b)
{
    const int k = (a - b + 6) % 6;
    return (std::min)(k, 6 - k);
}

// Whether two of the directions `mask` are two or more steps apart, so that their plots are not neighbours of each other: a
// shortest path can only run through a plot between two such neighbours.
bool anyApart(uint8_t mask)
{
    for (int a = 0; a < kDirs; ++a)
        for (int b = a + 2; b < kDirs; ++b)
            if ((mask & (1u << a)) && (mask & (1u << b)) && dirSep(a, b) >= 2) return true;
    return false;
}

// Plot (x, y)'s drawn edges to plots that carry a connection.
int drawnConnectionEdges(const MapIn& m, const std::vector<uint8_t>& edges, int x, int y)
{
    const uint8_t e = edges[static_cast<size_t>(y) * m.width + x];
    int n = 0;
    for (int d = 0; d < kDirs; ++d) {
        int nx, ny;
        if ((e & (1u << d)) && neighbour(m, x, y, d, nx, ny) && carriesConnection(m.plots[static_cast<size_t>(ny) * m.width + nx])) ++n;
    }
    return n;
}

// ---- ticket 5763 (fork #103, 2026-12-18): a connection that goes on by river ----
// The DLL's connection search also steps along a river, from a route plot on it to another route plot on it two or more
// plots away (CvAStar.cpp AddCityConnectionRiverConnections). Where two plots at the river are equally near, both are in the
// set and lie side by side. Such a plot is told by its neighbours: a path comes in from one neighbour and goes out to
// another that is not next to the first. So a connection plot is not run through over land when no neighbour that carries a
// connection is apart from another route neighbour (a plain one included: a plot nobody owns reaches us plain), or, with no
// such neighbour at all, no two route neighbours are apart. Where a river runs along an edge of it to a plot without a
// route, the connection goes on by that river.
// Ticket 5851 (fork #103): or a lake: the DLL's river network takes every lake in as a node (CvMap::CreateRiverFrom gives
// all sides of a lake plot, and the shore side of each land plot next to it, one river id), so a route plot on a lake's
// shore steps on to every route plot on that shore, or on a river that flows into the lake, two or more plots away.
bool goesOnByRiver(const MapIn& m, int x, int y)
{
    const PlotIn& p = m.plots[static_cast<size_t>(y) * m.width + x];
    if (!isConnection(p) || p.city != kHubNone) return false;
    uint8_t route = 0, conn = 0;
    bool river = false;
    for (int d = 0; d < kDirs; ++d) {
        int nx, ny;
        if (!neighbour(m, x, y, d, nx, ny)) continue;
        if (!isRoute(m, nx, ny)) {
            river = river || waterwayOn(m, x, y, d);   // 5851: a lake's shore as a river
            continue;
        }
        route = static_cast<uint8_t>(route | (1u << d));
        if (carriesConnection(m.plots[static_cast<size_t>(ny) * m.width + nx])) conn = static_cast<uint8_t>(conn | (1u << d));
    }
    if (!river) return false;
    if (!conn) return !anyApart(route);
    for (int a = 0; a < kDirs; ++a)
        for (int b = 0; b < kDirs; ++b)
            if ((conn & (1u << a)) && (route & (1u << b)) && dirSep(a, b) >= 2) return false;
    return true;
}

// The left-out edge that lets the connection run on from plot (x, y), or -1 when it does not end there. It ends there when
// fewer than two drawn edges lead to plots that carry a connection, and
//   - two of its neighbours that carry one are not neighbours of each other (the path can run through the plot), or
//   - the plot has one drawn edge in all: then the connection goes on to any neighbour that carries one, or over a plain
//     route plot not next to the drawn one (a connection plot nobody owns reaches us plain, RoadConnectionAnyOwner 0).
// The edge: the farthest from the one drawn (a U-turn last), then a plot that carries a connection, then one where the
// connection ends too (one edge mends both), then the rank (keyOf).
// Ticket 5763: riverKinds (bit 0 roads, bit 1 railroads) names the kinds whose road is led on to the river where the
// connection goes on by river (riverDeadEnd): such a plot needs no link to the plot beside it. 0: every end gets its edge.
template <class KeyOf>
int connectionEnd(const MapIn& m, const std::vector<uint8_t>& edges, int x, int y, uint8_t riverKinds, const KeyOf& keyOf)
{
    const size_t i = static_cast<size_t>(y) * m.width + x;
    if (!isConnection(m.plots[i]) || m.plots[i].city == kHubCity) return -1;
    const uint8_t e = edges[i];
    uint8_t conn = 0, plain = 0, shortEnd = 0;   // the route neighbours by kind; those where the connection ends as well
    for (int d = 0; d < kDirs; ++d) {
        int nx, ny;
        if (!neighbour(m, x, y, d, nx, ny) || !isRoute(m, nx, ny) || (nx == x && ny == y)) continue;
        const PlotIn& q = m.plots[static_cast<size_t>(ny) * m.width + nx];
        const uint8_t bit = static_cast<uint8_t>(1u << d);
        if (!carriesConnection(q)) {
            plain = static_cast<uint8_t>(plain | bit);
            continue;
        }
        conn = static_cast<uint8_t>(conn | bit);
        if (isConnection(q) && drawnConnectionEdges(m, edges, nx, ny) < 2) shortEnd = static_cast<uint8_t>(shortEnd | bit);
    }
    uint8_t from = static_cast<uint8_t>(conn & e);   // the drawn edge the connection arrives on
    if (bitCount(from) >= 2) return -1;
    uint8_t open = static_cast<uint8_t>(conn & ~e);
    if (!anyApart(conn)) {
        if (bitCount(e) != 1) return -1;
        if ((riverKinds & (isRail(static_cast<Band>(m.plots[i].band)) ? 2u : 1u)) && goesOnByRiver(m, x, y)) return -1;
        from = e;
        for (int d = 0; d < kDirs; ++d)
            if ((plain & ~e & (1u << d)) && anyApart(static_cast<uint8_t>(e | (1u << d)))) open = static_cast<uint8_t>(open | (1u << d));
    }
    int best = -1, bestScore = -1;
    uint64_t bestKey = 0;
    for (int d = 0; d < kDirs; ++d) {
        if (!(open & (1u << d))) continue;
        int sep = 0;
        for (int f = 0; f < kDirs; ++f)
            if (from & (1u << f)) sep = dirSep(d, f);   // at most one bit
        const int score = sep * 4 + ((conn & (1u << d)) ? 2 : 0) + ((shortEnd & (1u << d)) ? 1 : 0);
        const uint64_t key = keyOf(x, y, d);
        if (score > bestScore || (score == bestScore && key > bestKey)) {
            best = d;
            bestScore = score;
            bestKey = key;
        }
    }
    return best;
}

// ---- ticket 5840 (VP64 fork #117, 2026-12-19): a piece of road between two connection plots that no connection takes ----
// The DLL's connection set names plots, not the steps between them (CvCityConnections::UpdateRouteInfo: the land plots of one
// shortest path per pair of connected cities). Two neighbouring plots can both be in it for two different paths: a road from
// the north into a city passes the plot north-east of it, the road leaving it to the east passes the plot east of it, and the
// short piece between the two belongs to neither. Drawn as part of the connection it was, wherever it lay straight ahead of
// one of them. So the paths are worked out again: a step no shortest way between any two cities takes is no connection.
// A shortest way is looked for twice, and a step on either counts: over the connection plots and cities alone (a path on its
// owner's land is all marked), and over every route not pillaged (a path's plots on unowned or foreign land reach us plain).
// All revealed cities, whoever owns them, and every one of several equally short ways: the steps found are more than the
// DLL's, never fewer, but for the ways we cannot see (a step along a river, a route not revealed, a shorter plain road the
// player may not use). So a step is only left out (Network::aside) where both its plots are accounted for without it: each a
// city, or a plot with two or more drawn edges that are steps of a shortest way to a connection plot or a city. Edges the
// ring rule left out change nothing here: where the drawn road goes round instead, its plots are not accounted for.
void findAside(const MapIn& m, Network& n)
{
    const uint32_t N = static_cast<uint32_t>(m.plots.size());
    n.aside.assign(N, 0);
    n.asideEdges = 0;
    auto isCity = [&](uint32_t i) { return m.plots[i].city == kHubCity && m.plots[i].band != kBandNone; };
    // The route plots, numbered, with their neighbours. A pillaged route carries no connection, but a city on one is a city
    // (FixPillageAtOnce 0 holds the band a road had at the load, also where a city was founded on it since): so every
    // connection plot and every city with a road has a number.
    std::vector<uint32_t> plotOf;
    std::vector<int32_t> nodeOf(N, -1);
    std::vector<int32_t> cities;
    bool third = false;   // a connection plot with three or more drawn edges to connection plots and cities, or such an edge
                          // to a city: without one no step can be left out
    std::vector<uint8_t> cand(N, 0);   // per connection plot: its drawn edges to connection plots and cities
    for (uint32_t i = 0; i < N; ++i) {
        const PlotIn& p = m.plots[i];
        if (p.band == kBandNone || (isPillaged(static_cast<Band>(p.band)) && !isCity(i))) continue;
        nodeOf[i] = static_cast<int32_t>(plotOf.size());
        if (isCity(i)) cities.push_back(nodeOf[i]);
        plotOf.push_back(i);
        if (!isConnection(p) || p.city == kHubCity) continue;
        for (int d = 0; d < kDirs; ++d) {
            int nx, ny;
            if (!(n.edges[i] & (1u << d)) || !neighbour(m, static_cast<int>(i % m.width), static_cast<int>(i / m.width), d, nx, ny)) continue;
            const PlotIn& q = m.plots[static_cast<size_t>(ny) * m.width + nx];
            if (isConnection(q) || (q.city == kHubCity && q.band != kBandNone)) cand[i] = static_cast<uint8_t>(cand[i] | (1u << d));
        }
        third = third || bitCount(cand[i]) >= 3;
    }
    if (!third || cities.size() < 2) return;
    const size_t K = plotOf.size();
    std::vector<int32_t> next(K * kDirs, -1);
    for (size_t k = 0; k < K; ++k)
        for (int d = 0; d < kDirs; ++d) {
            int nx, ny;
            if (neighbour(m, static_cast<int>(plotOf[k] % m.width), static_cast<int>(plotOf[k] / m.width), d, nx, ny))
                next[k * kDirs + d] = nodeOf[static_cast<size_t>(ny) * m.width + nx];
        }
    std::vector<uint8_t> step(K, 0);   // bit d: the step in direction d lies on a shortest way between two cities
    std::vector<int32_t> dist(K, -1), order;
    std::vector<uint8_t> leads(K, 0);  // a shortest way from the city at hand leads on from here to another city
    for (int marked = 0; marked < 2; ++marked) {
        auto allowed = [&](int32_t k) { return !marked || isConnection(m.plots[plotOf[k]]) || isCity(plotOf[k]); };
        for (int32_t a : cities) {
            order.assign(1, a);
            dist[a] = 0;
            for (size_t q = 0; q < order.size(); ++q)
                for (int d = 0; d < kDirs; ++d) {
                    const int32_t k = next[static_cast<size_t>(order[q]) * kDirs + d];
                    if (k < 0 || dist[k] >= 0 || !allowed(k)) continue;
                    dist[k] = dist[order[q]] + 1;
                    order.push_back(k);
                }
            for (size_t q = order.size(); q-- > 0;) {   // the farthest first: every plot after all that lie beyond it
                const int32_t k = order[q];
                if (k != a && isCity(plotOf[k])) leads[k] = 1;
                for (int d = 0; d < kDirs; ++d) {
                    const int32_t j = next[static_cast<size_t>(k) * kDirs + d];
                    if (j < 0 || dist[j] != dist[k] + 1 || !leads[j]) continue;
                    leads[k] = 1;
                    step[k] = static_cast<uint8_t>(step[k] | (1u << d));
                    step[j] = static_cast<uint8_t>(step[j] | (1u << ((d + 3) % 6)));
                }
            }
            for (int32_t k : order) {
                dist[k] = -1;
                leads[k] = 0;
            }
        }
    }
    auto accounted = [&](uint32_t i) { return m.plots[i].city == kHubCity || bitCount(static_cast<uint8_t>(step[nodeOf[i]] & cand[i])) >= 2; };
    for (size_t k = 0; k < K; ++k) {
        const uint32_t i = plotOf[k];
        const uint8_t off = static_cast<uint8_t>(cand[i] & ~step[k]);
        if (!off || !accounted(i)) continue;
        for (int d = 0; d < kDirs; ++d) {
            if (!(off & (1u << d))) continue;
            const int32_t to = next[k * kDirs + d];
            if (to < 0) continue;   // never today: cand holds connection plots and cities with a road only, all numbered
            const uint32_t j = plotOf[static_cast<size_t>(to)];
            if (!accounted(j) || (n.aside[i] & (1u << d))) continue;
            n.aside[i] = static_cast<uint8_t>(n.aside[i] | (1u << d));
            n.aside[j] = static_cast<uint8_t>(n.aside[j] | (1u << ((d + 3) % 6)));
            ++n.asideEdges;
        }
    }
}

}  // namespace

Status buildNetwork(const MapIn& m, Network& out, Connect connect, uint8_t riverKinds)
{
    out = Network();
    C5R_TRY(checkMap(m, "buildNetwork"));
    if (connect != Connect::Tidy && connect != Connect::All)
        return Status::fail(Err::BadLayout, "buildNetwork: connect mode " + std::to_string(static_cast<int>(connect)));
    if (riverKinds > 3)
        return Status::fail(Err::BadLayout, "buildNetwork: river kinds " + std::to_string(static_cast<int>(riverKinds)));
    Network n;
    n.width = m.width;
    n.height = m.height;
    n.wrapX = m.wrapX;
    n.edges.assign(m.plots.size(), 0);
    const int W = static_cast<int>(m.width), H = static_cast<int>(m.height);
    std::vector<Cand> cands;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            if (!isRoute(m, x, y)) continue;
            ++n.routePlots;
            for (int d = 0; d < 3; ++d) {
                int qx, qy;
                if (!neighbour(m, x, y, d, qx, qy) || !isRoute(m, qx, qy)) continue;
                if (qx == x && qy == y) continue;   // a one-plot-wide wrapped map
                Cand c;
                c.p = static_cast<uint32_t>(y * W + x);
                c.q = static_cast<uint32_t>(qy * W + qx);
                c.d = d;
                c.t = 0;
                for (int s = -1; s <= 1; s += 2) {
                    int wx, wy;
                    if (neighbour(m, x, y, (d + s + 6) % 6, wx, wy) && isRoute(m, wx, wy)) ++c.t;
                }
                // the rank (roads.md 2): city edges, then railroad pairs, then same kind, then straight continuations,
                // then edges on fewer triangles, then a fixed hash
                const PlotIn& a = m.plots[c.p];
                const PlotIn& b = m.plots[c.q];
                // ticket 5852 (fork #103): two hub levels, a city's edge (2) above a fort's or citadel's (1). In a triangle
                // (city, fort next to it, a road plot next to both) all three edges were hub edges with one bit since 5192,
                // so the straight run decided and the city's spoke to the road plot, on no straight run, was the edge the
                // ring rule dropped: the plot ended on its own centre beside the city. Now the fort's edge to that plot gives
                // way. A map with one hub kind only (or none) keeps every edge's order, so its network is as before.
                const uint64_t city = (a.city == kHubCity || b.city == kHubCity) ? 2 : (a.city || b.city) ? 1 : 0;
                const bool ra = isRail(static_cast<Band>(a.band)), rb = isRail(static_cast<Band>(b.band));
                const uint64_t kind = (ra && rb) ? 2 : (ra == rb ? 1 : 0);
                // the length of the straight run of route plots the edge lies on (along its axis, at most kRunLook
                // plots beyond each end, which bounds how far a change can reach): long straight lines win in a cluster
                // (the route runs straight as long as it can)
                uint64_t straight = 0;
                {
                    int cx = x, cy = y;
                    for (int k = 0; k < kRunLook; ++k) {
                        int ox, oy;
                        if (!neighbour(m, cx, cy, (d + 3) % 6, ox, oy) || !isRoute(m, ox, oy)) break;
                        ++straight;
                        cx = ox;
                        cy = oy;
                    }
                    cx = qx;
                    cy = qy;
                    for (int k = 0; k < kRunLook; ++k) {
                        int ox, oy;
                        if (!neighbour(m, cx, cy, d, ox, oy) || !isRoute(m, ox, oy)) break;
                        ++straight;
                        cx = ox;
                        cy = oy;
                    }
                }
                const uint64_t fewer = static_cast<uint64_t>(2 - c.t);
                const uint64_t h = mix(c.p, static_cast<uint32_t>(d), 0x52D0ADu);
                // ticket 5173 (fork #44): a city's edges (its spokes) rank above everything, the straight runs included,
                // so that in a triangle cluster every route plot next to a city keeps its spoke and the link between two
                // of the city's neighbours is the edge that gives way (the triangle with the city in it is empty). Until
                // 5173 the city bit sat below the straight run (bit 44, round 2's "straight first", X3.5a): a ring plot on
                // a straight run kept the run and lost its spoke. Without a city mark every key is as before. Since 5852
                // bits 50-51 (the straight run is at most 2 x kRunLook = 8, bits 46-49).
                c.key = (city << 50) | (straight << 46) | (kind << 42) | (fewer << 38) | (h & 0xFFFFFFFFull);
                cands.push_back(c);
            }
        }
    n.candidateEdges = static_cast<uint32_t>(cands.size());
    auto setEdge = [&](const Cand& c, bool on) {
        if (on) {
            n.edges[c.p] |= static_cast<uint8_t>(1u << c.d);
            n.edges[c.q] |= static_cast<uint8_t>(1u << ((c.d + 3) % 6));
        } else {
            n.edges[c.p] &= static_cast<uint8_t>(~(1u << c.d));
            n.edges[c.q] &= static_cast<uint8_t>(~(1u << ((c.d + 3) % 6)));
        }
    };
    if (connect == Connect::All) {
        // all connections (ticket 4940): every candidate is drawn, no ring rule, so no clusters to decide
        for (const Cand& c : cands) {
            setEdge(c, true);
            if (c.t == 0) ++n.edges0;
        }
        findAside(m, n);
        out = std::move(n);
        return Status::Ok();
    }
    // edges on no route triangle can never close an empty face (roads.md 2): kept
    std::unordered_map<uint64_t, uint32_t> index;   // (plot, dir 0..2) -> candidate
    for (uint32_t i = 0; i < cands.size(); ++i) index[static_cast<uint64_t>(cands[i].p) * 8 + cands[i].d] = i;
    for (const Cand& c : cands)
        if (c.t == 0) {
            setEdge(c, true);
            ++n.edges0;
        }
    // the triangle clusters: candidates joined when they share a route triangle (union-find)
    std::vector<uint32_t> parent(cands.size());
    std::iota(parent.begin(), parent.end(), 0u);
    auto find = [&](uint32_t a) {
        while (parent[a] != a) {
            parent[a] = parent[parent[a]];
            a = parent[a];
        }
        return a;
    };
    auto unite = [&](uint32_t a, uint32_t b) {
        a = find(a);
        b = find(b);
        if (a != b) parent[(std::max)(a, b)] = (std::min)(a, b);
    };
    // the candidate of the edge from plot (x, y) in direction d (any of the six)
    auto candOf = [&](int x, int y, int d, uint32_t& out) -> bool {
        int qx, qy;
        if (!neighbour(m, x, y, d, qx, qy)) return false;
        uint64_t k;
        if (d < 3) k = static_cast<uint64_t>(y * W + x) * 8 + d;
        else k = static_cast<uint64_t>(qy * W + qx) * 8 + (d - 3);
        auto it = index.find(k);
        if (it == index.end()) return false;
        out = it->second;
        return true;
    };
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            if (!isRoute(m, x, y)) continue;
            // the two triangles above and to the right of the plot's E and NE edges cover every triangle once:
            // (p, E, NE) and (p, NE, NW)
            for (int d = 0; d < 2; ++d) {
                uint32_t a, b, c;
                int ux, uy;
                if (!candOf(x, y, d, a) || !candOf(x, y, d + 1, b)) continue;
                if (!neighbour(m, x, y, d, ux, uy) || !candOf(ux, uy, (d + 2) % 6, c)) continue;
                unite(a, b);
                unite(a, c);
            }
        }
    std::vector<std::vector<uint32_t>> clusters;
    {
        std::unordered_map<uint32_t, uint32_t> slot;
        for (uint32_t i = 0; i < cands.size(); ++i) {
            if (cands[i].t == 0) continue;
            const uint32_t r = find(i);
            auto it = slot.find(r);
            if (it == slot.end()) {
                slot[r] = static_cast<uint32_t>(clusters.size());
                clusters.push_back(std::vector<uint32_t>());
                clusters.back().push_back(i);
            } else {
                clusters[it->second].push_back(i);
            }
        }
    }
    n.clusters = static_cast<uint32_t>(clusters.size());
    FaceWalk f1, f2;
    for (std::vector<uint32_t>& cl : clusters) {
        n.maxClusterEdges = (std::max)(n.maxClusterEdges, static_cast<uint32_t>(cl.size()));
        std::sort(cl.begin(), cl.end(), [&](uint32_t a, uint32_t b) {
            return cands[a].key != cands[b].key ? cands[a].key > cands[b].key : a < b;
        });
        for (uint32_t i : cl) {
            const Cand& c = cands[i];
            setEdge(c, true);
            const int px = static_cast<int>(c.p % m.width), py = static_cast<int>(c.p / m.width);
            const int qx = static_cast<int>(c.q % m.width), qy = static_cast<int>(c.q / m.width);
            walkFace(m, n.edges, px, py, c.d, f1);
            bool empty = false;
            if (!f1.sawReverse) {
                walkFace(m, n.edges, qx, qy, (c.d + 3) % 6, f2);
                empty = faceIsEmpty(m, f1) || faceIsEmpty(m, f2);
            }
            if (empty) {
                setEdge(c, false);
                ++n.rejected;
            }
        }
    }
    // ticket 5759: a city connection is never left ending mid-way; only edges the ring rule left out are drawn again, and
    // only at connection plots, so a map without a connection end keeps the network above bit for bit
    auto reopen = [&](const Cand& c) {
        setEdge(c, true);
        --n.rejected;
        ++n.reopened;
    };
    auto keyOf = [&](int x, int y, int d) -> uint64_t {
        uint32_t k;
        return candOf(x, y, d, k) ? cands[k].key : 0;
    };
    for (int y = 0; y < H && n.rejected; ++y)
        for (int x = 0; x < W; ++x) {
            uint32_t k;
            for (int d; (d = connectionEnd(m, n.edges, x, y, riverKinds, keyOf)) >= 0 && candOf(x, y, d, k);) reopen(cands[k]);
        }
    // and two neighbouring connection plots stay joined along the connection, not only round over plain roads: the drawn
    // edges between plots that carry a connection, joined (union-find); the best left-out edge between two groups is drawn
    std::vector<uint32_t> left;
    for (uint32_t i = 0; i < cands.size(); ++i) {
        const PlotIn& a = m.plots[cands[i].p];
        const PlotIn& b = m.plots[cands[i].q];
        if (!(n.edges[cands[i].p] & (1u << cands[i].d)) && carriesConnection(a) && carriesConnection(b) &&
            (isConnection(a) || isConnection(b)))
            left.push_back(i);
    }
    if (!left.empty()) {
        parent.resize(m.plots.size());
        std::iota(parent.begin(), parent.end(), 0u);
        for (const Cand& c : cands)
            if ((n.edges[c.p] & (1u << c.d)) && carriesConnection(m.plots[c.p]) && carriesConnection(m.plots[c.q])) unite(c.p, c.q);
        std::sort(left.begin(), left.end(), [&](uint32_t a, uint32_t b) {
            return cands[a].key != cands[b].key ? cands[a].key > cands[b].key : a < b;
        });
        for (uint32_t i : left)
            if (find(cands[i].p) != find(cands[i].q)) {
                reopen(cands[i]);
                unite(cands[i].p, cands[i].q);
            }
    }
    findAside(m, n);
    out = std::move(n);
    return Status::Ok();
}

uint32_t countEmptyFaces(const MapIn& m, const Network& n, std::vector<uint32_t>* where)
{
    if (!checkMap(m, "countEmptyFaces").ok() || n.edges.size() != m.plots.size()) return 0xFFFFFFFFu;
    if (where) where->clear();
    std::vector<uint8_t> seen(m.plots.size(), 0);   // per plot: half-edges already walked (bit d)
    uint32_t bad = 0;
    FaceWalk f;
    for (uint32_t i = 0; i < m.plots.size(); ++i)
        for (int d = 0; d < kDirs; ++d) {
            if (!(n.edges[i] & (1u << d)) || (seen[i] & (1u << d))) continue;
            const int x = static_cast<int>(i % m.width), y = static_cast<int>(i / m.width);
            walkFace(m, n.edges, x, y, d, f);
            // mark the face's half-edges: each walked step leaves plot k in the direction to plot k + 1
            for (size_t k = 0; k < f.px.size(); ++k) {
                const size_t j = (k + 1) % f.px.size();
                for (int dd = 0; dd < kDirs; ++dd) {
                    int nx, ny;
                    if (neighbour(m, f.px[k], f.py[k], dd, nx, ny) && nx == f.px[j] && ny == f.py[j] &&
                        (n.edges[static_cast<size_t>(f.py[k]) * m.width + f.px[k]] & (1u << dd))) {
                        seen[static_cast<size_t>(f.py[k]) * m.width + f.px[k]] |= static_cast<uint8_t>(1u << dd);
                        break;
                    }
                }
            }
            seen[i] |= static_cast<uint8_t>(1u << d);
            if (faceIsEmpty(m, f)) {
                if (!bad && where)
                    for (size_t k = 0; k < f.px.size(); ++k) where->push_back(static_cast<uint32_t>(f.py[k]) * m.width + f.px[k]);
                ++bad;
            }
        }
    return bad;
}

// ---------------------------------------------------------------------------------------------------------------------
// the layout

namespace {

struct Ctx {
    const MapIn& m;
    const Network& n;
    const LayoutOptions& o;
};

uint8_t edgesOf(const Ctx& c, int x, int y) { return c.n.edges[static_cast<size_t>(y) * c.m.width + x]; }

// Ticket 5840: the drawn edges of plot (x, y) that join two connection plots (or one and a city) but are no part of a
// connection (findAside); none on a network without the table.
uint8_t asideOf(const Ctx& c, int x, int y)
{
    return c.n.aside.size() == c.n.edges.size() ? c.n.aside[static_cast<size_t>(y) * c.m.width + x] : static_cast<uint8_t>(0);
}

// The pass point of plot (x, y), iso, around the given unwrapped centre: the centre, moved by the plot's fixed jitter in
// style (c), or by lineJitter in style Line (ticket 4940 part 1b). The jitter depends on the wrapped plot only, so both
// sides of an edge agree.
Pt passPoint(const Ctx& c, int x, int y, Pt centre)
{
    const float amount = c.o.style == Style::SplineJitter ? c.o.jitter : (c.o.style == Style::Line ? c.o.lineJitter : 0.0f);
    if (amount <= 0) return centre;
    const uint32_t h = mix(static_cast<uint32_t>(y) * c.m.width + static_cast<uint32_t>(x), 0x71u, 0x0A11CEu);
    const float ang = static_cast<float>(h & 0xFFFFu) * (6.2831853f / 65536.0f);
    const float r = amount * std::sqrt(static_cast<float>(h >> 16) / 65536.0f);
    return Pt{centre.x + r * std::cos(ang), centre.y + r * std::sin(ang)};
}

Pt isoCentre(const MapIn& m, int x, int y)
{
    float sx, sy;
    plotCentre(m, x, y, sx, sy);   // ticket 5850: the map's margin columns
    return Pt{sx, sy * kIsoY};
}

// Ticket 5169: whether band b is a city connection drawn in a look of its own (wider or two lanes, ticket 0807). Only then
// does a plot of it draw its branches off the connection plain (connectionEdges, pieceBand); at the defaults (stock's
// connection band, RoadConnectionLook / RailConnectionLook 0) every piece keeps the plot's band, as stock draws it.
bool connectionLookSplits(Band b, const LayoutOptions& o)
{
    if (b == kBandRoadTrade) return o.connectionWidth[0] != 1.0f || o.connectionLanes[0];
    if (b == kBandRailTrade) return o.connectionWidth[1] != 1.0f || o.connectionLanes[1];
    return false;
}

// Ticket 5169: the drawn edges of plot (x, y) to a plot in a connection band (road or railroad) or to a city (the DLL's
// connection set holds no city plot, CvCityConnections.cpp 586-600, so a connection's last edge always ends on one): the
// candidates for the edges along the connection (connectionEdges). 0 unless the plot itself is a connection drawn in a
// look of its own. Ticket 5840: less the edges no shortest way between two cities takes (Network::aside).
uint8_t connectionCandidates(const Ctx& c, int x, int y)
{
    if (!connectionLookSplits(static_cast<Band>(c.m.plots[static_cast<size_t>(y) * c.m.width + x].band), c.o)) return 0;
    const uint8_t e = static_cast<uint8_t>(edgesOf(c, x, y) & ~asideOf(c, x, y));
    uint8_t out = 0;
    for (int d = 0; d < kDirs; ++d) {
        int nx, ny;
        if (!(e & (1u << d)) || !neighbour(c.m, x, y, d, nx, ny)) continue;
        const PlotIn& q = c.m.plots[static_cast<size_t>(ny) * c.m.width + nx];
        // ticket 5192: a city only; a fort or citadel on the connection is in the set with its own band
        if (q.band == kBandRoadTrade || q.band == kBandRailTrade || q.city == kHubCity) out = static_cast<uint8_t>(out | (1u << d));
    }
    return out;
}

// Ticket 5354 (fork #58's follow-up, 2026-12-07): the connection band of the kind of a city plot's own band (a plain road
// city's spokes are roads, a plain railroad city's railroads), when that kind's connection look is on; else kBandNone.
Band cityLookBand(Band b, const LayoutOptions& o)
{
    const Band t = b == kBandRoad ? kBandRoadTrade : b == kBandRail ? kBandRailTrade : kBandNone;
    return (t != kBandNone && connectionLookSplits(t, o)) ? t : kBandNone;
}

uint8_t connectionEdges(const Ctx& c, int x, int y);

// Ticket 5354: the drawn edges of city plot (x, y) on which a city connection drawn in a look of its own arrives: the
// neighbour is a connection plot whose look is on and whose edge back to the city is along its connection
// (connectionEdges: a connection's last edge always is, the city ending it). The DLL's connection set holds no city plot
// (CvCityConnections.cpp 586-600) and the city plot's route state is the plain one (CvPlot::updateLayout), so stock draws
// the city's spokes in the plain band, as wide as its connection band: the connection runs on unbroken to the centre under
// the city's blocks. With a look of its own the plain spoke showed as a single-lane stub between the blocks; these spokes
// are drawn in the look of the city's kind instead (pieceBand), up to the centre as before. 0 for every other plot, and
// wherever the city's kind has no look on.
uint8_t cityConnectionEdges(const Ctx& c, int x, int y)
{
    const PlotIn& p = c.m.plots[static_cast<size_t>(y) * c.m.width + x];
    if (p.city != kHubCity || cityLookBand(static_cast<Band>(p.band), c.o) == kBandNone) return 0;
    const uint8_t e = edgesOf(c, x, y);
    uint8_t out = 0;
    for (int d = 0; d < kDirs; ++d) {
        int nx, ny;
        if (!(e & (1u << d)) || !neighbour(c.m, x, y, d, nx, ny)) continue;
        const PlotIn& q = c.m.plots[static_cast<size_t>(ny) * c.m.width + nx];
        if (q.band != kBandRoadTrade && q.band != kBandRailTrade) continue;   // connectionEdges is 0 where q's look is off
        if (connectionEdges(c, nx, ny) & (1u << ((d + 3) % 6))) out = static_cast<uint8_t>(out | (1u << d));
    }
    return out;
}

// The best pair among the edges `mask` of plot (x, y): the two directions farthest apart (3 = opposite), ties by a
// railroad on both neighbours, then by a fixed hash. -1, -1 with fewer than two.
void bestPairIn(const Ctx& c, int x, int y, uint8_t mask, int& d1, int& d2)
{
    d1 = d2 = -1;
    int bestSep = -1;
    uint32_t bestTie = 0;
    for (int a = 0; a < kDirs; ++a) {
        if (!(mask & (1u << a))) continue;
        for (int b = a + 1; b < kDirs; ++b) {
            if (!(mask & (1u << b))) continue;
            const int sep = (std::min)(b - a, 6 - (b - a));
            int ax, ay, bx, by;
            neighbour(c.m, x, y, a, ax, ay);
            neighbour(c.m, x, y, b, bx, by);
            const uint32_t rail = (isRail(static_cast<Band>(c.m.plots[static_cast<size_t>(ay) * c.m.width + ax].band)) ? 1u : 0u) +
                                  (isRail(static_cast<Band>(c.m.plots[static_cast<size_t>(by) * c.m.width + bx].band)) ? 1u : 0u);
            const uint32_t tie = (rail << 28) | (mix(static_cast<uint32_t>(y) * c.m.width + x, static_cast<uint32_t>(a * 8 + b), 0x7A1Bu) >> 4);
            if (sep > bestSep || (sep == bestSep && tie > bestTie)) {
                bestSep = sep;
                bestTie = tie;
                d1 = a;
                d2 = b;
            }
        }
    }
}

// Ticket 5244 (fork #58): whether plot (x, y), a connection plot with the candidates `cand` (connectionCandidates),
// carries the connection on along its edge d by itself: a hub (every edge a spoke), a plot with two or fewer candidates
// (the connection can only run through those), or d one of the pair its through-line follows (bestPairIn over the
// candidates). A plot whose look does not split (cand 0: the other kind's look is off) keeps every edge, as before.
bool keepsConnectionEdge(const Ctx& c, int x, int y, uint8_t cand, int d)
{
    if (bitCount(cand) <= 2 || c.m.plots[static_cast<size_t>(y) * c.m.width + x].city) return true;
    int p1, p2;
    bestPairIn(c, x, y, cand, p1, p2);
    return d == p1 || d == p2;
}

// The drawn edges of plot (x, y) that lead on along a city connection. Ticket 5169: the candidates (connectionCandidates).
// Ticket 5244 (fork #58): less the rungs. Every edge between two connection plots is a candidate, so where two connections
// run on neighbouring rows (and under all connections every edge between them is drawn) each rung between them was drawn
// in the connection's look. Now an edge is along the connection only where one of its two plots carries the connection on
// along it (keepsConnectionEdge) or it ends on a city: decided from both plots, so both halves of an edge agree. A
// hairpin's turn, a connection's branch (its next plot has two candidates) and a connection's end stay along it; a rung
// between two plots that both run on along their rows does not, and is drawn plain (pieceBand). Every connection plot keeps
// its own pair, so a connection is drawn as a whole.
uint8_t connectionEdges(const Ctx& c, int x, int y)
{
    const uint8_t cand = connectionCandidates(c, x, y);
    if (bitCount(cand) <= 2 || c.m.plots[static_cast<size_t>(y) * c.m.width + x].city) return cand;
    int p1, p2;
    bestPairIn(c, x, y, cand, p1, p2);
    uint8_t out = 0;
    for (int d = 0; d < kDirs; ++d) {
        if (!(cand & (1u << d))) continue;
        bool along = d == p1 || d == p2;
        int nx, ny;
        if (!along && neighbour(c.m, x, y, d, nx, ny)) {
            const PlotIn& q = c.m.plots[static_cast<size_t>(ny) * c.m.width + nx];
            along = q.city == kHubCity || keepsConnectionEdge(c, nx, ny, connectionCandidates(c, nx, ny), (d + 3) % 6);
        }
        if (along) out = static_cast<uint8_t>(out | (1u << d));
    }
    return out;
}

// The through pair of a plot with two or more drawn edges: the two directions farthest apart (3 = opposite), ties by a
// railroad on both neighbours, then by a fixed hash (bestPairIn). -1, -1 with fewer than two edges. Ticket 5169: on a
// connection plot drawn in a look of its own with two or more edges along the connection (connectionEdges), a pair of
// those edges first, so the through-line follows the connection and a branch off it is a spur (drawn plain, pieceBand);
// elsewhere as before.
void throughPair(const Ctx& c, int x, int y, int& d1, int& d2)
{
    d1 = d2 = -1;
    // a city is a hub: every edge a spoke to its centre, no road through it (a U-turn inside the city otherwise). Ticket
    // 5698 (fork #103): a fort or citadel on a connection drawn in a look of its own (connectionLookSplits of its band) is
    // drawn as any road plot (its through piece with the turn rounded, its other edges spurs); its spokes ended square at
    // its centre, and a connection's turn through it (the hub rank keeps both spokes, the ring rule drops the corner's own
    // edge) showed as two unjoined ends. A plain fort, and every fort at the defaults, stays a hub (5192's look).
    const PlotIn& p = c.m.plots[static_cast<size_t>(y) * c.m.width + x];
    if (p.city && !(p.city == kHubFort && connectionLookSplits(static_cast<Band>(p.band), c.o))) return;
    const uint8_t ce = connectionEdges(c, x, y);
    bestPairIn(c, x, y, bitCount(ce) >= 2 ? ce : edgesOf(c, x, y), d1, d2);
}

// The unit tangent of the road at plot (x, y) (whose pass point is P, its neighbours' pass points around the unwrapped
// centre C) leaving in direction d: along the through curve when d is in the through pair, else straight at the
// neighbour's pass point.
Pt tangentAt(const Ctx& c, int x, int y, Pt C, int d)
{
    const Pt P = passPoint(c, x, y, C);
    int d1, d2;
    throughPair(c, x, y, d1, d2);
    auto passOf = [&](int dd) {
        int nx, ny;
        neighbour(c.m, x, y, dd, nx, ny);
        return passPoint(c, nx, ny, C + Pt{kOffX[dd], kOffY[dd]});
    };
    if (d == d1 || d == d2) {
        const int other = d == d1 ? d2 : d1;
        return unit(passOf(d) - passOf(other));
    }
    return unit(passOf(d) - P);
}

// Points of the road between plot (x, y) and its neighbour in direction d, from the plot's pass point (s = 0) to the
// shared edge's middle (s = 0.5), `steps` + 1 points, appended to out in that order.
void halfEdge(const Ctx& c, int x, int y, Pt C, int d, int steps, std::vector<Pt>& out)
{
    int nx, ny;
    neighbour(c.m, x, y, d, nx, ny);
    const Pt Cq = C + Pt{kOffX[d], kOffY[d]};
    const Pt P0 = passPoint(c, x, y, C);
    const Pt P1 = passPoint(c, nx, ny, Cq);
    if (c.o.style == Style::Straight || c.o.style == Style::Line) {
        for (int i = 0; i <= steps; ++i) {
            const float s = 0.5f * static_cast<float>(i) / steps;
            out.push_back(P0 + (P1 - P0) * s);
        }
        return;
    }
    const float L = len(P1 - P0) * c.o.tension;
    const Pt M0 = tangentAt(c, x, y, C, d) * L;
    const Pt M1 = tangentAt(c, nx, ny, Cq, (d + 3) % 6) * (-L);
    for (int i = 0; i <= steps; ++i) {
        const float s = 0.5f * static_cast<float>(i) / steps;
        const float s2 = s * s, s3 = s2 * s;
        const float h00 = 2 * s3 - 3 * s2 + 1, h10 = s3 - 2 * s2 + s, h01 = -2 * s3 + 3 * s2, h11 = s3 - s2;
        out.push_back(P0 * h00 + M0 * h10 + P1 * h01 + M1 * h11);
    }
}

// A piece's centre line resampled every `step` along its length (the ends kept).
void resample(const std::vector<Pt>& in, float step, std::vector<Pt>& out, std::vector<float>& arc)
{
    out.clear();
    arc.clear();
    if (in.size() < 2) return;
    std::vector<float> acc(in.size(), 0.0f);
    for (size_t i = 1; i < in.size(); ++i) acc[i] = acc[i - 1] + len(in[i] - in[i - 1]);
    const float L = acc.back();
    if (L < 1e-3f) return;
    const int n = (std::max)(1, static_cast<int>(std::ceil(L / step)));
    size_t j = 0;
    for (int k = 0; k <= n; ++k) {
        const float s = L * static_cast<float>(k) / n;
        while (j + 1 < in.size() - 1 && acc[j + 1] < s) ++j;
        const float seg = acc[j + 1] - acc[j];
        const float t = seg > 1e-6f ? (s - acc[j]) / seg : 0.0f;
        out.push_back(in[j] + (in[j + 1] - in[j]) * (std::min)(1.0f, (std::max)(0.0f, t)));
        arc.push_back(s);
    }
}

struct Piece {
    std::vector<Pt> pts;   // iso
    uint8_t dirs = 0;      // ticket 5169: the edges (bit d = direction d) whose middle the piece ends on; 0: a stub or a ring
    Pt backCut{0.0f, 0.0f};   // ticket 5244: (0, 0) its back end (pts.back()) cut square; else that end's rows lie on the line
                              // through it in this direction (unit, iso): a spur ending in a two-lane through's near lane
    uint8_t bank = 0;      // ticket 5241: bit 0 its front end (pts[0]), bit 1 its back end, cut short at a river crossing
                           // (riverCuts): two lanes close into one track towards it (strip)
    uint8_t narrow = 0;    // ticket 5698: bit 0 its front end, bit 1 its back end, on an edge's middle where the neighbour's
                           // piece is one strip (laneSeams): two lanes close into one track of narrowHalf[side] towards it
    float narrowHalf[2] = {0.0f, 0.0f};
};

// Ticket 5169: the band piece `pc` of plot (x, y) is drawn in. A plot of a city connection drawn in a look of its own
// (connectionLookSplits) that has an edge along the connection (connectionEdges): a piece ending on such an edge keeps
// the connection band (the look's own rule for a connection ending: up to the edge's middle), a piece ending only on
// edges that leave the connection (a branch, a dead end, a through-line crossing a connection's end) is drawn in the
// plain band of its kind. Ticket 5354: a city's spoke on an edge where a connection drawn in a look of its own arrives
// (cityConnectionEdges) is drawn in the look of the city's kind, up to the centre. Every other plot and piece: the plot's
// band (as before; at the defaults always).
Band pieceBand(const Ctx& c, int x, int y, Band band, const Piece& pc)
{
    if (pc.dirs && (band == kBandRoad || band == kBandRail) && (pc.dirs & cityConnectionEdges(c, x, y)))
        return cityLookBand(band, c.o);
    if (!pc.dirs || !connectionLookSplits(band, c.o)) return band;
    const uint8_t ce = connectionEdges(c, x, y);
    if (!ce || (pc.dirs & ce)) return band;
    return band == kBandRoadTrade ? kBandRoad : kBandRail;
}

// The point `dist` along the polyline `line` from its vertex nearest `from`, walking the way that runs with `dir`.
Pt alongFrom(const std::vector<Pt>& line, Pt from, Pt dir, float dist)
{
    if (line.size() < 2) return from;
    size_t k = 0;
    float best = len(line[0] - from);
    for (size_t i = 1; i < line.size(); ++i)
        if (len(line[i] - from) < best) {
            best = len(line[i] - from);
            k = i;
        }
    const Pt fwd = line[(std::min)(k + 1, line.size() - 1)] - line[k > 0 ? k - 1 : 0];
    const int step = (fwd.x * dir.x + fwd.y * dir.y) >= 0 ? 1 : -1;
    float left = dist;
    for (long i = static_cast<long>(k); i + step >= 0 && i + step < static_cast<long>(line.size()); i += step) {
        const Pt a = line[static_cast<size_t>(i)], b = line[static_cast<size_t>(i + step)];
        const float l = len(b - a);
        if (l >= left && l > 1e-6f) return a + (b - a) * (left / l);
        left -= l;
    }
    return line[step > 0 ? line.size() - 1 : 0];
}

// Ticket 5236: the length of the polyline `line` from its vertex nearest `from` to its end, walking the way that runs with
// `dir` (as alongFrom walks).
float alongRoom(const std::vector<Pt>& line, Pt from, Pt dir)
{
    if (line.size() < 2) return 0.0f;
    size_t k = 0;
    float best = len(line[0] - from);
    for (size_t i = 1; i < line.size(); ++i)
        if (len(line[i] - from) < best) {
            best = len(line[i] - from);
            k = i;
        }
    const Pt fwd = line[(std::min)(k + 1, line.size() - 1)] - line[k > 0 ? k - 1 : 0];
    const int step = (fwd.x * dir.x + fwd.y * dir.y) >= 0 ? 1 : -1;
    float room = 0;
    for (long i = static_cast<long>(k); i + step >= 0 && i + step < static_cast<long>(line.size()); i += step)
        room += len(line[static_cast<size_t>(i + step)] - line[static_cast<size_t>(i)]);
    return room;
}

// n + 1 points from a to b (n points when skipFirst: a is already the piece's last point)
void appendLine(Piece& pc, Pt a, Pt b, int n, bool skipFirst)
{
    for (int i = skipFirst ? 1 : 0; i <= n; ++i) pc.pts.push_back(a + (b - a) * (static_cast<float>(i) / n));
}

const int kRingSteps = 48;   // a ring's points: every 7.5 degrees, so the six edge directions (k * 60) are among them
const float kRosetteLegShare = 0.6f;   // Junction::Rosette: a curve's legs at most this share of the half edge

Pt ringPoint(Pt P, float R, int k)
{
    const float a = static_cast<float>(k % kRingSteps) * (6.2831853f / kRingSteps);
    return Pt{P.x + R * std::cos(a), P.y + R * std::sin(a)};
}

// The pieces of a junction plot (Junction other than Through; ticket 4940): straight legs from the edges' middles, the
// centre by the treatment. P = the plot's pass point, mid[d] = the middle of edge d (as halfEdge ends it, the same point
// the neighbour's half ends on).
// Points per short curve: 16, or 32 in style Line with lineJitter (part 1b: the jitter adds to a curve's turn, the
// finer step keeps the turn per step within the unjittered layout's; 16 keeps lineJitter 0 byte for byte)
int curveSteps(const Ctx& c) { return (c.o.style == Style::Line && c.o.lineJitter > 0) ? 32 : 16; }

void junctionPieces(const Ctx& c, Pt P, uint8_t e, const Pt* mid, std::vector<Piece>& pieces)
{
    const int legSteps = 24;
    const int nCurve = curveSteps(c);
    switch (c.o.junction) {
    case Junction::Cross: {
        bool used[kDirs] = {false, false, false, false, false, false};
        for (int d = 0; d < 3; ++d) {
            const int o = d + 3;
            if (!(e & (1u << d)) || !(e & (1u << o))) continue;
            Piece pc;
            pc.dirs = static_cast<uint8_t>((1u << d) | (1u << o));
            // P itself a point of every line: they cross in it. A line bent at P (lineJitter moved the pass points) is
            // rounded through P: straight to A, a cubic Hermite A -> P -> B with P's tangent halfway between the legs,
            // then straight on, so the turn per step stays small and the lines still meet in P exactly (part 1b)
            const Pt u1 = unit(P - mid[d]), u2 = unit(mid[o] - P);
            const float cosT = (std::max)(-1.0f, (std::min)(1.0f, u1.x * u2.x + u1.y * u2.y));
            const float phi = std::acos(cosT);
            const float legs = (std::min)(len(P - mid[d]), len(mid[o] - P));
            const float t = phi > 1e-3f ? (std::min)(c.o.filletRadius * std::tan(phi / 2), 0.85f * legs) : 0.0f;
            if (t <= 0.5f) {
                appendLine(pc, mid[d], P, legSteps, false);
                appendLine(pc, P, mid[o], legSteps, true);
            } else {
                const Pt A = P - u1 * t, B = P + u2 * t, T = unit(u1 + u2);
                appendLine(pc, mid[d], A, 12, false);
                auto herm = [&](Pt p0, Pt m0, Pt p1, Pt m1) {
                    for (int k = 1; k <= nCurve / 2; ++k) {
                        const float s = static_cast<float>(k) / (nCurve / 2), s2 = s * s, s3 = s2 * s;
                        pc.pts.push_back(p0 * (2 * s3 - 3 * s2 + 1) + m0 * (s3 - 2 * s2 + s) + p1 * (-2 * s3 + 3 * s2) +
                                         m1 * (s3 - s2));
                    }
                };
                herm(A, u1 * t, P, T * t);   // ends exactly on P (s = 1)
                herm(P, T * t, B, u2 * t);
                appendLine(pc, B, mid[o], 12, true);
            }
            pieces.push_back(pc);
            used[d] = used[o] = true;
        }
        for (int d = 0; d < kDirs; ++d) {
            if (!(e & (1u << d)) || used[d]) continue;
            Piece pc;
            pc.dirs = static_cast<uint8_t>(1u << d);
            appendLine(pc, mid[d], P, legSteps, false);
            pieces.push_back(pc);
        }
        break;
    }
    case Junction::Ring: {
        // the spoke of edge d ends on ring point 8 d (direction d is d * 60 degrees in iso), the very point of the ring
        const float R = c.o.ringRadius;
        for (int d = 0; d < kDirs; ++d) {
            if (!(e & (1u << d))) continue;
            Piece pc;
            pc.dirs = static_cast<uint8_t>(1u << d);
            appendLine(pc, mid[d], ringPoint(P, R, d * (kRingSteps / kDirs)), legSteps, false);
            pieces.push_back(pc);
        }
        Piece ring;
        for (int k = 0; k <= kRingSteps; ++k) ring.pts.push_back(ringPoint(P, R, k));
        pieces.push_back(ring);
        break;
    }
    case Junction::Rosette: {
        int ds[kDirs], nd = 0;
        for (int d = 0; d < kDirs; ++d)
            if (e & (1u << d)) ds[nd++] = d;
        for (int i = 0; i < nd; ++i) {
            const Pt m1 = mid[ds[i]], m2 = mid[ds[(i + 1) % nd]];
            const Pt u1 = unit(P - m1), u2 = unit(m2 - P);
            const float cosT = (std::max)(-1.0f, (std::min)(1.0f, u1.x * u2.x + u1.y * u2.y));
            const float phi = std::acos(cosT);   // the deflection: 0 for opposite edges (a straight line through P)
            const float legs = (std::min)(len(P - m1), len(m2 - P));
            float t = phi > 1e-3f ? c.o.filletRadius * std::tan((std::min)(phi, 3.0f) / 2) : 0.0f;
            t = (std::min)(t, kRosetteLegShare * legs);
            Piece pc;
            pc.dirs = static_cast<uint8_t>((1u << ds[i]) | (1u << ds[(i + 1) % nd]));
            if (t <= 0) {
                appendLine(pc, m1, P, legSteps, false);
                appendLine(pc, P, m2, legSteps, true);
            } else {
                const Pt A = P - u1 * t, B = P + u2 * t;
                appendLine(pc, m1, A, 12, false);
                for (int k = 1; k < nCurve; ++k) {
                    const float s = static_cast<float>(k) / nCurve;
                    pc.pts.push_back(A * ((1 - s) * (1 - s)) + P * (2 * (1 - s) * s) + B * (s * s));
                }
                appendLine(pc, B, m2, 12, false);
            }
            pieces.push_back(pc);
        }
        break;
    }
    case Junction::Through: break;
    }
}

// ---- ticket 5236 (fork #54): a moved plot's pieces leave the edges' middles along the edges' lines ----
// The clearance rule moves a plot's pass point but not its edges' middles, so its legs reach each middle at a new angle
// while the neighbour's leg keeps the old one; strip() cuts each strip's end square to its own piece, so the two strips'
// ends turned against each other on the seam (a wedge at the outer edges, and two lanes jumping sideways). A moved plot's
// piece end on an edge's middle therefore runs a straight lead along the edge's line (the line halfEdge draws between the
// two unmoved pass points: where the neighbour's leg and the bridge placer's edgeCrossing run), then a cubic Hermite blend
// into the moved leg. The lead: the plot's drawn half width, at least subStep (the strip's first step lies on it, so the
// cut is exact); the blend kSeamBlendWidths x the half width, at least kSeamBlendMin.
const float kSeamBlendWidths = 3.0f;
const float kSeamBlendMin = 8.0f;
const int kSeamBlendSteps = 12;

// The piece's front end (pts[0], on an edge's middle): a straight lead of `lead` along `into` (unit, into the plot), a
// Hermite blend to the point `reach` along the original line (its direction there), then the original line on.
void seamLeadFront(std::vector<Pt>& pts, Pt into, float lead, float reach)
{
    if (pts.size() < 2 || reach <= lead + 1e-3f) return;
    float acc = 0;
    size_t j = 0;   // the segment holding the point `reach` along
    for (; j + 1 < pts.size(); ++j) {
        const float l = len(pts[j + 1] - pts[j]);
        if (acc + l >= reach && l > 1e-6f) break;
        acc += l;
    }
    if (j + 1 >= pts.size()) return;   // shorter than reach (the caller caps reach below the length)
    const float t = (reach - acc) / len(pts[j + 1] - pts[j]);
    const Pt Q = pts[j] + (pts[j + 1] - pts[j]) * t;
    const Pt tq = unit(pts[j + 1] - pts[j]);
    const Pt M = pts[0];
    const Pt K = M + into * lead;
    const float L = len(Q - K);
    std::vector<Pt> out;
    out.reserve(pts.size() + kSeamBlendSteps + 4);
    out.push_back(M);
    for (int i = 1; i <= 4; ++i) out.push_back(M + into * (lead * static_cast<float>(i) / 4));
    for (int i = 1; i < kSeamBlendSteps; ++i) {
        const float s = static_cast<float>(i) / kSeamBlendSteps, s2 = s * s, s3 = s2 * s;
        out.push_back(K * (2 * s3 - 3 * s2 + 1) + into * (L * (s3 - 2 * s2 + s)) + Q * (-2 * s3 + 3 * s2) + tq * (L * (s3 - s2)));
    }
    out.push_back(Q);
    for (size_t i = j + 1; i < pts.size(); ++i)
        if (len(pts[i] - out.back()) > 1e-4f) out.push_back(pts[i]);
    pts.swap(out);
}

// The edges' middles and lines of plot (x, y) (C its unwrapped centre): mid[d] where halfEdge ends edge d, into[d] the
// unit direction from there along the edge's line into the plot. Edges not in e: untouched.
void seamLines(const Ctx& c, int x, int y, Pt C, uint8_t e, Pt* mid, Pt* into)
{
    std::vector<Pt> a;
    for (int d = 0; d < kDirs; ++d) {
        if (!(e & (1u << d))) continue;
        a.clear();
        halfEdge(c, x, y, C, d, 24, a);
        mid[d] = a.back();
        into[d] = unit(a[a.size() - 2] - a.back());
    }
}

// Each end of piece pc (of a moved plot) on one of its edges' middles gets its lead (seamLeadFront). reach: lead + blend,
// at most 0.8 of the way from that end to the piece's point nearest the pass point P (so the blend stays on its own leg:
// a through-line's turn and the hub its branches end on are not touched) and at most 0.45 (two such ends) or 0.6 of the
// piece's length; the lead at most half the reach.
void seamLeads(Piece& pc, const Pt* mid, const Pt* into, Pt P, float hw, float subStep)
{
    if (pc.pts.size() < 2 || !pc.dirs) return;
    int endEdge[2] = {-1, -1};
    for (int side = 0; side < 2; ++side) {
        const Pt p = side ? pc.pts.back() : pc.pts.front();
        for (int d = 0; d < kDirs && endEdge[side] < 0; ++d)
            if ((pc.dirs & (1u << d)) && len(p - mid[d]) < 1e-3f) endEdge[side] = d;
    }
    if (endEdge[0] < 0 && endEdge[1] < 0) return;
    float total = 0, toP = 0, best = (std::numeric_limits<float>::max)();
    for (size_t i = 0; i < pc.pts.size(); ++i) {
        if (i) total += len(pc.pts[i] - pc.pts[i - 1]);
        if (len(pc.pts[i] - P) < best) {
            best = len(pc.pts[i] - P);
            toP = total;
        }
    }
    const float share = (endEdge[0] >= 0 && endEdge[1] >= 0) ? 0.45f : 0.6f;
    const float lead0 = (std::max)(subStep, hw);
    const float want = lead0 + (std::max)(kSeamBlendMin, kSeamBlendWidths * hw);
    for (int side = 0; side < 2; ++side) {
        if (endEdge[side] < 0) continue;
        const float room = side ? total - toP : toP;
        const float reach = (std::min)(want, (std::min)(0.8f * room, share * total));
        const float lead = (std::min)(lead0, 0.5f * reach);
        if (side) std::reverse(pc.pts.begin(), pc.pts.end());
        seamLeadFront(pc.pts, into[endEdge[side]], lead, reach);
        if (side) std::reverse(pc.pts.begin(), pc.pts.end());
    }
}

// Ticket 5241 (fork #57): the river crossings of plot (x, y) (C its unwrapped centre): every end of a piece on the middle of
// a drawn edge with a river (riverOn) is cut back by o.riverGap along the piece and marked in Piece::bank. Stock lays its
// route curve through the river bed under its bridge (extras.md X4c); the bed is about +-5 iso samples wide and the
// bridge's deck +-5.8 long, so at riverGap 5 the strip ends on the bank under the deck's end. A piece left shorter than
// one iso sample is dropped. No river edge, or riverGap 0: nothing changes.
void riverCuts(const Ctx& c, int x, int y, Pt C, uint8_t e, std::vector<Piece>& pieces)
{
    const float gap = c.o.riverGap;
    if (!(gap > 0)) return;
    uint8_t r = 0;
    for (int d = 0; d < kDirs; ++d)
        if ((e & (1u << d)) && riverOn(c.m, x, y, d)) r = static_cast<uint8_t>(r | (1u << d));
    if (!r) return;
    Pt mid[kDirs];
    std::vector<Pt> a;
    for (int d = 0; d < kDirs; ++d) {
        if (!(r & (1u << d))) continue;
        a.clear();
        halfEdge(c, x, y, C, d, 24, a);   // the point every piece on edge d ends on (piecesOf's steps)
        mid[d] = a.back();
    }
    // the part of pts from arc length s0 to s1, ends interpolated
    auto cutTo = [](const std::vector<Pt>& in, float s0, float s1, std::vector<Pt>& out) {
        out.clear();
        float acc = 0;
        for (size_t i = 1; i < in.size(); ++i) {
            const float l = len(in[i] - in[i - 1]);
            const float lo = acc, hi = acc + l;
            acc = hi;
            if (l < 1e-6f || hi < s0 || lo > s1) continue;
            const float ta = (std::max)(0.0f, (s0 - lo) / l), tb = (std::min)(1.0f, (s1 - lo) / l);
            const Pt pa = in[i - 1] + (in[i] - in[i - 1]) * ta, pb = in[i - 1] + (in[i] - in[i - 1]) * tb;
            if (out.empty() || len(out.back() - pa) > 1e-4f) out.push_back(pa);
            if (len(out.back() - pb) > 1e-4f) out.push_back(pb);
        }
    };
    std::vector<Piece> kept;
    std::vector<Pt> part;
    for (Piece& pc : pieces) {
        if (pc.pts.size() < 2 || !(pc.dirs & r)) {
            kept.push_back(pc);
            continue;
        }
        uint8_t ends = 0;
        for (int side = 0; side < 2; ++side) {
            const Pt p = side ? pc.pts.back() : pc.pts.front();
            for (int d = 0; d < kDirs; ++d)
                if ((pc.dirs & r & (1u << d)) && len(p - mid[d]) < 1e-3f) ends = static_cast<uint8_t>(ends | (1u << side));
        }
        if (!ends) {
            kept.push_back(pc);
            continue;
        }
        float total = 0;
        for (size_t i = 1; i < pc.pts.size(); ++i) total += len(pc.pts[i] - pc.pts[i - 1]);
        const float s0 = (ends & 1) ? gap : 0.0f, s1 = (ends & 2) ? total - gap : total;
        if (s1 - s0 < 1.0f) continue;   // nothing left worth a strip
        cutTo(pc.pts, s0, s1, part);
        if (part.size() < 2) continue;
        pc.pts.swap(part);
        pc.bank = static_cast<uint8_t>(pc.bank | ends);
        kept.push_back(pc);
    }
    pieces.swap(kept);
}

// ---- ticket 5244 (fork #58): a spur meeting a two-lane through-line ends in the through's near lane ----
// A spur (a branch, a rung, a crossing road) ran to the hub on its through-line's centre line, or merged into it. With one
// strip that end lies inside the through's strip. With two lanes (kLaneCentre, kLaneHalf) the centre line is the gap
// between them, so the spur's end showed in the gap and its lanes ran over the near lane (and a merge's far lane over the
// gap onto the far lane): "they draw over each other and end too late, so they stick out". Now such a spur meets the
// through-line straight (no merge) and stops where its centre line comes within the near lane's centre line, its end cut
// along the through-line there (Piece::backCut), so every vertex of it stays on its own side, out of the gap.

// The distance of q from the polyline `line`, and the unit direction of the segment it is nearest.
float nearestOn(const std::vector<Pt>& line, Pt q, Pt& dir)
{
    float best = (std::numeric_limits<float>::max)();
    dir = Pt{1.0f, 0.0f};
    for (size_t i = 0; i + 1 < line.size(); ++i) {
        const Pt a = line[i], ab = line[i + 1] - a;
        const float l2 = ab.x * ab.x + ab.y * ab.y;
        if (l2 < 1e-10f) continue;
        const float t = (std::max)(0.0f, (std::min)(1.0f, ((q.x - a.x) * ab.x + (q.y - a.y) * ab.y) / l2));
        const float d = len(q - (a + ab * t));
        if (d < best) {
            best = d;
            dir = unit(ab);
        }
    }
    return best;
}

// The spur pc (its front on an edge's middle, its back end at the junction) cut at the first point, walking from its
// front, that lies `off` from the through-line `through`, that end's cut along the through-line there (backCut).
// Unchanged when no point of it comes that near or the cut would leave less than half an iso sample.
void nearLaneEnd(Piece& pc, const std::vector<Pt>& through, float off)
{
    if (pc.pts.size() < 2 || through.size() < 2) return;
    Pt dir;
    if (nearestOn(through, pc.pts[0], dir) < off) return;
    size_t i = 1;
    while (i < pc.pts.size() && nearestOn(through, pc.pts[i], dir) >= off) ++i;
    if (i == pc.pts.size()) return;
    Pt a = pc.pts[i - 1], b = pc.pts[i];   // the crossing lies between them: bisection (the distance is not linear)
    for (int k = 0; k < 24; ++k) {
        const Pt mid = (a + b) * 0.5f;
        if (nearestOn(through, mid, dir) >= off) a = mid;
        else b = mid;
    }
    if (len(a - pc.pts[0]) < 0.5f) return;
    nearestOn(through, a, dir);
    pc.pts.resize(i);
    if (len(pc.pts.back() - a) > 1e-4f) pc.pts.push_back(a);
    else pc.pts.back() = a;
    if (pc.pts.size() >= 2) pc.backCut = dir;
}

// ---- ticket 5244 (fork #58's follow-up): a connection road runs on to the river its connection goes on by ----
// The DLL's connection search also goes by river (CvCityConnections, bUseRivers), and only route plots are drawn, so such a
// connection's last route plot is a dead end next to the river and its road stopped at the plot's centre, "in the middle
// of nowhere". Under a connection look, that dead end now runs on through its pass point to the river edge most nearly
// ahead and stops riverGap short of the edge's middle, on the bank, where 5241's crossings stop.

// Ticket 5763 (fork #103): also where the plot has another route neighbour next to the one its road comes from (two plots
// side by side at the same river: goesOnByRiver); until then one such neighbour kept the end at the plot's centre.
//
// The river edge the road of plot (x, y) runs on to, or -1: a plot of a connection drawn in a look of its own, not a hub,
// whose connection goes on by river (goesOnByRiver: no way through it over land, a river on an edge to a plot without a
// route); of several such edges the one most nearly straight ahead of its drawn edges (they lie side by side), the
// first for a plot with none.
int riverDeadEnd(const Ctx& c, int x, int y, Pt C, Pt P)
{
    const PlotIn& p = c.m.plots[static_cast<size_t>(y) * c.m.width + x];
    if (!connectionLookSplits(static_cast<Band>(p.band), c.o) || !goesOnByRiver(c.m, x, y)) return -1;
    const uint8_t e = edgesOf(c, x, y);
    std::vector<Pt> a;
    Pt in{0.0f, 0.0f};
    for (int d = 0; d < kDirs; ++d) {
        if (!(e & (1u << d))) continue;
        a.clear();
        halfEdge(c, x, y, C, d, 24, a);
        in = in + unit(P - a.back());
    }
    int best = -1;
    float bestDot = 0.0f;
    for (int d = 0; d < kDirs; ++d) {
        int nx, ny;
        if (!waterwayOn(c.m, x, y, d) || !neighbour(c.m, x, y, d, nx, ny) || isRoute(c.m, nx, ny)) continue;   // 5851
        a.clear();
        halfEdge(c, x, y, C, d, 24, a);
        const Pt u = unit(a.back() - P);
        const float dot = in.x * u.x + in.y * u.y;
        if (best < 0 || dot > bestDot + 1e-4f) {
            bestDot = dot;
            best = d;
        }
    }
    return best;
}

// Straight legs m1 -> P -> m2 with the turn at P rounded (the through piece's rule in styles Straight and Line: a
// quadratic arc with its corner at P, filletRadius shrunk where the legs are short), appended to pc.
void roundedLegs(Piece& pc, Pt m1, Pt P, Pt m2, float fillet, int nCurve)
{
    const Pt u1 = unit(P - m1), u2 = unit(m2 - P);
    const float cosT = (std::max)(-1.0f, (std::min)(1.0f, u1.x * u2.x + u1.y * u2.y));
    const float phi = std::acos(cosT);
    const float legs = (std::min)(len(P - m1), len(m2 - P));
    float t = phi > 1e-3f ? fillet * std::tan(phi / 2) : 0.0f;
    t = (std::min)(t, 0.85f * legs);
    const Pt A = P - u1 * t, B = P + u2 * t;
    const int na = 12;
    for (int i = 0; i <= na; ++i) pc.pts.push_back(m1 + (A - m1) * (static_cast<float>(i) / na));
    if (t > 0) {
        for (int i = 1; i < nCurve; ++i) {
            const float s = static_cast<float>(i) / nCurve;
            pc.pts.push_back(A * ((1 - s) * (1 - s)) + P * (2 * (1 - s) * s) + B * (s * s));
        }
    }
    for (int i = 0; i <= na; ++i) pc.pts.push_back(B + (m2 - B) * (static_cast<float>(i) / na));
}

// The pieces of plot (x, y). C = its unwrapped centre (iso). shift (ticket 4936, the clearance rule): the plot's own pass
// point (and a stub's centre) moved by it; the edges' middles stay (halfEdge reads the unmoved pass points), so the
// neighbours' pieces do not change. (0, 0): exactly the layout without the rule. Ticket 5236: a moved plot's pieces leave
// the edges' middles along the edges' lines (seamLeads), so its strips meet the neighbours' square on the seam.
void piecesOf(const Ctx& c, int x, int y, std::vector<Piece>& pieces, Pt shift = Pt{0.0f, 0.0f})
{
    pieces.clear();
    const int nCurve = curveSteps(c);
    const bool moved = shift.x != 0.0f || shift.y != 0.0f;
    const Pt C = isoCentre(c.m, x, y);
    const Pt P = moved ? passPoint(c, x, y, C) + shift : passPoint(c, x, y, C);
    const uint8_t e = edgesOf(c, x, y);
    const int steps = 24;
    std::vector<Pt> a, b;
    // tickets 5244 and 5763 (forks #58, #103): the river edge this plot's connection goes on by (riverDeadEnd), or -1
    const int riverTo = (c.o.style == Style::Straight || c.o.style == Style::Line) ? riverDeadEnd(c, x, y, C, P) : -1;
    Pt bank = P;   // riverGap short of that edge's middle, on the line from the pass point
    if (riverTo >= 0) {
        halfEdge(c, x, y, C, riverTo, steps, b);
        bank = P + unit(b.back() - P) * (std::max)(0.5f, len(b.back() - P) - c.o.riverGap);
    }
    if (!e && riverTo >= 0) {   // ticket 5763: no road joins it: the stub lies towards the river and runs on to it
        const Pt from = P - unit(bank - P) * (0.5f * c.o.stubLength);
        Piece pc;
        for (int i = 0; i <= steps; ++i) pc.pts.push_back(from + (bank - from) * (static_cast<float>(i) / steps));
        pieces.push_back(pc);
        return;
    }
    if (!e) {   // a stub through the centre along one of the three axes (fixed per plot)
        const int axis = static_cast<int>(mix(static_cast<uint32_t>(y) * c.m.width + x, 3u, 0x5707u) % 3u);
        const Pt dir = unit(Pt{kOffX[axis], kOffY[axis]});
        const Pt S = moved ? C + shift : C;
        Piece pc;
        // centred on the plot's centre, not the (jittered) pass point: its ends stay stubLength / 2 from the centre
        for (int i = 0; i <= 8; ++i) pc.pts.push_back(S + dir * (c.o.stubLength * (static_cast<float>(i) / 8 - 0.5f)));
        pieces.push_back(pc);
        return;
    }
    // ticket 5236: a moved plot's edges' middles and lines, for its pieces' leads (seamLeads)
    Pt seamMid[kDirs], seamInto[kDirs];
    const float seamHw =
        moved ? drawnHalfWidth(static_cast<Band>(c.m.plots[static_cast<size_t>(y) * c.m.width + x].band), c.o) : 0.0f;
    if (moved) seamLines(c, x, y, C, e, seamMid, seamInto);
    auto leads = [&](Piece& pc) {
        if (moved) seamLeads(pc, seamMid, seamInto, P, seamHw, c.o.subStep);
    };
    // a junction plot (ticket 4940): its centre by the treatment asked for; a city stays a hub
    int links = 0;
    for (int d = 0; d < kDirs; ++d) links += (e >> d) & 1;
    if (c.o.junction != Junction::Through && links >= c.o.junctionMin &&
        !c.m.plots[static_cast<size_t>(y) * c.m.width + x].city) {
        Pt mid[kDirs];
        for (int d = 0; d < kDirs; ++d) {
            mid[d] = P;
            if (!(e & (1u << d))) continue;
            a.clear();
            halfEdge(c, x, y, C, d, steps, a);
            mid[d] = a.back();
        }
        junctionPieces(c, P, e, mid, pieces);
        for (Piece& pc : pieces) leads(pc);
        riverCuts(c, x, y, C, e, pieces);   // ticket 5241
        return;
    }
    int d1, d2;
    throughPair(c, x, y, d1, d2);
    Pt hub = P;   // where spurs and dead ends stop
    Pt hubDir{0, 0};   // style Line: the through-line's direction at the hub (0, 0: no through piece)
    const bool lineStyle = c.o.style == Style::Line;
    if (d1 >= 0) {
        // through: the middle of edge d1 -> the pass point -> the middle of edge d2
        a.clear();
        b.clear();
        halfEdge(c, x, y, C, d1, steps, a);
        halfEdge(c, x, y, C, d2, steps, b);
        Piece pc;
        pc.dirs = static_cast<uint8_t>((1u << d1) | (1u << d2));
        if (c.o.style == Style::Straight || lineStyle) {
            // straight legs with the turn rounded: a quadratic arc from A to B with its corner at the pass point
            const Pt m1 = a.back(), m2 = b.back();
            const Pt u1 = unit(P - m1), u2 = unit(m2 - P);
            const float cosT = (std::max)(-1.0f, (std::min)(1.0f, u1.x * u2.x + u1.y * u2.y));
            const float phi = std::acos(cosT);   // deflection
            const float legs = (std::min)(len(P - m1), len(m2 - P));
            float t = phi > 1e-3f ? c.o.filletRadius * std::tan(phi / 2) : 0.0f;
            t = (std::min)(t, 0.85f * legs);
            const Pt A = P - u1 * t, B = P + u2 * t;
            // a junction's spurs end on the arc's middle, not at the corner it cuts off
            hub = A * 0.25f + P * 0.5f + B * 0.25f;
            hubDir = t > 0 ? unit(B - A) : u2;
            const int na = 12;
            for (int i = 0; i <= na; ++i) pc.pts.push_back(m1 + (A - m1) * (static_cast<float>(i) / na));
            if (t > 0) {
                for (int i = 1; i < nCurve; ++i) {
                    const float s = static_cast<float>(i) / nCurve;
                    pc.pts.push_back(A * ((1 - s) * (1 - s)) + P * (2 * (1 - s) * s) + B * (s * s));
                }
            }
            for (int i = 0; i <= na; ++i) pc.pts.push_back(B + (m2 - B) * (static_cast<float>(i) / na));
        } else {
            for (size_t i = a.size(); i-- > 0;) pc.pts.push_back(a[i]);
            for (size_t i = 1; i < b.size(); ++i) pc.pts.push_back(b[i]);
        }
        leads(pc);   // before the branches read the through-line (alongFrom)
        pieces.push_back(pc);
    }
    // ticket 5244: a through-line drawn with two lanes (styles Straight and Line, whose spurs end straight): its spurs end
    // in its near lane, laneOff from its centre line (nearLaneEnd), and none merges into it
    float laneOff = 0.0f;
    if (d1 >= 0 && (c.o.style == Style::Straight || lineStyle)) {
        const Band tb = pieceBand(c, x, y, static_cast<Band>(c.m.plots[static_cast<size_t>(y) * c.m.width + x].band), pieces[0]);
        if (drawnLanes(tb, c.o)) laneOff = drawnLaneCentre(tb, c.o) * drawnHalfWidth(tb, c.o);   // 5853: the look's centre
    }
    for (int d = 0; d < kDirs; ++d) {
        if (!(e & (1u << d)) || d == d1 || d == d2) continue;
        // a spur (a junction's other edges, a city's spokes) or a dead end: from the edge's middle to the pass point
        // (style (a): to the hub on the through piece's arc), where it stops
        a.clear();
        halfEdge(c, x, y, C, d, steps, a);
        Piece pc;
        pc.dirs = static_cast<uint8_t>(1u << d);
        if (riverTo >= 0 && d1 < 0) {   // the only edge: on through the pass point to the river's bank (ticket 5244)
            roundedLegs(pc, a.back(), P, bank, c.o.filletRadius, nCurve);
            leads(pc);
            pieces.push_back(pc);
            continue;
        }
        if (lineStyle) {
            const Pt m = a.back();
            const Pt u = unit(hub - m);   // heading into the plot
            const float room = len(hub - m);
            // the end of the straight and a short curve: into the through-line (a branch merging), or, for a run cut
            // short inside a cluster (one edge, a route neighbour left out by the ring rule), a hook that ends inside
            // the plot, so no straight run stops abruptly
            Pt endDir{0, 0};
            float legs = 0, endScale = 1.0f;
            if (hubDir.x != 0 || hubDir.y != 0) {
                // a branch merges only when it is the only one on its side of the through-line: two branches on one
                // side merging in opposite directions would cross, so they meet the line straight
                int sameSide = 0;
                const float mySide = hubDir.x * (m.y - hub.y) - hubDir.y * (m.x - hub.x);
                for (int dd = 0; dd < kDirs; ++dd) {
                    if (!(e & (1u << dd)) || dd == d1 || dd == d2) continue;
                    const Pt md = C + Pt{kOffX[dd], kOffY[dd]} * 0.5f;
                    const float side = hubDir.x * (md.y - hub.y) - hubDir.y * (md.x - hub.x);
                    if ((side > 0) == (mySide > 0)) ++sameSide;
                }
                // and only into a straight through-line (a bent one turns away from the merge's tangent and is crossed)
                const bool straightThrough = (std::min)(std::abs(d2 - d1), 6 - std::abs(d2 - d1)) == 3;
                if (c.o.mergeLength > 0 && sameSide == 1 && straightThrough && laneOff == 0.0f) {
                    endDir = (u.x * hubDir.x + u.y * hubDir.y) >= 0 ? hubDir : hubDir * -1.0f;
                    legs = c.o.mergeLength;
                }
            } else if (c.o.leafCurve > 0 && !c.m.plots[static_cast<size_t>(y) * c.m.width + x].city) {
                // the left-out route neighbour most nearly ahead decides the side of the hook
                int best = -1;
                float bestDot = -2;
                for (int dd = 0; dd < kDirs; ++dd) {
                    int nx, ny;
                    if (e & (1u << dd)) continue;
                    if (!neighbour(c.m, x, y, dd, nx, ny) || c.m.plots[static_cast<size_t>(ny) * c.m.width + nx].band == kBandNone)
                        continue;
                    const Pt v = unit(Pt{kOffX[dd], kOffY[dd]});
                    const float dot = u.x * v.x + u.y * v.y;
                    if (dot > bestDot) {
                        bestDot = dot;
                        best = dd;
                    }
                }
                if (best >= 0) {
                    // turn by 60 degrees towards that neighbour's side (straight ahead: to the left)
                    const Pt v = unit(Pt{kOffX[best], kOffY[best]});
                    const float side = (u.x * v.y - u.y * v.x) >= 0 ? 1.0f : -1.0f;
                    const float cs = 0.5f, sn = 0.8660254f * side;
                    endDir = Pt{u.x * cs - u.y * sn, u.x * sn + u.y * cs};
                    legs = c.o.leafCurve;
                    endScale = 0.6f;
                }
            }
            legs = (std::min)(legs, 0.85f * room);
            if (legs > 0.5f) {
                const Pt A = hub - u * legs;
                Pt J = hub + endDir * (legs * endScale);
                // a branch merging into a through-line that lineJitter bent (part 1b): its end on the line itself, the
                // same distance along it, not on the hub's tangent, which leaves the line where it bends
                // (ticket 4936: so does a pass point the clearance rule moved)
                if ((c.o.lineJitter > 0 || moved) && d1 >= 0 && !pieces.empty() && (hubDir.x != 0 || hubDir.y != 0)) {
                    float along = legs * endScale;
                    // ticket 5236: a moved hub can lie so near an edge that the merge would run off the line's end onto
                    // the seam (and over the neighbour's strip there): it ends at most halfway to the line's end
                    if (moved) along = (std::min)(along, 0.5f * alongRoom(pieces[0].pts, hub, endDir));
                    J = alongFrom(pieces[0].pts, hub, endDir, along);
                }
                for (int i = 0; i <= 12; ++i) pc.pts.push_back(m + (A - m) * (static_cast<float>(i) / 12));
                for (int i = 1; i <= nCurve; ++i) {
                    const float s = static_cast<float>(i) / nCurve;
                    pc.pts.push_back(A * ((1 - s) * (1 - s)) + hub * (2 * (1 - s) * s) + J * (s * s));
                }
            } else {
                for (int i = 0; i <= steps; ++i) pc.pts.push_back(m + (hub - m) * (static_cast<float>(i) / steps));
            }
        } else if (c.o.style == Style::Straight) {
            const Pt m = a.back();
            for (int i = 0; i <= steps; ++i) pc.pts.push_back(m + (hub - m) * (static_cast<float>(i) / steps));
        } else {
            for (size_t i = a.size(); i-- > 0;) pc.pts.push_back(a[i]);
        }
        leads(pc);
        if (laneOff > 0.0f) nearLaneEnd(pc, pieces[0].pts, laneOff);   // ticket 5244
        pieces.push_back(pc);
    }
    if (riverTo >= 0 && d1 >= 0) {   // ticket 5763: two edges side by side: a spur from the bank to the line joining them
        Piece pc;
        for (int i = 0; i <= steps; ++i) pc.pts.push_back(bank + (hub - bank) * (static_cast<float>(i) / steps));
        if (laneOff > 0.0f) nearLaneEnd(pc, pieces[0].pts, laneOff);
        pieces.push_back(pc);
    }
    // a city: every piece ends cityStop from the centre (the ring); not a fort or citadel (ticket 5192: no blocks to ring)
    if (c.o.cityStop > 0 && c.m.plots[static_cast<size_t>(y) * c.m.width + x].city == kHubCity) {
        std::vector<Piece> cut;
        for (const Piece& pc : pieces) {
            Piece cur;
            cur.dirs = pc.dirs;   // ticket 5169: each part keeps its piece's edges
            for (const Pt& p : pc.pts) {
                if (len(p - P) >= c.o.cityStop) cur.pts.push_back(p);
                else if (cur.pts.size() >= 2) {
                    cut.push_back(cur);
                    cur.pts.clear();
                } else {
                    cur.pts.clear();
                }
            }
            if (cur.pts.size() >= 2) cut.push_back(cur);
        }
        pieces.swap(cut);
    }
    riverCuts(c, x, y, C, e, pieces);   // ticket 5241: no strip through a river bed
}

// Ticket 5169: the band plot (x, y)'s piece on edge d is drawn in (pieceBand of the piece ending on that edge's middle;
// a connection piece if more than one does). The plot's band wherever the connection look draws every piece alike.
Band edgeBand(const Ctx& c, int x, int y, int d)
{
    const Band band = static_cast<Band>(c.m.plots[static_cast<size_t>(y) * c.m.width + x].band);
    // ticket 5354: a city's spoke where a connection drawn in a look of its own arrives (a hub: one spoke per edge)
    if ((band == kBandRoad || band == kBandRail) && (cityConnectionEdges(c, x, y) & (1u << d))) return cityLookBand(band, c.o);
    const uint8_t ce = connectionEdges(c, x, y);
    if (!ce || (ce & (1u << d))) return band;
    std::vector<Piece> pieces;
    piecesOf(c, x, y, pieces);
    Band out = band;
    bool seen = false;
    for (const Piece& pc : pieces) {
        if (!(pc.dirs & (1u << d))) continue;
        const Band pb = pieceBand(c, x, y, band, pc);
        if (!seen || pb == band) out = pb;
        seen = true;
    }
    return out;
}

// Ticket 5698 (fork #103): a piece of plot (x, y) drawn with two lanes (its band `band`, pieceBand) that ends on the middle
// of a drawn edge whose neighbour draws its half of that edge as one strip (edgeBand: a plain road, a connection across
// land nobody owns, X3.16, a pillaged route, a city spoke whose kind has no look on, the other kind's connection without
// lanes) is marked to close its lanes towards that end (Piece::narrow, strip), as at a river bank (5241), widening to the
// neighbour's drawn half width. Before, the two lanes ended square on the seam beside the one-lane road ("just ends").
// Pieces without lanes, and seams where both halves have lanes, are left as they are.
void laneSeams(const Ctx& c, int x, int y, Band band, Piece& pc)
{
    if (!pc.dirs || pc.pts.size() < 2 || !drawnLanes(band, c.o)) return;
    const Pt C = isoCentre(c.m, x, y);
    std::vector<Pt> a;
    for (int d = 0; d < kDirs; ++d) {
        int nx, ny;
        if (!(pc.dirs & (1u << d)) || !neighbour(c.m, x, y, d, nx, ny)) continue;
        a.clear();
        halfEdge(c, x, y, C, d, 24, a);   // the point every piece on edge d ends on (piecesOf's steps)
        const Pt mid = a.back();
        uint8_t ends = 0;
        for (int side = 0; side < 2; ++side)
            if (len((side ? pc.pts.back() : pc.pts.front()) - mid) < 1e-3f) ends = static_cast<uint8_t>(ends | (1u << side));
        if (!ends) continue;
        const Band nb = edgeBand(c, nx, ny, (d + 3) % 6);
        if (drawnLanes(nb, c.o)) continue;
        for (int side = 0; side < 2; ++side) {
            if (!(ends & (1u << side))) continue;
            pc.narrow = static_cast<uint8_t>(pc.narrow | (1u << side));
            pc.narrowHalf[side] = drawnHalfWidth(nb, c.o);
        }
    }
}

// ---- ticket 4936: the clearance rule (RoadClearance) ----

// One footprint as the rule sees it: its points (iso, counter-clockwise) moved into the plot's unwrapped frame, its box.
struct Hull {
    std::vector<Pt> p;
    float x0, y0, x1, y1;
    uint8_t kind;   // HullKind
};

float distPointSeg(Pt p, Pt a, Pt b)
{
    const Pt ab = b - a;
    const float l2 = ab.x * ab.x + ab.y * ab.y;
    float t = l2 > 0 ? ((p.x - a.x) * ab.x + (p.y - a.y) * ab.y) / l2 : 0.0f;
    t = (std::max)(0.0f, (std::min)(1.0f, t));
    return len(p - (a + ab * t));
}

// The signed distance from p to a convex counter-clockwise polygon: the distance to its boundary, negative inside.
float signedDist(const Hull& h, Pt p)
{
    bool inside = true;
    float best = (std::numeric_limits<float>::max)();
    const size_t n = h.p.size();
    for (size_t i = 0; i < n; ++i) {
        const Pt a = h.p[i], b = h.p[(i + 1) % n];
        if ((b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x) < 0) inside = false;
        best = (std::min)(best, distPointSeg(p, a, b));
    }
    return inside ? -best : best;
}

bool segsCross(Pt a, Pt b, Pt c, Pt d)
{
    auto cr = [](Pt o, Pt p, Pt q) { return (p.x - o.x) * (q.y - o.y) - (p.y - o.y) * (q.x - o.x); };
    const float d1 = cr(c, d, a), d2 = cr(c, d, b), d3 = cr(a, b, c), d4 = cr(a, b, d);
    return ((d1 > 0) != (d2 > 0)) && ((d3 > 0) != (d4 > 0));
}

// The signed distance between a segment and a convex polygon: the deeper end's when an end is inside, 0 when it crosses
// the polygon, else the least distance between them.
float segDist(const Hull& h, Pt a, Pt b)
{
    const float sa = signedDist(h, a), sb = signedDist(h, b);
    if (sa < 0 || sb < 0) return (std::min)(sa, sb);
    const size_t n = h.p.size();
    float d = (std::min)(sa, sb);
    for (size_t i = 0; i < n; ++i) {
        if (segsCross(a, b, h.p[i], h.p[(i + 1) % n])) return 0.0f;
        d = (std::min)(d, distPointSeg(h.p[i], a, b));
    }
    return d;
}

// How far the pieces' strips (centre line + w either side) reach into the hulls: per hull the deepest reach
// (w - distance, when positive), summed per kind: model (kHullModel) and city (kHullCity). 0: clear of every hull of that
// kind. slack: the least distance - w over the model hulls (> 0 when clear of them). Past `bound` (model + city) the sum
// stops early (the caller has a better one; the result is then only known to be above it). depth: per hull its reach (0
// when clear; 0 too for the hulls after an early stop).
void clearanceCost(const std::vector<Piece>& pieces, const std::vector<Hull>& hulls, float w, float& model, float& city,
                   float* slack, float bound = (std::numeric_limits<float>::max)(), std::vector<float>* depth = nullptr)
{
    model = city = 0;
    if (depth) depth->assign(hulls.size(), 0.0f);
    size_t hi = 0;
    float least = (std::numeric_limits<float>::max)();
    for (const Hull& h : hulls) {
        if (model + city > bound) break;
        float worst = -(std::numeric_limits<float>::max)();
        for (const Piece& pc : pieces) {
            for (size_t i = 0; i + 1 < pc.pts.size(); ++i) {
                const Pt a = pc.pts[i], b = pc.pts[i + 1];
                // far from the hull's box: the distance is at least the box's
                if ((std::min)(a.x, b.x) > h.x1 + w || (std::max)(a.x, b.x) < h.x0 - w || (std::min)(a.y, b.y) > h.y1 + w ||
                    (std::max)(a.y, b.y) < h.y0 - w) {
                    worst = (std::max)(worst, -w);
                    continue;
                }
                worst = (std::max)(worst, w - segDist(h, a, b));
            }
        }
        if (worst > 0) (h.kind == kHullCity ? city : model) += worst;
        if (h.kind != kHullCity) least = (std::min)(least, -worst);
        if (depth && worst > 0) (*depth)[hi] = worst;
        ++hi;
    }
    if (slack) *slack = least;
}

// The hulls that bear on plot (x, y): its own and the neighbours' that reach within `reach` of its centre, in the plot's
// unwrapped frame (around isoCentre(x, y)).
void hullsNear(const Ctx& c, const Clearance& cl, int x, int y, float reach, std::vector<Hull>& out)
{
    out.clear();
    const Pt C = isoCentre(c.m, x, y);
    auto take = [&](int px, int py, Pt delta) {
        uint32_t h0, h1;
        if (!cl.hullsOf(static_cast<uint32_t>(py) * c.m.width + static_cast<uint32_t>(px), h0, h1)) return;
        for (uint32_t h = h0; h < h1; ++h) {
            Hull hl;
            hl.kind = h < cl.hullKind.size() ? cl.hullKind[h] : static_cast<uint8_t>(kHullModel);
            hl.x0 = hl.y0 = (std::numeric_limits<float>::max)();
            hl.x1 = hl.y1 = -(std::numeric_limits<float>::max)();
            for (uint32_t k = cl.hullStart[h]; k < cl.hullStart[h + 1]; ++k) {
                const Pt q{cl.points[2 * k] + delta.x, cl.points[2 * k + 1] + delta.y};
                hl.p.push_back(q);
                hl.x0 = (std::min)(hl.x0, q.x);
                hl.y0 = (std::min)(hl.y0, q.y);
                hl.x1 = (std::max)(hl.x1, q.x);
                hl.y1 = (std::max)(hl.y1, q.y);
            }
            if (hl.x0 > C.x + reach || hl.x1 < C.x - reach || hl.y0 > C.y + reach || hl.y1 < C.y - reach) continue;
            out.push_back(std::move(hl));
        }
    };
    take(x, y, Pt{0.0f, 0.0f});
    for (int d = 0; d < kDirs; ++d) {
        int nx, ny;
        if (!neighbour(c.m, x, y, d, nx, ny)) continue;
        // the neighbour's hulls lie around its own centre; across a wrapped seam that is a period away from C + offset
        const Pt delta = (C + Pt{kOffX[d], kOffY[d]}) - isoCentre(c.m, nx, ny);
        take(nx, ny, delta);
    }
}

const int kClearAngles = 24;   // pass points tried per ring (every 15 degrees; odd rings turned by half a step)
const float kClearRing = 2.0f; // iso samples between rings

// How far the pieces reach out of the plot's hexagon (centre C, edge middles 32 out in the six directions): the largest
// distance past an edge's line, 0 or less when every point is inside. A moved pass point may not take a piece (a branch's
// merging curve, a hook) farther out than the unmoved one does, so it never runs into a neighbour's pieces.
float hexExcess(const std::vector<Piece>& pieces, Pt C)
{
    float worst = -(std::numeric_limits<float>::max)();
    for (const Piece& pc : pieces)
        for (const Pt& p : pc.pts)
            for (int d = 0; d < kDirs; ++d) {
                const float nx = kOffX[d] / 64.0f, ny = kOffY[d] / 64.0f;   // unit normals (the offsets are 64 long)
                worst = (std::max)(worst, (p.x - C.x) * nx + (p.y - C.y) * ny - 32.0f);
            }
    return worst;
}

// Crossings between a plot's own pieces away from their shared points (checkLines' test, its 1e-2 tolerance). A moved pass
// point may not make more of them than the unmoved one.
uint32_t ownCrossings(const std::vector<Piece>& pieces)
{
    auto cr = [](Pt o, Pt p, Pt q) { return (p.x - o.x) * (q.y - o.y) - (p.y - o.y) * (q.x - o.x); };
    uint32_t n = 0;
    for (size_t i = 0; i < pieces.size(); ++i)
        for (size_t j = i + 1; j < pieces.size(); ++j) {
            const std::vector<Pt>& a = pieces[i].pts;
            const std::vector<Pt>& b = pieces[j].pts;
            for (size_t s = 0; s + 1 < a.size(); ++s)
                for (size_t t = 0; t + 1 < b.size(); ++t) {
                    const float d1 = cr(b[t], b[t + 1], a[s]), d2 = cr(b[t], b[t + 1], a[s + 1]);
                    const float d3 = cr(a[s], a[s + 1], b[t]), d4 = cr(a[s], a[s + 1], b[t + 1]);
                    const float eps = 1e-2f;
                    if (((d1 > eps && d2 < -eps) || (d1 < -eps && d2 > eps)) && ((d3 > eps && d4 < -eps) || (d3 < -eps && d4 > eps)))
                        ++n;
                }
        }
    return n;
}

Pt searchShift(const Ctx& c, int x, int y, std::vector<Piece>& pieces, const std::vector<Hull>& hulls, float w, ClearanceStats& st,
               bool& hit, bool& unresolved);

// ClearanceMemo's key of plot (x, y): everything its pieces and the search read. Its index (the pass points' jitter and
// stub axis are per plot), band, city mark and edges; per direction whether the neighbour is on the map, its band and its
// city mark (the through pair's railroad tie and, ticket 5169, its connection rule; a hook's side; the pass point across
// the edge); the map's width and wrap; every option
// piecesOf, drawnHalfWidth and the search read; the footprints near it (their kinds and points in its frame).
uint64_t memoKey(const Ctx& c, int x, int y, Band band, const std::vector<Hull>& hulls)
{
    uint64_t h = kFnvBasis;
    const uint32_t i = static_cast<uint32_t>(y) * c.m.width + static_cast<uint32_t>(x);
    const uint8_t own[4] = {static_cast<uint8_t>(band), c.m.plots[i].city, c.n.edges[i], static_cast<uint8_t>(c.m.wrapX ? 1 : 0)};
    h = fnvAdd(h, &i, sizeof(i));
    h = fnvAdd(h, own, sizeof(own));
    h = fnvAdd(h, &c.m.width, sizeof(c.m.width));
    h = fnvAdd(h, &c.m.height, sizeof(c.m.height));
    for (int d = 0; d < kDirs; ++d) {
        int nx, ny;
        uint8_t nb = 0xFF;
        if (neighbour(c.m, x, y, d, nx, ny)) {
            const PlotIn& q = c.m.plots[static_cast<size_t>(ny) * c.m.width + nx];
            // ticket 5169: a city leads on along a connection; ticket 5192: a fort or citadel is a hub that does not (0x40)
            nb = static_cast<uint8_t>(q.band | (q.city ? 0x80u : 0u) | (q.city == kHubFort ? 0x40u : 0u));
        }
        h = fnvAdd(h, &nb, 1);
    }
    const LayoutOptions& o = c.o;
    const uint8_t oe[6] = {static_cast<uint8_t>(o.style), static_cast<uint8_t>(o.junction), o.junctionMin,
                           static_cast<uint8_t>(o.connectionLanes[0] ? 1 : 0), static_cast<uint8_t>(o.connectionLanes[1] ? 1 : 0),
                           static_cast<uint8_t>(o.connect)};
    // subStep: a moved plot's seam leads (ticket 5236) are at least one step long
    // ticket 5853: the lanes' shape (piecesOf's laneOff reads the centre)
    const float of[18] = {o.ringRadius, o.filletRadius, o.tension, o.jitter, o.lineJitter, o.stubLength, o.cityStop, o.mergeLength,
                          o.leafCurve, o.connectionWidth[0], o.connectionWidth[1], o.clearanceMargin, o.clearanceMaxShift,
                          o.subStep, o.connectionLaneHalf[0], o.connectionLaneHalf[1], o.connectionLaneCentre[0],
                          o.connectionLaneCentre[1]};
    h = fnvAdd(h, oe, sizeof(oe));
    h = fnvAdd(h, of, sizeof(of));
    // ticket 5244: the edges along the connection read the neighbours' own edges and neighbours (the rungs' rule)
    // ticket 5354: a city's spokes in the look read the neighbours' edges too (0 on every other plot)
    const uint8_t along = static_cast<uint8_t>(connectionEdges(c, x, y) | cityConnectionEdges(c, x, y));
    h = fnvAdd(h, &along, 1);
    {   // ticket 5241: the plot's river crossings cut its pieces (riverCuts), so the search judges other pieces
        uint8_t rv = 0;
        for (int d = 0; d < kDirs; ++d)
            if (riverOn(c.m, x, y, d)) rv = static_cast<uint8_t>(rv | (1u << d));
        const float gap = rv ? o.riverGap : 0.0f;
        h = fnvAdd(h, &rv, 1);
        h = fnvAdd(h, &gap, sizeof(gap));
        // ticket 5851: a lake shore leads a connection's road on to the bank (riverDeadEnd); only where there is one, so
        // every other plot keeps its key
        const uint8_t lk = c.m.plots[i].lake;
        if (lk) {
            const float lgap = o.riverGap;
            h = fnvAdd(h, &lk, 1);
            h = fnvAdd(h, &lgap, sizeof(lgap));
        }
    }
    for (const Hull& hl : hulls) {
        h = fnvAdd(h, &hl.kind, 1);
        const uint32_t n = static_cast<uint32_t>(hl.p.size());
        h = fnvAdd(h, &n, sizeof(n));
        if (n) h = fnvAdd(h, hl.p.data(), hl.p.size() * sizeof(Pt));
    }
    return h;
}

// The clearance rule's pass-point move for route plot (x, y) of band `band` (ClearanceStats counted into st). (0, 0)
// when nothing needs to move or no move does better.
Pt clearanceShift(const Ctx& c, int x, int y, Band band, std::vector<Piece>& pieces, ClearanceStats& st)
{
    const Clearance& cl = *c.o.clearance;
    const float w = drawnHalfWidth(band, c.o) + c.o.clearanceMargin;
    std::vector<Hull> hulls;
    hullsNear(c, cl, x, y, 37.0f + w, hulls);   // 37: the hex's circumradius (36.95)
    bool models = false;
    for (const Hull& h : hulls) models = models || h.kind != kHullCity;
    if (!models) return Pt{0.0f, 0.0f};   // city blocks alone are never a reason to move
    // a city's blocks are never moved for; ticket 5192: a fort or citadel (an improvement model) is kept clear of as before
    if (c.m.plots[static_cast<size_t>(y) * c.m.width + x].city == kHubCity) {
        ++st.skippedCity;
        return Pt{0.0f, 0.0f};
    }
    if (c.o.style != Style::Line && c.o.style != Style::Straight) {
        ++st.skippedStyle;
        return Pt{0.0f, 0.0f};
    }
    ++st.plots;
    // the memo: a move found before for exactly this neighbourhood (ClearanceMemo's key)
    ClearanceMemo* memo = c.o.clearanceMemo.get();
    uint64_t key = 0;
    if (memo) {
        key = memoKey(c, x, y, band, hulls);
        const auto it = memo->moves.find(key);
        if (it != memo->moves.end()) {
            ++memo->hits;
            ++st.memoHits;
            const ClearanceMemo::Entry& e = it->second;
            if (e.hit) ++st.hit;
            if (e.unresolved) ++st.unresolved;
            const Pt m{e.sx, e.sy};
            if (m.x != 0.0f || m.y != 0.0f) {
                ++st.moved;
                st.maxShift = (std::max)(st.maxShift, len(m));
            }
            return m;
        }
        ++memo->misses;
    }
    bool hit = false, unresolved = false;
    const Pt m = searchShift(c, x, y, pieces, hulls, w, st, hit, unresolved);
    if (hit) ++st.hit;
    if (unresolved) ++st.unresolved;
    if (m.x != 0.0f || m.y != 0.0f) {
        ++st.moved;
        st.maxShift = (std::max)(st.maxShift, len(m));
    }
    if (memo) {
        if (memo->moves.size() >= memo->maxEntries) {
            memo->moves.clear();
            ++memo->clears;
        }
        ClearanceMemo::Entry e;
        e.sx = m.x;
        e.sy = m.y;
        e.hit = hit;
        e.unresolved = unresolved;
        memo->moves[key] = e;
    }
    return m;
}

// The search of clearanceShift for a plot with a model footprint near (hulls in its frame, w = the half width + margin):
// the move, whether the unmoved pieces came within w of a model (hit) and whether the move still does (unresolved).
Pt searchShift(const Ctx& c, int x, int y, std::vector<Piece>& pieces, const std::vector<Hull>& hulls, float w, ClearanceStats& st,
               bool& hit, bool& unresolved)
{
    piecesOf(c, x, y, pieces);
    float model0, city0;
    std::vector<float> depth0, depth;
    clearanceCost(pieces, hulls, w, model0, city0, nullptr, (std::numeric_limits<float>::max)(), &depth0);
    if (model0 <= 0) return Pt{0.0f, 0.0f};
    hit = true;
    const Pt C = isoCentre(c.m, x, y);
    const float outLimit = (std::max)(0.0f, hexExcess(pieces, C)) + 0.05f;
    const uint32_t crossLimit = ownCrossings(pieces);
    // rings of 2, 4, ... iso samples out. A pass point is taken only when its pieces stay in the hexagon, cross each other
    // no more than before and reach no farther into city models than before. The first ring with one that clears every model
    // ends the search (the least move), and in it the one with the most room; otherwise the least reach (models and city
    // models together) anywhere, then the least move, then the first tried.
    Pt best{0.0f, 0.0f};
    float bestModel = model0, bestTotal = model0 + city0, bestSlack = -(std::numeric_limits<float>::max)();
    bool clear = false;
    for (int k = 1; !clear && kClearRing * k <= c.o.clearanceMaxShift + 1e-3f; ++k) {
        const float r = kClearRing * k;
        for (int a = 0; a < kClearAngles; ++a) {
            const float ang = (static_cast<float>(a) + ((k & 1) ? 0.5f : 0.0f)) * (6.2831853f / kClearAngles);
            const Pt s{r * std::cos(ang), r * std::sin(ang)};
            piecesOf(c, x, y, pieces, s);
            ++st.candidates;
            if (hexExcess(pieces, C) > outLimit) continue;
            float slack, model, city;
            // while nothing clears, a pass point that reaches farther than the best so far is of no use: the sum stops there
            clearanceCost(pieces, hulls, w, model, city, &slack, clear ? (std::numeric_limits<float>::max)() : bestTotal, &depth);
            bool cityWorse = false;   // no city model reached farther into than before (each one, not only their sum)
            for (size_t h = 0; h < hulls.size() && !cityWorse; ++h)
                cityWorse = hulls[h].kind == kHullCity && depth[h] > depth0[h] + 1e-4f;
            if (cityWorse) continue;
            const bool takes = model <= 0 ? (!clear || slack > bestSlack + 1e-4f) : (!clear && model + city < bestTotal - 1e-4f);
            // the crossing test (the dearest) only for a pass point that would be taken
            if (!takes || ownCrossings(pieces) > crossLimit) continue;
            best = s;
            bestModel = model > 0 ? model : 0.0f;
            bestTotal = (model > 0 ? model : 0.0f) + city;
            if (model <= 0) {
                clear = true;
                bestSlack = slack;
            }
        }
    }
    unresolved = bestModel > 0;
    return best;
}

// The strip of one piece: three vertex rows (edge, centre, edge) in the band's v rows; u from u1 to u0 over each texture
// repeat (the repeats share the piece's length evenly). Appends triangles (sample frame, absolute) to tri: x, y, u, v.
// Ticket 0807: halfWidth is the drawn half width (drawnHalfWidth); lanes: two strips of kLaneHalf x it, centred kLaneCentre
// x it either side of the centre line (both in the piece's one decal), instead of the one strip. Ticket 5853: laneHalfShare
// and laneCentreShare in their place (drawnLaneHalf, drawnLaneCentre; kLaneHalf and kLaneCentre unless the look sets its own).
void strip(const Piece& pc, const BandLook& lk, float subStep, float halfWidth, bool lanes, float laneHalfShare,
           float laneCentreShare, std::vector<float>& tri)
{
    std::vector<Pt> q;
    std::vector<float> arc;
    resample(pc.pts, subStep, q, arc);
    if (q.size() < 2) return;
    const float L = arc.back();
    const int reps = (std::max)(1, static_cast<int>(std::lround(L / lk.repeat)));
    const float rl = L / reps;
    // the positions: the resampled points plus every repeat boundary
    std::vector<Pt> pts;
    std::vector<float> s;
    for (size_t i = 0; i < q.size(); ++i) {
        if (i) {
            const int k0 = static_cast<int>(std::floor(arc[i - 1] / rl + 1e-4f));
            for (int k = k0 + 1; k < reps; ++k) {
                const float sb = k * rl;
                if (sb > arc[i - 1] + 1e-3f && sb < arc[i] - 1e-3f) {
                    const float t = (sb - arc[i - 1]) / (arc[i] - arc[i - 1]);
                    pts.push_back(q[i - 1] + (q[i] - q[i - 1]) * t);
                    s.push_back(sb);
                }
            }
        }
        pts.push_back(q[i]);
        s.push_back(arc[i]);
    }
    const size_t n = pts.size();
    std::vector<Pt> nrm(n);
    for (size_t i = 0; i < n; ++i) {
        const Pt t = unit(pts[(std::min)(n - 1, i + 1)] - pts[i == 0 ? 0 : i - 1]);
        nrm[i] = Pt{-t.y, t.x};
    }
    // ticket 5244: a back end cut along a through-line (Piece::backCut): its rows on that line, each the same offset across
    // the strip (nrm scaled so its component across the strip stays 1); left square where the cut runs nearly along it
    if (pc.backCut.x != 0.0f || pc.backCut.y != 0.0f) {
        Pt& nb = nrm[n - 1];
        const float dt = pc.backCut.x * nb.x + pc.backCut.y * nb.y;
        if (std::fabs(dt) >= 0.3f) nb = pc.backCut * (1.0f / dt);
    }
    auto emit = [&](Pt p, float u, float v) {
        tri.push_back(p.x);
        tri.push_back(p.y / kIsoY);
        tri.push_back(u);
        tri.push_back(v);
    };
    const int laneCount = lanes ? 2 : 1;
    const float laneHalf = lanes ? laneHalfShare * halfWidth : halfWidth;
    // ticket 5241: towards an end cut short at a river crossing (Piece::bank) the two lanes close into one track: the lane
    // centres' share of kLaneCentre at each point, 1 everywhere else (so the strip is as before, bit for bit)
    std::vector<float> open(n, 1.0f);
    // ticket 5698 (fork #103): towards an end on a seam where the neighbour draws one strip (Piece::narrow) the lanes close
    // the same way, and the one track widens to the neighbour's half width (narrowHalf, within laneHalf .. halfWidth), so
    // the two lanes run into the one-lane road instead of ending square beside it. The lane's half width at each point;
    // laneHalf everywhere else (bit for bit as before)
    std::vector<float> half(n, laneHalf);
    const uint8_t closing = static_cast<uint8_t>(pc.bank | pc.narrow);
    if (lanes && closing) {
        for (size_t i = 0; i < n; ++i) {
            float f = 1.0f, fNarrow = 2.0f;
            for (int side = 0; side < 2; ++side) {
                if (!(closing & (1u << side))) continue;
                const float t = ((side ? L - s[i] : s[i]) - kLaneMergeHold) / kLaneMergeLength;
                const float u = (std::max)(0.0f, (std::min)(1.0f, t));
                const float sm = u * u * (3.0f - 2.0f * u);
                f = (std::min)(f, sm);
                if ((pc.narrow & (1u << side)) && sm < fNarrow) {
                    fNarrow = sm;
                    const float to = (std::max)(laneHalf, (std::min)(halfWidth, pc.narrowHalf[side]));
                    half[i] = to + (laneHalf - to) * sm;
                }
            }
            open[i] = f;
        }
    }
    for (int lane = 0; lane < laneCount; ++lane)
    for (size_t i = 0; i + 1 < n; ++i) {
        const float centre = lanes ? (lane == 0 ? laneCentreShare : -laneCentreShare) * halfWidth : 0.0f;
        // where the lanes are one track the second is not drawn over the first
        if (lane == 1 && open[i] == 0.0f && open[i + 1] == 0.0f) continue;
        const float mid = 0.5f * (s[i] + s[i + 1]);
        const int k = (std::min)(reps - 1, static_cast<int>(std::floor(mid / rl)));
        const float fa = (s[i] - k * rl) / rl, fb = (s[i + 1] - k * rl) / rl;
        const float ua = lk.u1 + (lk.u0 - lk.u1) * (std::max)(0.0f, (std::min)(1.0f, fa));
        const float ub = lk.u1 + (lk.u0 - lk.u1) * (std::max)(0.0f, (std::min)(1.0f, fb));
        Pt ra[3], rb[3];
        for (int r = 0; r < 3; ++r) {
            // row 0 left edge, 1 centre, 2 right edge (of the lane)
            const float offA = centre * open[i] + (1 - r) * half[i], offB = centre * open[i + 1] + (1 - r) * half[i + 1];
            ra[r] = pts[i] + nrm[i] * offA;
            rb[r] = pts[i + 1] + nrm[i + 1] * offB;
        }
        for (int r = 0; r < 2; ++r) {
            emit(ra[r], ua, lk.v[r]);
            emit(rb[r], ub, lk.v[r]);
            emit(rb[r + 1], ub, lk.v[r + 1]);
            emit(rb[r + 1], ub, lk.v[r + 1]);
            emit(ra[r + 1], ua, lk.v[r + 1]);
            emit(ra[r], ua, lk.v[r]);
        }
    }
}

// The part of a polyline between arc lengths s0 and s1 (0 <= s0 < s1 <= its length), its ends interpolated.
void subLine(const std::vector<Pt>& in, float s0, float s1, std::vector<Pt>& out)
{
    out.clear();
    float acc = 0;
    for (size_t i = 1; i < in.size(); ++i) {
        const float l = len(in[i] - in[i - 1]);
        const float a = acc, b = acc + l;
        acc = b;
        if (l < 1e-6f || b < s0 || a > s1) continue;
        const float ta = (std::max)(0.0f, (s0 - a) / l), tb = (std::min)(1.0f, (s1 - a) / l);
        const Pt pa = in[i - 1] + (in[i] - in[i - 1]) * ta, pb = in[i - 1] + (in[i] - in[i - 1]) * tb;
        if (out.empty() || len(out.back() - pa) > 1e-4f) out.push_back(pa);
        if (len(out.back() - pb) > 1e-4f) out.push_back(pb);
    }
}

// Ticket 0892: one rubble stamp over the polyline st, its whole length one repeat of the region: u from u0 at its start to
// u1 at its end, v1 on the left edge (+normal, halfWidth out) to v0 on the right (stock's v axis 90 degrees
// counter-clockwise from its u). A grid of cells: the columns at the resampled points and at the arc lengths of every
// keep-out's u edges, the rows at v0, v1 and every keep-out's v edges, so each cell lies wholly inside or wholly outside
// each keep-out; the cells inside one are not drawn (RubbleLook::keepOut, 2026-11-30).
// Ticket 0979: with a silhouette (sil not null) its grid lines join the cells' lines and the cells outside it are not drawn
// either. Each segment of the resampled line is a bilinear patch: its points and normals at the two resampled points, the
// normal interpolated linearly between them (not normalised), so every grid line inside a segment is a straight line; the
// drawn cells of a row that touch are one quad, and equal runs of the rows below join it, with no T-junction off a shared
// edge. A quad never crosses a resampled point.
void rubblePatch(const Piece& st, const RubbleLook& rb, const RubbleSilhouette* sil, float subStep, std::vector<float>& tri)
{
    std::vector<Pt> q;
    std::vector<float> arc;
    resample(st.pts, subStep, q, arc);
    if (q.size() < 2) return;
    const float L = arc.back();
    if (L < 1e-3f) return;
    const float du = rb.u1 - rb.u0, dv = rb.v1 - rb.v0;
    // the u lines inside the box (keep-out edges, the silhouette's lines) as arc lengths, and the v rows
    std::vector<float> extra;
    std::vector<float> vs{rb.v0, rb.v1};
    auto addU = [&](float u) {
        const float su = (u - rb.u0) / du * L;
        if (su > 1e-3f && su < L - 1e-3f) extra.push_back(su);
    };
    auto addV = [&](float v) {
        if (v > rb.v0 + 1e-5f && v < rb.v1 - 1e-5f) vs.push_back(v);
    };
    for (int k = 0; k < rb.keepOuts; ++k)
        for (int e = 0; e < 2; ++e) {
            addU(rb.keepOut[k][e]);
            addV(rb.keepOut[k][2 + e]);
        }
    if (sil) {
        for (float u : sil->uLines) addU(u);
        for (float v : sil->vLines) addV(v);
    }
    std::sort(extra.begin(), extra.end());
    std::sort(vs.begin(), vs.end());
    vs.erase(std::unique(vs.begin(), vs.end(), [](float a, float b) { return b - a < 1e-5f; }), vs.end());
    const size_t nq = q.size(), nr = vs.size() - 1;
    // the normals at the resampled points
    std::vector<Pt> nrm(nq);
    for (size_t i = 0; i < nq; ++i) {
        const Pt t = unit(q[(std::min)(nq - 1, i + 1)] - q[i == 0 ? 0 : i - 1]);
        nrm[i] = Pt{-t.y, t.x};
    }
    auto emit = [&](Pt p, float u, float v) {
        tri.push_back(p.x);
        tri.push_back(p.y / kIsoY);
        tri.push_back(u);
        tri.push_back(v);
    };
    auto off = [&](float v) { return rb.halfWidth * (2.0f * (v - rb.v0) / dv - 1.0f); };
    auto drawn = [&](float uc, float vc) {
        for (int k = 0; k < rb.keepOuts; ++k)
            if (uc > rb.keepOut[k][0] && uc < rb.keepOut[k][1] && vc > rb.keepOut[k][2] && vc < rb.keepOut[k][3]) return false;
        return !sil || sil->filled(uc, vc);
    };
    std::vector<float> s;
    std::vector<uint8_t> cell, used;
    size_t e0 = 0;
    for (size_t g = 0; g + 1 < nq; ++g) {
        const float sa = arc[g], sb = arc[g + 1], seg = sb - sa;
        if (seg < 1e-6f) continue;
        // this segment's columns
        s.assign(1, sa);
        while (e0 < extra.size() && extra[e0] <= sa + 1e-3f) ++e0;
        for (size_t e = e0; e < extra.size() && extra[e] < sb - 1e-3f; ++e)
            if (extra[e] - s.back() >= 1e-3f) s.push_back(extra[e]);
        s.push_back(sb);
        const size_t nc = s.size() - 1;
        cell.assign(nc * nr, 0);
        for (size_t r = 0; r < nr; ++r)
            for (size_t c = 0; c < nc; ++c)
                cell[r * nc + c] = drawn(rb.u0 + du * 0.5f * (s[c] + s[c + 1]) / L, 0.5f * (vs[r] + vs[r + 1])) ? 1 : 0;
        auto P = [&](float sv, float v) {
            const float t = (sv - sa) / seg;
            const Pt Q = q[g] + (q[g + 1] - q[g]) * t, N = nrm[g] + (nrm[g + 1] - nrm[g]) * t;
            return Q + N * off(v);
        };
        // cells c0 .. c1 - 1 of row r drawn and the run ending at both sides
        auto runAt = [&](size_t r, size_t c0, size_t c1) {
            for (size_t c = c0; c < c1; ++c)
                if (!cell[r * nc + c]) return false;
            return (c0 == 0 || !cell[r * nc + c0 - 1]) && (c1 == nc || !cell[r * nc + c1]);
        };
        used.assign(nc * nr, 0);
        for (size_t r = 0; r < nr; ++r) {
            size_t c = 0;
            while (c < nc) {
                if (!cell[r * nc + c]) {
                    ++c;
                    continue;
                }
                size_t c1 = c;
                while (c1 < nc && cell[r * nc + c1]) ++c1;
                if (!used[r * nc + c]) {   // a new run: grown down over the rows that hold exactly the same run
                    size_t r1 = r + 1;
                    while (r1 < nr && runAt(r1, c, c1)) {
                        used[r1 * nc + c] = 1;
                        ++r1;
                    }
                    const float ua = rb.u0 + du * s[c] / L, ub = rb.u0 + du * s[c1] / L, va = vs[r], vb = vs[r1];
                    // as strip(): the row nearer the left edge first
                    const Pt A = P(s[c], va), B = P(s[c1], va), C = P(s[c1], vb), D = P(s[c], vb);
                    emit(D, ua, vb);
                    emit(C, ub, vb);
                    emit(B, ub, va);
                    emit(B, ub, va);
                    emit(A, ua, va);
                    emit(D, ua, vb);
                }
                c = c1;
            }
        }
    }
}

// Ticket 0892: the rubble stamps of a pillaged piece (RubbleLook's rule), appended to tri after the strip's triangles
// (so they draw over it, in the piece's one decal).
void rubbleStamps(const Piece& pc, const RubbleLook& rb, const RubbleSilhouette* sil, Pt centre, float subStep,
                  std::vector<float>& tri)
{
    float L = 0;
    for (size_t i = 1; i < pc.pts.size(); ++i) L += len(pc.pts[i] - pc.pts[i - 1]);
    if (pc.pts.size() < 2 || L < 1.0f) return;
    float at[2];
    int n = 0;
    if (len(pc.pts.front() - centre) >= kRubbleEdgeEnd) at[n++] = kRubbleInset;
    if (len(pc.pts.back() - centre) >= kRubbleEdgeEnd) at[n++] = L - kRubbleInset;
    if (!n) at[n++] = 0.5f * L;
    Piece st;
    for (int k = 0; k < n; ++k) {
        float s0 = at[k] - 0.5f * rb.length, s1 = at[k] + 0.5f * rb.length;
        if (s1 - s0 >= L) {
            s0 = 0;
            s1 = L;
        } else if (s0 < 0) {
            s1 -= s0;
            s0 = 0;
        } else if (s1 > L) {
            s0 -= s1 - L;
            s1 = L;
        }
        subLine(pc.pts, s0, s1, st.pts);
        if (st.pts.size() >= 2) rubblePatch(st, rb, sil, subStep, tri);
    }
}

// One piece of plot `owner` as one decal of `r`: its strip, its centre line, its rectangle (clamped to the world as the
// EXE clamps its rectangles, terrain-decals.md 1.1; the vertices keep their place) and its vertices normalised to it.
// centre: the plot's iso centre (ticket 0892: where a pillaged piece's rubble stamps go).
Status emitPiece(const Piece& pc, Band band, const LayoutOptions& o, uint32_t owner, Pt centre, float worldX1, float worldY1,
                 std::vector<float>& tri, RoadDecals& r)
{
    tri.clear();
    strip(pc, bandLook(band), o.subStep, drawnHalfWidth(band, o), drawnLanes(band, o), drawnLaneHalf(band, o),
          drawnLaneCentre(band, o), tri);
    if (const RubbleLook* rb = rubbleLook(band)) {   // ticket 0979: the silhouette of this region, when one was read
        const RubbleSilhouette* sil = o.rubble ? &o.rubble->band[rb == &kRubble[0] ? 0 : 1] : nullptr;
        rubbleStamps(pc, *rb, sil, centre, o.subStep, tri);
    }
    const size_t nv = tri.size() / 4;
    if (!nv) return Status::Ok();
    if (nv > 0xFFFEu / 3 * 3)
        return Status::fail(Err::BadLayout, "layOut: a piece of plot " + std::to_string(owner) + " has " + std::to_string(nv) +
                                                " vertices (more than one decal holds)");
    r.lineStart.push_back(static_cast<uint32_t>(r.lines.size() / 2));
    for (const Pt& p : pc.pts) {
        r.lines.push_back(p.x);
        r.lines.push_back(p.y);
    }
    r.lines.push_back(std::numeric_limits<float>::quiet_NaN());
    r.lines.push_back(std::numeric_limits<float>::quiet_NaN());
    decal::Decal d;
    float r0 = tri[0], r1 = tri[1], r2 = tri[0], r3 = tri[1];
    for (size_t k = 0; k < nv; ++k) {
        r0 = (std::min)(r0, tri[4 * k]);
        r2 = (std::max)(r2, tri[4 * k]);
        r1 = (std::min)(r1, tri[4 * k + 1]);
        r3 = (std::max)(r3, tri[4 * k + 1]);
    }
    d.rect[0] = (std::max)(0.0f, r0);
    d.rect[1] = (std::max)(0.0f, r1);
    d.rect[2] = (std::min)(worldX1, r2);
    d.rect[3] = (std::min)(worldY1, r3);
    if (!(d.rect[0] < d.rect[2] && d.rect[1] < d.rect[3])) {
        d.rect[2] = d.rect[0] + 1;
        d.rect[3] = d.rect[1] + 1;
    }
    d.priority = o.priority;
    d.pass = 0;
    d.texture[0] = 0;
    d.texture[1] = 1;
    d.texture[2] = 2;
    d.firstVertex = static_cast<uint32_t>(r.vertices.size());
    d.vertexCount = static_cast<uint32_t>(nv);
    d.listOrder = static_cast<uint32_t>(r.decals.size());
    const float ix = 1.0f / (d.rect[2] - d.rect[0]), iy = 1.0f / (d.rect[3] - d.rect[1]);
    for (size_t k = 0; k < nv; ++k)
        r.vertices.push_back(decal::DecalVertex{bake::floatToHalf((tri[4 * k] - d.rect[0]) * ix),
                                                bake::floatToHalf((tri[4 * k + 1] - d.rect[1]) * iy),
                                                bake::floatToHalf(tri[4 * k + 2]), bake::floatToHalf(tri[4 * k + 3])});
    r.decals.push_back(d);
    r.owner.push_back(owner);
    return Status::Ok();
}

}  // namespace

Status layOut(const MapIn& m, const Network& n, const LayoutOptions& o, RoadDecals& out)
{
    out = RoadDecals();
    C5R_TRY(checkMap(m, "layOut"));
    if (n.width != m.width || n.height != m.height || n.wrapX != m.wrapX || n.edges.size() != m.plots.size())
        return Status::fail(Err::BadLayout, "layOut: the network is not this map's");
    if (!(o.subStep >= 0.5f && o.subStep <= 16.0f) || !(o.tension >= 0 && o.tension <= 2) || !(o.jitter >= 0 && o.jitter <= 16) ||
        !(o.filletRadius >= 0 && o.filletRadius <= 64) || !(o.stubLength > 0 && o.stubLength <= 64) ||
        !(o.cityStop >= 0 && o.cityStop < 32) || !std::isfinite(o.priority) || !(o.mergeLength >= 0 && o.mergeLength <= 32) ||
        !(o.leafCurve >= 0 && o.leafCurve <= 32) || static_cast<int>(o.style) > static_cast<int>(Style::Line) ||
        static_cast<int>(o.junction) > static_cast<int>(Junction::Rosette) || o.junctionMin < 3 || o.junctionMin > 6 ||
        !(o.ringRadius >= 4 && o.ringRadius <= 24) || !(o.lineJitter >= 0 && o.lineJitter <= 7) || static_cast<int>(o.connect) > static_cast<int>(Connect::All) ||
        !(o.connectionWidth[0] >= 1 && o.connectionWidth[0] <= 2) || !(o.connectionWidth[1] >= 1 && o.connectionWidth[1] <= 2) ||
        !(o.clearanceMargin >= 0 && o.clearanceMargin <= 8) || !(o.clearanceMaxShift >= 2 && o.clearanceMaxShift <= 24) ||
        !(o.riverGap >= 0 && o.riverGap <= 16))
        return Status::fail(Err::BadLayout, "layOut: an option outside its range");
    for (int k = 0; k < 2; ++k) {   // ticket 5853: the lanes' shape, the outer edges within the drawn half width
        const float lh = o.connectionLaneHalf[k], lc = o.connectionLaneCentre[k];
        if (!(lh > 0 && lh <= lc && lc + lh <= 1.0001f))
            return Status::fail(Err::BadLayout, "layOut: an option outside its range");
    }
    if (o.clearance) {   // ticket 4936: a table of this map, consistent (buildClearance makes such tables)
        const Clearance& cl = *o.clearance;
        bool ok = cl.width == m.width && cl.height == m.height && cl.firstHull.size() == cl.plots.size() + 1 &&
                  (cl.plots.empty() ? cl.hullStart.size() <= 1 : cl.hullStart.size() >= 2) && cl.points.size() % 2 == 0 &&
                  cl.hulls() <= kMaxClearanceHulls && cl.hullKind.size() == cl.hulls();
        for (size_t h = 0; ok && h < cl.hullKind.size(); ++h) ok = cl.hullKind[h] <= kHullCity;
        for (size_t i = 0; ok && i < cl.plots.size(); ++i)
            ok = cl.plots[i] < m.plots.size() && (i == 0 || cl.plots[i] > cl.plots[i - 1]) && cl.firstHull[i] < cl.firstHull[i + 1] &&
                 cl.firstHull[i + 1] <= cl.hulls();
        ok = ok && (cl.plots.empty() || (cl.firstHull[0] == 0 && cl.firstHull.back() == cl.hulls()));
        for (size_t h = 0; ok && h < cl.hulls(); ++h)
            ok = cl.hullStart[h + 1] >= cl.hullStart[h] + 3 && cl.hullStart[h + 1] - cl.hullStart[h] <= kMaxHullPoints &&
                 static_cast<size_t>(cl.hullStart[h + 1]) * 2 <= cl.points.size();
        ok = ok && (cl.hullStart.empty() || (cl.hullStart[0] == 0 && static_cast<size_t>(cl.hullStart.back()) * 2 == cl.points.size()));
        for (size_t k = 0; ok && k < cl.points.size(); ++k) ok = std::isfinite(cl.points[k]);
        if (!ok) return Status::fail(Err::BadLayout, "layOut: the clearance table is not this map's or not well formed");
    }
    for (uint32_t i = 0; i < m.plots.size(); ++i) {
        const uint8_t e = n.edges[i];
        if (e && m.plots[i].band == kBandNone) return Status::fail(Err::BadLayout, "layOut: an edge on a plot without a route");
        for (int d = 0; d < kDirs; ++d) {
            if (!(e & (1u << d))) continue;
            int qx, qy;
            if (!neighbour(m, static_cast<int>(i % m.width), static_cast<int>(i / m.width), d, qx, qy) ||
                !(n.edges[static_cast<size_t>(qy) * m.width + qx] & (1u << ((d + 3) % 6))))
                return Status::fail(Err::BadLayout, "layOut: an edge without its other half");
        }
    }
    RoadDecals r;
    for (int t = 0; t < 3; ++t) r.textures.push_back(kRouteTextures[t]);
    const Ctx c{m, n, o};
    const float worldX1 = 64.0f * (m.width + 2 * m.marginLeft) - 1, worldY1 = 64.0f * (m.height + 4) - 1;   // 5850
    std::vector<Piece> pieces;
    std::vector<float> tri;
    const bool clearing = o.clearance && !o.clearance->plots.empty();   // ticket 4936: null or empty: as without the rule
    for (uint32_t y = 0; y < m.height; ++y)
        for (uint32_t x = 0; x < m.width; ++x) {
            const uint32_t i = y * m.width + x;
            const Band band = static_cast<Band>(m.plots[i].band);
            if (band == kBandNone) continue;
            Pt shift{0.0f, 0.0f};
            if (clearing) {
                shift = clearanceShift(c, static_cast<int>(x), static_cast<int>(y), band, pieces, r.clearance);
                if (shift.x != 0.0f || shift.y != 0.0f) {
                    r.movedPlots.push_back(i);
                    r.moves.push_back(shift.x);
                    r.moves.push_back(shift.y);
                }
            }
            piecesOf(c, static_cast<int>(x), static_cast<int>(y), pieces, shift);
            // one decal per piece (as the recorded route curves: one per plot and direction of travel); ticket 5169: a
            // connection plot's branch off the connection in the plain band (pieceBand)
            // ticket 5698: two lanes close into a one-strip neighbour's half at the seam (laneSeams)
            const Pt C = isoCentre(c.m, static_cast<int>(x), static_cast<int>(y));
            for (Piece& pc : pieces) {
                const Band pb = pieceBand(c, static_cast<int>(x), static_cast<int>(y), band, pc);
                laneSeams(c, static_cast<int>(x), static_cast<int>(y), pb, pc);
                C5R_TRY(emitPiece(pc, pb, o, i, C, worldX1, worldY1, tri, r));
            }
        }
    r.lineStart.push_back(static_cast<uint32_t>(r.lines.size() / 2));
    for (decal::Decal& d : r.decals) d.hash = contentHash(d, r.textures, r.vertices);
    out = std::move(r);
    return Status::Ok();
}

uint8_t riverEndKinds(const LayoutOptions& o)
{
    if (o.style != Style::Straight && o.style != Style::Line) return 0;
    return static_cast<uint8_t>((connectionLookSplits(kBandRoadTrade, o) ? 1u : 0u) | (connectionLookSplits(kBandRailTrade, o) ? 2u : 0u));
}

Status produce(const MapIn& m, const LayoutOptions& o, Network& net, RoadDecals& out)
{
    out = RoadDecals();
    C5R_TRY(buildNetwork(m, net, o.connect, riverEndKinds(o)));
    return layOut(m, net, o, out);
}

// ---------------------------------------------------------------------------------------------------------------------
// ticket 4936: the clearance table

bool Clearance::hullsOf(uint32_t plot, uint32_t& first, uint32_t& last) const
{
    const auto it = std::lower_bound(plots.begin(), plots.end(), plot);
    if (it == plots.end() || *it != plot) return false;
    const size_t k = static_cast<size_t>(it - plots.begin());
    if (k + 1 >= firstHull.size()) return false;
    first = firstHull[k];
    last = firstHull[k + 1];
    return first < last;
}

uint64_t Clearance::hash() const
{
    uint64_t h = kFnvBasis;
    h = fnvAdd(h, &width, sizeof(width));
    h = fnvAdd(h, &height, sizeof(height));
    if (!plots.empty()) h = fnvAdd(h, plots.data(), plots.size() * sizeof(uint32_t));
    if (!firstHull.empty()) h = fnvAdd(h, firstHull.data(), firstHull.size() * sizeof(uint32_t));
    if (!hullStart.empty()) h = fnvAdd(h, hullStart.data(), hullStart.size() * sizeof(uint32_t));
    if (!hullKind.empty()) h = fnvAdd(h, hullKind.data(), hullKind.size());
    if (!points.empty()) h = fnvAdd(h, points.data(), points.size() * sizeof(float));
    return h;
}

void convexHull(const float* xy, size_t n, std::vector<float>& out)
{
    out.clear();
    std::vector<Pt> p;
    p.reserve(n);
    for (size_t i = 0; i < n; ++i) p.push_back(Pt{xy[2 * i], xy[2 * i + 1]});
    std::sort(p.begin(), p.end(), [](const Pt& a, const Pt& b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
    p.erase(std::unique(p.begin(), p.end(), [](const Pt& a, const Pt& b) { return a.x == b.x && a.y == b.y; }), p.end());
    if (p.size() < 3) {
        for (const Pt& q : p) {
            out.push_back(q.x);
            out.push_back(q.y);
        }
        return;
    }
    auto cr = [](const Pt& o, const Pt& a, const Pt& b) {
        return static_cast<double>(a.x - o.x) * (b.y - o.y) - static_cast<double>(a.y - o.y) * (b.x - o.x);
    };
    std::vector<Pt> h(2 * p.size());
    size_t k = 0;
    for (size_t i = 0; i < p.size(); ++i) {   // lower chain
        while (k >= 2 && cr(h[k - 2], h[k - 1], p[i]) <= 0) --k;
        h[k++] = p[i];
    }
    for (size_t i = p.size() - 1, t = k + 1; i > 0; --i) {   // upper chain
        while (k >= t && cr(h[k - 2], h[k - 1], p[i - 1]) <= 0) --k;
        h[k++] = p[i - 1];
    }
    h.resize(k - 1);
    for (const Pt& q : h) {
        out.push_back(q.x);
        out.push_back(q.y);
    }
}

Status buildClearance(uint32_t width, uint32_t height, const std::vector<FootprintIn>& in, Clearance& out)
{
    out = Clearance();
    if (!width || !height || width > kMaxPlotsPerAxis || height > kMaxPlotsPerAxis)
        return Status::fail(Err::BadLayout, "buildClearance: a map size of " + std::to_string(width) + " x " + std::to_string(height));
    struct Entry {
        uint32_t plot;
        uint8_t kind;
        std::vector<float> pts;
    };
    std::vector<Entry> es;
    es.reserve(in.size());
    std::vector<float> h;
    for (const FootprintIn& f : in) {
        if (f.plot >= width * height)
            return Status::fail(Err::BadLayout, "buildClearance: plot " + std::to_string(f.plot) + " is outside the map");
        if (f.points.size() % 2)
            return Status::fail(Err::BadLayout, "buildClearance: a footprint of plot " + std::to_string(f.plot) + " has half a point");
        for (float v : f.points)
            if (!std::isfinite(v))
                return Status::fail(Err::BadLayout, "buildClearance: a footprint of plot " + std::to_string(f.plot) + " has a point not finite");
        convexHull(f.points.data(), f.points.size() / 2, h);
        const size_t n = h.size() / 2;
        if (n < 3) continue;
        double area = 0;
        for (size_t i = 0; i < n; ++i) {
            const size_t j = (i + 1) % n;
            area += static_cast<double>(h[2 * i]) * h[2 * j + 1] - static_cast<double>(h[2 * j]) * h[2 * i + 1];
        }
        if (area * 0.5 < 0.01) continue;
        Entry e;
        e.plot = f.plot;
        e.kind = f.kind == kHullCity ? static_cast<uint8_t>(kHullCity) : static_cast<uint8_t>(kHullModel);
        if (n > kMaxHullPoints) {   // every k-th point (a slightly smaller polygon, still convex)
            const size_t step = (n + kMaxHullPoints - 1) / kMaxHullPoints;
            for (size_t i = 0; i < n; i += step) {
                e.pts.push_back(h[2 * i]);
                e.pts.push_back(h[2 * i + 1]);
            }
        } else {
            e.pts = h;
        }
        es.push_back(std::move(e));
    }
    std::sort(es.begin(), es.end(), [](const Entry& a, const Entry& b) {
        return a.plot != b.plot ? a.plot < b.plot : a.kind != b.kind ? a.kind < b.kind : a.pts < b.pts;
    });
    es.erase(std::unique(es.begin(), es.end(), [](const Entry& a, const Entry& b) { return a.plot == b.plot && a.kind == b.kind && a.pts == b.pts; }),
             es.end());
    if (es.size() > kMaxClearanceHulls)
        return Status::fail(Err::BadLayout, "buildClearance: " + std::to_string(es.size()) + " footprints (more than " +
                                                std::to_string(kMaxClearanceHulls) + ")");
    Clearance c;
    c.width = width;
    c.height = height;
    c.hullStart.push_back(0);
    for (size_t i = 0; i < es.size(); ++i) {
        if (i == 0 || es[i].plot != es[i - 1].plot) {
            c.plots.push_back(es[i].plot);
            c.firstHull.push_back(static_cast<uint32_t>(c.hullStart.size() - 1));
        }
        c.points.insert(c.points.end(), es[i].pts.begin(), es[i].pts.end());
        c.hullKind.push_back(es[i].kind);
        c.hullStart.push_back(static_cast<uint32_t>(c.points.size() / 2));
    }
    c.firstHull.push_back(static_cast<uint32_t>(c.hullStart.size() - 1));
    out = std::move(c);
    return Status::Ok();
}

// ---------------------------------------------------------------------------------------------------------------------
// joining the tap's set

bool isTapRouteCurve(const decal::DecalSet& set, const decal::Decal& d)
{
    if (!(std::fabs(d.priority - 0.7f) < 1e-4f) || d.texture[0] >= set.textures.size()) return false;
    std::string s = set.textures[d.texture[0]];
    for (char& ch : s) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return s.find("roadsandrails") != std::string::npos;
}

namespace {

uint32_t axisCell(float p, float origin, float inverse, uint32_t n)
{
    const float t = (p - origin) * inverse;
    if (!(t >= 0)) return 0;
    const double c = std::trunc(static_cast<double>(t));
    if (c >= static_cast<double>(n)) return n - 1;
    return static_cast<uint32_t>(c);
}

bool tileSpan(float lo, float hi, uint32_t n, uint32_t& a, uint32_t& b)
{
    const double t0 = std::floor(static_cast<double>(lo) / decal::kTileSamples);
    const double t1 = std::floor(static_cast<double>(hi) / decal::kTileSamples);
    if (n == 0 || t1 < 0 || t0 > static_cast<double>(n) - 1 || t1 < t0) return false;
    a = static_cast<uint32_t>((std::max)(0.0, t0));
    b = static_cast<uint32_t>((std::min)(static_cast<double>(n) - 1, t1));
    return true;
}

}  // namespace

Status composeRoadSet(const decal::DecalSet& tap, bool removeTapRoutes, const RoadDecals& roads, decal::DecalSet& out,
                      ComposeStats* stats)
{
    out = decal::DecalSet();
    if (stats) *stats = ComposeStats();
    const float* w = tap.worldRect;
    if (!finite4(w) || !(w[0] < w[2] && w[1] < w[3]))
        return Status::fail(Err::BadLayout, "composeRoadSet: the tap's world rectangle is not finite or empty");
    const size_t nr = roads.decals.size();
    if (roads.owner.size() != nr) return Status::fail(Err::BadLayout, "composeRoadSet: owner table length");
    // ticket 4934 W1: the error text is built only when a check fails (was a std::string per road decal per compose)
    const auto at = [](size_t k) { return "composeRoadSet: road decal " + std::to_string(k); };
    for (size_t k = 0; k < nr; ++k) {
        const decal::Decal& d = roads.decals[k];
        if (!d.vertexCount || d.vertexCount % 3 || d.vertexCount > 0xFFFEu / 3 * 3 ||
            static_cast<uint64_t>(d.firstVertex) + d.vertexCount > roads.vertices.size())
            return Status::fail(Err::BadLayout, at(k) + " has a vertex run outside its vertices");
        for (int t = 0; t < 3; ++t)
            if (d.texture[t] != decal::kNoTexture && d.texture[t] >= roads.textures.size())
                return Status::fail(Err::BadLayout, at(k) + " names a texture outside its table");
        const float* r = d.rect;
        if (!finite4(r) || !(r[0] < r[2] && r[1] < r[3]) || r[0] < w[0] - 1 || r[1] < w[1] - 1 || r[2] > w[2] + 1 ||
            r[3] > w[3] + 1)
            return Status::fail(Err::BadLayout, at(k) + " has a rectangle not finite, empty or outside the tap's world");
    }
    std::vector<uint8_t> drop(tap.decals.size(), 0);
    size_t removed = 0;
    if (removeTapRoutes)
        for (size_t i = 0; i < tap.decals.size(); ++i)
            if (isTapRouteCurve(tap, tap.decals[i])) {
                drop[i] = 1;
                ++removed;
            }
    decal::DecalSet m;
    m.generation = tap.generation;
    m.loadSeq = tap.loadSeq;
    std::memcpy(m.worldRect, tap.worldRect, sizeof m.worldRect);
    m.textures = tap.textures;
    m.vertices = tap.vertices;
    m.areaTilesX = tap.areaTilesX;
    m.areaTilesY = tap.areaTilesY;
    m.areaChanged = tap.areaChanged;
    ComposeStats st;
    st.tapDecals = static_cast<uint32_t>(tap.decals.size());
    st.tapRemoved = static_cast<uint32_t>(removed);
    const bool walk = decal::hasWalk(tap);
    std::vector<uint32_t> kept;
    uint64_t order64 = 0;
    for (size_t i = 0; i < tap.decals.size(); ++i) {
        order64 = (std::max)(order64, static_cast<uint64_t>(tap.decals[i].listOrder) + 1);
        if (drop[i]) continue;
        kept.push_back(static_cast<uint32_t>(i));
        m.decals.push_back(tap.decals[i]);
    }
    if (order64 + nr > 0xFFFFFFFFull) return Status::fail(Err::BadLayout, "composeRoadSet: no list order left for the roads");
    const size_t nk = kept.size();
    uint32_t keptLarge = 0;
    if (walk) {
        m.walk.origin[0] = tap.walk.origin[0];
        m.walk.origin[1] = tap.walk.origin[1];
        m.walk.inverse[0] = tap.walk.inverse[0];
        m.walk.inverse[1] = tap.walk.inverse[1];
        m.walk.cols = tap.walk.cols;
        m.walk.rows = tap.walk.rows;
        m.walk.cell.resize(nk);
        m.walk.rank.resize(nk);
        m.walk.point.resize(2 * nk);
        struct Item {
            uint32_t cell, rank, idx;
        };
        std::vector<Item> items(nk);
        const uint64_t cells = static_cast<uint64_t>(m.walk.cols) * m.walk.rows;
        for (size_t j = 0; j < nk; ++j) {
            const uint32_t o = kept[j];
            if (tap.walk.cell[o] != decal::kWalkLarge && tap.walk.cell[o] >= cells)
                return Status::fail(Err::BadLayout, "composeRoadSet: an inconsistent walk block");
            m.walk.cell[j] = tap.walk.cell[o];
            m.walk.point[2 * j] = tap.walk.point[2 * o];
            m.walk.point[2 * j + 1] = tap.walk.point[2 * o + 1];
            items[j] = Item{tap.walk.cell[o], tap.walk.rank[o], static_cast<uint32_t>(j)};
        }
        std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) {
            return a.cell != b.cell ? a.cell < b.cell : a.rank != b.rank ? a.rank < b.rank : a.idx < b.idx;
        });
        for (size_t j = 0; j < items.size(); ++j) {
            const bool first = j == 0 || items[j].cell != items[j - 1].cell;
            m.walk.rank[items[j].idx] = first ? 0 : m.walk.rank[items[j - 1].idx] + 1;
            if (items[j].cell == decal::kWalkLarge) ++keptLarge;
        }
    }
    const uint32_t cells = walk ? m.walk.cols * m.walk.rows : 0;
    std::vector<uint32_t> inCell(cells, 0);
    std::vector<uint32_t> seq;
    const bool area = tap.areaTilesX && tap.areaTilesY &&
                      tap.areaChanged.size() == static_cast<size_t>(tap.areaTilesX) * tap.areaTilesY;
    std::vector<uint32_t> nameMap(roads.textures.size(), decal::kNoTexture);
    for (size_t t = 0; t < roads.textures.size(); ++t) {
        for (size_t k = 0; k < m.textures.size(); ++k)
            if (m.textures[k] == roads.textures[t]) {
                nameMap[t] = static_cast<uint32_t>(k);
                break;
            }
        if (nameMap[t] == decal::kNoTexture) {
            nameMap[t] = static_cast<uint32_t>(m.textures.size());
            m.textures.push_back(roads.textures[t]);
            ++st.namesAdded;
        }
    }
    const uint32_t vbase = static_cast<uint32_t>(m.vertices.size());
    m.vertices.insert(m.vertices.end(), roads.vertices.begin(), roads.vertices.end());
    uint32_t order = static_cast<uint32_t>(order64);
    for (size_t k = 0; k < nr; ++k) {
        decal::Decal d = roads.decals[k];
        for (int t = 0; t < 3; ++t)
            if (d.texture[t] != decal::kNoTexture) d.texture[t] = nameMap[d.texture[t]];
        d.firstVertex += vbase;
        d.listOrder = order++;
        d.hash = contentHash(d, m.textures, m.vertices);
        m.decals.push_back(d);
        ++st.roadDecals;
        st.roadVertices += d.vertexCount;
        if (walk) {
            const float px = (d.rect[0] + d.rect[2]) * 0.5f, py = (d.rect[1] + d.rect[3]) * 0.5f;
            m.walk.point.push_back(px);
            m.walk.point.push_back(py);
            if (d.rect[2] - d.rect[0] > decal::kLargeDecal || d.rect[3] - d.rect[1] > decal::kLargeDecal) {
                m.walk.cell.push_back(decal::kWalkLarge);
                m.walk.rank.push_back(keptLarge + st.walkLarge);
                ++st.walkLarge;
                seq.push_back(0);
            } else {
                const uint32_t cx = axisCell(px, m.walk.origin[0], m.walk.inverse[0], m.walk.cols);
                const uint32_t cy = axisCell(py, m.walk.origin[1], m.walk.inverse[1], m.walk.rows);
                const uint32_t cc = cy * m.walk.cols + cx;
                m.walk.cell.push_back(cc);
                m.walk.rank.push_back(0);
                seq.push_back(++inCell[cc]);
            }
        }
        if (area) {
            uint32_t x0, x1, y0, y1;
            if (tileSpan(d.rect[0], d.rect[2], m.areaTilesX, x0, x1) && tileSpan(d.rect[1], d.rect[3], m.areaTilesY, y0, y1))
                for (uint32_t y = y0; y <= y1; ++y)
                    for (uint32_t x = x0; x <= x1; ++x) {
                        uint8_t& b = m.areaChanged[static_cast<size_t>(y) * m.areaTilesX + x];
                        if (!b) {
                            b = 1;
                            ++st.areaBitsSet;
                        }
                    }
        }
    }
    if (walk) {
        for (size_t j = 0; j < nk; ++j)
            if (m.walk.cell[j] != decal::kWalkLarge) m.walk.rank[j] += inCell[m.walk.cell[j]];
        for (size_t k = 0; k < seq.size(); ++k) {
            const size_t j = nk + k;
            if (m.walk.cell[j] != decal::kWalkLarge) m.walk.rank[j] = inCell[m.walk.cell[j]] - seq[k];
        }
    }
    decal::buildIndex(m);
    if (walk && !decal::hasWalk(m)) return Status::fail(Err::BadLayout, "composeRoadSet: the tap's walk did not survive");
    st.walk = walk;
    st.area = area;
    out = std::move(m);
    if (stats) *stats = st;
    return Status::Ok();
}

// ---------------------------------------------------------------------------------------------------------------------
// changes and checks

uint64_t contentHash(const decal::Decal& d, const std::vector<std::string>& names, const std::vector<decal::DecalVertex>& v)
{
    uint64_t h = kFnvBasis;
    h = fnvAdd(h, d.rect, sizeof(d.rect));
    h = fnvAdd(h, &d.priority, sizeof(d.priority));
    h = fnvAdd(h, &d.pass, sizeof(d.pass));
    for (int k = 0; k < 3; ++k) {
        if (d.texture[k] < names.size()) h = fnvAdd(h, names[d.texture[k]].c_str(), names[d.texture[k]].size() + 1);
        else h = fnvAdd(h, "\xFF", 1);
    }
    if (d.vertexCount && static_cast<uint64_t>(d.firstVertex) + d.vertexCount <= v.size())
        h = fnvAdd(h, v.data() + d.firstVertex, static_cast<size_t>(d.vertexCount) * sizeof(decal::DecalVertex));
    return h;
}

Status roadChange(const RoadDecals& before, const RoadDecals& after, RoadChange& out)
{
    out = RoadChange();
    if (before.owner.size() != before.decals.size() || after.owner.size() != after.decals.size())
        return Status::fail(Err::BadLayout, "roadChange: owner table length");
    std::unordered_map<uint64_t, int> count;
    for (const decal::Decal& d : before.decals) ++count[contentHash(d, before.textures, before.vertices)];
    std::vector<uint8_t> keepAfter(after.decals.size(), 0);
    for (size_t i = 0; i < after.decals.size(); ++i) {
        auto it = count.find(contentHash(after.decals[i], after.textures, after.vertices));
        if (it != count.end() && it->second > 0) {
            --it->second;
            keepAfter[i] = 1;
        }
    }
    // the before decals left over in count were removed
    std::unordered_map<uint64_t, int> left = count;
    for (size_t i = 0; i < before.decals.size(); ++i) {
        auto it = left.find(contentHash(before.decals[i], before.textures, before.vertices));
        if (it->second > 0) {
            --it->second;
            decal::DecalRect r;
            std::memcpy(r.v, before.decals[i].rect, sizeof r.v);
            out.rects.push_back(r);
            out.plots.push_back(before.owner[i]);
        }
    }
    for (size_t i = 0; i < after.decals.size(); ++i)
        if (!keepAfter[i]) {
            decal::DecalRect r;
            std::memcpy(r.v, after.decals[i].rect, sizeof r.v);
            out.rects.push_back(r);
            out.plots.push_back(after.owner[i]);
        }
    std::sort(out.plots.begin(), out.plots.end());
    out.plots.erase(std::unique(out.plots.begin(), out.plots.end()), out.plots.end());
    return Status::Ok();
}

LineCheck checkLines(const MapIn& m, const RoadDecals& r, float tol, const Network* net, float curveMax)
{
    LineCheck lc;
    // segments per piece, tagged with their decal; a spatial hash of 32-sample cells
    struct Seg {
        Pt a, b;
        uint32_t decal, piece;
    };
    std::vector<Seg> segs;
    uint32_t pieceId = 0;
    for (size_t k = 0; k + 1 < r.lineStart.size() && k < r.decals.size(); ++k) {
        const uint32_t s0 = r.lineStart[k], s1 = r.lineStart[k + 1];
        std::vector<Pt> cur;
        auto flush = [&]() {
            if (cur.size() >= 2) {
                ++lc.pieces;
                for (size_t i = 1; i < cur.size(); ++i) {
                    segs.push_back(Seg{cur[i - 1], cur[i], static_cast<uint32_t>(k), pieceId});
                    if (i + 1 < cur.size()) {
                        const Pt u = unit(cur[i] - cur[i - 1]), v = unit(cur[i + 1] - cur[i]);
                        if (len(cur[i] - cur[i - 1]) > 0.05f && len(cur[i + 1] - cur[i]) > 0.05f) {
                            const float dot = (std::max)(-1.0f, (std::min)(1.0f, u.x * v.x + u.y * v.y));
                            lc.maxTurnDeg = (std::max)(lc.maxTurnDeg, std::acos(dot) * 57.29578f);
                        }
                    }
                }
                ++pieceId;
            }
            cur.clear();
        };
        for (uint32_t i = s0; i < s1; ++i) {
            const float x = r.lines[2 * i], y = r.lines[2 * i + 1];
            if (std::isnan(x)) flush();
            else cur.push_back(Pt{x, y});
        }
        flush();
    }
    // dead ends: every end of a piece is either at its plot's pass point (within tol + 23 of the centre: the jitter, or
    // a stub's end) or meets the end of a piece of another plot (the shared middle of their edge, within 0.5); an end
    // anywhere else is a road that runs on past its last route plot or stops short of its neighbour: an overshoot
    {
        struct End {
            Pt p;
            uint32_t decal;
        };
        std::vector<End> ends;
        for (size_t k = 0; k + 1 < r.lineStart.size() && k < r.owner.size(); ++k) {
            bool start = true;
            Pt last{0, 0};
            for (uint32_t j = r.lineStart[k]; j < r.lineStart[k + 1]; ++j) {
                const float px = r.lines[2 * j], py = r.lines[2 * j + 1];
                if (std::isnan(px)) {
                    if (!start) ends.push_back(End{last, static_cast<uint32_t>(k)});
                    start = true;
                    continue;
                }
                if (start) ends.push_back(End{Pt{px, py}, static_cast<uint32_t>(k)});
                start = false;
                last = Pt{px, py};
            }
        }
        std::vector<uint32_t> byX(ends.size());
        std::iota(byX.begin(), byX.end(), 0u);
        std::sort(byX.begin(), byX.end(), [&](uint32_t a, uint32_t b) { return ends[a].p.x < ends[b].p.x; });
        for (const End& e : ends) {
            const uint32_t i = r.owner[e.decal];
            float sx, sy;
            plotCentre(m, static_cast<int>(i % m.width), static_cast<int>(i / m.width), sx, sy);
            Pt ref{sx, sy * kIsoY};
            {   // ticket 4936: a pass point the clearance rule moved
                const auto mv = std::lower_bound(r.movedPlots.begin(), r.movedPlots.end(), i);
                if (mv != r.movedPlots.end() && *mv == i && r.moves.size() >= 2 * r.movedPlots.size()) {
                    const size_t k = static_cast<size_t>(mv - r.movedPlots.begin());
                    ref = ref + Pt{r.moves[2 * k], r.moves[2 * k + 1]};
                }
            }
            // the pass point, or a stub's end (18 from the pass point by default), with the jitter (4 by default)
            if (len(e.p - ref) <= tol + 23.0f) continue;
            // across the seam of a wrapped map the neighbour's end lies one wrap period (64 x width) away
            bool met = false;
            const float period = 64.0f * static_cast<float>(m.width);
            for (int w = m.wrapX ? -1 : 0; w <= (m.wrapX ? 1 : 0) && !met; ++w) {
                const Pt q{e.p.x + w * period, e.p.y};
                auto lo = std::lower_bound(byX.begin(), byX.end(), q.x - 0.5f,
                                           [&](uint32_t a, float x) { return ends[a].p.x < x; });
                for (auto it = lo; it != byX.end() && ends[*it].p.x <= q.x + 0.5f && !met; ++it)
                    if (ends[*it].decal != e.decal && len(ends[*it].p - q) <= 0.5f) met = true;
            }
            // a branch that merges into its plot's through-line ends on that line (style Line): a join, not a loose end
            for (size_t si = 0; si < segs.size() && !met; ++si) {
                const Seg& sg = segs[si];
                if (sg.decal == e.decal || r.owner[sg.decal] != i) continue;
                const Pt ab = sg.b - sg.a;
                const float l2 = ab.x * ab.x + ab.y * ab.y;
                float t = l2 > 0 ? ((e.p.x - sg.a.x) * ab.x + (e.p.y - sg.a.y) * ab.y) / l2 : 0.0f;
                t = (std::max)(0.0f, (std::min)(1.0f, t));
                if (len(e.p - (sg.a + ab * t)) <= 0.75f) met = true;
            }
            if (!met) {   // ticket 5241: an end on the bank of a river crossing of its plot (riverCuts), not an overshoot
                const int px = static_cast<int>(i % m.width), py = static_cast<int>(i / m.width);
                bool bank = false;
                for (int d = 0; d < kDirs && !bank; ++d)
                    if (waterwayOn(m, px, py, d) && len(e.p - (Pt{sx, sy * kIsoY} + Pt{kOffX[d], kOffY[d]} * 0.5f)) <= kRiverEndReach)
                        bank = true;
                if (bank) {
                    ++lc.riverEnds;
                    continue;
                }
            }
            if (!met) {
                if (!lc.overshoots) {
                    lc.firstOvershoot[0] = e.p.x;
                    lc.firstOvershoot[1] = e.p.y;
                    lc.firstOvershootPlot = i;
                }
                ++lc.overshoots;
            }
        }
    }
    std::unordered_map<uint64_t, std::vector<uint32_t>> grid;
    auto cellKey = [](float x, float y) {
        return (static_cast<uint64_t>(static_cast<uint32_t>(static_cast<int32_t>(std::floor(x / 32)) + 1000000)) << 32) |
               static_cast<uint32_t>(static_cast<int32_t>(std::floor(y / 32)) + 1000000);
    };
    for (uint32_t i = 0; i < segs.size(); ++i) {
        const float x0 = (std::min)(segs[i].a.x, segs[i].b.x), x1 = (std::max)(segs[i].a.x, segs[i].b.x);
        const float y0 = (std::min)(segs[i].a.y, segs[i].b.y), y1 = (std::max)(segs[i].a.y, segs[i].b.y);
        for (float x = std::floor(x0 / 32) * 32; x <= x1; x += 32)
            for (float y = std::floor(y0 / 32) * 32; y <= y1; y += 32) grid[cellKey(x, y)].push_back(i);
    }
    auto cross = [](Pt a, Pt b, Pt c, Pt d) {
        auto cr = [](Pt o, Pt p, Pt q) { return (p.x - o.x) * (q.y - o.y) - (p.y - o.y) * (q.x - o.x); };
        const float d1 = cr(c, d, a), d2 = cr(c, d, b), d3 = cr(a, b, c), d4 = cr(a, b, d);
        const float eps = 1e-2f;
        return ((d1 > eps && d2 < -eps) || (d1 < -eps && d2 > eps)) && ((d3 > eps && d4 < -eps) || (d3 < -eps && d4 > eps));
    };
    for (auto& kv : grid) {
        const std::vector<uint32_t>& v = kv.second;
        for (size_t i = 0; i < v.size(); ++i)
            for (size_t j = i + 1; j < v.size(); ++j) {
                const Seg& a = segs[v[i]];
                const Seg& b = segs[v[j]];
                if (a.decal == b.decal) continue;   // pieces of one plot meet at its pass point by design
                if (cross(a.a, a.b, b.a, b.b)) ++lc.crossings;
            }
    }
    // the straight-first rule: curved stretches and their length; runs that stop straight inside a cluster
    double total = 0, curved = 0;
    const float kCurveDegPerSample = 0.75f;
    for (size_t k = 0; k + 1 < r.lineStart.size() && k < r.owner.size(); ++k) {
        std::vector<Pt> pts;
        for (uint32_t j = r.lineStart[k]; j < r.lineStart[k + 1]; ++j)
            if (!std::isnan(r.lines[2 * j])) pts.push_back(Pt{r.lines[2 * j], r.lines[2 * j + 1]});
        if (pts.size() < 2) continue;
        // resample every 2 iso samples so that the turn per sample does not depend on the point spacing
        std::vector<Pt> q;
        std::vector<float> arc;
        resample(pts, 2.0f, q, arc);
        float run = 0;
        for (size_t i = 1; i + 1 < q.size(); ++i) {
            const float l1 = len(q[i] - q[i - 1]), l2 = len(q[i + 1] - q[i]);
            total += l1;
            const Pt u = unit(q[i] - q[i - 1]), v = unit(q[i + 1] - q[i]);
            const float turn = std::acos((std::max)(-1.0f, (std::min)(1.0f, u.x * v.x + u.y * v.y))) * 57.29578f;
            if (turn / (0.5f * (l1 + l2)) > kCurveDegPerSample) {
                run += l1;
                curved += l1;
            } else {
                if (run > curveMax) ++lc.longCurves;
                lc.maxCurve = (std::max)(lc.maxCurve, run);
                run = 0;
            }
        }
        if (q.size() >= 2) total += len(q.back() - q[q.size() - 2]);
        if (run > curveMax) ++lc.longCurves;
        lc.maxCurve = (std::max)(lc.maxCurve, run);
        if (!net) continue;
        const uint32_t i = r.owner[k];
        const uint8_t e = net->edges.size() == m.plots.size() ? net->edges[i] : 0;
        int degree = 0;
        for (int d = 0; d < kDirs; ++d) degree += (e >> d) & 1;
        if (degree != 1 || m.plots[i].city) continue;   // a city is a hub: its spokes end at its centre
        bool leftOut = false;
        for (int d = 0; d < kDirs; ++d) {
            int nx, ny;
            if (!(e & (1u << d)) && neighbour(m, static_cast<int>(i % m.width), static_cast<int>(i / m.width), d, nx, ny) &&
                m.plots[static_cast<size_t>(ny) * m.width + nx].band != kBandNone)
                leftOut = true;
        }
        if (!leftOut) continue;
        {   // ticket 5763: a road led on to the river's bank beside a left-out neighbour stops there on purpose
            float sx, sy;
            plotCentre(m, static_cast<int>(i % m.width), static_cast<int>(i / m.width), sx, sy);
            bool bank = false;
            for (int d = 0; d < kDirs && !bank; ++d)
                bank = !(e & (1u << d)) && waterwayOn(m, static_cast<int>(i % m.width), static_cast<int>(i / m.width), d) &&
                       len(q.back() - (Pt{sx, sy * kIsoY} + Pt{kOffX[d], kOffY[d]} * 0.5f)) <= kRiverEndReach;
            if (bank) continue;
        }
        // the last 12 iso samples of the piece (it runs from the edge's middle into the plot)
        float back = 0, turnSum = 0;
        for (size_t j = q.size() - 1; j >= 2 && back < 12.0f; --j) {
            const Pt u = unit(q[j - 1] - q[j - 2]), v = unit(q[j] - q[j - 1]);
            turnSum += std::acos((std::max)(-1.0f, (std::min)(1.0f, u.x * v.x + u.y * v.y))) * 57.29578f;
            back += len(q[j] - q[j - 1]);
        }
        if (turnSum < 10.0f) ++lc.abruptEnds;
    }
    lc.straightShare = total > 0 ? static_cast<float>(1.0 - curved / total) : 0.0f;
    return lc;
}

// ---------------------------------------------------------------------------------------------------------------------
// the trees' cut mask

Status RoadFootprint::build(const MapIn& m, const RoadDecals& r, const float worldRect[4], float margin, const LayoutOptions* o)
{
    width_ = height_ = wordsPerRow_ = 0;
    bits_.clear();
    cellsSet_ = hash_ = 0;
    if (!finite4(worldRect) || worldRect[2] < 0 || worldRect[3] < 0 || worldRect[2] < worldRect[0] || worldRect[3] < worldRect[1])
        return Status::fail(Err::BadLayout, "RoadFootprint: the world rectangle is not finite or empty");
    if (!(margin >= 0 && margin <= 16)) return Status::fail(Err::BadLayout, "RoadFootprint: margin outside 0 .. 16");
    if (r.owner.size() != r.decals.size() || (r.lineStart.size() != r.decals.size() + 1 && !(r.decals.empty() && r.lineStart.empty())))
        return Status::fail(Err::BadLayout, "RoadFootprint: the decals' tables disagree in length");
    const uint32_t w = (static_cast<uint32_t>(worldRect[2]) >> 1) + 1, h = (static_cast<uint32_t>(worldRect[3]) >> 1) + 1;
    if (w > 16384 || h > 16384) return Status::fail(Err::BadLayout, "RoadFootprint: more than 16384 cells on an axis");
    const uint32_t wpr = (w + 63) / 64;
    std::vector<uint64_t> bits(static_cast<size_t>(wpr) * h, 0);
    for (size_t k = 0; k < r.decals.size(); ++k) {
        if (r.owner[k] >= m.plots.size()) return Status::fail(Err::BadLayout, "RoadFootprint: an owner outside the map");
        // ticket 0892: a pillaged plot cuts as its intact band (the pillage neither shows nor hides trees)
        const Band band = intactBand(static_cast<Band>(m.plots[r.owner[k]].band));
        const float reach = (o ? drawnHalfWidth(band, *o) : bandLook(band).halfWidth) + margin;   // 0807: the drawn width
        Pt prev{0, 0};
        bool have = false;
        for (uint32_t j = r.lineStart[k]; j < r.lineStart[k + 1]; ++j) {
            if (2ull * j + 1 >= r.lines.size()) return Status::fail(Err::BadLayout, "RoadFootprint: a line past its table");
            const float px = r.lines[2 * j], py = r.lines[2 * j + 1];
            if (std::isnan(px)) {
                have = false;
                continue;
            }
            const Pt cur{px, py};
            if (have) {
                // the segment prev..cur (iso), and every cell whose sample point (2 col, 2 row) is within reach of it
                const float x0 = (std::min)(prev.x, cur.x) - reach, x1 = (std::max)(prev.x, cur.x) + reach;
                const float y0 = ((std::min)(prev.y, cur.y) - reach) / kIsoY, y1 = ((std::max)(prev.y, cur.y) + reach) / kIsoY;
                const int32_t c0 = (std::max)(0, static_cast<int32_t>(std::floor(x0 / 2)));
                const int32_t c1 = (std::min)(static_cast<int32_t>(w) - 1, static_cast<int32_t>(std::ceil(x1 / 2)));
                const int32_t r0 = (std::max)(0, static_cast<int32_t>(std::floor(y0 / 2)));
                const int32_t r1 = (std::min)(static_cast<int32_t>(h) - 1, static_cast<int32_t>(std::ceil(y1 / 2)));
                const Pt ab = cur - prev;
                const float l2 = ab.x * ab.x + ab.y * ab.y;
                for (int32_t row = r0; row <= r1; ++row)
                    for (int32_t col = c0; col <= c1; ++col) {
                        const Pt p{2.0f * col, 2.0f * row * kIsoY};
                        float t = l2 > 0 ? ((p.x - prev.x) * ab.x + (p.y - prev.y) * ab.y) / l2 : 0.0f;
                        t = (std::max)(0.0f, (std::min)(1.0f, t));
                        if (len(p - (prev + ab * t)) <= reach)
                            bits[static_cast<size_t>(row) * wpr + (static_cast<uint32_t>(col) >> 6)] |= uint64_t(1) << (col & 63);
                    }
            }
            prev = cur;
            have = true;
        }
    }
    uint64_t hsh = kFnvBasis, set = 0;
    hsh = fnvAdd(hsh, &w, sizeof w);
    hsh = fnvAdd(hsh, &h, sizeof h);
    for (uint64_t v : bits) {
        hsh = fnvAdd(hsh, &v, sizeof v);
        uint64_t x = v;
        while (x) {
            x &= x - 1;
            ++set;
        }
    }
    width_ = w;
    height_ = h;
    wordsPerRow_ = wpr;
    bits_.swap(bits);
    cellsSet_ = set;
    hash_ = hsh;
    return Status::Ok();
}

bool RoadFootprint::cell(int32_t col, int32_t row) const
{
    if (col < 0 || row < 0 || static_cast<uint32_t>(col) >= width_ || static_cast<uint32_t>(row) >= height_) return false;
    return (bits_[static_cast<size_t>(row) * wordsPerRow_ + (static_cast<uint32_t>(col) >> 6)] >> (col & 63)) & 1;
}

uint8_t RoadFootprint::bitsAt(float worldX, float worldY) const
{
    const forest::CutCell c = forest::cutCell(worldX, worldY, ox_, oy_);
    return cell(c.col, c.row) ? kRoadFootprintBit : 0;
}

// ---------------------------------------------------------------------------------------------------------------------
// bridges (ticket 0808)

bool edgeCrossing(const MapIn& m, const Network& n, const LayoutOptions& o, int x, int y, float cx, float cy, int d,
                  float& isoX, float& isoY, float& dirX, float& dirY)
{
    if (d < 0 || d >= kDirs || x < 0 || y < 0 || static_cast<uint32_t>(x) >= m.width || static_cast<uint32_t>(y) >= m.height ||
        n.width != m.width || n.height != m.height || n.edges.size() != m.plots.size() || m.plots.size() != static_cast<size_t>(m.width) * m.height)
        return false;
    if (!(n.edges[static_cast<size_t>(y) * m.width + x] & (1u << d))) return false;
    int nx, ny;
    if (!neighbour(m, x, y, d, nx, ny)) return false;
    const Ctx c{m, n, o};
    std::vector<Pt> a;
    halfEdge(c, x, y, Pt{cx, cy}, d, 24, a);
    if (a.size() < 2) return false;
    const Pt mid = a.back();
    const Pt dir = unit(mid - a[a.size() - 2]);
    isoX = mid.x;
    isoY = mid.y;
    dirX = dir.x;
    dirY = dir.y;
    return std::isfinite(isoX) && std::isfinite(isoY);
}

Status fitBridgeMesh(const uint8_t* vb, size_t bytes, uint32_t stride, BridgeFit& out)
{
    out = BridgeFit();
    if (!vb || (stride != 20 && stride != 32) || !bytes || bytes % stride)
        return Status::fail(Err::BadLayout, "fitBridgeMesh: no data, or a vertex buffer not of stride 20 or 32");
    const size_t nv = bytes / stride;
    std::vector<float> px(nv), py(nv), pz(nv);
    for (size_t i = 0; i < nv; ++i) {
        const uint8_t* p = vb + i * stride;
        float v[3];
        if (stride == 20) {
            for (int k = 0; k < 3; ++k) {
                uint16_t h;
                std::memcpy(&h, p + 2 * k, 2);
                v[k] = bake::halfToFloat(h);
            }
        } else {
            std::memcpy(v, p, 12);
        }
        if (!std::isfinite(v[0]) || !std::isfinite(v[1]) || !std::isfinite(v[2]))
            return Status::fail(Err::BadLayout, "fitBridgeMesh: a position is not finite");
        px[i] = v[0];
        py[i] = v[1];
        pz[i] = v[2];
    }
    double mx = 0, my = 0, mz = 0;
    for (size_t i = 0; i < nv; ++i) {
        mx += px[i];
        my += py[i];
        mz += pz[i];
    }
    mx /= nv;
    my /= nv;
    mz /= nv;
    double sxx = 0, sxy = 0, syy = 0;
    for (size_t i = 0; i < nv; ++i) {
        const double dx = px[i] - mx, dy = py[i] - my;
        sxx += dx * dx;
        sxy += dx * dy;
        syy += dy * dy;
    }
    const double th = 0.5 * std::atan2(2.0 * sxy, sxx - syy);
    double ax = std::cos(th), ay = std::sin(th);
    if (ax < 0 || (ax == 0 && ay < 0)) {
        ax = -ax;
        ay = -ay;
    }
    double a0 = 1e30, a1 = -1e30, b0 = 1e30, b1 = -1e30;
    for (size_t i = 0; i < nv; ++i) {
        const double a = px[i] * ax + py[i] * ay, b = -px[i] * ay + py[i] * ax;
        a0 = (std::min)(a0, a);
        a1 = (std::max)(a1, a);
        b0 = (std::min)(b0, b);
        b1 = (std::max)(b1, b);
    }
    const double am = 0.5 * (a0 + a1), bm = 0.5 * (b0 + b1);
    BridgeFit f;
    f.cx = static_cast<float>(am * ax - bm * ay);
    f.cy = static_cast<float>(am * ay + bm * ax);
    f.cz = static_cast<float>(mz);
    f.ax = static_cast<float>(ax);
    f.ay = static_cast<float>(ay);
    f.length = static_cast<float>(a1 - a0);
    f.width = static_cast<float>(b1 - b0);
    f.vertices = static_cast<uint32_t>(nv);
    if (!(f.length > f.width))
        return Status::fail(Err::BadLayout, "fitBridgeMesh: the mesh has no long axis (length " + std::to_string(f.length) +
                                                ", width " + std::to_string(f.width) + ")");
    out = f;
    return Status::Ok();
}

BridgePlacement placeBridge(const MapIn& m, const Network& n, const LayoutOptions& o, const float rowsIn[16],
                            const BridgeFit& fit, float ox, float oy)
{
    BridgePlacement p;
    for (int k = 0; k < 16; ++k) p.rows[k] = rowsIn[k];
    if (!m.width || !m.height || m.plots.size() != static_cast<size_t>(m.width) * m.height || n.edges.size() != m.plots.size() ||
        n.width != m.width || n.height != m.height)
        return p;
    for (int k = 0; k < 16; ++k)
        if (!std::isfinite(rowsIn[k])) return p;
    const float* r = rowsIn;
    // the mesh's centre and long axis in the world (row vectors: world = x row0 + y row1 + z row2 + row3)
    const float wx = fit.cx * r[0] + fit.cy * r[4] + fit.cz * r[8] + r[12];
    const float wy = fit.cx * r[1] + fit.cy * r[5] + fit.cz * r[9] + r[13];
    const Pt h = unit(Pt{fit.ax * r[0] + fit.ay * r[4], fit.ax * r[1] + fit.ay * r[5]});
    const Pt I{wx + ox, wy + oy};
    if (!std::isfinite(I.x) || !std::isfinite(I.y)) return p;
    // the plot whose centre is nearest a point (column unwrapped: the bridge's own wrap copy); false off the map
    const float cs = columnShift(m);   // ticket 5850: the field's margin columns on a map that does not wrap
    auto plotCentreOf = [cs](int x, int y) {
        return Pt{64.0f * static_cast<float>(x) + 32.0f + 32.0f * static_cast<float>(y & 1) + cs, (64.0f * static_cast<float>(y) + 128.0f) * kIsoY};
    };
    auto nearestPlot = [&](const Pt& P, int& ox_, int& oy_) {
        const int ry = static_cast<int>(std::floor((P.y / kIsoY - 128.0f) / 64.0f + 0.5f));
        float best = (std::numeric_limits<float>::max)();
        bool found = false;
        for (int y = ry - 1; y <= ry + 1; ++y) {
            if (y < 0 || y >= static_cast<int>(m.height)) continue;
            const float rowOff = 32.0f + 32.0f * static_cast<float>(y & 1) + cs;
            const int cg = static_cast<int>(std::floor((P.x - rowOff) / 64.0f + 0.5f));
            for (int x = cg - 1; x <= cg + 1; ++x) {
                if (!m.wrapX && (x < 0 || x >= static_cast<int>(m.width))) continue;
                const Pt Cc = plotCentreOf(x, y);
                const float d2 = (Cc.x - P.x) * (Cc.x - P.x) + (Cc.y - P.y) * (Cc.y - P.y);
                if (d2 < best) {
                    best = d2;
                    ox_ = x;
                    oy_ = y;
                    found = true;
                }
            }
        }
        return found;
    };
    // then the plot's edge middle nearest the bridge's centre
    int bx = 0, by = 0;
    if (!nearestPlot(I, bx, by)) return p;
    Pt C = plotCentreOf(bx, by);
    int xw = m.wrapX ? wrapX(m, bx) : bx;
    int bd = -1, qx = 0, qy = 0;
    float bdist = (std::numeric_limits<float>::max)();
    for (int d = 0; d < kDirs; ++d) {
        int nx, ny;
        if (!neighbour(m, xw, by, d, nx, ny)) continue;
        const Pt mid = C + Pt{kOffX[d] * 0.5f, kOffY[d] * 0.5f};
        const float dd = len(I - mid);
        if (dd < bdist) {
            bdist = dd;
            bd = d;
            qx = nx;
            qy = ny;
        }
    }
    if (bd < 0) return p;
    if (bdist > kBridgeEdgeReach) {
        // ticket 0913: the centre lies inside a plot, away from every edge middle (the EXE's random layout can put a deck
        // there). Fit by the deck's two ends: the ends of its long axis on two neighbouring plots name the edge it spans;
        // otherwise there is no crossing of ours to put it on, and keeping it at the EXE's place would show a deck off our
        // roads (city-renderer.md 13.13), so it is dropped.
        p.byEnds = true;
        p.edgeDist = bdist;
        p.action = BridgeAction::Drop;
        const float hl = 0.5f * fit.length;
        Pt E[2];
        for (int e = 0; e < 2; ++e) {
            const float s = e ? hl : -hl;
            const float mx = fit.cx + fit.ax * s, my = fit.cy + fit.ay * s;
            E[e] = Pt{mx * r[0] + my * r[4] + fit.cz * r[8] + r[12] + ox, mx * r[1] + my * r[5] + fit.cz * r[9] + r[13] + oy};
            if (!std::isfinite(E[e].x) || !std::isfinite(E[e].y)) return p;
        }
        int ax = 0, ay = 0, ex = 0, ey = 0;
        if (!nearestPlot(E[0], ax, ay) || !nearestPlot(E[1], ex, ey)) return p;
        const Pt CA = plotCentreOf(ax, ay), CB = plotCentreOf(ex, ey);
        const int axw = m.wrapX ? wrapX(m, ax) : ax;
        int ed = -1, enx = 0, eny = 0;
        for (int d = 0; d < kDirs; ++d) {
            int nx, ny;
            if (!neighbour(m, axw, ay, d, nx, ny)) continue;
            if (len(CA + Pt{kOffX[d], kOffY[d]} - CB) < 1.0f) {
                ed = d;
                enx = nx;
                eny = ny;
                break;
            }
        }
        if (ed < 0) return p;   // both ends on one plot, or on plots that are not neighbours
        bx = ax;
        by = ay;
        C = CA;
        xw = axw;
        bd = ed;
        qx = enx;
        qy = eny;
        bdist = len(I - (C + Pt{kOffX[bd] * 0.5f, kOffY[bd] * 0.5f}));
    }
    const uint64_t ka = (static_cast<uint64_t>(by) * m.width + xw) * 6 + bd;
    const uint64_t kb = (static_cast<uint64_t>(qy) * m.width + qx) * 6 + (bd + 3) % 6;
    const uint64_t key = (std::min)(ka, kb);
    p.edgeKey = key + 1;
    p.plot = static_cast<uint32_t>(key / 6);
    p.dir = static_cast<uint8_t>(key % 6);
    p.edgeDist = bdist;
    float X, Y, dx, dy;
    if (!edgeCrossing(m, n, o, xw, by, C.x, C.y, bd, X, Y, dx, dy)) {
        p.action = BridgeAction::Drop;
        return p;
    }
    // the smaller turn that lays the mesh's axis on our heading
    double turn = std::atan2(static_cast<double>(dy), static_cast<double>(dx)) - std::atan2(static_cast<double>(h.y), static_cast<double>(h.x));
    const double pi = 3.14159265358979323846;
    while (turn > pi / 2) turn -= pi;
    while (turn <= -pi / 2) turn += pi;
    const float c = static_cast<float>(std::cos(turn)), s = static_cast<float>(std::sin(turn));
    const float tx = X - ox, ty = Y - oy;   // our crossing in the world
    float* q = p.rows;
    for (int i = 0; i < 3; ++i) {   // R' = R Rz (row vectors: rotate after the mesh's own rows)
        const float a = r[4 * i], b = r[4 * i + 1];
        q[4 * i] = a * c - b * s;
        q[4 * i + 1] = a * s + b * c;
    }
    const float ex = r[12] - wx, ey = r[13] - wy;   // row 3: the old origin about the old centre, turned, onto our crossing
    q[12] = ex * c - ey * s + tx;
    q[13] = ex * s + ey * c + ty;
    // ticket 0807: a city connection drawn wider (or as two lanes, as wide together) gets a deck as much wider: the mesh
    // scaled across our heading, about our crossing, by the larger of the two plots' drawn half width over the band's own
    // (1 for every plain band and for the defaults: the rows as before, bit for bit)
    // (ticket 5169: each plot's band as its piece on this edge is drawn: a branch off a connection is plain)
    float k = 1.0f;
    const Ctx bc{m, n, o};
    const Band ba = edgeBand(bc, xw, by, bd);
    const Band bb = edgeBand(bc, qx, qy, (bd + 3) % 6);
    for (Band b : {ba, bb})
        if (bandLook(b).halfWidth > 0) k = (std::max)(k, drawnHalfWidth(b, o) / bandLook(b).halfWidth);
    if (k != 1.0f) {
        const float nx = -dy, ny = dx, e = k - 1.0f;   // S = I + (k - 1) n n^T across the heading (n a unit vector)
        const float s00 = 1.0f + e * nx * nx, s01 = e * nx * ny, s11 = 1.0f + e * ny * ny;
        for (int i = 0; i < 3; ++i) {   // R'' = R' S (row vectors: the scale after the turn); z untouched
            const float a = q[4 * i], b = q[4 * i + 1];
            q[4 * i] = a * s00 + b * s01;
            q[4 * i + 1] = a * s01 + b * s11;
        }
        const float ux = q[12] - tx, uy = q[13] - ty;   // the origin about our crossing, scaled likewise
        q[12] = tx + ux * s00 + uy * s01;
        q[13] = ty + ux * s01 + uy * s11;
    }
    p.deckScale = k;
    p.action = BridgeAction::Move;
    p.shift = len(Pt{tx - wx, ty - wy});
    p.turnDeg = static_cast<float>(turn * 180.0 / pi);
    return p;
}

}  // namespace roads
}  // namespace extras
}  // namespace c5r
