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
// or hears changes). (Since ticket 5548 this file also holds [Extras] WarSongsOnly, at the end: with that key in effect,
// data writes into the war playlist's heap vector; the music-state lines stay reads only. Since ticket 5549 also [Extras]
// LeaderWarThemeAtWar, at its end: with that key in effect, two fields of the music object written when a war begins. Since ticket
// 5874 also [Extras] FixMusicKeptSound, at the very end: with that key in effect, two fields of the music player cleared
// under its own lock.) The audio system's static object is exebuild/symbols/proxy.tsv's pxa_audio_system (a .data row,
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
// but the GetAtWarCount hook and the product's binding to the running EXE and to the options (OnAtWarPoll).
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
// For the unit test: back to the state before the first Arm (counters included; the war-songs and leader-theme states of
// below too).
void Reset();

// ============================================================================================================ WarSongsOnly
// [Extras] WarSongsOnly (ticket 5548, fork #83's idea; design research/02-exe-internals/exe-audio.md 15.8.1-15.8.3): with
// the key in effect (a visual addition, kCatVisual, default 0), the war playlist of the current playlist block loses the
// songs whose sound the peace playlist also plays (Indonesia: 44 -> 26, 15.7). DATA WRITES ONLY (D228): the war list's
// heap vector is compacted in place (its entries, its end pointer, its song count +0x14 and its index +0x10); no byte of
// the EXE image is written and nothing of the EXE is called. Key off: nothing is read or written.
//
// Where: the GetAtWarCount hook (its only EXE caller is the music's war test, on the main thread, before the test points
// the music at a list and before a track is picked; every reader and writer of the vector runs on that thread, 15.8.3).
// The filter runs when the block (music +0x14) or the war vector's begin/end differ from what it last left; the list is
// built once per game start or load (15.8.1), so in practice once per load.
//
// From a list entry to its sound (15.8.2): the entry's script id -> the FAudioManager's script map (manager +0x4014, a
// std::map<uint32, handle>: +4 the head node, +8 the size; a node +0 left, +8 right, +0x0C key, +0x10 handle, +0x15 "is
// nil") -> the handle's object (high 16 bits a 0x60-byte slot of the vector at manager +0x3FC4/+0x3FC8, low 16 bits an
// index below the slot's +0x1C into its pointer array at +0x14) -> the script object (+0x30 its id: the layout check;
// +0x08 its sound's handle). Two scripts that name one sound hold the same sound handle, so "shared" is decided on the
// sound handle, never on a name.
//
// Guards, each a vpproxy.log line: the layout checks (a script's +0x30 not its own id, a handle outside its slot's range,
// more than 1 in kGapShare of a list's ids not in the map, a map walk longer than the map's size, a list flag other than
// peace 0 / war 1, a vector that is not whole 8-byte entries or holds more than kMaxSongs, a manager structure that is not
// readable) turn the extra off for the session; fewer than kMinKept songs left keeps that list unchanged; a playlist block
// or vector that is not readable or not writable is left alone until the block or the vector changes. Every read and
// write is behind VirtualQuery and SEH.
//
// An id with no script (ticket 5716): the fill makes one entry per number up to the soundtrack's highest, so a number the
// soundtrack leaves out (AZTEC, INCA, IROQUOIS, MAYA and SHOSHONE have no SONG_<tag>_PEACE_8) is an entry whose id is not
// in the map. It plays nothing. In the peace list it is left out of the set of peace sounds. In the war list it is KEPT:
// it shares no sound with the peace list, and the extra drops shared songs only, so a lookup that missed a real song costs
// nothing; it does not count as a song against kMinKept.
const unsigned kListBegin = 0x04, kListEnd = 0x08, kListCap = 0x0C, kListIndex = 0x10, kListCount = 0x14;
const unsigned kEntryBytes = 8, kEntryId = 4;   // an entry: +0 the list's player, +4 the script id
const unsigned kMgrSlots = 0x3FC4, kMgrScriptMap = 0x4014, kMgrBytes = 0x4020;
const unsigned kMapHead = 0x04, kMapSize = 0x08;
const unsigned kNodeLeft = 0x00, kNodeRight = 0x08, kNodeKey = 0x0C, kNodeValue = 0x10, kNodeIsNil = 0x15, kNodeBytes = 0x18;
const unsigned kSlotBytes = 0x60, kSlotArray = 0x14, kSlotCount = 0x1C;
const unsigned kScriptSound = 0x08, kScriptId = 0x30, kScriptBytes = 0x34;
const unsigned kMinKept = 4;      // fewer kept songs: the list stays as it is (a civilization whose war songs are all shared)
const unsigned kGapShare = 4;     // at most 1 in 4 of a list's ids may have no script (the game's own: 1 of 47)
const unsigned kMaxSongs = 400;   // the fill reserves 100; more is no list of this layout
const unsigned kMaxWalk = 64;     // a red-black tree of 2^32 nodes is at most 64 deep

