// render/tests/units/prepare_rig.h - the scenes and renderers of the prepare tests (ticket 5240's rig, moved here by
// ticket 5250 so that test_prepare_phases.cpp and test_evaluate_range.cpp use the same ones; unchanged otherwise).
// Own code, 2026-12-06. Inputs (read only): the install (C5R_GAME_DIR), the EXE (C5R_EXE), the catalogue's database
// copy (C5R_UNITS_DB) and figure table, as test_pose_catalogue.cpp; a missing input skips.
#pragma once
#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "c5models/art.h"
#include "c5r/gamefs/gamefiles.h"
#include "c5r/unitanim/controller_pose.h"
#include "c5r/units/pose.h"
#include "c5r/units/units.h"
#include "units_mods.h"
#include "units_testkit.h"

using namespace c5r;
using namespace c5r::units;

namespace {

std::string env(const char* name, const std::string& def) {
    const char* v = std::getenv(name);
    return v && *v ? std::string(v) : def;
}

std::string sourceDir() {
    std::string f = __FILE__;
    size_t s = f.find_last_of("/\\");
    return s == std::string::npos ? std::string(".") : f.substr(0, s);
}

struct Inputs {
    gamefs::GameFiles files;
    c5m::SqliteTables db;
    std::vector<std::string> rows;   // the catalogue's distinct art rows, in file order
    std::wstring exe;
    Inputs() {
        const std::string game = ::c5r::test::gameDir();
        exe = gamefs::fromUtf8(::c5r::test::exePath());
        // 5401: the kept copy of F:/c5-64bit-work/0327/db/Civ5DebugDatabase.db (COMMON 16)
        const std::string dbPath = env("C5R_UNITS_DB", "F:/c5-64bit-work/keep/5401-test-inputs/unit-oracle/0327-db/Civ5DebugDatabase.db");
        const std::string catPath =
            env("C5R_UNITS_CATALOGUE", sourceDir() + "/../../../models/evidence/0041/4354/catalogue_figures.tsv");
        std::ifstream cat(gamefs::fromUtf8(catPath).c_str(), std::ios::binary);
        if (!cat) ::c5r::test::skip("catalogue text not found: " + catPath);
        std::set<std::string> seen;
        std::string line;
        while (std::getline(cat, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.compare(0, 5, "unit\t") != 0) continue;
            std::vector<std::string> f;
            std::stringstream ss(line);
            std::string x;
            while (std::getline(ss, x, '\t')) f.push_back(x);
            if (f.size() > 3 && seen.insert(f[3]).second) rows.push_back(f[3]);
        }
        if (rows.empty()) ::c5r::test::skip("no unit rows in " + catPath);
        rows.push_back("ART_DEF_UNIT_NOT_A_ROW_5240");   // a row that does not load (a resolve failure)
        if (!c5m::SqliteTables::available()) ::c5r::test::skip("winsqlite3.dll not available");
        c5m::Error e;
        if (!db.open(dbPath, &e)) ::c5r::test::skip("database not opened: " + dbPath + ": " + e.what);
        gamefs::GameFiles::Options o;
        o.extraLooseRoots = units_test::installModRoots(game);
        CHECK_OK(files.open(gamefs::fromUtf8(game), o));
    }
};

struct Rng {
    uint64_t s;
    explicit Rng(uint64_t seed) : s(seed * 0x9E3779B97F4A7C15ull + 0x5240) {}
    uint32_t next() {
        s ^= s << 13;
        s ^= s >> 7;
        s ^= s << 17;
        return static_cast<uint32_t>(s >> 11);
    }
    size_t below(size_t n) { return n ? next() % n : 0; }
    float uni() { return static_cast<float>(next() % 1000000u) / 1000000.0f; }
};

// Placement from the unit's seed: dead figures (the last ones), yaw and height per figure; seed 99 fails, seed 77
// gives one figure index past the art's figures.
class SeededPlacement : public PlacementSource {
public:
    UnitStatus place(const PlacementRequest& r, UnitPlacement& out) override {
        out = UnitPlacement();
        const uint32_t seed = r.unit->formation_seed;
        if (seed == 99) return UnitStatus::fail(UnitCode::PlacementFailed, "seed 99");
        out.figures = r.art->figures();
        const uint32_t dead = (seed % 3 == 0 && out.figures > 1) ? std::min(out.figures - 1, seed % 4) : 0;
        out.living = out.figures - dead;
        for (uint32_t f = 0; f < out.living; ++f) {
            FigurePlacement p;
            p.figure = static_cast<uint16_t>(seed == 77 && f + 1 == out.living ? out.figures : f);
            p.slot = static_cast<uint16_t>(f);
            p.x = r.unit->plot_x * 100.0f + 12.0f * f - 60.0f + static_cast<float>(seed % 7);
            p.y = r.unit->plot_y * 100.0f + 3.0f * f;
            p.z = 0.5f * f;
            p.yaw = 0.25f * static_cast<float>(f) + 0.01f * static_cast<float>(seed);
            out.placed.push_back(p);
        }
        out.yaw = 0.1f * static_cast<float>(seed % 5);
        return UnitStatus::Ok();
    }
};

// A source that does not split: ModulePose's rows() only.
class RowsOnly : public PoseSource {
public:
    explicit RowsOnly(ModulePose& m) : m_(m) {}
    UnitStatus rows(const PoseRequest& req, Float4 out[kPaletteBones * 3]) override { return m_.rows(req, out); }

private:
    ModulePose& m_;
};

// ---------------------------------------------------------------------------------------------- comparison
std::string diffPlans(const FramePlan& a, const FramePlan& b) {
    if (a.units.size() != b.units.size()) return "unit count " + std::to_string(a.units.size()) + " / " + std::to_string(b.units.size());
    if (a.blocks != b.blocks) return "blocks " + std::to_string(a.blocks) + " / " + std::to_string(b.blocks);
    if (std::memcmp(&a.water_level, &b.water_level, sizeof(float)) != 0) return "water level";
    for (size_t i = 0; i < a.units.size(); ++i) {
        const UnitPlan& x = a.units[i];
        const UnitPlan& y = b.units[i];
        const std::string at = "unit " + std::to_string(i) + " (id " + std::to_string(x.id) + "): ";
        if (x.player != y.player || x.id != y.id) return at + "key";
        if (x.status.code != y.status.code || x.status.text != y.status.text || x.status.warnings != y.status.warnings)
            return at + "status " + x.status.str() + " / " + y.status.str();
        const std::string ra = x.art ? x.art->art_row : std::string("<none>"), rb = y.art ? y.art->art_row : std::string("<none>");
        if (ra != rb) return at + "art " + ra + " / " + rb;
        const UnitPlacement& p = x.placement;
        const UnitPlacement& q = y.placement;
        if (p.figures != q.figures || p.living != q.living || p.placed.size() != q.placed.size() ||
            std::memcmp(&p.rootX, &q.rootX, sizeof(float)) != 0 || std::memcmp(&p.rootY, &q.rootY, sizeof(float)) != 0 ||
            std::memcmp(&p.yaw, &q.yaw, sizeof(float)) != 0)
            return at + "placement";
        for (size_t f = 0; f < p.placed.size(); ++f)
            if (p.placed[f].figure != q.placed[f].figure || p.placed[f].slot != q.placed[f].slot ||
                std::memcmp(&p.placed[f].x, &q.placed[f].x, 4 * sizeof(float)) != 0)
                return at + "placed figure " + std::to_string(f);
        if (x.first_block != y.first_block || x.blocks != y.blocks)
            return at + "first block / blocks " + std::to_string(x.first_block) + "/" + std::to_string(x.blocks) + " vs " +
                   std::to_string(y.first_block) + "/" + std::to_string(y.blocks);
        if (x.draws.size() != y.draws.size())
            return at + "draws " + std::to_string(x.draws.size()) + " / " + std::to_string(y.draws.size());
        for (size_t d = 0; d < x.draws.size(); ++d) {
            const MeshDraw& m = x.draws[d];
            const MeshDraw& n = y.draws[d];
            const std::string dat = at + "draw " + std::to_string(d) + ": ";
            if (m.model->gr2 != n.model->gr2 || m.mesh->index != n.mesh->index || m.mesh->name != n.mesh->name ||
                m.material != n.material || m.member != n.member)
                return dat + "mesh";
            if (m.blocks != n.blocks) return dat + "block numbers";
            if (m.cb0.size() != n.cb0.size() ||
                (!m.cb0.empty() && std::memcmp(m.cb0.data(), n.cb0.data(), m.cb0.size() * sizeof(Float4)) != 0))
                return dat + "cb0";
        }
    }
    if (a.palette.size() != b.palette.size()) return "palette size";
    for (size_t r = 0; r < a.palette.size(); ++r)
        if (std::memcmp(&a.palette[r], &b.palette[r], sizeof(Float4)) != 0)
            return "palette row " + std::to_string(r) + " (block " + std::to_string(r / kPaletteRows) + ")";
    return std::string();
}

// The reference plan with the units of `ids` (those that pass the resolve) failed in the evaluation: nothing of them
// kept, the later units' regions and block numbers moved down. Written from the plan alone (not from the product).
FramePlan withFailed(const FramePlan& ref, const std::set<int32_t>& ids, const UnitStatus& st) {
    FramePlan out = ref;
    out.palette.clear();
    uint32_t lowered = 0;
    for (UnitPlan& u : out.units) {
        if (!u.status.ok()) continue;
        const size_t from = static_cast<size_t>(u.first_block) * kPaletteRows;
        const size_t n = static_cast<size_t>(u.blocks) * kPaletteRows;
        if (ids.count(u.id)) {
            lowered += u.blocks;
            u.status = st;
            u.draws.clear();
            u.first_block = 0;
            u.blocks = 0;
            continue;
        }
        u.first_block -= lowered;
        for (MeshDraw& d : u.draws)
            for (uint32_t& b : d.blocks) b -= lowered;
        out.palette.insert(out.palette.end(), ref.palette.begin() + static_cast<ptrdiff_t>(from),
                           ref.palette.begin() + static_cast<ptrdiff_t>(from + n));
    }
    out.blocks = ref.blocks - lowered;
    return out;
}

// ---------------------------------------------------------------------------------------------- the rig
enum class Mode { Module, Controller, RowsOnly };

const char* kDroppedNote = "5240 test: refused as undecodable";

// One renderer with its own pose source (ModulePose with a loader that refuses one clip file as undecodable).
struct Side {
    UnitRenderer ur;
    std::unique_ptr<GameFilesProvider> prov;
    c5m::StringDatabase strings;
    std::unique_ptr<ModulePose> mod;
    std::unique_ptr<unitanim::ControllerPose> ctl;
    std::unique_ptr<RowsOnly> rowsOnly;
    void open(Inputs& in, Mode mode, bool reference, const std::string& dropped, PlacementSource* place) {
        CHECK_OK(ur.open(nullptr, in.files, in.db, in.exe));
        ur.setPrepareReference(reference);
        ur.setPlacementSource(place);
        prov.reset(new GameFilesProvider(in.files));
        CHECK_UNIT(loadStringDatabases(in.files.names(), *prov, strings), UnitCode::Ok);
        ClipFileLoader base = clipLoaderFromProvider(*prov, &strings);
        ClipFileLoader loader = [base, dropped](const std::string& name, c5m::FileInfo& out, bool& missing,
                                                std::string& why) {
            if (!dropped.empty() && name == dropped) {
                missing = false;
                why = name + ": " + kDroppedNote;
                return false;
            }
            return base(name, out, missing, why);
        };
        mod.reset(new ModulePose(loader));
        if (mode == Mode::Controller) {
            ctl.reset(new unitanim::ControllerPose(*mod));
            ur.setPoseSource(ctl.get());
        } else if (mode == Mode::RowsOnly) {
            rowsOnly.reset(new RowsOnly(*mod));
            ur.setPoseSource(rowsOnly.get());
        } else {
            ur.setPoseSource(mod.get());
        }
    }
};

// What the scene generator needs of an art row: per figure its member's clip files and some bone names.
struct RowInfo {
    bool loads = false;
    std::vector<std::vector<std::string>> clips;   // per figure (member order): the member's clip files
    std::vector<std::vector<std::string>> bones;   // per figure: up to 4 bone names of the model's first skeleton
};

struct Rig {
    Inputs& in;
    Mode mode;
    SeededPlacement place;
    Side ref, split;
    PlayerInput player;
    std::vector<RowInfo> info;
    std::string dropped;   // the clip file (lower-case basename) refused as undecodable
    size_t prepares = 0, drawn = 0, failed = 0, programs = 0;
    std::map<std::string, size_t> failures;   // by status code name

