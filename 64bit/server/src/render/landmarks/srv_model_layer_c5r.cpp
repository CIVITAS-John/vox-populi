// srv_model_layer_c5r.cpp - the model module's layer on c5r::landmarks (epic 0561, ticket 4875): the model library
// (4872), the wire index, readTap, resolve and ModelRenderer (4873) behind srv_models_scene.h's ModelLayer seam. Written
// 2026-11-18 for this repository (GPL-3.0-or-later); research/05-graphics-composition/city-renderer.md 11.
//
// Written against 4873's declarations (c5r/landmarks/tap.h and draw.h at 450af292e on task-4873-draw-layer-harness, thread
// 0561 #6145) before they are merged: until the team branch carries those headers this file compiles to nothing, the
// factory stays empty and render_cities=1 / render_landmarks=1 take the D118 route ("this server build has no model
// layer"). The content checks of a tap frame live once, in readTap (lead2-0561 #6146).
//
// What the layer does:
//   open (worker): the install (with the active mods' folders) and the database copy -> ArtCatalogue, ModelLibrary,
//     WireIndex::build (every file's wire keys and texture identities), BuildingPrograms::open (the EXE's programs by
//     digest, D83).
//   setDevice: ModelRenderer::init (programs, states, samplers); null releases it.
//   prepare(budget): files made drawable one by one (ModelRenderer::prepare when 4873's renderer has it, thread 0561
//     #6160; without it every indexed file counts as drawable once the renderer is made, its buffers made at first draw).
//   drawableKeys: per drawable file every part's wire key, its file class, the model source(s) that use the file, and
//     whether the part is skinned (BuildIdentitySet decides the bits).
//   accept: readTap (all content checks) -> resolve -> the items kept for drawing (only the records the compositor
//     DROPPED or HELD (ticket 0788: dropped from the next frame on, the frame this tap is drawn in), unless drawAll).
//   draw: the pass's target (scene: the target with the largest area; reflection: the largest other one), the server's
//     frame textures (t7 fog mask, t8 cloud base; white / black without the server's fog), and since ticket 4882 the PS
//     inputs the EXE supplies itself, read from the install (c5r/landmarks/inputs.h: t5 the fog ramp, t6 the Buildings
//     ColorKey volume, t9 the TerrainFOW volume, t2-t4 the cubes by the tap's identity; 4875 left them unbound, which
//     drew every model black live, s3 point 8), and the frame's own camera rows in every drawn record's VS cb1
//     (rows 0-3 view-projection, 8-11 OverlayProj, 12 FOWAnim; city-renderer.md 11.11).
//   Ticket 0709 (pan-coherence.md 5.14): the scene pass also draws the instances the EXE culled at the drawn tap's camera
//     that an older drawn tap held and that are in the EXE's box at the frame's camera (CulledKeep, srv_models_scene.h),
//     each as its own record (its world rows, its tapped constants), at the frame's camera like the rest. The sightings
//     are taken from each tap the scene pass draws (once per tap), so a replay of the same frames in order keeps the same.
//   Ticket 0789 (D269, the model store; architect-2026-11-25-retained-world.md 6.1, 6.3): with KeepOptions::store the
//     keep has no age bound, holds its own copies (StoredInst: the record, four rows, constants pooled by content), runs
//     in the reflection pass too (its own store, its own cameras), removes only on R3's evidence, draws absent and
//     cut-tap instances (CulledKeep's rules (f), (g)), and accept() keeps the passed records of a key the compositor drops
//     at P (R5, drawsAtP). Skinned parts (material 6) are not in the store (their origin is not in their rows): R5 and
//     the module's skip of a cut tap cover them.
#if defined(__has_include)
#if __has_include("c5r/landmarks/tap.h") && __has_include("c5r/landmarks/draw.h")
#define SRV_MODELS_HAVE_C5R 1
#endif
#endif

#ifdef SRV_MODELS_HAVE_C5R
#include "srv_models_scene.h"
#include "srv_model_r5.h"   // ticket 0845
#include "srv_model_left_out.h"   // ticket 5862
#include "srv_model_store_note.h"   // ticket 5976
#include "srv_model_tables.h"   // ticket 5948
#include "srv_model_tap.h"
#include "srv_wonder_place.h"   // ticket 5512
#include "srv_wonder_shadow.h"  // ticket 5529
#include "srv_wonder_ground.h"  // ticket 5885
#include "srv_wonder_cut.h"     // ticket 5887
#include "c5r/landmarks/cpumesh.h"
#include "c5r/landmarks/draw.h"
#include "c5r/landmarks/inputs.h"
#include "c5r/landmarks/library.h"
#include "c5r/landmarks/tap.h"
#include "c5r/cities/catalogue.h"
#include "c5r/gamefs/gamefiles.h"
#include "c5models/art.h"
#include "extras/srv_extras.h"   // ticket 0808: RoadLayout's bridge placer (header only)

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <chrono>
#include <cstring>
#include <future>
#include <map>
#include <mutex>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <type_traits>

namespace srvmodels {

namespace {

using namespace c5r::landmarks;
using srvrender::Qpc;
using srvrender::QpcToMs;
using srvrender::RNote;   // ticket 0652
using srvrender::RLog;    // ticket 0808

// 4873's renderer may have prepare(file) / prepared(file) (asked on thread 0561 #6160); detected, not assumed
template <class T, class = void>
struct HasPrepare : std::false_type {};
template <class T>
struct HasPrepare<T, decltype((void)std::declval<T&>().prepare(0u), void())> : std::true_type {};

template <class R>
c5r::Status PrepareFile(R& r, uint32_t file, std::true_type) { return r.prepare(file); }
template <class R>
c5r::Status PrepareFile(R&, uint32_t, std::false_type) { return c5r::Status::Ok(); }

KeyFamily FamilyOf(ModelClass c)
{
	return c == ModelClass::CityBlock ? KeyFamily::CityBlock : c == ModelClass::CityPiece ? KeyFamily::CityPiece : KeyFamily::Landmark;
}
KeySource SourceOf(Source s)
{
	switch(s)
	{
	case Source::Wonder: return KeySource::Wonder;
	case Source::Wall: return KeySource::Wall;
	case Source::GreatWall: return KeySource::GreatWall;
	case Source::CitySet: return KeySource::CitySet;
	default: return KeySource::LandmarkRow;
	}
}
VPModelKey Wire(const WireKey& k)
{
	VPModelKey w;
	memset(&w, 0, sizeof(w));
	w.ib = k.ib;
	w.vb = k.vb;
	w.t0 = k.t0;
	w.t1 = k.t1;
	w.startIndex = k.startIndex;
	w.indexCount = k.indexCount;
	w.baseVertex = k.baseVertex;
	w.flags = k.flags;
	return w;
}

// Ticket 0789 (was 0709's KeepRef, which pinned the whole tap scene it came from): a remembered instance as its OWN copy:
// its record (instRow / instanceCount unused), its four rows, its VS / PS cb1 contents by reference to a block shared by
// content (the layer's pool), a CPU-built record shared by the instances of one tapped draw.
struct ConstBlock
{
	TapConst c;                 // firstRow unused: the rows are below
	std::vector<Float4> rows;
};
struct StoredInst
{
	bool cpu = false;
	DrawItem item;
	std::shared_ptr<const CpuDrawItem> cpuItem;
	Float4 rows[4];
	std::shared_ptr<const ConstBlock> vs, ps;
};
typedef CulledKeep<StoredInst> Keep;
// Ticket 0789: one pass's store and the accepted tap's part of it
struct PassStore
{
	Keep keep;
	int target = -1;                       // the pass's target in the accepted tap (-1: none, or the store not active)
	std::vector<Keep::Seen> seen;          // the tap's drawn instances, committed at the pass's first draw of the tap
	std::unordered_set<uint64_t> held;     // every instance the tap holds on the target (any flag)
	bool pending = false, haveVp = false;
	float tapVp[16] = {};                  // the tap's main camera on the target
	ModelScene kept;                       // this frame's kept records
	TapCameraRows keptRows;
};

// Ticket 0789: a class's mode bit as the compositor gives it (shell/composite/unit_filter.cpp, the drop decision): blocks
// and single models VPMODE_CITIES, instanced landmarks VPMODE_LANDMARKS, a skinned part the one bit its set entry has
uint32_t PairBit(Material m)
{
	switch(m)
	{
	case Material::Blocks:
	case Material::Single: return VPMODE_CITIES;
	case Material::Instanced: return VPMODE_LANDMARKS;
	default: return 0;
	}
}
uint32_t DrawBit(const TapDraw& d)
{
	const uint32_t b = PairBit(d.material);
	return b ? b : (d.bits == VPMODE_CITIES || d.bits == VPMODE_LANDMARKS ? d.bits : 0u);
}

// Ticket 0709: the scene target (the largest) or the reflection's (the largest other one) of a scene
int TargetOf(const ModelScene& s, int pass)
{
	int best = -1, second = -1;
	uint64_t ba = 0, sa = 0;
	for(size_t i = 0; i < s.targets.size(); ++i)
	{
		const uint64_t a = (uint64_t)s.targets[i].width * s.targets[i].height;
		if(best < 0 || a > ba)
		{
			second = best;
			sa = ba;
			best = (int)i;
			ba = a;
		}
		else if(second < 0 || a > sa)
		{
			second = (int)i;
			sa = a;
		}
	}
	return pass == 0 ? best : second;
}

// Ticket 0709: an instance's identity: its part (the file and part, or a CPU-built draw's wire key), its material and the
// bits of its origin (row 3 x, y, z), as server/evidence/0709/holes.py matched the taps of 5.13
uint64_t KeepId(bool cpu, uint32_t file, uint32_t part, const WireKey* key, Material m, const Float4& origin)
{
	uint8_t b[96] = {};
	size_t n = 0;
	const auto put = [&](const void* p, size_t k) {
		memcpy(b + n, p, k);
		n += k;
	};
	const uint8_t tag = cpu ? 1 : 0, mat = (uint8_t)m;
	put(&tag, 1);
	put(&mat, 1);
	if(cpu && key)
	{
		put(&key->ib, 8);
		put(&key->vb, 8);
		put(&key->t0, 8);
		put(&key->t1, 8);
		put(&key->startIndex, 4);
		put(&key->indexCount, 4);
		put(&key->baseVertex, 4);
		put(&key->flags, 4);
	}
	else
	{
		put(&file, 4);
		put(&part, 4);
	}
	put(&origin.x, 4);
	put(&origin.y, 4);
	put(&origin.z, 4);
	return VPModelHash64(b, n);
}

bool KeepMaterial(Material m) { return m == Material::Single || m == Material::Instanced || m == Material::Blocks; }

class C5rLayer : public ModelLayer
{
public:
	~C5rLayer() override
	{
		m_renderer.release();
		m_inputs.release();
	}

