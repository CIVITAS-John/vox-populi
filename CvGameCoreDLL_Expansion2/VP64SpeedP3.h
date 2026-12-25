// VP64SpeedP3.h: the tactical-AI package of the x64 speedup work (c5-64bit-patch, tickets 4809 and 5321, epics 0504/0562).
// x64 fork only. Include it ONLY inside `#if defined(VP64_SPEED_P3)`: with the define off it must not be seen.
// A .cpp that counts or checks includes VP64SpeedVerify.h before it.
//
// Items (research/08-performance/speedup-p3-tactical.md): TA14 (the unread citadel scan skipped, its one side effect
// replayed), MB2 (the simulation pools keep their buffers across a player change, under a cap), A5 (the camp search
// skipped when no revealed, embark-free route joins the unit to the camp), and on VP 5.5 (section 7 of the note): MB1
// (a wipe that does run wipes only the slots used since the last wipe), TA2 (the distance-to-target lookups read two
// dense per-plot arrays), TA17 (no lock hand-over in the tactical searches on the headless host), and TA11 (a unit's
// candidate moves reused inside one simulation when every input of the earlier call repeats exactly; its own
// define). VX4's plot score type (TacticalPlotScores) is now part of CvTacticalAI.h.
//
// Defines:
//   VP64_SPEED_P3                the package (product form: no file, no lock)
//   VP64_SPEED_P3_TA11           TA11 (with VP64_SPEED_P3; the verify, spoil and spoil-every modes cover it too)
//   VP64_SPEED_P3_TA17           TA17 (with VP64_SPEED_P3; only the headless host is changed by it, the client never)
//   VP64_SPEED_P3_STATS          the counters (VP64SpeedTotals.csv through VP64SpeedVerify.h's logger) and MB2's row
//                                file VP64P3Mb2.csv; any verify, spoil, diagnosis, exercise or count define implies it
//   VP64_SPEED_P3_VERIFY         every kept or skipped answer is compared with the original, which is played
//   VP64_SPEED_P3_SPOIL=<n>      the negative control: the n-th fast answer made wrong (a verify run must catch it)
//   VP64_SPEED_P3_SPOIL_EVERY=<n> every n-th fast answer wrong, verify off (the identity job's negative test)
//   VP64_SPEED_P3_DIAG           (verify builds) the path behind a wrong A5 skip, plot by plot
//   VP64_SPEED_P3_TA14_FORCE_DIRTY=<n> exercise of TA14's guard: every n-th first scan finds the map dirty
//   VP64_SPEED_P3_COUNT          the counting build of TA11 and DG8 (repeated inputs inside one simulation; TA11's
//                                exact repeats checked against the original; the output is the build without TA11's)
//   VP64_SPEED_P3_MB2_CAP_MB=<n> MB2's cap on the tactical pool's kept buffers, MiB (source default below)
#pragma once
#ifndef VP64_SPEED_P3_H
#define VP64_SPEED_P3_H

#include <cstring>

#if defined(VP64_SPEED_P3_STATS) || defined(VP64_SPEED_P3_VERIFY) || defined(VP64_SPEED_P3_SPOIL) || \
	defined(VP64_SPEED_P3_SPOIL_EVERY) || defined(VP64_SPEED_P3_DIAG) || defined(VP64_SPEED_P3_TA14_FORCE_DIRTY) || \
	defined(VP64_SPEED_P3_COUNT)
#  define VP64_SPEED_P3_STATS_ON 1
#  define VP64_P3_COUNT(pkg, site) VP64_SPEED_CHECK(pkg, site, 0, 0)
#else
#  define VP64_SPEED_P3_STATS_ON 0
#  define VP64_P3_COUNT(pkg, site) ((void)0)
#endif

// TA11's recorder (CvTacticalAI.cpp): in the TA11 builds and in the counting build
#if defined(VP64_SPEED_P3_TA11) || defined(VP64_SPEED_P3_COUNT)
#  define VP64_SPEED_P3_TA11_REC 1
#endif
#if defined(VP64_SPEED_P3_TA11) && defined(VP64_SPEED_P3_COUNT)
#  error "VP64_SPEED_P3_COUNT counts the build without TA11's reuse: do not define both"
#endif

// MB2's cap, MiB (32 until 2026-11-19: 16 cost no measurable time on H and kept 5.6 MB less, speedup-p3-tactical.md
// 6.5). The user's define is read here and never defined by this header, so VP64SpeedInfo.txt (VP64SpeedVerify.h) can
// tell a -D value from the source default in every translation unit.
#if defined(VP64_SPEED_P3_MB2_CAP_MB)
#  define VP64P3_MB2_CAP_MIB (VP64_SPEED_P3_MB2_CAP_MB)
#else
#  define VP64P3_MB2_CAP_MIB 16
#endif

// TA17: true when the DLL runs in the server's headless mode, where no ui thread waits for the game-core lock: the
// server process (VP64Server.exe, or server.exe in older builds) started without --remote (server/src/srv_main.cpp:
// remote mode, the one with the EXE's ui thread, is chosen by that argument alone). Any other host, or a command
// line that cannot be read, counts as not headless, so the hand-over stays. Read once; constant afterwards. Its own
// define: without it P3 keeps every hand-over on every host, as the client does.
#if defined(VP64_SPEED_P3_TA17)
inline bool VP64P3ComputeHeadlessHost()
{
	char szPath[MAX_PATH];
	const DWORD n = GetModuleFileNameA(NULL, szPath, MAX_PATH);
	if (n == 0 || n >= MAX_PATH)
		return false;
	const char* szName = strrchr(szPath, '\\');
	szName = szName ? szName + 1 : szPath;
	// Vox Deorum: the server program is VP64Server.exe since ticket 5135
	if (_stricmp(szName, "VP64Server.exe") != 0 && _stricmp(szName, "server.exe") != 0)
		return false;
	const char* szCmd = GetCommandLineA();
	if (szCmd == NULL)
		return false;
	return strstr(szCmd, "--remote") == NULL;
}
inline bool VP64P3HeadlessHost()
{
	static const bool s_bHeadless = VP64P3ComputeHeadlessHost();
	return s_bHeadless;
}
#endif

#endif // VP64_SPEED_P3_H
