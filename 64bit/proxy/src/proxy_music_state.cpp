// proxy_music_state.cpp - the EXE's in-game music state in vpproxy.log (ticket 5525, fork #83); what and why:
// proxy_music_state.h. Own code (GPL-3.0-or-later). Written 2026-12-12 for this repository.
// The hand-written hook ProxyHook_ICvTeam1_GetAtWarCount (found by name by proxy/gen/gen_runtime.py) calls the generated
// forwarder and notes the answer. Built offline for the unit test with VP_MUSIC_STATE_OFFLINE (proxy/tests/music_state):
// the reads, the lines, the binding and the tick, without the hook. Ticket 5548 (2026-12-12): [Extras] WarSongsOnly, the
// section "WarSongsOnly begin" .. "end" (data writes into the war playlist with the key in effect; OnAtWarPoll product only).
// Ticket 5549 (2026-12-17): [Extras] LeaderWarThemeAtWar, the section "LeaderWarThemeAtWar begin" .. "end" (one byte of the
// music object written when a war begins, with the key in effect; OnLeaderThemePoll product only). Ticket 5874
// (2026-12-20): [Extras] FixMusicKeptSound, the section "FixMusicKeptSound begin" .. "end" (the music player's orphaned
// kept sound forgotten under its own lock, with the key in effect; OnKeptSoundPoll product only). Ticket 5924
// (2026-12-21): a live change of the last two (Set..Live from any thread, Take..Live at the music's next poll).
#include "proxy_music_state.h"
#include "proxy_exe.h"
#include <windows.h>
#include <stdarg.h>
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

void ResetWarSongs();     // the WarSongsOnly section at the end (ticket 5548)
void ResetLeaderTheme();  // the LeaderWarThemeAtWar section at the end (ticket 5549)
void ResetKeptSound();    // the FixMusicKeptSound section at the end (ticket 5874)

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
	ResetWarSongs();
	ResetLeaderTheme();
	ResetKeptSound();
}

// Shared by the two extras below (ticket 5549 moved them out of the WarSongsOnly section, so that each section's
// fail-first stand-in leaves the other one whole).
namespace
{
// True if [addr, addr + n) lies in committed memory that can be written (no fault on any address).
bool Writable(size_t addr, size_t n)
{
	if (addr < 0x10000 || addr + n < addr) return false;
	size_t at = addr;
	while (at < addr + n)
	{
		MEMORY_BASIC_INFORMATION mi;
		if (VirtualQuery((const void*)at, &mi, sizeof(mi)) != sizeof(mi)) return false;
		if (mi.State != MEM_COMMIT || (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) != 0) return false;
		if ((mi.Protect & (PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) == 0) return false;
		const size_t end = (size_t)mi.BaseAddress + mi.RegionSize;
		if (end <= at) return false;
		at = end;
	}
	return true;
}

unsigned U32(size_t a)
{
	unsigned v;
	memcpy(&v, reinterpret_cast<const void*>(a), 4);
	return v;
}

// A 4-byte read that never faults.
bool SafeU32(size_t a, unsigned* v)
{
	bool ok = false;
	__try
	{
		if (ProxyExe::Readable(a, 4))
		{
			*v = U32(a);
			ok = true;
		}
	}
	__except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH)
	{
		ok = false;
	}
	return ok;
}
}  // namespace