	c5r::Status open(const ModelsOptions& o, const std::wstring& dbPath) override
	{
		const int64_t q0 = Qpc();
		if(!c5m::SqliteTables::available())
			return c5r::Status::fail(c5r::Err::NotFound, "winsqlite3.dll is not available (the game database cannot be read)");
		c5m::Error e;
		if(!m_db.open(c5r::gamefs::toUtf8(dbPath), &e))
			return c5r::Status::fail(c5r::Err::Io, "the database copy '" + c5r::gamefs::toUtf8(dbPath) + "': " + e.what);
		c5r::gamefs::GameFiles::Options fo;
		fo.extraLooseRoots = o.looseRoots;
		m_tables.bind(&m_db);   // ticket 5948: what this open asks of the database is kept for tablesAt()
		C5R_TRY(m_files.open(o.install, fo));
		C5R_TRY(watched());
		C5R_TRY(m_art.load(m_files, m_tables));
		C5R_TRY(m_lib.load(m_files, m_tables, m_art, true, m_watch));   // ticket 5948: the buffers stay for the wire index (released after the upload)
		m_index.reset(new WireIndex(m_lib, m_files));
		C5R_TRY(m_index->build());
		addCpuTextureNames(*m_index);   // ticket 4879: the bridge's maps (no library file names them)
		C5R_TRY(watched());
		C5R_TRY(m_programs.open(o.exe));
		m_wsExe = o.exe;   // ticket 5529: the wonder shadow finds its programs in the same install EXE
		// ticket 4882: the PS inputs the EXE supplies itself (t2-t6, t9), from the same install. Ticket 5341: and from the
		// install as the EXE mounts it at Texture Quality Low (its Resource/DX9_Low packs above the base ones), whose
		// smaller cubes the EXE binds then (landmark-renderer.md 7.11); without it such a draw's t2 is unbound and black.
		{
			c5r::gamefs::GameFiles::Options lo = fo;
			lo.includeDx9Low = true;
			const c5r::Status ls = m_lowFiles.open(o.install, lo);
			if(!ls.ok())
				RNote("LOUD: models: the install with its Texture Quality Low packs did not open (%s): at Texture Quality Low "
				      "the models whose light cube is a Low copy draw black", ls.str().c_str());
			C5R_TRY(watched());
			C5R_TRY(m_inputs.open(m_files, ls.ok() ? &m_lowFiles : nullptr));
		}
		// the sources that use each file (a skinned part's bit comes from it)
		m_fileSources.assign(m_lib.files().size(), std::set<KeySource>());
		for(const Model& m : m_lib.models())
			if(m.file >= 0 && (size_t)m.file < m_fileSources.size())
				m_fileSources[(size_t)m.file].insert(SourceOf(m.source));
		m_prepared.assign(m_lib.files().size(), false);
		buildWonderTables(m_tables);   // ticket 5512: each wonder file's DisplayPosition class, the wooded features
		{
			// ticket 0845: DIAGNOSTIC only (no config or options key): "1" restores R5's old rule for CPU-built records
			char v[8] = {};
			const DWORD n = GetEnvironmentVariableA("C5_RENDER_MODELS_R5_CPU_PASSED", v, (DWORD)sizeof(v));
			m_r5CpuOldRule = n > 0 && n < sizeof(v) && strcmp(v, "1") == 0;
			if(m_r5CpuOldRule)
				RNote("LOUD: models: C5_RENDER_MODELS_R5_CPU_PASSED=1 - DIAGNOSTIC: R5 draws a CPU-built record the compositor "
				      "passed although its key was in the set (ticket 0845's double comes back)");
		}
		m_openMs = QpcToMs(Qpc() - q0);
		return c5r::Status::Ok();
	}
	// ---- ticket 5948: the early open ----
	void setWatch(std::function<bool()> watch) override { m_watch = std::move(watch); }
	c5r::Status watched() const
	{
		return m_watch && m_watch() ? c5r::Status::fail(c5r::Err::Io, "stopped") : c5r::Status::Ok();
	}
	size_t tablesAsked() const override { return m_tables.queries().size(); }
	bool tablesDiffer(const std::wstring& dbPath, std::string& what) const override
	{
		c5m::SqliteTables now;
		c5m::Error e;
		if(!now.open(c5r::gamefs::toUtf8(dbPath), &e))
			return false;
		const std::vector<const RecordedTables::Query*> d = m_tables.differing(now);
		what = RecordedTables::names(d);
		return !d.empty();
	}
	Tables tablesAt(const std::wstring& dbPath, std::string& what) override
	{
		c5m::SqliteTables now;
		c5m::Error e;
		if(!now.open(c5r::gamefs::toUtf8(dbPath), &e))
		{
			what = "the database copy '" + c5r::gamefs::toUtf8(dbPath) + "': " + e.what;
			return kOther;
		}
		const std::vector<const RecordedTables::Query*> d = m_tables.differing(now);
		what = RecordedTables::names(d);
		if(d.empty())
			return kSame;
		for(const RecordedTables::Query* q : d)
			if(q->table != "Features" || q->columns != FeatureColumns())
				return kOther;
		m_wonderWoodsWhy.clear();
		buildWonderTables(now);   // the only reader of Features: nothing else of the library depends on the ids
		return kRefreshed;
	}
	c5r::Status setDevice(ID3D11Device* dev) override
	{
		m_renderer.release();   // also the programs' device objects
		m_inputs.release();
		m_ws.reset();   // ticket 5529: its programs and targets belong to the old device (made again at its next act)
		m_wsTried = false;
		m_wsDev = dev;
		m_prepared.assign(m_lib.files().size(), false);
		m_next = 0;
		m_deviceOk = false;
		if(!dev)
			return c5r::Status::Ok();
		C5R_TRY(m_renderer.init(dev, m_programs, m_lib, m_files));
		m_renderer.setCpuMeshes(&m_cpu);   // ticket 4879
		C5R_TRY(m_inputs.create(dev));   // ticket 4882
		m_deviceOk = true;
		return c5r::Status::Ok();
	}
	bool prepare(double budgetMs) override
	{
		if(!m_deviceOk || m_next >= m_prepared.size())
			return false;
		const int64_t q0 = Qpc();
		bool changed = false;
		while(m_next < m_prepared.size())
		{
			const uint32_t f = (uint32_t)m_next++;
			if(!m_lib.files()[f].ok)
				continue;
			// ticket 5862 (D377): a file left out is named once, LOUD, with prepare's reason (the texture); the count is as before
			if(PrepareModelFile(
			       f, m_lib.files()[f].gr2, [this](uint32_t x) { return PrepareFile(m_renderer, x, HasPrepare<ModelRenderer>()); },
			       m_prepareFailed, m_leftOut, [](const std::string& l) { RNote("%s", l.c_str()); }))
			{
				m_prepared[f] = true;
				changed = true;
			}
			if(QpcToMs(Qpc() - q0) >= budgetMs)
				break;
		}
		return changed;
	}
	void drawableKeys(std::vector<KeyInfo>& out) const override
	{
		out.clear();
		for(uint32_t f = 0; f < m_prepared.size(); ++f)
		{
			if(!m_prepared[f])
				continue;
			const ModelFile& mf = m_lib.files()[f];
			for(uint32_t p = 0; p < mf.layout.parts.size(); ++p)
			{
				const WireKey* k = m_index->key(f, p);
				if(!k)
					continue;
				KeyInfo ki;
				ki.key = Wire(*k);
				ki.family = FamilyOf(mf.cls);
				ki.skinned = mf.layout.parts[p].skinned;
				// one entry per source using the file: a skinned part used by a city source and a landmark row becomes a
				// conflict in BuildIdentitySet and stays with the EXE
				const std::set<KeySource>& src = m_fileSources[f];
				if(src.empty())
				{
					ki.source = KeySource::LandmarkRow;
					out.push_back(ki);
				}
				for(KeySource s : src)
				{
					ki.source = s;
					out.push_back(ki);
					if(!ki.skinned)
						break;   // a rigid part's bit comes from its file's class: one entry
				}
			}
		}
		// ticket 4879: the CPU-built meshes whose buffers are held and whose textures are drawable
		for(const auto& kv : m_cpuKeys)
		{
			KeyInfo ki;
			ki.key = Wire(kv.first);
			ki.family = kv.second == Material::Blocks ? KeyFamily::CityBlock : KeyFamily::CityPiece;
			ki.source = KeySource::CpuCopied;
			ki.skinned = false;
			out.push_back(ki);
		}
	}
	// ---- ticket 4879: the CPU-built meshes (cpumesh.h, srv_model_geom.h) ----
	c5r::Status addGeometry(uint32_t kind, uint64_t hash, uint32_t stride, const uint8_t* p, size_t n) override
	{
		return m_cpu.add(kind == VPMGEOM_KIND_INDEX32 ? GeomKind::Index32 : GeomKind::Vertex, hash, stride, p, n);
	}
	bool holdsGeometry(uint32_t kind, uint64_t hash) const override
	{
		return m_cpu.has(kind == VPMGEOM_KIND_INDEX32 ? GeomKind::Index32 : GeomKind::Vertex, hash);
	}
	void releaseGeometry(uint32_t kind, uint64_t hash) override
	{
		const bool ib = kind == VPMGEOM_KIND_INDEX32;
		if(!m_cpu.remove(ib ? GeomKind::Index32 : GeomKind::Vertex, hash))
			return;
		for(auto it = m_cpuKeys.begin(); it != m_cpuKeys.end();)
		{
			if((ib ? it->first.ib : it->first.vb) == hash)
			{
				it = m_cpuKeys.erase(it);
				m_cpuChanged = true;
			}
			else
				++it;
		}
	}
	void heldGeometry(std::vector<std::pair<uint32_t, uint64_t>>& out) const override
	{
		out.clear();
		for(const auto& k : m_cpu.list())
			out.emplace_back(k.first == GeomKind::Index32 ? VPMGEOM_KIND_INDEX32 : VPMGEOM_KIND_VERTEX, k.second);
	}
	bool geometryBytes(uint32_t kind, uint64_t hash, uint32_t* stride, std::vector<uint8_t>* bytes) const override
	{
		// ticket 4888: the scene bundle's model_geom member (the bytes as the store holds them, checked by hash on entry)
		const CpuBuffer* b = m_cpu.get(kind == VPMGEOM_KIND_INDEX32 ? GeomKind::Index32 : GeomKind::Vertex, hash);
		if(!b)
			return false;
		if(stride)
			*stride = b->stride;
		if(bytes)
			*bytes = b->bytes;
		return true;
	}
	bool takeCpuKeysChanged() override
	{
		const bool c = m_cpuChanged;
		m_cpuChanged = false;
		return c;
	}
	std::string geometryLine() const override
	{
		char b[384];   // ticket 5529: 384 for the wshadow part (was 256)
		_snprintf_s(b, sizeof(b), _TRUNCATE, " cpu held=%u kb=%llu keys=%u r32=%u resolved=%u nogeom=%u stride=%u unnamed=%u notex=%u",
		            (uint32_t)m_cpu.size(), (unsigned long long)(m_cpu.bytes() / 1024), (uint32_t)m_cpuKeys.size(), m_cpuRep.r32,
		            m_cpuRep.resolved, m_cpuRep.noGeometry, m_cpuRep.badStride, m_cpuRep.textureUnnamed, m_cpuNoTex);
		std::string out = b;
		// ticket 0791 (after nogeom=, which log readers parse as it is): taps with any nogeom draw (passed ones included:
		// the EXE draws those), and the hole: taps and records the compositor DROPPED or HELD whose buffers are not held
		_snprintf_s(b, sizeof(b), _TRUNCATE, " nogeom_frames=%llu nogeom_dropped_frames=%llu nogeom_dropped=%llu",
		            (unsigned long long)m_noGeomTaps, (unsigned long long)m_noGeomDroppedTaps, (unsigned long long)m_noGeomDropped);
		out += b;
		if(m_badRange || m_badStride || m_badEmpty)   // ticket 5857: only once a draw did not fit (all taps)
		{
			_snprintf_s(b, sizeof(b), _TRUNCATE, " bad range=%llu stride=%llu empty=%llu", (unsigned long long)m_badRange,
			            (unsigned long long)m_badStride, (unsigned long long)m_badEmpty);
			out += b;
		}
		if(m_r5Cpu.skipped || m_r5Cpu.drawn || m_r5Cpu.holes)   // ticket 0845: only once R5 met such a record
		{
			_snprintf_s(b, sizeof(b), _TRUNCATE, " r5cpu skipped=%llu frames=%llu drawn=%llu holes=%llu",
			            (unsigned long long)m_r5Cpu.skipped, (unsigned long long)m_r5Cpu.skipFrames,
			            (unsigned long long)m_r5Cpu.drawn, (unsigned long long)m_r5Cpu.holes);
			out += b;
		}
		if(m_bridgeT.seen)   // ticket 0808: only once RoadLayout's placer met a bridge
		{
			_snprintf_s(b, sizeof(b), _TRUNCATE,
			            " bridges seen=%llu moved=%llu dropped=%llu kept=%llu dup=%llu fitfail=%llu nobuf=%llu max_shift=%.1f max_turn=%.1f",
			            (unsigned long long)m_bridgeT.seen, (unsigned long long)m_bridgeT.moved, (unsigned long long)m_bridgeT.dropped,
			            (unsigned long long)m_bridgeT.kept, (unsigned long long)m_bridgeT.duplicate, (unsigned long long)m_bridgeT.fitFailed,
			            (unsigned long long)m_bridgeT.noBuffer, m_bridgeT.maxShift, m_bridgeT.maxTurn);
			out += b;
		}
		if(m_wonderEver)   // ticket 5512: only once a WonderPlacement world was handed over (never with the extra off)
		{
			const srvwonders::PlaceCounters& wc = m_placer.counters();
			_snprintf_s(b, sizeof(b), _TRUNCATE,
			            " wonders seen=%llu moved=%llu kept_land=%llu kept_noland=%llu nocity=%llu ambiguous=%llu notready=%llu "
			            "decisions=%llu noclass=%llu max_shift=%.1f",
			            (unsigned long long)wc.seen, (unsigned long long)wc.moved, (unsigned long long)wc.keptLand,
			            (unsigned long long)wc.keptNoLand, (unsigned long long)wc.noCity, (unsigned long long)wc.ambiguous,
			            (unsigned long long)wc.notReady, (unsigned long long)wc.decisions, (unsigned long long)m_wonderNoClass,
			            wc.maxShift);
			out += b;
			if(m_wsAdded)   // ticket 5529: only once a moved wonder made a shadow job
			{
				const srvwonders::WonderShadow* ws = m_ws.get();
				_snprintf_s(b, sizeof(b), _TRUNCATE,
				            " wshadow jobs=%zu added=%llu pruned=%llu gone=%llu applied=%llu q1=%llu refused=%llu notwanted=%llu parts_missing=%llu "
				            "water_default=%llu water_other=%llu off=%d max_ms=%.2f",
				            m_wsJobs.size(), (unsigned long long)m_wsAdded, (unsigned long long)m_wsPruned,
				            (unsigned long long)m_wsGone,
				            (unsigned long long)(ws ? ws->applied : 0), (unsigned long long)(ws ? ws->appliedQ1 : 0),
				            (unsigned long long)(ws ? ws->refused : 0), (unsigned long long)m_wsNotWanted,
				            (unsigned long long)(ws ? ws->partsMissing : 0), (unsigned long long)m_wsWaterDefault,
				            (unsigned long long)m_wsWaterOther, m_wsFailed ? 1 : 0, ws ? ws->maxCpuMs : 0.0);
				out += b;
			}
		}
		if(m_clearTaps)   // ticket 4936: only once RoadClearance's slot was armed
		{
			_snprintf_s(b, sizeof(b), _TRUNCATE,
			            " clearance taps=%llu posted=%llu refused=%llu parts=%llu files=%zu read_fail=%llu overflow=%llu read_ms=%.1f ms=%.1f",
			            (unsigned long long)m_clearTaps, (unsigned long long)m_clearPosted, (unsigned long long)m_clearRefused,
			            (unsigned long long)m_clearPartsDecoded, m_clearRead.size(), (unsigned long long)m_clearDecodeFailed,
			            (unsigned long long)m_clearOverflow, m_clearDecodeMs, m_clearMs);
			out += b;
		}
		return out;
	}
	AcceptTimes acceptTimes() const override { return m_acceptTimes; }
	// Ticket 5226 (log only): accept()'s time by part; declared first in accept(), so the rest holds the frame's and the
	// scene's destruction too
	struct AcceptLap
	{
		AcceptTimes& t;
		double* part;
		int64_t q;
		explicit AcceptLap(AcceptTimes& times) : t(times), part(&times.readMs), q(Qpc()) { t.calls++; }
		void to(double* next)
		{
			const int64_t now = Qpc();
			*part += QpcToMs(now - q);
			part = next;
			q = now;
		}
		~AcceptLap() { *part += QpcToMs(Qpc() - q); }
		AcceptLap(const AcceptLap&) = delete;
		AcceptLap& operator=(const AcceptLap&) = delete;
	};
	AcceptTimes m_acceptTimes;
	// Ticket 5538 (log only): a named stretch inside accept()'s rest (missedMs, sightMs), added to it as well by the lap
	struct SubLap
	{
		double& ms;
		const int64_t q;
		explicit SubLap(double& sink) : ms(sink), q(Qpc()) {}
		~SubLap() { ms += QpcToMs(Qpc() - q); }
		SubLap(const SubLap&) = delete;
		SubLap& operator=(const SubLap&) = delete;
	};
	// Ticket 5538 (log only): draw()'s time by part and pass (DrawTimes), as AcceptLap: declared first, starts in the rest
	struct DrawLap
	{
		double* part;
		int64_t q;
		explicit DrawLap(DrawTimes& t) : part(&t.restMs), q(Qpc()) { t.calls++; }
		void to(double* next)
		{
			const int64_t now = Qpc();
			*part += QpcToMs(now - q);
			part = next;
			q = now;
		}
		~DrawLap() { *part += QpcToMs(Qpc() - q); }
		DrawLap(const DrawLap&) = delete;
		DrawLap& operator=(const DrawLap&) = delete;
	};
	DrawTimes m_drawTimes[2];
	DrawTimes drawTimes(int pass) const override { return m_drawTimes[pass ? 1 : 0]; }
	c5r::Status accept(const uint8_t* image, size_t n) override
	{
		AcceptLap lap(m_acceptTimes);   // ticket 5226
		TapFrame f;
		C5R_TRY(readTap(image, n, f));
		for(const TapDraw& d : f.draws)   // ticket 5538 (log only): the tap's draws and instances
		{
			m_acceptTimes.draws++;
			m_acceptTimes.instances += d.instanceCount;
			if(d.flags & VPMTAP_DRAW_DROPPED)
				m_acceptTimes.droppedInstances += d.instanceCount;
		}
		lap.to(&m_acceptTimes.resolveMs);
		ModelScene s;
		ResolveReport rep;
		C5R_TRY(resolve(*m_index, m_lib, f, s, &rep));
		postClearance(s, f);   // ticket 4936: RoadClearance's footprints (every record, before the drawn ones are picked)
		lap.to(&m_acceptTimes.cpuMs);
		// ticket 4879: the CPU-built draws whose buffers the store holds; a new key whose textures are drawable joins the
		// identity set (the compositor drops it only then: until the set has it, it is tapped and passed)
		CpuResolveReport crep;
		C5R_TRY(resolveCpu(m_cpu, *m_index, f, s, &crep));
		lap.to(&m_acceptTimes.restMs);
		m_cpuRep = crep;
		noteBadDraws(f, rep, crep);   // ticket 5857
		countNoGeometry(f, s, crep);   // ticket 0791
		{
			std::vector<CpuDrawItem> drawable;
			drawable.reserve(s.cpuItems.size());
			for(const CpuDrawItem& it : s.cpuItems)
			{
				if(!m_cpuKeys.count(it.key))
				{
					if(!m_deviceOk || !m_renderer.prepareTextures(it.t0, it.t1))
					{
						m_cpuNoTex++;
						continue;
					}
					m_cpuKeys[it.key] = it.material;
					m_cpuChanged = true;
				}
				drawable.push_back(it);
			}
			s.cpuItems.swap(drawable);
		}
		placeBridges(s);   // ticket 0808: under RoadLayout, the EXE's bridges onto our roads' crossings
		placeWonders(s, f);   // ticket 5512: under WonderPlacement, a class 2 or 4 wonder off water (before the store sees it)
		{
			const SubLap missedLap(m_acceptTimes.missedMs);   // ticket 5538 (log only)
			checkMissed(f, s);   // ticket 0789: the residual flash of the frame drawn before this tap
		}
		// ticket 0789: the keys this tap DROPPED (the offline stand-in for the published sets, R5), and the classes it
		// dropped (with the header's latch: the offline stand-in for the server's mode bits)
		uint32_t droppedBits = 0;
		for(const TapDraw& d : f.draws)
			if(d.flags & VPMTAP_DRAW_DROPPED)
			{
				const uint32_t b = DrawBit(d);
				droppedBits |= b;
				if(!m_own.live)
				{
					VPModelSetKey sk;
					memset(&sk, 0, sizeof(sk));
					sk.key = Wire(d.key);
					sk.bits = (uint8_t)b;
					sk.cls = classOf(d.material);
					m_seenDropped.keys[VPModelHash64(&sk.key, sizeof(sk.key))] = sk;
				}
			}
		m_tap = KeepTap();
		m_tap.present = (int64_t)f.presentCount;
		m_tap.complete = f.truncated == 0;
		m_tap.tappedBits = f.wantBits | f.latchedBits | droppedBits;
		KeepTapBox(m_tap, f.boxFlags, f.boxCalls, f.box);   // ticket 0792: the landmark cull box (the scene pass uses it)
		endWonderTap(f, s);   // ticket 5547: the shadows of wonders the game took away
		publishWonderMoves();   // ticket 5885: the moves the scene's decal stage follows (nothing before a first job)
		m_offlineBits = f.latchedBits | droppedBits;
		// ticket 0709 / 0789: per pass (0 scene, 1 reflection with the store), every instance the tap holds on the pass's
		// target (any flag) and its main camera
		for(int p = 0; p < 2; ++p)
		{
			PassStore& ps = m_ps[p];
			ps.held.clear();
			ps.haveVp = false;
			ps.seen.clear();
			ps.pending = false;
			ps.target = storeActive(p) ? TargetOf(s, p) : -1;
			if(ps.target < 0)
				continue;
			forEachKeepInstance(s, (uint32_t)ps.target, [&](bool, uint32_t, uint32_t, uint64_t id, const Float4&) { ps.held.insert(id); });
			ps.haveVp = mainCamera(f, s, (uint32_t)ps.target, ps.tapVp);
		}
		m_tapHandRecs = m_tapHandInst = 0;
		// ticket 5774: the keys the tap names as the server's in the next frame, for the store (buildKept)
		m_tapWord = (f.boxFlags & VPMTAP_RULE_NEXT) != 0;
		m_tapNext = m_nextFrame;
		m_tapRule = TapRule(f.boxFlags, m_nextFrame) && !m_drawAll;
		m_nextParts.clear();
		if(m_tapRule)
		{
			for(const DrawItem& it : s.items)
				if(it.tapDraw < f.draws.size() && ServerDrawsNext(f.draws[it.tapDraw].flags))
					m_nextParts.insert(PartOf(it));
			for(const CpuDrawItem& it : s.cpuItems)
				if(it.tapDraw < f.draws.size() && ServerDrawsNext(f.draws[it.tapDraw].flags))
					m_nextParts.insert(CpuKeyHash(it.key));
		}
		if(!m_drawAll)
		{
			// the records the compositor DROPPED; ticket 0788: a HELD record (drawn by the EXE in the tap's own frame, dropped
			// from the next one), the server draws this tap in the next frame (lategame-model-flash.md); ticket 0789 (R5): the
			// passed ones of a key the compositor drops at P (drawsAtP, which takes ServerDrawsRecord first)
			std::vector<DrawItem> keep;
			keep.reserve(s.items.size());
			for(const DrawItem& it : s.items)
				if(it.tapDraw < f.draws.size() && drawsAtP(f.draws[it.tapDraw], f, it.instanceCount, false))
					keep.push_back(it);
			s.items.swap(keep);
			// ticket 0845: the hole R5's rule for CPU-built records can leave (srv_model_r5.h): a key whose passed record
			// R5 left to the EXE in the previous tap and that this tap (the very next Present) holds DROPPED without HELD:
			// the compositor dropped it in this tap's frame without its hold, and the server did not draw it there
			if(m_r5Left.left())
				for(const CpuDrawItem& it : s.cpuItems)
					if(it.tapDraw < f.draws.size() &&
					   m_r5Left.isHole((int64_t)f.presentCount, CpuKeyHash(it.key), f.draws[it.tapDraw].flags))
						m_r5Cpu.holes++;
			m_r5Left.next((int64_t)f.presentCount);
			const uint64_t skippedBefore = m_r5Cpu.skipped;
			std::vector<CpuDrawItem> keepCpu;
			for(const CpuDrawItem& it : s.cpuItems)
				if(it.tapDraw < f.draws.size() && drawsAtP(f.draws[it.tapDraw], f, it.instanceCount, true))
					keepCpu.push_back(it);
			if(m_r5Cpu.skipped != skippedBefore)
				m_r5Cpu.skipFrames++;
			s.cpuItems.swap(keepCpu);
		}
		m_scene = std::move(s);
		// ticket 0789: the instances this tap draws on the scene target (the residual-flash check of its frame)
		m_frameTapIds.clear();
		{
			const int t0 = TargetOf(m_scene, 0);
			if(t0 >= 0)
				forEachKeepInstance(m_scene, (uint32_t)t0, [&](bool, uint32_t, uint32_t, uint64_t id, const Float4&) { m_frameTapIds.insert(id); });
		}
		// ticket 4882: the tap's own camera rows, kept before draw() puts the frame's camera in
		keepTapCamera(m_scene, m_tapRows);
		// ticket 0709 / 0789: the instances this tap draws, as the sightings each pass commits once it draws this tap: own
		// copies, made now (before any camera is put in)
		m_keepPresent = (int64_t)f.presentCount;
		{
			const SubLap sightLap(m_acceptTimes.sightMs);   // ticket 5538 (log only)
			for(int p = 0; p < 2; ++p)
			{
				PassStore& ps = m_ps[p];
				if(ps.target < 0)
					continue;
				try
				{
					makeSightings(f, (uint32_t)ps.target, ps.seen);
					ps.pending = true;
				}
				catch(...)
				{
					ps.seen.clear();   // no memory: this tap gives no sightings (the store keeps what it has)
					ps.pending = false;
				}
			}
			if(++m_acceptsSincePoolSweep >= 256)
				sweepPool();
		}
		m_haveScene = true;
		m_lastReport = rep;
		return c5r::Status::Ok();
	}
	c5r::Status draw(ID3D11DeviceContext* ctx, int pass, ID3D11RenderTargetView* rtv, ID3D11DepthStencilView* dsv, uint32_t w,
	                 uint32_t h, const FrameTextures& ft, LayerDrawStats* st) override
	{
		DrawTimes& dt = m_drawTimes[pass ? 1 : 0];   // ticket 5538 (log only)
		DrawLap lap(dt);
		if(st)
			*st = LayerDrawStats();
		if(!m_haveScene || !m_deviceOk)
			return c5r::Status::Ok();
		const int target = targetOf(pass);
		// ticket 0709 / 0789: the pass's store: the drawn tap's sightings and R3's evidence first (once per tap), then the
		// stored instances this frame draws besides the tap's own
		size_t kept = 0;
		KeepStats kst;
		PassStore& ps = m_ps[pass ? 1 : 0];
		const bool active = storeActive(pass) && target >= 0 && target == ps.target;
		KeepTap tap = m_tap;
		// ticket 5774: under the compositor's word the latch of P has spoken already (buildKept asks key by key)
		tap.ownedBits = m_tapRule ? ~m_own.exe : m_own.live ? m_own.bits : m_offlineBits;
		if(pass)
			tap.boxExact = false;   // ticket 0792: the exact box is the scene walk's (the reflection's store keeps the rebuilt box)
		if(active)
		{
			if(ps.pending)
			{
				lap.to(&dt.commitMs);   // ticket 5538
				ps.keep.commit(tap, &ps.held, ps.haveVp ? ps.tapVp : nullptr, ft.wrapPeriod, ps.seen);
				ps.pending = false;
				ps.seen.clear();
				if(pass == 0 && st)
				{
					st->handOverRecs = m_tapHandRecs;   // the R5 records of this tap, counted once (its first scene pass)
					st->handOverInst = m_tapHandInst;
				}
			}
			lap.to(&dt.keptMs);   // ticket 5538
			kept = buildKept(ps, (uint32_t)target, tap, ft, &kst, pass == 0 ? &m_frameKeptIds : nullptr);
			lap.to(&dt.restMs);
		}
		// the residual-flash check (checkMissed), with or without the store: this scene pass's drawn instances and camera
		if(pass == 0 && target >= 0 && ft.haveViewProj)
		{
			if(!active)
				m_frameKeptIds.clear();
			memcpy(m_frameVp, ft.viewProj, sizeof(m_frameVp));
			m_frameTap = tap.present;
			m_haveFrame = true;
		}
		if(st && pass == 0)
		{
			st->missed = m_missed;
			st->missedKnown = m_missedKnown;
			st->missedFrames = m_missedFrames;
			st->missedLandmarks = m_missedLm;   // ticket 0792
			st->missedChecked = m_missedChecked;
		}
		if(st && active)
		{
			st->keptInst = (uint32_t)kept;
			st->keepCandidates = kst.candidates;
			st->keepEntries = (uint32_t)ps.keep.size();
			st->keptReentry = kst.reentry;
			st->keptAbsent = kst.absent;
			st->keptLeft = kst.leftToExe;   // ticket 5774
			st->recsLeft = m_nextLeft;
			st->keptCut = kst.cut;
			st->sameCamera = kst.sameCamera;
			st->tapCut = !tap.complete;
			st->storeRemoved = ps.keep.removed();
			st->storeEvicted = ps.keep.evicted();
			st->storeBytes = (uint64_t)ps.keep.size() * (sizeof(Keep::Entry) + 32) + (pass == 0 ? m_poolBytes : 0);
			st->storePool = (uint32_t)m_pool.size();
			const auto& xc = ps.keep.exactCounters();   // ticket 0792
			st->exactTaps = xc.taps;
			st->exactRefused = xc.refusedTaps;
			st->exactOutside = xc.outside;
			st->exactRemoved = xc.removed;
			st->exactOutsideMax = xc.outsideMax;
			st->exactNoEvidence = xc.noEvidence;
			const KeepIndexTotals& ic = ps.keep.commitTotals();   // ticket 5555: the grid index's walks
			const KeepIndexTotals& is = ps.keep.selectTotals();
			st->indexCells = (uint32_t)ps.keep.cellCount();
			st->indexCommitWalks = ic.walks;
			st->indexCommitVisited = ic.visited;
			st->indexCommitEntries = ic.entries;
			st->indexSelectWalks = is.walks;
			st->indexSelectVisited = is.visited;
			st->indexSelectEntries = is.entries;
			st->indexFull = ic.full + is.full;
			noteStore(pass, kst, ps.keep.evicted());
		}
		if((m_scene.items.empty() && m_scene.cpuItems.empty() && !kept) || target < 0)
			return c5r::Status::Ok();
		ViewInput v;
		v.pass = pass ? DrawPass::Reflection : DrawPass::Scene;
		v.target = (uint32_t)target;
		v.rtv = rtv;
		v.dsv = dsv;
		v.viewport.Width = (float)w;
		v.viewport.Height = (float)h;
		v.viewport.MaxDepth = 1.0f;
		EnvInput env;
		for(int i = 0; i < 5; ++i)
			env.frame[i] = ft.t[i];
		// ticket 4882: t2-t4 by identity, t5 / t6 / t9 from the install; t7 / t8 the server's fog, else white / black
		lap.to(&dt.fillMs);   // ticket 5538
		m_inputs.fill(m_scene, (uint32_t)target, env);
		if(!env.frame[kFrameFogMask])
			env.frame[kFrameFogMask] = m_inputs.white();
		if(!env.frame[kFrameCloudBase])
			env.frame[kFrameCloudBase] = m_inputs.black();
		lap.to(&dt.camMs);   // ticket 5538
		CameraShift cam;
		if(ft.haveViewProj)
		{
			FrameCamera fc;
			fc.viewProj = ft.viewProj;
			fc.overlayProj = ft.haveFog ? ft.overlayProj : nullptr;
			fc.fowAnim = ft.haveFog ? ft.fowAnim : nullptr;
			fc.eye = ft.haveEye ? ft.eye : nullptr;   // ticket 0598: PS cb1 row 16, the main view's eye in both passes
			fc.width = w;
			fc.height = h;
			// ticket 0652 (city-renderer.md 17): each tapped constant at the wrap copy of this camera it was tapped through
			fc.wrapPeriod = ft.wrapPeriod;
			fc.overlayProjWrap[0] = ft.haveFog ? ft.overlayProjWrap[0] : nullptr;
			fc.overlayProjWrap[1] = ft.haveFog ? ft.overlayProjWrap[1] : nullptr;
			applyFrameCamera(m_scene, (uint32_t)target, fc, m_tapRows, &cam);
			noteWrap(pass, cam, ft.wrapPeriod);
		}
		lap.to(&dt.renderMs);   // ticket 5538
		DrawReport rep;
		c5r::Status s = m_scene.items.empty() && m_scene.cpuItems.empty() ? c5r::Status::Ok()
		                                                                  : m_renderer.draw(ctx, m_scene, v, env, &rep);
		lap.to(&dt.keptDrawMs);   // ticket 5538: nothing when no kept instance is drawn
		if(s.ok() && kept)
		{
			// ticket 0709: the kept instances at the frame's camera (each constant at its wrap copy, as the tap's), after the
			// tap's own; their cubes by identity as the tap's
			m_inputs.fill(ps.kept, (uint32_t)target, env);
			applyFrameCamera(ps.kept, (uint32_t)target, keptCamera(ft, w, h), ps.keptRows, nullptr);
			DrawReport rk;
			s = m_renderer.draw(ctx, ps.kept, v, env, &rk);
			rep.items += rk.items;
			rep.drawn += rk.drawn;
			rep.skipped += rk.skipped;
			rep.envMissing += rk.envMissing;
		}
		lap.to(&dt.restMs);   // ticket 5538
		if(st)
		{
			st->camConsts = cam.consts;
			st->wrapConsts = cam.wrapConsts;
			st->unfitConsts = cam.unfitConsts;
			st->shiftN = cam.n;
			st->shiftPxSum = cam.sumPx;
			st->shiftPxMax = cam.maxPx;
			st->items = rep.items;
			st->drawn = rep.drawn;
			st->skipped = rep.skipped;
			st->envMissing = rep.envMissing;
			st->unknownDraws = pass == 0 ? m_scene.unknownDraws : 0;
			st->problems = (uint32_t)rep.problems.size();
			st->envUnknown = m_inputs.counts().unknown;
			st->envLow = m_inputs.counts().lowMade;   // ticket 5341
			st->palNonFinite = rep.paletteNonFinite;   // ticket 5234
			st->palZeroBones = rep.paletteZeroBones;
			st->palViewsMade = rep.paletteViewsMade;
			st->palBadFile = rep.paletteBadFile;
		}
		if(rep.paletteNonFinite || rep.paletteZeroBones)
		{
			// ticket 5234 (fork #52): a skinned record whose used bones are not finite (not drawn) or all zero (drawn as the
			// EXE would: its vertices weighted to such a bone land at the world origin); at most every 10 s
			m_palBad += rep.paletteNonFinite + rep.paletteZeroBones;
			const int64_t now = Qpc();
			if(m_palBadQpc == 0 || QpcToMs(now - m_palBadQpc) >= 10000.0)
			{
				m_palBadQpc = now;
				const std::string file = rep.paletteBadFile >= 0 && (size_t)rep.paletteBadFile < m_lib.files().size()
				                             ? m_lib.files()[(size_t)rep.paletteBadFile].gr2
				                             : std::string("?");
				RNote("LOUD: models: the %s pass's tap frame %llu holds skinned instances whose palette rows are not "
				      "finite (%u, not drawn) or all zero for a used bone (%u, drawn), the first in %s (%llu so far; ticket "
				      "5234, at most every 10 s)",
				      pass ? "reflection" : "scene", (unsigned long long)m_scene.frameSeq, rep.paletteNonFinite,
				      rep.paletteZeroBones, file.c_str(), (unsigned long long)m_palBad);
			}
		}
		return s;
	}
	void clearScene() override
	{
		m_scene = ModelScene();
		m_tapRows.clear();
		m_haveScene = false;
		m_clearSeen.clear();   // ticket 4936: a load posts every footprint again (the producer's new epoch says the same)
		// ticket 0709 / 0789: a load forgets every sighting, both passes, and the keys seen dropped
		for(PassStore& ps : m_ps)
		{
			ps.keep.clear();
			ps.seen.clear();
			ps.held.clear();
			ps.pending = false;
			ps.haveVp = false;
			ps.target = -1;
			ps.kept = ModelScene();
			ps.keptRows.clear();
		}
		m_seenDropped.keys.clear();
		m_r5Left.clear();   // ticket 0845
		m_tapWord = m_tapRule = false;   // ticket 5774
		m_nextParts.clear();
		m_haveFrame = false;
		m_frameTapIds.clear();
		m_frameKeptIds.clear();
		m_pool.clear();
		m_poolBytes = 0;
		m_tap = KeepTap();
		m_wsJobs.clear();   // ticket 5529: a load forgets the moved wonders' shadows (the placer's decisions go with its loadSeq)
		publishWonderMoves();   // ticket 5885: and their grounds go back (nothing when none was published)
	}
	void setDrawAll(bool all) override { m_drawAll = all; }
	void setPaletteOwn(bool own) override   // ticket 5234
	{
		m_renderer.setPaletteBuffer(own ? PaletteBuffer::Own : PaletteBuffer::Rows);
	}
	void setKeep(const KeepOptions& o) override   // ticket 0709; 0789: the reflection pass's store only with the store's rules
	{
		m_keepOpt = o;
		m_ps[0].keep.configure(o);
		KeepOptions r = o;
		r.on = o.on && o.store;
		m_ps[1].keep.configure(r);
	}
	void setOwnership(const ModelOwnership& o) override { m_own = o; }   // ticket 0789
	bool setNextFrame(bool next) override   // ticket 5774
	{
		m_nextFrame = next;
		return m_tapWord && m_tapNext != next;
	}
	void forgetClasses(uint32_t bits) override   // ticket 5728
	{
		for(PassStore& ps : m_ps)
			ps.keep.forgetClasses(bits);
	}
	std::string describe() const override
	{
		char b[768];
		const LibraryCounts& c = m_lib.counts();
		size_t prepared = 0;
		for(bool p : m_prepared)
			prepared += p ? 1 : 0;
		const InstallInputs::Counts& ic = m_inputs.counts();
		_snprintf_s(b, sizeof(b), _TRUNCATE,
		            "library %u files (%u ok), %u keys, %u collisions; wire index: %u files failed, %u textures missing, "
		            "%.1f s; open %.0f ms; renderer %s, %llu files drawable (%s), %u prepare failures; GPU %llu bytes; "
		            "PS inputs (4882): %u cube identities (%u cubes of %u names) and %u of the Low packs (5341), %u made (%u Low), "
		            "%u unknown, %u failed, Buildings volume from file %d, TerrainFOW volume from file %d, %.0f ms",
		            c.files, c.filesOk, c.keys, c.keyCollisions, m_index ? m_index->failedFiles() : 0u,
		            m_index ? m_index->missingTextures() : 0u, m_index ? m_index->buildSeconds() : 0.0, m_openMs,
		            m_deviceOk ? "made" : "not made", (unsigned long long)prepared,
		            HasPrepare<ModelRenderer>::value ? "ModelRenderer::prepare" : "assumed: buffers at first draw",
		            m_prepareFailed, (unsigned long long)m_renderer.gpuBytes(), ic.identities, ic.cubes, ic.candidates,
		            ic.lowIdentities, ic.made, ic.lowMade, ic.unknown, ic.failed, ic.buildingsFromFile ? 1 : 0, ic.fowFromFile ? 1 : 0, ic.openMs);
		return b;
	}

private:
	// Ticket 0652: the first record drawn through a wrap copy is noted once. Ticket 0659 (city-renderer.md 17.9): constants
	// more than a quarter wrap period from every copy (a far camera jump between the tap and the frame) are drawn at the
	// nearest copy and noted plainly with the counts, at most every 10 s; only constants more than two periods away (no
	// camera of this map: a fault) draw nothing and are named LOUD, the first time and then at most every 10 s.
	void noteWrap(int pass, const CameraShift& cam, float wrapPeriod)
	{
		const int p = pass ? 1 : 0;
		m_wrapTotal[p] += cam.wrapConsts;
		if(cam.wrapConsts && !m_wrapNoted[p])
		{
			m_wrapNoted[p] = true;
			RNote("models: the %s pass draws %u tapped constant(s) through a wrap copy of the frame's camera (wrap period %.1f; "
			      "ticket 0652; noted once)", p ? "reflection" : "scene", cam.wrapConsts, wrapPeriod);
		}
		const int64_t now = Qpc();
		if(cam.farConsts)
		{
			// ticket 0659: a far camera jump (a minimap click, a jump by a notification or LookAt) is a player's action, no
			// fault: the jump's frame draws the tapped records at the nearest copy; a plain note, at most every 10 s
			m_far[p].consts += cam.farConsts;
			m_far[p].frames++;
			m_far[p].inst += cam.farInstances;
			m_far[p].onScreen += cam.farOnScreen;
			m_far[p].onScreenView0 += cam.farOnScreenView0;
			if(m_far[p].noteQpc == 0 || QpcToMs(now - m_far[p].noteQpc) >= 10000.0)
			{
				m_far[p].noteQpc = now;
				RNote("models: camera jump of more than a quarter wrap period (wrap period %.1f): the %s pass draws %u tapped "
				      "constant(s) at the nearest copy, %u of their %u instance origins in the frame (at view 0: %u) (totals: %llu "
				      "constants in %llu frames, %llu of %llu origins in the frame, at view 0 %llu; ticket 0659, at most every 10 s)",
				      wrapPeriod, p ? "reflection" : "scene", cam.farConsts, cam.farOnScreen, cam.farInstances,
				      cam.farOnScreenView0, (unsigned long long)m_far[p].consts, (unsigned long long)m_far[p].frames,
				      (unsigned long long)m_far[p].onScreen, (unsigned long long)m_far[p].inst,
				      (unsigned long long)m_far[p].onScreenView0);
			}
		}
		if(!cam.unfitConsts)
			return;
		// a fault: tapped rows more than two wrap periods from the frame's camera are no camera of this map
		m_unfitTotal[p] += cam.unfitConsts;
		m_unfitFrames[p]++;
		if(m_unfitLoudQpc[p] == 0 || QpcToMs(now - m_unfitLoudQpc[p]) >= 10000.0)
		{
			m_unfitLoudQpc[p] = now;
			RNote("LOUD: models: %u tapped constant(s) of the %s pass lie more than two wrap periods from the frame's camera "
			      "(wrap period %.1f): no camera of this map, their records are not drawn this frame (totals: %llu constants in "
			      "%llu frames; drawn through a wrap copy %llu)",
			      cam.unfitConsts, p ? "reflection" : "scene", wrapPeriod, (unsigned long long)m_unfitTotal[p],
			      (unsigned long long)m_unfitFrames[p], (unsigned long long)m_wrapTotal[p]);
		}
	}
	// pass 0: the target with the largest area (the scene); pass 1: the largest other one (the water reflection)
	int targetOf(int pass) const { return TargetOf(m_scene, pass); }

