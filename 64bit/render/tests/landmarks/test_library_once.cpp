// test_library_once.cpp - ticket 5948: the library's open loads every model file once (research/05-graphics-composition/fog-of-war.md 5.4:
// before, three times). Written before the change; it compiles against the code before it too (the new calls are looked for at compile time):
// there the two counting cases fail and the others pass.
//   C5R_ONCE_CASE=count|equal|bad   runs one group (each under a minute); unset: all.   C5R_ONCE_DIGEST=1 prints one hash over everything
//   the open makes, for a comparison of two builds.   C5R_ONCE_MODS=<folder>;<folder>  the mods' folders above the install (the game's own
//   order), as the server opens it; unset: the install alone (484 entries of 5.5.1's database, 624 with CP, VP and EUI).
// The game's files are read from C5R_GAME_DIR at run time; the damaged ones are made in a temporary folder and removed again (D83).
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <type_traits>
#include <vector>

#include <windows.h>

#include "../../../models/tests/gr2_writer.h"
#include "c5models/art.h"
#include "c5models/gr2.h"
#include "c5r/landmarks/library.h"
#include "c5r/landmarks/tap.h"
#include "c5r/units/draw.h"
#include "landmarks_testkit.h"
#include "testkit.h"

using namespace c5r;
using namespace c5r::landmarks;

namespace {
// ---- the new calls, or their absence
template <class L>
auto loadKept(L& l, const gamefs::GameFiles& f, c5m::TableSource& d, const cities::ArtCatalogue& a, int) -> decltype(l.load(f, d, a, true)) {
    return l.load(f, d, a, true);   // the server's way: the repacked buffers stay for the wire index
}
template <class L>
Status loadKept(L& l, const gamefs::GameFiles& f, c5m::TableSource& d, const cities::ArtCatalogue& a, long) { return l.load(f, d, a); }

template <class R> auto loadsOf(int) -> decltype(static_cast<int64_t>(R::loads())) { return static_cast<int64_t>(R::loads()); }
template <class R> int64_t loadsOf(long) { return -1; }   // before the change nothing counts them
int64_t loads() { return loadsOf<c5m::RawFile>(0); }

typedef std::vector<std::vector<MaterialParam>> Params;
template <class R>
auto paramsShared(const std::vector<uint8_t>& b, const c5m::StringDatabase* s, Params& out, Status& st, int)
    -> decltype(c5m::read_gr2(b.data(), b.size(), s, std::declval<c5m::FileInfo&>(), nullptr, std::declval<R*>()), true) {
    c5m::FileInfo info;
    c5m::Error e;
    R raw;
    const bool read = c5m::read_gr2(b.data(), b.size(), s, info, &e, &raw);
    if (!read && raw.section_count() == 0) st = Status::fail(Err::BadLayout, "gr2 not loaded: " + e.what);   // the words of a load of its own
    else st = materialParams(raw, out);
    return true;
}
template <class R>
bool paramsShared(const std::vector<uint8_t>&, const c5m::StringDatabase*, Params&, Status&, long) { return false; }

// The install with the mods' folders of C5R_ONCE_MODS, opened once.
struct Opened {
    gamefs::GameFiles files;
    cities::ArtCatalogue art;
    Status st;
};
Opened& opened(lmt::Install& in) {
    static Opened o;
    static bool tried = false;
    if (tried) return o;
    tried = true;
    gamefs::GameFiles::Options opt;
    const std::string m = lmt::env("C5R_ONCE_MODS", "");
    for (size_t a = 0; a < m.size();) {
        const size_t b = std::min(m.find(';', a), m.size());
        if (b > a) opt.extraLooseRoots.push_back(gamefs::fromUtf8(m.substr(a, b - a)));
        a = b + 1;
    }
    o.st = o.files.open(gamefs::fromUtf8(c5r::test::gameDir()), opt);
    if (o.st.ok()) o.st = o.art.load(o.files, in.db);
    return o;
}
bool wanted(const char* group) {
    const std::string w = lmt::env("C5R_ONCE_CASE", "");
    return w.empty() || w == group;
}
uint64_t readCalls() {
    IO_COUNTERS c = {};
    GetProcessIoCounters(GetCurrentProcess(), &c);
    return c.ReadOperationCount;
}
bool same(const FileBuffers& a, const FileBuffers& b) {
    return a.vertices == b.vertices && a.skinnedVertices == b.skinnedVertices && a.indices == b.indices;
}
bool same(const Params& a, const Params& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (a[i].size() != b[i].size()) return false;
        for (size_t k = 0; k < a[i].size(); ++k)
            if (a[i][k].block != b[i][k].block || a[i][k].name != b[i][k].name || a[i][k].value != b[i][k].value) return false;
    }
    return true;
}
bool same(const Part& a, const Part& b) {
    return a.fileMesh == b.fileMesh && a.group == b.group && a.skinned == b.skinned && a.mesh == b.mesh && a.material == b.material &&
           a.materialIndex == b.materialIndex && a.shaderSet == b.shaderSet && a.textures == b.textures && a.t0 == b.t0 && a.t1 == b.t1 &&
           a.vertexCount == b.vertexCount && a.key == b.key;
}
bool same(const FileLayout& a, const FileLayout& b) {
    if (a.form != b.form || a.scale != b.scale || a.indexBytes != b.indexBytes || a.vertexCount != b.vertexCount ||
        a.skinnedVertexCount != b.skinnedVertexCount || a.indexCount != b.indexCount || a.unpacked != b.unpacked ||
        a.parts.size() != b.parts.size())
        return false;
    for (size_t i = 0; i < a.parts.size(); ++i)
        if (!same(a.parts[i], b.parts[i])) return false;
    return true;
}
bool same(const ModelFile& a, const ModelFile& b) {
    return a.gr2 == b.gr2 && a.scale == b.scale && a.origin == b.origin && a.cls == b.cls && a.ok == b.ok && a.problem == b.problem &&
           a.models == b.models && a.modelParts == b.modelParts && same(a.layout, b.layout);
}