enum FilterResult
{
	kFilterNone = 0,       // nothing done (the poll: no block, or nothing changed since the last call)
	kFilterWrote,          // the shared songs were dropped
	kFilterNothingShared,  // no war song's sound is in the peace list: nothing written (also an already filtered list)
	kFilterTooFew,         // fewer than kMinKept songs would be left: the list kept
	kFilterUnreadable,     // the block or a vector is not readable or not writable: nothing written
	kFilterLayout          // a layout check failed: nothing written; the poll turns the extra off for the session
};
struct FilterReport
{
	int result;           // FilterResult
	int player;           // the war list's +0x30 (-1 when not read)
	int before, after;    // the war list's songs before and after (after = before unless kFilterWrote)
	int peaceSongs;       // the peace list's songs
	int shared;           // the war songs whose sound the peace list plays
	int peaceNoScript;    // the lists' entries whose id has no script (ticket 5716)
	int warNoScript;
	char why[200];        // kFilterLayout, kFilterUnreadable: the check, one clause
};

// The filter itself, no state: the war list of the playlist block at `block` against its peace list, the FAudioManager
// object at `mgr` (the object, not the pointer). Writes only on kFilterWrote. Never faults.
void FilterBlock(size_t block, size_t mgr, FilterReport* out);
// One line (snprintf semantics) for a report: "war songs only: player 0's war list: 44 -> 26 songs (18 ...)".
void FormatFilterLine(char* out, size_t cap, const FilterReport& r);

// The binding: ArmWarSongs(base, keyOn, offWhy) logs one line: "war songs only: off: <offWhy>" when the key is not in
// effect, "war songs only: off: <build or symbol>" when the EXE build or a symbol (pxa_audio_system, pxa_audio_manager) is
// not known, else "war songs only: on: ..."; false when off (PollWarSongs then does nothing). A second call does nothing.
bool ArmWarSongs(size_t base, bool keyOn, const char* offWhy);
// The hook's call (GetAtWarCount(false), the music's thread): on a new block or a moved war vector, FilterBlock and one
// line (kFilterWrote, kFilterNothingShared, kFilterTooFew, kFilterUnreadable once per block and vector; kFilterLayout once,
// then off). Returns the FilterResult of this call (kFilterNone when nothing was tried).
int PollWarSongs();
struct WarSongsCounters
{
	long polls;       // PollWarSongs calls while on
	long filters;     // FilterBlock calls
	long wrote;       // lists filtered
	bool sessionOff;  // a layout check failed
};
WarSongsCounters ReadWarSongs();
// Ticket 5936, for the options menu: the extra was switched on in this process and cannot run (the EXE build or a symbol is
// not known, or a layout check failed): off until the next start. The music's thread (the EXE's main one); reads two flags.
bool WarSongsGivenUp();
// The product's call from the hook (arms once from VP64Options.ini's WarSongsOnly, then TakeWarSongsLive, then
// PollWarSongs).
void OnAtWarPoll();

// ---- ticket 5670: a live change of [Extras] WarSongsOnly (research/06-tooling-and-workflows/live-options.md 5.2) -------
// The war list is read and written only on the music's thread (15.8.3), so the proxy's apply step only hands the value
// over (SetWarSongsLive, any thread); the music's next poll takes it (TakeWarSongsLive, from OnAtWarPoll before
// PollWarSongs) and logs the "options: live: [Extras] WarSongsOnly = v applied" line, or a LOUD "NOT applied" one.
//   on:  armed as at a start (the build and symbols checked; a layout check failed in this session refuses), and the
//        current war list filtered at that poll, as a start's first poll does;
//   off: disarmed, and the songs this session dropped from the current war list put back after the kept ones (the index
//        and the kept songs' order stay: the song playing is unchanged). Only into the list the filter wrote (same block,
//        same vector, its end where the filter left it); a list built since (a load) is whole already.
enum LiveTake
{
	kLiveNone = 0,    // nothing handed over
	kLiveOn = 1,      // armed (the poll filters)
	kLiveOff = 2,     // disarmed, songs put back (or nothing to put back)
	kLiveFailed = 3   // refused (the LOUD line)
};
void SetWarSongsLive(bool on);
int TakeWarSongsLive(size_t base);
// The put-back alone (the music's thread): 1 = done or nothing to do, 0 = left alone (why in text); *before, *after the
// war list's songs (-1 when nothing was written).
int PutBackWarSongs(char* text, size_t cap, int* before, int* after);
long WarSongsPutBack();   // lists put back so far

