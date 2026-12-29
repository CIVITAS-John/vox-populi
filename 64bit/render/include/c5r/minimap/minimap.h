// c5r/minimap/minimap.h - the minimap panel picture drawn by the server (epic 0377, ticket 5202).
//
// What it rests on: research/05-graphics-composition/minimap-server.md section 2 (the EXE's Minimap render described in
// words: 2.1 objects and sizes, 2.2 the view step, 2.3 the layers, 2.4 the cell polygons and curved edges, 2.5 dots and
// mountains, 2.6 the camera frame, 2.7 the redraw word, 2.9 the shader passes) and section 3 (this module, its tests and
// its numbers). Own code written from those descriptions of behaviour (D83); the seven Minimap textures are read from
// the player's install at run time (c5r::gamefs), never committed.
//
// Why on the CPU: the picture is 320 x 190 texels, the layers are a few thousand triangles, and a CPU raster gives the
// same bytes on every machine (tests compare texel by texel); the server copies the result into the shared texture
// (UpdateSubresource / Map) only when the sequence number moved. A full redraw of the huge save is a few ms of one core
// [I: not timed on the workstation, D106].
//
// The pass is stateless about the game: the caller (the server, ticket 5203) fills Inputs from the feed and the camera
// block each frame and calls Minimap::update(). FR2: the picture is kept in two cached levels below the camera frame:
// layers 0-6 (water, coast, land, territory, ice, rivers), redrawn only when the terrain classes, owners, colours, river
// bits, ice, the box or a size changed; and layers 7-8 (sprites, fog) over them, redrawn when the fog, the cities or the
// dots (a ping's blink) changed. A camera move recomposes only the frame. Counters say which (Counters).
//
// Conventions: world units as the EXE's plot centres (64 per column, y up = north, centred: plot (x, y) at
// (64 q + 32 r + 32 - ox, 55.4256 r - oy), q = x - (y >> 1), r = y). Output: R8G8B8A8_UNORM rows top-down, the "Minimap"
// target's format (2.1: RGBA8 [L]); alpha 255 everywhere [I: the target's alpha after blending was not read].
// Errors: every call that can fail returns a c5r::Status; nothing throws. A missing texture fails (no stand-in, D118).
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "c5r/status.h"

namespace c5r { namespace gamefs { class GameFiles; } }