// ---- one file made as the code before the change made it: every step from the bytes, nothing shared
struct Alone {
    bool ok = false, laidOut = false;
    std::string problem;
    FileLayout layout;
    FileBuffers buffers;
    Status params;
};
Alone alone(const gamefs::GameFiles& files, const ModelFile& f, const c5m::StringDatabase& strings) {
    Alone o;
    std::vector<uint8_t> b;
    c5m::FileInfo info;
    Status s = files.exists(f.gr2) ? files.read(f.gr2, b) : Status::fail(Err::NotFound, f.gr2 + ": not in the game's files");
    c5m::Error e;
    if (s.ok() && !c5m::read_gr2(b.data(), b.size(), &strings, info, &e))
        s = Status::fail(Err::BadLayout, f.gr2 + ": " + c5m::err_name(e.code) + " " + e.what);
    if (s.ok()) s = layoutFile(info, f.cls == ModelClass::CityBlock, f.scale, o.layout);
    if (s.ok()) {
        o.laidOut = true;
        Params params;
        o.params = materialParams(b.data(), b.size(), &strings, params);
        if (o.params.ok())
            for (Part& p : o.layout.parts) {
                if (p.materialIndex >= params.size()) continue;
                for (const MaterialParam& mp : params[p.materialIndex]) {
                    if (mp.block != "BuildingTextures" || mp.value.empty()) continue;
                    if (mp.name == "Diffuse") p.t0 = c5m::basename_lower(mp.value);
                    else if (mp.name == "BuildingSREF") p.t1 = c5m::basename_lower(mp.value);
                }
            }
        s = repackFile(info, o.layout, o.buffers);
    }
    if (s.ok())
        for (Part& p : o.layout.parts) {
            const std::vector<uint8_t>& vb = p.skinned ? o.buffers.skinnedVertices : o.buffers.vertices;
            s = meshKey(o.buffers.indices.data(), o.layout.indexCount, o.layout.indexBytes, kLeadIndices, vb.data(), vb.size(),
                        p.key.firstIndex, p.key.indexCount, p.key.baseVertex, p.key);
            if (!s.ok()) break;
        }
    o.ok = s.ok();
    if (!o.ok) {
        o.problem = s.str();
        o.layout = FileLayout();
    }
    return o;
}
bool loadStrings(const gamefs::GameFiles& files, c5m::StringDatabase& strings) {
    units::GameFilesProvider prov(files);
    return units::loadStringDatabases(files.names(), prov, strings).ok();
}