// ---- WarSongsOnly begin (ticket 5548; what and why: proxy_music_state.h, exe-audio.md 15.8). The fail-first run
// server/evidence/5548/failfirst_5548.py replaces the text from this line to the "WarSongsOnly end" line by a stand-in.
namespace
{
int g_wsArm = kArmNone;
size_t g_wsMusic = 0, g_wsMgrPtr = 0;
bool g_wsOff = false;
bool g_wsCannotArm = false;   // ticket 5936: switched on, and the build or a symbol is not known
bool g_wsHaveLast = false;
size_t g_wsBlock = 0, g_wsBegin = 0, g_wsEnd = 0;
long g_wsPolls = 0, g_wsFilters = 0, g_wsWrote = 0;

// Static buffers, not stack arrays: the filter runs on one thread (the music's), and under MSVC x86 ASan a frame whose SEH
// caught a fault stays poisoned (EFFECTIVENESS 13, cycle 9).
unsigned g_peaceSound[kMaxSongs];
unsigned char g_keep[kMaxSongs];
unsigned char g_entries[kMaxSongs * kEntryBytes];
// Ticket 5670: the entries the last write dropped, in their order (RawFilter), and the copy the poll keeps of them for the
// list it filtered (g_wsBlock, g_wsBegin, ending at g_wsEnd), so that a live switch-off can put them back.
unsigned char g_dropped[kMaxSongs * kEntryBytes];
unsigned g_droppedN = 0;
unsigned char g_wsDropped[kMaxSongs * kEntryBytes];
unsigned g_wsDroppedN = 0;
bool g_wsSaved = false;
volatile LONG g_wsWant = -1;   // a live change for the music's thread: -1 none, 0 off, 1 on (SetWarSongsLive)
long g_wsPutBack = 0;

void ResetWarSongs()
{
	g_wsArm = kArmNone;
	g_wsMusic = g_wsMgrPtr = 0;
	g_wsOff = g_wsHaveLast = g_wsCannotArm = false;
	g_wsBlock = g_wsBegin = g_wsEnd = 0;
	g_wsPolls = g_wsFilters = g_wsWrote = 0;
	g_droppedN = g_wsDroppedN = 0;   // ticket 5670
	g_wsSaved = false;
	g_wsWant = -1;
	g_wsPutBack = 0;
}

void PutU32(size_t a, unsigned v) { memcpy(reinterpret_cast<void*>(a), &v, 4); }

void SetWhy(FilterReport* r, int result, const char* fmt, ...)
{
	r->result = result;
	va_list ap;
	va_start(ap, fmt);
	_vsnprintf_s(r->why, sizeof(r->why), _TRUNCATE, fmt, ap);
	va_end(ap);
}

struct Registry
{
	size_t head, root, slots;
	unsigned size, slotCount;
};

// The sound handle of a list entry's script id (15.8.2), or false with a layout report. An id that a whole walk does not
// find has no script (*scripted false, no sound; ticket 5716): the caller counts those (GapsOnly).
bool SoundOf(const Registry& g, unsigned id, const char* list, unsigned entry, unsigned* sound, bool* scripted, FilterReport* r)
{
	*sound = 0;
	*scripted = false;
	size_t node = g.root, found = g.head;
	unsigned steps = 0;
	const unsigned limit = g.size < kMaxWalk ? g.size : kMaxWalk;
	while (node != g.head)
	{
		if (!ProxyExe::Readable(node, kNodeBytes))
		{
			SetWhy(r, kFilterLayout, "the %s list's entry %u: a node of the script map is not readable", list, entry);
			return false;
		}
		if (reinterpret_cast<const unsigned char*>(node)[kNodeIsNil]) break;
		if (++steps > limit)
		{
			SetWhy(r, kFilterLayout, "the %s list's entry %u: the script map walk is longer than the map's size (%u)", list, entry,
			       g.size);
			return false;
		}
		if (U32(node + kNodeKey) < id) node = U32(node + kNodeRight);
		else
		{
			found = node;
			node = U32(node + kNodeLeft);
		}
	}
	if (found == g.head || id < U32(found + kNodeKey)) return true;
	const unsigned handle = U32(found + kNodeValue);
	const unsigned slot = handle >> 16, index = handle & 0xFFFFu;
	if (slot >= g.slotCount)
	{
		SetWhy(r, kFilterLayout, "the %s list's entry %u: its script handle is outside the object slots (slot %u of %u)", list,
		       entry, slot, g.slotCount);
		return false;
	}
	const size_t s = g.slots + (size_t)slot * kSlotBytes;
	if (!ProxyExe::Readable(s, kSlotCount + 4))
	{
		SetWhy(r, kFilterLayout, "the %s list's entry %u: its object slot is not readable", list, entry);
		return false;
	}
	const unsigned count = U32(s + kSlotCount);
	if (index >= count)
	{
		SetWhy(r, kFilterLayout, "the %s list's entry %u: its script handle is outside its slot's range (index %u of %u)", list,
		       entry, index, count);
		return false;
	}
	const size_t cell = (size_t)U32(s + kSlotArray) + (size_t)index * 4;
	if (!ProxyExe::Readable(cell, 4) || !ProxyExe::Readable(U32(cell), kScriptBytes))
	{
		SetWhy(r, kFilterLayout, "the %s list's entry %u: its script object is not readable", list, entry);
		return false;
	}
	const size_t script = U32(cell);
	if (U32(script + kScriptId) != id)
	{
		SetWhy(r, kFilterLayout, "the %s list's entry %u: its script's +0x30 is not its id (the expected list layout does "
		       "not hold)", list, entry);
		return false;
	}
	*sound = U32(script + kScriptSound);
	*scripted = true;
	return true;
}

// Ticket 5716: `missing` of the list's n ids have no script (`first`: the first of them). True when they can be gaps in the
// soundtrack's numbering; more than 1 in kGapShare means the map or its keys are not what 15.8.2 says: a layout report.
bool GapsOnly(const char* list, unsigned n, unsigned missing, unsigned first, FilterReport* r)
{
	if (missing * kGapShare <= n) return true;
	SetWhy(r, kFilterLayout, "the %s list's entry %u: its script id is not in the registry's script map, nor are %u others of "
	       "the list's %u (more than 1 in %u: no numbering gap)", list, first, missing - 1, n, kGapShare);
	return false;
}

// POD only: runs inside __try (no unwinding objects).
void RawFilter(size_t block, size_t mgr, FilterReport* r)
{
	if (!ProxyExe::Readable(block, kBlkBytes))
	{
		SetWhy(r, kFilterUnreadable, "the playlist block is not readable");
		return;
	}
	const size_t peace = block + kBlkPeace, war = block + kBlkWar;
	r->player = (int)U32(war + kListPlayer);
	const unsigned char* b = reinterpret_cast<const unsigned char*>(block);
	if (b[kBlkPeace + kListWarFlag] != 0 || b[kBlkWar + kListWarFlag] != 1)
	{
		SetWhy(r, kFilterLayout, "the lists' flags are not peace 0 and war 1 (%u, %u)", b[kBlkPeace + kListWarFlag],
		       b[kBlkWar + kListWarFlag]);
		return;
	}
	const size_t pb = U32(peace + kListBegin), pe = U32(peace + kListEnd), wb = U32(war + kListBegin), we = U32(war + kListEnd);
	if (pe < pb || we < wb || (pe - pb) % kEntryBytes || (we - wb) % kEntryBytes || (pe - pb) / kEntryBytes > kMaxSongs ||
	    (we - wb) / kEntryBytes > kMaxSongs)
	{
		SetWhy(r, kFilterLayout, "a list's vector is not whole 8-byte entries of at most %u songs", kMaxSongs);
		return;
	}
	const unsigned np = (unsigned)((pe - pb) / kEntryBytes), nw = (unsigned)((we - wb) / kEntryBytes);
	r->peaceSongs = (int)np;
	r->before = r->after = (int)nw;
	if ((np && !ProxyExe::Readable(pb, np * kEntryBytes)) || (nw && !ProxyExe::Readable(wb, nw * kEntryBytes)))
	{
		SetWhy(r, kFilterUnreadable, "a list's entries are not readable");
		return;
	}
	if (!np || !nw)
	{
		r->result = kFilterNothingShared;
		return;
	}
	Registry g;
	if (!ProxyExe::Readable(mgr + kMgrSlots, 8) || !ProxyExe::Readable(mgr + kMgrScriptMap, kMapSize + 4))
	{
		SetWhy(r, kFilterLayout, "the FAudioManager's script map or object slots are not readable");
		return;
	}
	g.head = U32(mgr + kMgrScriptMap + kMapHead);
	g.size = U32(mgr + kMgrScriptMap + kMapSize);
	g.slots = U32(mgr + kMgrSlots);
	const size_t slotsEnd = U32(mgr + kMgrSlots + 4);
	if (!ProxyExe::Readable(g.head, kNodeBytes))
	{
		SetWhy(r, kFilterLayout, "the script map's head node is not readable");
		return;
	}
	g.root = U32(g.head + 4);
	if (slotsEnd < g.slots || (slotsEnd - g.slots) % kSlotBytes)
	{
		SetWhy(r, kFilterLayout, "the object slots are not whole 0x60-byte slots");
		return;
	}
	g.slotCount = (unsigned)((slotsEnd - g.slots) / kSlotBytes);
	// An id with no script plays nothing (ticket 5716): a peace one is left out of the set of peace sounds; a war one shares
	// no sound, so it is kept, and not counted as a song against kMinKept.
	bool scripted = false;
	unsigned heard = 0, missing = 0, first = 0;
	for (unsigned i = 0; i < np; ++i)
	{
		if (!SoundOf(g, U32(pb + i * kEntryBytes + kEntryId), "peace", i, &g_peaceSound[heard], &scripted, r)) return;
		if (scripted) ++heard;
		else if (!missing++) first = i;
	}
	if (!GapsOnly("peace", np, missing, first, r)) return;
	r->peaceNoScript = (int)missing;
	unsigned kept = 0;
	missing = 0;
	for (unsigned i = 0; i < nw; ++i)
	{
		unsigned sound = 0;
		if (!SoundOf(g, U32(wb + i * kEntryBytes + kEntryId), "war", i, &sound, &scripted, r)) return;
		if (!scripted && !missing++) first = i;
		bool shared = false;
		for (unsigned j = 0; j < heard && scripted && !shared; ++j) shared = g_peaceSound[j] == sound;
		g_keep[i] = shared ? 0 : 1;
		if (!shared) ++kept;
	}
	if (!GapsOnly("war", nw, missing, first, r)) return;
	r->warNoScript = (int)missing;
	r->shared = (int)(nw - kept);
	if (kept == nw)
	{
		r->result = kFilterNothingShared;
		return;
	}
	if (kept - missing < kMinKept)
	{
		r->result = kFilterTooFew;
		return;
	}
	if (!Writable(wb, nw * kEntryBytes) || !Writable(war + kListBegin, kListCount + 4 - kListBegin))
	{
		SetWhy(r, kFilterUnreadable, "the war list is not writable");
		return;
	}
	// the kept entries in their order to the front; then the index, the count and the end (15.8.3)
	unsigned k = 0, dropped = 0;
	for (unsigned i = 0; i < nw; ++i)
		if (g_keep[i])
			memcpy(g_entries + (k++) * kEntryBytes, reinterpret_cast<const void*>(wb + i * kEntryBytes), kEntryBytes);
		else  // ticket 5670: kept aside for a live switch-off
			memcpy(g_dropped + (dropped++) * kEntryBytes, reinterpret_cast<const void*>(wb + i * kEntryBytes), kEntryBytes);
	g_droppedN = dropped;
	memcpy(reinterpret_cast<void*>(wb), g_entries, kept * kEntryBytes);
	int index = (int)U32(war + kListIndex);
	if (index >= 0)
	{
		unsigned before = 0;
		for (unsigned i = 0; i < nw && i < (unsigned)index; ++i) before += g_keep[i];
		index = before >= kept ? (int)kept - 1 : (int)before;   // an index past the end: the next advance wraps and reshuffles
		PutU32(war + kListIndex, (unsigned)index);
	}
	PutU32(war + kListCount, kept);
	PutU32(war + kListEnd, (unsigned)(wb + kept * kEntryBytes));
	r->after = (int)kept;
	r->result = kFilterWrote;
}

}  // namespace