	// ---- ticket 0709 ----
	// Every instance of materials 3-5 of `target` in the scene's items and CPU-built items: fn(cpu, index, instance, id, origin)
	template <class Fn>
	static void forEachKeepInstance(const ModelScene& s, uint32_t target, Fn fn)
	{
		for(size_t i = 0; i < s.items.size(); ++i)
		{
			const DrawItem& it = s.items[i];
			if(it.target != target || !KeepMaterial(it.material))
				continue;
			const uint32_t n = it.material == Material::Single ? 1u : it.instanceCount;
			for(uint32_t k = 0; k < n; ++k)
			{
				const size_t r3 = (size_t)it.instRow + (size_t)k * 4 + 3;
				if(r3 >= s.rows.size())
					break;
				fn(false, (uint32_t)i, k, KeepId(false, it.file, it.part, nullptr, it.material, s.rows[r3]), s.rows[r3]);
			}
		}
		for(size_t i = 0; i < s.cpuItems.size(); ++i)
		{
			const CpuDrawItem& it = s.cpuItems[i];
			if(it.target != target || !KeepMaterial(it.material))
				continue;
			const uint32_t n = it.material == Material::Single ? 1u : it.instanceCount;
			for(uint32_t k = 0; k < n; ++k)
			{
				const size_t r3 = (size_t)it.instRow + (size_t)k * 4 + 3;
				if(r3 >= s.rows.size())
					break;
				fn(true, (uint32_t)i, k, KeepId(true, 0, 0, &it.key, it.material, s.rows[r3]), s.rows[r3]);
			}
		}
	}
	// A constant's rows 0-3 (the view-projection it was tapped with) as 16 floats
	static bool constCamera(const ModelScene& s, uint32_t c, float vp[16])
	{
		if(c == kNoConst || c >= s.consts.size() || s.consts[c].rows < 4 || (size_t)s.consts[c].firstRow + 4 > s.rows.size())
			return false;
		for(int k = 0; k < 4; ++k)
		{
			const Float4& r = s.rows[s.consts[c].firstRow + k];
			vp[k * 4 + 0] = r.x;
			vp[k * 4 + 1] = r.y;
			vp[k * 4 + 2] = r.z;
			vp[k * 4 + 3] = r.w;
		}
		return true;
	}
	// The tap's main camera on the scene target: the VS cb1 constant most of its draws use (any flag; the wrap views'
	// draws use their own), its rows 0-3 as tapped
	static bool mainCamera(const TapFrame& f, const ModelScene& s, uint32_t target, float vp[16])
	{
		std::map<uint32_t, uint32_t> uses;
		for(const TapDraw& d : f.draws)
			if(d.target == target && d.vsCb1 != kNoConst)
				uses[d.vsCb1]++;
		uint32_t best = kNoConst, n = 0;
		for(const auto& kv : uses)
			if(kv.second > n)
			{
				best = kv.first;
				n = kv.second;
			}
		(void)s;
		if(best == kNoConst || best >= f.consts.size() || f.consts[best].rows < 4 ||
		   (size_t)f.consts[best].firstRow + 4 > f.rows.size())
			return false;
		for(int k = 0; k < 4; ++k)
		{
			const Float4& r = f.rows[f.consts[best].firstRow + k];
			vp[k * 4 + 0] = r.x;
			vp[k * 4 + 1] = r.y;
			vp[k * 4 + 2] = r.z;
			vp[k * 4 + 3] = r.w;
		}
		return true;
	}
	FrameCamera keptCamera(const FrameTextures& ft, uint32_t w, uint32_t h) const
	{
		FrameCamera fc;
		fc.viewProj = ft.viewProj;
		fc.overlayProj = ft.haveFog ? ft.overlayProj : nullptr;
		fc.fowAnim = ft.haveFog ? ft.fowAnim : nullptr;
		fc.eye = ft.haveEye ? ft.eye : nullptr;
		fc.width = w;
		fc.height = h;
		fc.wrapPeriod = ft.wrapPeriod;
		fc.overlayProjWrap[0] = ft.haveFog ? ft.overlayProjWrap[0] : nullptr;
		fc.overlayProjWrap[1] = ft.haveFog ? ft.overlayProjWrap[1] : nullptr;
		return fc;
	}
	// ---- ticket 0808 ----
	// RoadLayout's bridges: with a placer in the slot (srv_extras.h: the roads producer's, only while RoadLayout is in force
	// and its production is), every CPU-built bridge draw (its vertex buffer once seen with the bridge's texture, so its other
	// passes follow) is turned and moved onto our road's crossing of its hex edge (new instance rows appended to the frame's
	// rows), dropped where our layout draws no road across that edge, or kept as tapped; one bridge per edge and target.
	// Without a placer nothing changes (RoadLayout 0: the frame as before, byte for byte).
	// Ticket 5857: single draws that do not fit the buffers they name are left to the EXE (no item, so never a key of the
	// identity set); counted over all taps, the first of each kind said once (D377). The compositor names the bound buffers'
	// real sizes at its first such draw.
	void noteBadDraws(const TapFrame& f, const ResolveReport& rep, const CpuResolveReport& crep)
	{
		m_badEmpty += rep.empty;
		if(!crep.badRange && !crep.badStride)
			return;
		m_badRange += crep.badRange;
		m_badStride += crep.badStride;
		const int32_t at[2] = {crep.firstBadRange, crep.firstBadStride};
		for(int k = 0; k < 2; ++k)
		{
			if(at[k] < 0 || m_badSaid[k] || (size_t)at[k] >= f.draws.size())
				continue;
			m_badSaid[k] = true;
			const TapDraw& d = f.draws[(size_t)at[k]];
			const CpuBuffer* ib = m_cpu.get(GeomKind::Index32, d.key.ib);
			const CpuBuffer* vb = m_cpu.get(GeomKind::Vertex, d.key.vb);
			RNote("LOUD: models: one city mesh draw (wall, Great Wall or bridge) does not fit its buffers and is left to the game, "
			      "the rest of the frame is drawn: %s (frame %llu, draw %d of %zu, %s, indices %u + %u of %zu held, vertex stride %u "
			      "held, buffers %016llx / %016llx); said once per kind, counted as ' bad range= stride= empty=' in the models line",
			      k ? "a wrong vertex stride" : "its index range ends past its index buffer", (unsigned long long)f.frameSeq, (int)at[k],
			      f.draws.size(), d.material == Material::Blocks ? "wall programs" : "single-model programs", d.key.startIndex,
			      d.key.indexCount, ib ? ib->bytes.size() / 4 : (size_t)0, vb ? vb->stride : 0u, (unsigned long long)d.key.ib,
			      (unsigned long long)d.key.vb);
		}
	}
	// Ticket 0791: the accepted taps with a CPU-built draw whose buffers the store lacks (resolveCpu's noGeometry), and of
	// those draws the ones the server must draw (the compositor DROPPED or HELD them): those are missing from both
	// pictures. resolveCpu's rule for a CPU-built draw: an R32 key on the block or material-3 programs no file resolved.
	void countNoGeometry(const TapFrame& f, const ModelScene& s, const CpuResolveReport& crep)
	{
		if(!crep.noGeometry)
			return;
		m_noGeomTaps++;
		std::vector<bool> byFile(f.draws.size(), false);
		for(const DrawItem& it : s.items)
			if(it.tapDraw < byFile.size())
				byFile[it.tapDraw] = true;
		uint64_t holes = 0;
		for(size_t i = 0; i < f.draws.size(); ++i)
		{
			const TapDraw& d = f.draws[i];
			if(!(d.key.flags & kWireIndex32) || (d.material != Material::Blocks && d.material != Material::Single) || byFile[i] ||
			   !ServerDrawsRecord(d.flags))
				continue;
			if(!m_cpu.has(GeomKind::Index32, d.key.ib) || !m_cpu.has(GeomKind::Vertex, d.key.vb))
				holes++;
		}
		if(holes)
		{
			m_noGeomDroppedTaps++;
			m_noGeomDropped += holes;
		}
	}
	void placeBridges(ModelScene& s)
	{
		for(const CpuDrawItem& it : s.cpuItems)
			if(srvextras::IsBridgeTexture(it.t0) && m_bridgeVbs.size() < 4096)
				m_bridgeVbs.insert(it.key.vb);
		const std::shared_ptr<const srvextras::BridgePlacer> pl = srvextras::GetBridgePlacer();
		if(!pl)
		{
			if(m_bridgeGen)
				RNote("models: bridges: no placer (RoadLayout's production withdrawn): the EXE's bridges as tapped");
			m_bridgeGen = 0;
			return;
		}
		if(pl->generation() != m_bridgeGen)
		{
			m_bridgeGen = pl->generation();
			m_bridgeDetail = 0;
			m_bridgeLogged.clear();
			RNote("models: bridges: placer %llu: the EXE's road and rail bridges onto RoadLayout's river crossings (totals so far: "
			     "seen %llu moved %llu dropped %llu kept %llu duplicate %llu fit_failed %llu)",
			     (unsigned long long)m_bridgeGen, (unsigned long long)m_bridgeT.seen, (unsigned long long)m_bridgeT.moved,
			     (unsigned long long)m_bridgeT.dropped, (unsigned long long)m_bridgeT.kept, (unsigned long long)m_bridgeT.duplicate,
			     (unsigned long long)m_bridgeT.fitFailed);
		}
		bool any = false;
		for(const CpuDrawItem& it : s.cpuItems)
			if(m_bridgeVbs.count(it.key.vb))
			{
				any = true;
				break;
			}
		if(!any)
			return;
		std::set<std::pair<uint32_t, uint64_t>> placed;   // (target, edge)
		std::vector<CpuDrawItem> keep;
		keep.reserve(s.cpuItems.size());
		for(const CpuDrawItem& item : s.cpuItems)
		{
			if(!m_bridgeVbs.count(item.key.vb))
			{
				keep.push_back(item);
				continue;
			}
			m_bridgeT.seen++;
			const CpuBuffer* vb = m_cpu.get(GeomKind::Vertex, item.key.vb);
			if(!vb || (size_t)item.instRow + 4 > s.rows.size())
			{
				m_bridgeT.noBuffer++;
				keep.push_back(item);
				continue;
			}
			float rin[16];
			memcpy(rin, &s.rows[item.instRow], sizeof(rin));
			const srvextras::BridgePlaceResult r = pl->place(rin, vb->bytes.data(), vb->bytes.size(), vb->stride);
			const char* what = "kept";
			uint64_t outcome = 0;   // ticket 0913: 0 kept, 1 moved, 2 dropped, 3 duplicate, 4 no axis (the detail lines' key)
			if(r.fitFailed)
			{
				m_bridgeT.fitFailed++;
				what = "kept (no bridge axis in its mesh)";
				outcome = 4;
				keep.push_back(item);
			}
			else if(r.move == srvextras::BridgeMove::Drop)
			{
				m_bridgeT.dropped++;
				outcome = 2;
				what = !r.byEnds   ? "dropped (our layout draws no road across this edge)"
				       : r.edgeKey ? "dropped (its centre far from every edge middle; its ends span this edge, which our layout does not join)"
				                   : "dropped (its centre far from every edge middle; its ends span no hex edge)";
			}
			else if(r.move == srvextras::BridgeMove::Move)
			{
				if(!placed.insert(std::make_pair(item.target, r.edgeKey)).second)
				{
					m_bridgeT.duplicate++;
					outcome = 3;
					what = "dropped (a second bridge on this edge)";
				}
				else
				{
					m_bridgeT.moved++;
					m_bridgeT.maxShift = (std::max)(m_bridgeT.maxShift, r.shift);
					m_bridgeT.maxTurn = (std::max)(m_bridgeT.maxTurn, std::fabs(r.turnDeg));
					CpuDrawItem moved = item;
					moved.instRow = (uint32_t)s.rows.size();
					for(int k = 0; k < 4; ++k)
						s.rows.push_back(Float4{r.rows[4 * k], r.rows[4 * k + 1], r.rows[4 * k + 2], r.rows[4 * k + 3]});
					keep.push_back(moved);
					outcome = 1;
					what = r.byEnds ? "moved (its centre far from every edge middle; fitted by its deck ends)" : "moved";
				}
			}
			else
			{
				m_bridgeT.kept++;
				what = "kept (not placeable: off the map or not finite)";
				keep.push_back(item);
			}
			// ticket 0913: a kept or dropped bridge, and one placed by its deck ends, always writes its line (once per vertex
			// buffer, target and outcome over the session, up to kBridgeAlwaysMax lines), outside the 24 lines per placer that
			// a plain move may use (0893: the budget, used up by moves and drops, hid the one kept bridge)
			const uint64_t lineKey = item.key.vb ^ ((uint64_t)item.target << 56) ^ (outcome << 48);
			bool write = false;
			if(outcome != 1 || r.byEnds)
			{
				if(m_bridgeAlways.size() < kBridgeAlwaysMax)
					write = m_bridgeAlways.insert(lineKey).second;
				else if(!m_bridgeAlwaysFull)
				{
					m_bridgeAlwaysFull = true;
					RNote("models: bridges: %u kept, dropped or end-fitted bridge lines written this session; further such lines are "
					     "not written (the totals still count them)",
					     (unsigned)kBridgeAlwaysMax);
				}
			}
			else if(m_bridgeDetail < 24 && m_bridgeLogged.insert(lineKey).second)
			{
				m_bridgeDetail++;
				write = true;
			}
			if(write)
			{
				const uint64_t e = r.edgeKey ? r.edgeKey - 1 : 0;
				RLog("models: bridge vb %016llx target %u at (%.1f, %.1f, %.1f): %s; placer %llu; edge plot %llu dir %llu, %.1f from its "
				     "middle, moved %.1f, turned %.1f deg",
				     (unsigned long long)item.key.vb, item.target, rin[12], rin[13], rin[14], what, (unsigned long long)m_bridgeGen,
				     (unsigned long long)(r.edgeKey ? e / 6 : 0), (unsigned long long)(r.edgeKey ? e % 6 : 0), r.edgeDist, r.shift,
				     r.turnDeg);
			}
		}
		s.cpuItems.swap(keep);
	}
	// ---- ticket 5512 ----
	// [Extras] WonderPlacement (srv_wonder_place.h; research/05-graphics-composition/wonder-placement.md 7): with a world
	// handed over (only while the extra is in effect), every resolved record of a wonder file (its file used by the Wonder
	// source alone, of one DisplayPosition class 2 or 4) whose origin is a city's corner of that class gets its instance rows
	// appended with the origin moved to the corner the placer chose (one decision per city, class and stock corner for the
	// session); the record then points at the new rows. Every part of the wonder (one matrix) moves alike, in both passes,
	// and the model store sees the moved origin from the first frame on. Without a world: nothing, not even a count.
	void setWonderWorld(std::shared_ptr<const srvwonders::World> w) override
	{
		std::lock_guard<std::mutex> lk(m_wonderMx);
		m_wonderWorldIn = std::move(w);
	}
	static std::vector<std::string> FeatureColumns() { return {"ID", "Type"}; }
	void buildWonderTables(c5m::TableSource& db)
	{
		m_fileClass.assign(m_lib.files().size(), 0);
		std::map<std::string, int> typeClass;   // WonderArtInfo Type -> DisplayPosition (-1: two buildings disagree)
		for(const c5r::cities::DisplayBuilding& b : m_art.displayBuildings())
			for(const c5r::cities::WonderForm& f : b.forms)
			{
				auto it = typeClass.find(f.type);
				if(it == typeClass.end())
					typeClass[f.type] = b.displayPosition;
				else if(it->second != b.displayPosition)
					it->second = -1;
			}
		for(const Model& m : m_lib.models())
		{
			if(m.source != Source::Wonder || m.file < 0 || (size_t)m.file >= m_fileClass.size())
				continue;
			int& fc = m_fileClass[(size_t)m.file];
			for(const std::string& t : m.wonderTypes)
			{
				auto it = typeClass.find(t);
				if(it == typeClass.end() || it->second <= 0)
					continue;
				fc = fc == 0 || fc == it->second ? it->second : -1;
			}
		}
		// a file another source uses too (a landmark row, a city set) is never moved
		for(size_t f = 0; f < m_fileClass.size(); ++f)
			if(m_fileClass[f] > 0 && (m_fileSources[f].size() != 1 || *m_fileSources[f].begin() != KeySource::Wonder))
				m_fileClass[f] = -1;
		std::set<int> wooded;
		std::vector<c5m::DbRow> rows;
		c5m::Error e;
		if(db.rows("Features", FeatureColumns(), rows, &e))
		{
			for(const c5m::DbRow& r : rows)
				if(r.size() >= 2 && !r[0].null && !r[1].null && (r[1].text == "FEATURE_FOREST" || r[1].text == "FEATURE_JUNGLE"))
					wooded.insert(std::atoi(r[0].text.c_str()));
		}
		else
			m_wonderWoodsWhy = "Features: " + e.what;
		m_placer.setWooded(wooded);
		uint32_t c2 = 0, c4 = 0, conflict = 0;
		for(int c : m_fileClass)
		{
			c2 += c == 2;
			c4 += c == 4;
			conflict += c < 0;
		}
		m_wonderFiles2 = c2;
		m_wonderFiles4 = c4;
		m_wonderFilesConflict = conflict;
		m_wonderWooded = (uint32_t)wooded.size();
	}
	void placeWonders(ModelScene& s, const TapFrame& f)
	{
		std::shared_ptr<const srvwonders::World> w;
		{
			std::lock_guard<std::mutex> lk(m_wonderMx);
			w = m_wonderWorldIn;
		}
		if(!w)
			return;
		if(!m_wonderEver)
		{
			m_wonderEver = true;
			RNote("models: wonders: WonderPlacement (ticket 5512): wonder files of class 2: %u, class 4: %u, never moved (another "
			      "source uses the file, or its buildings disagree on the class): %u; wooded features %u%s%s",
			      m_wonderFiles2, m_wonderFiles4, m_wonderFilesConflict, m_wonderWooded, m_wonderWoodsWhy.empty() ? "" : ": ",
			      m_wonderWoodsWhy.c_str());
		}
		if(w != m_wonderWorld)
		{
			const bool newLoad = !m_wonderWorld || m_wonderWorld->loadSeq != w->loadSeq;
			m_wonderWorld = w;
			if(newLoad)
			{
				m_wonderLines = 0;
				m_wsJobs.clear();   // ticket 5529
			}
			else if(!m_wsJobs.empty())
			{
				// ticket 5529: a city gone from the world (razed) takes its wonders' shadows with it
				std::vector<std::pair<int32_t, int32_t>> cities;
				cities.reserve(w->cities.size());
				for(const srvwonders::City& c : w->cities)
					cities.emplace_back(c.x, c.y);
				m_wsPruned += m_wsJobs.prune(cities);
			}
		}
		m_placer.setWorld(m_wonderWorld.get());
		if(m_wonderWorld->ready())   // ticket 5547: without the plot table the placer moves nothing: no evidence of an absence
		{
			m_wsJobs.beginTap();
			m_wsTapRead = true;
		}
		// the records to place: a wonder file of class 2 or 4 (one placement per record; its instances each)
		bool any = false;
		for(const DrawItem& it : s.items)
			if(it.file < m_fileClass.size() && (m_fileClass[it.file] == 2 || m_fileClass[it.file] == 4))
			{
				any = true;
				break;
			}
		if(!any)
			return;
		for(const DrawItem& it : s.items)
		{
			if(it.file >= m_fileClass.size() || (m_fileClass[it.file] != 2 && m_fileClass[it.file] != 4))
				continue;
			const uint32_t n = it.instanceCount ? it.instanceCount : 1;
			for(uint32_t i = 0; i < n; ++i)
				if((size_t)it.instRow + 4 * (i + 1) <= s.rows.size())
				{
					float r[16];
					memcpy(r, &s.rows[it.instRow + 4 * i], sizeof(r));
					m_placer.note(m_fileClass[it.file], r);
				}
		}
		for(DrawItem& it : s.items)
		{
			if(it.file >= m_fileClass.size())
				continue;
			const int cls = m_fileClass[it.file];
			if(cls != 2 && cls != 4)
			{
				if(cls < 0 && m_fileSources[it.file].count(KeySource::Wonder))
					m_wonderNoClass++;
				continue;
			}
			const uint32_t n = it.instanceCount ? it.instanceCount : 1;
			if((size_t)it.instRow + 4 * n > s.rows.size())
				continue;
			std::vector<Float4> rows(s.rows.begin() + it.instRow, s.rows.begin() + it.instRow + 4 * n);
			bool movedAny = false;
			for(uint32_t i = 0; i < n; ++i)
			{
				float r[16];
				memcpy(r, &rows[4 * i], sizeof(r));
				const float before[3] = {r[12], r[13], r[14]};
				float before16[16];   // ticket 5547
				memcpy(before16, r, sizeof(before16));
				const srvwonders::PlaceResult pr = m_placer.place(cls, r);
				if(pr.moved)
				{
					// ticket 5529: the moved part's shadow job (the EXE's rows and the placer's), for a record the server draws
					// (the compositor dropped or held the EXE's colour draw; every record in the tests' draw-all)
					const bool serverDraws = m_drawAll || (it.tapDraw < f.draws.size() && ServerDrawsRecord(f.draws[it.tapDraw].flags));
					if(serverDraws && pr.city >= 0 && (size_t)pr.city < m_wonderWorld->cities.size())
					{
						srvwonders::ShadowJob j;
						j.file = it.file;
						j.part = it.part;
						memcpy(j.stock, &rows[4 * i], sizeof(j.stock));
						memcpy(j.moved, r, sizeof(j.moved));
						j.waterZ = waterZOf(s, it);
						j.cityX = m_wonderWorld->cities[(size_t)pr.city].x;
						j.cityY = m_wonderWorld->cities[(size_t)pr.city].y;
						const uint32_t bit = it.tapDraw < f.draws.size() ? DrawBit(f.draws[it.tapDraw]) : 0u;   // ticket 5547
						j.bit = bit ? bit : (uint32_t)VPMODE_CITIES;
						if(m_wsJobs.add(j))
							m_wsAdded++;
					}
					else
						m_wsJobs.see(it.file, it.part, before16);   // ticket 5547: the EXE drew it: there all the same
					memcpy(&rows[4 * i], r, sizeof(r));
					movedAny = true;
				}
				if(pr.decidedNow && pr.city >= 0 && m_wonderLines < kWonderLinesMax)
				{
					m_wonderLines++;
					const srvwonders::City& c = m_wonderWorld->cities[(size_t)pr.city];
					char tail[96] = "";
					if(pr.moved)
						_snprintf_s(tail, sizeof(tail), _TRUNCATE, " to the corner at %.0f deg, by (%.1f, %.1f, %.1f)",
						         srvwonders::CornerAngleDeg(pr.corner), pr.dx, pr.dy, pr.dz);
					RLog("models: wonder %s (class %d) of the city at (%d, %d), on its corner at %.0f deg (%s out) at (%.1f, %.1f, "
					     "%.1f): %s%s",
					     m_lib.files()[it.file].gr2.c_str(), cls, c.x, c.y, srvwonders::CornerAngleDeg(pr.stock),
					     pr.ring == 1 ? "one radius" : "two radii", before[0], before[1], before[2], srvwonders::WhyName(pr.why),
					     tail);
				}
			}
			if(!movedAny)
				continue;
			it.instRow = (uint32_t)s.rows.size();
			s.rows.insert(s.rows.end(), rows.begin(), rows.end());
		}
	}
	// Ticket 5547: after placeWonders read a tap (its records marked the jobs they hold), the jobs whose part the game took
	// away go (ShadowJobs::endTap); once per Present (a tap accepted again says nothing new). m_tap is this tap's already.
	void endWonderTap(const TapFrame& f, const ModelScene& s)
	{
		const bool read = m_wsTapRead;
		m_wsTapRead = false;
		if(!read || m_wsJobs.empty() || (int64_t)f.presentCount == m_wsTapPresent)
			return;
		m_wsTapPresent = (int64_t)f.presentCount;
		srvwonders::JobTap t;
		t.evidence = m_tap.complete && m_tap.evidence;
		t.tappedBits = m_tap.tappedBits;
		const int target = TargetOf(s, 0);
		t.haveVp = target >= 0 && mainCamera(f, s, (uint32_t)target, t.vp);
		t.period = m_wonderWorld->wrapX ? srvwonders::kPlotPitch * (float)m_wonderWorld->width : 0.0f;
		m_wsGone += m_wsJobs.endTap(t);
	}
	// ---- ticket 5885 (5878's design A, the decals; wonder-placement.md 7.10.12) ----
	// After a tap was read (and at a load): the session's jobs as one move per (file, stock origin), each with its file's
	// ground names, published as a new snapshot when the list changed. With the extra off no job is ever made, so nothing
	// is read and nothing is published (wonderMoves() stays null).
	void publishWonderMoves()
	{
		std::vector<srvwonders::WonderMove> mv;
		if(!m_wsJobs.empty() && !m_groundStarted)
		{   // once per layer, at the first moved wonder: the ground names of every file of class 2 or 4, read on a thread of
			// its own (about 0.45 s on the workstation, 2026-12-21: on this poll it held one frame that long). Until it ends the
			// moves go out without names (the ground stays at the game's spot); the snapshot after it carries them.
			m_groundStarted = true;
			std::vector<std::string> names(m_fileClass.size());
			std::vector<float> scales(m_fileClass.size(), 1.0f);   // ticket 5887: the tree cut in the library's frame
			for(size_t f = 0; f < m_fileClass.size() && f < m_lib.files().size(); ++f)
				if((m_fileClass[f] == 2 || m_fileClass[f] == 4) && m_lib.files()[f].ok)
				{
					names[f] = m_lib.files()[f].gr2;
					scales[f] = m_lib.files()[f].scale;
				}
			const c5r::gamefs::GameFiles* files = &m_files;   // const reads of mapped packs and loose files; m_files outlives the read
			m_groundFuture = std::async(std::launch::async, [files, names, scales]() {
				GroundRead r;
				r.st = srvwonders::ReadWonderGroundNames(*files, names, r.ground, &r.rep, &scales, &r.stencil);
				return r;
			});
		}
		if(m_groundStarted && !m_groundRead && m_groundFuture.valid() &&
		   m_groundFuture.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
		{
			m_groundRead = true;
			GroundRead r = m_groundFuture.get();
			if(!r.st.ok())
				RNote("LOUD: models: wonder ground (ticket 5885): the files' ground names could not be read, the moved wonders' painted "
				      "ground stays where the game puts it: %s", r.st.str().c_str());
			else
			{
				m_fileGround = std::move(r.ground);
				m_fileStencil = std::move(r.stencil);
				RNote("models: wonder ground (ticket 5885): ground names of %u wonder files read (%u with a painted ground, %u names; %u "
				      "with a tree cut, %u triangles (ticket 5887); %u unreadable%s%s) in %.0f ms, off the model poll",
				      r.rep.read, r.rep.withGround, r.rep.names, r.rep.withStencil, r.rep.stencilTriangles, r.rep.unreadable,
				      r.rep.firstProblem.empty() ? "" : ", first problem: ", r.rep.firstProblem.c_str(), r.rep.ms);
			}
		}
		for(const srvwonders::ShadowJob& j : m_wsJobs.jobs())
		{
			srvwonders::WonderMove m;
			m.file = j.file;
			m.stock[0] = j.stock[12];
			m.stock[1] = j.stock[13];
			m.moved[0] = j.moved[12];
			m.moved[1] = j.moved[13];
			m.cityX = j.cityX;
			m.cityY = j.cityY;
			bool dup = false;   // one per (file, stock origin): the parts of one wonder move alike
			for(const srvwonders::WonderMove& o : mv)
				dup = dup || (o.file == m.file && std::fabs(o.stock[0] - m.stock[0]) < 0.0625f && std::fabs(o.stock[1] - m.stock[1]) < 0.0625f);
			if(dup)
				continue;
			if(j.file < m_fileGround.size())
				m.ground = m_fileGround[j.file];
			if(j.file < m_fileStencil.size() && !m_fileStencil[j.file].empty())
			{   // ticket 5887: the tree cut at the stock rows (the EXE's clearing) and at the moved rows
				srvwonders::StencilToWorld(m_fileStencil[j.file], j.stock, m.cutStock);
				srvwonders::StencilToWorld(m_fileStencil[j.file], j.moved, m.cutMoved);
			}
			mv.push_back(m);
		}
		if(mv == m_wmLast && (m_wmVersion || mv.empty()))
			return;
		m_wmLast = mv;
		std::shared_ptr<srvwonders::WonderMoves> out = std::make_shared<srvwonders::WonderMoves>();
		out->version = ++m_wmVersion;
		out->loadSeq = m_wonderWorld ? m_wonderWorld->loadSeq : 0;
		out->moves = std::move(mv);
		m_wmPublished++;
		std::lock_guard<std::mutex> lk(m_wonderMx);
		m_wmOut = std::move(out);
	}
	std::shared_ptr<const srvwonders::WonderMoves> wonderMoves() const override
	{
		std::lock_guard<std::mutex> lk(m_wonderMx);
		return m_wmOut;
	}
	// ---- ticket 5529: the moved wonders' shadow (srv_wonder_shadow.h; wonder-placement.md 7.10) ----
	// The mask PS's cb1[20].x: the record's tapped colour-pass PS cb1 row 20.x, equal to the mask pass's (7.10.1, 64 of 64
	// pairs); kWaterZ when the record has none or a value out of reason (counted).
	float waterZOf(const ModelScene& s, const DrawItem& it)
	{
		if(it.psCb1 != kNoConst && it.psCb1 < s.consts.size())
		{
			const TapConst& c = s.consts[it.psCb1];
			const size_t row = (size_t)c.firstRow + 20;
			if(c.rows > 20 && row < s.rows.size())
			{
				const float z = s.rows[row].x;
				if(std::isfinite(z) && z > -1000.0f && z < 1000.0f)
				{
					if(std::fabs(z - srvwonders::kWaterZ) > 0.01f)
						m_wsWaterOther++;
					return z;
				}
			}
		}
		m_wsWaterDefault++;
		return srvwonders::kWaterZ;
	}
	// The jobs that can reach this slot's map
	void reachingJobs(const float* sm0, float period, std::vector<srvwonders::ShadowJob>& out) const
	{
		out.clear();
		for(const srvwonders::ShadowJob& j : m_wsJobs.jobs())
			if(srvwonders::JobReachesMap(j, sm0, period))
				out.push_back(j);
	}
	ID3D11ShaderResourceView* wonderShadow(ID3D11DeviceContext* ctx, ID3D11ShaderResourceView* in, uint32_t quality, uint32_t rawW,
	                                       uint32_t rawH, const float* sm0, float wrapPeriod, std::string& why) override
	{
		if(m_wsJobs.empty() || !m_deviceOk || !m_wsDev || !sm0 || m_wsFailed)
			return nullptr;   // nothing moved (the extra off: always), or the step is off for the session
		reachingJobs(sm0, wrapPeriod, m_wsFrameJobs);
		const char* w = nullptr;
		if(!srvwonders::WonderShadowWanted(m_wsFrameJobs.size(), quality, in != nullptr, rawW, rawH, &w))
		{
			m_wsNotWanted++;
			why = w;
			return nullptr;
		}
		if(!m_ws && !m_wsTried)
		{
			m_wsTried = true;
			std::unique_ptr<srvwonders::WonderShadow> u(new srvwonders::WonderShadow());
			std::string e;
			if(!u->init(m_wsDev, m_wsExe, e))
			{
				// a visual addition: without it the picture is the shipped one (the EXE's shadow at the stock spot), not D118
				m_wsFailed = true;
				RNote("LOUD: models: wonder shadow (ticket 5529): off for this session, the moved wonders' shadows stay where the "
				      "game put them: %s", e.c_str());
				why = e;
				return nullptr;
			}
			m_ws = std::move(u);
			RNote("models: wonder shadow (ticket 5529): on: %zu moved wonder parts so far; the EXE's mask and ShadowShader "
			      "programs found in the install", m_wsJobs.size());
		}
		if(!m_ws)
			return nullptr;
		ID3D11ShaderResourceView* out = m_ws->apply(ctx, in, quality, rawW, rawH, sm0, std::isfinite(wrapPeriod) ? wrapPeriod : 0.0f,
		                                            m_wsFrameJobs,
		                                            [this](uint32_t file, uint32_t part, srvwonders::MaskMesh& mm) {
			                                            ModelRenderer::PartGpu pg;
			                                            if(!m_renderer.partGpu(file, part, &pg).ok())
				                                            return false;
			                                            mm.vb = pg.vb;
			                                            mm.ib = pg.ib;
			                                            mm.indexFormat = pg.indexFormat;
			                                            mm.stride = pg.stride;
			                                            mm.indexCount = pg.indexCount;
			                                            mm.firstIndex = pg.firstIndex;
			                                            mm.baseVertex = pg.baseVertex;
			                                            mm.t0 = pg.t0;
			                                            return true;
		                                            },
		                                            why);
		if(!out && why != m_wsLastWhy)
			RNote("LOUD: models: wonder shadow (ticket 5529): not merged (quality %u): %s", quality, why.c_str());
		m_wsLastWhy = out ? std::string() : why;
		return out;
	}
	bool wonderShadowPredict(ID3D11ShaderResourceView* in, uint32_t quality, uint32_t rawW, uint32_t rawH, const float* sm0,
	                         float wrapPeriod, ID3D11ShaderResourceView** srv) const override
	{
		if(srv)
			*srv = nullptr;
		if(m_wsJobs.empty() || !m_deviceOk || !m_wsDev || !sm0 || m_wsFailed)
			return true;
		size_t reach = 0;
		for(const srvwonders::ShadowJob& j : m_wsJobs.jobs())
			reach += srvwonders::JobReachesMap(j, sm0, wrapPeriod) ? 1 : 0;
		if(!srvwonders::WonderShadowWanted(reach, quality, in != nullptr, rawW, rawH, nullptr))
			return true;
		if(!m_ws)
			return m_wsTried;   // tried and failed: hands none; not tried: made in that call
		return m_ws->predict(in, quality, rawW, rawH, srv);
	}

	// ---- ticket 0789 ----
	// The residual flash: tap P arrives after frame P was drawn (from tap P - 1 and the store). Its DROPPED instances on the
	// scene target whose origin lies on screen at frame P's camera and that frame P did not draw were drawn by nobody in
	// frame P: counted (missed), split by whether the store held them (missedKnown). Under exact lockstep this is the
	// owner's flash measured in the server (0788's diagnostic, made a counter); not exact for an instance whose origin is
	// off screen while its body shows, or one entering where the frame's camera differs from tap P's.
	void checkMissed(const TapFrame& f, const ModelScene& s)
	{
		if(!m_haveFrame || (int64_t)f.presentCount != m_frameTap + 1)
			return;
		m_haveFrame = false;
		const int target = TargetOf(s, 0);
		if(target < 0)
			return;
		uint64_t miss = 0;
		forEachKeepInstance(s, (uint32_t)target, [&](bool cpu, uint32_t index, uint32_t, uint64_t id, const Float4& o) {
			const uint32_t td = cpu ? s.cpuItems[index].tapDraw : s.items[index].tapDraw;
			if(td >= f.draws.size() || !(f.draws[td].flags & VPMTAP_DRAW_DROPPED))
				return;
			if(m_frameTapIds.count(id) || m_frameKeptIds.count(id))
				return;
			const float* m = m_frameVp;
			const float cx = o.x * m[0] + o.y * m[4] + o.z * m[8] + m[12];
			const float cy = o.x * m[1] + o.y * m[5] + o.z * m[9] + m[13];
			const float cw = o.x * m[3] + o.y * m[7] + o.z * m[11] + m[15];
			if(!(cw > 1e-6f) || std::fabs(cx / cw) > 1.0f || std::fabs(cy / cw) > 1.0f)
				return;
			miss++;
			if(m_ps[0].keep.has(id))
				m_missedKnown++;
			if(DrawBit(f.draws[td]) == VPMODE_LANDMARKS)
				m_missedLm++;   // ticket 0792: of the landmark class (the box under the patch covers it)
		});
		m_missedChecked++;
		m_missed += miss;
		if(miss)
			m_missedFrames++;
	}
	// The pass's store is active: the scene pass with the keep on; the reflection pass only with the store's rules
	bool storeActive(int pass) const { return m_keepOpt.on && (pass == 0 || m_keepOpt.store); }
	// R5 (architect-2026-11-25-retained-world.md 6.3): a record of tap C the server draws at P: every DROPPED one; with
	// the store's rules also a PASSED one (not unhashed) whose key the compositor drops at P: in the identity set of tap
	// C's setGeneration (the set P's drops use; offline: a key seen dropped since the load) for its class, under a mode
	// bit the compositor latches for P (live: the server's mode bits; offline: tap C's latch and dropped classes). A
	// record the EXE draws as well lands on the same pixels; one drawn by neither is the flash. Ticket 0845 (cpuBuilt: a
	// CpuDrawItem's record): a CPU-built record passed although its key was in the set under a latched bit is left to the
	// EXE (srv_model_r5.h: the compositor lacked a section entry; under 0788's hold the EXE draws it at P), counted
	// `skipped`; C5_RENDER_MODELS_R5_CPU_PASSED=1 (diagnostic) draws it as before, counted `drawn` (the double).
	bool drawsAtP(const TapDraw& d, const TapFrame& f, uint32_t instances, bool cpuBuilt)
	{
		// ticket 5728: in the frames of a live switch the EXE draws the whole class at P (the latch decides, not tap C's flags:
		// srv_model_r5.h ModelHandOver); m_own.exe is 0 otherwise
		if(m_own.exe & DrawBit(d))
			return false;
		if(TapRule(f.boxFlags, m_nextFrame))   // ticket 5774: the compositor says who draws the key at P (srv_model_r5.h)
		{
			if(!ServerDrawsNext(d.flags))
			{
				m_nextLeft++;
				return false;
			}
			if(!ServerDrawsRecord(d.flags))
			{
				m_tapHandRecs++;
				m_tapHandInst += instances;
			}
			return true;
		}
		if(ServerDrawsRecord(d.flags))   // DROPPED, or HELD (ticket 0788: passed this frame, dropped from the next on)
			return true;
		if(!m_keepOpt.on || !m_keepOpt.store || (d.flags & VPMTAP_DRAW_UNHASHED))
			return false;
		const OwnedKeys* set = nullptr;
		if(m_own.live)
		{
			if(!f.setGeneration || m_own.sets.empty())
				return false;   // no set at P: the compositor drops nothing
			for(size_t i = m_own.sets.size(); i-- > 0 && !set;)
				if(m_own.sets[i].first == f.setGeneration)
					set = m_own.sets[i].second.get();
			if(!set)
				set = m_own.sets.back().second.get();   // a generation older than the history: in doubt, the newest
		}
		else
			set = &m_seenDropped;
		if(!set)
			return false;
		const VPModelKey k = Wire(d.key);
		const VPModelSetKey* sk = set->find(k);
		if(!sk)
			return false;
		const uint8_t cls = classOf(d.material);
		const uint32_t setBits = sk->cls == VPMODEL_CLASS_NONE || sk->cls == cls ? sk->bits : 0u;
		uint32_t bit = PairBit(d.material);
		if(!bit)
			bit = setBits == VPMODE_CITIES || setBits == VPMODE_LANDMARKS ? setBits : 0u;
		if(!bit || !(setBits & bit))
			return false;
		const uint32_t bits = m_own.live ? m_own.bits : m_offlineBits;
		if(!(bits & bit))
			return false;
		if(R5LeavesToExe(d.flags, cpuBuilt))   // ticket 0845
		{
			if(!m_r5CpuOldRule)
			{
				m_r5Cpu.skipped++;
				m_r5Left.leave(CpuKeyHash(d.key));
				return false;
			}
			m_r5Cpu.drawn++;
		}
		m_tapHandRecs++;
		m_tapHandInst += instances;
		return true;
	}
	// Ticket 5774: the part a library record resolved to, in place of its key (a key resolves to one part)
	static uint64_t PartOf(const DrawItem& it) { return ((uint64_t)it.file << 32) | ((uint64_t)it.part << 8) | (uint64_t)it.material; }
	// Ticket 0845: a CPU-built record's key, hashed as the identity set hashes it
	static uint64_t CpuKeyHash(const WireKey& w)
	{
		const VPModelKey k = Wire(w);
		return VPModelHash64(&k, sizeof(k));
	}
	// A constant's content as a pooled block (shared by content across taps; the pool holds weak references)
	std::shared_ptr<const ConstBlock> pooledConst(const ModelScene& s, uint32_t c,
	                                              std::unordered_map<uint32_t, std::shared_ptr<const ConstBlock>>& local)
	{
		if(c == kNoConst || c >= s.consts.size())
			return nullptr;
		const auto l = local.find(c);
		if(l != local.end())
			return l->second;
		const TapConst& tc = s.consts[c];
		if((size_t)tc.firstRow + tc.rows > s.rows.size())
			return nullptr;
		const Float4* r = tc.rows ? &s.rows[tc.firstRow] : nullptr;
		uint64_t h = r ? VPModelHash64(r, (size_t)tc.rows * sizeof(Float4)) : 0;
		h ^= ((uint64_t)tc.stage << 56) ^ ((uint64_t)tc.rows << 32);
		std::shared_ptr<const ConstBlock> b;
		const auto it = m_pool.find(h);
		if(it != m_pool.end())
		{
			b = it->second.lock();
			if(b && (b->c.stage != tc.stage || b->rows.size() != tc.rows ||
			         (tc.rows && memcmp(b->rows.data(), r, (size_t)tc.rows * sizeof(Float4)))))
				b.reset();   // a hash collision: a block of its own, not pooled
		}
		if(!b)
		{
			auto nb = std::make_shared<ConstBlock>();
			nb->c = tc;
			nb->c.firstRow = 0;
			if(tc.rows)
				nb->rows.assign(r, r + tc.rows);
			b = nb;
			if(it == m_pool.end() || it->second.expired())
			{
				m_pool[h] = b;
				m_poolBytes += (uint64_t)tc.rows * sizeof(Float4) + sizeof(ConstBlock);
			}
		}
		local.emplace(c, b);
		return b;
	}
	void sweepPool()
	{
		m_acceptsSincePoolSweep = 0;
		uint64_t bytes = 0;
		for(auto it = m_pool.begin(); it != m_pool.end();)
		{
			const std::shared_ptr<const ConstBlock> b = it->second.lock();
			if(!b)
				it = m_pool.erase(it);
			else
			{
				bytes += (uint64_t)b->rows.size() * sizeof(Float4) + sizeof(ConstBlock);
				++it;
			}
		}
		m_poolBytes = bytes;
	}
	// The sightings of the drawn records of m_scene (before any camera is put in) on `target`: own copies
	void makeSightings(const TapFrame& f, uint32_t target, std::vector<Keep::Seen>& out)
	{
		out.clear();
		std::map<uint32_t, GroundBox> boxes;   // per VS cb1 constant: the camera it was tapped with
		std::unordered_map<uint32_t, std::shared_ptr<const ConstBlock>> local;
		std::unordered_map<uint32_t, std::shared_ptr<const CpuDrawItem>> cpuLocal;
		const ModelScene& s = m_scene;
		forEachKeepInstance(s, target, [&](bool cpu, uint32_t index, uint32_t inst, uint64_t id, const Float4& o) {
			const uint32_t vs = cpu ? s.cpuItems[index].vsCb1 : s.items[index].vsCb1;
			const uint32_t psc = cpu ? s.cpuItems[index].psCb1 : s.items[index].psCb1;
			const uint32_t instRow = cpu ? s.cpuItems[index].instRow : s.items[index].instRow;
			const uint32_t tapDraw = cpu ? s.cpuItems[index].tapDraw : s.items[index].tapDraw;
			const size_t r0 = (size_t)instRow + (size_t)inst * 4;
			if(r0 + 4 > s.rows.size())
				return;
			auto b = boxes.find(vs);
			if(b == boxes.end())
			{
				float vp[16];
				GroundBox g;
				if(constCamera(s, vs, vp))
					g = CullGroundBox(vp);
				b = boxes.emplace(vs, g).first;
			}
			Keep::Seen sn;
			sn.id = id;
			sn.x = o.x;
			sn.y = o.y;
			sn.box = b->second;
			sn.bit = tapDraw < f.draws.size() ? DrawBit(f.draws[tapDraw]) : ~0u;
			StoredInst& p = sn.payload;
			p.cpu = cpu;
			if(cpu)
			{
				auto c = cpuLocal.find(index);
				if(c == cpuLocal.end())
					c = cpuLocal.emplace(index, std::make_shared<const CpuDrawItem>(s.cpuItems[index])).first;
				p.cpuItem = c->second;
			}
			else
				p.item = s.items[index];
			for(int k = 0; k < 4; ++k)
				p.rows[k] = s.rows[r0 + (size_t)k];
			p.vs = pooledConst(s, vs, local);
			p.ps = pooledConst(s, psc, local);
			out.push_back(std::move(sn));
		});
	}
	// Ticket 0789: R3's still-camera bridging (StoreNote says when it is LOUD, ticket 5976) and the memory bound's evictions
	// (LOUD, at most every 10 s per pass)
	void noteStore(int pass, const KeepStats& k, uint64_t evicted)
	{
		const int p = pass ? 1 : 0;
		const int64_t now = Qpc();
		const std::string l = m_note[p].still.frame(p ? "reflection" : "scene", k.absent, k.cut, k.sameCamera, QpcToMs(now));
		if(!l.empty())
			RNote("%s", l.c_str());
		if(evicted > m_note[p].evicted && (m_note[p].evictQpc == 0 || QpcToMs(now - m_note[p].evictQpc) >= 10000.0))
		{
			m_note[p].evictQpc = now;
			m_note[p].evicted = evicted;
			RNote("LOUD: models: the %s pass's store reached its bound (%llu entries): %llu oldest entries evicted so far "
			      "(render_models_store_max_entries; ticket 0789, at most every 10 s)",
			      p ? "reflection" : "scene", (unsigned long long)m_keepOpt.maxEntries, (unsigned long long)evicted);
		}
	}
	// The kept instances of this frame into ps.kept (one record per instance: its item, its four rows, its constants as
	// tapped), their tapped camera rows into ps.keptRows; the count
	size_t buildKept(PassStore& ps, uint32_t target, const KeepTap& tap, const FrameTextures& ft, KeepStats* kst,
	                 std::unordered_set<uint64_t>* keptIds)
	{
		ps.kept = ModelScene();
		ps.keptRows.clear();
		if(keptIds)
			keptIds->clear();
		if(!storeActive(&ps == &m_ps[1] ? 1 : 0) || !ft.haveViewProj || ps.keep.size() == 0 ||
		   (!ps.haveVp && (!m_keepOpt.store || tap.complete)))
			return 0;
		std::vector<const Keep::Entry*> sel;
		float noVp[16];
		const float* tapVp = ps.tapVp;
		if(!ps.haveVp)
		{
			memcpy(noVp, ft.viewProj, sizeof(noVp));   // a cut tap without a camera: (g) needs only the frame's box
			tapVp = noVp;
		}
		// ticket 5774: under the tap's word only an instance whose key the tap names as the server's (a key without a record in it
		// is the EXE's at P: held there, or a draw of it was lost)
		ps.keep.select(tap, ps.held, tapVp, ft.viewProj, ft.wrapPeriod, sel, kst, [&](const Keep::Entry& e) {
			const StoredInst& r = e.payload;
			return !m_tapRule || m_nextParts.count(!r.cpu ? PartOf(r.item) : r.cpuItem ? CpuKeyHash(r.cpuItem->key) : 0) != 0;
		});
		if(sel.empty())
			return 0;
		if(keptIds)
			for(const Keep::Entry* e : sel)
				keptIds->insert(e->id);
		ps.kept.frameSeq = m_scene.frameSeq;
		ps.kept.targets = m_scene.targets;
		std::unordered_map<const ConstBlock*, uint32_t> consts;
		const auto mapConst = [&](const std::shared_ptr<const ConstBlock>& b) -> uint32_t {
			if(!b)
				return kNoConst;
			const auto it = consts.find(b.get());
			if(it != consts.end())
				return it->second;
			TapConst tc = b->c;
			tc.firstRow = (uint32_t)ps.kept.rows.size();
			tc.rows = (uint32_t)b->rows.size();
			ps.kept.rows.insert(ps.kept.rows.end(), b->rows.begin(), b->rows.end());
			const uint32_t idx = (uint32_t)ps.kept.consts.size();
			ps.kept.consts.push_back(tc);
			consts.emplace(b.get(), idx);
			return idx;
		};
		size_t n = 0;
		for(const Keep::Entry* e : sel)
		{
			const StoredInst& r = e->payload;
			if(r.cpu && !r.cpuItem)
				continue;
			const uint32_t row = (uint32_t)ps.kept.rows.size();
			ps.kept.rows.insert(ps.kept.rows.end(), r.rows, r.rows + 4);
			const uint32_t vs = mapConst(r.vs), psc = mapConst(r.ps);
			if(!r.cpu)
			{
				DrawItem it = r.item;
				it.instRow = row;
				it.instanceCount = 1;
				it.target = target;
				it.vsCb1 = vs;
				it.psCb1 = psc;
				ps.kept.items.push_back(it);
			}
			else
			{
				CpuDrawItem it = *r.cpuItem;
				it.instRow = row;
				it.instanceCount = 1;
				it.target = target;
				it.vsCb1 = vs;
				it.psCb1 = psc;
				ps.kept.cpuItems.push_back(it);
			}
			n++;
		}
		keepTapCamera(ps.kept, ps.keptRows);
		return n;
	}
	c5m::SqliteTables m_db;
	RecordedTables m_tables;          // ticket 5948: over m_db
	std::function<bool()> m_watch;    // ticket 5948
	c5r::gamefs::GameFiles m_files;
	c5r::gamefs::GameFiles m_lowFiles;   // ticket 5341: the same install with the Texture Quality Low packs (m_inputs' t2-t4)
	c5r::cities::ArtCatalogue m_art;
	ModelLibrary m_lib;
	std::unique_ptr<WireIndex> m_index;
	BuildingPrograms m_programs;
	ModelRenderer m_renderer;
	InstallInputs m_inputs;                                  // ticket 4882
	TapCameraRows m_tapRows;                                 // ticket 4882: the tap's VS cb1 rows 0-3 per constant (0598: and 16)
	std::vector<std::set<KeySource>> m_fileSources;
	std::vector<bool> m_prepared;
	size_t m_next = 0;
	uint32_t m_prepareFailed = 0;
	ModelLeftOut m_leftOut;   // ticket 5862: the files named so far (the layer's life; a new device does not name them again)
	bool m_deviceOk = false;
	ModelScene m_scene;
	bool m_haveScene = false;
	// ticket 0709 / 0789: per pass (0 scene, 1 reflection) the store, the accepted tap's instances and camera and the
	// frame's kept records (PassStore); the options; the accepted tap's header part (KeepTap), its Present, its R5 records;
	// the ownership (R5, the class check), the keys seen dropped and the classes the tap dropped (the offline stand-ins);
	// the constant pool
	PassStore m_ps[2];
	KeepOptions m_keepOpt;
	KeepTap m_tap;
	int64_t m_keepPresent = 0;
	uint32_t m_tapHandRecs = 0, m_tapHandInst = 0;
	ModelOwnership m_own;
	OwnedKeys m_seenDropped;
	uint32_t m_offlineBits = 0;
	std::unordered_map<uint64_t, std::weak_ptr<const ConstBlock>> m_pool;
	uint64_t m_poolBytes = 0;
	uint32_t m_acceptsSincePoolSweep = 0;
	struct StoreNotes
	{
		StoreNote still;   // ticket 5976
		uint64_t evicted = 0;
		int64_t evictQpc = 0;
	};
	StoreNotes m_note[2];
	// the residual-flash check (checkMissed): the last scene pass's drawn instances, its camera and tap
	std::unordered_set<uint64_t> m_frameTapIds, m_frameKeptIds;
	float m_frameVp[16] = {};
	int64_t m_frameTap = 0;
	bool m_haveFrame = false;
	uint64_t m_missed = 0, m_missedKnown = 0, m_missedFrames = 0, m_missedChecked = 0;
	uint64_t m_missedLm = 0;   // ticket 0792: of m_missed, the landmark class
	bool m_drawAll = false;
	ResolveReport m_lastReport;
	double m_openMs = 0;
	// ticket 4879
	CpuMeshStore m_cpu;
	std::map<WireKey, Material> m_cpuKeys;
	bool m_cpuChanged = false;
	CpuResolveReport m_cpuRep;
	uint32_t m_cpuNoTex = 0;
	uint64_t m_badRange = 0, m_badStride = 0, m_badEmpty = 0;   // ticket 5857 (noteBadDraws)
	bool m_badSaid[2] = {false, false};
	uint64_t m_noGeomTaps = 0, m_noGeomDroppedTaps = 0, m_noGeomDropped = 0;   // ticket 0791 (countNoGeometry)
	// ticket 0845 (drawsAtP, srv_model_r5.h): CPU-built records R5 left to the EXE (skipped, the taps with any) or, with the
	// diagnostic C5_RENDER_MODELS_R5_CPU_PASSED=1, drew as before (drawn: the double); holes: of the keys left, the ones
	// the next tap holds DROPPED without HELD; the keys the last accepted tap left and its Present
	struct R5CpuTotals
	{
		uint64_t skipped = 0, skipFrames = 0, drawn = 0, holes = 0;
	};
	R5CpuTotals m_r5Cpu;
	bool m_r5CpuOldRule = false;
	uint64_t m_palBad = 0;      // ticket 5234: skinned instances with a bad used bone, so far
	int64_t m_palBadQpc = 0;    // the last LOUD line of them
	R5CpuHoles m_r5Left;
	// ticket 5774 (setNextFrame, accept): the frame to be drawn is the one after the tap; the answer the accepted tap was taken
	// under, whether it has the compositor's word and whether that is in force; its keys for the server; the records left
	bool m_nextFrame = true, m_tapNext = true, m_tapWord = false, m_tapRule = false;
	std::unordered_set<uint64_t> m_nextParts;
	uint64_t m_nextLeft = 0;
	// ticket 0808: RoadLayout's bridges (the placer of srv_extras.h, published by the roads producer)
	std::unordered_set<uint64_t> m_bridgeVbs;   // vertex buffers drawn with the bridge's texture (any pass)
	uint64_t m_bridgeGen = 0;
	uint32_t m_bridgeDetail = 0;                // detail lines written for the placer in force
	std::unordered_set<uint64_t> m_bridgeLogged;  // (vertex buffer, target, outcome) already written for it
	// ticket 0913: kept, dropped and end-fitted bridges' lines, written once per (vertex buffer, target, outcome) per session
	static const uint32_t kBridgeAlwaysMax = 4096;
	std::unordered_set<uint64_t> m_bridgeAlways;
	bool m_bridgeAlwaysFull = false;
	struct BridgeTotals
	{
		uint64_t seen = 0, moved = 0, dropped = 0, kept = 0, duplicate = 0, fitFailed = 0, noBuffer = 0;
		float maxShift = 0, maxTurn = 0;
	};
	BridgeTotals m_bridgeT;
	// ticket 5512: WonderPlacement (placeWonders)
	mutable std::mutex m_wonderMx;   // ticket 5885: mutable (wonderMoves() const)
	std::shared_ptr<const srvwonders::World> m_wonderWorldIn;   // the Scene's, under m_wonderMx
	std::shared_ptr<const srvwonders::World> m_wonderWorld;     // the one the placer reads (render thread)
	srvwonders::Placer m_placer;
	std::vector<int> m_fileClass;   // per library file: its wonders' DisplayPosition, 0 none, -1 never moved
	bool m_wonderEver = false;
	static const uint32_t kWonderLinesMax = 64;   // decision lines per load
	uint32_t m_wonderLines = 0;
	uint64_t m_wonderNoClass = 0;   // records of a wonder file that is never moved (counted only with a world)
	uint32_t m_wonderFiles2 = 0, m_wonderFiles4 = 0, m_wonderFilesConflict = 0, m_wonderWooded = 0;
	std::string m_wonderWoodsWhy;
	// ticket 5529: the moved wonders' shadow (render thread)
	srvwonders::ShadowJobs m_wsJobs;                 // the session's moved parts (placeWonders)
	std::vector<srvwonders::ShadowJob> m_wsFrameJobs;   // this frame's reaching ones
	std::unique_ptr<srvwonders::WonderShadow> m_ws;   // made at its first act on this device
	ID3D11Device* m_wsDev = nullptr;
	std::wstring m_wsExe;
	bool m_wsTried = false, m_wsFailed = false;
	bool m_wsTapRead = false;       // ticket 5547: placeWonders has read the tap that is being accepted
	int64_t m_wsTapPresent = -1;    // ticket 5547: the Present of the tap whose absences were counted last
	uint64_t m_wsAdded = 0, m_wsPruned = 0, m_wsGone = 0, m_wsNotWanted = 0, m_wsWaterDefault = 0, m_wsWaterOther = 0;
	std::string m_wsLastWhy;
	// ticket 5885: the moves the scene's decal stage follows (publishWonderMoves) and the files' ground names
	std::shared_ptr<const srvwonders::WonderMoves> m_wmOut;   // under m_wonderMx
	std::vector<srvwonders::WonderMove> m_wmLast;             // the list last published (render thread)
	uint64_t m_wmVersion = 0, m_wmPublished = 0;
	bool m_groundStarted = false, m_groundRead = false;
	std::vector<std::vector<std::string>> m_fileGround;      // per library file (class 2 or 4 only): its ground names
	std::vector<std::vector<float>> m_fileStencil;           // ticket 5887: per library file, its tree-cut triangles (model frame)
	struct GroundRead
	{
		c5r::Status st;
		std::vector<std::vector<std::string>> ground;
		std::vector<std::vector<float>> stencil;              // ticket 5887
		srvwonders::GroundReadReport rep;
	};
	std::future<GroundRead> m_groundFuture;   // declared after m_files: destroyed (joined) before it
	bool m_wrapNoted[2] = {false, false};
	uint64_t m_wrapTotal[2] = {0, 0}, m_unfitTotal[2] = {0, 0}, m_unfitFrames[2] = {0, 0};
	int64_t m_unfitLoudQpc[2] = {0, 0};
	// ticket 0659: per pass, the far jumps' totals and the last note
	struct FarTotals
	{
		uint64_t consts = 0, frames = 0, inst = 0, onScreen = 0, onScreenView0 = 0;
		int64_t noteQpc = 0;
	};
	FarTotals m_far[2];

	// ---- ticket 4936: RoadClearance's footprints (srv_extras.h ClearanceSlot; extras.md X4b) ----
	// While the roads producer has armed the slot, every instance on a tap's scene target of a landmark file that landmark
	// rows with an improvement (or a resource without one) name, and of every city block and city piece file (kClearCity), is
	// posted once per epoch: its part's vertices in model space
	// (read once per part from the file's buffers, at most kClearDecodeMs of reads per tap) and its rows. Nothing while the
	// slot is not armed (RoadLayout 0, RoadClearance 0): no read, no copy.
	static const uint8_t kClearCityBit = 4;          // m_clearKind's bit for a city block or piece file (posted as kClearCity)
	static const uint32_t kClearSeenMax = 262144;   // instances remembered per epoch; past it nothing new is posted (counted)
	static constexpr double kClearDecodeMs = 2.0;   // file reads per tap (at least one file)
	static float ClearHalf(uint16_t h)
	{
		const uint32_t sgn = (h >> 15) & 1, e = (h >> 10) & 31, m = h & 1023;
		float v;
		if(e == 0)
			v = std::ldexp((float)m, -24);
		else if(e == 31)
			v = m ? NAN : INFINITY;
		else
			v = std::ldexp((float)(m | 1024), (int)e - 25);
		return sgn ? -v : v;
	}
	static bool ClearNoneName(const std::string& s)
	{
		if(s.empty())
			return true;
		std::string u = s;
		for(char& c : u)
			c = (char)toupper((unsigned char)c);
		return u == "NONE" || u.find("_NONE") != std::string::npos;
	}
	void clearanceKinds()
	{
		m_clearKind.assign(m_lib.files().size(), 0);
		uint32_t imp = 0, res = 0, city = 0;
		for(const Model& m : m_lib.models())
		{
			if(m.file < 0 || (size_t)m.file >= m_clearKind.size())
				continue;
			const ModelClass c = m_lib.files()[(size_t)m.file].cls;
			if(c == ModelClass::CityBlock || c == ModelClass::CityPiece)
			{   // cities, wonders, display buildings: never a reason to move a road, but a move may not run into them
				m_clearKind[(size_t)m.file] |= kClearCityBit;
				continue;
			}
			for(uint32_t r : m.rows)
			{
				if(r >= m_lib.landmarkRows().size())
					continue;
				const c5m::LandmarkRow& row = m_lib.landmarkRows()[r].row;
				if(!ClearNoneName(row.improvement))
					m_clearKind[(size_t)m.file] |= srvextras::kClearImprovement;
				else if(!ClearNoneName(row.resource))
					m_clearKind[(size_t)m.file] |= srvextras::kClearResource;
			}
		}
		for(uint8_t k : m_clearKind)
		{
			imp += (k & srvextras::kClearImprovement) ? 1 : 0;
			res += (k & (srvextras::kClearImprovement | srvextras::kClearResource)) == srvextras::kClearResource ? 1 : 0;
			city += (k == kClearCityBit) ? 1 : 0;
		}
		m_clearKindsMade = true;
		RNote("models: RoadClearance: the footprints of improvement, resource and city models go to the road layout (%u improvement "
		      "files, %u resource files, %u city files of %zu)",
		      imp, res, city, m_clearKind.size());
	}
	// every part of one file: its vertices (once each) in model space, and a skinned part's bone per vertex
	bool decodeClearanceFile(uint32_t file)
	{
		const bool was = m_lib.isResident(file);
		const ModelLibrary::Buffers* fb = nullptr;
		if(!m_lib.resident(file, &fb).ok() || !fb)
			return false;
		const ModelFile& mf = m_lib.files()[file];
		for(uint32_t pi = 0; pi < (uint32_t)mf.layout.parts.size(); ++pi)
		{
			const Part& p = mf.layout.parts[pi];
			const bool sk = p.skinned;
			const uint32_t stride = sk ? 28u : vertexStride(mf.layout.form);
			const std::vector<uint8_t>& vb = sk ? fb->skinnedVertices : fb->vertices;
			const uint32_t ib = mf.layout.indexBytes;
			std::vector<uint32_t> vids;
			vids.reserve(p.key.indexCount);
			for(uint32_t k = 0; k < p.key.indexCount; ++k)
			{
				const size_t at = (size_t)(p.key.firstIndex + k) * ib;
				if(ib > 4 || at + ib > fb->indices.size())
					break;
				uint32_t v = 0;
				memcpy(&v, fb->indices.data() + at, ib);
				vids.push_back((uint32_t)((int64_t)v + p.key.baseVertex));
			}
			std::sort(vids.begin(), vids.end());
			vids.erase(std::unique(vids.begin(), vids.end()), vids.end());
			std::shared_ptr<srvextras::ClearancePoints> pts = std::make_shared<srvextras::ClearancePoints>();
			for(uint32_t v : vids)
			{
				const size_t at = (size_t)v * stride;
				if(!stride || at + stride > vb.size())
					continue;
				const uint8_t* q = vb.data() + at;
				float xyz[3];
				if(!sk && mf.layout.form == VertexForm::Float32)
					memcpy(xyz, q, 12);
				else
				{
					uint16_t h[3];
					memcpy(h, q, 6);
					for(int c = 0; c < 3; ++c)
						xyz[c] = ClearHalf(h[c]);
				}
				if(!std::isfinite(xyz[0]) || !std::isfinite(xyz[1]) || !std::isfinite(xyz[2]))
					continue;
				pts->xyz.insert(pts->xyz.end(), xyz, xyz + 3);
				if(sk)
				{   // the bone of the largest weight (BLENDWEIGHT at 8, BLENDINDICES at 12)
					int best = 0;
					for(int b = 1; b < 4; ++b)
						if(q[8 + b] > q[8 + best])
							best = b;
					pts->bone.push_back(q[12 + best]);
				}
			}
			if(!pts->xyz.empty())
			{
				m_clearPartsDecoded++;
				m_clearPts[((uint64_t)file << 32) | pi] = std::move(pts);
			}
		}
		if(!was)
			m_lib.release(file);   // the renderer had let its copy go after the upload: so do we
		return true;
	}
	void postClearance(const ModelScene& s, const TapFrame& f)
	{
		uint64_t epoch = 0;
		if(!srvextras::ClearanceArmed(epoch))
			return;
		if(epoch != m_clearEpoch)
		{   // a new epoch (the producer's arming, a load, a plot's improvement changed): every instance is posted again
			m_clearSeen.clear();
			m_clearEpoch = epoch;
		}
		if(!m_clearKindsMade)
			clearanceKinds();
		const int64_t q0 = Qpc();
		const int target = TargetOf(s, 0);
		std::vector<srvextras::ClearancePost> posts;
		std::vector<uint64_t> keys;
		bool reads = true;
		for(size_t ii = 0; target >= 0 && ii < s.items.size(); ++ii)
		{
			const DrawItem& it = s.items[ii];
			if((int)it.target != target || it.file >= m_clearKind.size() || !m_clearKind[it.file])
				continue;
			if(m_own.off && it.tapDraw < f.draws.size() && (m_own.off & DrawBit(f.draws[it.tapDraw])))
				continue;   // ticket 5728: a class switched off live gives no footprints, as a start without it
			const bool sk = it.material == Material::Skinned;
			if(!sk && it.material != Material::Instanced && it.material != Material::Blocks && it.material != Material::Single)
				continue;
			const uint64_t pk = ((uint64_t)it.file << 32) | it.part;
			auto pit = m_clearPts.find(pk);
			if(pit == m_clearPts.end())
			{
				if(!reads || m_clearFailed.count(it.file) || m_clearRead.count(it.file))
					continue;   // a part without vertices, a file that failed, or the budget spent: a later tap
				m_clearRead.insert(it.file);
				const int64_t qd = Qpc();
				if(!decodeClearanceFile(it.file))
				{
					m_clearFailed.insert(it.file);
					m_clearDecodeFailed++;
				}
				m_clearDecodeMs += QpcToMs(Qpc() - qd);
				if(QpcToMs(Qpc() - q0) >= kClearDecodeMs)
					reads = false;
				pit = m_clearPts.find(pk);
				if(pit == m_clearPts.end())
					continue;
			}
			const uint32_t rpi = rowsPerInstance(it.material);
			const uint8_t kb = m_clearKind[it.file];
			const uint8_t kind = (kb & srvextras::kClearImprovement) ? srvextras::kClearImprovement
			                     : (kb & srvextras::kClearResource) ? srvextras::kClearResource : srvextras::kClearCity;
			for(uint32_t inst = 0; inst < it.instanceCount; ++inst)
			{
				const size_t r0 = (size_t)it.instRow + (size_t)inst * rpi;
				if(r0 + rpi > s.rows.size())
					break;
				const Float4* r = &s.rows[r0];
				// a rigid instance by its origin (a quarter world unit); a skinned one (an animal that moves) by its first
				// bone's place in steps of 8, so one that wanders is posted again now and then, not every frame
				const float q = sk ? 8.0f : 0.25f;
				const int64_t k[4] = {(int64_t)it.file, (int64_t)it.part, (int64_t)std::llround((sk ? r[0].w : r[3].x) / q),
				                      (int64_t)std::llround((sk ? r[1].w : r[3].y) / q)};
				const uint64_t key = fnv1a64(k, sizeof(k));
				if(m_clearSeen.count(key))
					continue;
				if(m_clearSeen.size() + keys.size() >= kClearSeenMax)
				{
					m_clearOverflow++;
					break;
				}
				srvextras::ClearancePost p;
				p.pts = pit->second;
				p.rows.resize((size_t)rpi * 4);
				memcpy(p.rows.data(), r, (size_t)rpi * sizeof(Float4));
				p.file = it.file;
				p.part = it.part;
				p.kind = kind;
				posts.push_back(std::move(p));
				keys.push_back(key);
			}
		}
		const size_t n = srvextras::PostClearance(posts, epoch);
		for(size_t i = 0; i < n; ++i)
			m_clearSeen.insert(keys[i]);
		m_clearTaps++;
		m_clearPosted += n;
		m_clearRefused += keys.size() - n;
		m_clearMs += QpcToMs(Qpc() - q0);
	}
	std::vector<uint8_t> m_clearKind;   // per library file: kClearImprovement / kClearResource / kClearCityBit bits (0: never posted)
	bool m_clearKindsMade = false;
	std::unordered_map<uint64_t, std::shared_ptr<const srvextras::ClearancePoints>> m_clearPts;   // (file << 32 | part)
	std::unordered_set<uint32_t> m_clearRead, m_clearFailed;   // files read (once), files that could not be read
	std::unordered_set<uint64_t> m_clearSeen;                   // instances posted in this epoch
	uint64_t m_clearEpoch = 0;
	uint64_t m_clearTaps = 0, m_clearPosted = 0, m_clearRefused = 0, m_clearOverflow = 0, m_clearDecodeFailed = 0;
	uint64_t m_clearPartsDecoded = 0;
	double m_clearDecodeMs = 0, m_clearMs = 0;
};

std::unique_ptr<ModelLayer> MakeLayer() { return std::unique_ptr<ModelLayer>(new C5rLayer()); }
struct Registrar
{
	Registrar() { RegisterModelLayerFactory(&MakeLayer); }
} s_registrar;

}  // namespace
}  // namespace srvmodels
#endif  // SRV_MODELS_HAVE_C5R
