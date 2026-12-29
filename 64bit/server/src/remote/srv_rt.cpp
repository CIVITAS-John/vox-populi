// srv_rt.cpp - the SrvRt runtime (srv_rt.h) of the server's remote mode (epic 2300, task 2303): channel per service
// thread, outbound calls with their temporary registrations, the handle table of DLL objects, stream sessions,
// counters per method id (proxy-calls.tsv, proxy-calls-per-turn.tsv), loud stubs.
// Design: research/03-dll-engine-boundary/proxy-design.md 11.2-11.4, 11.6, 11.9. Wire values: proxy/include/vp_wire.h.
#include "srv_remote.h"
#include "srv_remote_feed.h"  // issue 3303: the renderer's feed takes its plot snapshot in LeaveUpdate
#include "srv_budget.h"       // ticket 4652: the turn budget (VP64_TURN_BUDGET=1; off: one bool test per hook)
#include "srv_save_readahead.h"    // ticket 5252: a save load's read-ahead
#include "srv_remote_savemods.h"   // ticket 5252: FindSaveBody (the bound)
#include "srv_mp_digest.h"         // ticket 5431: the turn digest at the turn change
#include "srv_mp_peers.h"          // ticket 6046: the peer check of the sync check (off: one test per hook)
#include "srv_lua_callee.h"        // ticket 5491: ArgsCopy, a served call's arguments without a heap block
#include "srv_options.h"            // ticket 5668: SrvLiveOptions (kRt_Options, the DLL's safe point)
#include "vp_ids.gen.h"
#include "server_hooks.gen.h"
#include "vp_stream_push.h"  // ticket 5248: push sessions of stream-out parameters
#include <FireWorks/FMemoryStream.h>
#include <psapi.h>   // ticket 5641: K32EnumProcessModules (the DLL's pregame, IsMultiplayerGame)
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <atomic>
#include <exception>
#include <map>
#include <memory>
#include <unordered_map>
#include <string>
#include <vector>

namespace
{
	vpipc::Endpoint* s_ep = NULL;
	__declspec(thread) int t_iChan = -1;
	__declspec(thread) int t_iUpdateDepth = 0;
	volatile long s_lUpdateRunning = 0;   // ticket 5440: one plain store each way per Update

	LARGE_INTEGER s_liFreq;
	double Now()
	{
		LARGE_INTEGER li;
		QueryPerformanceCounter(&li);
		return double(li.QuadPart) / double(s_liFreq.QuadPart);
	}

	// ---- counters ----
	struct Counter
	{
		uint64_t calls = 0, bytesIn = 0, bytesOut = 0;
		double sec = 0.0;
		void Add(const Counter& o) { calls += o.calls; bytesIn += o.bytesIn; bytesOut += o.bytesOut; sec += o.sec; }
	};
	CRITICAL_SECTION s_csCount;
	std::map<uint32_t, Counter> s_totals;	// method id -> totals
	std::map<uint32_t, Counter> s_snap;		// totals at the last per-turn flush
	int s_iLastTurn = -1;					// -1: everything up to the end of the first Update
	FILE* s_pPerTurn = NULL;
	long s_lFailedCalls = 0, s_lDecodeProblems = 0, s_lWrongThreadCalls = 0, s_lBadHandles = 0, s_lDispatchFails = 0,
	     s_lUnknownMethods = 0, s_lPosts = 0;

	// Served (engine -> DLL, runtime proxy -> server): "in"; made (DLL -> engine, runtime server -> proxy): "out".
	bool IsOutbound(uint32_t method)
	{
		const uint32_t type = method >> 16;
		if(type == vpw::kRtTypeServerToProxy)
			return true;
		if(type == vpw::kRtTypeProxyToServer)
			return false;
		return vpk_is_engine_iface(type);
	}
	std::string IfaceName(uint32_t method)
	{
		const uint32_t type = method >> 16;
		if(type == vpw::kRtTypeProxyToServer || type == vpw::kRtTypeServerToProxy)
			return "runtime";
		const char* sz = vpk_iface_name(type);
		return sz ? sz : "?";
	}
	std::string MethodKey(uint32_t method)
	{
		switch(method)
		{
		case vpw::kRt_Boot: return "kRt_Boot";
		case vpw::kRt_Shutdown: return "kRt_Shutdown";
		case vpw::kRt_Stats: return "kRt_Stats";
		case vpw::kRt_LuaRegister: return "kRt_LuaRegister";
		case vpw::kRt_LuaDescribeType: return "kRt_LuaDescribeType";
		case vpw::kRt_LuaCall: return "kRt_LuaCall";
		case vpw::kRt_LuaIndex: return "kRt_LuaIndex";
		case vpw::kRt_LuaRelease: return "kRt_LuaRelease";
		case vpw::kRt_StreamOpen: return "kRt_StreamOpen";
		case vpw::kRt_CoreLockYield: return "kRt_CoreLockYield";
		case vpw::kRt_StreamOpenPull: return "kRt_StreamOpenPull";
		case vpw::kRtE_StreamRead: return "kRtE_StreamRead";
		case vpw::kRtE_StreamWrite: return "kRtE_StreamWrite";
		case vpw::kRt_CoreLockResume: return "kRt_CoreLockResume";
		case vpw::kRt_Canon: return "kRt_Canon";
		case vpw::kRt_LockSync: return "kRt_LockSync";
		case vpw::kRt_PlotBatch: return "kRt_PlotBatch";
		case vpw::kRt_LuaSweep: return "kRt_LuaSweep";  // ticket 5242
		case vpw::kRt_LuaCallLean: return "kRt_LuaCallLean";  // ticket 5605
		case vpw::kRtE_DbOps: return "kRtE_DbOps";
		case vpw::kRtE_DbFingerprint: return "kRtE_DbFingerprint";
		case vpw::kRtE_LuaRunChunk: return "kRtE_LuaRunChunk";
		case vpw::kRtE_LuaGetGlobal: return "kRtE_LuaGetGlobal";
		case vpw::kRtE_LuaCall: return "kRtE_LuaCall";
		case vpw::kRtE_LuaRelease: return "kRtE_LuaRelease";
		case vpw::kRtE_LuaRaise: return "kRtE_LuaRaise";  // ticket 4804
		default: break;
		}
		const char* sz = vpk_method_key(method);
		return sz ? sz : "?";
	}
	Counter* s_pLuaCallTotals = NULL;	// ticket 5491: s_totals[kRt_LuaCall] (a map node: never erased, so it stays put)
	Counter* s_pLuaLeanTotals = NULL;	// ticket 5605: s_totals[kRt_LuaCallLean], the same way
	void Count(uint32_t method, uint32_t bytesIn, uint32_t bytesOut, double sec)
	{
		EnterCriticalSection(&s_csCount);
		// Ticket 5491: kRt_LuaCall (about 10 M calls a new map) skips the map's lookup after its first call; ticket 5605:
		// kRt_LuaCallLean as well.
		Counter& c = method == vpw::kRt_LuaCall ?
		                 *(s_pLuaCallTotals ? s_pLuaCallTotals : (s_pLuaCallTotals = &s_totals[method])) :
		             method == vpw::kRt_LuaCallLean ?
		                 *(s_pLuaLeanTotals ? s_pLuaLeanTotals : (s_pLuaLeanTotals = &s_totals[method])) :
		                 s_totals[method];
		++c.calls;
		c.bytesIn += bytesIn;
		c.bytesOut += bytesOut;
		c.sec += sec;
		LeaveCriticalSection(&s_csCount);
	}

	// Per-turn rows since the last flush: (turn, interface, direction, calls, bytes, seconds). Caller holds s_csCount.
	void FlushTurnRowsLocked(int iTurn)
	{
		if(!s_pPerTurn)
			return;
		std::map<std::pair<std::string, int>, Counter> rows;
		for(std::map<uint32_t, Counter>::const_iterator it = s_totals.begin(); it != s_totals.end(); ++it)
		{
			Counter d = it->second;
			std::map<uint32_t, Counter>::const_iterator s = s_snap.find(it->first);
			if(s != s_snap.end())
			{
				d.calls -= s->second.calls;
				d.bytesIn -= s->second.bytesIn;
				d.bytesOut -= s->second.bytesOut;
				d.sec -= s->second.sec;
			}
			if(d.calls)
				rows[std::make_pair(IfaceName(it->first), IsOutbound(it->first) ? 1 : 0)].Add(d);
		}
		for(std::map<std::pair<std::string, int>, Counter>::const_iterator it = rows.begin(); it != rows.end(); ++it)
			fprintf(s_pPerTurn, "%d\t%s\t%s\t%llu\t%llu\t%.6f\n", iTurn, it->first.first.c_str(),
			        it->first.second ? "dll->engine" : "engine->dll", (unsigned long long)it->second.calls,
			        (unsigned long long)(it->second.bytesIn + it->second.bytesOut), it->second.sec);
		fflush(s_pPerTurn);
		s_snap = s_totals;
	}

