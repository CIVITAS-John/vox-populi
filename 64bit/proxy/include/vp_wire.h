// vp_wire.h - wire conventions shared by the x86 proxy and the x64 server (epic 2300).
// Owner: the team-2300 coordinator. C++03 language, no standard library: it is compiled by clang-cl -m32 against the
// VC9 headers (proxy) and by clang-cl -m64 against the MSVC 14 STL (server). The design these values implement is
// research/03-dll-engine-boundary/proxy-design.md section 11. Payload encoding is ipc/PROTOCOL.md section 5.
#pragma once
#include <stdint.h>

namespace vpw {

// ------------------------------------------------------------------------------------------------- handles
// vpipc::Handle.type:
//   bits 0-15  kind: interface type id kT_<I> (1-based position of I in proxy/model/interfaces.json) of the MOST
//              DERIVED interface the object implements (generated table vpk_most_derived), so one wrapper class per
//              object answers every interface of its chain.
//   bits 16-23 owner: player id + 1 when the handle carries it (units, cities); 0 = not carried. Epic 2300 always
//              sends 0 (every call crosses; answering GetOwner/GetID locally is a later optimisation, D21 item 4).
//   bit 31     1 = an engine object (lives in the EXE / host process, slot in the proxy's engine table);
//              0 = a DLL object (lives in the server, slot in the server's handle table).
// id: the slot in the owning side's table, > 0. The null handle is {0, 0}.
const uint32_t kKindMask = 0x0000FFFFu;
const uint32_t kOwnerShift = 16;
const uint32_t kOwnerMask = 0x00FF0000u;
const uint32_t kEngineBit = 0x80000000u;
inline uint32_t Kind(uint32_t type) { return type & kKindMask; }
inline bool IsEngine(uint32_t type) { return (type & kEngineBit) != 0; }
inline uint32_t MakeType(uint32_t kind, bool engine) { return (kind & kKindMask) | (engine ? kEngineBit : 0u); }

// ------------------------------------------------------------------------------------- the wire protocol version
// Ticket 5283: the version of everything this file and the generated tables put on the wire between the proxy and
// the server (the runtime methods, their argument and RETURN layouts, the stream conventions, the statuses).
// RAISE IT BY ONE WITH ANY CHANGE TO THE WIRE from now on: a new or changed runtime method, an argument or a RETURN
// field added, removed or reordered, a new convention for generated calls (ticket 5248's push token on every Write*
// was such a change). The proxy sends it with kRt_Boot and the server answers with its own; a pair that differs
// refuses to go on at that first call, and the player gets the D118 report and popup naming both numbers and the
// remedy (run the VP64 patch installer again). 0 is what a side older than ticket 5283 shows (it sends no number).
// History: 1 = ticket 5283's wire (5248's push token and 5252's read-ahead included); 2 = 5482 (Lua value tag kLLib); 3 = 5668 (kRt_Options); 4 = 5605 (kRt_LuaCallLean, vp_lualean.h).
const uint32_t kWireProtocol = 4u;
const uint32_t kWireProtocolNone = 0u;  // the other side sent no number: it is older than ticket 5283
// The pair goes on only with equal numbers; a side without the number (0) never matches.
inline bool WireProtocolMatch(uint32_t mine, uint32_t theirs) { return theirs != kWireProtocolNone && theirs == mine; }

// --------------------------------------------------------------------------------------- runtime methods
// Method ids of generated calls are (kT_<I> << 16) | method index. Runtime methods use type ids that no interface
// has: 0xFFF0 for proxy -> server, 0xFFF1 for server -> proxy (engine side). "ret" is the RETURN payload.
// Any change here raises kWireProtocol above (ticket 5283).
enum RtMethod
{
	// proxy -> server
	kRt_Boot = 0xFFF00001u,            // args: u32 proxy pid, str game DLL path ("" = the server's config), then
	                                   // (ticket 5283) u32 the proxy's kWireProtocol (absent: an older proxy, read
	                                   // as 0). ret: u32 ok (1/0), str message, handle of the DLL's game context
	                                   // (kind of its most derived ICvGameContext), u32 server pid, then (ticket
	                                   // 5283) u32 the server's kWireProtocol (absent: an older server, read as 0).
	                                   // The server checks the number before it loads the DLL: a mismatch answers
	                                   // ok 0, a message naming both numbers and the remedy, and the null handle.
	kRt_Shutdown = 0xFFF00002u,        // args: u32 reason (0 = orderly, after SetDLLIFace(NULL)). ret: str report path.
	                                   // The server writes its report and exits after sending the RETURN.
	kRt_Stats = 0xFFF00003u,           // args: none. ret: str (the server's counter table, TSV).
	kRt_LuaRegister = 0xFFF00010u,     // args: none, or (ticket 4804) u32 the proxy's Lua bridge version
	                                   // (vp_luaraise.h vplr::kVersion; the server refuses another). ret: u32 n, then
	                                   // n x (str global name, value): the globals the DLL's RegisterScriptLibraries
	                                   // creates or changes in a fresh Lua state.
	kRt_LuaDescribeType = 0xFFF00011u, // args: str type name (LuaTypes key). ret: u32 n, then n x (str key, value):
	                                   // the members of LuaTypes[name] except __instances, __index.
	kRt_LuaCall = 0xFFF00012u,         // args: value callee (kLCFunc or kLSRef), u32 nargs, nargs x value.
	                                   // Issue 2805: bits 30-31 of the nargs word carry the phase the proxy saw
	                                   // (0 unknown = local answers off, 1 open, 2 in flight); bit 29 marks a Lua-mirror would-hit
	                                   // (lua_mirror=0) or the verifying read of a hit (issue 2805); the server masks them
	                                   // out and counts per function and phase (proxy-lua-calls.tsv).
	                                   // ret: u32 status (0 ok, 1 Lua error); ok: u32 nres, nres x value;
	                                   // error: str message (raised in the engine VM with lua_error).
	kRt_LuaIndex = 0xFFF00013u,        // args: u32 sref id, value key. ret: value (rawget, then __index).
	kRt_LuaRelease = 0xFFF00014u,      // args: u32 n, n x u32 sref id. ret: nothing.
	kRt_StreamOpen = 0xFFF00020u,      // args: bytes (the rest of an engine read stream). ret: u32 session id.
	// issue 2500 (coordinator): the harness Lua channel runs a chunk on the core thread at the top of Update while the
	// server thread serving the core channel holds the DLL's game-core lock (taken by the CvDllGame wrapper of GetGame);
	// the DLL's own channel released it around the chunk (CvLuaSupport.cpp PollExternalLuaRequest). Same dance here.
	kRt_CoreLockYield = 0xFFF00030u,   // args: none. ret: i32 depth released (all levels held by the serving thread).
	kRt_CoreLockResume = 0xFFF00031u,  // args: i32 depth. ret: nothing (the serving thread takes the lock depth times).
	// issue 2500 (live): an engine read stream without a known size (the real EXE's decompressing save stream reports
	// GetSizeLeft() 0x7FFFFFFF and ReadIt never comes up short) cannot be read ahead: the server pulls exactly the bytes
	// the DLL reads (kRtE_StreamRead), so the engine stream ends where the in-process DLL would have left it.
	// Ticket 5252: then (a proxy with the save read-ahead) u32 the engine stream's key (its address in the EXE), u32 the
	// session's absolute start (the bytes the DLL consumed from that stream before it, counted by the proxy) and u32
	// flags (kStreamPullReadAhead); the server reads them only when present (an older proxy sends the token only).
	kRt_StreamOpenPull = 0xFFF00022u,  // args: u32 proxy stream token[, u32 key, u32 abs start, u32 flags]. ret: u32 session id (a pull session).
	// issue 2700 (local answers, proxy-design section 16): canonical DLL objects and the game-core lock they stand for.
	kRt_Canon = 0xFFF00040u,           // args: u32 generation, u32 code (vpw::CanonCode), i32 index. ret: handle (the
	                                   // server's permanent object of that code and index, made with the lock
	                                   // suppressed; null when the DLL returns NULL). A new generation drops the old
	                                   // table (the objects are kept alive, never reused). Issue 2801: the handle
	                                   // {type 0, id -1} is a refusal (a generation change is being served on some
	                                   // thread): the proxy then lets the getter cross.
	// ticket 0951 (the soundscape's plot burst): the plot state of a run of plots in one call. args: u32 plot generation,
	// i32 x, i32 y, i32 dx, i32 dy, i32 count (1..kPlotBatchMax), i32 team. The server walks GetPlot(x + i*dx, y + i*dy),
	// stopping at the first NULL; for each plot it returns the permanent object of that plot (registered once per plot
	// generation, like kRt_Canon's) and what the render getters answer now. ret: i32 n (-1 = refused), n x {handle,
	// i32 GetTerrainType, i32 GetFeatureType, i32 GetImprovementType, i32 GetActiveFogOfWarMode, b IsRiver, b
	// IsRevealed(team, false)}. Pure: the proxy keeps the values under the D30 epoch rule (proxy-design 16.1).
	kRt_PlotBatch = 0xFFF00042u,
	kRt_LockSync = 0xFFF00041u,        // args: none. ret: nothing. The server's prologue of every call on ui/core sets
	                                   // the serving thread's explicit lock depth to the proxy's want word (shared
	                                   // memory Local\VPProxyLock_<proxy pid>, 16 LONGs: 0-2 want (ui, core, aux
	                                   // unused), 3 flags (bit0 local answers on, bit1 local_verify), 4-6 the server's
	                                   // DLL -> engine call counts per channel, 8 the proxy's lock-count errors (issue
	                                   // 2801: non-zero fails the run at the server's next served call);
	                                   // this call only carries it.
	// issue 0178 (the proxy's Lua bridge, proxy/src/proxy_ui_bridge.h): a record of the UI's state, made on the EXE's
	// main thread and sent on the ui channel as a POST only (no answer; a full ring makes the post wait, a failed post is
	// counted, never retried as a call). args: bytes (32: UiBridge::Record, version 1). The server puts it into the
	// renderer's feed (SrvFeed::kUiMirror) and counts it; no DLL code reads it (rule R1).
	kRt_UiRecord = 0xFFF00050u,
	// ticket 5242 (fork #18, [Performance] PlotYieldsOneCrossing): one pure-listed DLL Lua function called once per value
	// of one argument, in one crossing (the yield icons' 17 Plot.CalculateYield of a plot). args: value callee (kLCFunc
	// only, as kRt_LuaCall's), u32 index of the swept argument (0-based, < nargs), u32 m (1..kLuaSweepMax), m x f64 the
	// values (integers 0..kLuaSweepMax-1), u32 nargs word (as kRt_LuaCall's: phase bits 30-31; bit 29 unused), nargs x
	// value (the swept one included; its value is ignored). The server runs the function m times in a row with the
	// argument replaced, each call protected as a kRt_LuaCall's (server/src/remote/srv_lua_sweep.h). ret: u32 m, m x
	// bytes (u32 len, the bytes, padded to 4): what kRt_LuaCall's RETURN would be for that value. Pure: the proxy keeps
	// the scalar replies under the D30 rule (proxy_lua.cpp, the sweep). Value 0x15 (the Lua family), so that a kind
	// another branch appends after kRt_UiRecord cannot collide with it.
	kRt_LuaSweep = 0xFFF00015u,
	// ticket 5605 (fork #90; research/03-dll-engine-boundary/ipc-design-and-measurements.md 8.7): a DLL Lua function
	// (kLCFunc only) with at most 4 arguments, each nil, a boolean, a number or an instance of a listed type, in a fixed
	// record without the value codec. args and ret: proxy/include/vp_lualean.h. The server runs it as a kRt_LuaCall
	// (the same stack, stale check, protected call, statistics); a reply that is not one scalar or none carries
	// kRt_LuaCall's RETURN unchanged after the kind word. Sent only with [Performance] LeanLuaCrossing = 1.
	kRt_LuaCallLean = 0xFFF00016u,
	// ticket 5668 (D426 step 3; the design note's 4.1, research/06-tooling-and-workflows/live-options.md section 3): one
	// revision of the options in force, sent by the proxy as a POST only (no answer) on the core channel, from the thread
	// that calls ICvGame1::Update, before the Update (so the server has it before that call is served). args: bytes (the
	// message of options/include/vp64_ini_writer.h EncodeLive: every option by key, the revision; at most kLiveMsgMax).
	// The proxy sends revision 0 (the values it read at its boot) before the first Update, then each new revision once
	// the file has changed a value; a failed post is sent again at the next Update. The server only stores it: the DLL's
	// thread takes it at its next safe point (before the next ICvGame1::Update), the render thread before its next new
	// frame (server/src/srv_options.h SrvLiveOptions). Never touches the DLL in the post handler (rule R1).
	kRt_Options = 0xFFF00060u,