// ===================================================================================================== LeaderWarThemeAtWar
// [Extras] LeaderWarThemeAtWar (ticket 5549, fork #83's idea; design research/02-exe-internals/exe-audio.md 15.8.4): with
// the key in effect (a visual addition, kCatVisual, default 0), the active leader's war theme plays once when a war begins,
// as it does after a load at war. Stock plays the player's own leader theme only as the first track after a start or load
// (15.6): the byte music +0x40 ("play the active leader's theme next") is set only by the music object's constructor and
// the game's set-up, and the track start clears it when it plays AS2D_LEADER_MUSIC_<leader>_<PEACE|WAR> by the at-war byte.
// TWO DATA WRITES (D228), both into the music object, which lies in the EXE's .data (the audio system's static object +
// 0x18): +0x40 = 1 and, when the track start follows in the same call, +0x1C = 0; no code byte, nothing of the EXE called.
// Key off: nothing is read or written.
//
// Why +0x1C (the id of the track playing; 2026-12-20, exe-audio.md 15.8.8): when the leader's theme interrupts a track of
// the list in use or the leader's other theme, the EXE keeps the old sound, paused, to resume it after a leader screen.
// Here no resume follows, the EXE's music player never forgets the kept sound, and each later track start ends the pooled
// object it names, which may by then be the new track's own: silence for 20 s, then the next song. With +0x1C = 0 the
// start takes the EXE's plain path: the old track is faded out and nothing is kept. The EXE sees both writes or none: the
// hook runs inside the music's own update, on its thread, before the track start. +0x1C is written first: alone it would
// only mean that the next theme keeps nothing.
//
// Where: the GetAtWarCount hook, the music's own call (false), on the music's thread, before the war test writes the
// at-war byte and before a track is picked (15.2, 15.8.3). The chain after the write (15.8.4): the war test writes the
// byte 1, points the music at the war list and sets +0x41 when the previous poll's byte was 0; the poll then starts the
// next track at once, and that track start sees +0x40, clears it and plays the leader's _WAR theme. Then the war list as
// stock.
//
// The state: per playlist block (music +0x14; one block per alive player, built at each start or load) the last answer
// "at war" (GetAtWarCount(false) > 0). The hook is not reached during a leader screen (the war test asks IsAtWar there),
// so the state is the no-screen state. A block is known by its address AND its war list's vector (block +0x40 + 0x04,
// allocated by each fill), so a load that reuses a block's address is a new block. Rules per poll:
//   - a block (or a block with a new war vector) seen for the first time: the answer recorded, nothing written (a start
//     or a load: the set-up has set +0x40 already);
//   - the previous answer 0 and this one above 0 (a war began): +0x40 = 1 and one line, and +0x1C = 0 when the previous
//     poll's at-war byte (block +0x79) is 0 (then the track start follows at once; otherwise a track goes on playing and
//     keeps its id); when +0x40 is already 1 (the
//     set-up's, or an earlier war's not yet played) nothing is written (one line); when the music object is not
//     writable nothing is written (one line);
//   - anything else: the answer recorded, no line.
// A later peace and a new war play the theme again. Every read and the write behind VirtualQuery and SEH.
// Before the first write the running image is checked once (as proxy_path_markers.h does): a known build, the symbols
// carried, the patterns below, and the music object in memory of the EXE's own image that may be written and not executed
// (its .data); any of them wrong: off for the session with one line. The memory is asked again before each write.
// The run-time guard (exe-build-table.md section 4; exebuild/patterns.txt lists this file). Bytes of build 4390913.
//   pxa_theme_byte:   the track choice's test of +0x40, its clearing, and the block's at-war byte +0x78
//   pxa_track_start:  the track start's compare of +0x1C with the new track, then +0x48 and the list in use +0x10
//   pxa_audio_update: the frame function's call with the audio system's address
#define VP_MUSIC_THEME_PATTERNS(X) \
	X(pxa_theme_byte, "music theme byte", "80 7E 40 00 0F 84 ?? ?? ?? ?? 8B 56 14 C6 46 40 00 0F B6 42 78") \
	X(pxa_track_start, "music track start", "8B 4C 24 14 3B CB 74 ?? 8B 46 1C 3B C1 74 ?? 38 5E 48 74 ?? 8B 4E 10 3B CB 74 ??") \
	X(pxa_audio_update, "audio system update", "B9 R(pxa_audio_system) E8 ?? ?? ?? ?? B9 20 00 00 00 09 8E B4 01 00 00")