	// ---- loud stubs ----
	struct UnservedEntry
	{
		uint32_t method;
		long calls;
	};
	CRITICAL_SECTION s_csUnserved;
	std::map<std::string, UnservedEntry> s_unserved;

	// Logs the first few occurrences of a kind of problem, then every 1000th.
	bool ShouldLog(long n) { return n <= 20 || n % 1000 == 0; }

	// ---- handle table of DLL objects ----
	struct Slot
	{
		const void* p = NULL;
		uint32_t kind = 0;
		long refs = 0;		// persistent registrations (Register) not yet destroyed
		long temps = 0;		// open temporary registrations (RegisterTemp in calls still in progress)
		bool used = false;
	};
	SRWLOCK s_lockH = SRWLOCK_INIT;
	std::vector<Slot> s_slots(1);			// slot 0: never used (id 0 = null)
	std::vector<int32_t> s_free;
	std::unordered_map<const void*, int32_t> s_byPtr;
	long s_lKindConflicts = 0, s_lSlotsMax = 0;

	int32_t FindOrCreateLocked(const void* p, uint32_t kind)
	{
		std::unordered_map<const void*, int32_t>::iterator it = s_byPtr.find(p);
		if(it != s_byPtr.end())
		{
			Slot& s = s_slots[it->second];
			if(s.kind != kind && kind)
			{
				// The same pointer may arrive as ICvUnknown (ICvEnumerator::GetCurrent) and later with a more specific
				// kind from a QueryInterface: keep the most specific one.
				if(vpk_in_chain(kind, s.kind))
					s.kind = kind;
				else if(!vpk_in_chain(s.kind, kind))
				{
					const long n = ++s_lKindConflicts;
					if(ShouldLog(n))
						SrvLog("remote: handle %d (%p): kind %s, now registered as %s (unrelated kinds; the newer wins)",
						       it->second, p, vpk_iface_name(s.kind), vpk_iface_name(kind));
					s.kind = kind;
				}
			}
			return it->second;
		}
		int32_t id;
		if(!s_free.empty())
		{
			id = s_free.back();
			s_free.pop_back();
		}
		else
		{
			id = (int32_t)s_slots.size();
			s_slots.push_back(Slot());
		}
		Slot& s = s_slots[id];
		s.p = p;
		s.kind = kind;
		s.refs = 0;
		s.temps = 0;
		s.used = true;
		s_byPtr[p] = id;
		if((long)s_byPtr.size() > s_lSlotsMax)
			s_lSlotsMax = (long)s_byPtr.size();
		return id;
	}
	void ReleaseIfUnusedLocked(int32_t id)
	{
		Slot& s = s_slots[id];
		if(s.used && s.refs <= 0 && s.temps <= 0)
		{
			s_byPtr.erase(s.p);
			s = Slot();
			s_free.push_back(id);
		}
	}
	vpipc::Handle MakeHandle(int32_t id)
	{
		vpipc::Handle h;
		h.type = vpw::MakeType(s_slots[id].kind, false);
		h.id = id;
		return h;
	}

	// ---- outbound calls in progress on this thread (nested calls stack) ----
	struct Frame
	{
		uint32_t method;
		double t0;
		vpipc::Writer* w;
		bool reuseSaveBuffer;   // ticket 5641 (R3): the DLL's post-turn AutoSave with AutosaveBufferReuse on
		std::vector<int32_t> temps;
	};
	thread_local std::vector<Frame> t_frames;

	// ---- stream sessions (kRt_StreamOpen) ----
	// Issue 2500 (live): a pull session's stream fetches the bytes the DLL reads from the engine stream
	// (kRtE_StreamRead), keeping everything pulled so SetPosition inside it works. Ticket 5252: a session of a save load
	// (attached to its SrvReadAhead::Load) may get a block past the DLL's read, bounded by the save file's body; without
	// a load it pulls exactly as before.
	// Ticket 5269: a DLL read above vpw::kStreamReadPiece is pulled in pieces; the read-ahead's block is the same size.
	static_assert(SrvReadAhead::kBlockBytes == vpw::kStreamReadPiece,
	              "the read-ahead block (srv_save_readahead.h) and the pull piece (vp_wire.h) must be one size");
	uint32_t s_uLoadMaxRead = 0;    // the largest single DLL read of the load in progress (its thread only)
	uint64_t s_uLoadPieced = 0;     // DLL reads of that load above a piece (pulled in pieces)
	long s_lPiecedReads = 0;        // DLL reads above a piece outside any load (pulled in pieces)
	void NotePiecedRead(unsigned int n, bool bLoad)
	{
		if(bLoad)
		{
			++s_uLoadPieced;
			return;
		}
		const long c = InterlockedIncrement(&s_lPiecedReads);
		if(ShouldLog(c))
			SrvLog("remote: pull session: a %u-byte DLL read pulled in pieces of at most %u bytes (ticket 5269; %ld so far)", n,
			       vpw::kStreamReadPiece, c);
	}
	class PullStream : public FMemoryStream
	{
	public:
		PullStream(uint32_t token, bool hasPos, uint32_t key, uint32_t abs, uint32_t flags)
		    : m_token(token), m_hasPos(hasPos), m_key(key), m_abs(abs), m_flags(flags)
		{
			FMemoryStream::Init(0, NULL, false);
		}
		unsigned int ReadIt(unsigned int byteCount, void* buffer) override
		{
			NoteRead(byteCount);
			Ensure(byteCount);
			return FMemoryStream::ReadIt(byteCount, buffer);
		}
		void Skip(unsigned int delta) override
		{
			if(!m_seeking)
				NoteRead(delta);
			Ensure(delta);
			FMemoryStream::Skip(delta);
		}
		// Ticket 5269 (2026-12-06, live FIX0): FireWorks' SetPosition moves through the virtual Skip (a seek to the end
		// of a 12,787,880-byte session showed as a "DLL read" of that size), so a seek is not counted as a read
		void SetPosition(unsigned int position) override
		{
			const bool was = m_seeking;
			m_seeking = true;
			FMemoryStream::SetPosition(position);
			m_seeking = was;
		}
		bool AtEnd() const override { return false; }
		unsigned int GetSizeLeft() const override { return 0x7FFFFFFFu; }
		uint64_t Pulls() const { return m_pulls; }
		// ticket 5245: every byte pulled so far (ticket 5252: of a load's session, after each call what it consumed)
		const std::string& Bytes() const { return m_buf; }
		// Ticket 5252: the proxy named the engine stream (key) and the session's absolute start (abs); flags bit 0: the
		// options key [Performance] SaveStreamReadAhead
		bool HasPos() const { return m_hasPos; }
		uint32_t Key() const { return m_key; }
		uint32_t Abs() const { return m_abs; }
		bool ReadAheadAllowed() const { return (m_flags & vpw::kStreamPullReadAhead) != 0; }
		void Attach(const std::shared_ptr<SrvReadAhead::Load>& load) { m_load = load; }
		const std::shared_ptr<SrvReadAhead::Load>& AttachedLoad() const { return m_load; }
		// Ticket 5252: the end of a served call that read this session: bytes a block brought past its position go to
		// the load's carry for the next session
		void AtCallEnd()
		{
			if(!m_load)
				return;
			const unsigned int pos = GetPosition();
			m_load->SessionEnd(m_abs, m_buf, pos);
			FMemoryStream::Init((int)m_buf.size(), m_buf.empty() ? NULL : m_buf.data(), false);
			SetPosition(pos);  // ticket 5269: the seek is not a DLL read
		}

