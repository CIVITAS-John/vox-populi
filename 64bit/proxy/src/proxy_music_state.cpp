// proxy_music_state.cpp - the EXE's in-game music state in vpproxy.log (ticket 5525, fork #83); what and why:
// proxy_music_state.h. Own code (GPL-3.0-or-later). Written 2026-12-12 for this repository.
// The hand-written hook ProxyHook_ICvTeam1_GetAtWarCount (found by name by proxy/gen/gen_runtime.py) calls the generated
// forwarder and notes the answer. Built offline for the unit test with VP_MUSIC_STATE_OFFLINE (proxy/tests/music_state):
// the reads, the lines, the binding and the tick, without the hook.
#include "proxy_music_state.h"
#include "proxy_exe.h"
#include <windows.h>
#include <stdio.h>
#include <string.h>

namespace ProxyRtInt  // proxy_rt_internal.h (declared here so that the offline unit test needs no generated header)
{
void Log(const char* fmt, ...);
}

namespace ProxyMusicState
{
namespace
{
enum
{
	kArmNone = 0,
	kArmOn,
	kArmOff
};
volatile LONG g_calls = 0, g_callsMinors = 0;
volatile LONG g_last = -1;
volatile LONG g_lastMs = 0;

int g_arm = kArmNone;
size_t g_music = 0, g_appPtr = 0;
Sample g_prev;
bool g_haveCheck = false, g_haveLine = false;
unsigned g_lastCheck = 0, g_lastLine = 0;
long g_callsAtLine = 0;

// POD only: runs inside __try (no unwinding objects).
int RawRead(size_t music, size_t appPtr, Sample* s)
{
	if (!ProxyExe::Readable(music, kOffFlags + kFlagCount)) return kUnreadable;
	const unsigned char* m = reinterpret_cast<const unsigned char*>(music);
	unsigned cur = 0, blk = 0;
	memcpy(&cur, m + kOffList, 4);
	memcpy(&blk, m + kOffBlock, 4);
	s->gate = m[kOffGate];
	memcpy(&s->poll, m + kOffPoll, 4);
	memcpy(&s->wait, m + kOffWait, 4);
	memcpy(&s->leader, m + kOffLeader, 4);
	memcpy(s->flags, m + kOffFlags, kFlagCount);
	if (appPtr && ProxyExe::Readable(appPtr, 4))
	{
		unsigned app = 0;
		memcpy(&app, reinterpret_cast<const void*>(appPtr), 4);
		if (app && ProxyExe::Readable(app + kAppGate, 1)) s->appGate = reinterpret_cast<const unsigned char*>(app)[kAppGate];
	}
	if (!blk)
	{
		s->list = kListNone;
		return kNoBlock;
	}
	if (!ProxyExe::Readable(blk, kBlkBytes)) return kUnreadable;
	const unsigned char* b = reinterpret_cast<const unsigned char*>(blk);
	s->atWar = b[kBlkAtWar];
	s->prev = b[kBlkPrev];
	memcpy(&s->peacePlayer, b + kBlkPeace + kListPlayer, 4);
	memcpy(&s->warPlayer, b + kBlkWar + kListPlayer, 4);
	// one byte (the next three hold other data: live 2026-12-12, a 4-byte read was never 1)
	s->layoutOk = b[kBlkWar + kListWarFlag] == 1 ? 1 : 0;
	s->list = cur == blk + kBlkPeace ? kListPeace : cur == blk + kBlkWar ? kListWar : kListOther;
	return kOk;
}

const char* ListName(int list)
{
	return list == kListPeace ? "peace" : list == kListWar ? "war" : list == kListOther ? "other" : "none";
}
}  // namespace

void ReadAt(size_t music, size_t appPtr, Sample* out)
{
	Sample s;
	memset(&s, 0, sizeof(s));
	s.atWar = s.prev = -1;
	s.leader = -1;
	s.appGate = -1;
	s.peacePlayer = s.warPlayer = -1;
	int rc;
	__try
	{
		rc = RawRead(music, appPtr, &s);
	}
	__except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH)
	{
		rc = kUnreadable;
	}
	if (rc == kUnreadable)
	{
		// nothing read counts: the same "not readable" sample however far the read got
		memset(&s, 0, sizeof(s));
		s.atWar = s.prev = -1;
		s.leader = -1;
		s.appGate = -1;
		s.peacePlayer = s.warPlayer = -1;
	}
	s.status = rc;
	*out = s;
}

bool Changed(const Sample& a, const Sample& b)
{
	return a.status != b.status || a.layoutOk != b.layoutOk || a.atWar != b.atWar || a.list != b.list ||
	       a.leader != b.leader || a.gate != b.gate || a.appGate != b.appGate;
}

void NoteAtWarCount(bool ignoreMinors, int answer, unsigned nowMs)
{
	if (ignoreMinors)
	{
		InterlockedIncrement(&g_callsMinors);
		return;
	}
	InterlockedExchange(&g_last, (LONG)answer);
	InterlockedExchange(&g_lastMs, (LONG)nowMs);
	InterlockedIncrement(&g_calls);
}

WarCount ReadWarCount()
{
	WarCount w;
	w.calls = g_calls;
	w.callsMinors = g_callsMinors;
	w.last = (int)g_last;
	w.lastMs = (unsigned)g_lastMs;
	return w;
}

