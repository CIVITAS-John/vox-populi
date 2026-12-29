// proxy_report.h - the local error report of decision D119 (issue 3521; the Architect's section 3, the owner's D120: a file
// the tester sends in; no upload, no network code; D122: handed in as an issue on the patch's GitHub repository; D124:
// written at every failure of the 64-bit path, after which the session goes on as the stock game). Hand-written.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// One folder per failure, written before the helper's popup (vp64helper.exe popup --report <dir>):
//   Documents\My Games\Sid Meier's Civilization 5\VP64\reports\<yyyymmdd-hhmmss>[-n]\
//     popup-summary.txt    one line naming the failed stage and code (issue 3520's helper shows it in its popup)
//     report.txt           the failure (stage, code, details; issue 0186: server.log's last FAILED or LOUD line; ticket
//                          0511: "server's reason: " the server's own verdict, which the popup shows first), the patch version and the pack's release, the SHA-256 of
//                          the 32-bit DLL, the x64 DLL, the proxy and server.exe (found and expected), the session's
//                          config and view masks, the EXE's build stamp, the activated mods with versions, Windows
//                          version, GPU and driver, memory, display mode, and the list of the attachments
//     <log>.tail.txt       the last kTailBytes of each log (vpproxy.log, the server's logs)
//     <file>               small text files copied whole (manifest.json, vpproxy.ini, VP64Options.ini)
// The folder's root is the folder of the game's config.ini (ProxySession::ConfigIniPath, which honours
// VPPROXY_TEST_CONFIG_INI; config.ini itself is neither read nor written here) + \VP64\reports.
// Left out (D83 and privacy): the Steam id, the computer name and the user name (every text is scrubbed: the profile
// folder becomes %USERPROFILE%, the user and computer names <user> and <computer>, a SteamID64 <steamid>), saves, any
// dump of the EXE process, and (MC #577, issue 3523; until then 3522 copied it) the server's own minidump: reports are
// public GitHub issues (D122) and a dump holds the game state and strings that may name the user. report.txt names each
// <run>\*.dmp with its size and time and says so; the dump stays in the run folder. (The proxy itself cannot dump
// server.exe: MiniDumpWriteDump of a 64-bit process from a 32-bit one fails with 0x8007012B, [L] 2026-11-14,
// research/03-dll-engine-boundary/proxy-design.md section 22.3; server.exe writes its own, issue 3522.)
// No engine, no vpipc: unit-tested by proxy/tools/rt_tests/session_unit.cpp. The activated mods come from
// proxy_report_mods.cpp (the engine's database library), which the unit test does not link.
#pragma once
// The STL layout must match the other proxy TUs (see proxy_rt_logic.h).
#if defined(_MSC_VER) && !defined(_SECURE_SCL)
#define _SECURE_SCL 0
#endif
#if defined(_MSC_VER) && !defined(_HAS_ITERATOR_DEBUGGING)
#define _HAS_ITERATOR_DEBUGGING 0
#endif
#include <windows.h>
#include <string>
#include <vector>

