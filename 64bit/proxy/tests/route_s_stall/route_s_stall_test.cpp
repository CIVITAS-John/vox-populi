// route_s_stall_test.cpp - offline test of route S with the combat hold's stalled-queue bound (ticket 5257, fork #49's
// 88 s hold): proxy/src/proxy_route_s.cpp's core with the three real route S cores (proxy_combat_hold.cpp,
// proxy_sound_exec.cpp, proxy_effect_player.cpp), as proxy/tests/route_s/route_s_test.cpp, whose stand-ins below are
// copied unchanged (from its first "#include" to "Answer", main of 2026-12-05; that file is another ticket's). Built and
// run by proxy/tests/combat_hold_stall/test_combat_hold_stall.py with the proxy's toolchain and once under MSVC
// /fsanitize=address (x86). Hand-written 2026-12-05. SPDX-License-Identifier: GPL-3.0-or-later
//
// Case: fork #49's shape through route S (armed, taken, engaged): five fights taken in one frame, the server plays the
// first three about 1 s each and never starts the 4th. Before 5257 the hold's outer bound dropped the 4th 88 s after its
// take and route S disarmed then; with 5257 the stalled-queue bound drops it 22 s after the 3rd's end, route S's line names
// that bound, and route S disarms as one (the 5th released, the Combat bit back, one report route-s-watchdog), as for the
// outer bound. The glue registers RS::HoldWatchdogBound as the hold's bound sink (proxy_route_s.cpp Init); this test does
// the same after the stand-ins' Fresh. Built with /DVP5257_OLD_API (the failing-first run against the sources before
// 5257) the checks that name 5257's new functions are left out and the plain sink stays.
//
// Ticket 5778: a standstill of the game's main thread (seen live: no frame for 36.5 s while a started fight was held, its
// OwnerEnd waiting when the thread came back): the end waits, the end comes some frames later, a fight that is really stuck
// (frames passing; and after a standstill), an end that waits in the frame its bound is due. /DVP5778_OLD_API: the
// failing-first run against the sources before 5778 (the reader of the waiting messages is not registered).
//
// Ticket 5783: one fight lost by the started or the outer bound is let go alone (a LOUD line, no report, the server's combat
// goes on; its late start and end do not touch the next fight; what it still sounded is ended); the next loss disarms as before
// 5783 unless a fight was played to its end and 10 minutes of running time passed. /DVP5783_OLD_API: the failing-first run
// against the sources before 5783 (the two new members of Parts left out).
// Ticket 5798: the server's fight clock through the section (R11): the cases above with a server that draws no more, new ones
// with one that plays on at 1 frame a second. /DVP5798_OLD_API: the failing-first run against the sources before 5798.
// Ticket 5806: the strategic view: no picture comes, the server closes its fights' frames unseen (R12) and the records are read
// up to those; a server that does not (an older one, or one that hangs). /DVP5806_OLD_API: the failing-first run against the
// sources before 5806, where the server draws nothing in the view and its records wait for the next picture.
// Ticket 5819: a leader's screen: the server's fights stand on purpose and it says so (R13). /DVP5819_OLD_API: the failing-first
// run against the sources before 5819, whose bounds know nothing of a server that stands.
// Exit code 0 when every check passes, 1 otherwise; "--expect-fail" adds one check that must fail.
#include "proxy_route_s.h"
#include "proxy_combat_hold.h"
#include "proxy_sound_exec.h"
#include "proxy_effect_player.h"
#include "vp_trigger.h"
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

namespace RS = ProxyRouteS;
namespace CH = ProxyCombatHold;
namespace SE = ProxySoundExec;
namespace EP = ProxyEffectPlayer;