void FilterBlock(size_t block, size_t mgr, FilterReport* out)
{
	FilterReport* r = out;
	memset(r, 0, sizeof(*r));
	r->player = -1;
	r->result = kFilterNone;
	__try
	{
		RawFilter(block, mgr, r);
	}
	__except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH)
	{
		r->result = kFilterUnreadable;
		_snprintf_s(r->why, sizeof(r->why), _TRUNCATE, "a read faulted");
	}
}

void FormatFilterLine(char* out, size_t cap, const FilterReport& r)
{
	if (!out || !cap) return;
	char gaps[120];   // ticket 5716
	gaps[0] = 0;
	if (r.peaceNoScript || r.warNoScript)
		_snprintf_s(gaps, sizeof(gaps), _TRUNCATE, "; entries with no script, which play nothing: peace %d (left out of the "
		            "comparison), war %d (kept)", r.peaceNoScript, r.warNoScript);
	switch (r.result)
	{
	case kFilterWrote:
		_snprintf_s(out, cap, _TRUNCATE, "war songs only: player %d's war list: %d -> %d songs (dropped the %d whose sound the "
		            "peace list of %d songs also plays)%s", r.player, r.before, r.after, r.shared, r.peaceSongs, gaps);
		break;
	case kFilterNothingShared:
		_snprintf_s(out, cap, _TRUNCATE, "war songs only: player %d's war list: %d songs, none shared with the peace list of %d "
		            "songs: nothing to drop%s", r.player, r.before, r.peaceSongs, gaps);
		break;
	case kFilterTooFew:
		_snprintf_s(out, cap, _TRUNCATE, "war songs only: player %d's war list kept: %d songs, %d shared with the peace list of "
		            "%d; fewer than %u would be left%s", r.player, r.before, r.shared, r.peaceSongs, kMinKept, gaps);
		break;
	case kFilterUnreadable:
		_snprintf_s(out, cap, _TRUNCATE, "war songs only: player %d's war list left alone: %s", r.player, r.why);
		break;
	case kFilterLayout:
		_snprintf_s(out, cap, _TRUNCATE, "war songs only: off for this session: %s; nothing written", r.why);
		break;
	default:
		_snprintf_s(out, cap, _TRUNCATE, "war songs only: nothing done");
	}
}

bool ArmWarSongs(size_t base, bool keyOn, const char* offWhy)
{
	if (g_wsArm != kArmNone) return g_wsArm == kArmOn;
	if (!keyOn)
	{
		g_wsArm = kArmOff;
		ProxyRtInt::Log("war songs only: off: %s", offWhy && offWhy[0] ? offWhy : "WarSongsOnly is not in effect");
		return false;
	}
	g_wsCannotArm = true;   // until the checks below have passed
	char why[300];
	uint32_t stamp = 0, size = 0;
	const int build = ProxyExe::BuildOfImage(base, &stamp, &size);
	if (build == kVpExeBuildUnknown)
	{
		g_wsArm = kArmOff;
		ProxyRtInt::Log("war songs only: off: %s", ProxyExe::UnknownBuild(why, sizeof(why), "", stamp, size));
		return false;
	}
	static const int kSyms[2] = {VPX_pxa_audio_system, VPX_pxa_audio_manager};
	for (int i = 0; i < 2; ++i)
		if (!ProxyExe::Va(build, kSyms[i]))
		{
			g_wsArm = kArmOff;
			ProxyRtInt::Log("war songs only: off: %s", ProxyExe::NotCarried(why, sizeof(why), "", build, kSyms[i]));
			return false;
		}
	g_wsMusic = ProxyExe::Addr(build, VPX_pxa_audio_system, base) + kMusicInAudio;
	g_wsMgrPtr = ProxyExe::Addr(build, VPX_pxa_audio_manager, base);
	g_wsArm = kArmOn;
	g_wsCannotArm = false;
	ProxyRtInt::Log("war songs only: on: %s; the war playlist loses the songs the peace playlist also plays (data writes "
	                "into the playlist's heap vector, none into the EXE; one line per list; ticket 5548)", VpExeBuildLabel(build));
	return true;
}

int PollWarSongs()
{
	if (g_wsArm != kArmOn || g_wsOff) return kFilterNone;
	++g_wsPolls;
	unsigned blk = 0, wb = 0, we = 0, mgr = 0;
	if (!SafeU32(g_wsMusic + kOffBlock, &blk) || !blk) return kFilterNone;
	if (!SafeU32(blk + kBlkWar + kListBegin, &wb) || !SafeU32(blk + kBlkWar + kListEnd, &we)) wb = we = 0;
	if (g_wsHaveLast && blk == g_wsBlock && wb == g_wsBegin && we == g_wsEnd) return kFilterNone;
	FilterReport r;
	if (!SafeU32(g_wsMgrPtr, &mgr) || !mgr)
	{
		memset(&r, 0, sizeof(r));
		r.player = -1;
		SetWhy(&r, kFilterUnreadable, "no FAudioManager object");
	}
	else
	{
		FilterBlock(blk, mgr, &r);
		++g_wsFilters;
	}
	g_wsHaveLast = true;
	g_wsBlock = blk;
	g_wsBegin = wb;
	g_wsEnd = r.result == kFilterWrote ? wb + (unsigned)r.after * kEntryBytes : we;
	if (r.result == kFilterWrote)
	{
		++g_wsWrote;
		memcpy(g_wsDropped, g_dropped, g_droppedN * kEntryBytes);  // ticket 5670
		g_wsDroppedN = g_droppedN;
		g_wsSaved = true;
	}
	else if (r.result != kFilterNone)
		g_wsSaved = false;  // a new list that was not written: nothing of ours to put back
	if (r.result == kFilterLayout) g_wsOff = true;
	char line[400];
	FormatFilterLine(line, sizeof(line), r);
	ProxyRtInt::Log("%s", line);
	return r.result;
}