	private:
		// Ticket 5269: the largest single DLL read of a save load (reported in the load's report line; the load's sessions
		// are read only on the load's thread)
		void NoteRead(unsigned int n)
		{
			if(m_load && n > s_uLoadMaxRead)
				s_uLoadMaxRead = n;
		}
		// One kRtE_StreamRead: want bytes and up to ahead more (ticket 5252; the field is sent only when ahead > 0, so
		// an exact pull crosses as before)
		void Pull(uint32_t want, uint32_t ahead, std::string& out)
		{
			vpipc::Channel& ch = SrvRt::Chan();
			vpipc::Writer& w = SrvRt::Begin(ch, vpw::kRtE_StreamRead);
			w.u32(m_token);
			w.u32(want);
			if(ahead)
				w.u32(ahead);
			vpipc::Reader r;
			if(SrvRt::End(ch, vpw::kRtE_StreamRead, r))
			{
				uint32_t got = 0;
				const uint8_t* p = r.bytes(&got);
				if(p && got)
					out.append(reinterpret_cast<const char*>(p), got);
			}
			++m_pulls;
		}
		// Ticket 5269: a DLL read above vpw::kStreamReadPiece is fetched in pulls of at most a piece (the load's Fill cuts
		// it the same way), so the proxy in the 32-bit EXE never holds more than a piece of it; the DLL still gets the
		// whole read from m_buf in one ReadIt.
		void Ensure(unsigned int n)
		{
			const unsigned int pos = GetPosition();
			if((uint64_t)pos + n <= m_buf.size())
				return;
			if(n > vpw::kStreamReadPiece)
				NotePiecedRead(n, m_load != nullptr);
			if(m_load)
				m_load->Fill(m_abs, m_buf, (size_t)pos + n,
				             [this](uint32_t want, uint32_t ahead, std::string& out) { Pull(want, ahead, out); });
			else
			{
				const size_t needEnd = (size_t)pos + n;
				while(m_buf.size() < needEnd)
				{
					const size_t at = m_buf.size();
					const uint32_t want = (uint32_t)std::min<size_t>(needEnd - at, vpw::kStreamReadPiece);
					Pull(want, 0, m_buf);
					if(m_buf.size() - at < want)
						break;  // the engine gave fewer bytes (a failed call): the stream reads what it has, as before
				}
			}
			FMemoryStream::Init((int)m_buf.size(), m_buf.data(), false);
			SetPosition(pos);  // ticket 5269: the seek is not a DLL read
		}
		uint32_t m_token;
		bool m_hasPos;
		uint32_t m_key, m_abs, m_flags;
		std::shared_ptr<SrvReadAhead::Load> m_load;
		std::string m_buf;
		uint64_t m_pulls = 0;
		bool m_seeking = false;  // ticket 5269: inside SetPosition (its Skip is not a DLL read)
	};

	struct Session
	{
		std::string bytes;
		FMemoryStream stream;
		PullStream* pull = NULL;
		~Session() { delete pull; }
	};
	CRITICAL_SECTION s_csStreams;
	std::map<uint32_t, Session*> s_sessions;
	uint32_t s_uNextSession = 1;
	const size_t kKeepSessions = 4;		// a load reads one session; older ones are freed
	// Ticket 5245: the pull sessions of the newest save load (MarkLoadStream: the session ICvGame1::Read reads, the
	// body's start). A freed session of that load leaves its byte count, and the load's first session its first bytes.
	uint32_t s_uLoadSession = 0;		// 0: no load marked
	std::string s_strLoadPrefix;		// the first kLoadPrefix bytes of the load's first session, once it is freed
	uint64_t s_uLoadFreedBytes = 0;		// bytes of the load's pull sessions freed since the mark
	const size_t kLoadPrefix = 65536;

	// Frees the oldest sessions beyond kKeepSessions (under s_csStreams)
	void TrimSessionsLocked()
	{
		while(s_sessions.size() > kKeepSessions)
		{
			const uint32_t id = s_sessions.begin()->first;
			const Session* old = s_sessions.begin()->second;
			if(s_uLoadSession && id >= s_uLoadSession && old->pull)
			{
				s_uLoadFreedBytes += old->pull->Bytes().size();
				if(id == s_uLoadSession)
					s_strLoadPrefix.assign(old->pull->Bytes(), 0, kLoadPrefix);
			}
			delete s_sessions.begin()->second;
			s_sessions.erase(s_sessions.begin());
		}
	}
	struct StreamUse
	{
		FDataStream* s;
		uint32_t start;
		PullStream* pull;   // ticket 5252: the pull session behind s (NULL for a session over a copy)
	};
	thread_local std::vector<StreamUse> t_streamIn;
	// Ticket 5641 (R3, adapted from OberjarlMagnus's "VP64 Multithreaded AI" v0.1.0-beta, runtime/64bit/server/src/remote/
	// srv_rt.cpp: StreamOutBuffer, the kept buffer and its take/keep): a memory stream whose bytes are read in place.
	class StreamOutBuffer : public FMemoryStream
	{
	public:
		const char* Bytes() const { return m_pStart; }
		size_t Capacity() const { return m_pStart ? (size_t)(m_pEndOfBuffer - m_pStart) : 0; }
	};
	// Ticket 5248: the memory stream of an out parameter and the proxy's push token for its engine stream (0 = none).
	// Ticket 5641: kept = the stream is the post-turn autosave's kept buffer (given back by StreamOutRet).
	struct StreamOutUse
	{
		FMemoryStream* s;
		uint32_t token;
		bool kept;
	};
	thread_local std::vector<StreamOutUse> t_streamOut;

	// Ticket 5641 (R3, [Performance] AutosaveBufferReuse, ticket 5645, off by default; the environment variable
	// VP64_AUTOSAVE_BUFFER_REUSE of a test wins: 1 or on, anything else off; read once): the save Writes the EXE serves inside the DLL's
	// post-turn AutoSave(false, true) (Game, Map, 64 teams, 64 players, supporting data) write into one memory buffer that
	// is kept between them and between autosaves (at most kSaveBufferMax), and StreamOutRet sends its bytes in place
	// instead of copying them into a string first. The bytes sent are the same; only the server's allocations change.
	// Multiplayer (network or hot seat) always runs stock.
	const size_t kSaveBufferMax = 64u * 1024u * 1024u;
	SRWLOCK s_saveBufferLock = SRWLOCK_INIT;
	StreamOutBuffer* s_pSaveBuffer = NULL;   // the kept buffer (owned), NULL while lent out or before the first save
	std::atomic<long long> s_saveReuse{0}, s_saveFresh{0}, s_saveDropped{0}, s_saveBytes{0}, s_saveAutosaves{0},
	    s_saveMultiplayer{0};
	bool SaveBufferReuseKey()
	{
		static const bool s_on = []() {
			char v[16];
			const DWORD n = GetEnvironmentVariableA("VP64_AUTOSAVE_BUFFER_REUSE", v, sizeof(v));
			const bool on = n > 0 ? n < sizeof(v) && (!strcmp(v, "1") || !_stricmp(v, "on"))
			                      : SrvOptions().AutosaveBufferReuse() != 0;
			if(on)
				SrvLog("remote: autosave buffer reuse ([Performance] AutosaveBufferReuse or VP64_AUTOSAVE_BUFFER_REUSE, ticket 5641 R3): on; the post-turn "
				       "autosave's save Writes share one kept buffer of at most %zu MB, multiplayer stock",
				       kSaveBufferMax >> 20);
			return on;
		}();
		return s_on;
	}
	// The DLL's pregame (CvPreGame) says network or hot seat; false when it cannot be asked (then: stock).
	bool IsMultiplayerGame(bool& known)
	{
		typedef ICvGameContext1* (*GetContextFn)();
		static GetContextFn s_fn = NULL;
		known = false;
		if(!s_fn)
		{
			HMODULE mods[512];
			DWORD need = 0;
			if(!K32EnumProcessModules(GetCurrentProcess(), mods, sizeof(mods), &need))
				return false;
			const DWORD n = (need / sizeof(HMODULE)) < 512 ? need / sizeof(HMODULE) : 512;
			for(DWORD i = 0; i < n && !s_fn; ++i)
				if(FARPROC f = GetProcAddress(mods[i], "DllGetGameContext"))
					s_fn = reinterpret_cast<GetContextFn>(f);
			if(!s_fn)
				return false;
		}
		ICvGameContext1* ctx = s_fn();
		ICvPreGame1* pg = ctx ? ctx->GetPreGame() : NULL;
		if(!pg)
			return false;
		// only a single-player game reuses (review 5641 (8): hot seat, network and play by e-mail all run stock)
		const bool mp = pg->gameType() != GAME_SINGLE_PLAYER || pg->isNetworkMultiplayerGame() || pg->isHotSeatGame();
		pg->Destroy();
		known = true;
		return mp;
	}
	StreamOutBuffer* TakeSaveBuffer()
	{
		AcquireSRWLockExclusive(&s_saveBufferLock);
		StreamOutBuffer* b = s_pSaveBuffer;
		s_pSaveBuffer = NULL;
		ReleaseSRWLockExclusive(&s_saveBufferLock);
		if(b)
			++s_saveReuse;
		else
			++s_saveFresh;
		return b ? b : new StreamOutBuffer();
	}
	void KeepSaveBuffer(StreamOutBuffer* b)
	{
		if(!b->Capacity() || b->Capacity() > kSaveBufferMax)
		{
			++s_saveDropped;
			delete b;
			return;
		}
		b->Truncate();   // the FireWorks stub (fw_datastream.cpp): end and cursor to the start, the allocation kept
		AcquireSRWLockExclusive(&s_saveBufferLock);
		if(!s_pSaveBuffer)
		{
			s_pSaveBuffer = b;
			b = NULL;
		}
		ReleaseSRWLockExclusive(&s_saveBufferLock);
		delete b;   // another one is already kept (never seen: one autosave at a time)
	}
	long s_lPushes = 0, s_lPushFails = 0;
	long s_lStreamProblems = 0;