uint64_t digest(ModelLibrary& lib, const WireIndex& ix) {
    uint64_t h = 1469598103934665603ull;
    auto add = [&](const void* p, size_t n) {
        const uint8_t* b = static_cast<const uint8_t*>(p);
        for (size_t i = 0; i < n; ++i) h = (h ^ b[i]) * 1099511628211ull;
    };
    auto str = [&](const std::string& s) { add(s.data(), s.size()); add("", 1); };
    for (uint32_t i = 0; i < lib.files().size(); ++i) {
        const ModelFile& f = lib.files()[i];
        for (const std::string* s : {&f.gr2, &f.origin, &f.problem}) str(*s);
        add(&f.scale, sizeof(f.scale));
        add(&f.ok, 1);
        for (const std::string& m : f.models) str(m);
        for (const auto& mp : f.modelParts) add(mp.data(), mp.size() * 4);
        for (uint32_t p = 0; p < f.layout.parts.size(); ++p) {
            const Part& q = f.layout.parts[p];
            for (const std::string* s : {&q.mesh, &q.material, &q.shaderSet, &q.t0, &q.t1}) str(*s);
            for (const auto& t : q.textures) { str(t.first); str(t.second); }
            if (const WireKey* k = ix.key(i, p)) {
                const uint64_t v[8] = {k->ib, k->vb, k->t0, k->t1, k->startIndex, k->indexCount,
                                       static_cast<uint64_t>(static_cast<int64_t>(k->baseVertex)), k->flags};
                add(v, sizeof(v));
            }
        }
        const ModelLibrary::Buffers* b = nullptr;
        if (f.ok && lib.resident(i, &b).ok() && b)
            for (const std::vector<uint8_t>* v : {&b->vertices, &b->skinnedVertices, &b->indices}) add(v->data(), v->size());
    }
    return h;
}