    Rig(Inputs& i, Mode md) : in(i), mode(md) {
        // a first renderer reads the art rows, picks the player colour and the dropped clip
        UnitRenderer probe;
        CHECK_OK(probe.open(nullptr, in.files, in.db, in.exe));
        std::vector<c5m::DbRow> pc;
        c5m::Error e;
        CHECK(in.db.rows("PlayerColors", {"Type"}, pc, &e));
        float rgba[4];
        for (auto& r : pc)
            if (!r.empty() && !r[0].null && probe.art().team_colour(r[0].text, rgba).ok()) {
                player.colour = r[0].text;
                break;
            }
        CHECK(!player.colour.empty());
        player.player = 0;
        info.resize(in.rows.size());
        for (size_t k = 0; k < in.rows.size(); ++k) {
            UnitInput u;
            u.player = 0;
            u.unit_type = "UNIT_CATALOGUE";
            u.art_row = in.rows[k];
            UnitArt art;
            std::vector<const UnitModel*> models;
            RowInfo& ri = info[k];
            ri.loads = probe.loadUnit(u, &player, art, models).ok() && models.size() == art.members.size();
            if (!ri.loads) continue;
            for (size_t m = 0; m < art.members.size(); ++m) {
                std::vector<std::string> clips, bones;
                for (const c5m::ResolvedAnimation& a : art.members[m].files.animations) {
                    clips.push_back(a.file.name);
                    const bool idle = std::find(a.ec.begin(), a.ec.end(), 1000) != a.ec.end() ||
                                      std::find(a.ec.begin(), a.ec.end(), 1520) != a.ec.end();
                    if (dropped.empty() && !idle && k % 7 == 3) dropped = c5m::basename_lower(a.file.name);
                }
                if (models[m]->file && !models[m]->file->skeletons.empty())
                    for (const c5m::Bone& b : models[m]->file->skeletons[0].bones) {
                        if (bones.size() >= 4) break;
                        bones.push_back(b.name);
                    }
                for (int c = 0; c < art.members[m].count; ++c) {
                    ri.clips.push_back(clips);
                    ri.bones.push_back(bones);
                }
            }
        }
        ref.open(in, mode, true, dropped, &place);
        split.open(in, mode, false, dropped, &place);
        std::printf("rig: %zu art rows (%zu load), dropped clip file %s\n", in.rows.size(),
                    static_cast<size_t>(std::count_if(info.begin(), info.end(), [](const RowInfo& r) { return r.loads; })),
                    dropped.c_str());
    }