	// Ticket 5252: the save load in progress (opened by ServerHook_ICvGame2_Read before the save-variant check reads,
	// closed after ICvGame1::ReadSupportingClassData, by the next load or at the server's end): the pull sessions that
	// continue it read ahead (srv_save_readahead.h). One line per load in the report.
	std::shared_ptr<SrvReadAhead::Load> s_load;   // under s_csStreams
	std::atomic<bool> s_bLoadOpen{false};          // a cheap test for OnCall
	DWORD s_dwLoadThread = 0;                      // the thread that reads the load (its sessions are read only there)

	// The save whose body begins with the load's first bytes, inflated whole (the search thread; read-only)
	SrvReadAhead::Found FindForReadAhead(const std::string& prefix)
	{
		SrvReadAhead::Found f;
		f.ok = SrvSaveMods::FindSaveBody(prefix, f.file, f.body, f.why);
		return f;
	}
	// VP_SERVER_TEST_READAHEAD_SYNC=1 (hutest's read-ahead scenarios): the search runs inline, so the counts repeat
	bool ReadAheadSync()
	{
		char sz[8] = "";
		return GetEnvironmentVariableA("VP_SERVER_TEST_READAHEAD_SYNC", sz, sizeof(sz)) && sz[0] == '1';
	}
	// TEST ONLY (MC-B #31627): server.cfg test_save_read_ahead=1 allows the read-ahead whatever the proxy's flag says
	// (until the options key [Performance] SaveStreamReadAhead lands the proxy sends it 0; a test sets the line through
	// vpproxy.ini's server_cfg_extra). Read once; one LOUD line when set.
	bool ReadAheadTestSwitch()
	{
		static const bool s_b = SrvCfgStr("test_save_read_ahead", "0") == "1";
		static bool s_bLogged = false;
		if(s_b && !s_bLogged)
		{
			s_bLogged = true;
			SrvLog("remote: LOUD: TEST ONLY: test_save_read_ahead=1: save loads read ahead whatever the proxy's flag (ticket 5252)");
		}
		return s_b;
	}

	// Closes the load in progress (under nothing): its line into the report. The load's counters change only on the
	// thread that reads it; from another thread (a report written while it reads) only a note.
	void CloseLoad(const char* szWhen)
	{
		std::shared_ptr<SrvReadAhead::Load> l;
		EnterCriticalSection(&s_csStreams);
		l.swap(s_load);
		const DWORD dwThread = s_dwLoadThread;
		s_bLoadOpen.store(false, std::memory_order_relaxed);
		LeaveCriticalSection(&s_csStreams);
		if(!l)
			return;
		if(dwThread == GetCurrentThreadId())
		{
			SrvRemote::Report("%s (%s)", l->Summary().c_str(), szWhen);
			// ticket 5269: how large the DLL's reads of this load were (above a piece they were pulled in pieces)
			SrvRemote::Report("save stream reads: largest DLL read %u bytes; %llu reads above %u bytes pulled in pieces (ticket 5269)",
			                  s_uLoadMaxRead, (unsigned long long)s_uLoadPieced, vpw::kStreamReadPiece);
		}
		else
			SrvRemote::Report("save stream: a load was being read on another thread (%s; ticket 5252)", szWhen);
	}
}

// =====================================================================================================================
// SrvRemote: setup and the call handler