void FormatLine(char* out, size_t cap, const char* why, const Sample& s, const WarCount& w, long callsBefore, unsigned nowMs)
{
	if (!out || !cap) return;
	char answer[160];
	if (w.calls <= 0)
		_snprintf_s(answer, sizeof(answer), _TRUNCATE, "GetAtWarCount(false): no call yet");
	else
		_snprintf_s(answer, sizeof(answer), _TRUNCATE, "GetAtWarCount(false): last answer %d, %ld calls since the previous line, "
		            "the last %.1f s ago", w.last, w.calls - callsBefore, (double)(unsigned)(nowMs - w.lastMs) / 1000.0);
	if (s.status == kOk)
	{
		char flags[3 * kFlagCount + 1];
		flags[0] = 0;
		for (unsigned i = 0; i < kFlagCount; ++i)
		{
			char one[4];
			_snprintf_s(one, sizeof(one), _TRUNCATE, i ? " %02X" : "%02X", s.flags[i]);
			strcat_s(flags, sizeof(flags), one);
		}
		_snprintf_s(out, cap, _TRUNCATE,
		            "music state (%s): at-war byte %d (previous poll %d), list in use %s, leader-screen player %d, poll gate %d, "
		            "App gate %d; %s; poll timer %.2f s, wait %.2f s, flags +0x40..+0x48 [%s], list players peace %d war %d%s",
		            why, s.atWar, s.prev, ListName(s.list), s.leader, s.gate, s.appGate, answer, (double)s.poll, (double)s.wait,
		            flags, s.peacePlayer, s.warPlayer,
		            s.layoutOk ? "" : "; layout unexpected (the war list's flag is not 1: the values above may be wrong)");
	}
	else if (s.status == kNoBlock)
		_snprintf_s(out, cap, _TRUNCATE,
		            "music state (%s): no playlist block (not in a game), leader-screen player %d, poll gate %d, App gate %d; %s",
		            why, s.leader, s.gate, s.appGate, answer);
	else
		_snprintf_s(out, cap, _TRUNCATE, "music state (%s): the music object or its playlist block is not readable; %s", why,
		            answer);
}

bool Arm(size_t base)
{
	if (g_arm != kArmNone) return g_arm == kArmOn;
	char why[300];
	uint32_t stamp = 0, size = 0;
	const int build = ProxyExe::BuildOfImage(base, &stamp, &size);
	if (build == kVpExeBuildUnknown)
	{
		g_arm = kArmOff;
		ProxyRtInt::Log("music state: off: %s", ProxyExe::UnknownBuild(why, sizeof(why), "", stamp, size));
		return false;
	}
	static const int kSyms[2] = {VPX_pxa_audio_system, VPX_cam_app};
	for (int i = 0; i < 2; ++i)
		if (!ProxyExe::Va(build, kSyms[i]))
		{
			g_arm = kArmOff;
			ProxyRtInt::Log("music state: off: %s", ProxyExe::NotCarried(why, sizeof(why), "", build, kSyms[i]));
			return false;
		}
	g_music = ProxyExe::Addr(build, VPX_pxa_audio_system, base) + kMusicInAudio;
	g_appPtr = ProxyExe::Addr(build, VPX_cam_app, base);
	g_arm = kArmOn;
	ProxyRtInt::Log("music state: on: %s; reads the music object and the App's gate (reads only, no write): one line per "
	                "change and once a minute in a game (ticket 5525)", VpExeBuildLabel(build));
	return true;
}

void Tick(unsigned nowMs)
{
	if (g_arm != kArmOn) return;
	if (g_haveCheck && (unsigned)(nowMs - g_lastCheck) < kCheckMs) return;
	g_haveCheck = true;
	g_lastCheck = nowMs;
	Sample s;
	ReadAt(g_music, g_appPtr, &s);
	const char* why = 0;
	if (!g_haveLine) why = "first";
	else if (Changed(g_prev, s)) why = "change";
	else if (s.status == kOk && (unsigned)(nowMs - g_lastLine) >= kLineMs) why = "minute";
	g_prev = s;
	if (!why) return;
	const WarCount w = ReadWarCount();
	char line[700];
	FormatLine(line, sizeof(line), why, s, w, g_callsAtLine, nowMs);
	ProxyRtInt::Log("%s", line);
	g_haveLine = true;
	g_lastLine = nowMs;
	g_callsAtLine = w.calls;
}

void OnUpdate()
{
	if (g_arm == kArmNone) Arm(reinterpret_cast<size_t>(GetModuleHandleA(NULL)));
	Tick(GetTickCount());
}

void Reset()
{
	g_arm = kArmNone;
	g_music = g_appPtr = 0;
	memset(&g_prev, 0, sizeof(g_prev));
	g_haveCheck = g_haveLine = false;
	g_lastCheck = g_lastLine = 0;
	g_callsAtLine = 0;
	InterlockedExchange(&g_calls, 0);
	InterlockedExchange(&g_callsMinors, 0);
	InterlockedExchange(&g_last, -1);
	InterlockedExchange(&g_lastMs, 0);
}
}  // namespace ProxyMusicState

#ifndef VP_MUSIC_STATE_OFFLINE
#include "proxy_rt_internal.h"
#include "proxy_ifaces.gen.h"

// ICvTeam1::GetAtWarCount (slot 3, engine -> DLL; the EXE's only call site is the music manager's war test, 0x640750 in
// build 4390913, with false and the active team [C exe-audio.md 15.2]). The generated body unchanged; the answer noted.
int ProxyHook_ICvTeam1_GetAtWarCount(const Proxy_ICvTeam1& self, bool bIgnoreMinors)
{
	const int r = ProxyFwd_ICvTeam1_GetAtWarCount(self, bIgnoreMinors);
	ProxyMusicState::NoteAtWarCount(bIgnoreMinors, r, GetTickCount());
	return r;
}
#endif  // VP_MUSIC_STATE_OFFLINE