// The game's tables, with rows of the test's own behind the landmarks'.
struct MoreRows : c5m::TableSource {
    c5m::TableSource& base;
    std::vector<std::string> models;
    explicit MoreRows(c5m::TableSource& b) : base(b) {}
    bool rows(const std::string& table, const std::vector<std::string>& columns, std::vector<c5m::DbRow>& out, c5m::Error* err) override {
        if (!base.rows(table, columns, out, err)) return false;
        if (table != "ArtDefine_Landmarks" || out.empty()) return true;
        const c5m::DbRow like = out.back();
        for (const std::string& m : models) {
            c5m::DbRow r = like;
            for (size_t i = 0; i < columns.size(); ++i)
                if (columns[i] == "Model" || columns[i] == "Scale") {
                    r[i].null = false;
                    r[i].text = columns[i] == "Model" ? m : "1";
                }
            out.push_back(r);
        }
        return true;
    }
};
struct TempFolder {
    std::wstring dir;
    std::vector<std::wstring> made;
    TempFolder() {
        wchar_t t[MAX_PATH];
        GetTempPathW(MAX_PATH, t);
        dir = std::wstring(t) + L"c5r-once-" + std::to_wstring(GetCurrentProcessId());
        CreateDirectoryW(dir.c_str(), nullptr);
    }
    void put(const std::string& name, const std::vector<uint8_t>& b) {
        const std::wstring p = dir + L"/" + gamefs::fromUtf8(name);
        std::ofstream f(p.c_str(), std::ios::binary);
        if (!b.empty()) f.write(reinterpret_cast<const char*>(b.data()), static_cast<std::streamsize>(b.size()));
        made.push_back(p);
    }
    ~TempFolder() {
        for (const std::wstring& p : made) DeleteFileW(p.c_str());
        RemoveDirectoryW(dir.c_str());
    }
};
// A whole Granny file whose root has one string and no Materials.
std::vector<uint8_t> withoutMaterials() {
    std::vector<gr2w::Sec> secs(2);
    gr2w::TypeWriter root(secs[gr2w::S_TYPE]);
    root.member(static_cast<uint32_t>(c5m::MemberType::String), "FromFileName");
    const uint32_t rt = root.end();
    gr2w::finish_names(secs[gr2w::S_TYPE], {&root});
    const uint32_t obj = secs[gr2w::S_OBJ].put32(0);
    secs[gr2w::S_OBJ].ptr(obj, gr2w::S_TYPE, secs[gr2w::S_TYPE].cstr("none"));
    const c5m::Bytes f = gr2w::write_file(secs, rt, obj);
    return std::vector<uint8_t>(f.begin(), f.end());
}
// A Granny file with one material (its parameter set BuildingTextures names two files) and refs references to one mesh of vcount vertices:
// enough references and the geometry's read is refused by the read budget, after the materials (epic 4000's shape).
std::vector<uint8_t> withParameters(uint32_t refs, uint32_t vcount) {
    using gr2w::S_OBJ;
    using gr2w::S_TYPE;
    std::vector<gr2w::Sec> secs(2);
    gr2w::Sec &o = secs[S_OBJ], &t = secs[S_TYPE];
    typedef c5m::MemberType T;
    auto ty = [](T x) { return static_cast<uint32_t>(x); };
    gr2w::TypeWriter S(t); S.member(ty(T::String), "String"); const uint32_t tS = S.end();
    gr2w::TypeWriter I(t); I.member(ty(T::Int32), "Int32"); const uint32_t tI = I.end();
    gr2w::TypeWriter P(t);
    P.member(ty(T::String), "ParamBlock");
    P.member(ty(T::ReferenceToArray), "ParamNames", tS);
    P.member(ty(T::ReferenceToArray), "ParamStoreIdx", tI);
    P.member(ty(T::ReferenceToArray), "ParamDataT", tS);
    const uint32_t tP = P.end();
    gr2w::TypeWriter E(t); E.member(ty(T::Int32), "ParameterSetCount"); E.member(ty(T::Reference), "ParameterSet0", tP); const uint32_t tE = E.end();
    gr2w::TypeWriter A(t); A.member(ty(T::String), "Name"); A.member(ty(T::VariantReference), "ExtendedData"); const uint32_t tA = A.end();
    gr2w::TypeWriter V(t); V.member(ty(T::Real32), "Position", ~0u, 3); const uint32_t tV = V.end();
    gr2w::TypeWriter D(t); D.member(ty(T::ReferenceToVariantArray), "Vertices"); const uint32_t tD = D.end();
    gr2w::TypeWriter M(t); M.member(ty(T::String), "Name"); M.member(ty(T::Reference), "PrimaryVertexData", tD); const uint32_t tM = M.end();
    gr2w::TypeWriter R(t); R.member(ty(T::ArrayOfReferences), "Materials", tA); R.member(ty(T::ArrayOfReferences), "Meshes", tM); const uint32_t tR = R.end();
    gr2w::finish_names(t, {&S, &I, &P, &E, &A, &V, &D, &M, &R});
    o.put32(1); const uint32_t mats = o.put32(0); o.put32(refs); const uint32_t meshes = o.put32(0);   // the root
    const uint32_t mat = o.put32(0); const uint32_t edType = o.put32(0); const uint32_t edObj = o.put32(0);
    const uint32_t ed = o.put32(1); const uint32_t set = o.put32(0);
    const uint32_t ps = o.put32(0);
    o.put32(2); const uint32_t names = o.put32(0); o.put32(2); const uint32_t store = o.put32(0); o.put32(2); const uint32_t data = o.put32(0);
    const uint32_t n0 = o.put32(0); const uint32_t n1 = o.put32(0); const uint32_t i0 = o.put32(1); o.put32(0); const uint32_t d0 = o.put32(0); const uint32_t d1 = o.put32(0);
    const uint32_t matSlot = o.put32(0);
    const uint32_t mesh = o.put32(0); const uint32_t vdp = o.put32(0);
    const uint32_t vd = o.put32(0); o.put32(vcount); const uint32_t vptr = o.put32(0);
    const uint32_t slots = static_cast<uint32_t>(o.b.size()); o.b.resize(o.b.size() + 4ull * refs, 0);
    const uint32_t verts = static_cast<uint32_t>(o.b.size()); o.b.resize(o.b.size() + 12ull * vcount, 0);
    o.ptr(mats, S_OBJ, matSlot); o.ptr(matSlot, S_OBJ, mat);
    o.ptr(mat, S_OBJ, o.cstr("m")); o.ptr(edType, S_TYPE, tE); o.ptr(edObj, S_OBJ, ed); o.ptr(set, S_OBJ, ps);
    o.ptr(ps, S_OBJ, o.cstr("BuildingTextures")); o.ptr(names, S_OBJ, n0); o.ptr(store, S_OBJ, i0); o.ptr(data, S_OBJ, d0);
    o.ptr(n0, S_OBJ, o.cstr("Diffuse")); o.ptr(n1, S_OBJ, o.cstr("BuildingSREF")); o.ptr(d0, S_OBJ, o.cstr("one.dds")); o.ptr(d1, S_OBJ, o.cstr("two.dds"));
    for (uint32_t i = 0; i < refs; ++i) o.ptr(slots + 4 * i, S_OBJ, mesh);
    o.ptr(meshes, S_OBJ, slots); o.ptr(mesh, S_OBJ, o.cstr("shared")); o.ptr(vdp, S_OBJ, vd); o.ptr(vd, S_TYPE, tV); o.ptr(vptr, S_OBJ, verts);
    const c5m::Bytes f = gr2w::write_file(secs, tR, 0);
    return std::vector<uint8_t>(f.begin(), f.end());
}
}  // namespace