namespace SrvRemote
{
void Init(vpipc::Endpoint* pEp)
{
	s_ep = pEp;
	QueryPerformanceFrequency(&s_liFreq);
	InitializeCriticalSection(&s_csCount);
	InitializeCriticalSection(&s_csUnserved);
	InitializeCriticalSection(&s_csStreams);
	s_pPerTurn = _fsopen("proxy-calls-per-turn.tsv", "w", _SH_DENYWR);
	if(s_pPerTurn)
	{
		fprintf(s_pPerTurn, "turn\tinterface\tdirection\tcalls\tbytes\tseconds\n");
		fflush(s_pPerTurn);
	}
}

void BindThread(uint32_t uChannel)
{
	t_iChan = (int)uChannel;
	s_ep->bind_current_thread(uChannel);
}
int ThreadChannel() { return t_iChan; }
vpipc::Endpoint* Ep() { return s_ep; }
bool InUpdate() { return t_iUpdateDepth > 0; }
bool UpdateRunning() { return s_lUpdateRunning != 0; }

// Ticket 0422: the methods this thread is serving (OnCall nests: engine -> DLL -> engine -> DLL), for the dll-fatal report.
namespace
{
	const int kServedMax = 16;
	__declspec(thread) uint32_t t_served[kServedMax];
	__declspec(thread) int t_nServed = 0;
	__declspec(thread) int t_nSaveAt = 0;   // ticket 5792: the depth of the served save Write (SaveWriteBegins), 0 none
	struct ServedStackScope
	{
		explicit ServedStackScope(uint32_t method)
		{
			if(t_nServed < kServedMax)
				t_served[t_nServed] = method;
			++t_nServed;
		}
		~ServedStackScope()
		{
			if(t_nSaveAt && t_nSaveAt == t_nServed)   // the Write returned or threw
			{
				t_nSaveAt = 0;
				vpwn::SetSaving(WaitNoteSlot(), false);
			}
			--t_nServed;
		}
	};
}  // namespace

std::string ServedCallsText()
{
	std::string s;
	const int n = t_nServed < kServedMax ? t_nServed : kServedMax;
	for(int i = 0; i < n; ++i)
	{
		if(i)
			s += " > ";
		s += IfaceName(t_served[i]) + "::" + MethodKey(t_served[i]);
	}
	if(t_nServed > kServedMax)
		s += " > (more)";
	return s;
}

bool HandleRt(uint32_t method, vpipc::Reader& args, vpipc::Writer& ret, vpipc::Channel& ch);	// srv_remote_main.cpp

namespace
{
// Ticket 5134: a served save read (any interface's Read(FDataStream &): the game, map, players, teams, deals, ...).
bool IsSaveRead(uint32_t method)
{
	if((method >> 16) == vpw::kRtTypeProxyToServer || IsOutbound(method))
		return false;
	const char* sz = vpk_method_key(method);  // "ICvGame1::Read(FDataStream &)": the interface is part of the key
	return sz && strstr(sz, "::Read(FDataStream") != NULL;
}

// Ticket 5134 (K51): the DLL's read of a save threw a C++ exception (its FDataStream raises std::runtime_error on a bad
// string length or a read past the end: a save read out of step, most often made with other mods than the active ones).
// Before 5134 it escaped the service thread: VP's crash filter ended the server with 0xE06D7363, no server-fatal record
// was written and the player's report said only server-death / PeerDied. Now the server ends on purpose (exit 2, a
// server-exception record; srv_remote_savemods.cpp turns it into save-mod-mismatch when the DLL had reported a game data
// hash mismatch for this load). Only for a save read: any other served call's exception goes on as before.
__declspec(noreturn) void SaveReadThrew(uint32_t method, const char* szWhat)
{
	const std::string served = ServedCallsText();
	std::string why = "save-read: the DLL threw a C++ exception while reading the save in " + MethodKey(method) + " (" + (szWhat && *szWhat ? szWhat : "an exception of no std type") +
	                  "); served calls: " + served + " (ticket 5134)";
	SrvLog("remote: LOUD: %s", why.c_str());
	ReportAndExit(2, why.c_str());
}
}  // namespace

void OnCall(void*, vpipc::Channel& ch, uint32_t method, vpipc::Reader& args, vpipc::Writer& ret)
{
	// Ticket 4652: the served frame of the turn budget, first and last thing of the call (also on unwinding).
	struct BudgetServed
	{
		bool on;
		~BudgetServed()
		{
			if(on)
				SrvBudget::ServedLeave();
		}
	} budgetServed = {SrvBudget::On()};
	if(budgetServed.on)
		SrvBudget::ServedEnter(method);
	const double t0 = Now();
	const uint32_t uIn = args.remaining();
	// The CALL payload lives in the channel's data area, which the next nested call on this channel overwrites;
	// a handler that calls back (a DLL call inside an engine call, Lua) must still read its arguments, and
	// const char* arguments decoded by pointer must stay valid during the call: work on a private copy
	// (2026-11-10, integration: CreateLuaThread's name was overwritten by the nested RegisterScriptLibraries).
	// Ticket 5491 (srv_lua_callee.h ArgsCopy): up to 256 bytes (every kRt_LuaCall of a plot read: a few dozen) the copy
	// is on this frame's stack, larger ones on the heap as before: no allocation for most calls.
	const SrvLuaCallee::ArgsCopy argsCopy(args.cursor(), uIn);
	args.reset(argsCopy.data(), argsCopy.size());
	// Issue 2700: the explicit game-core lock depth of this thread follows the proxy's want word (local lock wrappers
	// of the calling EXE thread) before anything of the call runs; kRt_LockSync carries nothing else.
	SrvRemote::LockSync(ch.index());
	const ServedStackScope servedStack(method);  // ticket 0422: the dll-fatal report names the calls being served
	SrvRemote::ServedEnter();  // D30 condition 4: DLL code runs only inside a served call
	struct ServedScope
	{
		bool bGen;
		~ServedScope()
		{
			SrvRemote::GenChangeLeave(bGen);
			SrvRemote::ServedLeave();
		}
	} servedScope = {SrvRemote::GenChangeEnter(method)};  // issue 2801: no canonical object while the DLL rebuilds
	bool bKnown = false;
	try
	{
		if(method == vpw::kRt_LuaCallLean)  // ticket 5605: before HandleRt's switch (srv_remote_lua.cpp)
			bKnown = HandleLuaCallLean(args, ret, ch);
		else if((method >> 16) == vpw::kRtTypeProxyToServer)
			bKnown = HandleRt(method, args, ret, ch) || HandleLuaRt(method, args, ret, ch);
		else if(SrvMpPeers::OnEngineCall(method, args))
			bKnown = true;  // ticket 6046: another server's announcement; the DLL does not get it (a void method)
		else
			bKnown = DispatchGenerated(method, args, ret, ch);
	}
	catch(const std::exception& e)
	{
		if(!IsSaveRead(method))
			throw;  // as before 5134: the process's filters decide
		SaveReadThrew(method, e.what());
	}
	catch(...)
	{
		if(!IsSaveRead(method))
			throw;
		SaveReadThrew(method, NULL);
	}
	// Ticket 5252: the EXE's last read of a save body is ICvGame1::ReadSupportingClassData: the load's read-ahead ends
	// (a load is open only between ICvGame1::Read and that call: one relaxed load per served call otherwise)
	if(s_bLoadOpen.load(std::memory_order_relaxed) && (method >> 16) != vpw::kRtTypeProxyToServer && !IsOutbound(method))
	{
		const char* sz = vpk_method_key(method);
		if(sz && strstr(sz, "::ReadSupportingClassData(FDataStream"))
			EndLoadReadAhead("after ICvGame1::ReadSupportingClassData");
	}
	if(!bKnown)
	{
		const long n = InterlockedIncrement(&s_lUnknownMethods);
		if(ShouldLog(n))
			SrvLog("remote: unknown method 0x%08x on channel %u", method, ch.index());
		ch.set_return_status(vpw::kStatusUnknownMethod);
		char sz[64];
		sprintf_s(sz, "unknown method 0x%08x", method);
		ret.str(sz);
	}
	Count(method, uIn, ret.size(), Now() - t0);
}

void OnPost(void*, vpipc::Channel& ch, uint32_t method, vpipc::Reader& args)
{
	// Issue 0178: the proxy's Lua bridge posts UI records (kRt_UiRecord) on the ui channel. A post handler makes no call
	// and touches no DLL object: the record only goes into the renderer's feed (rule R1).
	if(method == vpw::kRt_UiRecord)
	{
		UiRecord(args, ch.index());
		return;
	}
	// Ticket 5668: a revision of the options in force (vp_wire.h kRt_Options): only stored; the DLL's thread takes it in
	// EnterUpdate, the render thread at its next frame (srv_options.h SrvLiveOptions)
	if(method == vpw::kRt_Options)
	{
		uint32_t n = 0;
		const uint8_t* p = args.bytes(&n);
		SrvLiveOptions::OnMessage(args.ok() ? p : NULL, args.ok() ? n : 0, "the proxy");
		return;
	}
	// Epic 2300 sends no other posts (every call is synchronous, proxy-design 11).
	const long n = InterlockedIncrement(&s_lPosts);
	if(ShouldLog(n))
		SrvLog("remote: unexpected post 0x%08x on channel %u (ignored)", method, ch.index());
}

uint32_t StreamOpenPull(uint32_t token, bool hasPos, uint32_t key, uint32_t abs, uint32_t flags)
{
	Session* s = new Session();
	s->pull = new PullStream(token, hasPos, key, abs, flags);
	EnterCriticalSection(&s_csStreams);
	const uint32_t id = s_uNextSession++;
	s_sessions[id] = s;
	TrimSessionsLocked();
	// Ticket 5252: the next session of the load in progress (the same engine stream, exactly where the load's sessions
	// stopped) continues its read-ahead
	const bool attached = hasPos && s_load && s_load->Contiguous(key, abs);
	if(attached)
		s->pull->Attach(s_load);
	LeaveCriticalSection(&s_csStreams);
	SrvLog("remote: stream session %u: pull session over proxy stream token %u (engine stream of unknown size)%s", id,
	       token, attached ? ", continues the save load" : "");
	return id;
}

// Ticket 5252: opens the read-ahead of a save load on the pull session the server's ICvGame1::Read hook reads (before the
// save-variant check's own reads); the load before it, if still open, is closed first.
void BeginLoadReadAhead(FDataStream& s)
{
	PullStream* pull = NULL;
	EnterCriticalSection(&s_csStreams);
	for(std::map<uint32_t, Session*>::iterator it = s_sessions.begin(); it != s_sessions.end(); ++it)
		if(it->second->pull == &s)
			pull = it->second->pull;
	LeaveCriticalSection(&s_csStreams);
	CloseLoad("a new load began before this one's end was seen");
	if(!pull || !pull->HasPos())
		return;  // a session over a copy (known size), or a proxy without the 5252 fields: as before
	std::shared_ptr<SrvReadAhead::Load> l =
	    std::make_shared<SrvReadAhead::Load>(pull->Key(), pull->Abs(), pull->ReadAheadAllowed() || ReadAheadTestSwitch(), &FindForReadAhead,
	                                         ReadAheadSync(), pull->Bytes());
	pull->Attach(l);
	s_uLoadMaxRead = 0;  // ticket 5269
	s_uLoadPieced = 0;
	EnterCriticalSection(&s_csStreams);
	s_load = l;
	s_dwLoadThread = GetCurrentThreadId();
	s_bLoadOpen.store(true, std::memory_order_relaxed);
	LeaveCriticalSection(&s_csStreams);
}

// Ticket 5252: the load in progress ends after the served call that read the supporting classes (the EXE's last read of
// the body), or at the server's end
void EndLoadReadAhead(const char* szWhen) { CloseLoad(szWhen); }

uint32_t StreamOpen(const uint8_t* p, uint32_t n)
{
	Session* s = new Session();
	s->bytes.assign(reinterpret_cast<const char*>(p), n);
	s->stream.Init((int)n, s->bytes.data(), false);
	EnterCriticalSection(&s_csStreams);
	const uint32_t id = s_uNextSession++;
	s_sessions[id] = s;
	TrimSessionsLocked();
	LeaveCriticalSection(&s_csStreams);
	return id;
}

std::string StatsTable()
{
	std::string out = "method\tkey\tdirection\tcalls\tbytes_in\tbytes_out\tseconds\n";
	EnterCriticalSection(&s_csCount);
	for(std::map<uint32_t, Counter>::const_iterator it = s_totals.begin(); it != s_totals.end(); ++it)
	{
		char sz[256];
		sprintf_s(sz, "0x%08x\t", it->first);
		out += sz;
		out += MethodKey(it->first);
		sprintf_s(sz, "\t%s\t%llu\t%llu\t%llu\t%.6f\n", IsOutbound(it->first) ? "dll->engine" : "engine->dll",
		          (unsigned long long)it->second.calls, (unsigned long long)it->second.bytesIn,
		          (unsigned long long)it->second.bytesOut, it->second.sec);
		out += sz;
	}
	LeaveCriticalSection(&s_csCount);
	return out;
}

void WriteCallTables()
{
	const std::string t = StatsTable();
	FILE* f = NULL;
	if(!fopen_s(&f, "proxy-calls.tsv", "w") && f)
	{
		fwrite(t.data(), 1, t.size(), f);
		fclose(f);
	}
	EnterCriticalSection(&s_csCount);
	FlushTurnRowsLocked(s_iLastTurn);
	if(s_pPerTurn)
		fclose(s_pPerTurn);
	s_pPerTurn = NULL;
	LeaveCriticalSection(&s_csCount);
}

long UnservedCount()
{
	EnterCriticalSection(&s_csUnserved);
	const long n = (long)s_unserved.size();
	LeaveCriticalSection(&s_csUnserved);
	return n;
}

void ReportCounts(FILE* f)
{
	AcquireSRWLockShared(&s_lockH);
	const size_t nLive = s_byPtr.size();
	ReleaseSRWLockShared(&s_lockH);
	fprintf(f, "runtime: failed outbound calls %ld, decode problems %ld, calls from non-service threads %ld, bad handles "
	           "%ld, failed dispatches %ld, unknown methods %ld, posts %ld, stream problems %ld\n",
	        s_lFailedCalls, s_lDecodeProblems, s_lWrongThreadCalls, s_lBadHandles, s_lDispatchFails, s_lUnknownMethods,
	        s_lPosts, s_lStreamProblems);
	fprintf(f, "handle table: %zu live DLL objects at the end, %ld at most, %ld kind conflicts\n", nLive, s_lSlotsMax,
	        s_lKindConflicts);
	EnterCriticalSection(&s_csUnserved);
	fprintf(f, "\nmethods without a remote treatment that were called (generated loud defaults; %zu methods):\n",
	        s_unserved.size());
	for(std::map<std::string, UnservedEntry>::const_iterator it = s_unserved.begin(); it != s_unserved.end(); ++it)
		fprintf(f, "unserved\t%s\t%ld\n", it->first.c_str(), it->second.calls);
	LeaveCriticalSection(&s_csUnserved);
}
}  // namespace SrvRemote