	// server -> proxy (served by the proxy on the thread waiting in a call)
	kRtE_LuaGetGlobal = 0xFFF10001u,   // args: u32 engine Lua thread id, str name. ret: value.
	kRtE_LuaCall = 0xFFF10002u,        // args: u32 engine Lua thread id, value callee (kLERef), u32 nargs, nargs x value,
	                                   // u32 nret. Runs through the engine's own ICvEngineScriptSystem1::CallFunction
	                                   // (so its Lua error accounting sees it). ret: u32 status (0 ok, 1 failed);
	                                   // ok: u32 n, n x value; failed: str message.
	kRtE_LuaRelease = 0xFFF10003u,     // args: u32 n, n x u32 eref id. ret: nothing.
	// issue 2504 (proxy_db.cpp, srv_remote_db.cpp, proxy_lua.cpp, srv_remote_lua.cpp):
	kRtE_DbOps = 0xFFF10004u,          // args: u32 n, n x bytes (vpdb::Op, proxy/include/vp_dbfp.h): writes the DLL made
	                                   // to its game database, applied in order on the engine's connection.
	                                   // ret: u32 n, n x u32 result (vpdb::Apply), f64 seconds the proxy spent
	                                   // applying them (added by the 2504 follow-up: batches).
	kRtE_DbFingerprint = 0xFFF10005u,  // args: str when (for the log). ret: bytes (vpdb::Fingerprint of the engine's
	                                   // database).
	kRtE_LuaRunChunk = 0xFFF10006u,    // args: u32 engine Lua thread id, u32 n, n x (str global name, u32 kind: 0 =
	                                   // value follows, 1 = the engine thread's registry), str chunk. Sets the globals
	                                   // on the engine thread (lua_setfield), then luaL_loadstring + lua_pcall of the
	                                   // chunk there. ret: u32 status (0 ok, 1 failed); ok: u32 n, n x value; failed:
	                                   // str message.
	kRtE_DbSnapshot = 0xFFF10007u,     // 2504 follow-up. args: str path (the server's run folder). The proxy writes the
	                                   // engine's database there (BinaryIO::Save). ret: u32 ok, f64 seconds.
	// ticket 4804 (speedup P2): one GameEvents raise in one crossing. The proxy makes the EXE's CreateArgs, the pushes,
	// the Call* and DestroyArgs on the thread that waits in the raise. args and ret: proxy/include/vp_luaraise.h.
	kRtE_LuaRaise = 0xFFF10008u
};
const int32_t kPlotBatchMax = 48;  // ticket 0951: the most plots one kRt_PlotBatch returns
const uint32_t kLuaSweepMax = 64;  // ticket 5242: the most values one kRt_LuaSweep runs (the values are 0..63)

// Ticket 5242: the values the proxy sweeps are the swept argument's values the script itself has passed to that
// function before (a set of 64 bits, lo = values 0..31, hi = 32..63), and a sweep starts only on a miss of the set's
// smallest value (the start of a loop over the yields): a caller that asks one value alone never makes the server run
// the others. Pure functions here, so proxy/tools/rt_tests/sweep_values_unit.cpp tests them alone.
// The bit of a value: true when v is an integer 0..63.
inline bool LuaSweepBit(double v, uint32_t& bit)
{
	if (!(v >= 0.0 && v < (double)kLuaSweepMax) || v != (double)(int)v) return false;
	bit = (uint32_t)(int)v;
	return true;
}
inline uint32_t LuaSweepCount(uint32_t lo, uint32_t hi)
{
	uint32_t n = 0;
	for (uint32_t x = lo; x; x &= x - 1) ++n;
	for (uint32_t x = hi; x; x &= x - 1) ++n;
	return n;
}
// A miss of `bit` starts a sweep: the set holds it and at least one more value, and it is the smallest.
inline bool LuaSweepTrigger(uint32_t lo, uint32_t hi, uint32_t bit)
{
	if (bit >= kLuaSweepMax || LuaSweepCount(lo, hi) < 2) return false;
	const uint32_t word = bit < 32 ? lo : hi, b = bit & 31u;
	if (!((word >> b) & 1u)) return false;
	if (bit < 32) return (lo & ((1u << b) - 1u)) == 0;
	return lo == 0 && (hi & ((1u << b) - 1u)) == 0;
}
// The set's values in ascending order into out (kLuaSweepMax places); returns how many.
inline uint32_t LuaSweepValues(uint32_t lo, uint32_t hi, double* out)
{
	uint32_t n = 0;
	for (uint32_t i = 0; i < kLuaSweepMax; ++i)
		if (((i < 32 ? lo : hi) >> (i & 31u)) & 1u) out[n++] = (double)i;
	return n;
}

// Ticket 5242 F2b: the proxy's lean cache of a swept function's answers (research/08-performance/yield-icons-scroll.md
// section 11). Keyed by (function id, the instance's token, a small key of the other arguments: LuaLeanSmall), one
// entry holds the replies (the exact kRt_LuaCall reply bytes, at most kLuaLeanReplyMax) of the swept argument's 64
// values read in one Lua epoch. A few entries per thread and function, no string key, no lock, no global map: the proxy
// keeps one LuaLeanSet per thread and swept function, and answers only while the Lua epoch is the entry's (checked by
// the caller). Pure functions here, so proxy/tools/rt_tests/sweep_values_unit.cpp tests them alone.
const uint32_t kLuaLeanWays = 4;
const uint32_t kLuaLeanReplyMax = 32;
struct LuaLeanEntry
{
	uint32_t used;  // 0 = empty
	uint32_t id, tok, skey;
	long epoch;     // the Lua epoch its replies were read in
	uint32_t lo, hi;  // the values held (bit = value, as LuaSweepBit)
	uint8_t len[kLuaSweepMax];
	uint8_t rep[kLuaSweepMax][kLuaLeanReplyMax];
};
struct LuaLeanSet
{
	LuaLeanEntry e[kLuaLeanWays];
	uint32_t next;  // the entry the next new key replaces (round robin)
};
// The small key: nargs in bits 0-3, then 2 bits for each argument i (1 = nil, 2 = false, 3 = true; 0 for the instance
// at 0 and the swept argument) at bit 4 + 2 * i. code(i) is the argument's code; false = not lean (nargs out of 2..14,
// or another argument that is not nil or a boolean).
inline bool LuaLeanSmall(uint32_t nargs, uint32_t sweptArg, const uint8_t* codes, uint32_t& skey)
{
	if (nargs < 2 || nargs > 14 || sweptArg == 0 || sweptArg >= nargs) return false;
	skey = nargs;
	for (uint32_t i = 1; i < nargs; ++i)
	{
		if (i == sweptArg) continue;
		if (codes[i] < 1 || codes[i] > 3) return false;
		skey |= (uint32_t)codes[i] << (4 + 2 * i);
	}
	return true;
}
inline LuaLeanEntry* LuaLeanFind(LuaLeanSet& s, uint32_t id, uint32_t tok, uint32_t skey)
{
	for (uint32_t w = 0; w < kLuaLeanWays; ++w)
	{
		LuaLeanEntry& e = s.e[w];
		if (e.used && e.tok == tok && e.skey == skey && e.id == id) return &e;
	}
	return 0;
}
// The reply of value `bit` held for the Lua epoch `now` (any epoch when anyEpoch: local_test=luastale), or 0.
inline const uint8_t* LuaLeanGet(const LuaLeanEntry* e, uint32_t bit, long now, bool anyEpoch, uint32_t& len)
{
	if (!e || bit >= kLuaSweepMax || (e->epoch != now && !anyEpoch)) return 0;
	if (!(((bit < 32 ? e->lo : e->hi) >> (bit & 31u)) & 1u)) return 0;
	len = e->len[bit];
	return e->rep[bit];
}
// The entry for the key, holding only replies of `epoch`: an entry of the key with another epoch is emptied; a new key
// takes the next entry in turn.
inline LuaLeanEntry& LuaLeanTake(LuaLeanSet& s, uint32_t id, uint32_t tok, uint32_t skey, long epoch)
{
	LuaLeanEntry* e = LuaLeanFind(s, id, tok, skey);
	if (!e)
	{
		e = &s.e[s.next % kLuaLeanWays];
		s.next = (s.next + 1) % kLuaLeanWays;
		e->used = 1;
		e->id = id;
		e->tok = tok;
		e->skey = skey;
		e->lo = e->hi = 0;
	}
	else if (e->epoch != epoch)
		e->lo = e->hi = 0;
	e->epoch = epoch;
	return *e;
}
// Keeps value bit's reply; false (nothing kept) when it is longer than kLuaLeanReplyMax or bit is out of range.
inline bool LuaLeanStore(LuaLeanEntry& e, uint32_t bit, const void* p, uint32_t len)
{
	if (bit >= kLuaSweepMax || len > kLuaLeanReplyMax) return false;
	const uint8_t* b = static_cast<const uint8_t*>(p);
	for (uint32_t i = 0; i < len; ++i) e.rep[bit][i] = b[i];
	e.len[bit] = (uint8_t)len;
	if (bit < 32) e.lo |= 1u << bit;
	else e.hi |= 1u << (bit - 32);
	return true;
}
const uint32_t kRtTypeProxyToServer = 0xFFF0u;
const uint32_t kRtTypeServerToProxy = 0xFFF1u;

// Issue 2700: what kRt_Canon makes (the DLL call the server makes with the game-core lock suppressed).
enum CanonCode
{
	kCanonGame = 1,        // ICvGameContext1::GetGame()           CvDllGame (locks in its constructor)
	kCanonPreGame = 2,     // ICvGameContext1::GetPreGame()        CvDllPreGame (stateless)
	kCanonMap = 3,         // ICvGameContext1::GetMap()            CvDllMap
	kCanonGameAsynch = 4,  // ICvGameContext1::GetGameAsynch()     CvDllGameAsynch
	kCanonTeam = 5,        // ICvGameContext1::GetTeam(index)      CvDllTeam
	kCanonPlayer = 6,      // ICvGame1::GetPlayer(index) on the canonical game; CvDllPlayer (locks)
	kCanonTerrainInfo = 7, // ICvGameContext1::GetTerrainInfo(index)
	kCanonFeatureInfo = 8, // ICvGameContext1::GetFeatureInfo(index)
	kCanonCount = 9
};
// Name of the shared lock-want memory: Local\VPProxyLock_<proxy pid>; three LONGs (ui, core, aux; aux unused).
const char* const kLockShmPrefix = "Local\\VPProxyLock_";

// ------------------------------------------------------------------------------------------ Lua value codec
// One value = u32 tag, then the tag's payload. Tables are copied by value (keys and values recursively, at most
// kLuaMaxDepth levels and kLuaMaxBytes per value; beyond that the value is sent as kLUnsupported and counted), except a
// library table of the DLL's registration, which the proxy sends as kLLib (ticket 5482).
enum LuaTag
{
	kLNil = 0,
	kLFalse = 1,
	kLTrue = 2,
	kLNumber = 3,      // f64
	kLString = 4,      // str (length-prefixed; may contain NUL bytes)
	kLTable = 5,       // u32 n pairs, then n x (key value, value value)
	kLCFunc = 6,       // u32 function id: a C function of the DLL without upvalues (server registry of pointers)
	kLSRef = 7,        // u32 ref id, u32 Lua type (LUA_T*): a server-side value kept in the registry of the
	                   // server Lua state of the channel it was made on (closures such as Player.Units' iterator,
	                   // userdata such as Fractal objects). Engine side: a function becomes a thunk closure, a
	                   // userdata a proxy userdata whose __index asks kRt_LuaIndex; both encode back as kLSRef.
	kLInstance = 8,    // str type name (LuaTypes key, e.g. "Unit"), u64 pointer of the DLL object in the server:
	                   // a DLL instance table {__instance = lightuserdata}. Engine side: an instance table whose
	                   // __instance is a lightuserdata token (proxy table token -> pointer), metatable LuaTypes[name].
	kLERef = 9,        // u32 ref id, u32 Lua type: an engine-side value kept in the engine registry (a Lua function
	                   // of the map script). Server side: a stub C closure that calls kRtE_LuaCall.
	kLUnsupported = 10, // str Lua type name of a value the codec cannot carry (decoded as nil, counted, logged once)
	kLLib = 11         // (ticket 5482) str global name: a library table the DLL's registration made (Map, Game, Players,
	                   // ...), sent by reference instead of by value (a colon call such as Map:IsWrapX() passes it as
	                   // argument 1). The proxy sends it for a table RegisterScriptLibraries recorded (proxy_libref.h);
	                   // the server pushes its scratch state's global of that name, an empty table (LOUD, counted) when
	                   // that is not a table (srv_lua_libref.h). The server does not send it in 5482's step.
};
const uint32_t kLuaMaxDepth = 16;
const uint32_t kLuaMaxBytes = 4u * 1024u * 1024u;

// ------------------------------------------------------------------------------------- stream parameters
// FDataStream& parameters of generated methods (direction by method name: Read*/read* = in, Write*/write* = out).
// A change to these conventions raises kWireProtocol (ticket 5283):
//   in:  args  u32 session id (from kRt_StreamOpen), u32 offset (bytes of the session already consumed)
//        ret   (after the return value and the other out-parameters) u32 bytes consumed by this call
//   out: args  u32 push token (ticket 5248; 0 = none): the proxy's token for the engine stream (vp_stream_push.h)
//        ret   (same place) bytes: what the DLL wrote and the server did not push, then u32 bytes pushed; the proxy
//              WriteIt()s the bytes into the engine's stream after the pushed pieces. A body above
//              StreamPush::kPushMin (64 KiB) is pushed before the RETURN, in pieces of at most StreamPush::kPushPiece
//              (248 KiB), each one served kRtE_StreamWrite, so the 32-bit EXE never holds the whole body (fork #59).
// The proxy opens one session per engine stream and position (a load reads Game, Map, 64 teams, 64 players and the
// supporting data from one stream: one transfer, decision D21 item 6) and reuses it while the stream's position equals
// the session's start plus what was consumed.

// ------------------------------------------------------------------------------------- remote statuses
// Channel::set_return_status values of a failed dispatch (the RETURN payload is then a UTF-8 message).
enum ReturnStatus
{
	kStatusBadHandle = 16,  // 0-3 are the transport's own (layout.h kRet*: 3 = protocol error); corrected 2026-11-10 (was 2..6)
	kStatusBadArguments = 17,
	kStatusUnknownMethod = 18,
	kStatusUnimplemented = 19,
	kStatusFailed = 20,
	// issue 9036 (bug 0102, MC decision 2026-11-12): the engine threw a C++ exception inside a served call (the proxy
	// caught it at OnCall, so its lock is released). The call did not complete in the EXE, so the session must end:
	// the server reports `exe_exception` and exits (code 6); the proxy then sees the server gone (on_server_death).
	kStatusEngineException = 21
};

// ------------------------------------------------------------------------- human-game runtime methods (issue 2503)
// server -> proxy, served by the proxy's generated EngDispatchGenerated through the hand-written VpHumanServe
// (proxy/src/proxy_hooks_human.cpp); type 0xFFF2 so the runtime's Lua channel (0xFFF1) is not involved.
// issue 2500 (live): server -> proxy read of a pull session's engine stream. args: u32 token, u32 n. ret: bytes
// (what the engine stream's ReadIt(n) gave). Outside the enum so appends there by other issues cannot collide.
// Ticket 5252: args may go on with u32 ahead (the server sends it only when > 0): the proxy reads n + ahead bytes with ONE
// ReadIt and returns them all (a save load's read-ahead, bounded by the save file's body; srv_save_readahead.h).
const uint32_t kRtE_StreamRead = 0xFFF10010u;
// Ticket 5269 (the load direction of 5248): the most one kRtE_StreamRead asks for, n + ahead together. Its answer (bytes:
// u32 length + data) then fits the channel's default data area (vpipc::ChannelConfig::dataBytes, 256 KiB), so the proxy's
// RETURN never spills into a buffer of its own and its read buffer is at most this size: the 32-bit EXE never holds a
// large DLL read whole. The server cuts a larger DLL read into pulls of at most this size, each one engine ReadIt (the
// engine stream gives the same bytes in order: its reads simply come in pieces); the proxy refuses n + ahead above it as
// bad arguments. The server's read-ahead block (SrvReadAhead::kBlockBytes, srv_save_readahead.h) is the same number
// (checked at compile time in srv_rt.cpp).
const uint32_t kStreamReadPiece = 240u * 1024u;
// ticket 5248 (fork #59): server -> proxy, one piece of a stream-out body the server pushes into the engine stream of a
// call in flight. args: u32 push token (the out parameter's, vp_stream_push.h), bytes (at most StreamPush::kPushPiece).
// ret: nothing. The proxy WriteIt()s the piece at once, in 4 KB pieces.
const uint32_t kRtE_StreamWrite = 0xFFF10011u;
// Ticket 5252: kRt_StreamOpenPull's flags. Bit 0: [Performance] SaveStreamReadAhead is 1 (the server may read ahead).
const uint32_t kStreamPullReadAhead = 1u;

const uint32_t kRtTypeServerToProxyHuman = 0xFFF2u;
enum RtHumanMethod
{
	// FIGameIniParser::GetKeyValue on the engine's parser of the ICvPreGame1::loadFromIni call in progress.
	// args: u32 parser token (the loadFromIni CALL carries it), u32 value type (kIniString, kIniInt, kIniUInt,
	//       kIniFloat), str group, str key, str description (null kept), the default (str with null kept | i32 | u32 |
	//       f32), b value pointer present.
	// ret:  b result of GetKeyValue, then the value when the pointer was present (str | i32 | u32 | f32).
	kRtH_IniGetKeyValue = 0xFFF20001u,
	// Ticket 0864 (fork issue #10): FIFileSystem::Exist of the EXE's own file system (its export GetFileSystemMgr),
	// asked by the server's SrvFileSystem::Exist inside a served call (the DLL's CvPreGame::canReadyLocalPlayer checks
	// the map script with it; the server's own file system cannot see the EXE's file catalog).
	// args: u32 form (kExistChar: str name, the char overload | kExistWide: wstr name, the wchar overload).
	// ret:  b the EXE's answer. A failed call (no export, bad arguments) makes the server check the disk itself.
	kRtH_FileExist = 0xFFF20002u
};
enum ExistNameForm
{
	kExistChar = 0,  // FIFileSystem::Exist(const char*)
	kExistWide = 1   // FIFileSystem::Exist(const wchar*)
};
enum IniValueType
{
	kIniString = 0,  // FString*
	kIniInt = 1,     // int*
	kIniUInt = 2,    // uint*
	kIniFloat = 3    // float*
};

}  // namespace vpw
