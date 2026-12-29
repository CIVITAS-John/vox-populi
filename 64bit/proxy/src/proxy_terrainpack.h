// proxy_terrainpack.h - after the EXE has built a map: the 16 x 16 blocks of its terrain field that hold one value go into
// their directory entries, and the two block pools shrink to the rest (ticket 5780, [Memory] PackTerrain). Written
// 2026-12-18 for this repository. SPDX-License-Identifier: GPL-3.0-or-later
//
// The idea and the facts about the packed form are from JohnsterID's pull request #13810 to VoxPopuliTeam/Vox-Populi ("Free
// the terrain memory the engine reserves or does not use", second part); this code is written from the knowledge base's
// description (research/03-dll-engine-boundary/upstream-13810-terrain-memory.md sections 1.2 and 9), not from the pull
// request's code. It differs from it in the order of the pools, in the spare blocks for the 64-bit server's live terrain
// writer and in the checks.
//
// The field [C]: two layers (heights, 2 bytes per texel; kinds, 1 byte), each a directory of 8-byte entries { u16 state, u16,
// u32 } and a pool of blocks. State 0: the u32 is the block's index in the pool. State 1: every texel is the u32's value and
// there is no pool block. After a map build every entry is in the pool, also where a block holds one value (open sea, flat
// land: more than half of them). Every reader of the EXE tests the state first. During play the EXE writes the field in one
// place only, the marsh stamp, kinds only, through a setter that gives a packed block a pool block first: from the free chain
// (empty here), else behind the pool's size, else by doubling a full pool, and a failed doubling would write past the old
// array. So the kind pool keeps one free block behind its size for every packed kind block the marsh stamp can reach.
//
// What AfterMapBuild does, on the EXE's main thread, once per map build:
//   1. checks: the image check of proxy_terrainpool.h (known build, symbols, patterns), both layers exactly as a map build
//      leaves them (same tiles as samples / 16, size = in use = tiles, no free chain, every entry in the pool with a block of
//      its own), every page committed private read-write. Anything else: nothing is written;
//   2. counts the blocks of one value and the marsh reserve; a gain under kMinGain: nothing is written;
//   3. the KIND pool first, then the heights (so the copy of the larger one fits in what the first gave back): the entries of
//      one-value blocks become packed, the other blocks move to the front in place, the spare blocks for the server get their
//      marks (proxy/include/vp_terrainspare.h), size and in use are set, and the EXE's own resize moves the pool to an array
//      of exactly the capacity wanted and frees the old one. Before that the largest free address block must hold the new
//      array; a resize that could not allocate keeps the old array, and gets the old capacity written back. Each layer is
//      valid by itself at every return;
//   4. hashes every texel before and after, read as the EXE reads it: a difference is LOUD.
// No code byte is written (D228); the only EXE functions called are the two pool resizes that proxy_terrainpool.h checks.
//
// Header only, C++03 (the proxy's VC9 toolchain); the unit test is in rt_tests/terrainpool_unit.cpp.
#pragma once
#include <stdlib.h>
#include "proxy_terrainpool.h"
#include <stddef.h>
#include "../include/vp_terrainspare.h"