// Ticket 5670: the dropped songs back at the end of the war list they came from (the music's thread). The list must be the
// one filtered (the same block and vector, its end where the filter left it); the index and the order of the kept songs
// stay, so the song playing now and the ones queued after it are unchanged and the dropped ones follow them. 1 = put back
// (or nothing was dropped), 0 = left alone (why in text).
int PutBackRaw(char* text, size_t cap, int* before, int* after)
{
	*before = *after = -1;
	if (!g_wsSaved || !g_wsDroppedN)
	{
		_snprintf_s(text, cap, _TRUNCATE, "no song of the current war list was dropped by this session: nothing to put back");
		return 1;
	}
	unsigned blk = 0, wb = 0, we = 0, capEnd = 0, count = 0;
	if (!SafeU32(g_wsMusic + kOffBlock, &blk) || blk != g_wsBlock)
	{
		g_wsSaved = false;
		_snprintf_s(text, cap, _TRUNCATE, "the playlist block changed since the filter (a load builds the lists whole): "
		            "nothing to put back");
		return 1;
	}
	const size_t war = blk + kBlkWar;
	if (!SafeU32(war + kListBegin, &wb) || !SafeU32(war + kListEnd, &we) || !SafeU32(war + kListCap, &capEnd) ||
	    !SafeU32(war + kListCount, &count))
	{
		_snprintf_s(text, cap, _TRUNCATE, "the war list is not readable");
		return 0;
	}
	if (wb != g_wsBegin || we != g_wsEnd)
	{
		// Built again since the filter (a load into the same block)? Then it holds every dropped song already.
		bool all = we > wb && (we - wb) / kEntryBytes <= kMaxSongs && (we - wb) % kEntryBytes == 0;
		for (unsigned i = 0; all && i < g_wsDroppedN; ++i)
		{
			bool found = false;
			for (size_t at = wb; !found && at < we; at += kEntryBytes)
				found = memcmp(reinterpret_cast<const void*>(at), g_wsDropped + i * kEntryBytes, kEntryBytes) == 0;
			all = found;
		}
		if (all)
		{
			g_wsSaved = false;
			_snprintf_s(text, cap, _TRUNCATE, "the war list was built again since the filter and holds every song already: "
			            "nothing to put back");
			return 1;
		}
		_snprintf_s(text, cap, _TRUNCATE, "the war list's vector moved or changed since the filter (begin 0x%08x end 0x%08x, "
		            "the filter left 0x%08x 0x%08x): left alone", wb, we, (unsigned)g_wsBegin, (unsigned)g_wsEnd);
		return 0;
	}
	const unsigned have = (we - wb) / kEntryBytes, n = g_wsDroppedN;
	if (capEnd < we + n * kEntryBytes || have + n > kMaxSongs || count != have)
	{
		_snprintf_s(text, cap, _TRUNCATE, "the war list cannot take the %u songs back (%u songs, count %u, room for %u)", n,
		            have, count, capEnd >= we ? (capEnd - we) / kEntryBytes : 0);
		return 0;
	}
	if (!Writable(we, n * kEntryBytes) || !Writable(war + kListBegin, kListCount + 4 - kListBegin))
	{
		_snprintf_s(text, cap, _TRUNCATE, "the war list is not writable");
		return 0;
	}
	memcpy(reinterpret_cast<void*>(we), g_wsDropped, n * kEntryBytes);
	PutU32(war + kListCount, have + n);
	PutU32(war + kListEnd, we + n * kEntryBytes);
	*before = (int)have;
	*after = (int)(have + n);
	g_wsSaved = false;
	g_wsEnd = we + n * kEntryBytes;
	++g_wsPutBack;
	_snprintf_s(text, cap, _TRUNCATE, "player %d's war list: %u -> %u songs (the %u dropped songs put back after the kept "
	            "ones; the song playing and the index kept)", (int)U32(war + kListPlayer), have, have + n, n);
	return 1;
}

int PutBackWarSongs(char* text, size_t cap, int* before, int* after)
{
	int r = 0;
	__try
	{
		r = PutBackRaw(text, cap, before, after);
	}
	__except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH)
	{
		_snprintf_s(text, cap, _TRUNCATE, "a read or write of the war list faulted");
		r = 0;
	}
	return r;
}

void SetWarSongsLive(bool on) { InterlockedExchange(&g_wsWant, on ? 1 : 0); }

int TakeWarSongsLive(size_t base)
{
	const LONG want = InterlockedExchange(&g_wsWant, -1);
	if (want < 0) return kLiveNone;
	char text[400];
	text[0] = 0;
	if (want == 0)
	{
		if (g_wsArm == kArmOn) g_wsArm = kArmOff;
		int before = -1, after = -1;
		const int ok = PutBackWarSongs(text, sizeof(text), &before, &after);
		if (ok)
			ProxyRtInt::Log("options: live: [Extras] WarSongsOnly = 0 applied: %s; the war list is no longer filtered (ticket "
			                "5670)", text);
		else
			ProxyRtInt::Log("options: LOUD: live: [Extras] WarSongsOnly = 0 NOT applied: %s; the dropped songs stay out of "
			                "this list until the next load (ticket 5670)", text);
		return ok ? kLiveOff : kLiveFailed;
	}
	if (g_wsOff)
	{
		ProxyRtInt::Log("options: LOUD: live: [Extras] WarSongsOnly = 1 NOT applied: a layout check failed earlier in this "
		                "session (its line above): the extra stays off until the next start (ticket 5670)");
		return kLiveFailed;
	}
	if (g_wsArm != kArmOn)
	{
		g_wsArm = kArmNone;
		if (!ArmWarSongs(base, true, NULL))
		{
			ProxyRtInt::Log("options: LOUD: live: [Extras] WarSongsOnly = 1 NOT applied: the extra cannot run on this EXE "
			                "(the \"war songs only: off\" line above) (ticket 5670)");
			return kLiveFailed;
		}
	}
	g_wsHaveLast = false;  // the current list is filtered at this poll, as a start's first poll does
	ProxyRtInt::Log("options: live: [Extras] WarSongsOnly = 1 applied: armed; the current war list is filtered at this "
	                "poll (its line follows) (ticket 5670)");
	return kLiveOn;
}

long WarSongsPutBack() { return g_wsPutBack; }

bool WarSongsGivenUp() { return g_wsOff || g_wsCannotArm; }   // ticket 5936

WarSongsCounters ReadWarSongs()
{
	WarSongsCounters c;
	c.polls = g_wsPolls;
	c.filters = g_wsFilters;
	c.wrote = g_wsWrote;
	c.sessionOff = g_wsOff;
	return c;
}
// ---- WarSongsOnly end

// ---- LeaderWarThemeAtWar begin (ticket 5549; what and why: proxy_music_state.h, exe-audio.md 15.8.4). The fail-first run
// server/evidence/5549/failfirst_5549.py replaces the text from this line to the "LeaderWarThemeAtWar end" line by a
// stand-in.
namespace
{
int g_ltArm = kArmNone;
size_t g_ltMusic = 0, g_ltBase = 0;
struct ThemeBlock
{
	size_t block, warBegin;  // the playlist block and its war vector's begin when first seen
	int atWar;               // the last answer: 1 = GetAtWarCount(false) above 0
	unsigned seen;           // g_ltClock at its last poll (the oldest is forgotten first)
};
ThemeBlock g_ltBlocks[kThemeBlocks];
unsigned g_ltUsed = 0, g_ltClock = 0;
long g_ltPolls = 0, g_ltFirst = 0, g_ltWrote = 0, g_ltCleared = 0, g_ltPending = 0, g_ltUnwritable = 0;
volatile LONG g_ltWant = -1;   // a live change for the music's thread: -1 none, 0 off, 1 on (SetLeaderThemeLive)

void ForgetThemeBlocks()
{
	memset(g_ltBlocks, 0, sizeof(g_ltBlocks));
	g_ltUsed = g_ltClock = 0;
}

void ResetLeaderTheme()
{
	g_ltWant = -1;   // ticket 5924
	g_ltArm = kArmNone;
	g_ltMusic = g_ltBase = 0;
	ForgetThemeBlocks();
	g_ltPolls = g_ltFirst = g_ltWrote = g_ltCleared = g_ltPending = g_ltUnwritable = 0;
}

// True if the fields written (+0x1C .. +0x40) lie in committed memory of the image at base that may be written and not
// executed (the EXE's .data).
bool ThemeData(size_t base, size_t music)
{
	const size_t end = music + kOffLeaderTheme + 1;
	for (size_t at = music + kOffTrackId; at < end;)
	{
		MEMORY_BASIC_INFORMATION mi;
		if (VirtualQuery((const void*)at, &mi, sizeof(mi)) != sizeof(mi) || mi.State != MEM_COMMIT ||
		    (size_t)mi.AllocationBase != base || (mi.Protect != PAGE_READWRITE && mi.Protect != PAGE_WRITECOPY))
			return false;
		at = (size_t)mi.BaseAddress + mi.RegionSize;
	}
	return true;
}

// The theme byte: 0 or 1 read, -1 when not readable. Never faults.
int ThemeByte(size_t music)
{
	int v = -1;
	__try
	{
		if (ProxyExe::Readable(music + kOffLeaderTheme, 1)) v = reinterpret_cast<const unsigned char*>(music)[kOffLeaderTheme];
	}
	__except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH)
	{
		v = -1;
	}
	return v;
}