namespace c5r { namespace minimap {

const int kMaxPlayers = 64;
const int kMaxViews = 4;
const uint32_t kFileMagic = 0x4D4D3543u;   // 'C5MM': the inputs' file form (section 3.4)
const uint32_t kFileVersion = 2;           // ticket 5207: 2 adds the River mesh after the ice; version 1 is still read
const uint32_t kFileVersionShore = 3;      // ticket 5946: 2 and the shoreline after it, written only when one is given

struct Vec2 { float x = 0, y = 0; };

// The drawn size from the EXE's MinimapTextureBroadcast (handle, width, height, paddingX) and the drawn width the
// EXE computed at game start (2.1). drawnWidth = width - 2 paddingX for every value seen.
struct Panel {
    int width = 320, height = 190;
    int paddingX = 0;
    int drawnWidth = 320;
};

// The map grid. gridWorldW / gridWorldH: the grid record's world size (2.1: read, not computed; the grid has 2 margin
// rows north and south, so 64 W x 0.866 x 64 (H + 4): the huge 128 x 80 save 8192 x 4655.6, minimap-server.md 4.11).
// ox, oy: the PLOT-CENTRE offsets of the rule above (W x 32, H x 27.7128 by default, setDefaults()). The grid record's own
// oy is oy + kGridMarginRows rows ((H + 4) x 27.71): a caller with the grid's values subtracts its hex-to-world y
// translation (srvrender::MinimapFillMap); the map rectangle (2.1) is centred on (ox, oy + kGridMarginRows x 55.4256).
const int kGridMarginRows = 2;
struct MapInfo {
    int width = 0, height = 0;
    bool wrapX = true;
    float gridWorldW = 0, gridWorldH = 0;
    float ox = 0, oy = 0;
    void setDefaults();   // gridWorldW/H = 64 W x 55.4256 (H + 4) when 0, ox, oy from W and H when 0
};

// The active block's box of explored plots, as the EXE keeps it (a wrapping box may run below 0 or past W - 1).
struct Box { int lowCol = 0, lowRow = 0, highCol = 0, highRow = 0; };

enum TerrainClass : uint8_t { kLand = 0, kCoast = 1, kOcean = 2 };   // 2.1: coast and lakes 1, ocean 2, all else 0
enum PlotFlag : uint8_t { kMountain = 1u << 0, kExplored = 1u << 1 };
// Plot::riverEdges: the plot's own river edges (the feed's PlotRecord::riverEdges): bit 0 the east edge (W of river),
// bit 1 the south-east edge (NW of river), bit 2 the south-west edge (NE of river).
enum RiverEdge : uint8_t { kRiverE = 1u << 0, kRiverSE = 1u << 1, kRiverSW = 1u << 2 };

struct Plot {                  // 4 bytes, the file form's record
    uint8_t terrainClass = kOcean;
    uint8_t flags = 0;          // PlotFlag
    int8_t owner = -1;          // the plot's owner as the EXE's cell holds it (only land cells get one, 2.3)
    uint8_t riverEdges = 0;     // RiverEdge
};

struct PlayerColours {         // 2.1: colour A (dots) and B (territory), RGBA bytes; a city-state's two are swapped
    uint8_t a[4] = {0, 0, 0, 255};
    uint8_t b[4] = {0, 0, 0, 255};
};

struct City { int plot = -1; int owner = -1; };   // one per city the EXE's list holds (2.5), in list order

// One entry of the dot list (2.5: notification pings and the selected-unit dot), as drawn now: alpha 255 or 0 (blink).
struct Dot {
    int plot = -1;
    uint8_t rgba[4] = {255, 255, 0, 255};
    float size = 1.0f;          // the call's size factor (x the dot half size)
};

// The camera frame: per view the four ground corners (2.6: 0 near-left, 1 far-left, 2 near-right, 3 far-right),
// world units. views = 0: no frame.
struct Frame {
    int views = 0;
    Vec2 corners[kMaxViews][4];
};

// Ticket 5946 (minimap-server.md 8): the two points a land / coast edge has in stock's edge database, from the live terrain's
// shoreline: the plot, its direction d (0 NE, 1 W, 2 SE), the points relative to the plot's centre in world units, the end
// at F(d) first. An edge without one keeps the quarter points.
struct ShoreEdge { int plot = -1; int d = 0; Vec2 p[2]; };

struct Inputs {
    Panel panel;
    MapInfo map;
    Box box;
    std::vector<Plot> plots;            // map.width x map.height, index y * width + x
    PlayerColours colours[kMaxPlayers];
    std::vector<City> cities;
    std::vector<Dot> dots;
    std::vector<Vec2> iceTriangles;     // the polar ice mesh as world triangles (3 per triangle); empty: no ice
    Frame frame;
    // Ticket 5207: the River system's mesh (RiverVisSystem's VB / IB, the water tap's river records; water-system.md 9.2)
    // as world triangles, drawn by layer 6 as the EXE does (2.3). riverMesh false (a version-1 file, a caller without
    // the tap): layer 6 draws the stand-in quads from Plot::riverEdges instead [I]. riverMesh true with no triangles: a
    // map without rivers.
    bool riverMesh = false;
    std::vector<Vec2> riverTriangles;
    // Ticket 5207: the caller's generation of iceTriangles and riverTriangles (both together). Not 0: update() compares
    // this number instead of the triangles' bytes (the huge save's ice is 10 MB, compared every tick otherwise); the
    // caller moves it whenever either list changes. 0: compared by content. Not in the file form.
    uint64_t meshKey = 0;
    // Ticket 5946: the shoreline (empty: quarter points everywhere); meshKey covers it as it covers the meshes. A list that
    // does not hold together (checkShoreline) is left out whole: the picture is drawn with the quarter points and
    // Minimap::shoreNote says why. shoreError: why a file's list was not taken (decodeInputs), else empty.
    std::vector<ShoreEdge> shoreline;
    std::string shoreError;
};

// Checks an Inputs for drawing (BadLayout with the field named): sizes, counts, ranges, finite numbers.
Status validate(const Inputs& in);
// The shoreline alone (count, plots, directions, points near their plot, finite). validate() does not call it: a bad
// shoreline costs the shoreline, not the picture.
Status checkShoreline(const Inputs& in);

// The view step (2.2): rectangle 0 from the box and, when the map wraps and it crosses the map's edge, rectangle 1.
struct ViewRects {
    int count = 0;
    float xmin[2] = {0, 0}, ymin[2] = {0, 0}, xmax[2] = {0, 0}, ymax[2] = {0, 0};
    int curvePoints = 2;                // N of step 4
};
ViewRects viewStep(const Inputs& in);
Vec2 plotCentre(const MapInfo& m, int col, int row);   // unwrapped column

// The ground corners of a camera (2.6): the rays through the four clip corners met with the plane z = groundZ. invView:
// the inverse view matrix, D3DX row-major with row vectors (the camera block's form); p00, p11: the projection's [0][0]
// and [1][1]. Returns false when a ray does not reach the plane.
bool groundCorners(const float invView[16], float p00, float p11, float groundZ, Vec2 out[4]);

// The dot list's clock (2.5): pings (yellow, 0.2 s on and off, 5 s) and the selected-unit dot (id 0, white, 0.5 s, no
// end), as the EXE keeps them. advance() returns true when an entry appeared, blinked or ended (a base redraw).
class DotList {
public:
    void ping(int id, int plot);                  // GameplayMinimapNotification
    void selectUnit(int plot);                    // GameplayMinimapUnitSelect
    void remove(int id);
    void set(int id, int plot, const uint8_t rgb[3], float period, float size, float length);   // the dot event
    bool advance(float seconds);
    void fill(std::vector<Dot>& out) const;       // list order, the current alpha
    size_t size() const { return entries_.size(); }
private:
    struct Entry { int id; int plot; uint8_t rgb[3]; float period, size, length, age; uint8_t alpha; };
    std::vector<Entry> entries_;
};

// The input file form 'C5MM' version 1 (section 3.4): the whole Inputs, little-endian, fixed layout.
std::vector<uint8_t> encodeInputs(const Inputs& in);
Status decodeInputs(const uint8_t* data, size_t size, Inputs& out);   // runs validate() too
Status writeInputs(const std::string& path, const Inputs& in);
Status readInputs(const std::string& path, Inputs& out);

// A texture as the pass samples it: RGBA8 mips, top level first.
struct Image { int w = 0, h = 0; std::vector<uint8_t> rgba; };
struct Texture { std::vector<Image> mips; bool ok() const { return !mips.empty(); } };

enum Tex { kTexWater, kTexShallow, kTexGrass, kTexCulture, kTexIce, kTexFog, kTexMountain, kTexCount };
const char* textureFile(Tex t);   // "minimapwater.dds", ... (2.1)

struct Textures {
    Texture t[kTexCount];
    // Reads the seven files from the game's file system (DDS: B8G8R8A8, B8G8R8X8, R8G8B8A8, BC1-BC3). NotFound names
    // the missing file.
    Status load(const gamefs::GameFiles& fs);
    // Test seam: one texture from RGBA8 pixels (mips made by 2 x 2 box averages).
    static Texture fromPixels(int w, int h, const std::vector<uint8_t>& rgba);
};
// DDS bytes to a Texture (the formats above; Unsupported otherwise).
Status decodeDds(const uint8_t* data, size_t size, Texture& out);

struct Options {
    bool srgbTextures = true;     // sample the textures through an sRGB view (2.3 note [I]; section 3 says which fits)
    int filterWeightBits = 8;     // the texture filter's weight precision (0: exact float; section 3 says which fits)
    float riverWidth = 10.0f;     // world units of the river quads (the River mesh is not an input: [I] stand-in)
    bool drawRivers = true;
};

struct Counters {
    uint64_t fullRedraws = 0;       // every layer redrawn (terrain classes, owners, colours, rivers, ice, box or size changed)
    uint64_t partialRedraws = 0;    // only the sprites and the fog over the cached lower layers (fog, cities, dots, blink)
    uint64_t frameOnlyRedraws = 0;  // only the camera frame recomposed over the cached base
    uint64_t unchanged = 0;         // update() calls with no change (no new sequence number)
};

class Minimap {
public:
    Status init(const Textures& tex, const Options& opt = Options());
    // Takes this frame's inputs. Returns Ok and sets *changed when a new picture was made (sequence() moved);
    // a failed validate() changes nothing.
    Status update(const Inputs& in, bool* changed = nullptr);
    // Forces the next update() to redraw the base (a device or load reset).
    void invalidate() { haveBase_ = false; }
    const std::vector<uint8_t>& rgba() const { return out_; }   // panel.width x panel.height x 4, top-down
    int width() const { return w_; }
    int height() const { return h_; }
    uint64_t sequence() const { return seq_; }
    const Counters& counters() const { return counters_; }
    const std::string& shoreNote() const { return shoreNote_; }   // ticket 5946: why the shoreline is not drawn ("": it is, or none was given)
    std::string statsLine() const;   // "minimap: seq S full F partial P frame-only R unchanged U"
private:
    void drawBase(const Inputs& in, bool redrawUnder);
    void drawFrame(const Inputs& in);
    Textures tex_;
    Options opt_;
    bool inited_ = false;
    bool haveBase_ = false;
    std::vector<uint8_t> underKey_, baseKey_, frameKey_;
    std::vector<Vec2> ice_;                   // the ice the cached lower layers were drawn with
    std::vector<Vec2> river_;                 // ticket 5207: the river mesh they were drawn with
    bool riverMesh_ = false;
    std::vector<ShoreEdge> shore_;            // ticket 5946: likewise the shoreline
    std::string shoreNote_;
    uint64_t meshKey_ = 0;                    // ticket 5207: Inputs::meshKey of those layers (0: by content)
    std::vector<uint8_t> under_, base_, out_; // layers 0-6; plus 7-8; plus the frame
    int w_ = 0, h_ = 0;
    uint64_t seq_ = 0;
    Counters counters_;
};

}} // namespace c5r::minimap