// Fails before the change: the wire index reads every file again.
C5R_TEST(the_open_reads_and_loads_each_file_once) {
    if (!wanted("count")) return;
    lmt::Install& in = lmt::install(false);
    Opened& o = opened(in);
    CHECK_OK(o.st);
    c5m::StringDatabase strings;   // the string databases load the same way: what they alone cost
    const int64_t s0 = loads();
    CHECK(loadStrings(o.files, strings));
    const int64_t names = loads() - s0;
    ModelLibrary lib;
    const int64_t l0 = loads();
    CHECK_OK(loadKept(lib, o.files, in.db, o.art, 0));
    if (!lib.loaded()) return;
    const int64_t l1 = loads();
    uint32_t ok = 0;
    for (const ModelFile& f : lib.files()) ok += f.ok ? 1 : 0;
    std::printf("after the load: %u of %zu files resident, %.1f MiB\n", lib.residentFiles(), lib.files().size(),
                lib.residentBytes() / 1048576.0);
    CHECK_EQ(lib.residentFiles(), ok);   // the buffers the keys were made from are kept
    const uint64_t r0 = readCalls();
    WireIndex ix(lib, o.files);
    CHECK_OK(ix.build());
    const uint64_t reads = readCalls() - r0;
    std::printf("the wire index: %llu read calls, %lld loads; the library: %lld loads for %zu files and %lld string databases\n",
                static_cast<unsigned long long>(reads), static_cast<long long>(l0 < 0 ? -1 : loads() - l1),
                static_cast<long long>(l0 < 0 ? -1 : l1 - l0), lib.files().size(), static_cast<long long>(names));
    // What an index reads with every file resident is the textures (each once, for its identity): the first index reads no more than that.
    const uint64_t r1 = readCalls();
    WireIndex again(lib, o.files);
    CHECK_OK(again.build());
    const uint64_t textures = readCalls() - r1;
    std::printf("an index with every file resident: %llu read calls\n", static_cast<unsigned long long>(textures));
    CHECK_EQ(reads, textures);
    CHECK(l0 >= 0);   // before the change nothing counts them
    CHECK_EQ(loads(), l1);
    if (l0 >= 0) CHECK(l1 - l0 <= static_cast<int64_t>(lib.files().size()) + names);
    CHECK_EQ(ix.failedFiles(), 0u);
    if (!lmt::env("C5R_ONCE_DIGEST", "").empty())
        std::printf("digest %016llx\n", static_cast<unsigned long long>(digest(lib, ix)));
    if (!ok) return;
    // released after the upload and made again on demand, as before
    uint32_t some = 0;
    while (!lib.files()[some].ok) ++some;
    const ModelLibrary::Buffers* b = nullptr;
    CHECK_OK(lib.resident(some, &b));
    const FileBuffers before = *b;
    lib.release(some);
    CHECK(!lib.isResident(some));
    CHECK_OK(lib.resident(some, &b));
    CHECK(same(before, *b));
    lib.evictAll();
    CHECK_EQ(lib.residentBytes(), 0u);
}