const unsigned kOffLeaderTheme = kOffFlags;   // music +0x40: "play the active leader's theme next"
const unsigned kOffTrackId = 0x1C;            // music +0x1C: the script id of the track playing (0 = none)
const unsigned kThemeBlocks = 32;             // playlist blocks remembered (the oldest forgotten first)

enum ThemeResult
{
	kThemeNone = 0,     // off, no block or a block not readable (nothing recorded), or the answer recorded with no line
	kThemeFirstSight,   // a new block or a block's new war vector: the answer recorded, nothing written, no line
	kThemeWrote,        // a war began: +0x40 = 1 written, one line
	kThemePending,      // a war began, +0x40 already 1: nothing written, one line
	kThemeUnwritable    // a war began, the music object not writable: nothing written, one line
};
// The binding: ArmLeaderTheme(base, keyOn, offWhy) logs one line: "leader war theme: off: <offWhy>" when the key is not in
// effect, "leader war theme: off: <build, symbol, pattern or memory>" when a check of the image fails, else "leader war
// theme: on: ..."; false when off (PollLeaderTheme then does nothing). A second call does nothing.
bool ArmLeaderTheme(size_t base, bool keyOn, const char* offWhy);
// The hook's call with this poll's GetAtWarCount(false) answer (the music's thread). Returns a ThemeResult.
int PollLeaderTheme(int answer);
struct LeaderThemeCounters
{
	long polls;        // PollLeaderTheme calls while on (with a block)
	long firstSights;  // blocks recorded
	long wrote;        // +0x40 written
	long cleared;      // ... with +0x1C = 0
	long pending;      // wars begun with +0x40 already 1
	long unwritable;   // wars begun with the music object not writable
};
LeaderThemeCounters ReadLeaderTheme();
// The product's call from the hook (arms once from the boot's LeaderWarThemeAtWar, then TakeLeaderThemeLive, then
// PollLeaderTheme).
void OnLeaderThemePoll(int answer);

// ---- ticket 5924: a live change of LeaderWarThemeAtWar and FixMusicKeptSound (live-options.md 5.2; live group A) ---------
// As WarSongsOnly's (ticket 5670): the proxy's apply step runs on the thread of ICvGame1::Update, everything the two extras
// read, write and remember belongs to the music's thread. So Set..Live (any thread) only stores the value in one LONG with
// InterlockedExchange (the newest one wins), and the music's next poll takes it with InterlockedExchange (Take..Live, from
// On..Poll after the one arming from the boot's values, before Poll..). A LiveTake comes back and one line is logged:
// "options: live: [Extras] K = v applied: ..." or "options: LOUD: live: ... NOT applied: ...".
//   on:  armed as at a start (the build, the symbols, the patterns and the memory checked). The theme's remembered answers
//        are forgotten, so this poll is a first sight: a war that runs already plays nothing. Already on: nothing changes.
//        The kept sound's check of the player's lock failed earlier in the session: refused.
//   off: disarmed; nothing to undo. The theme: +0x40 is the EXE's own request for the leader's theme; one that is due still
//        plays once. The kept sound: what was forgotten could not be resumed; the player's lock is never held between polls.
void SetLeaderThemeLive(bool on);
int TakeLeaderThemeLive(size_t base);
void SetKeptSoundLive(bool on);
int TakeKeptSoundLive(size_t base, unsigned now);   // now: as PollKeptSound's (the let-go line of a sound kept at a switch-off)