namespace
{
int g_pass = 0, g_fail = 0;
bool g_verbose = false;
void Check(bool ok, const char* name, int line)
{
	if (ok)
		++g_pass;
	else
	{
		++g_fail;
		printf("FAIL line %d: %s\n", line, name);
	}
}
#define CHECK(x) Check((x), #x, __LINE__)
// 5238: a check that names a function 5238 added (left out of the failing-first build against the old sources)
#ifdef VP5238_OLD_API
#define CHECK_NEW(x) ((void)0)
#else
#define CHECK_NEW(x) CHECK(x)
#endif

// ---- sinks -----------------------------------------------------------------------------------------------------------
std::string g_log;
std::vector<std::string> g_lines;
int g_loud = 0;
int g_reports = 0;          // route S's report sink (the one D118 report)
int g_partReportsDirect = 0;  // a part's report that did NOT go through route S (must stay 0)
std::string g_reportCheck, g_reportLine;
void LogSink(const char* line, bool loud)
{
	g_log += line;
	g_log += "\n";
	g_lines.push_back(line);
	if (loud) ++g_loud;
	if (g_verbose) printf("    log%s: %s\n", loud ? " LOUD" : "", line);
}
void ReportSink(const char* check, const char* line)
{
	++g_reports;
	g_reportCheck = check;
	g_reportLine = line;
}
bool LogHas(const char* s) { return g_log.find(s) != std::string::npos; }
int LinesWith(const char* s)
{
	int n = 0;
	for (size_t i = 0; i < g_lines.size(); ++i) n += g_lines[i].find(s) != std::string::npos ? 1 : 0;
	return n;
}
void HoldReport(const char* check, const char* line) { RS::PartReport(RS::kHold, check, line); }

volatile LONG g_now = 1000;
DWORD Clock() { return (DWORD)g_now; }
// 4740: the sound executor's clock with a GetTickCount tick that comes inside its Step: every read after the first of a
// Step returns g_now + g_seTickInStep (0 = the shared clock).
DWORD g_seTickInStep = 0;
int g_seReads = 0;
DWORD SeClock() { return g_seReads++ == 0 ? (DWORD)g_now : (DWORD)g_now + g_seTickInStep; }

// ---- the fake queue B (combat_hold_test.cpp's, reduced) -------------------------------------------------------------
const DWORD kHalfBytes = 1u << 20;
BYTE* g_page = NULL;
BYTE* g_halves[2] = {NULL, NULL};
LONG* IndexWord() { return reinterpret_cast<LONG*>(g_page); }
BYTE* Buffers() { return g_page + 0x100; }
BYTE* Q() { return Buffers() + CH::kQbStride * 1; }
CRITICAL_SECTION* QCs() { return reinterpret_cast<CRITICAL_SECTION*>(Q() + CH::kQbOffCs); }
LONG& Flip() { return *reinterpret_cast<LONG*>(Q() + CH::kQbOffFlip); }
BYTE* Half(bool write) { return Q() + (((write ? Flip() : Flip() - 1) & 1) * 0x10); }
DWORD& Begin(bool write) { return *reinterpret_cast<DWORD*>(Half(write) + CH::kHalfOffBegin); }
DWORD& End(bool write) { return *reinterpret_cast<DWORD*>(Half(write) + CH::kHalfOffEnd); }

void SetUpQueue()
{
	if (!g_halves[0])
	{
		g_halves[0] = static_cast<BYTE*>(VirtualAlloc(NULL, kHalfBytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
		g_halves[1] = static_cast<BYTE*>(VirtualAlloc(NULL, kHalfBytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
	}
	g_page = static_cast<BYTE*>(VirtualAlloc(NULL, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
	*IndexWord() = 1;
	InitializeCriticalSection(QCs());
	Flip() = 1;
	BYTE* w = Q() + 0x10;
	BYTE* d = Q();
	*reinterpret_cast<DWORD*>(w + 4) = *reinterpret_cast<DWORD*>(w + 8) = (DWORD)(ULONG_PTR)g_halves[1];
	*reinterpret_cast<DWORD*>(d + 4) = *reinterpret_cast<DWORD*>(d + 8) = (DWORD)(ULONG_PTR)g_halves[0];
}

CH::Target HoldTarget(bool good)
{
	CH::Target t;
	memset(&t, 0, sizeof(t));
	t.build = good ? kVpExeBuild4390913 : kVpExeBuildUnknown;
	t.stamp = good ? 0 : 0x12345678u;
	t.qbIndex = (ULONG_PTR)IndexWord();
	t.qbBuf = (ULONG_PTR)Buffers();
	return t;
}

// A visualised RunCombatSim record posted as the EXE's handler does, then the carried call's take.
void Fight(uint32_t id, DWORD unit)
{
	const DWORD size = CH::kRecSizeRun;
	EnterCriticalSection(QCs());
	BYTE* r = reinterpret_cast<BYTE*>((ULONG_PTR)End(true));
	memset(r, 0, size);
	*reinterpret_cast<DWORD*>(r) = size;
	*reinterpret_cast<DWORD*>(r + 4) = CH::kRecTypeRun;
	const DWORD keys[10] = {100 + unit, 200 + unit, 0, unit, 1, unit + 1, 0xFFFFFFFFu, 0, 0xFFFFFFFFu, 0};
	memcpy(r + CH::kRecOffKeys, keys, sizeof(keys));
	*reinterpret_cast<DWORD*>(r + 0x40) = 0x11;
	*reinterpret_cast<DWORD*>(r + CH::kRecOffId) = id;
	r[CH::kRecOffVisualise] = 1;
	End(true) = End(true) + size;
	LeaveCriticalSection(QCs());
	CH::AfterCombatCall(id);
}

// ---- the trigger section and the server's part of R9 ------------------------------------------------------------------
std::vector<uint8_t> g_sec;
void* Sec() { return &g_sec[0]; }
int64_t g_frame = 100;     // the frame shown
uint32_t g_gen = 0;

void ServerInit(bool ask)
{
	g_gen = VPTRIG_SERVER(Sec())->generation + 1;
	VPTrigInit(Sec(), g_gen, 4242);
	if (ask) VPTrigAskRouteS(Sec());
}
// The server writes an OwnerEnd only when its generation's answer is ARMED (R9); returns whether it wrote.
bool ServerOwnerEnd(uint32_t owner)
{
	if (VPTrigRouteSAnswer(Sec(), NULL, NULL) != VPTRIG_ROUTES_ARMED) return false;
	VPTrigRecord r;
	memset(&r, 0, sizeof(r));
	r.frameId = g_frame + 1;
	r.version = (uint16_t)VPTRIG_VERSION;
	r.kind = VPTRIG_OWNER_END;
	r.reason = VPTRIG_END_NATURAL;
	r.flags = VPTRIG_FLAG_PLAYED;
	r.owner = owner;
	r.fightSeq = owner;
	r.player = 0;
	r.unit = 1;
	r.figure = -1;
	r.instance = 0;
	return VPTrigWrite(Sec(), r);
}

// The server starts a fight: its first record (a sound start; the script name is not known to the mock: counted
// unknown script, the start is taken all the same).
bool ServerStart(uint32_t owner)
{
	if (VPTrigRouteSAnswer(Sec(), NULL, NULL) != VPTRIG_ROUTES_ARMED) return false;
	VPTrigRecord r;
	memset(&r, 0, sizeof(r));
	r.frameId = g_frame + 1;
	r.version = (uint16_t)VPTRIG_VERSION;
	r.kind = VPTRIG_SOUND_START;
	r.owner = owner;
	r.fightSeq = owner;
	r.unit = 1;
	r.figure = 0;
	r.handle = owner;
	r.instance = 1;
	return VPTrigWrite(Sec(), r);
}

// The server stops one of a fight's sounds (a SoundStop record, as the emitter sends for a clip's loop).
bool ServerSoundStop(uint32_t owner, uint32_t handle)
{
	if (VPTrigRouteSAnswer(Sec(), NULL, NULL) != VPTRIG_ROUTES_ARMED) return false;
	VPTrigRecord r;
	memset(&r, 0, sizeof(r));
	r.frameId = g_frame + 1;
	r.version = (uint16_t)VPTRIG_VERSION;
	r.kind = VPTRIG_SOUND_STOP;
	r.owner = owner;
	r.fightSeq = owner;
	r.unit = 1;
	r.figure = 0;
	r.handle = handle;
	r.instance = 1;
	return VPTrigWrite(Sec(), r);
}

// ---- the parts' stand-ins -----------------------------------------------------------------------------------------------
int g_soundA = 0;
int MockScript(void*, const char*) { return 1; }
int g_plays = 0, g_stops = 0;
void* MockPlay(void*, int, const float*) { ++g_plays; return &g_soundA; }
bool MockLive(void*, void*, int) { return true; }
void MockStop(void*, void*) { ++g_stops; }
bool MockPost(void*, EP::PostKind, const void*) { return true; }

int g_refuse = -1;            // the part whose arm refuses
int g_refuse2 = -1;           // a second one
bool g_soundNoAttach = false;   // the sound executor's section cannot be mapped: it never attaches
bool g_soundStalled = false;    // attached, but its frame step stops running (the executor "stops answering")
bool g_wantSound = false, g_wantEffect = false;
volatile LONG* g_field = NULL;  // the app's DisableSystems mask

bool Arm(void*, int part)
{
	if (part == RS::kHold) return CH::Arm(HoldTarget(g_refuse != RS::kHold));
	if (part == g_refuse || part == g_refuse2)
	{
		RS::PartReport(part, part == RS::kSound ? "sound-exec-bind" : "effect-player-bind",
		               "the stand-in's binding refused (as AudioOfExe / PosterOfExe on a build without its rows)");
		return false;
	}
	if (part == RS::kSound) g_wantSound = true;
	if (part == RS::kEffect) g_wantEffect = true;
	return true;
}
bool Answering(void*, int part)
{
	if (part == RS::kHold) return CH::CurrentState() == CH::kActive;
	if (part == RS::kSound) return SE::Attached();
	return EP::Attached();
}
void Disarm(void*, int part)
{
	if (part == RS::kHold) CH::Disarm();
	if (part == RS::kSound) g_wantSound = false;
	if (part == RS::kEffect) g_wantEffect = false;
}
void Release(void*) { CH::ReleaseAll(); }
bool Combat(void*, bool off, char* text, size_t cap) { return RS::CombatBit((ULONG_PTR)g_field, off, text, cap); }
#ifndef VP5238_OLD_API
bool CombatCheck(void*, char* text, size_t cap) { return RS::CombatCheck((ULONG_PTR)g_field, text, cap); }
void TakeGate(void*, bool open) { CH::SetTakeGate(open); }
#endif
#ifndef VP5783_OLD_API
long FightsPlayed(void*) { return CH::FightsPlayed(); }
void EndFight(void*, uint32_t id)
{
	SE::EndLostFight(id);
	EP::EndLostFight(id);
}
#endif

#if !defined(VP5783_OLD_API) && !defined(VP5794_OLD_API)
void TellServer(void*, uint32_t gen, uint32_t id) { VPTrigGiveUp(Sec(), gen, id); }   // the glue's line (5794)
#endif

// 5238: the stand-in server's units renderer is open (UnitsHost::beginHead passes): only then does it poll the shell's
// answer and decide (SectionSink::pollRouteS: ARMED -> TAKEN_YES; NOT_ARMED or DISARMED -> REFUSED). Off = a load's
// seconds before the units pre-check and the drawing renderer are done (fork #55: 5-6 s after the proxy armed).
bool g_serverReady = true;
void ServerPoll()
{
	VPTrigServer* s = VPTRIG_SERVER(Sec());
	if (!g_serverReady || s->magic != VPTRIG_MAGIC || s->routeSAsk == 0 || s->routeSAsk != s->generation) return;
	const uint32_t st = VPTrigRouteSAnswer(Sec(), NULL, NULL);
	if (s->routeSTaken == VPTRIG_TAKEN_UNDECIDED)
	{
		if (st == VPTRIG_ROUTES_ARMED) s->routeSTaken = VPTRIG_TAKEN_YES;
		else if (st == VPTRIG_ROUTES_NOT_ARMED || st == VPTRIG_ROUTES_DISARMED) s->routeSTaken = VPTRIG_TAKEN_REFUSED;
	}
	else if (s->routeSTaken == VPTRIG_TAKEN_YES && (st == VPTRIG_ROUTES_NOT_ARMED || st == VPTRIG_ROUTES_DISARMED))
		s->routeSTaken = VPTRIG_TAKEN_REFUSED;
}

uint32_t g_pubGen = 0, g_pubState = 0, g_pubParts = 0;
// 5798: the time of a frame; the server's fight clock: it plays on (min(gap, 0.2 s) a frame) or draws no more (it stands)
DWORD g_gap = 33;
bool g_serverPlays = false;
int64_t g_fightUs = 1000000;
#ifndef VP5798_OLD_API
int64_t FightTime() { return VPTrigFightTime(Sec()); }   // the glue's (proxy_sound_exec.cpp)
#endif
// 5819: a leader's screen is up: pictures come, the server's fight clock stands and its word for it grows
bool g_leader = false;
int64_t g_standUs = 0;
#ifndef VP5819_OLD_API
int64_t StandTime() { return VPTrigStandTime(Sec()); }   // the glue's
#endif
// 5806: the strategic view is open (the composite publishes, no picture comes: g_pic is the newest one); g_closes: the server
// closes the frames of the view (5806's), else its clock and its records stand there
bool g_hidden = false, g_closes = false;
int64_t g_pic = 0;
int64_t g_pastPublished = 0;   // frames in which the shell was told to read past the frame it published: must stay 0
#ifdef VP5806_OLD_API
bool ServerRuns() { return g_serverPlays && !g_hidden; }
#else
bool ServerRuns() { return g_serverPlays && (!g_hidden || g_closes); }
#endif
int64_t Shown()
{
#ifdef VP5806_OLD_API
	const int64_t f = g_pic < g_frame ? g_pic : g_frame;
#else
	const int64_t f = VPTrigFrameShown(Sec(), g_frame, g_pic);
#endif
	if (f > g_frame) ++g_pastPublished;
	return f;
}
void (*g_serverFrame)() = NULL;   // the server's fights of this frame (5806's cases)
void ServerFightTime()
{
	if (ServerRuns() && g_leader)
	{
		g_standUs += (int64_t)g_gap * 1000;
#ifndef VP5819_OLD_API
		if (VPTRIG_SERVER(Sec())->magic == VPTRIG_MAGIC) VPTrigPublishStand(Sec(), g_standUs);
#endif
		return;
	}
	if (ServerRuns() && g_serverFrame) g_serverFrame();
#ifndef VP5806_OLD_API
	if (ServerRuns() && g_hidden) VPTrigPublishUnseen(Sec(), g_frame + 1);   // the frame its records of now carry
#endif
	if (ServerRuns()) g_fightUs += (int64_t)(g_gap < 200 ? g_gap : 200) * 1000;
#ifndef VP5798_OLD_API
	if (VPTRIG_SERVER(Sec())->magic == VPTRIG_MAGIC) VPTrigPublishFightTime(Sec(), g_fightUs);
#endif
}
// One EXE frame: the bridge's chain (the hold's drop, the sound executor, the effect player, route S) and the glue's
// section steps (proxy_route_s.cpp FrameHook).
void Frame()
{
	++g_frame;
	if (!g_hidden) g_pic = g_frame;
	CH::OnFrame();
	SE::Audio a = {NULL, MockScript, MockPlay, MockLive, MockStop};
	if (g_wantSound && !SE::Attached() && !g_soundNoAttach) SE::Attach(Sec(), 77, a);
	if (!g_wantSound && SE::Attached()) SE::Detach();
	g_seReads = 0;
	if (SE::Attached() && !g_soundStalled) SE::Step(Shown());
	EP::Poster p = {NULL, MockPost};
	if (g_wantEffect && !EP::Attached()) EP::Attach(Sec(), p);
	if (!g_wantEffect && EP::Attached()) EP::Detach();
	if (EP::Attached()) EP::Step(Shown());
	const VPTrigServer* s = VPTRIG_SERVER(Sec());
	if (s->magic == VPTRIG_MAGIC && s->routeSAsk != 0 && s->routeSAsk == s->generation)
	{
		RS::Ask(s->generation);
		RS::ServerDecision(s->routeSTaken);
		RS::Step();
		const uint32_t st = RS::AnswerState();
		if (st != 0 && (s->generation != g_pubGen || st != g_pubState || RS::AnswerParts() != g_pubParts))
		{
			VPTrigPublishRouteS(Sec(), s->generation, st, RS::AnswerParts(), RS::SteamBuild());
			g_pubGen = s->generation;
			g_pubState = st;
			g_pubParts = RS::AnswerParts();
		}
	}
	else
	{
#ifndef VP5238_OLD_API
		RS::ServerDecision(VPTRIG_TAKEN_UNDECIDED);   // 5238: the glue's FrameHook, no question for the live generation
#endif
		RS::Step();
	}
	if (RS::CurrentState() == RS::kArmed) RS::CombatKeepOff((ULONG_PTR)g_field);
	ServerPoll();   // the server's frame (its own thread in the product): it sees this frame's answer
	ServerFightTime();
	InterlockedExchangeAdd(&g_now, (LONG)g_gap);
}
void Frames(int n)
{
	for (int i = 0; i < n; ++i) Frame();
}

// config.ini masks: the product's keys off (0368's list: Combat, Particle, Projectile on = bits 0x3800 set), and the same
// with the player's Combat key off
const DWORD kIniOn = 0xFFEC3F67u;
const DWORD kIniOff = kIniOn & ~0x800u;

void Fresh(DWORD ini = kIniOn, DWORD field = kIniOn, bool supported = true)
{
	CH::Test::Reset();
	SE::Test::Reset();
	EP::Test::Reset();
	RS::Test::Reset();
	g_log.clear();
	g_lines.clear();
	g_loud = 0;
	g_reports = 0;
	g_partReportsDirect = 0;
	g_reportCheck.clear();
	g_reportLine.clear();
	g_now = 1000;
	g_frame = 100;
	g_refuse = g_refuse2 = -1;
	g_soundNoAttach = g_soundStalled = false;
	g_wantSound = g_wantEffect = false;
	g_pubGen = g_pubState = g_pubParts = 0;
	g_serverReady = true;
	g_gap = 33;
	g_serverPlays = false;
	g_fightUs = 1000000;
	g_hidden = g_closes = g_leader = false;
	g_standUs = 0;
	g_pic = g_frame;
	g_pastPublished = 0;
	g_serverFrame = NULL;
	SetUpQueue();
	CH::SetSinks(LogSink, HoldReport);
	CH::Test::SetClock(Clock);
	CH::SetWatchdogSink(RS::HoldWatchdog);
#ifndef VP5798_OLD_API
	CH::SetFightTime(FightTime);
#endif
#ifndef VP5819_OLD_API
	CH::SetStandTime(StandTime);
#endif
	g_seTickInStep = 0;
	g_seReads = 0;
	SE::SetSinks(LogSink, CH::OwnerEnd, SeClock);
	SE::SetFightStartSink(CH::FightStarted);   // 4783: the server's start of each fight (glue: ProxySoundExec::Init)
	EP::SetSinks(LogSink, Clock);
	RS::SetSinks(LogSink, ReportSink, Clock);
#ifdef VP5238_OLD_API
	RS::Parts parts = {NULL, Arm, Answering, Disarm, Release, Combat};
#elif defined(VP5783_OLD_API)
	RS::Parts parts = {NULL, Arm, Answering, Disarm, Release, Combat, CombatCheck, TakeGate};
#elif defined(VP5794_OLD_API)
	RS::Parts parts = {NULL, Arm, Answering, Disarm, Release, Combat, CombatCheck, TakeGate, FightsPlayed, EndFight};
#else
	RS::Parts parts = {NULL, Arm, Answering, Disarm, Release, Combat, CombatCheck, TakeGate, FightsPlayed, EndFight, TellServer};
#endif
	RS::Configure(parts, supported ? 4390913u : 0u, supported ? "Steam build 4390913 (test)" : "an unknown build (test)",
	              supported);
	RS::SetIniMask(1, ini);
	*g_field = (LONG)field;
	g_sec.assign(VPTRIG_SECTION_BYTES, 0);
	g_gen = 0;
}

uint32_t Answer(uint32_t* parts = NULL, uint32_t* build = NULL) { return VPTrigRouteSAnswer(Sec(), parts, build); }

#ifdef VP5257_OLD_API
#define CHECK_5257(x) ((void)0)
#else
#define CHECK_5257(x) CHECK(x)
#endif

// ---- the case --------------------------------------------------------------------------------------------------------
void Fresh5257()
{
	Fresh();
#ifndef VP5257_OLD_API
	CH::SetWatchdogBoundSink(RS::HoldWatchdogBound);   // as the glue (proxy_route_s.cpp Init)
#endif
}

void CaseForkShapeThroughRouteS()
{
	Fresh5257();
	ServerInit(true);
	Frames(3);   // 5238: armed (2), taken by the server at that frame's end, engaged (3)
	CHECK(RS::CurrentState() == RS::kArmed && ((DWORD)*g_field & 0x800u) == 0);
	const uint32_t ids[5] = {146633, 146647, 146666, 146681, 146717};
	for (int k = 0; k < 5; ++k) Fight(ids[k], 10 + k);   // five takes in one frame: queue positions 0-4
	CHECK(CH::Test::Takes() == 5 && CH::Test::Held() == 5);
	const DWORD t0 = (DWORD)g_now;
	for (int k = 0; k < 3; ++k)
	{
		CHECK(ServerStart(ids[k]));
		Frames(30);   // about 1 s
		CHECK(ServerOwnerEnd(ids[k]));
		Frames(2);
	}
	CHECK(CH::Test::DropsEnd() == 3 && CH::Test::Held() == 2 && RS::CurrentState() == RS::kArmed);
	const DWORD tEnd = (DWORD)g_now;
	while (RS::CurrentState() == RS::kArmed && (DWORD)g_now - t0 < 120000) Frame();
	const DWORD waited = (DWORD)g_now - tEnd, afterTake = (DWORD)g_now - t0;
	if (g_verbose)
		printf("    route S disarmed %lu ms after the 3rd end, %lu ms after the takes\n", (unsigned long)waited,
		       (unsigned long)afterTake);
	// before 5257: 88 s after the takes; 5257: 22 s after the 3rd hold's drop (the frame after its OwnerEnd)
	CHECK(RS::CurrentState() == RS::kDisarmed && waited >= 21900 && waited < 22200 && afterTake < 26000);
	CHECK(CH::Test::DropsWatchdog() == 1 && CH::Test::DropsOuter() == 0 && RS::Test::Watchdogs() == 1);
	CHECK_5257(CH::Test::DropsStalled() == 1);
	CHECK(LogHas("LOUD: combat hold: drop id 146681 by the stalled-queue bound (never started by the server; no hold "
	             "started or ended for 22"));
	CHECK(LogHas("fight event id 146681 after 2") &&
	      LogHas("(never started, the stalled-queue bound: no hold started or ended for 22"));
	CHECK(LinesWith("LOUD: route S: DISARMED as one") == 1 && g_reports == 1 && g_reportCheck == "route-s-watchdog");
	CHECK(*g_field == (LONG)kIniOn);   // the Combat bit back as found
	Frames(2);
	CHECK(CH::Test::Held() == 0 && CH::Test::Released() == 1 && CH::Test::DropsWatchdog() == 1);   // 146717 released
	Frames(800);
	CHECK(RS::Test::Watchdogs() == 1 && g_reports == 1 && RS::CurrentState() == RS::kDisarmed);
}

// ---- ticket 5778 -------------------------------------------------------------------------------------------------------
// As the glue (ProxySoundExec::Init, ReadWaiting): the executor's step, while it is attached.
#ifndef VP5778_OLD_API
void ReadWaiting()
{
	if (g_wantSound && SE::Attached() && !g_soundStalled) SE::Step(g_frame);
}
#endif

// Armed and engaged, one fight taken and started by the server, 17 frames of it shown.
void StartedFight(uint32_t id)
{
	Fresh5257();
#ifndef VP5778_OLD_API
	CH::SetEndsReader(ReadWaiting);
#endif
	ServerInit(true);
	Frames(3);
	CHECK(RS::CurrentState() == RS::kArmed);
	Fight(id, 10);
	Frames(17);
	CHECK(ServerStart(id));
	Frames(17);
	CHECK(CH::Test::Starts() == 1 && CH::Test::Held() == 1);
}
void StillArmed()
{
	CHECK(RS::CurrentState() == RS::kArmed && CH::Test::Held() == 0 && CH::Test::DropsWatchdog() == 0 && CH::Test::DropsEnd() == 1);
	CHECK(RS::Test::Watchdogs() == 0 && RS::Test::Disarms() == 0 && g_reports == 0);
	CHECK(((DWORD)*g_field & 0x800u) == 0);   // route S goes on: the next fight is held and ends as any other
	Fight(52999, 11);
	Frames(2);
	CHECK(CH::Test::Held() == 1 && ServerStart(52999));
	Frames(30);
	CHECK(ServerOwnerEnd(52999));
	Frames(2);
	CHECK(CH::Test::Held() == 0 && CH::Test::DropsEnd() == 2 && RS::CurrentState() == RS::kArmed);
}

void CaseStandstillEndWaiting()
{
	StartedFight(52295);
	InterlockedExchangeAdd(&g_now, 36500);   // no frame for 36.5 s
	CHECK(ServerOwnerEnd(52295));            // the server's first frame after it ends the fight; the game's hook comes next
	Frames(2);
	StillArmed();
}

void CaseStandstillEndLater()
{
	StartedFight(52295);
	InterlockedExchangeAdd(&g_now, 36500);
	Frames(5);
	CHECK(RS::CurrentState() == RS::kArmed && CH::Test::Held() == 1);
	CHECK(ServerOwnerEnd(52295));   // the executor's own 22 s watchdog has stopped the sounds: the end still reaches the hold
	Frames(2);
	StillArmed();
}

// The end waits in the very frame in which the bound is due (frames passing, no standstill): the end counts.
void CaseEndWaitingWhenDue()
{
	StartedFight(52295);
	const DWORD bound = CH::kLimitAirMs + CH::kGraceMs;
	// StartedFight's start was seen 17 frames ago (the hold's clock at that step): up to the last frame before the bound
	Frames((int)(bound / 33) - 17 + 1);
	CHECK(CH::Test::Held() == 1 && CH::Test::DropsWatchdog() == 0);
	CHECK(ServerOwnerEnd(52295));
	Frames(2);
	StillArmed();
}

// Really stuck: no end ever comes. Frames passing: dropped 22 s after the start, as before 5778. After a standstill: the bound
// goes on from the restart (1 s of the standstill counted). The first such fight is let go alone, the next disarms (5783).
void CaseReallyStuck(bool standstill)
{
	StartedFight(52295);
	if (standstill) InterlockedExchangeAdd(&g_now, 36500);
	const DWORD t0 = (DWORD)g_now;
	while (CH::Test::DropsWatchdog() == 0 && (DWORD)g_now - t0 < 60000) Frame();
	const DWORD waited = (DWORD)g_now - t0;
	if (g_verbose) printf("    really stuck%s: dropped after %lu ms of frames\n", standstill ? " after a standstill" : "",
	                      (unsigned long)waited);
	const DWORD shown = 17 * 33, counted = standstill ? 1000 : 0;
	CHECK(waited + shown + counted >= 22000 && waited + shown + counted < 22200);
	CHECK(LogHas("(started by the server, its 22 s bound)") && RS::Test::Watchdogs() == 1);
	CHECK(RS::CurrentState() == RS::kArmed && g_reports == 0);   // 5783: one lost fight (before it: disarmed, the report)
	Fight(52999, 11);
	Frames(2);
	ServerStart(52999);
	Frames(700);   // the next one is stuck as well
	CHECK(RS::CurrentState() == RS::kDisarmed && RS::Test::Watchdogs() == 2 && g_reports == 1 && g_reportCheck == "route-s-watchdog");
	CHECK(*g_field == (LONG)kIniOn);
}

// ---- ticket 5783 -------------------------------------------------------------------------------------------------------
uint32_t g_loopName = 0, g_fxName = 0;

void Engaged5783()
{
	Fresh5257();
#ifndef VP5778_OLD_API
	CH::SetEndsReader(ReadWaiting);
#endif
	ServerInit(true);
	g_loopName = VPTrigAddName(Sec(), VPTRIG_NAME_SOUND3D, "TEST_LOOP");
	g_fxName = VPTrigAddName(Sec(), VPTRIG_NAME_EFFECT, "TEST_EFFECT");
	Frames(3);
	CHECK(RS::CurrentState() == RS::kArmed);
}

// A looping sound, a lasting effect or that effect's move (the handle: the fight's id, plus one for the effect).
bool ServerLoop(uint32_t owner, VPTrigKind kind)
{
	if (VPTrigRouteSAnswer(Sec(), NULL, NULL) != VPTRIG_ROUTES_ARMED) return false;
	VPTrigRecord r;
	memset(&r, 0, sizeof(r));
	r.frameId = g_frame + 1;
	r.version = (uint16_t)VPTRIG_VERSION;
	const bool effect = kind != VPTRIG_SOUND_START;
	r.kind = (uint8_t)kind;
	r.flags = effect ? VPTRIG_FLAG_FOLLOWS_OWNER : VPTRIG_FLAG_LOOP;
	r.owner = owner;
	r.fightSeq = owner;
	r.unit = 1;
	r.handle = owner + (effect ? 1 : 0);
	r.instance = 1;
	r.name = effect ? g_fxName : g_loopName;
	r.scale = effect ? 1.0f : 0.0f;
	if (effect) r.orient[3] = 1.0f;
	return VPTrigWrite(Sec(), r);
}

// The frames until the hold has dropped one more fight by a bound; the time they took.
DWORD UntilDropped(DWORD maxMs)
{
	const long drops = CH::Test::DropsWatchdog();
	const DWORD t0 = (DWORD)g_now;
	while (CH::Test::DropsWatchdog() == drops && (DWORD)g_now - t0 < maxMs) Frame();
	return (DWORD)g_now - t0;
}

// Running time: frames of 900 ms.
void Run(DWORD ms)
{
	for (DWORD t = 0; t < ms; t += 900)
	{
		InterlockedExchangeAdd(&g_now, 900 - 33);
		Frame();
	}
}

int LetGoLines() { return LinesWith("LOUD: route S: ONE FIGHT LET GO:"); }

// On: armed, the server's records taken, the Combat bit clear, no box. Off: the disarm of before 5783, one box.
bool StillOn(int letGo)
{
	return RS::CurrentState() == RS::kArmed && Answer() == VPTRIG_ROUTES_ARMED && ((DWORD)*g_field & 0x800u) == 0 &&
	       g_reports == 0 && RS::Test::Disarms() == 0 && LetGoLines() == letGo;
}
bool DisarmedWithBox()
{
	return RS::CurrentState() == RS::kDisarmed && Answer() == VPTRIG_ROUTES_DISARMED && *g_field == (LONG)kIniOn &&
	       g_reports == 1 && g_reportCheck == "route-s-watchdog" && LinesWith("LOUD: route S: DISARMED as one") == 1;
}

// A fight the server plays to its end.
void GoodFight(uint32_t id)
{
	const long ends = CH::Test::DropsEnd();
	Fight(id, 60);
	Frames(2);
	CHECK(CH::Test::Held() == 1 && ServerStart(id));
	Frames(30);
	CHECK(CH::Test::Held() == 1 && ServerOwnerEnd(id));
	Frames(2);
	CHECK(CH::Test::Held() == 0 && CH::Test::DropsEnd() == ends + 1);
}
// A fight the server starts and whose end is lost.
void LostFight(uint32_t id)
{
	Fight(id, 61);
	Frames(2);
	ServerStart(id);
	UntilDropped(30000);
}

// The started bound: only this fight goes; its loop and its lasting effect end; its late records and its late end, which come
// while the next fight is held, change nothing for that one, which ends by its own end.
void CaseStartedBoundLetsGo()
{
	Engaged5783();
	Fight(301, 10);
	Frames(2);
	CHECK(ServerLoop(301, VPTRIG_SOUND_START) && ServerLoop(301, VPTRIG_EFFECT_START));
	Frames(2);
	CHECK(SE::Test::LiveSounds() == 1 && EP::Test::LiveEffects() == 1 && CH::Test::Starts() == 1);
	Frames(400);
	// records late in the fight: the two readers' own 22 s of silence are far off
	CHECK(ServerSoundStop(301, 999) && ServerLoop(301, VPTRIG_EFFECT_MOVE));
	const DWORD waited = UntilDropped(60000);
	CHECK(waited >= 22000 - 402 * 33 - 100 && waited < 22200 - 402 * 33 + 100 && CH::Test::Held() == 0);
	Frames(2);
	CHECK(StillOn(1));
	CHECK(LogHas("dropped fight event id 301 after 22") && LogHas("(started by the server, its 22 s bound)"));
	CHECK(LogHas("the server's combat goes on, because it is the first loss of this EXE process (1 let go and 0 played"));
	CHECK(SE::Test::LiveSounds() == 0 && EP::Test::LiveEffects() == 0);
	Fight(303, 11);   // the next fight
	CHECK(CH::Test::Held() == 1);
	Frames(2);
	CHECK(ServerStart(303));
	Frames(5);
	CHECK(ServerLoop(301, VPTRIG_SOUND_START) && ServerLoop(301, VPTRIG_EFFECT_START));   // the lost one goes on at the server
	Frames(2);
	CHECK(SE::Test::LiveSounds() == 0 && EP::Test::LiveEffects() == 0);
	CHECK(ServerOwnerEnd(301));   // ... and ends late
	Frames(30);
	CHECK(CH::Test::Held() == 1 && CH::Test::DropsEnd() == 0 && CH::Test::UnknownEnd() == 1);
	CHECK(ServerOwnerEnd(303));
	Frames(2);
	CHECK(CH::Test::Held() == 0 && CH::Test::DropsEnd() == 1 && CH::Test::DropsWatchdog() == 1 && StillOn(1));
}

// The outer bound: a fight the server never started in time. It is played late, before the next one, which waits for it.
void CaseOuterBoundLetsGo()
{
	Engaged5783();
	Fight(311, 10);
	const DWORD waited = UntilDropped(60000);
	CHECK(waited >= 22000 && waited < 22100 && CH::Test::DropsOuter() == 1);
	Frames(2);
	CHECK(StillOn(1) && LogHas("(never started, the outer bound)"));
	Fight(313, 11);
	Frames(2);
	CHECK(ServerStart(311));   // the server comes to the lost one now
	Frames(300);
	CHECK(ServerOwnerEnd(311));
	Frames(5);
	CHECK(CH::Test::Held() == 1 && CH::Test::UnknownStarts() == 1 && CH::Test::UnknownEnd() == 1 && CH::Test::Starts() == 0);
	CHECK(ServerStart(313));
	Frames(300);
	CHECK(CH::Test::Held() == 1 && CH::Test::Starts() == 1);
	CHECK(ServerOwnerEnd(313));
	Frames(2);
	CHECK(CH::Test::Held() == 0 && CH::Test::DropsEnd() == 1 && StillOn(1));
}

// The second loss: what came between the two, and what the rule makes of it.
void CaseSecondLoss()
{
	Engaged5783();   // nothing between: the second fight disarms
	LostFight(321);
	Frames(2);
	CHECK(StillOn(1));
	LostFight(323);
	Frames(2);
	CHECK(DisarmedWithBox() && LetGoLines() == 1);
	CHECK(LogHas("the second loss: fight event id 321 was let go 22") && LogHas("0 fight(s) played to their end since"));
	Fight(325, 62);   // and the next fight is the EXE's
	CHECK(CH::Test::Held() == 0);

	Engaged5783();   // fights play, but within the window
	LostFight(331);
	Frames(2);
	GoodFight(333);
	Run(8 * 60 * 1000);
	GoodFight(335);
	CHECK(StillOn(1));
	LostFight(337);
	Frames(2);
	CHECK(DisarmedWithBox() && LogHas("2 fight(s) played to their end since"));

	Engaged5783();   // no fight at all for 11 minutes: none was played to its end since, the server's combat may be broken
	LostFight(341);
	Run(11 * 60 * 1000);
	CHECK(StillOn(1));
	LostFight(343);
	Frames(2);
	CHECK(DisarmedWithBox());

	Engaged5783();   // a standstill of 30 minutes is no running time
	LostFight(351);
	Frames(2);
	GoodFight(353);
	InterlockedExchangeAdd(&g_now, 30 * 60 * 1000);
	GoodFight(355);
	Fight(357, 61);
	Frames(2);
	ServerStart(357);
	Frames(2);
	InterlockedExchangeAdd(&g_now, 60000);   // and the wait the line names is running time: 22 s and 1 s, not 82 s
	UntilDropped(30000);
	Frames(2);
	CHECK(DisarmedWithBox() && LogHas("fight event id 357 after 22"));

	Engaged5783();   // a load between the two: the same server, the count goes on
	LostFight(361);
	Frames(2);
	ServerInit(true);
	Frames(3);
	CHECK(StillOn(1));
	LostFight(363);
	Frames(2);
	CHECK(DisarmedWithBox());
}

// A loss, fights, the next loss much later: both let go; a third one soon after the second disarms.
void CaseLossesFarApart()
{
	Engaged5783();
	LostFight(371);
	Frames(2);
	GoodFight(373);
	Run(10 * 60 * 1000);
	GoodFight(375);
	LostFight(377);
	Frames(2);
	CHECK(StillOn(2) && CH::Test::DropsWatchdog() == 2);
	CHECK(LogHas("because since the last loss, fight event id 371, 2 fight(s) were played to their end and 10 minutes or more"));
	GoodFight(379);
	CHECK(StillOn(2));
	char c[600];
	RS::CountersLine(c, sizeof(c));
	CHECK(strstr(c, "watchdogs 2 (fights let go 2)") != NULL && strstr(c, "disengaged 0)") != NULL);
	LostFight(381);
	Frames(2);
	CHECK(DisarmedWithBox() && LetGoLines() == 2);
}

// Two fights at once, both ends lost: two losses in one frame, disarmed at once.
void CaseTwoLostAtOnce()
{
	Engaged5783();
	Fight(391, 10);
	Fight(393, 20);
	Frames(2);
	CHECK(ServerStart(391) && ServerStart(393));
	UntilDropped(60000);
	Frames(2);
	CHECK(DisarmedWithBox() && LetGoLines() == 0 && CH::Test::DropsWatchdog() == 2);
	CHECK(LogHas("; 2 fights lost at once"));
}

// The lost fight's record cannot be let go (its hold counter is not what it should be: the hold refuses): a real fault, disarmed.
void CaseLossWithHoldFault()
{
	Engaged5783();
	Fight(395, 10);
	*reinterpret_cast<LONG*>((ULONG_PTR)Begin(true) + CH::kRecOffHold) = 0;
	UntilDropped(60000);
	Frames(2);
	CHECK(DisarmedWithBox() && LetGoLines() == 0 && CH::Test::CounterRefused() == 1);
}

// 5794: what the server reads of the fights let go since the last call, as its sink does (VPTrigTakeGivenUp).
uint32_t g_toldCursor = 0;
bool Told(uint32_t n, uint32_t id = 0)
{
	uint32_t got[VPTRIG_GIVEN_UP_RING] = {0}, lost = 0;
	const uint32_t k = VPTrigTakeGivenUp(Sec(), g_gen, g_toldCursor, got, lost);
	return k == n && lost == 0 && (n == 0 || got[0] == id);
}

// The server is told each fight that is let go, once, for the generation it was held for; by either bound; no disarm tells.
void CaseServerIsTold()
{
	Engaged5783();
	g_toldCursor = 0;
	GoodFight(401);
	CHECK(Told(0));
	LostFight(403);   // the started bound
	Frames(2);
	CHECK(StillOn(1) && Told(1, 403) && Told(0));
	Frames(30);
	CHECK(Told(0) && VPTRIG_READER(Sec())->givenUpCount == 1);
	GoodFight(405);
	Run(10 * 60 * 1000);
	LostFight(407);
	Frames(2);
	CHECK(StillOn(2) && Told(1, 407));
	LostFight(409);   // soon after: disarmed, the server is not told
	Frames(2);
	CHECK(DisarmedWithBox() && Told(0) && VPTRIG_READER(Sec())->givenUpCount == 2);

	Engaged5783();   // the outer bound, in the second generation
	g_toldCursor = 0;
	ServerInit(true);
	Frames(3);
	Fight(411, 10);
	UntilDropped(60000);
	Frames(2);
	CHECK(CH::Test::DropsOuter() == 1 && StillOn(1) && g_gen == 2 && Told(1, 411));
}

// ---- ticket 5798 -------------------------------------------------------------------------------------------------------
// 1 frame a second: a fight of 5 s and one of 12 s of their own time (25 and 60 frames) with a looping sound and a lasting
// effect and no record in between. The hold, the sound executor and the effect player leave it alone, the sound is started
// once and runs on, and it ends by its own end. One whose end is lost goes after 70 s, with its sound and effect.
void CaseSlowFrames()
{
	Engaged5783();
	g_serverPlays = true;
	Frames(2);
	for (int k = 0; k < 2; ++k)
	{
		const uint32_t id = 601 + 2 * k;
		Fight(id, 10 + k);
		g_gap = 1000;
		Frames(1);
		const int plays = g_plays, stops = g_stops;
		CHECK(ServerLoop(id, VPTRIG_SOUND_START) && ServerLoop(id, VPTRIG_EFFECT_START));
		Frames(k ? 60 : 25);
		CHECK(CH::Test::Held() == 1 && CH::Test::DropsWatchdog() == 0 && StillOn(0));
		CHECK(SE::Test::LiveSounds() == 1 && EP::Test::LiveEffects() == 1);
		CHECK(g_plays == plays + 1 && g_stops == stops);
		CHECK(ServerOwnerEnd(id));
		Frames(2);
		CHECK(CH::Test::Held() == 0 && CH::Test::DropsEnd() == k + 1 && StillOn(0));
		CHECK(SE::Test::LiveSounds() == 0 && EP::Test::LiveEffects() == 0 && g_stops == stops + 1);
	}
	Fight(611, 20);
	Frames(1);
	CHECK(ServerLoop(611, VPTRIG_SOUND_START) && ServerLoop(611, VPTRIG_EFFECT_START));
	const DWORD waited = UntilDropped(200000);
	printf("5798: 1 frame a second through route S: the lost fight went after %lu ms\n", (unsigned long)waited);
	CHECK(waited >= 70000 && waited <= 72000);
	Frames(2);
	CHECK(StillOn(1) && SE::Test::LiveSounds() == 0 && EP::Test::LiveEffects() == 0);
	CHECK(LogHas("after 7") && LogHas("(started by the server, its 22 s bound)"));
}

// ---- ticket 5806 -------------------------------------------------------------------------------------------------------
// The server's fights of an AI turn: one after the other, each 5 s of its fight time, a sound and an effect at its start.
std::vector<uint32_t> g_toPlay;
int64_t g_playFrom = -1;
void PlayInTurn()
{
	if (g_toPlay.empty()) return;
	if (g_playFrom < 0)
	{
		g_playFrom = g_fightUs;
		ServerLoop(g_toPlay[0], VPTRIG_SOUND_START);
		ServerLoop(g_toPlay[0], VPTRIG_EFFECT_START);
	}
	if (g_fightUs - g_playFrom < 5000000) return;
	ServerOwnerEnd(g_toPlay[0]);
	g_toPlay.erase(g_toPlay.begin());
	g_playFrom = -1;
}
void EngagedView(bool closes)
{
	Engaged5783();
	g_serverPlays = true;
	g_closes = closes;
	g_toPlay.clear();
	g_playFrom = -1;
	g_serverFrame = PlayInTurn;
	Frames(2);
}
void TwoFights(uint32_t id)
{
	Fight(id, 70);
	Fight(id + 2, 72);
	g_toPlay.push_back(id);
	g_toPlay.push_back(id + 2);
}
// The frames until no more than n fights are held; the time they took.
DWORD UntilHeld(int n, DWORD maxMs)
{
	const DWORD t0 = (DWORD)g_now;
	while (CH::Test::Held() > n && (DWORD)g_now - t0 < maxMs) Frame();
	return (DWORD)g_now - t0;
}

// Failing first. A fight 1 s old and one queued behind it when the view opens, which stays open for 60 s and for 5 min. Each
// fight leaves the EXE's queue at its own end (5 s after its start, what waits behind the record goes on then), no bound fires,
// the sounds and effects end with their fights, route S stays armed; the next fight on the map is a good one.
void CaseStrategicView(DWORD viewMs)
{
	EngagedView(true);
	TwoFights(701);
	Frames(30);
	CHECK(CH::Test::Held() == 2 && SE::Test::LiveSounds() == 1 && EP::Test::LiveEffects() == 1);
	g_hidden = true;
	const DWORD t0 = (DWORD)g_now;
	const DWORD first = UntilHeld(1, viewMs), second = UntilHeld(0, viewMs);
	printf("5806: a view of %lu s: the running fight left the queue after %lu ms, the queued one %lu ms later (by a bound: %ld)\n",
	       (unsigned long)viewMs / 1000, (unsigned long)first, (unsigned long)second, CH::Test::DropsWatchdog());
	CHECK(first > 3500 && first < 4500 && second > 4900 && second < 5500);
	CHECK(CH::Test::DropsEnd() == 2 && CH::Test::DropsWatchdog() == 0 && StillOn(0));
	CHECK(SE::Test::LiveSounds() == 0 && EP::Test::LiveEffects() == 0);
	while ((DWORD)g_now - t0 < viewMs) Frame();
	CHECK(CH::Test::DropsWatchdog() == 0 && StillOn(0) && g_pastPublished == 0);
	g_hidden = false;
	Frames(3);
	g_toPlay.push_back(705);
	Fight(705, 74);
	UntilHeld(0, 30000);
	CHECK(CH::Test::DropsEnd() == 3 && CH::Test::DropsWatchdog() == 0 && StillOn(0));
}

// In and out of the view ten times in one fight, each stay a few frames: no time lost or counted twice.
void CaseStrategicViewInAndOut()
{
	EngagedView(true);
	g_toPlay.push_back(711);
	Fight(711, 70);
	const DWORD t0 = (DWORD)g_now;
	for (int k = 0; k < 20; ++k)
	{
		g_hidden = !g_hidden;
		Frames(1 + k % 4);
	}
	g_hidden = false;
	UntilHeld(0, 30000);
	const DWORD took = (DWORD)g_now - t0;
	CHECK(took > 4900 && took < 5300 && CH::Test::DropsEnd() == 1 && CH::Test::DropsWatchdog() == 0 && StillOn(0) &&
	      g_pastPublished == 0);
}

// A load while the view is open: a new generation, whose stream is told no unseen frame until one is closed; the old
// generation's fights go, the next fight is a good one.
void CaseStrategicViewLoad()
{
	EngagedView(true);
	TwoFights(721);
	Frames(30);
	g_hidden = true;
	Frames(30);
	g_toPlay.clear();
	g_playFrom = -1;
	ServerInit(true);
#ifndef VP5806_OLD_API
	CHECK(VPTRIG_SERVER(Sec())->unseenFrameId == 0 && VPTrigFrameShown(Sec(), g_frame, g_pic) == g_pic);
#endif
	g_loopName = VPTrigAddName(Sec(), VPTRIG_NAME_SOUND3D, "TEST_LOOP");
	g_fxName = VPTrigAddName(Sec(), VPTRIG_NAME_EFFECT, "TEST_EFFECT");
	g_hidden = false;
	Frames(3);
	CHECK(SE::Test::LiveSounds() == 0 && EP::Test::LiveEffects() == 0 && CH::Test::Held() == 0 && CH::Test::DropsEnd() == 1);
	g_toPlay.push_back(725);
	Fight(725, 74);
	UntilHeld(0, 30000);
	CHECK(CH::Test::DropsEnd() == 2 && CH::Test::DropsWatchdog() == 0 && StillOn(0));
}

// A server that hangs in the view, or an older one that closes nothing there: as before 5806, the fight goes after 22 s.
void CaseStrategicViewHang()
{
	EngagedView(false);
	g_toPlay.push_back(731);
	Fight(731, 70);
	Frames(30);
	g_hidden = true;
	const DWORD waited = UntilDropped(60000);
	printf("5806: a server that stands in the view: the fight was let go after %lu ms\n", (unsigned long)waited);
	CHECK(waited >= 21000 && waited <= 22100);
	Frames(2);
	CHECK(StillOn(1));
}

#ifndef VP5806_OLD_API
// The rule alone: never past the published frame; a published frame that cannot be read now; nothing yet; no stream.
void CaseFrameShown()
{
	g_sec.assign(VPTRIG_SECTION_BYTES, 0);
	CHECK(VPTrigFrameShown(Sec(), 50, 40) == 40 && VPTrigFrameShown(Sec(), -1, 0) == -1);
	VPTrigInit(Sec(), 1, 4242);
	CHECK(VPTrigFrameShown(Sec(), 50, 40) == 40 && VPTrigFrameShown(Sec(), 50, 0) == 0 && VPTrigFrameShown(Sec(), -1, 0) == -1);
	VPTrigPublishUnseen(Sec(), 45);
	CHECK(VPTrigFrameShown(Sec(), 50, 40) == 45 && VPTrigFrameShown(Sec(), 44, 40) == 44 && VPTrigFrameShown(Sec(), -1, 40) == 45);
	CHECK(VPTrigFrameShown(Sec(), 50, 46) == 46 && VPTrigFrameShown(Sec(), 46, 46) == 46);
	VPTRIG_SERVER(Sec())->magic = 0;   // stopped
	CHECK(VPTrigFrameShown(Sec(), 50, 40) == 40);
}
#endif

// ---- ticket 5819 -------------------------------------------------------------------------------------------------------
// Failing first. A leader's screen over a fight 1 s old and one queued behind it, for 60 s, 5 min, and 60 s at one frame a
// second: nothing is let go and nothing ends behind it; afterwards each fight takes what it had left, as stock's, route S armed.
void CaseLeaderScreen(DWORD ms, DWORD gap)
{
	EngagedView(true);
	TwoFights(801);
	Frames(30);
	CHECK(CH::Test::Held() == 2 && SE::Test::LiveSounds() == 1 && EP::Test::LiveEffects() == 1);
	g_leader = true;
	g_gap = gap;
	for (const DWORD t0 = (DWORD)g_now; (DWORD)g_now - t0 < ms;) Frame();
	const int held = CH::Test::Held();
	const long bound = CH::Test::DropsWatchdog();
	CHECK(held == 2 && bound == 0 && StillOn(0) && SE::Test::LiveSounds() == 1 && EP::Test::LiveEffects() == 1);
	g_leader = false;
	g_gap = 33;
	const DWORD first = UntilHeld(1, 30000), second = UntilHeld(0, 30000);
	printf("5819: a leader's screen of %lu s, %lu ms a frame: behind it %d of 2 fights held, %ld let go by a bound; after it they "
	       "took %lu and %lu ms\n",
	       (unsigned long)ms / 1000, (unsigned long)gap, held, bound, (unsigned long)first, (unsigned long)second);
	CHECK(first > 3500 && first < 4500 && second > 4900 && second < 5500);
	CHECK(CH::Test::DropsEnd() == 2 && CH::Test::DropsWatchdog() == 0 && StillOn(0));
	CHECK(SE::Test::LiveSounds() == 0 && EP::Test::LiveEffects() == 0);
}

// The player's first strike of a war: the records come while the screen is up. Then a screen opened and closed twenty times.
void CaseLeaderScreenLateFight()
{
	EngagedView(true);
	g_leader = true;
	Frames(60);
	TwoFights(811);
	Frames(1800);
	CHECK(CH::Test::Held() == 2 && CH::Test::DropsWatchdog() == 0 && StillOn(0));
	g_leader = false;
	DWORD t0 = (DWORD)g_now;
	UntilHeld(0, 60000);
	CHECK((DWORD)g_now - t0 > 9900 && (DWORD)g_now - t0 < 10500 && CH::Test::DropsEnd() == 2 && StillOn(0));
	g_toPlay.push_back(815);
	Fight(815, 74);
	DWORD up = 0;
	t0 = (DWORD)g_now;
	for (int k = 0; k < 40; ++k)
	{
		g_leader = !g_leader;
		const DWORD t1 = (DWORD)g_now;
		Frames(1 + k % 4);
		if (g_leader) up += (DWORD)g_now - t1;
	}
	g_leader = false;
	UntilHeld(0, 60000);
	const DWORD took = (DWORD)g_now - t0 - up;
	CHECK(took > 4900 && took < 5300 && CH::Test::DropsEnd() == 3 && CH::Test::DropsWatchdog() == 0 && StillOn(0));
}

// The server hangs or dies while its fights stand (an older one that stands says nothing either): the word moves no more and
// the fight goes as on the map, 1 s later.
void CaseLeaderScreenHang()
{
	EngagedView(true);
	g_toPlay.push_back(821);
	Fight(821, 70);
	Frames(30);
	g_leader = true;
	Frames(900);
	CHECK(CH::Test::Held() == 1 && CH::Test::DropsWatchdog() == 0);
	g_serverPlays = false;
	const DWORD waited = UntilDropped(60000);
	printf("5819: a server that dies behind a leader's screen: the fight was let go after %lu ms\n", (unsigned long)waited);
	CHECK(waited >= 21000 && waited <= 23200);
	Frames(2);
	CHECK(StillOn(1));
}

// A load behind the screen: the word is 0 again, nothing is charged to the next fight.
void CaseLeaderScreenLoad()
{
	EngagedView(true);
	TwoFights(831);
	Frames(30);
	g_leader = true;
	Frames(300);
	g_toPlay.clear();
	g_playFrom = -1;
	g_standUs = 0;
	ServerInit(true);
#ifndef VP5819_OLD_API
	CHECK(VPTrigStandTime(Sec()) == 0);
#endif
	g_loopName = VPTrigAddName(Sec(), VPTRIG_NAME_SOUND3D, "TEST_LOOP");
	g_fxName = VPTrigAddName(Sec(), VPTRIG_NAME_EFFECT, "TEST_EFFECT");
	g_leader = false;
	Frames(3);
	CHECK(SE::Test::LiveSounds() == 0 && EP::Test::LiveEffects() == 0 && CH::Test::Held() == 0);
	g_toPlay.push_back(835);
	Fight(835, 74);
	Frames(3);
	g_leader = true;
	Frames(900);
	g_leader = false;
	UntilHeld(0, 30000);
	CHECK(CH::Test::DropsWatchdog() == 0 && StillOn(0));
}
}  // namespace

int main(int argc, char** argv)
{
	bool expectFail = false;
	for (int i = 1; i < argc; ++i)
	{
		if (strcmp(argv[i], "-v") == 0) g_verbose = true;
		if (strcmp(argv[i], "--expect-fail") == 0) expectFail = true;
	}
	setvbuf(stdout, NULL, _IONBF, 0);
	g_field = static_cast<volatile LONG*>(VirtualAlloc(NULL, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
	CaseForkShapeThroughRouteS();
	CaseStandstillEndWaiting();
	CaseStandstillEndLater();
	CaseEndWaitingWhenDue();
	CaseReallyStuck(false);
	CaseReallyStuck(true);
	CaseStartedBoundLetsGo();
	CaseOuterBoundLetsGo();
	CaseSecondLoss();
	CaseLossesFarApart();
	CaseTwoLostAtOnce();
	CaseLossWithHoldFault();
	CaseServerIsTold();
	CaseSlowFrames();
	CaseStrategicView(60000);
	CaseStrategicView(300000);
	CaseStrategicViewInAndOut();
	CaseStrategicViewLoad();
	CaseStrategicViewHang();
#ifndef VP5806_OLD_API
	CaseFrameShown();
#endif
	CaseLeaderScreen(60000, 33);   // ticket 5819
	CaseLeaderScreen(300000, 33);
	CaseLeaderScreen(60000, 1000);
	CaseLeaderScreenLateFight();
	CaseLeaderScreenHang();
	CaseLeaderScreenLoad();
	if (expectFail) CHECK(!"the runner's negative test: this check must fail");
	printf("route_s_stall_test: %d/%d checks passed\n", g_pass, g_pass + g_fail);
	return g_fail ? 1 : 0;
}