// +0x40 = 1, and the track's id +0x1C = 0 with clearTrack (the header says why); false (nothing written) when the object is
// not writable or the write faulted.
bool WriteTheme(size_t music, bool clearTrack)
{
	bool ok = false;
	__try
	{
		if (ThemeData(g_ltBase, music))
		{
			if (clearTrack) *reinterpret_cast<volatile unsigned*>(music + kOffTrackId) = 0;
			reinterpret_cast<volatile unsigned char*>(music)[kOffLeaderTheme] = 1;
			ok = true;
		}
	}
	__except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH)
	{
		ok = false;
	}
	return ok;
}
}  // namespace

bool ArmLeaderTheme(size_t base, bool keyOn, const char* offWhy)
{
	if (g_ltArm != kArmNone) return g_ltArm == kArmOn;
	if (!keyOn)
	{
		g_ltArm = kArmOff;
		ProxyRtInt::Log("leader war theme: off: %s", offWhy && offWhy[0] ? offWhy : "LeaderWarThemeAtWar is not in effect");
		return false;
	}
	char why[300];
	uint32_t stamp = 0, size = 0;
	const int build = ProxyExe::BuildOfImage(base, &stamp, &size);
	if (build == kVpExeBuildUnknown)
	{
		g_ltArm = kArmOff;
		ProxyRtInt::Log("leader war theme: off: %s", ProxyExe::UnknownBuild(why, sizeof(why), "", stamp, size));
		return false;
	}
	if (!ProxyExe::Va(build, VPX_pxa_audio_system))
	{
		g_ltArm = kArmOff;
		ProxyRtInt::Log("leader war theme: off: %s", ProxyExe::NotCarried(why, sizeof(why), "", build, VPX_pxa_audio_system));
		return false;
	}
	struct Row
	{
		int sym;
		const char* name;
		const char* bytes;
	};
#define VP_MUSIC_THEME_ROW(sym, name, bytes) {VPX_##sym, name, bytes},
	static const Row kRows[] = {VP_MUSIC_THEME_PATTERNS(VP_MUSIC_THEME_ROW)};
#undef VP_MUSIC_THEME_ROW
	for (size_t i = 0; i < sizeof(kRows) / sizeof(kRows[0]); ++i)
	{
		VpExePatternResult r;
		if (ProxyExe::CheckPattern(build, base, kRows[i].sym, kRows[i].bytes, &r)) continue;
		g_ltArm = kArmOff;
		if (!ProxyExe::Va(build, kRows[i].sym))
			ProxyRtInt::Log("leader war theme: off: %s", ProxyExe::NotCarried(why, sizeof(why), "", build, kRows[i].sym));
		else
			ProxyRtInt::Log("leader war theme: off: the pattern \"%s\" does not match on %s (%s at +%d)", kRows[i].name,
			                VpExeBuildLabel(build), r.reason, r.offset);
		return false;
	}
	const size_t music = ProxyExe::Addr(build, VPX_pxa_audio_system, base) + kMusicInAudio;
	if (!ThemeData(base, music))
	{
		g_ltArm = kArmOff;
		ProxyRtInt::Log("leader war theme: off: the music object does not lie in the EXE's writable data on %s",
		                VpExeBuildLabel(build));
		return false;
	}
	g_ltMusic = music;
	g_ltBase = base;
	g_ltArm = kArmOn;
	ProxyRtInt::Log("leader war theme: on: %s; when a war begins (GetAtWarCount(false) from 0 to above 0 for a playlist block "
	                "already seen) the active leader's war theme plays next (data writes only: the music object's +0x40 = 1 and "
	                "+0x1C = 0 in the EXE's .data; no code write; one line per war; ticket 5549)", VpExeBuildLabel(build));
	return true;
}

int PollLeaderTheme(int answer)
{
	if (g_ltArm != kArmOn) return kThemeNone;
	unsigned blk = 0, wb = 0, player = 0;
	if (!SafeU32(g_ltMusic + kOffBlock, &blk) || !blk) return kThemeNone;
	// a block that cannot be read (freed at a game's end, the pointer not yet cleared): nothing recorded, nothing written
	if (!SafeU32(blk + kBlkWar + kListBegin, &wb)) return kThemeNone;
	++g_ltPolls;
	++g_ltClock;
	const int atWar = answer > 0 ? 1 : 0;
	ThemeBlock* e = NULL;
	for (unsigned i = 0; i < g_ltUsed && !e; ++i)
		if (g_ltBlocks[i].block == blk) e = &g_ltBlocks[i];
	if (!e || e->warBegin != wb)
	{
		if (!e)
		{
			if (g_ltUsed < kThemeBlocks) e = &g_ltBlocks[g_ltUsed++];
			else
			{
				e = &g_ltBlocks[0];
				for (unsigned i = 1; i < kThemeBlocks; ++i)
					if ((unsigned)(g_ltClock - g_ltBlocks[i].seen) > (unsigned)(g_ltClock - e->seen)) e = &g_ltBlocks[i];
			}
		}
		e->block = blk;
		e->warBegin = wb;
		e->atWar = atWar;
		e->seen = g_ltClock;
		++g_ltFirst;
		return kThemeFirstSight;
	}
	const int was = e->atWar;
	e->atWar = atWar;
	e->seen = g_ltClock;
	if (was || !atWar) return kThemeNone;
	if (!SafeU32(blk + kBlkWar + kListPlayer, &player)) player = (unsigned)-1;
	const int now = ThemeByte(g_ltMusic);
	if (now > 0)
	{
		++g_ltPending;
		ProxyRtInt::Log("leader war theme: a war began (GetAtWarCount(false) 0 -> %d, player %d's playlist): the leader's theme "
		                "is due already (+0x40 is 1: the game's start or load, or an earlier war's theme not yet played); "
		                "nothing written", answer, (int)player);
		return kThemePending;
	}
	// the previous poll's at-war byte 0: the war test sets +0x41 and the track start follows in this call
	unsigned prev = 0xFFFFFFFFu;
	const bool atOnce = SafeU32(blk + kBlkAtWar, &prev) && ((prev >> 8) & 0xFF) == 0;
	if (now < 0 || !WriteTheme(g_ltMusic, atOnce))
	{
		++g_ltUnwritable;
		ProxyRtInt::Log("leader war theme: a war began (GetAtWarCount(false) 0 -> %d, player %d's playlist): the music object's "
		                "+0x40 is not %s; nothing written", answer, (int)player, now < 0 ? "readable" : "writable");
		return kThemeUnwritable;
	}
	++g_ltWrote;
	if (atOnce) ++g_ltCleared;
	ProxyRtInt::Log("leader war theme: a war began (GetAtWarCount(false) 0 -> %d, player %d's playlist): the active leader's "
	                "war theme plays next (the music object's +0x40 = 1%s)", answer, (int)player,
	                atOnce ? ", +0x1C = 0" : "; the track playing now goes on first");
	return kThemeWrote;
}

void SetLeaderThemeLive(bool on) { InterlockedExchange(&g_ltWant, on ? 1 : 0); }