// Fails before the change (no shared load to ask): the parameters from the load the geometry was read from.
C5R_TEST(parameters_from_the_shared_load_are_the_same) {
    if (!wanted("count")) return;
    lmt::Install& in = lmt::install(false);
    c5m::StringDatabase strings;
    CHECK(loadStrings(in.files, strings));
    uint32_t n = 0, bad = 0, notShared = 0;
    auto one = [&](const std::vector<uint8_t>& b) {
        Params apart, shared;
        const Status a = materialParams(b.data(), b.size(), &strings, apart);
        Status s;
        ++n;
        if (!paramsShared<c5m::RawFile>(b, &strings, shared, s, 0)) ++notShared;
        else if (a.str() != s.str() || !same(apart, shared)) ++bad;
    };
    one(withoutMaterials());
    // a file whose geometry is refused by the read budget: its parameters are those of a load of its own (MC-B, 2026-12-22)
    for (uint32_t refs : {2u, 4096u}) {
        const std::vector<uint8_t> f = withParameters(refs, 87381);
        c5m::FileInfo info;
        c5m::Error e;
        const bool read = c5m::read_gr2(f.data(), f.size(), &strings, info, &e);
        CHECK_EQ(read, refs == 2u);
        if (!read) CHECK(e.code == c5m::Err::ReadBudget);
        Params p;
        CHECK_OK(materialParams(f.data(), f.size(), &strings, p));
        CHECK(p.size() == 1 && p[0].size() == 2 && p[0][0].name == "Diffuse" && p[0][0].value == "two.dds" && p[0][1].value == "one.dds");
        one(f);
    }
    {   // and one that does not load at all
        std::vector<uint8_t> cut = withoutMaterials();
        cut.resize(cut.size() / 2);
        one(cut);
    }
    std::vector<uint8_t> b;
    for (uint32_t i = 0; i < cities::kWallFiles; ++i)   // enough here: the next case covers t0 and t1 of every file
        if (in.files.read(cities::wallFile(i), b).ok()) one(b);
    std::printf("parameters: %u files, %u differ, %u without a shared load\n", n, bad, notShared);
    CHECK(n > 1);
    CHECK_EQ(bad, 0u);
    CHECK_EQ(notShared, 0u);
}

// Passes before and after: every entry against each step made alone from the bytes.
C5R_TEST(every_file_equals_the_steps_made_alone) {
    if (!wanted("equal")) return;
    lmt::Install& in = lmt::install(false);
    Opened& o = opened(in);
    CHECK_OK(o.st);
    ModelLibrary lib;
    CHECK_OK(loadKept(lib, o.files, in.db, o.art, 0));
    c5m::StringDatabase strings;
    CHECK(loadStrings(o.files, strings));
    uint32_t bad = 0, unread = 0, okFiles = 0;
    for (uint32_t i = 0; i < lib.files().size(); ++i) {
        const ModelFile& f = lib.files()[i];
        const Alone a = alone(o.files, f, strings);
        const ModelLibrary::Buffers* b = nullptr;
        const bool fine = f.ok == a.ok && f.problem == a.problem && same(f.layout, a.layout) &&
                          (!f.ok || (lib.resident(i, &b).ok() && b && same(*b, a.buffers)));
        if (!fine && ++bad <= 5) std::printf("differs: entry %u: %s / %s\n", i, f.problem.c_str(), a.problem.c_str());
        okFiles += a.ok ? 1 : 0;
        unread += a.laidOut && !a.params.ok() ? 1 : 0;
        lib.release(i);
    }
    std::printf("%zu entries, %u laid out, %u differ\n", lib.files().size(), okFiles, bad);
    CHECK_EQ(bad, 0u);
    CHECK_EQ(lib.counts().filesOk, okFiles);
    CHECK_EQ(lib.counts().paramsUnread, unread);
    CHECK(okFiles > 450);
}

