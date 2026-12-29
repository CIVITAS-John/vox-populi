// proxy_setup_fp.h - the setup fingerprint of a network game (ticket 5436, epic 5393; design:
// research/07-architecture-decisions/design-2026-12-10-mp-setup-fingerprint.md, as built: its section 11).
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Only players with the same patch and the same modpack can play together (D398). This file makes a difference visible:
// it hashes the patch's files, the game DLL that plays, the modpack and the options that count, puts them into one line
// of text that another machine can compare with its own, and logs them. It refuses nothing (ticket 5437) and sends
// nothing. Not a protection against cheating: a guard against honest mismatches.
//
//   Begin()     starts the walk on a thread of its own, below normal priority. Called again (another lobby) it looks at
//               every file's times and sizes and reads only what changed.
//   Line()      false while the walk runs, else this machine's line.
//   CompareLine() another machine's line against it.
// Nothing is kept on the disk: a walk cut off by the end of the process leaves nothing behind, and no line is logged.
// No user name, no machine name and no path above the modpack's folder is in the line or in the log lines.
//
// Toolchain: clang-cl -m32, VC9 headers (C++11 at most). bcrypt is loaded by name, as in proxy_pack.cpp.
#pragma once
// The STL layout must match the other proxy TUs (see proxy_rt_logic.h).
#if defined(_MSC_VER) && !defined(_SECURE_SCL)
#define _SECURE_SCL 0
#endif
#if defined(_MSC_VER) && !defined(_HAS_ITERATOR_DEBUGGING)
#define _HAS_ITERATOR_DEBUGGING 0
#endif
#include <windows.h>
#include <map>
#include <string>
#include <vector>
#include "vp64_options.h"

