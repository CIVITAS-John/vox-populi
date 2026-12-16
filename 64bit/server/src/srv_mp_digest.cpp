// srv_mp_digest.cpp - the turn digest (ticket 5431, epic 5393 T4a, oracle 3). See srv_mp_digest.h. Hand-written.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// DLL calls made here (only while server.cfg mp_turn_digest is 1 or 2), all on the thread that ran the Update, with the
// game-core lock held by the caller's ICvGame1. The ones on the D30 purity list (proxy/model/pure-methods.tsv):
// ICvGame1::GetPlayer, ICvGameContext1::GetMap, ICvPlayer1::IsEverAlive, ICvCity1::GetID, ICvUnit1::GetID,
// ICvUnknown::Destroy. Audited here, server-only (the proxy's list is not changed), at the DLL fork's pin 623567bc1:
//   ICvPlayer1::FirstCity / NextCity, FirstUnit / NextUnit: CvDllPlayer.cpp 264-275 and the unit pair: CvPlayer::firstCity
//     / nextCity / firstUnit / nextUnit (CvPlayer.cpp 42120-42157, 42479-42504) set *pIterIdx and return m_cities /
//     m_units .GetAt(index); the wrapper allocates a CvDllCity / CvDllUnit (released by Destroy). No game state written.
//   ICvPlayer1/ICvCity1/ICvUnit1/ICvPlot1::GetSyncArchive: CvDllPlayer.cpp 359-362, CvDllCity.cpp 204, CvDllUnit.cpp 336,
//     CvDllPlot.cpp 382 return a reference to the object's m_syncArchive. Its list (FAutoArchive::m_contents, protected,
//     read through ArchivePeek below) is only read.
//   FAutoVariableBase::save (virtual, const): CvSyncVarBase<T>::save (CvSerialize.h) is `saveTo << m_value`: writes the
//     current value into our own FMemoryStream, changes nothing in the variable (not the previous value, not the
//     archive's delta set).
//   ICvMap1::NumPlots / GetPlotByIndex: CvDllMap.cpp 133-136 and 163-170: m_pMap->numPlots() and plotByIndex(i) (CvMap.h
//     248, 312-315: bounds-checked index into m_pMapPlots); the wrapper allocates a CvDllPlot.
//   ICvGame1::GetRandomNumberGenerator: CvDllGame.cpp 210-213: `new CvDllRandom(&m_pGame->getJonRand())`, a wrapper
//     (released by Destroy); ICvRandom1::GetSeed: CvDllRandom.cpp 110-113 -> CvRandom::getSeed (CvRandom.cpp 169-172):
//     `return m_ullRandomSeed;`. Nothing is drawn from the generator.
// Every wrapper is released before the next object; nothing is kept between turns.
#include "srv_mp_digest.h"

#if defined(SRV_MP_DIGEST_NO_DLL)
#include <windows.h>
#include <share.h>
int SrvCfgInt(const char* szKey, int iDefault);  // the test defines them
void SrvLog(const char* szFormat, ...);
#else
#include "srv_common.h"
#include <FireWorks/FMemoryStream.h>
#include <FireWorks/FAutoArchive.h>
#include <FireWorks/FAutoVariableBase.h>
#endif

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <limits.h>
#include <algorithm>
#include <utility>