int TakeLeaderThemeLive(size_t base)
{
	const LONG want = InterlockedExchange(&g_ltWant, -1);
	if (want < 0) return kLiveNone;
	if (want == 0)
	{
		const bool was = g_ltArm == kArmOn;
		const bool due = was && ThemeByte(g_ltMusic) > 0;
		g_ltArm = kArmOff;
		ProxyRtInt::Log("options: live: [Extras] LeaderWarThemeAtWar = 0 applied: %s%s (ticket 5924)",
		                was ? "a war that begins from now on starts with the war songs, as in the game" : "it was not running",
		                due ? "; a leader's theme is due already (+0x40 is 1) and still plays once" : "");
		return kLiveOff;
	}
	if (g_ltArm == kArmOn)
	{
		ProxyRtInt::Log("options: live: [Extras] LeaderWarThemeAtWar = 1 applied: it runs already (ticket 5924)");
		return kLiveOn;
	}
	g_ltArm = kArmNone;
	if (!ArmLeaderTheme(base, true, NULL))
	{
		ProxyRtInt::Log("options: LOUD: live: [Extras] LeaderWarThemeAtWar = 1 NOT applied: the extra cannot run on this EXE "
		                "(the \"leader war theme: off\" line above) (ticket 5924)");
		return kLiveFailed;
	}
	ForgetThemeBlocks();  // the answers of before the switch-off are old: this poll is a first sight, as a start's first poll
	ProxyRtInt::Log("options: live: [Extras] LeaderWarThemeAtWar = 1 applied: armed; the next war that begins plays the theme, one "
	                "that runs already does not (ticket 5924)");
	return kLiveOn;
}

LeaderThemeCounters ReadLeaderTheme()
{
	LeaderThemeCounters c;
	c.polls = g_ltPolls;
	c.firstSights = g_ltFirst;
	c.wrote = g_ltWrote;
	c.cleared = g_ltCleared;
	c.pending = g_ltPending;
	c.unwritable = g_ltUnwritable;
	return c;
}
// ---- LeaderWarThemeAtWar end

// ---- FixMusicKeptSound begin (ticket 5874; what and why: proxy_music_state.h, exe-audio.md 15.8.9). The fail-first run
// server/evidence/5874/failfirst_5874.py replaces the text from this line to the "FixMusicKeptSound end" line by a
// stand-in.
namespace
{
int g_ksArm = kArmNone;
size_t g_ksPlayerSlot = 0;
bool g_ksOff = false;          // off for the session: the player's lock was not as expected (ticket 5924)
volatile LONG g_ksWant = -1;   // a live change for the music's thread: -1 none, 0 off, 1 on (SetKeptSoundLive)
KeptSoundCounters g_ks;        // the session's totals
// The kept sound seen now (0 = none) since g_ksSince, and its own counts (the let-go line's numbers).
unsigned g_ksObj = 0, g_ksSince = 0;
long g_epPolls = 0, g_epResumable = 0, g_epOrphaned = 0, g_epSawFree = 0, g_epRetaken = 0, g_epBusy = 0, g_epOwn = 0,
     g_epChanged = 0, g_epUnwritable = 0, g_epLive = 0;
unsigned g_ksNoted = 0;        // the object of the last one-line-per-object line (unwritable, current)

void ResetKeptSound()
{
	g_ksArm = kArmNone;
	g_ksPlayerSlot = 0;
	g_ksOff = false;   // ticket 5924
	g_ksWant = -1;
	memset(&g_ks, 0, sizeof(g_ks));
	g_ksObj = g_ksSince = 0;
	g_epPolls = g_epResumable = g_epOrphaned = g_epSawFree = g_epRetaken = g_epBusy = g_epOwn = g_epChanged = g_epUnwritable =
	    g_epLive = 0;
	g_ksNoted = 0;
}

void BeginEpisode(unsigned obj, unsigned now)
{
	g_ksObj = obj;
	g_ksSince = now;
	g_epPolls = g_epResumable = g_epOrphaned = g_epSawFree = g_epRetaken = g_epBusy = g_epOwn = g_epChanged = g_epUnwritable =
	    g_epLive = 0;
	++g_ks.episodes;
}

// The let-go line of the kept sound seen until now; no episode: nothing.
void EndEpisode(const char* how, unsigned now)
{
	if (!g_ksObj) return;
	ProxyRtInt::Log("music kept sound: let go of 0x%08X by %s after %.1f s: polls %ld, resumable %ld, orphaned %ld, saw free %ld, "
	                "retaken %ld, busy %ld, own lock %ld, changed %ld, unwritable %ld, live %ld (forgotten so far: %ld)",
	                g_ksObj, how, (double)(unsigned)(now - g_ksSince) / 1000.0, g_epPolls, g_epResumable, g_epOrphaned,
	                g_epSawFree, g_epRetaken, g_epBusy, g_epOwn, g_epChanged, g_epUnwritable, g_epLive, g_ks.cleared);
	if (g_ksNoted == g_ksObj) g_ksNoted = 0;
	g_ksObj = 0;
}

// The player's lock looks like a critical section (proxy_music_state.h says what is asked); false with why filled.
bool LockLooksRight(size_t cs, char* why, size_t cap)
{
	unsigned f[4] = {0, 0, 0, 0};
	for (unsigned i = 0; i < 4; ++i)
		if (!SafeU32(cs + 4 * i, &f[i]))
		{
			_snprintf_s(why, cap, _TRUNCATE, "the player's lock at +0x%X is not readable", kOffPlayerLock);
			return false;
		}
	const unsigned dbg = f[kCsDebugInfo / 4];
	const int lockCount = (int)f[kCsLockCount / 4], recursion = (int)f[kCsRecursion / 4];
	unsigned back = 0;
	const bool dbgOk = dbg == 0xFFFFFFFFu || (dbg >= 0x10000 && SafeU32(dbg + 4, &back) && back == (unsigned)cs);
	if (dbgOk && lockCount >= -0x100000 && lockCount <= 0x10000 && recursion >= 0 && recursion <= 0x10000) return true;
	_snprintf_s(why, cap, _TRUNCATE,
	            "the player's lock at +0x%X does not look like a critical section (DebugInfo 0x%08X%s, LockCount %d, "
	            "RecursionCount %d)", kOffPlayerLock, dbg, dbgOk ? "" : ": neither -1 nor a block pointing back at the lock",
	            lockCount, recursion);
	return false;
}

// The two fields are in committed memory that may be written and is not executed (the player's heap object).
bool PlayerFieldsWritable(size_t player)
{
	const size_t end = player + kOffPlayerKeptIndex + 4;
	for (size_t at = player + kOffPlayerKept; at < end;)
	{
		MEMORY_BASIC_INFORMATION mi;
		if (VirtualQuery((const void*)at, &mi, sizeof(mi)) != sizeof(mi) || mi.State != MEM_COMMIT ||
		    (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) || (mi.Protect & 0xFF) != PAGE_READWRITE)
			return false;
		at = (size_t)mi.BaseAddress + mi.RegionSize;
	}
	return true;
}

// TryEnterCriticalSection behind SEH: 1 entered, 0 not free, -1 a fault.
int TryLock(size_t cs)
{
	int r = -1;
	__try
	{
		r = TryEnterCriticalSection(reinterpret_cast<CRITICAL_SECTION*>(cs)) ? 1 : 0;
	}
	__except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH)
	{
		r = -1;
	}
	return r;
}

// The kept object is the player's current sound and not ended (its +0x28 = 0): the state the guard leaves alone.
bool KeptIsLiveCurrent(size_t player, unsigned kept)
{
	unsigned cur = 0, ending = 1;
	return SafeU32(player + kOffPlayerCurrent, &cur) && cur == kept && SafeU32(kept + kObjEnding, &ending) &&
	       (ending & 0xFF) == 0;
}