// =====================================================================================================================
// SrvRt (srv_rt.h)

namespace SrvRt
{
vpipc::Channel& Chan()
{
	if(t_iChan < 0)
	{
		const long n = InterlockedIncrement(&s_lWrongThreadCalls);
		if(ShouldLog(n))
			SrvLog("remote: LOUD: a DLL -> engine call from thread %lu, which serves no channel: sent on ui",
			       GetCurrentThreadId());
		return s_ep->channel(vpipc::kChannelUi);
	}
	return s_ep->channel((uint32_t)t_iChan);
}

vpipc::Writer& Begin(vpipc::Channel& ch, uint32_t method)
{
	SrvRemote::NoteEngineCall();  // D30 conditions 2 and 4
	Frame f;
	f.method = method;
	f.t0 = Now();
	f.w = NULL;
	f.reuseSaveBuffer = false;
	t_frames.push_back(f);
	vpipc::Writer& w = ch.begin_call(method);
	t_frames.back().w = &w;
	return w;
}

// The RETURN payload lives in the channel's data area until this side's next send; decoding it may make a nested
// call (an instance type described on first use, ...). Copy it into one of 64 per-thread buffers used in turn
// (2026-11-10, integration). Issue 0119: the rule of the proxy's ProxyLogic::ReturnRing (issue 9041, proxy-design 18.7):
// a slot whose buffer is above 64 KB is released before it is reused (assign keeps a capacity forever, so every slot that
// once held a large RETURN kept it for the life of the thread), and a payload above 64 KB gets a buffer of exactly its
// size (assign into a smaller non-empty buffer grows it 1.5x). A payload stays valid for the next 63 calls of its
// thread. The slots are freed when their thread ends (thread_local array; before, a heap array that was never freed).
// Unit test: server/tests/run_rt_ring_test.py (it compiles this function out of this file).
static void KeepReturn(vpipc::Reader& r)
{
	enum { kSlots = 64, kKeepMax = 64 * 1024 };
	static thread_local unsigned t_next = 0;
	static thread_local std::vector<uint8_t> t_bufs[kSlots];
	std::vector<uint8_t>& b = t_bufs[t_next++ % (unsigned)kSlots];
	const uint32_t n = r.remaining();
	if (b.capacity() > (size_t)kKeepMax || (n > (uint32_t)kKeepMax && b.capacity() < n)) std::vector<uint8_t>().swap(b);
	b.assign(r.cursor(), r.cursor() + n);
	r.reset(b.empty() ? NULL : &b[0], (uint32_t)b.size());
}

bool End(vpipc::Channel& ch, uint32_t method, vpipc::Reader& r)
{
	uint32_t uOut = 0;
	std::vector<int32_t> temps;
	if(!t_frames.empty())
	{
		Frame& frame = t_frames.back();
		uOut = frame.w ? frame.w->size() : 0;
		// Ticket 5641 (R3): the DLL's AutoSave(initial, postTurn) is read before end_call reuses the channel's buffer; the
		// EXE serves the save Writes inside end_call, on this thread, with this frame on top.
		if(method == kM_ICvEngineUtility4_AutoSave && frame.w && SaveBufferReuseKey())
		{
			vpipc::Reader save(frame.w->data(), uOut);
			save.handle();
			const bool initial = save.b();
			const bool postTurn = save.b();
			if(save.ok() && !initial && postTurn)
			{
				bool known = false;
				const bool mp = IsMultiplayerGame(known);
				frame.reuseSaveBuffer = known && !mp;
				++(frame.reuseSaveBuffer ? s_saveAutosaves : s_saveMultiplayer);
				// Review 5641 (7): a lent buffer whose Write threw never came back; its entry would block every later
				// lend on this thread. Unmarked (no autosave Write runs now; the buffer is left as the copy path
				// leaves its streams then), the next lend makes a new kept buffer.
				for(size_t i = 0; i < t_streamOut.size(); ++i)
					if(t_streamOut[i].kept)
					{
						t_streamOut[i].kept = false;
						++s_saveDropped;
					}
			}
		}
		temps.swap(frame.temps);
	}
	const bool bBudget = SrvBudget::On();  // ticket 4652: the DLL waits for the engine from here
	if(bBudget)
		SrvBudget::OutEnter(method);
	const vpipc::Status st = ch.end_call(r);
	if(bBudget)
		SrvBudget::OutLeave();
	// Issue 2700 (live deadlock, c5h-a 2026-11-10 19:37): the engine's handling of this call may have released local
	// lock wrappers (or taken new ones) on the calling EXE thread; the DLL resumes now, so this thread's explicit lock
	// depth follows the want word here too, not only at the next served call (a stale higher depth kept the lock held
	// through CallTestAll's one-level release and the ui thread waited forever).
	SrvRemote::LockSync(ch.index());
	double t0 = 0.0;
	bool bSaveReuse = false;   // ticket 5641 (R3)
	if(!t_frames.empty())
	{
		t0 = t_frames.back().t0;
		bSaveReuse = t_frames.back().reuseSaveBuffer;
		t_frames.pop_back();
	}
	if(bSaveReuse)
	{
		AcquireSRWLockShared(&s_saveBufferLock);
		const size_t cap = s_pSaveBuffer ? s_pSaveBuffer->Capacity() : 0;
		ReleaseSRWLockShared(&s_saveBufferLock);
		SrvLog("remote: autosave buffer reuse (ticket 5641 R3): post-turn autosave %lld done in %.1f ms; writes so far: %lld "
		       "into the kept buffer, %lld into a new one, %lld dropped (above %zu MB), %lld bytes; kept capacity %zu B; "
		       "multiplayer autosaves left stock %lld",
		       (long long)s_saveAutosaves, (Now() - t0) * 1000.0, (long long)s_saveReuse, (long long)s_saveFresh,
		       (long long)s_saveDropped, kSaveBufferMax >> 20, (long long)s_saveBytes, cap, (long long)s_saveMultiplayer);
	}
	if(!temps.empty())
	{
		AcquireSRWLockExclusive(&s_lockH);
		for(size_t i = 0; i < temps.size(); ++i)
		{
			--s_slots[temps[i]].temps;
			ReleaseIfUnusedLocked(temps[i]);
		}
		ReleaseSRWLockExclusive(&s_lockH);
	}
	Count(method, st == vpipc::Status::Ok ? r.remaining() : 0, uOut, Now() - t0);
	if(st == vpipc::Status::Ok)
	{
		KeepReturn(r);
		return true;
	}
	const long n = InterlockedIncrement(&s_lFailedCalls);
	if(st == vpipc::Status::RemoteError)
	{
		vpipc::Reader m = r;
		const char* sz = m.cstr();
		// Issue 9036 (bug 0102, MC decision 2026-11-12): the engine threw inside this call and the proxy caught it; the
		// EXE did not complete the call, so the session ends here with a result of its own (no game goes on after it).
		if(ch.last_remote_status() == vpw::kStatusEngineException)
			SrvRemote::ReportAndExit(6, (std::string("exe_exception: the engine threw a C++ exception in ") +
			                             MethodKey(method) + " (" + (sz ? sz : "") + ")").c_str());
		if(ShouldLog(n))
			SrvLog("remote: call %s (0x%08x) failed in the engine: status %u: %s", MethodKey(method).c_str(), method,
			       ch.last_remote_status(), sz ? sz : "");
		return false;
	}
	SrvLog("remote: call %s (0x%08x) on channel %u: %s", MethodKey(method).c_str(), method, ch.index(),
	       vpipc::status_name(st));
	if(st == vpipc::Status::PeerDied || st == vpipc::Status::PeerClosed || st == vpipc::Status::Disconnected ||
	   st == vpipc::Status::PeerHung)
		SrvRemote::ReportAndExit(3, (std::string("the engine is gone (") + vpipc::status_name(st) + " in " +
		                             MethodKey(method) + ")").c_str());
	return false;
}

void DecodeCheck(uint32_t method, const vpipc::Reader& r)
{
	if(r.ok() && r.remaining() == 0)
		return;
	const long n = InterlockedIncrement(&s_lDecodeProblems);
	if(ShouldLog(n))
		SrvLog("remote: LOUD: RETURN of %s (0x%08x): %s", MethodKey(method).c_str(), method,
		       !r.ok() ? "read past the end" : "bytes left over");
}

vpipc::Handle Register(const void* p, uint32_t kind)
{
	vpipc::Handle h = {0u, 0};
	if(!p)
		return h;
	AcquireSRWLockExclusive(&s_lockH);
	const int32_t id = FindOrCreateLocked(p, kind);
	++s_slots[id].refs;
	h = MakeHandle(id);
	ReleaseSRWLockExclusive(&s_lockH);
	return h;
}

vpipc::Handle RegisterTemp(const void* p, uint32_t kind)
{
	vpipc::Handle h = {0u, 0};
	if(!p)
		return h;
	AcquireSRWLockExclusive(&s_lockH);
	const int32_t id = FindOrCreateLocked(p, kind);
	h = MakeHandle(id);
	if(!t_frames.empty())
	{
		++s_slots[id].temps;
		t_frames.back().temps.push_back(id);
	}
	else if(s_slots[id].refs == 0)
	{
		// Not inside a call (generated code always is): keep it as a persistent registration rather than lose it.
		++s_slots[id].refs;
		SrvLog("remote: LOUD: RegisterTemp outside an outbound call (%s %p): kept", vpk_iface_name(kind), p);
	}
	ReleaseSRWLockExclusive(&s_lockH);
	return h;
}

void* Resolve(vpipc::Handle h, uint32_t kind)
{
	if(h.type == 0 && h.id == 0)
		return NULL;
	void* p = NULL;
	const char* szWhy = NULL;
	uint32_t have = 0;
	AcquireSRWLockShared(&s_lockH);
	if(vpw::IsEngine(h.type))
		szWhy = "an engine handle where a DLL object is expected";
	else if(h.id <= 0 || h.id >= (int32_t)s_slots.size() || !s_slots[h.id].used)
		szWhy = "unknown or released handle";
	else
	{
		have = s_slots[h.id].kind;
		if(!vpk_in_chain(have, kind))
			szWhy = "kind not in the chain of the object's kind";
		else
			p = const_cast<void*>(s_slots[h.id].p);
	}
	ReleaseSRWLockShared(&s_lockH);
	if(szWhy)
	{
		const long n = InterlockedIncrement(&s_lBadHandles);
		if(ShouldLog(n))
			SrvLog("remote: LOUD: Resolve(type 0x%08x id %d as %s): %s (object kind %s)", h.type, h.id,
			       vpk_iface_name(kind) ? vpk_iface_name(kind) : "?", szWhy, have ? vpk_iface_name(have) : "-");
	}
	return p;
}

void Unregister(vpipc::Handle h)
{
	AcquireSRWLockExclusive(&s_lockH);
	if(!vpw::IsEngine(h.type) && h.id > 0 && h.id < (int32_t)s_slots.size() && s_slots[h.id].used)
	{
		if(s_slots[h.id].refs > 0)
			--s_slots[h.id].refs;
		ReleaseIfUnusedLocked(h.id);
	}
	else
	{
		const long n = InterlockedIncrement(&s_lBadHandles);
		if(ShouldLog(n))
			SrvLog("remote: LOUD: Unregister(type 0x%08x id %d): unknown handle", h.type, h.id);
	}
	ReleaseSRWLockExclusive(&s_lockH);
}

void MarkLoadStream(FDataStream& s)
{
	EnterCriticalSection(&s_csStreams);
	s_uLoadSession = 0;
	for(std::map<uint32_t, Session*>::iterator it = s_sessions.begin(); it != s_sessions.end(); ++it)
		if(it->second->pull == &s)
			s_uLoadSession = it->first;
	s_strLoadPrefix.clear();
	s_uLoadFreedBytes = 0;
	LeaveCriticalSection(&s_csStreams);
}

size_t PulledBytes(std::string* prefix, size_t maxPrefix)
{
	uint64_t n = 0;
	if(prefix)
		prefix->clear();
	EnterCriticalSection(&s_csStreams);
	if(s_uLoadSession)
	{
		// the marked load: its first session's bytes (kept, or the prefix it left when freed), all its sessions' counts
		n = s_uLoadFreedBytes;
		bool first = false;
		for(std::map<uint32_t, Session*>::iterator it = s_sessions.lower_bound(s_uLoadSession); it != s_sessions.end(); ++it)
		{
			if(!it->second->pull)
				continue;
			const std::string& b = it->second->pull->Bytes();
			n += b.size();
			if(it->first == s_uLoadSession && prefix)
			{
				prefix->assign(b, 0, b.size() < maxPrefix ? b.size() : maxPrefix);
				first = true;
			}
		}
		if(!first && prefix)
			prefix->assign(s_strLoadPrefix, 0, s_strLoadPrefix.size() < maxPrefix ? s_strLoadPrefix.size() : maxPrefix);
	}
	else
		for(std::map<uint32_t, Session*>::reverse_iterator it = s_sessions.rbegin(); it != s_sessions.rend(); ++it)
			if(it->second->pull)
			{
				const std::string& b = it->second->pull->Bytes();
				n = b.size();
				if(prefix)
					prefix->assign(b, 0, b.size() < maxPrefix ? b.size() : maxPrefix);
				break;
			}
	LeaveCriticalSection(&s_csStreams);
	return (size_t)n;
}

FDataStream& StreamIn(vpipc::Reader& args)
{
	const uint32_t id = args.u32();
	const uint32_t off = args.u32();
	FDataStream* s = NULL;
	PullStream* pull = NULL;
	EnterCriticalSection(&s_csStreams);
	std::map<uint32_t, Session*>::iterator it = s_sessions.find(id);
	if(it != s_sessions.end() && it->second->pull)
		s = pull = it->second->pull;
	else if(it != s_sessions.end() && off <= it->second->bytes.size())
		s = &it->second->stream;
	LeaveCriticalSection(&s_csStreams);
	if(!s)
	{
		static thread_local FMemoryStream t_empty;
		const long n = InterlockedIncrement(&s_lStreamProblems);
		if(ShouldLog(n))
			SrvLog("remote: LOUD: stream session %u offset %u unknown: the DLL reads an empty stream", id, off);
		t_empty.Init(0, NULL, false);
		s = &t_empty;
	}
	else
		s->SetPosition(off);
	StreamUse u;
	u.s = s;
	u.start = s->GetPosition();
	u.pull = pull;
	t_streamIn.push_back(u);
	return *s;
}

void StreamInRet(vpipc::Writer& ret, FDataStream& s)
{
	for(size_t i = t_streamIn.size(); i-- > 0;)
		if(t_streamIn[i].s == &s)
		{
			if(t_streamIn[i].pull)
				t_streamIn[i].pull->AtCallEnd();   // ticket 5252: a block's bytes past the DLL's position go on
			ret.u32(s.GetPosition() - t_streamIn[i].start);
			t_streamIn.erase(t_streamIn.begin() + i);
			return;
		}
	InterlockedIncrement(&s_lStreamProblems);
	SrvLog("remote: LOUD: StreamInRet for a stream StreamIn did not give out");
	ret.u32(0);
}

// Ticket 5641 (R3): a served save Write (ICvGame1::Write, the map's, a team's, a player's, WriteSupportingClassData).
static bool IsSaveWrite(uint32_t method)
{
	if((method >> 16) == vpw::kRtTypeProxyToServer || IsOutbound(method))
		return false;
	const char* sz = vpk_method_key(method);
	return sz && (strstr(sz, "::Write(FDataStream") != NULL || strstr(sz, "::WriteSupportingClassData(FDataStream") != NULL);
}

FDataStream& StreamOut(vpipc::Reader& args)
{
	// Ticket 5792: the wait note says that this channel's thread serves a save's Write, until that call's end
	if(SrvRemote::t_nSaveAt == 0 && SrvRemote::t_nServed > 0 && SrvRemote::t_nServed <= SrvRemote::kServedMax &&
	   IsSaveWrite(SrvRemote::t_served[SrvRemote::t_nServed - 1]))
	{
		SrvRemote::t_nSaveAt = SrvRemote::t_nServed;
		vpwn::SetSaving(SrvRemote::WaitNoteSlot(), true);
	}
	StreamOutUse u;
	u.token = args.u32();  // ticket 5248: the proxy's push token for the engine stream (0 = none)
	// Ticket 5641 (R3): the out stream of a save Write served inside the DLL's post-turn AutoSave (the AutoSave frame is
	// on top: the dispatcher decodes the arguments before the DLL runs) takes the kept buffer
	u.kept = !t_frames.empty() && t_frames.back().reuseSaveBuffer && SrvRemote::t_nServed > 0 && SrvRemote::t_nServed <= SrvRemote::kServedMax &&
	         IsSaveWrite(SrvRemote::t_served[SrvRemote::t_nServed - 1]);
	for(size_t i = 0; u.kept && i < t_streamOut.size(); ++i)
		if(t_streamOut[i].kept)
			u.kept = false;   // one lent buffer per thread at a time
	u.s = u.kept ? TakeSaveBuffer() : new FMemoryStream();
	t_streamOut.push_back(u);
	return *u.s;
}

namespace
{
// Ticket 5248 (fork #59): one piece of a body pushed into the proxy's engine stream (served there as ServeStreamWrite).
struct PushPiece
{
	uint32_t token;
	bool operator()(const uint8_t* p, uint32_t n)
	{
		vpipc::Channel& ch = SrvRt::Chan();
		vpipc::Writer& w = SrvRt::Begin(ch, vpw::kRtE_StreamWrite);
		w.u32(token);
		w.bytes(p, n);
		vpipc::Reader r;
		return SrvRt::End(ch, vpw::kRtE_StreamWrite, r);
	}
};
}  // namespace

// Before 5248 the whole body went into the RETURN, and the 32-bit EXE needed one block of its size (fork #59: the map's
// 21,360,124 bytes did not fit). Now a body above vpw::StreamPush::kPushMin is pushed into the engine stream in pieces
// of at most kPushPiece before the RETURN, which then carries only what was not pushed (normally nothing) and the pushed
// count. A failed piece stops the push and the rest goes in the RETURN, after the pushed part, so the engine stream
// still gets every byte in order; a failure the session cannot survive has already ended it inside End (exe_exception).
void StreamOutRet(vpipc::Writer& ret, FDataStream& s)
{
	for(size_t i = t_streamOut.size(); i-- > 0;)
		if(t_streamOut[i].s == &s)
		{
			FMemoryStream* m = t_streamOut[i].s;
			const uint32_t token = t_streamOut[i].token;
			const bool kept = t_streamOut[i].kept;
			t_streamOut.erase(t_streamOut.begin() + i);
			const unsigned int n = m->GetEOF();
			// Ticket 5641 (R3): the kept buffer's bytes are sent in place (the pushes and the RETURN copy them into the
			// channel before the buffer is given back); otherwise as before, through a copy
			std::string copy;
			const char* data = NULL;
			if(kept)
			{
				data = static_cast<StreamOutBuffer*>(m)->Bytes();
				s_saveBytes += n;
			}
			else
			{
				copy.assign(n, '\0');
				m->Rewind();
				if(n)
					m->CopyToMem(&copy[0]);
				delete m;
				data = copy.data();
			}
			uint32_t pushed = 0;
			if(token && n > vpw::StreamPush::kPushMin)
			{
				PushPiece f = {token};
				pushed = vpw::StreamPush::ForEachPiece(reinterpret_cast<const uint8_t*>(data), n,
				                                       vpw::StreamPush::kPushPiece, f);
				const long k = InterlockedIncrement(&s_lPushes);
				if(pushed < n)
				{
					InterlockedIncrement(&s_lPushFails);
					SrvLog("remote: LOUD: stream push (ticket 5248): %u of %u bytes pushed, a piece failed; the rest goes in "
					       "the RETURN", pushed, n);
				}
				else if(k <= 3)
					SrvLog("remote: stream push (ticket 5248): %u bytes pushed in %u pieces (push %ld)", n,
					       (n + vpw::StreamPush::kPushPiece - 1) / vpw::StreamPush::kPushPiece, k);
			}
			ret.bytes(n ? data + pushed : NULL, n - pushed);
			ret.u32(pushed);
			if(kept)
				KeepSaveBuffer(static_cast<StreamOutBuffer*>(m));
			return;
		}
	InterlockedIncrement(&s_lStreamProblems);
	SrvLog("remote: LOUD: StreamOutRet for a stream StreamOut did not give out");
	ret.bytes(NULL, 0);
	ret.u32(0);
}

bool DispatchFail(vpipc::Channel& ch, vpipc::Writer& ret, uint32_t status, const char* message)
{
	const long n = InterlockedIncrement(&s_lDispatchFails);
	if(ShouldLog(n))
		SrvLog("remote: dispatch failed (status %u): %s", status, message ? message : "");
	ch.set_return_status(status);
	ret.str(message ? message : "");
	return true;
}

void EnterUpdate()
{
	if(++t_iUpdateDepth != 1)
		return;
	s_lUpdateRunning = 1;
	if(SrvBudget::On())
		SrvBudget::CountUpdate();  // ticket 4652: Update calls per turn (turn-times.tsv)
	// Ticket 5668: the DLL's safe point: a revision of the options the proxy posted before this Update is taken now,
	// before the DLL's Update runs (one load when none waits). Ticket 5670: the game type for the network hold first (asked
	// at most once a second, and when a revision waits)
	SrvLiveOptions::NoteNetworkGame(SrvRemote::Context());
	if(SrvLiveOptions::DllDue())
	{
		int iTurn = -1;
		ICvGameContext1* pContext = SrvRemote::Context();
		if(pContext)
			if(ICvGame1* pGame = pContext->GetGame())
			{
				iTurn = pGame->GetGameTurn();
				pGame->Destroy();
			}
		SrvLiveOptions::AtDllSafePoint(iTurn, pContext);   // ticket 5670: the context for the apply step
	}
}

void LeaveUpdate()
{
	if(--t_iUpdateDepth > 0)
		return;
	t_iUpdateDepth = 0;
	s_lUpdateRunning = 0;
	// The game turn after each Update (proxy-design 11.9): a local DLL call (the wrapper's lock is server-local).
	ICvGameContext1* pContext = SrvRemote::Context();
	if(!pContext)
		return;
	ICvGame1* pGame = pContext->GetGame();
	if(!pGame)
		return;
	const int iTurn = pGame->GetGameTurn();
	if(SrvBudget::On())
		SrvBudget::AtTurn(iTurn);  // ticket 4652: a changed turn is a boundary of the budget and of turn-times.tsv
	SrvRemoteFeed::AtLeaveUpdate(pContext, pGame, iTurn);  // issue 3303 (returns at once unless render=1 or feed=1)
	SrvMpDigest::AtTurn(pContext, pGame, iTurn);  // ticket 5431: the turn digest (server.cfg mp_turn_digest; off: one check)
	SrvMpPeers::AtUpdate(pContext, pGame, iTurn);  // ticket 6046: the peer check (sync check switch off: one check)
	pGame->Destroy();
	EnterCriticalSection(&s_csCount);
	if(iTurn != s_iLastTurn)
	{
		FlushTurnRowsLocked(s_iLastTurn);
		s_iLastTurn = iTurn;
	}
	LeaveCriticalSection(&s_csCount);
}

void Unserved(uint32_t method, const char* key)
{
	const std::string k = key ? key : MethodKey(method);
	EnterCriticalSection(&s_csUnserved);
	std::map<std::string, UnservedEntry>::iterator it = s_unserved.find(k);
	const bool bFirst = it == s_unserved.end();
	if(bFirst)
	{
		UnservedEntry e;
		e.method = method;
		e.calls = 1;
		s_unserved[k] = e;
	}
	else
		++it->second.calls;
	LeaveCriticalSection(&s_csUnserved);
	if(!bFirst)
		return;
	const char* szRule = SrvRemote::UnexpectedAllowed(k);
	SrvLog("remote: UNSERVED (first call): %s (0x%08x) on %s thread%s%s", k.c_str(), method,
	       SrvRemote::InUpdate() ? "the Update" : "a service", szRule ? "; allow-listed by " : "", szRule ? szRule : "");
	if(SrvRemote::FailOnUnexpected() && !szRule)
		SrvRemote::ReportAndExit(4, ("fail_on_unexpected: " + k).c_str());
}
}  // namespace SrvRt