// ===================================================================================================== FixMusicKeptSound
// [Extras] FixMusicKeptSound (ticket 5874; research/02-exe-internals/exe-audio.md 15.8.9): with the key in effect (a bugfix,
// kCatBugfix, table default 0), the EXE's music player forgets a kept sound that it can no longer resume. A stock fault,
// shown live in run r3 of 2026-12-20: a war declared inside an AI's leader screen leaves the player's kept sound (player
// +0x10, kept for a resume after the screen) named with no resume to come; each later track start ends the object the
// name points at, whatever it is by then (the pool takes objects back last in, first out), so a start that is handed that
// object is silent and the music object waits 20 s (50 of 50 silent starts in r3).
//
// The condition (second design, impl-5874b, MC-B's go of 2026-12-20; the first, "the object is on the pool's free stack",
// met the short spells of the pool only by chance): the ORPHANED state in the player's own terms, +0x10 != 0 and +0x14
// (the kept script's index) == -1. By the code [C, 15.8.9 "The reads for the second mend"]: that state arises only in
// the play's keep step (0x90DF10 in build 4390913) after it has ended the object in +0x10 (its +0x28 = 1), and from then on
// the player cannot resume it (the resume needs a mode-2 start whose script index equals +0x14; no in-game start has index
// -1). The reaper gives the ended object back without asking the player, so forgetting it leaks nothing. The write leaves
// what the player's full stop leaves: +0x10 = 0, +0x14 = -1. The pool is not read.
//
// Each poll (the GetAtWarCount hook, the music's call: on the music's thread right before every in-game track start while
// no leader screen is up, and about once a second between starts): the player's pointer (pxa_music_player); none: nothing.
// +0x10 = 0: nothing. +0x14 != -1 (a resume is still possible: a leader screen's keep): nothing, as the game. Orphaned:
// when the kept object is also the current sound (+0x04) and not ended (its +0x28 = 0), nothing (the code never makes
// that state; one line per object). Then the player's lock (player +0x18, a CRITICAL_SECTION): DebugInfo -1 or a readable
// block that points back at the lock, LockCount from -0x100000 to 0x10000, RecursionCount from 0 to 0x10000; anything
// else: off for the session with one line. Held by this thread: nothing (a count). TryEnterCriticalSection, never
// EnterCriticalSection (no wait, no deadlock); not free: nothing this poll (a count). Under the lock everything is read
// again (the same object in +0x10, +0x14 = -1, the current-sound guard, the two fields in committed memory that may be
// written and is not executed); then +0x10 = 0 and +0x14 = 0xFFFFFFFF, and the lock is left. Every read and the writes
// behind VirtualQuery and SEH; a fault under the lock leaves it before returning.
//
// The counters line, one per kept sound let go (the object seen in +0x10 at a poll, then no longer there or forgotten):
//   music kept sound: let go of 0x<X> by <the mend | the EXE: cleared | the EXE: another kept | no player | nobody:
//   switched off (ticket 5924)> after <s> s:
//   polls N, resumable N, orphaned N, saw free N, retaken N, busy N, own lock N, changed N, unwritable N, live N
//   (forgotten so far: N)
// over that object's polls: resumable = +0x14 != -1; orphaned = +0x14 = -1; saw free = the object's +0xA0 = -1 (back in
// the pool); retaken = orphaned with +0xA0 a place and +0x28 = 0 (another sound holds the object: stock's next start
// would end that sound; an ended object not yet given back has +0x28 = 1); live = 1 when the mend forgot an object whose +0x28 was 0 and whose +0xA0 was a place (a re-taken object, or the
// one case the code read does not exclude: a keep whose script index is -1; the two cannot be told apart by the object).
//
// Before the first poll's work the running image is checked once: a known build, the symbol carried, the patterns below,
// the static pointer in the EXE's own image; any of them wrong: off for the session with one line. The run-time guard
// (exe-build-table.md section 4; exebuild/patterns.txt lists this file). Bytes of build 4390913.
//   pxa_player_stop: the full stop: the lock at +0x18 entered, the kept sound +0x10 ended, +0x10 = 0, +0x14 = -1
//   pxa_stop_call:   the music's calls with this = [pxa_music_player]: the full stop, the start, the compare of +0x0C
#define VP_MUSIC_KEPT_PATTERNS(X) \
	X(pxa_player_stop, "music player stop", "56 8B F1 57 8D 7E 18 8B CF E8 ?? ?? ?? ?? 80 3E 00 0F 84 ?? ?? ?? ?? 80 7C 24 10 00 75 ?? C6 46 03 00 8B 4E 10 85 C9 74 ?? 6A 01 E8 ?? ?? ?? ?? 8B 4E 04 C7 46 10 00 00 00 00 C7 46 14 FF FF FF FF") \
	X(pxa_stop_call, "music player calls", "8B 0D R(pxa_music_player) E8 C(pxa_player_stop) D9 EE 8B 0D R(pxa_music_player) 6A 00 83 EC 08 D9 5C 24 04 D9 05 ?? ?? ?? ?? D9 1C 24 56 E8 ?? ?? ?? ?? 8B 0D R(pxa_music_player) 3B 71 0C")