// Under the lock: everything again, then the writes. A KeptResult (kKeptCleared, kKeptChanged, kKeptCurrent or
// kKeptUnwritable).
int ClearUnderLock(size_t player, unsigned kept)
{
	int r = kKeptChanged;
	__try
	{
		unsigned now = 0, index = 0;
		if (!SafeU32(player + kOffPlayerKept, &now) || now != kept || !SafeU32(player + kOffPlayerKeptIndex, &index) ||
		    index != 0xFFFFFFFFu)
			r = kKeptChanged;
		else if (KeptIsLiveCurrent(player, kept))
			r = kKeptCurrent;
		else if (!PlayerFieldsWritable(player))
			r = kKeptUnwritable;
		else
		{
			*reinterpret_cast<volatile unsigned*>(player + kOffPlayerKept) = 0;
			*reinterpret_cast<volatile unsigned*>(player + kOffPlayerKeptIndex) = 0xFFFFFFFFu;
			r = kKeptCleared;
		}
	}
	__except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH)
	{
		r = kKeptUnwritable;
	}
	return r;
}

// The static object at addr .. addr + n lies in committed memory of the image at base.
bool InImage(size_t base, size_t addr, size_t n)
{
	for (size_t at = addr; at < addr + n;)
	{
		MEMORY_BASIC_INFORMATION mi;
		if (VirtualQuery((const void*)at, &mi, sizeof(mi)) != sizeof(mi) || mi.State != MEM_COMMIT ||
		    (size_t)mi.AllocationBase != base)
			return false;
		at = (size_t)mi.BaseAddress + mi.RegionSize;
	}
	return true;
}

// One line per object for the states that write nothing and would repeat every poll.
void NoteOnce(unsigned kept, const char* what)
{
	if (g_ksNoted == kept) return;
	g_ksNoted = kept;
	ProxyRtInt::Log("music kept sound: the kept sound 0x%08X %s; nothing written", kept, what);
}
}  // namespace

bool ArmKeptSound(size_t base, bool keyOn, const char* offWhy)
{
	if (g_ksArm != kArmNone) return g_ksArm == kArmOn;
	if (!keyOn)
	{
		g_ksArm = kArmOff;
		ProxyRtInt::Log("music kept sound: off: %s", offWhy && offWhy[0] ? offWhy : "FixMusicKeptSound is not in effect");
		return false;
	}
	char why[300];
	uint32_t stamp = 0, size = 0;
	const int build = ProxyExe::BuildOfImage(base, &stamp, &size);
	if (build == kVpExeBuildUnknown)
	{
		g_ksArm = kArmOff;
		ProxyRtInt::Log("music kept sound: off: %s", ProxyExe::UnknownBuild(why, sizeof(why), "", stamp, size));
		return false;
	}
	if (!ProxyExe::Va(build, VPX_pxa_music_player))
	{
		g_ksArm = kArmOff;
		ProxyRtInt::Log("music kept sound: off: %s", ProxyExe::NotCarried(why, sizeof(why), "", build, VPX_pxa_music_player));
		return false;
	}
	struct Row
	{
		int sym;
		const char* name;
		const char* bytes;
	};
#define VP_MUSIC_KEPT_ROW(sym, name, bytes) {VPX_##sym, name, bytes},
	static const Row kRows[] = {VP_MUSIC_KEPT_PATTERNS(VP_MUSIC_KEPT_ROW)};
#undef VP_MUSIC_KEPT_ROW
	for (size_t i = 0; i < sizeof(kRows) / sizeof(kRows[0]); ++i)
	{
		VpExePatternResult r;
		if (ProxyExe::CheckPattern(build, base, kRows[i].sym, kRows[i].bytes, &r)) continue;
		g_ksArm = kArmOff;
		if (!ProxyExe::Va(build, kRows[i].sym))
			ProxyRtInt::Log("music kept sound: off: %s", ProxyExe::NotCarried(why, sizeof(why), "", build, kRows[i].sym));
		else
			ProxyRtInt::Log("music kept sound: off: the pattern \"%s\" does not match on %s (%s at +%d)", kRows[i].name,
			                VpExeBuildLabel(build), r.reason, r.offset);
		return false;
	}
	const size_t slot = ProxyExe::Addr(build, VPX_pxa_music_player, base);
	if (!InImage(base, slot, 4))
	{
		g_ksArm = kArmOff;
		ProxyRtInt::Log("music kept sound: off: the music player's pointer does not lie in the EXE's image on %s",
		                VpExeBuildLabel(build));
		return false;
	}
	g_ksPlayerSlot = slot;
	g_ksArm = kArmOn;
	ProxyRtInt::Log("music kept sound: on: %s; when the music player keeps a sound it can no longer resume (+0x10 set, +0x14 = "
	                "-1: orphaned) the mend clears +0x10 (data writes only: the player's +0x10 = 0 and +0x14 = -1, what its "
	                "full stop leaves, under the player's own lock taken with TryEnterCriticalSection, never a wait; the pool "
	                "not read; no code write; one let-go line per kept sound; ticket 5874)", VpExeBuildLabel(build));
	return true;
}

int PollKeptSound(unsigned now)
{
	if (g_ksArm != kArmOn) return kKeptNone;
	unsigned player = 0, kept = 0, index = 0;
	if (!SafeU32(g_ksPlayerSlot, &player) || !player)
	{
		EndEpisode("no player", now);
		return kKeptNone;
	}
	++g_ks.polls;
	if (!SafeU32(player + kOffPlayerKept, &kept)) return kKeptNone;
	if (g_ksObj && kept != g_ksObj)
	{
		++(kept ? g_ks.exeAnother : g_ks.exeCleared);
		EndEpisode(kept ? "the EXE: another kept" : "the EXE: cleared", now);
	}
	if (!kept) return kKeptNone;
	if (!SafeU32(player + kOffPlayerKeptIndex, &index)) return kKeptNone;
	// the same object orphaned before and resumable now: the pool handed it out again and the EXE kept it anew
	if (g_ksObj && g_epOrphaned && index != 0xFFFFFFFFu)
	{
		++g_ks.exeAnother;
		EndEpisode("the EXE: another kept", now);
	}
	if (!g_ksObj) BeginEpisode(kept, now);
	++g_epPolls;
	unsigned place = 0, ending = 0;
	const bool placeRead = SafeU32(kept + kObjPlace, &place), endingRead = SafeU32(kept + kObjEnding, &ending);
	if (placeRead && place == 0xFFFFFFFFu)
	{
		++g_epSawFree;
		++g_ks.sawFree;
	}
	if (index != 0xFFFFFFFFu)
	{
		// a leader screen's keep (a resume still possible): as the game
		++g_epResumable;
		++g_ks.resumable;
		return kKeptResumable;
	}
	++g_epOrphaned;
	++g_ks.orphaned;
	if (placeRead && place != 0xFFFFFFFFu && endingRead && (ending & 0xFF) == 0)
	{
		++g_epRetaken;
		++g_ks.retaken;
	}
	if (KeptIsLiveCurrent(player, kept))
	{
		++g_ks.current;
		NoteOnce(kept, "is orphaned (+0x14 = -1) but is the current sound and not ended (the code never leaves this)");
		return kKeptCurrent;
	}
	const size_t cs = player + kOffPlayerLock;
	char why[300];
	if (!LockLooksRight(cs, why, sizeof(why)))
	{
		g_ksArm = kArmOff;
		g_ksOff = true;
		ProxyRtInt::Log("music kept sound: off for this session: %s; nothing written", why);
		return kKeptLayout;
	}
	unsigned owner = 0;
	if (SafeU32(cs + kCsOwner, &owner) && owner == GetCurrentThreadId())
	{
		++g_epOwn;
		++g_ks.own;
		return kKeptOwn;
	}
	const int locked = TryLock(cs);
	if (locked < 0)
	{
		g_ksArm = kArmOff;
		g_ksOff = true;
		ProxyRtInt::Log("music kept sound: off for this session: TryEnterCriticalSection on the player's lock faulted; "
		                "nothing written");
		return kKeptLayout;
	}
	if (!locked)
	{
		++g_epBusy;
		++g_ks.busy;
		return kKeptBusy;
	}
	const int r = ClearUnderLock(player, kept);
	LeaveCriticalSection(reinterpret_cast<CRITICAL_SECTION*>(cs));
	if (r == kKeptChanged)
	{
		++g_epChanged;
		++g_ks.changed;
		return r;
	}
	if (r == kKeptCurrent)
	{
		++g_ks.current;
		NoteOnce(kept, "is orphaned (+0x14 = -1) but is the current sound and not ended (the code never leaves this)");
		return r;
	}
	if (r == kKeptUnwritable)
	{
		++g_epUnwritable;
		++g_ks.unwritable;
		NoteOnce(kept, "is orphaned, but the player's +0x10 is not writable");
		return r;
	}
	++g_ks.cleared;
	if (endingRead && (ending & 0xFF) == 0 && placeRead && place != 0xFFFFFFFFu)
	{
		++g_epLive;
		++g_ks.live;
	}
	EndEpisode("the mend", now);
	return kKeptCleared;
}