    // A pool of 60 units (stable ids, so the controller's programs and the memo meet the same units frame after frame).
    std::vector<UnitInput> pool(Rng& rng) {
        std::vector<UnitInput> p;
        for (int32_t i = 0; i < 60; ++i) {
            UnitInput u;
            u.player = 0;
            u.id = 1000 + i;
            u.unit_type = "UNIT_CATALOGUE";
            u.art_row = in.rows[rng.below(in.rows.size())];
            u.plot_x = static_cast<int32_t>(rng.below(40));
            u.plot_y = static_cast<int32_t>(rng.below(30));
            u.formation_seed = static_cast<uint32_t>(rng.below(1000));
            if (i == 7) u.formation_seed = 99;   // placement fails
            if (i == 11) u.formation_seed = 77;  // the placement names a figure past the art's
            if (i == 13) u.player = 5;           // a player not in the scene
            if (i == 19) u.art_row = in.rows.back();   // an art row that does not load (NoArtRow)
            p.push_back(u);
        }
        return p;
    }

    const RowInfo* rowInfo(const UnitInput& u) const {
        for (size_t k = 0; k < in.rows.size(); ++k)
            if (in.rows[k] == u.art_row) return &info[k];
        return nullptr;
    }

    // The frame's changes to a unit: flags, fade, the figures' clips and times (module modes).
    void vary(UnitInput& u, Rng& rng, int frame) {
        u.flags = static_cast<uint8_t>(rng.below(3) == 0 ? kFlagFortified : 0u);
        u.fade_from = rng.below(4) == 0 ? 0.5f + 0.5f * rng.uni() : 1.0f;
        u.fade = rng.below(4) == 0 ? rng.uni() : 0.0f;
        u.figures.clear();
        const RowInfo* ri = rowInfo(u);
        if (!ri || !ri->loads) return;
        for (size_t f = 0; f < ri->clips.size(); ++f) {
            if (rng.below(3) == 0) continue;   // the default clip at t 0
            FigureInput fi;
            fi.figure = static_cast<uint16_t>(f);
            const size_t r = rng.below(200);
            if (r == 0) fi.clip = "Nope_5240";                                      // not named: ClipNotFound
            else if (r < 25 && !dropped.empty()) fi.clip = dropped;                 // dropped: the default clip drawn
            else if (!ri->clips[f].empty()) fi.clip = ri->clips[f][rng.below(ri->clips[f].size())];
            fi.t = 0.13f * static_cast<float>(frame) + 2.0f * rng.uni();
            u.figures.push_back(fi);
        }
        if (u.id == 1017 && frame % 5 == 0) {   // a figure index out of range in the input
            FigureInput bad;
            bad.figure = static_cast<uint16_t>(ri->clips.size() + 2);
            u.figures.push_back(bad);
        }
    }