// Passes before and after: a bad file costs itself and no other, with the sentence it has today; and a library made without the wish to
// keep holds no buffers (the tools and tests that make no wire index).
C5R_TEST(bad_files_cost_only_themselves) {
    if (!wanted("bad")) return;
    lmt::Install& in = lmt::install(true);   // the untouched library
    CHECK_OK(in.libStatus);
    if (!in.libStatus.ok()) return;
    CHECK_EQ(in.lib.residentFiles(), 0u);
    CHECK_EQ(in.lib.residentBytes(), 0u);
    // four files of the library, each used once, replaced by loose files above the install
    std::map<std::string, int> uses;
    for (const ModelFile& f : in.lib.files()) ++uses[f.gr2];
    std::vector<std::string> pick;
    for (const ModelFile& f : in.lib.files())
        if (f.ok && uses[f.gr2] == 1 && f.cls != ModelClass::CityBlock && pick.size() < 4) pick.push_back(f.gr2);
    CHECK_EQ(pick.size(), static_cast<size_t>(4));
    if (pick.size() < 4) return;
    TempFolder tmp;
    std::vector<uint8_t> b;
    CHECK_OK(in.files.read(pick[0], b));
    b.resize(b.size() / 2);   // cut off
    tmp.put(pick[0], b);
    CHECK_OK(in.files.read(pick[1], b));
    for (size_t i = b.size() / 2; i < b.size() / 2 + 4096 && i < b.size(); ++i) b[i] ^= 0x5A;   // damaged inside, its checksum made right
    {
        c5m::Bytes d(b.begin(), b.end());
        gr2w::recrc(d);
        tmp.put(pick[1], std::vector<uint8_t>(d.begin(), d.end()));
    }
    tmp.put(pick[2], std::vector<uint8_t>());   // empty
    tmp.put(pick[3], withoutMaterials());       // whole, with nothing to draw
    const std::string fxs = "<Asset><Mesh file=\"c5r_once_not_there.gr2\"/></Asset>";
    tmp.put("c5r_once_missing.fxsxml", std::vector<uint8_t>(fxs.begin(), fxs.end()));   // names a file that is not there
    gamefs::GameFiles over;
    gamefs::GameFiles::Options opt;
    opt.extraLooseRoots.push_back(tmp.dir);
    CHECK_OK(over.open(gamefs::fromUtf8(c5r::test::gameDir()), opt));
    MoreRows db(in.db);
    db.models = {"c5r_once_missing.fxsxml", "c5r_once_no_such_model.fxsxml"};
    cities::ArtCatalogue art;
    CHECK_OK(art.load(over, db));
    ModelLibrary lib;
    CHECK_OK(loadKept(lib, over, db, art, 0));
    if (!lib.loaded()) return;
    c5m::StringDatabase strings;
    CHECK(loadStrings(over, strings));
    const std::set<std::string> touched(pick.begin(), pick.end());
    uint32_t others = 0, changed = 0, failed = 0, mine = 0;
    for (uint32_t i = 0; i < lib.files().size(); ++i) {
        const ModelFile& f = lib.files()[i];
        failed += f.ok ? 0 : 1;
        if (touched.count(f.gr2) || f.gr2 == "c5r_once_not_there.gr2") {
            ++mine;
            const Alone o = alone(over, f, strings);
            std::printf("  %s\n", f.ok ? "still read" : f.problem.c_str());
            CHECK_EQ(f.ok, o.ok);
            CHECK_EQ(f.problem, o.problem);
            CHECK(same(f.layout, o.layout));
            if (!f.ok) {
                CHECK(!lib.isResident(i));   // a refused file keeps no buffers
                CHECK_ERR(lib.resident(i, nullptr), Err::NotFound);
            }
            continue;
        }
        const int32_t was = in.lib.fileIndex(f.gr2, f.scale);
        ++others;
        if (was < 0 || !same(f, in.lib.files()[static_cast<size_t>(was)])) ++changed;
    }
    std::printf("%u other files, %u changed; %u refused in all, %u before\n", others, changed, failed, in.lib.counts().filesFailed);
    CHECK_EQ(mine, 5u);
    CHECK_EQ(changed, 0u);
    CHECK(failed >= in.lib.counts().filesFailed + 4u);   // cut off, empty, nothing to draw, missing (the damaged one: as the reader says)
    const Model* gone = lib.model("c5r_once_no_such_model.fxsxml");
    CHECK(gone != nullptr && gone->file < 0 && !gone->problem.empty());
    WireIndex ix(lib, over);
    CHECK_OK(ix.build());
    CHECK_EQ(ix.failedFiles(), 0u);   // refused files are not asked for buffers
}

// Ticket 5948 a1: the stop is asked before each model file; a stopped load holds nothing and the same library loads again.
C5R_TEST(a_stop_ends_the_load_between_two_files) {
    if (!wanted("stop")) return;
    lmt::Install& in = lmt::install(false);
    Opened& o = opened(in);
    CHECK_OK(o.st);
    ModelLibrary lib;
    uint32_t asked = 0;
    const Status st = lib.load(o.files, in.db, o.art, true, [&]() { return ++asked == 11; });
    CHECK_ERR(st, Err::Io);
    CHECK_EQ(asked, 11u);   // not asked again, nothing read after it
    CHECK(!lib.loaded());
    CHECK_EQ(lib.residentBytes(), 0u);
    asked = 0;
    CHECK_OK(lib.load(o.files, in.db, o.art, true, [&]() { ++asked; return false; }));
    CHECK(lib.loaded());
    CHECK_EQ(static_cast<size_t>(asked), lib.files().size());   // once a file
}

C5R_TEST_MAIN
