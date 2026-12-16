// proxy_music_state.h - the EXE's in-game music state in vpproxy.log (ticket 5525, fork #83 follow-up of 5523). Own code
// (GPL-3.0-or-later). Written 2026-12-12 for this repository.
//
// Why [C, research/02-exe-internals/exe-audio.md 15]: the EXE's in-game music manager picks the Peace or War playlist
// from one answer, the DLL's ICvTeam1::GetAtWarCount(false) for the active team, asked once a second from the music
// object's tick unless a byte of the music object (+0x28, "the poll gate") or a byte of the App (+0x13B0) skips the poll.
// A player's report (fork #83: no war songs on the patch) was not reproduced on Windows (5523). This file makes a player's
// Logs/VP64 say what the EXE saw: once a minute and on every change, one line with the music object's at-war byte, the
// list in use, the leader-screen player, the two gates, and the last GetAtWarCount(false) answer the proxy forwarded
// (with the calls counted since the previous line: 0 calls with the gate set is the poll stopped).
//
// Reads only: no byte of the EXE is written (D228), nothing is called in the EXE, no option (D255: nothing the player sees
// or hears changes). The audio system's static object is exebuild/symbols/proxy.tsv's pxa_audio_system (a .data row,
// carried by its references), the App pointer shell.tsv's cam_app. Off, with one line, on an EXE build the patch does not
// know or a build that does not carry either symbol. Every read is behind VirtualQuery and SEH (a stale playlist pointer
// after a game ends reads as "not readable", never as a fault). Layout (offsets from the music object, which is the audio
// object + 0x18): +0x10 the list in use, +0x14 the playlist block (0 outside a game), +0x28 the poll gate, +0x2C the poll
// timer (s), +0x30 the wait before the next track (s), +0x38 the leader-screen player (-1 otherwise), +0x40..+0x48 flags
// (+0x40 play the leader's theme next, +0x41 the war state changed, +0x46 waiting for the next track). The block: the peace
// list at +0x08, the war list at +0x40 (0x38 bytes each; +0x30 the player whose civilization names the songs, the byte
// +0x34 1 for the war list), the at-war byte at +0x78, the previous poll's at +0x79.
//
// The tick runs from the proxy's Update hook (proxy_update.cpp BeforeUpdate: the EXE's game-core thread, proxy-design.md
// 24.1; the music's own tick runs on the main thread, so a read is a snapshot taken beside it: fields may be a poll apart,
// and a playlist block freed at a game's end reads as "not readable"); a read every kCheckMs, a line on a change of the
// state (timers and flags excluded) or kLineMs after the previous line. The GetAtWarCount hook runs on the music's thread
// (the counters are interlocked). Built offline for the unit test with VP_MUSIC_STATE_OFFLINE (proxy/tests/music_state): everything
// but the GetAtWarCount hook and the product's binding to the running EXE.
#ifndef PROXY_MUSIC_STATE_H
#define PROXY_MUSIC_STATE_H

#include <stddef.h>

namespace ProxyMusicState
{
const unsigned kCheckMs = 250;    // a read of the state at most this often
const unsigned kLineMs = 60000;   // a line at least this often while in a game (once a minute)

// The music object inside the audio system's static object, and the fields read (exe-audio.md 15.1, read in build
// 4390913; the same layout read live on 26577625 by 5523's musicstate.py).
const unsigned kMusicInAudio = 0x18;
const unsigned kOffList = 0x10, kOffBlock = 0x14, kOffGate = 0x28, kOffPoll = 0x2C, kOffWait = 0x30, kOffLeader = 0x38,
               kOffFlags = 0x40, kFlagCount = 9;
const unsigned kBlkPeace = 0x08, kBlkWar = 0x40, kListPlayer = 0x30, kListWarFlag = 0x34, kBlkAtWar = 0x78,
               kBlkPrev = 0x79, kBlkBytes = 0x80;
const unsigned kAppGate = 0x13B0;  // the App's byte that also skips the poll (0x7A1D70)

enum Status
{
	kNotRead = 0,   // no read yet
	kOk,            // the music object and its playlist block were read
	kNoBlock,       // the music object was read; no playlist block (+0x14 = 0: not in a game)
	kUnreadable     // the music object or its block is not readable memory (or a read faulted)
};
enum List
{
	kListNone = 0,  // no block
	kListPeace,     // +0x10 = block + 0x08
	kListWar,       // +0x10 = block + 0x40
	kListOther      // anything else
};

struct Sample
{
	int status;          // Status
	int layoutOk;        // the war list's flag byte (+0x40 + 0x34) is 1 (only with kOk)
	int atWar, prev;     // block +0x78, +0x79 (-1 without a block)
	int list;            // List
	int leader;          // music +0x38
	int gate;            // music +0x28
	int appGate;         // App +0x13B0 (-1 when the App is not readable)
	float poll, wait;    // music +0x2C, +0x30 (not part of a change)
	unsigned char flags[kFlagCount];  // music +0x40..+0x48 (not part of a change)
	int peacePlayer, warPlayer;       // the two lists' +0x30 (-1 without a block)
};

// Reads the state from the music object at `music` (a process address) and the App pointer static at `appPtr` (0 = no
// App: appGate -1). Never faults.
void ReadAt(size_t music, size_t appPtr, Sample* out);
// True when the state a player could hear differs: status, layout, at-war byte, list, leader-screen player, the gates.
bool Changed(const Sample& a, const Sample& b);

// The GetAtWarCount answers the proxy forwarded (the hook, every call; nowMs = GetTickCount()). ignoreMinors false is the
// music's call (the EXE's only call site of the method, 0x640750 in build 4390913).
void NoteAtWarCount(bool ignoreMinors, int answer, unsigned nowMs);
struct WarCount
{
	long calls;           // GetAtWarCount(false) calls since the start
	long callsMinors;     // GetAtWarCount(true) calls since the start
	int last;             // the last GetAtWarCount(false) answer (-1 before the first)
	unsigned lastMs;      // when it came (GetTickCount)
};
WarCount ReadWarCount();

// One line (snprintf semantics): "music state (<why>): ..." with the sample, the last answer and the calls since the
// previous line (callsBefore = the count at that line).
void FormatLine(char* out, size_t cap, const char* why, const Sample& s, const WarCount& w, long callsBefore, unsigned nowMs);

// The binding and the tick. Arm(base): finds the build of the image at base and the two symbols; logs one line ("music
// state: on: ..." or "music state: off: ..."); false when off (every later Tick does nothing). Tick(nowMs): reads at most
// every kCheckMs and logs a line on a change or kLineMs after the previous line. OnUpdate(): the product's call (arms once
// against this process's EXE, then Tick(GetTickCount())).
bool Arm(size_t base);
void Tick(unsigned nowMs);
void OnUpdate();
// For the unit test: back to the state before the first Arm (counters included).
void Reset();
}  // namespace ProxyMusicState

#endif