    unitanim::PoseProgram program(Rng& rng, const RowInfo& ri, size_t fig, int frame) {
        unitanim::PoseProgram p;
        const std::vector<std::string>& clips = ri.clips[fig];
        auto sample = [&](const std::string& clip) {
            unitanim::PoseNode n;
            n.clip = clip;
            n.t = 0.11f * static_cast<float>(frame) + 2.5f * rng.uni();
            return n;
        };
        auto any = [&]() { return clips.empty() ? std::string("Nope_5240") : clips[rng.below(clips.size())]; };
        auto blendOf = [&](int a, int b, int mask) {
            unitanim::PoseNode n;
            n.kind = unitanim::PoseNode::Blend;
            n.a = a;
            n.b = b;
            n.w = rng.uni();
            n.mask = mask;
            return n;
        };
        auto bindingMask = [&]() {
            unitanim::TrackMaskWeights m;
            m.binding = "TrackMaskAIM_LAYER";
            m.default_weight = 0.5f;
            m.target_weight = 1.0f;
            return m;
        };
        const size_t r = rng.below(100);
        if (r < 30) {
            p.nodes.push_back(sample(any()));
        } else if (r < 48) {
            p.nodes = {sample(any()), sample(any()), blendOf(0, 1, -1)};
        } else if (r < 62) {
            unitanim::TrackMaskWeights m;
            m.default_weight = 0.25f;
            for (size_t b = 0; b < ri.bones[fig].size(); ++b) {
                m.bones.push_back(ri.bones[fig][b]);
                m.weights.push_back(0.2f * static_cast<float>(b + 1));
            }
            p.masks.push_back(m);
            p.nodes = {sample(any()), sample(any()), blendOf(0, 1, 0)};
        } else if (r < 78) {
            p.masks.push_back(bindingMask());
            p.nodes = {sample(any()), sample(any()), blendOf(0, 1, 0)};
        } else if (r < 92) {
            p.masks.push_back(bindingMask());
            p.nodes = {sample(any()), sample(any()), blendOf(0, 1, rng.below(2) ? 0 : -1), sample(any()),
                       blendOf(2, 3, -1)};
        } else if (r < 96) {
            p.nodes = {sample(dropped.empty() ? any() : dropped)};
            if (rng.below(2)) {
                p.nodes.push_back(sample(any()));
                p.nodes.push_back(blendOf(0, 1, -1));
            }
        } else {
            p.nodes = {sample(any()), sample(any()), blendOf(0, 2, -1)};   // not an earlier node: BadInput
        }
        return p;
    }