void SetKeptSoundLive(bool on) { InterlockedExchange(&g_ksWant, on ? 1 : 0); }

int TakeKeptSoundLive(size_t base, unsigned now)
{
	const LONG want = InterlockedExchange(&g_ksWant, -1);
	if (want < 0) return kLiveNone;
	if (want == 0)
	{
		const bool was = g_ksArm == kArmOn;
		if (was) EndEpisode("nobody: switched off", now);  // its let-go line; the EXE still names it, as without the mend
		g_ksArm = kArmOff;
		ProxyRtInt::Log("options: live: [Extras] FixMusicKeptSound = 0 applied: %s (ticket 5924)",
		                was ? "a kept sound is left as the game leaves it from now on" : "it was not running");
		return kLiveOff;
	}
	if (g_ksOff)
	{
		ProxyRtInt::Log("options: LOUD: live: [Extras] FixMusicKeptSound = 1 NOT applied: a check of the player's lock failed "
		                "earlier in this session (its line above): the fix stays off until the next start (ticket 5924)");
		return kLiveFailed;
	}
	if (g_ksArm == kArmOn)
	{
		ProxyRtInt::Log("options: live: [Extras] FixMusicKeptSound = 1 applied: it runs already (ticket 5924)");
		return kLiveOn;
	}
	g_ksArm = kArmNone;
	if (!ArmKeptSound(base, true, NULL))
	{
		ProxyRtInt::Log("options: LOUD: live: [Extras] FixMusicKeptSound = 1 NOT applied: the fix cannot run on this EXE (the "
		                "\"music kept sound: off\" line above) (ticket 5924)");
		return kLiveFailed;
	}
	ProxyRtInt::Log("options: live: [Extras] FixMusicKeptSound = 1 applied: armed; this poll looks at the kept sound (ticket 5924)");
	return kLiveOn;
}

KeptSoundCounters ReadKeptSound()
{
	return g_ks;
}
// ---- FixMusicKeptSound end
}  // namespace ProxyMusicState

#ifndef VP_MUSIC_STATE_OFFLINE
#include "proxy_rt_internal.h"
#include "proxy_ifaces.gen.h"
#include "vp64_options.h"   // ticket 5548: [Extras] WarSongsOnly (ProxyRtInt::ProxyOptions)

namespace ProxyMusicState
{
// Ticket 5548: arms the extra once from the options in force (the effective state: EnableVisualAdditions and the key),
// then one poll.
void OnAtWarPoll()
{
	static bool armed = false;
	if (!armed)
	{
		armed = true;
		if (g_wsWant >= 0) ArmWarSongs(reinterpret_cast<size_t>(GetModuleHandleA(NULL)), g_wsWant == 1,  // ticket 5670
		                               "WarSongsOnly: off by a live change before the first poll");
		const Vp64Opt::Options& o = ProxyRtInt::ProxyOptions();
		const Vp64Opt::ExtraState e = o.Extra(Vp64Opt::kWarSongsOnly);
		char why[300];
		why[0] = 0;
		if (!e.on) Vp64Opt::DescribeExtra(o, Vp64Opt::kWarSongsOnly, why, sizeof(why));
		ArmWarSongs(reinterpret_cast<size_t>(GetModuleHandleA(NULL)), e.on, why);  // a no-op after the line above
	}
	TakeWarSongsLive(reinterpret_cast<size_t>(GetModuleHandleA(NULL)));  // ticket 5670: a live change first
	PollWarSongs();
}

// Ticket 5549: arms the extra once from the boot's options at the first poll (the effective state: EnableVisualAdditions
// and the key), then takes a live change (ticket 5924), then one poll with this answer.
void OnLeaderThemePoll(int answer)
{
	static bool armed = false;
	if (!armed)
	{
		armed = true;
		const Vp64Opt::Options& o = ProxyRtInt::ProxyOptions();
		const Vp64Opt::ExtraState e = o.Extra(Vp64Opt::kLeaderWarThemeAtWar);
		char why[300];
		why[0] = 0;
		if (!e.on) Vp64Opt::DescribeExtra(o, Vp64Opt::kLeaderWarThemeAtWar, why, sizeof(why));
		ArmLeaderTheme(reinterpret_cast<size_t>(GetModuleHandleA(NULL)), e.on, why);
	}
	TakeLeaderThemeLive(reinterpret_cast<size_t>(GetModuleHandleA(NULL)));   // ticket 5924
	PollLeaderTheme(answer);
}

// Ticket 5874: arms the bugfix once from the boot's options at the first poll (the effective state: EnableBugfixes and
// the key), then takes a live change (ticket 5924), then one poll.
void OnKeptSoundPoll()
{
	static bool armed = false;
	if (!armed)
	{
		armed = true;
		const Vp64Opt::Options& o = ProxyRtInt::ProxyOptions();
		const Vp64Opt::ExtraState e = o.Extra(Vp64Opt::kFixMusicKeptSound);
		char why[300];
		why[0] = 0;
		if (!e.on) Vp64Opt::DescribeExtra(o, Vp64Opt::kFixMusicKeptSound, why, sizeof(why));
		ArmKeptSound(reinterpret_cast<size_t>(GetModuleHandleA(NULL)), e.on, why);
	}
	const unsigned now = GetTickCount();
	TakeKeptSoundLive(reinterpret_cast<size_t>(GetModuleHandleA(NULL)), now);   // ticket 5924
	PollKeptSound(now);
}
}  // namespace ProxyMusicState

// ICvTeam1::GetAtWarCount (slot 3, engine -> DLL; the EXE's only call site is the music manager's war test, 0x640750 in
// build 4390913, with false and the active team [C exe-audio.md 15.2]). The generated body unchanged; the answer noted.
// Ticket 5548: then, for the music's call (false), the WarSongsOnly poll (on the music's thread, before the war test
// points the music at a list: exe-audio.md 15.8.3). Ticket 5549: then the LeaderWarThemeAtWar poll with the answer (the
// same thread, before the war test writes the at-war byte and before a track is picked: exe-audio.md 15.8.4). Ticket
// 5874: then the FixMusicKeptSound poll (the same thread, before a track is picked: exe-audio.md 15.8.9).
int ProxyHook_ICvTeam1_GetAtWarCount(const Proxy_ICvTeam1& self, bool bIgnoreMinors)
{
	const int r = ProxyFwd_ICvTeam1_GetAtWarCount(self, bIgnoreMinors);
	ProxyMusicState::NoteAtWarCount(bIgnoreMinors, r, GetTickCount());
	if (!bIgnoreMinors)
	{
		ProxyMusicState::OnAtWarPoll();
		ProxyMusicState::OnLeaderThemePoll(r);
		ProxyMusicState::OnKeptSoundPoll();
	}
	return r;
}
#endif  // VP_MUSIC_STATE_OFFLINE
