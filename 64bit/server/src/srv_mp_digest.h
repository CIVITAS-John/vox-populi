// srv_mp_digest.h - the turn digest (ticket 5431, epic 5393 T4a, oracle 3 of the multiplayer epic). Hand-written.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A diagnostic that turns the DLL's own out-of-sync lists into a few lines per turn, so that two machines of one network
// game can be compared turn by turn (tools/mp/digestcmp.py, ticket 5432). Off by default: server.cfg mp_turn_digest
//   0 (default, also any value other than 1 and 2)  nothing is read, written or logged; the hook costs one check
//   1  at each turn change: one line per kind into <run folder>\mp-digest.tsv, the time it took into mp-digest-cost.tsv
//   2  as 1, and every object's variables into mp-digest-dump.tsv (the second pass of digestcmp)
// On test instances the key reaches the server through vpproxy.ini server_cfg_extra (TEST ONLY); in direct runs it is a
// line of server.cfg. docs/OPTIONS.md "For testers" names it; research/03-dll-engine-boundary/mp-oracles.md describes it.
//
// What is hashed, per kind: players (every ever-alive slot 0..MAX_PLAYERS-1), cities and units (of those players), plots
// (by plot index) and the game's random number generator (its seed). For each object: its key (owner, id), the number of
// its sync variables and, per variable in the archive's order, the value's length and bytes as the variable's own save()
// writes them (CvSyncVarBase<T>::save, the full value: never the delta, never an address). The objects of a kind are put
// in the fixed order (owner, id) before they are hashed, so the order in which the DLL's containers hand them out does
// not matter. Hash: FNV-1a 64. The archives are filled only in a network game (CvCity/CvPlayer/CvPlot/CvUnit
// initSyncVars under isNetworkMultiPlayer): in single player every object has 0 variables and only the counts, the ids
// and the seed are compared.
//
// mp-digest.tsv      "# ..." comment, "turn\tkind\tcount\thash", then per turn change 5 lines "<turn>\t<kind>\t<count>\t<hash
//                    as 16 hex digits>"; a kind that could not be read: "<turn>\t<kind>\t-1\tfailed". <turn> is the game
//                    turn after the change (the state at the end of the Update in which the DLL's doTurn ran).
// mp-digest-dump.tsv "turn\tkind\tobject\tvar\tvalue", per object first "<turn>\t<kind>\t<object>\tn\t<number of
//                    variables>", then per variable "<turn>\t<kind>\t<object>\t<index>\t<value bytes in hex>"; <object>
//                    is "<id>" for players, plots and the random seed, "<owner>.<id>" for cities and units.
// mp-digest-cost.tsv "turn\tms\tobjects\tvars\tbytes": the time of one turn's digest (collect, hash, write).
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string>
#include <vector>

class ICvGameContext1;
class ICvGame1;

namespace SrvMpDigest
{
enum Kind
{
	kPlayers = 0,
	kCities,
	kUnits,
	kPlots,
	kRandom,
	kKindCount
};

const char* const kDigestFile = "mp-digest.tsv";
const char* const kDumpFile = "mp-digest-dump.tsv";
const char* const kCostFile = "mp-digest-cost.tsv";
const char* const kConfigKey = "mp_turn_digest";

const uint64_t kFnvOffset = 0xcbf29ce484222325ull;
uint64_t Fnv1a64(const void* p, size_t n, uint64_t h = kFnvOffset);

// "players", "cities", "units", "plots", "random"; "?" for anything else.
const char* KindName(int kind);

// One object of a kind: owner -1 for players, plots and the random seed; id = player id, city id, unit id, plot index,
// 0 for the seed; vars[i] = the bytes variable i of its archive saves.
struct Object
{
	int owner;
	int id;
	std::vector<std::string> vars;
};

struct KindDigest
{
	int kind;
	uint64_t count;
	uint64_t hash;
};

// Sorts objs into the fixed order (owner, then id; equal keys by their own hash) and hashes the kind.
KindDigest DigestKind(int kind, std::vector<Object>& objs);
uint64_t HashObject(const Object& o);
std::string Line(int turn, const KindDigest& d);          // one line of mp-digest.tsv, with its newline
std::string ObjectText(int kind, const Object& o);        // "<id>" or "<owner>.<id>"
void AppendDump(std::string& out, int turn, int kind, const Object& o);  // the object's rows of mp-digest-dump.tsv

// 1 and 2 are the two modes; everything else is off (0).
int ModeFromValue(int v);

// Where the objects come from: the DLL (AtTurn) or a test's fake. Collect fills out with every object of the kind, in
// any order; false = the kind could not be read.
class Source
{
public:
	virtual ~Source() {}
	virtual bool Collect(int kind, std::vector<Object>& out) = 0;
};

// The gate and the writer. Reads mp_turn_digest once (SrvCfgInt) and caches it; off, it returns at once. On, it writes
// one block per turn: called again for the turn it last wrote, it does nothing.
void TurnWith(Source& src, int iTurn);
// Tests only: forget the cached mode and the last turn, close the files.
void ResetForTest();

#if !defined(SRV_MP_DIGEST_NO_DLL)
// The hook: once after every ICvGame1::Update (SrvRt::LeaveUpdate in remote mode, the turn loop in direct mode), with
// the game turn read after it. pGame may be NULL (taken from pContext then, only when the digest is on). Off: one check.
void AtTurn(ICvGameContext1* pContext, ICvGame1* pGame, int iTurn);
#endif
}  // namespace SrvMpDigest