namespace ProxyTerrainPack
{
using ProxyTerrainPool::Env;
using ProxyTerrainPool::Mem;
using ProxyTerrainPool::MiB;

enum
{
	kLayer16 = 0x0C,              // the height layer in the GridHeightmap object: w, h, tiles x, tiles y, directory, free head,
	kLayer8 = 0x4C,               // in use, pool { array, size, capacity }; the kind layer the same
	kSamplesX = 0xA0,             // the field's samples (u32 x, u32 y)
	kNoFree = 0x0FFFFFFF,         // an empty free chain
	kTexels = 256,
	kMaxTiles = 0x400000,         // above every map this code can meet; keeps every size below 2 GiB
	kSpareMin = 1024, kSpareMax = 8192, kSpareShift = 5,   // the server's spares per pool: tiles / 32 within these
	kHeightFree = 256,            // free blocks behind the height pool's size (the EXE writes no height in play)
	kMinGain = 8 << 20,           // bytes: below this nothing is done
	kAllocMargin = 1 << 20        // what the largest free address block must hold besides the new array
};

struct Layer
{
	uint32_t w, h, tx, ty, dir, freeHead, inUse, array, size, cap;
};

// What was done to one pool.
struct Done
{
	uint32_t packed, kept, capBefore, capAfter;
	bool ok;   // packed and shrunk
};

struct Stats
{
	Done k, h;         // kinds, heights
	uint32_t tiles, spare, marsh;
	uint32_t hash0, hash1;
	uint32_t ms;
};

struct State
{
	int packs;                // map builds packed this session
	bool loggedOption, loggedThread, loggedLayout;
	bool off;                 // a resize left a pool this code does not know: off for the session
	Stats last;
};
inline State& St()
{
	static State s;
	return s;
}

inline uint32_t BlockBytes(int l) { return l ? ProxyTerrainPool::kBlock8 : ProxyTerrainPool::kBlock16; }
inline const char* Name(int l) { return l ? "kind" : "height"; }

inline bool ReadLayer(uintptr_t grid, int l, Layer& L)
{
	const uintptr_t at = grid + (l ? kLayer8 : kLayer16);
	if (!ProxyExe::Readable(at, sizeof(Layer))) return false;
	memcpy(&L, (const void*)at, sizeof(Layer));
	return true;
}

// Every page of [addr, addr + n) committed, private and exactly read-write.
inline bool PlainData(uintptr_t addr, size_t n)
{
	if (addr < 0x10000 || addr + n < addr) return false;
	uintptr_t at = addr;
	while (at < addr + n)
	{
		MEMORY_BASIC_INFORMATION mi;
		if (VirtualQuery((const void*)at, &mi, sizeof(mi)) != sizeof(mi)) return false;
		if (mi.State != MEM_COMMIT || mi.Type != MEM_PRIVATE || mi.Protect != PAGE_READWRITE) return false;
		const uintptr_t end = (uintptr_t)mi.BaseAddress + mi.RegionSize;
		if (end <= at) return false;
		at = end;
	}
	return true;
}

inline void Entry(unsigned char* e, uint16_t state, uint32_t v)
{
	memcpy(e + 4, &v, 4);
	memcpy(e, &state, 2);
}
inline uint16_t EntryState(const unsigned char* e)
{
	uint16_t s;
	memcpy(&s, e, 2);
	return s;
}
inline uint32_t EntryWord(const unsigned char* e)
{
	uint32_t v;
	memcpy(&v, e + 4, 4);
	return v;
}

// All 256 texels equal.
inline bool OneValue(const unsigned char* b, int l)
{
	const uint32_t* p = (const uint32_t*)b;
	const uint32_t n = BlockBytes(l) / 4, v = p[0];
	if (l ? v != (v & 0xFF) * 0x01010101u : (v >> 16) != (v & 0xFFFF)) return false;
	for (uint32_t i = 1; i < n; ++i)
		if (p[i] != v) return false;
	return true;
}

// Every texel of a layer, in the order of the directory, read as the EXE reads it.
inline uint32_t Hash(const Layer& L, int l, uint32_t h)
{
	const unsigned char* dir = (const unsigned char*)L.dir;
	const uint32_t tiles = L.tx * L.ty, n = BlockBytes(l) / 4;
	for (uint32_t t = 0; t < tiles; ++t)
	{
		const unsigned char* e = dir + t * 8;
		const uint32_t v = EntryWord(e);
		if (EntryState(e) != 0)
		{
			const uint32_t d = l ? (v & 0xFF) * 0x01010101u : (v & 0xFFFF) * 0x00010001u;
			for (uint32_t i = 0; i < n; ++i) h = (h ^ d) * 16777619u;
		}
		else
		{
			const uint32_t* p = (const uint32_t*)(L.array + v * BlockBytes(l));
			for (uint32_t i = 0; i < n; ++i) h = (h ^ p[i]) * 16777619u;
		}
	}
	return h;
}

// A layer as the map build leaves it. owner (one u32 per block) gets the entry that names each block; one[t] bit l: one value.
inline const char* CheckLayer(const Layer& L, int l, uint32_t sx, uint32_t sy, uint32_t* owner, unsigned char* one)
{
	const uint32_t tiles = L.tx * L.ty;
	if (L.w != sx || L.h != sy || L.tx != sx / 16 || L.ty != sy / 16) return "its size is not the field's";
	if (L.size != tiles || L.inUse != tiles || L.cap < tiles || L.freeHead != kNoFree)
		return "not every block is in the pool (packed already, or no map)";
	if (!PlainData(L.dir, tiles * 8) || !PlainData(L.array, tiles * BlockBytes(l))) return "its memory is not plain data";
	memset(owner, 0xFF, tiles * 4);
	const unsigned char* dir = (const unsigned char*)L.dir;
	for (uint32_t t = 0; t < tiles; ++t)
	{
		const uint32_t b = EntryWord(dir + t * 8);
		if (EntryState(dir + t * 8) != 0 || b >= tiles || owner[b] != 0xFFFFFFFF) return "an entry is not a block of its own";
		owner[b] = t;
		if (OneValue((const unsigned char*)(L.array + b * BlockBytes(l)), l)) one[t] |= (unsigned char)(1 << l);
	}
	return NULL;
}

// Packs one layer and shrinks its pool to `cap` blocks. NULL when done; else why not, the layer valid either way.
inline const char* PackLayer(Env& e, uintptr_t grid, uintptr_t resize, int l, Layer L, const uint32_t* owner,
                             const unsigned char* one, uint32_t spare, uint32_t cap, Done& d)
{
	const uint32_t bytes = BlockBytes(l), tiles = L.tx * L.ty;
	d.capBefore = d.capAfter = L.cap;
	if (cap >= L.cap) return "nothing to shrink";
	uint32_t want = spare;
	for (uint32_t t = 0; t < tiles; ++t) want += one[t] & (1 << l) ? 0 : 1;
	// the spare blocks may lie behind the map's blocks, in what is left of the EXE's reserve (want <= cap < L.cap)
	if (want > cap || !PlainData(L.array, (size_t)want * bytes)) return "the memory for its spare blocks is not plain data";
	Mem m;
	e.Memory(m);
	if (m.ok && m.largestFree < (uint64_t)cap * bytes + kAllocMargin) return "no free address block for the smaller pool";
	unsigned char* dir = (unsigned char*)L.dir;
	unsigned char* pool = (unsigned char*)L.array;
	uint32_t kept = 0;
	for (uint32_t b = 0; b < tiles; ++b)
	{
		unsigned char* ent = dir + owner[b] * 8;
		const unsigned char* src = pool + b * bytes;
		if (one[owner[b]] & (1 << l))
		{
			uint16_t v16;
			memcpy(&v16, src, 2);
			Entry(ent, 1, l ? src[0] : v16);
			continue;
		}
		if (kept != b) memcpy(pool + kept * bytes, src, bytes);   // kept < b: the blocks do not overlap
		Entry(ent, 0, kept);
		++kept;
	}
	for (uint32_t i = 0; i < spare; ++i)
	{
		unsigned char* p = pool + (kept + i) * bytes;
		memset(p, 0, bytes);
		vpterrainspare::MakeMark(p, (uint32_t)l, kept + i);
	}
	const uintptr_t at = grid + (l ? kLayer8 : kLayer16);
	const uint32_t size = kept + spare;
	memcpy((void*)(at + offsetof(Layer, size)), &size, 4);
	memcpy((void*)(at + offsetof(Layer, inUse)), &size, 4);
	d.packed = tiles - kept;
	d.kept = kept;
	e.Resize(resize, at + offsetof(Layer, array), cap);
	Layer a;
	if (!ReadLayer(grid, l, a)) return "the pool is not readable after its resize";
	if (a.array == L.array && a.size == size)   // it could not allocate: the old array stands, with the new capacity
	{
		memcpy((void*)(at + offsetof(Layer, cap)), &L.cap, 4);
		return "the game could not allocate the smaller pool";
	}
	if (a.array == 0 || a.size != size || a.cap != cap || a.dir != L.dir) return "FAILED";
	d.capAfter = cap;
	d.ok = true;
	return NULL;
}

// After a map build. on: [Memory] PackTerrain as it was when this game was started or loaded. NULL when both pools were
// packed, else why not: "option_off", "not_ui_thread", "unsupported_exe", "off", "layout", "no_gain", "memory", "part" (one
// pool only, or none, see the line), "failed" (off for the session).
inline const char* AfterMapBuild(Env& e, bool on)
{
	State& s = St();
	char line[900];
	if (!on)
	{
		if (!s.loggedOption)
		{
			s.loggedOption = true;
			e.Log("terrainpack: off ([Memory] PackTerrain = 0; ticket 5780)");
		}
		return "option_off";
	}
	if (!e.OnMainThread())
	{
		if (!s.loggedThread)
		{
			s.loggedThread = true;
			_snprintf_s(line, sizeof(line), _TRUNCATE, "terrainpack: the map build's end arrived on thread %lu, not the EXE's main "
			            "thread: nothing is written (logged once per session; ticket 5780)", e.ThreadId());
			e.Log(line);
		}
		return "not_ui_thread";
	}
	const ProxyTerrainPool::State& c = ProxyTerrainPool::Checked(e);
	if (!c.grid) return "unsupported_exe";
	if (s.off || c.off) return "off";
	const DWORD t0 = GetTickCount();
	Layer L[2];
	uint32_t smp[2] = {0, 0};
	const bool readable = ProxyExe::Readable(c.grid, 0xC8) && ReadLayer(c.grid, 0, L[0]) && ReadLayer(c.grid, 1, L[1]);
	if (readable) memcpy(smp, (const void*)(c.grid + kSamplesX), 8);
	const uint64_t tiles64 = (uint64_t)(smp[0] / 16) * (smp[1] / 16);
	const char* bad = !readable ? "the object is not readable" : NULL;
	int badLayer = 0;
	if (!bad && (tiles64 == 0 || tiles64 > kMaxTiles || smp[0] % 64 || smp[1] % 64)) bad = "the field's size is not a map's";
	const uint32_t tiles = bad ? 1 : (uint32_t)tiles64;
	uint32_t* owner[2];
	owner[0] = (uint32_t*)malloc((size_t)tiles * 4);
	owner[1] = (uint32_t*)malloc((size_t)tiles * 4);
	unsigned char* one = (unsigned char*)calloc(tiles, 1);
	struct Free
	{
		void *a, *b, *c;
		~Free()
		{
			free(a);
			free(b);
			free(c);
		}
	} freeThem = {owner[0], owner[1], one};
	if (!owner[0] || !owner[1] || !one)
	{
		e.Log("terrainpack: no memory for the tables: nothing is written (ticket 5780)");
		return "memory";
	}
	for (int l = 0; l < 2 && !bad; ++l)
	{
		bad = CheckLayer(L[l], l, smp[0], smp[1], owner[l], one);
		badLayer = l;
	}
	if (bad)
	{
		if (!s.loggedLayout)
		{
			s.loggedLayout = true;
			_snprintf_s(line, sizeof(line), _TRUNCATE, "terrainpack: the %s layer is not as a map build leaves it: %s (size %u, in "
			            "use %u, capacity %u; field %u x %u): nothing is written (logged once per session; ticket 5780)",
			            Name(badLayer), bad, readable ? L[badLayer].size : 0, readable ? L[badLayer].inUse : 0,
			            readable ? L[badLayer].cap : 0, smp[0], smp[1]);
			e.Log(line);
		}
		return "layout";
	}
	Stats st;
	memset(&st, 0, sizeof(st));
	st.tiles = tiles;
	uint32_t oneH = 0, oneK = 0;
	for (uint32_t t = 0; t < tiles; ++t)
	{
		oneH += one[t] & 1;
		if (!(one[t] & 2)) continue;
		++oneK;
		const uint32_t b = EntryWord((const unsigned char*)L[0].dir + t * 8);
		if (vpterrainspare::MarshCanWrite((const uint16_t*)(L[0].array + b * ProxyTerrainPool::kBlock16), kTexels)) ++st.marsh;
	}
	st.spare = tiles >> kSpareShift;
	if (st.spare < kSpareMin) st.spare = kSpareMin;
	if (st.spare > kSpareMax) st.spare = kSpareMax;
	const uint32_t capK = tiles - oneK + st.spare + st.marsh, capH = tiles - oneH + st.spare + kHeightFree;
	// what packing itself gives; blocks behind the map's are the EXE's start-up reserve (FreeTerrainReserve's, not ours)
	const uint64_t gain = (capK < tiles ? (uint64_t)(tiles - capK) * ProxyTerrainPool::kBlock8 : 0) +
	                      (capH < tiles ? (uint64_t)(tiles - capH) * ProxyTerrainPool::kBlock16 : 0);
	if (gain < kMinGain)
	{
		_snprintf_s(line, sizeof(line), _TRUNCATE, "terrainpack: %u blocks, one value in %u height and %u kind blocks: only %.1f MiB "
		            "to gain, nothing is done (ticket 5780)", tiles, oneH, oneK, MiB(gain));
		e.Log(line);
		return "no_gain";
	}
	Mem m0, m1;
	e.Memory(m0);
	st.hash0 = Hash(L[1], 1, Hash(L[0], 0, 2166136261u));
	st.k.capAfter = st.k.capBefore = L[1].cap;
	st.h.capAfter = st.h.capBefore = L[0].cap;
	const char* whyK = PackLayer(e, c.grid, c.fn8, 1, L[1], owner[1], one, st.spare, capK, st.k);
	const char* whyH = whyK && strcmp(whyK, "FAILED") == 0 ? "not tried"
	                       : PackLayer(e, c.grid, c.fn16, 0, L[0], owner[0], one, st.spare, capH, st.h);
	const bool failed = (whyK && strcmp(whyK, "FAILED") == 0) || (whyH && strcmp(whyH, "FAILED") == 0);
	Layer a[2];
	const bool again = !failed && ReadLayer(c.grid, 0, a[0]) && ReadLayer(c.grid, 1, a[1]);
	if (again) st.hash1 = Hash(a[1], 1, Hash(a[0], 0, 2166136261u));
	st.ms = GetTickCount() - t0;
	e.Memory(m1);
	s.last = st;
	if (failed || !again)
	{
		s.off = true;
		_snprintf_s(line, sizeof(line), _TRUNCATE, "LOUD: terrainpack: FAILED: a pool is not as the game's resize should leave it "
		            "(kind: %s; height: %s): off for this session (ticket 5780)", whyK ? whyK : "done", whyH ? whyH : "done");
		e.Log(line);
		return "failed";
	}
	const uint64_t saved = (uint64_t)(st.k.capBefore - st.k.capAfter) * ProxyTerrainPool::kBlock8 +
	                       (uint64_t)(st.h.capBefore - st.h.capAfter) * ProxyTerrainPool::kBlock16;
	uint64_t reserve = 0;   // of it the blocks behind the map's
	if (st.k.ok) reserve += (uint64_t)(L[1].cap - (capK > tiles ? capK : tiles)) * ProxyTerrainPool::kBlock8;
	if (st.h.ok) reserve += (uint64_t)(L[0].cap - (capH > tiles ? capH : tiles)) * ProxyTerrainPool::kBlock16;
	char mem[240];
	ProxyTerrainPool::MemText(mem, sizeof(mem), m0, m1);
	_snprintf_s(line, sizeof(line), _TRUNCATE, "terrainpack: %s: %.1f MiB less (%.1f by packing, %.1f of the start-up reserve): kind pool %u -> %u blocks (%u hold one value; %s), "
	            "height pool %u -> %u (%u; %s); in each %u spare blocks for live terrain, %u free kind blocks for marshes; every texel "
	            "%s; %u ms (ticket 5780)%s", whyK || whyH ? "packed in part" : "packed", MiB(saved), MiB(saved - reserve), MiB(reserve), st.k.capBefore, st.k.capAfter,
	            st.k.packed, whyK ? whyK : "ok", st.h.capBefore, st.h.capAfter, st.h.packed, whyH ? whyH : "ok", st.spare, st.marsh,
	            st.hash0 == st.hash1 ? "the same" : "NOT THE SAME", st.ms, mem);
	e.Log(line);
	if (st.hash0 != st.hash1)
	{
		s.off = true;
		e.Log("LOUD: terrainpack: the terrain field changed while it was packed (hash before and after differ): unit and flag heights "
		      "may be wrong until the next load; off for this session (ticket 5780)");
		return "failed";
	}
	++s.packs;
	return whyK || whyH ? "part" : NULL;
}

namespace Test
{
inline void Reset() { memset(&St(), 0, sizeof(State)); }
}  // namespace Test
}  // namespace ProxyTerrainPack