    // The controller's frame: one program per living figure of each unit of the pool, on both sides; a few figures
    // get none (BadInput in the resolve).
    void setPrograms(const std::vector<UnitInput>& units, Rng& rng, int frame) {
        ref.ctl->clearPrograms();
        split.ctl->clearPrograms();
        for (const UnitInput& u : units) {
            const RowInfo* ri = rowInfo(u);
            if (!ri || !ri->loads) continue;
            for (size_t f = 0; f < ri->clips.size(); ++f) {
                if (rng.below(150) == 0) continue;
                const unitanim::PoseProgram p = program(rng, *ri, f, frame);
                ref.ctl->setProgram(u.player, u.id, static_cast<uint32_t>(f), p);
                split.ctl->setProgram(u.player, u.id, static_cast<uint32_t>(f), p);
                ++programs;
            }
        }
    }

    // Both sides prepare the scene; the plans must be equal (or, with `failIds`, the split's must equal the oracle).
    void compare(const UnitScene& sc, const std::string& at, const std::set<int32_t>* failIds = nullptr) {
        FramePlan a, b;
        // timed, an INDICATION only (COMMON 23): the two sides in turns, so that neither always runs second
        for (int k = 0; k < 2; ++k) {
            const bool refNow = (k == 0) == (prepares % 2 == 0);
            const auto t0 = std::chrono::steady_clock::now();
            CHECK_OK(refNow ? ref.ur.prepare(sc, nullptr, a) : split.ur.prepare(sc, nullptr, b));
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            (refNow ? refMs : splitMs) += ms;
        }
        ++prepares;
        drawn += b.drawn();
        for (const UnitPlan& u : b.units)
            if (!u.status.ok()) {
                ++failed;
                ++failures[unitCodeName(u.status.code)];
            }
        const FramePlan want =
            failIds ? withFailed(a, *failIds, UnitStatus::fail(UnitCode::BadModel, "test: the unit fails in the evaluation (5240)"))
                    : FramePlan();
        const std::string d = diffPlans(failIds ? want : a, b);
        if (!d.empty()) test::fail(__FILE__, __LINE__, at + ": " + d);
    }

    void report(const char* name) const {
        std::printf("%s: %zu prepare calls equal, %zu units drawn, %zu unit failures (", name, prepares, drawn, failed);
        for (const auto& f : failures) std::printf(" %s %zu", f.first.c_str(), f.second);
        std::printf(" ), %zu programs set; split module: samples %zu, memo hits %zu, samples %zu, dropped %zu\n", programs,
                    split.mod->samples(), split.mod->worldHits(), split.mod->worldSamples(), split.mod->droppedRequests());
        std::printf("%s: INDICATION (this machine, its load; COMMON 23; first frames' loads included): prepare total "
                    "%.1f ms reference, %.1f ms three phases\n",
                    name, refMs, splitMs);
    }
    double refMs = 0, splitMs = 0;
};

}  // namespace