namespace SrvMpDigest
{
uint64_t Fnv1a64(const void* p, size_t n, uint64_t h)
{
	const unsigned char* b = static_cast<const unsigned char*>(p);
	for (size_t i = 0; i < n; ++i)
	{
		h ^= b[i];
		h *= 0x100000001b3ull;
	}
	return h;
}

const char* KindName(int kind)
{
	switch (kind)
	{
	case kPlayers: return "players";
	case kCities: return "cities";
	case kUnits: return "units";
	case kPlots: return "plots";
	case kRandom: return "random";
	}
	return "?";
}

uint64_t HashObject(const Object& o)
{
	const int32_t owner = o.owner, id = o.id;
	const uint32_t n = static_cast<uint32_t>(o.vars.size());
	uint64_t h = Fnv1a64(&owner, sizeof(owner));
	h = Fnv1a64(&id, sizeof(id), h);
	h = Fnv1a64(&n, sizeof(n), h);
	for (size_t i = 0; i < o.vars.size(); ++i)
	{
		const uint32_t len = static_cast<uint32_t>(o.vars[i].size());
		h = Fnv1a64(&len, sizeof(len), h);
		h = Fnv1a64(o.vars[i].data(), o.vars[i].size(), h);
	}
	return h;
}

KindDigest DigestKind(int kind, std::vector<Object>& objs)
{
	struct Entry
	{
		int owner, id;
		uint64_t hash;
		size_t at;
	};
	std::vector<Entry> e(objs.size());
	for (size_t i = 0; i < objs.size(); ++i)
	{
		e[i].owner = objs[i].owner;
		e[i].id = objs[i].id;
		e[i].hash = HashObject(objs[i]);
		e[i].at = i;
	}
	std::sort(e.begin(), e.end(), [](const Entry& a, const Entry& b) {
		if (a.owner != b.owner) return a.owner < b.owner;
		if (a.id != b.id) return a.id < b.id;
		return a.hash < b.hash;
	});
	KindDigest d;
	d.kind = kind;
	d.count = objs.size();
	const int32_t k = kind;
	uint64_t h = Fnv1a64(&k, sizeof(k));
	h = Fnv1a64(&d.count, sizeof(d.count), h);
	std::vector<Object> sorted;
	sorted.reserve(objs.size());
	for (size_t i = 0; i < e.size(); ++i)
	{
		const uint64_t key = (static_cast<uint64_t>(static_cast<uint32_t>(e[i].owner)) << 32) | static_cast<uint32_t>(e[i].id);
		h = Fnv1a64(&key, sizeof(key), h);
		h = Fnv1a64(&e[i].hash, sizeof(e[i].hash), h);
		sorted.push_back(std::move(objs[e[i].at]));
	}
	objs.swap(sorted);
	d.hash = h;
	return d;
}

std::string Line(int turn, const KindDigest& d)
{
	char sz[128];
	sprintf_s(sz, "%d\t%s\t%llu\t%016llx\n", turn, KindName(d.kind), (unsigned long long)d.count, (unsigned long long)d.hash);
	return sz;
}

std::string ObjectText(int kind, const Object& o)
{
	char sz[32];
	if (kind == kCities || kind == kUnits)
		sprintf_s(sz, "%d.%d", o.owner, o.id);
	else
		sprintf_s(sz, "%d", o.id);
	return sz;
}

void AppendDump(std::string& out, int turn, int kind, const Object& o)
{
	static const char kHex[] = "0123456789abcdef";
	char sz[96];
	const std::string obj = ObjectText(kind, o);
	sprintf_s(sz, "%d\t%s\t%s\t", turn, KindName(kind), obj.c_str());
	const std::string prefix = sz;
	sprintf_s(sz, "n\t%u\n", (unsigned)o.vars.size());
	out += prefix;
	out += sz;
	for (size_t i = 0; i < o.vars.size(); ++i)
	{
		sprintf_s(sz, "%u\t", (unsigned)i);
		out += prefix;
		out += sz;
		const std::string& v = o.vars[i];
		for (size_t j = 0; j < v.size(); ++j)
		{
			const unsigned char c = static_cast<unsigned char>(v[j]);
			out += kHex[c >> 4];
			out += kHex[c & 15];
		}
		out += '\n';
	}
}

int ModeFromValue(int v) { return (v == 1 || v == 2) ? v : 0; }

namespace
{
volatile LONG s_iMode = -1;  // -1 not read yet; 0 off; 1 lines; 2 lines and dump
SRWLOCK s_lock = SRWLOCK_INIT;
bool s_bWrote = false;       // a block was written (s_iLastTurn is valid)
int s_iLastTurn = INT_MIN;
bool s_bOpened = false;
FILE* s_pDigest = NULL;
FILE* s_pDump = NULL;
FILE* s_pCost = NULL;

int CurrentMode()
{
	const LONG m = s_iMode;
	if (m >= 0)
		return (int)m;
	const int v = ModeFromValue(SrvCfgInt(kConfigKey, 0));
	InterlockedExchange(&s_iMode, (LONG)v);
	return v;
}

FILE* OpenOut(const char* name, const char* header)
{
	FILE* f = _fsopen(name, "wb", _SH_DENYWR);
	if (!f)
	{
		SrvLog("mp-digest: LOUD: cannot open %s in the run folder (errno %d): it stays unwritten", name, errno);
		return NULL;
	}
	fputs(header, f);
	fflush(f);
	return f;
}

void OpenFiles(int mode)
{
	s_bOpened = true;
	s_pDigest = OpenOut(kDigestFile,
	                    "# turn digest (ticket 5431): per turn change and kind the object count and an FNV-1a 64 hash over "
	                    "(owner, id, variable count, each variable's length and bytes) in (owner, id) order\n"
	                    "turn\tkind\tcount\thash\n");
	s_pCost = OpenOut(kCostFile, "turn\tms\tobjects\tvars\tbytes\n");
	if (mode == 2)
		s_pDump = OpenOut(kDumpFile, "turn\tkind\tobject\tvar\tvalue\n");
	SrvLog("mp-digest: on (server.cfg %s=%d, ticket 5431): %s%s and %s in the run folder, one block per turn change",
	       kConfigKey, mode, kDigestFile, mode == 2 ? ", mp-digest-dump.tsv" : "", kCostFile);
}

void CloseFiles()
{
	if (s_pDigest) fclose(s_pDigest);
	if (s_pDump) fclose(s_pDump);
	if (s_pCost) fclose(s_pCost);
	s_pDigest = s_pDump = s_pCost = NULL;
	s_bOpened = false;
}

bool TurnWanted(int iTurn) { return !(s_bWrote && iTurn == s_iLastTurn); }
}  // namespace

void TurnWith(Source& src, int iTurn)
{
	const int mode = CurrentMode();
	if (mode == 0)
		return;
	AcquireSRWLockExclusive(&s_lock);
	if (!TurnWanted(iTurn))
	{
		ReleaseSRWLockExclusive(&s_lock);
		return;
	}
	LARGE_INTEGER f, t0, t1;
	QueryPerformanceFrequency(&f);
	QueryPerformanceCounter(&t0);
	if (!s_bOpened)
		OpenFiles(mode);
	std::string lines, dump;
	unsigned long long nObjects = 0, nVars = 0, nBytes = 0;
	std::vector<Object> objs;
	for (int k = 0; k < kKindCount; ++k)
	{
		objs.clear();
		if (!src.Collect(k, objs))
		{
			char sz[64];
			sprintf_s(sz, "%d\t%s\t-1\tfailed\n", iTurn, KindName(k));
			lines += sz;
			continue;
		}
		const KindDigest d = DigestKind(k, objs);
		lines += Line(iTurn, d);
		nObjects += objs.size();
		for (size_t i = 0; i < objs.size(); ++i)
		{
			nVars += objs[i].vars.size();
			for (size_t j = 0; j < objs[i].vars.size(); ++j)
				nBytes += objs[i].vars[j].size();
			if (mode == 2)
				AppendDump(dump, iTurn, k, objs[i]);
		}
	}
	if (s_pDigest)
	{
		fwrite(lines.data(), 1, lines.size(), s_pDigest);
		fflush(s_pDigest);
	}
	if (s_pDump && !dump.empty())
	{
		fwrite(dump.data(), 1, dump.size(), s_pDump);
		fflush(s_pDump);
	}
	QueryPerformanceCounter(&t1);
	if (s_pCost)
	{
		fprintf(s_pCost, "%d\t%.3f\t%llu\t%llu\t%llu\n", iTurn, (t1.QuadPart - t0.QuadPart) * 1000.0 / (double)f.QuadPart,
		        nObjects, nVars, nBytes);
		fflush(s_pCost);
	}
	s_bWrote = true;
	s_iLastTurn = iTurn;
	ReleaseSRWLockExclusive(&s_lock);
}

void ResetForTest()
{
	AcquireSRWLockExclusive(&s_lock);
	CloseFiles();
	s_bWrote = false;
	s_iLastTurn = INT_MIN;
	InterlockedExchange(&s_iMode, -1);
	ReleaseSRWLockExclusive(&s_lock);
}

#if !defined(SRV_MP_DIGEST_NO_DLL)
namespace
{
// FAutoArchive keeps its variables in the protected m_contents (FirePlace/include/FireWorks/FAutoArchive.h); a member
// pointer taken through a derived class reads it without a copy and without touching the archive.
struct ArchivePeek : public FAutoArchive
{
	static const std::vector<FAutoVariableBase*>& Contents(const FAutoArchive& a) { return a.*(&ArchivePeek::m_contents); }
};

class DllSource : public Source
{
public:
	DllSource(ICvGameContext1* pContext, ICvGame1* pGame) : m_pContext(pContext), m_pGame(pGame) {}