namespace ProxyReport
{
enum
{
	kTailBytes = 64 * 1024,   // of each log
	kCopyMax = 256 * 1024,    // a text file larger than this is cut to its last kCopyMax bytes
	kFailLineMax = 400,       // issue 0186: the quoted server.log line is clipped to this many bytes (+ " [...]")
	kReasonMax = 600,         // ticket 0511: the server's reason ("server's reason: " in report.txt), clipped the same way
	kCompositeCopyMax = 32 * 1024 * 1024  // ticket 0930: the run folder's copy of the compositor's log, at most (head + tail)
};

struct Hashed
{
	std::string label, path;   // path in the ANSI code page (the proxy's paths)
	std::string expected;      // lower-case hex from the pack's manifest, "" when it names none
	std::string expectedNote;  // e.g. "one of 2 x86_dlls"; the expected list for the 32-bit DLL
};

struct Input
{
	std::string stage;                // "pack", "server-start", "handshake", "server-death"
	std::string code;                 // the stage's code (a status name, "server-missing", ...)
	std::vector<std::string> details; // one line each
	std::string patch;                // the proxy's build line (vpproxy.log's first line)
	std::string packRelease;          // the manifest's release ("" when no manifest was read)
	std::vector<Hashed> hashes;
	std::vector<std::string> tails;   // log files (ANSI paths)
	std::vector<std::string> copies;  // small text files copied whole (ANSI paths; manifest.json, vpproxy.ini)
	std::vector<std::wstring> copiesW;  // the same for wide paths (the options file)
	std::string runDir;               // the boot's run folder: *.dmp in it are named in report.txt, never copied ("" none)
	std::vector<std::string> session; // the session lines (masks, rule bits, the kind)
	std::string mods;                 // the activated mods, one per line ("" = not read; say why in modsWhy)
	std::string modsWhy;
	bool d33;                         // issue 3523: a D33 session (the game was ended), else a stock one
	bool nonFatal;                    // ticket 0487: a non-fatal stage (uidraw): the game went on with the patch
	bool bootEnded;                   // ticket 0721: the boot had no game context to return, so the game was ended
	bool noBox;                       // ticket 5928: the caller opens no box for this report (route S after the server's
	                                  // end): Write carries its report.txt into the folders of this process's boxes (below)
	Input() : d33(false), nonFatal(false), bootEnded(false), noBox(false) {}
	std::string summary;              // one line for the popup (popup-summary.txt: the helper shows its first line in
	                                  // place of its default summary; it names the stage and the code)
	std::string stoppedPart;          // ticket 5869: the one part of the patch that stopped, in the player's words ("its own
	                                  // way of showing the fights"), set only by a caller that has just seen the 64-bit
	                                  // server run; "" = not a part (the whole 64-bit side, or not known). Written as
	                                  // "stopped part: <words>" under [failure] (never with d33 or bootEnded), from which
	                                  // the popup's first line is made: "One part of the 64-bit patch stopped: <words>. ..."
	std::string advice;               // ticket 5212: the likely cause and the remedy in the player's words (PackFileAdvice),
	                                  // report.txt's "What to do: " line under its opening paragraph ("" = none)
};

// Ticket 5212: a file of the patch's VP64 folder (the server's program, the x64 DLL, the purity file) that is gone or
// changed, most likely by an antivirus program (a quarantine removes the file; the player's report of 2026-12-04: the
// server's program ran at 10:12 and was gone at 13:23). PackFileState is the file system's answer:
//   kPackFileGone     the file or a folder on its path does not exist (ERROR_FILE_NOT_FOUND, ERROR_PATH_NOT_FOUND)
//   kPackFileChanged  it exists, is readable, and its SHA-256 is not `expected` (lower-case hex)
//   kPackFileOk       it exists and matches `expected`
//   kPackFileUnknown  it exists but cannot be hashed (locked, access denied), or `expected` is "" (no hash to compare)
// *got (may be NULL) = the hash found, "" when none. kPackFileBlocked is never returned by PackFileState: the caller
// sets it when Windows refused to start the program as a threat (CreateProcess ERROR_VIRUS_INFECTED 225 or
// ERROR_VIRUS_DELETED 226).
enum PackFile
{
	kPackFileOk = 0,
	kPackFileGone,
	kPackFileChanged,
	kPackFileUnknown,
	kPackFileBlocked
};
PackFile PackFileState(const std::string& path, const std::string& expected, std::string* got);
const char* PackFileName(PackFile st);  // "ok", "gone", "changed", "unknown", "blocked"
// The name the player is shown: the file with its folder, "VP64\server.exe" for "...\(1) Community Patch\VP64\server.exe"
// (the file alone when the path has no folder).
std::string ShownName(const std::string& path);
// The likely cause and the remedy in plain words for gone, changed and blocked; "" for ok and unknown. One line (the
// popup shows popup-summary.txt's first line). Names no ticket, decision or internal name: the player reads it.
std::string PackFileAdvice(const std::string& shown, PackFile st);

// Ticket 5494 (5493's rule at run time; fork #81): development Vox Populi data that carry a release's 32-bit DLL. The
// installer writes the release and its .modinfo SHA-256s into vpproxy.ini (vp_release=, vp_modinfo=;
// tools/installer/build_installer.py, from vp_releases.tsv); every .modinfo file directly in the (1) folder cpDir
// (UTF-8; the proxy's own folder) and in each sibling folder whose name starts with "(2) " must be one of them
// (tools/installer/vp_releases.py data_check). VpDataLine reads and hashes them now and returns one line, folder and file
// names only, never a full path:
//   "Vox Populi data: the files of the Vox Populi 5.5.1 release (N .modinfo files checked)"
//   "Vox Populi data: development data, not a release: K of N .modinfo files are not those of the Vox Populi 5.5.1
//    release: <folder>\<file>; ..."
//   "Vox Populi data: not checked (<why>)": no reference (modinfo ""), a "-" reference, no .modinfo file found, or a file
//    that cannot be read while every readable one is the release's (never called development data for that).
// Ticket 5938: the line is made in shell/common/vp_data_line.h, which the server's own reports use too.
// vp64helper.cpp reads the development form from report.txt's [mods] section for the save-mods popup.
std::string VpDataLine(const std::string& cpDir, const std::string& release, const std::string& modinfo);
// Set once at boot (proxy_rt.cpp ReadConfig) from vpproxy.ini: from then on Write puts VpDataLine(...) first under [mods]
// of every report, whichever part of the proxy wrote it. cpDir "" = unset (no line; the state before the first call).
void SetVpData(const std::string& cpDir, const std::string& release, const std::string& modinfo);

// <folder of config.ini>\VP64\reports. False when no config.ini path can be formed.
bool Root(std::wstring* out);

// Writes one report folder under root (created with its parents). *dir = the folder written, or the one that could not
// be made. *lines = one log line per step that failed or was left out, the last one "report: ..." with the result.
// False when report.txt could not be written (the caller still ends the game and starts the helper).
// Ticket 6048 (6042's rule for the server's writer): no exception leaves Write. A file there is no memory for (std::bad_alloc)
// is named under [attachments] as "(not attached: <file>: not enough memory)"; when report.txt itself cannot be made, a short
// one with the stage and the code is written ("report: LOUD: not enough memory for the whole report: ..." in *lines, true).
// ReportNonFatal likewise lets no exception out and starts the popup in every case.
// Ticket 5928: a report without a box of its own (in.noBox) still reaches the player's collection. Each later report of
// this process with a box gets a copy of its report.txt, "earlier-report-<its folder>.txt", listed under [attachments];
// and when a report with a box was written before it in this process, the newest such folder gets the copy as
// "later-report-<its folder>.txt" (the box of the server's end may come first: the two reports race). Both are text files
// of the box's folder, so the helper's bug report zip packs them. Calls are serialised (one report at a time), with a limit
// (ticket 5945): a call that finds another one unfinished after 5 s, or on its own thread, writes its report without the
// carrying and says so in *lines and under [attachments].
bool Write(const Input& in, const std::wstring& root, std::wstring* dir, std::vector<std::string>* lines);
// TEST ONLY (ticket 5928): forgets the folders Write keeps for the carrying above, and frees the turn (ticket 5945): call it
// only while no Write of the test runs on.
void ForgetCarriedForTest();

// Ticket 5414 (0487's leftover): the one tail every non-fatal report of the proxy shares (D118, D119: the stages
// "uidraw", "combat-hold", "sound-exec", "effect-player", "route-s"; the game goes on with the patch). In order:
//   1. Write(in) under Root(); each of its lines is logged as "<prefix>: <line>"; when Root() fails, the one line
//      "<prefix>: report: FAILED: the Documents folder could not be found; no report";
//   2. the helper's popup on the folder written (Root() when no folder could be made, "" when Root() failed), with
//      proxyDir and optionsIni ("" = none) widened from UTF-8 (the proxy's paths);
//   3. "<prefix>: <popupFailed when it did not start><the helper's line, scrubbed>; the game goes on (non-fatal)";
//   4. sink.flush(), when set.
// Ticket 5510: a report without a box of its own (in.noBox, ticket 5928: route S after the server's end) opens no popup: in
// place of 2 and 3 the one line "<prefix>: <noBoxLine>", then the flush; false is returned.
// in.nonFatal is set and in.d33 cleared here (the caller's copy is not changed). Returns whether the popup started.
// The proxy's runtime is reached only through the sink (this file has no engine and no vpipc), so the unit test
// proxy/tests/report_nonfatal/ hands its own log and helper start. Call it where a report may be written: never on the
// main thread inside a Lua listener (0487's rule: a thread of its own, or the game-core thread).
struct NonFatalSink
{
	const char* prefix;        // "uidraw", "combat hold", "sound exec", "effect player", "route S"
	const char* popupFailed;   // "FAILED: " (uidraw), "the popup FAILED to start: " (the route S parts)
	void (*log)(const char* line);   // one vpproxy.log line (the proxy: ProxyRtInt::Log("%s", line))
	void (*flush)();                 // after the last line (the proxy: ProxyRtInt::LogFlush); NULL = none
	// The popup's start; NULL = ProxySession::StartHelper (the product). Same arguments.
	bool (*startHelper)(const std::wstring& proxyDir, const std::wstring& verb, const std::wstring& reportDir,
	                    const std::wstring& optionsIni, std::string* line);
	const char* noBoxLine;           // the last line of a report with in.noBox; NULL = the caller never sets noBox (no line)
};
bool ReportNonFatal(Input in, const std::string& proxyDir, const std::string& optionsIni, const NonFatalSink& sink);

// The privacy scrub every text of the report goes through (see the top of this file).
std::string Scrub(const std::string& text);
// The [exe], [system] sections' text (no names: Windows version, memory, GPU and driver, display mode).
std::string ExeText();
std::string SystemText();
// Ticket 0875: SystemText's "frame hand-over: ..." line (the ring's sync in force and its fallback reason, asked of the
// compositor of this process by its export VPShell_RingSync), with its line end.
std::string RingSyncLine();
// Ticket 0930 (fork #18: under Wine/Proton vp64helper does not run, and the run folder the player zips had no compositor
// log): copies this process's compositor log (VPSHELL_LOG, else <VPSHELL_OUT_DIR or the composite's folder>
// shell_composite.<pid>.log when it exists, else shell_composite.log: the report's rule) into <runDir>\shell_composite.log,
// replacing an earlier copy. The source is read with share read, write and delete (the composite holds it open for
// appending, _SH_DENYNO) up to its size at the call; a log larger than cap keeps its first cap/8 and last 7*cap/8 bytes
// (whole lines) with one marker line between them that names the bytes left out. Not scrubbed: the run folder's other
// logs are not either. The proxy calls it at its orderly shutdown (after the server's exit) and in Fatal (after the
// composite's last pacing lines, before the process ends). *line = one log line, the result or why not. False and no
// file when no run folder, no compositor log, a read or write error (a half copy is deleted), or the source is the
// destination. kernel32 only; no lock is taken.
bool CopyCompositeLog(const std::wstring& runDir, const char* when, std::string* line, size_t cap = kCompositeCopyMax);
// The last n bytes of a file, from the first line start in them ("" with *why when it cannot be read).
std::string Tail(const std::string& path, size_t n, std::string* why);
// Issue 0186: the last line of a log's text that holds the word FAILED or LOUD (upper case, not inside a longer word of
// letters and digits: VPOVL_FAILED counts, FAILEDX and CLOUD do not), as one line: its line end dropped, control
// characters made spaces, trailing blanks dropped, clipped to maxLen bytes (never inside a UTF-8 sequence) with " [...]"
// after a cut. "" when no line holds either word. Write quotes it from server.log's tail under [failure]; the caller
// scrubs the text first (clipping a scrubbed text cannot leave half a user name behind).
std::string LastFailureLine(const std::string& text, size_t maxLen);
// Ticket 0511: the server's own reason for its end, from server.log's text: the last verdict line the server writes at
// every exit (server/src/remote/srv_remote_main.cpp WriteReport: "result: FAILED: <why>; remote mode, section ...", at
// the line's start or after its "[ time] " stamp). Returns <why> without the "; remote mode, section ..." tail, control
// characters made spaces, outer blanks dropped, clipped like LastFailureLine. "" when the last verdict is not
// "result: FAILED: <why>" (passed, no reason) or no verdict line is in the text (a crash, a cut tail). Write puts it
// under [failure] as "server's reason: <why>", which vp64helper's popup shows first (the stage and code then follow as
// its details). The caller scrubs the text first.
std::string ServerReason(const std::string& text, size_t maxLen);

// Ticket 0744 (K31): whether the server's own record <run>\server-fatal.txt (server/src/remote/srv_exe_crash.h
// FatalRecord) is the reason of the server that ended. Pure (server/tests/remote/test_savemods.py tests it):
//   serverEnded  the server's exit code was read (false: still running or no handle; the record is taken, as before)
//   serverExit   that exit code; serverPid the server's process id (0 when unknown)
//   recExit      the record's "exit:" value; recPid its "pid:" value, recHasPid whether it has that line (servers
//                before ticket 0744 write none)
// Returns kFatalUseNo (not this server's reason: *why says so), kFatalUseExit (the exit codes match: ticket 0641's rule)
// or kFatalUsePid (the exit codes differ, the record names this server's pid and the server ended by an exception code:
// it wrote its reason, then faulted before its own exit, as in K31: the render end, then 0xC0000005).
// An exception code is the NTSTATUS error class (0xC0000000 and up but 0xC000013A, a console close) or
// 0x80000002..0x80000004, the rule of the server's SrvExeCrash::IsCrashCode.
enum FatalUse
{
	kFatalUseNo = 0,
	kFatalUseExit = 1,
	kFatalUsePid = 2
};
inline bool IsExceptionExit(unsigned long code)
{
	return (code != 0xC000013Aul && (code & 0xC0000000ul) == 0xC0000000ul) || (code >= 0x80000002ul && code <= 0x80000004ul);
}
inline FatalUse UseFatalRecord(bool serverEnded, unsigned long serverExit, unsigned long serverPid, unsigned long recExit,
                               bool recHasPid, unsigned long recPid, std::string* why)
{
	if (!serverEnded || serverExit == recExit) return kFatalUseExit;
	if (recHasPid && serverPid != 0 && recPid == serverPid && IsExceptionExit(serverExit)) return kFatalUsePid;
	if (why)
		*why = !recHasPid ? "the record names no pid"
		       : serverPid == 0 ? "the server's pid is unknown"
		       : recPid != serverPid ? "the record is of another server process"
		                             : "the server's exit code is not an exception code";
	return kFatalUseNo;
}

// proxy_report_mods.cpp (the product; not in the unit test): the activated mods of the game's mods database
// (<folder of config.ini>\cache\Civ5ModsDatabase.db, Mods.Activated = 1, in RowID order: ModID, Version, Name).
// False with *why when the database cannot be read.
bool ActivatedMods(const std::wstring& configIni, std::string* text, std::string* why);
}  // namespace ProxyReport