const unsigned kOffPlayerCurrent = 0x04;  // player +0x04: the sound playing (a pool object, 0 = none)
const unsigned kOffPlayerKept = 0x10;     // player +0x10: the kept sound (a pool object, 0 = none)
const unsigned kOffPlayerKeptIndex = 0x14;// player +0x14: its script index (-1 = none: no resume possible)
const unsigned kOffPlayerLock = 0x18;     // player +0x18: the player's CRITICAL_SECTION (24 bytes in a 32-bit process)
const unsigned kObjEnding = 0x28;         // a sound object's byte +0x28: its end requested (1), cleared only by its reset
const unsigned kObjPlace = 0xA0;          // a sound object's place in its pool, 0xFFFFFFFF once given back
// The lock's fields (RTL_CRITICAL_SECTION, 32-bit): DebugInfo, LockCount, RecursionCount, OwningThread (a thread id)
const unsigned kCsDebugInfo = 0x00, kCsLockCount = 0x04, kCsRecursion = 0x08, kCsOwner = 0x0C, kCsBytes = 0x18;

enum KeptResult
{
	kKeptNone = 0,     // off, no player, nothing kept, or not readable
	kKeptCleared,      // +0x10 = 0 and +0x14 = -1 written under the lock (with the let-go line)
	kKeptBusy,         // orphaned, the lock not free (TryEnterCriticalSection false): nothing this poll, no line
	kKeptOwn,          // orphaned, the lock held by this thread: nothing, no line
	kKeptResumable,    // kept with +0x14 != -1 (a resume still possible): nothing, as the game, no line
	kKeptChanged,      // under the lock the player no longer agreed: nothing written, no line
	kKeptUnwritable,   // the player's fields not in committed writable memory, or a fault: nothing written, one line per object
	kKeptLayout,       // the lock does not look like a critical section: off for the session, one line
	kKeptCurrent       // orphaned, but the object is the current sound and not ended: nothing, one line per object
};
// The binding: ArmKeptSound(base, keyOn, offWhy) logs one line: "music kept sound: off: <offWhy>" when the key is not in
// effect, "music kept sound: off: <build, symbol, pattern or memory>" when a check of the image fails, else "music kept
// sound: on: ..."; false when off (PollKeptSound then does nothing). A second call does nothing.
bool ArmKeptSound(size_t base, bool keyOn, const char* offWhy);
// The hook's call (the music's thread). Returns a KeptResult. Each let-go line carries the seconds since the object was
// first seen, from now (a GetTickCount value; the product passes GetTickCount()).
int PollKeptSound(unsigned now);
struct KeptSoundCounters   // the session's totals
{
	long polls;       // PollKeptSound calls while on, with a player
	long episodes;    // kept sounds seen (one let-go line each once let go)
	long cleared;     // forgotten by the mend (+0x10 and +0x14 written)
	long exeCleared;  // let go by the EXE: +0x10 = 0 (a resume or a full stop)
	long exeAnother;  // let go by the EXE: another object kept
	long resumable;   // polls with +0x14 != -1
	long orphaned;    // polls with +0x14 = -1
	long sawFree;     // polls with the kept object's +0xA0 = -1
	long retaken;     // orphaned polls with the kept object's +0xA0 a place and its +0x28 = 0
	long busy;        // the lock not free
	long own;         // the lock held by this thread
	long changed;     // a change seen under the lock
	long unwritable;  // the fields not writable or a fault
	long live;        // forgotten while the object's +0x28 = 0 and +0xA0 a place
	long current;     // orphaned polls with the object the current sound, not ended (nothing written)
};
KeptSoundCounters ReadKeptSound();
// The product's call from the hook (arms once from the boot's FixMusicKeptSound, then TakeKeptSoundLive, then
// PollKeptSound).
void OnKeptSoundPoll();
}  // namespace ProxyMusicState

#endif