	virtual bool Collect(int kind, std::vector<Object>& out)
	{
		try
		{
			switch (kind)
			{
			case kPlayers: return Players(out);
			case kCities: return CitiesOrUnits(out, false);
			case kUnits: return CitiesOrUnits(out, true);
			case kPlots: return Plots(out);
			case kRandom: return Random(out);
			}
		}
		catch (...)
		{
			SrvLog("mp-digest: LOUD: an exception while reading the %s", KindName(kind));
		}
		return false;
	}

private:
	ICvGameContext1* m_pContext;
	ICvGame1* m_pGame;
	FMemoryStream m_stream;

	void Vars(FAutoArchive& a, Object& o)
	{
		const std::vector<FAutoVariableBase*>& c = ArchivePeek::Contents(a);
		o.vars.resize(c.size());
		for (size_t i = 0; i < c.size(); ++i)
		{
			m_stream.Truncate();
			if (c[i])
				c[i]->save(m_stream);
			const unsigned int n = m_stream.GetEOF();
			o.vars[i].assign(n, '\0');
			m_stream.Rewind();
			if (n)
				m_stream.CopyToMem(&o.vars[i][0]);
		}
	}

	bool Players(std::vector<Object>& out)
	{
		for (int i = 0; i < MAX_PLAYERS; ++i)
		{
			ICvPlayer1* p = m_pGame->GetPlayer((PlayerTypes)i);
			if (!p)
				continue;
			if (p->IsEverAlive())
			{
				Object o;
				o.owner = -1;
				o.id = i;
				Vars(p->GetSyncArchive(), o);
				out.push_back(std::move(o));
			}
			p->Destroy();
		}
		return true;
	}