namespace ProxySetupFp
{
enum { kVersion = 1, kMaxDepth = 32, kMaxFiles = 50000, kMaxLine = 255 };

struct Inputs
{
	std::string proxyPath;     // the proxy's own file (UTF-8); its folder decides the modpack's root
	std::string x64Dir;        // the folder of the 64-bit files (vpproxy.ini x64_dir)
	std::string x64Dll;        // the game DLL that plays
	std::string label;         // MakeLabel; for people, never compared
	std::string exeBuild;      // "4390913", "26577625", "unknown-<stamp>"; for people, never compared
	Vp64Opt::Options options;  // the values in force
	// Tests only: called on the walk's thread before each file is read. NULL in the product.
	void (*onFile)(void* ctx);
	void* ctx;
	Inputs() : onFile(NULL), ctx(NULL) {}
};

// "a1b2c3d4e" (the manifest's tools commit, 9 characters), with "-local" for a local build; "unknown" without a commit.
std::string MakeLabel(const std::string& toolsCommit, bool local);

struct Row  // one file: path below the field's root, '/' between the parts, in lower case (Windows ignores the case)
{
	std::string path;
	unsigned __int64 size;
	std::string sha;  // 64 hex digits
};

struct Field
{
	std::string sha;                  // 64 hex digits; "" when failed
	std::vector<Row> rows;            // sorted by path (build and modpack)
	std::vector<std::string> errors;  // at most 5 reasons, each with the path below the root only
	unsigned failed;                  // files or folders that could not be read
	Field() : failed(0) {}
	bool ok() const { return failed == 0; }
};

struct Fingerprint
{
	Field build, dll, modpack;
	std::string options, timing;          // 64 hex digits each
	std::string optionsText, timingText;  // "Key=value Key=value", as hashed
	std::vector<std::string> parts;       // "mods/(2) vox populi=1a2b3c4d": the modpack's parts, to name what differs
	bool modsForm;                        // the patch sits in the MODS folder, not in a modpack
	unsigned files, hashed;               // files in the walk; of them read (the others were unchanged since the last walk)
	unsigned __int64 bytes;               // of all files
	double ms;
	std::string line;                     // the one line for the other machines
	Fingerprint() : modsForm(false), files(0), hashed(0), bytes(0), ms(0.0) {}
};

// What a file looked like when it was read; the content is taken as unchanged while all of it is the same. The change time
// is the file system's own (no program sets it back with the other times): the installer gives every file one fixed
// modification time, so size and modification time alone would miss a replaced file. No change time: no reuse.
struct Seen
{
	unsigned __int64 size, modified, changed;
	std::string sha;
};
typedef std::map<std::wstring, Seen> Cache;

// The whole work, on the calling thread. false: stop returned true (out is not usable). cache may be NULL.
typedef bool (*StopFn)(void* ctx);
bool Compute(const Inputs& in, Cache* cache, StopFn stop, void* stopCtx, Fingerprint* out);

// The options of field o (must be the same) and of field u (may change how long the game waits for something; ticket 5434
// decides about them), as "Key=value" with the value that acts, in the order of the options table.
std::string OptionsText(const Vp64Opt::Options& o);
std::string TimingText(const Vp64Opt::Options& o);

// The options the running game uses: now (the file's, as last read) except those that count from the next start of the game,
// which are boot's.
Vp64Opt::Options InUse(const Vp64Opt::Options& now, const Vp64Opt::Options& boot);

// Are the real sync checks of a network game on? The server's rule (srv_remote_sync.h SwitchOn): the mp_sync_send line in
// serverCfg, the text of this boot's server.cfg, when there is one (the last wins, a negative or empty one is none); else the
// option SyncCheck, when the options table has one (ticket 6046). While they are off, a network game starts no walk by itself
// (proxy_update.cpp).
bool SyncChecksOn(const Vp64Opt::Options& o, const std::string& serverCfg);

// ================================================================================================ comparing
enum Verdict
{
	kEqual = 0,
	kNoLine,    // not a setup line: ordinary chat
	kOff,       // the other machine has the patch switched off
	kError,     // the other machine could not read its own files
	kOwnError,  // this machine could not
	kBuild,     // another build of the patch (or a line of another format)
	kDll,
	kModpack,
	kOptions
};
// "equal", "no_line", "off", "error", "own_error", "build", "dll", "modpack", "options"
const char* VerdictWord(Verdict v);

struct Result
{
	Verdict verdict;           // the first difference, in the order above
	bool exeDiffers;           // another EXE build: said, never a reason by itself
	bool timingDiffers;        // field u differs: said, never a reason by itself
	bool compared;             // both lines were whole: the two above mean something
	Result() : verdict(kNoLine), exeDiffers(false), timingDiffers(false), compared(false) {}
};
// text comes from another player's machine: nothing in it is trusted, and a line that is not exactly right is kBuild.
Result Compare(const Fingerprint& own, const std::string& text);

// ================================================================================================ the log
// The result's lines: the line itself with the counts and the time, the modpack's parts, the options, the errors.
void LogLines(const Fingerprint& f, std::vector<std::string>* out);
// "setup: player 3: differs: modpack (EXE the same build, timing options the same)". Slots are numbers, never names.
std::string PeerLine(int slot, const Result& r);
// Every file of the modpack and the build with size and hash, to compare two machines' lists.
std::string FileList(const Fingerprint& f);

// ================================================================================================ the thread
typedef void (*LogFn)(const char* line);  // from the walk's thread: log must be safe there
// Any thread (the game's updates and the interface's Lua run on different ones). Begin: false when the walk is running
// already or no thread could be started. The other three: false while there is no result.
bool Begin(const Inputs& in, LogFn log);
bool Begun();                                          // a walk runs or has ended since the last StopOrderly
bool Line(std::string* line);
bool CompareLine(const std::string& text, Result* r);
bool Files(std::string* list);                         // FileList of the result
// Before the loader lock, from the proxy's Shutdown while the log still runs: ends the walk (up to 2 s; proxy_thread_stop.h)
// and frees everything. *why gets one clause, "" when no walk was running.
void StopOrderly(std::string* why);
// Under the loader lock (the unload). Also right when the process ends and its threads are gone: it takes no lock and
// touches no heap.
void OnUnload(LogFn log);
}  // namespace ProxySetupFp