	bool CitiesOrUnits(std::vector<Object>& out, bool bUnits)
	{
		for (int i = 0; i < MAX_PLAYERS; ++i)
		{
			ICvPlayer1* p = m_pGame->GetPlayer((PlayerTypes)i);
			if (!p)
				continue;
			if (p->IsEverAlive())
			{
				int it = 0;
				if (bUnits)
				{
					for (ICvUnit1* u = p->FirstUnit(&it); u; u = p->NextUnit(&it))
					{
						Object o;
						o.owner = i;
						o.id = u->GetID();
						Vars(u->GetSyncArchive(), o);
						u->Destroy();
						out.push_back(std::move(o));
					}
				}
				else
				{
					for (ICvCity1* c = p->FirstCity(&it); c; c = p->NextCity(&it))
					{
						Object o;
						o.owner = i;
						o.id = c->GetID();
						Vars(c->GetSyncArchive(), o);
						c->Destroy();
						out.push_back(std::move(o));
					}
				}
			}
			p->Destroy();
		}
		return true;
	}

	bool Plots(std::vector<Object>& out)
	{
		ICvMap1* pMap = m_pContext->GetMap();
		if (!pMap)
			return false;
		const int n = pMap->NumPlots();
		out.reserve(n > 0 ? (size_t)n : 0);
		for (int i = 0; i < n; ++i)
		{
			ICvPlot1* pl = pMap->GetPlotByIndex(i);
			if (!pl)
				continue;
			Object o;
			o.owner = -1;
			o.id = i;
			Vars(pl->GetSyncArchive(), o);
			pl->Destroy();
			out.push_back(std::move(o));
		}
		pMap->Destroy();
		return true;
	}

	bool Random(std::vector<Object>& out)
	{
		ICvRandom1* r = m_pGame->GetRandomNumberGenerator();
		if (!r)
			return false;
		const unsigned long long seed = r->GetSeed();
		r->Destroy();
		Object o;
		o.owner = -1;
		o.id = 0;
		o.vars.push_back(std::string(reinterpret_cast<const char*>(&seed), sizeof(seed)));
		out.push_back(std::move(o));
		return true;
	}
};
}  // namespace

void AtTurn(ICvGameContext1* pContext, ICvGame1* pGame, int iTurn)
{
	if (s_iMode == 0)
		return;  // off: the one check (after the first call)
	if (CurrentMode() == 0 || !pContext || !TurnWanted(iTurn))
		return;
	ICvGame1* pOwn = NULL;
	if (!pGame)
	{
		pOwn = pContext->GetGame();
		if (!pOwn)
			return;
		pGame = pOwn;
	}
	{
		DllSource src(pContext, pGame);
		TurnWith(src, iTurn);
	}
	if (pOwn)
		pOwn->Destroy();
}
#endif
}  // namespace SrvMpDigest
