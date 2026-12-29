// vp64helper.exe: the config.ini switch and the error popup of the Vox Populi 64-bit patch (issue 3520; decisions D118,
// D119, D120, D122, D125). Built by proxy/build_proxy.py step 5b (x86, static CRT, imports only kernel32, user32, gdi32,
// shell32) and shipped beside the proxy DLL. No network code (D120).
//
//   vp64helper on     [--config <config.ini>] [--options <vpproxy.ini>] [--vp64-options <VP64Options.ini>]
//   vp64helper off    [--config <config.ini>] [--options <vpproxy.ini>] [--vp64-options <VP64Options.ini>]
//   vp64helper status [--config <config.ini>] [--options <vpproxy.ini>] [--vp64-options <VP64Options.ini>]
//   vp64helper failed --pid <EXE pid> --report <dir> [--options <vpproxy.ini>] [--config <config.ini>]
//                     [--vp64-options <VP64Options.ini>] [--deadline-s N] [--no-ui]
//                     [--no-ui-choice open|bundle|remove|close]
//   vp64helper popup  --report <dir> [--options <vpproxy.ini>] [--no-ui] [--no-ui-choice open|bundle|close]
//   vp64helper visual-additions on|off|status [--vp64-options <VP64Options.ini>] [--config <config.ini>]
//   vp64helper terrain-cap on|off|status [--graphics <GraphicsSettingsDX11.ini>] [--config <config.ini>]
//   vp64helper report [--config <config.ini>] [--options <vpproxy.ini>] [--vp64-options <VP64Options.ini>] [--no-ui]
//   vp64helper bundle [--config <config.ini>] [--options <vpproxy.ini>] [--vp64-options <VP64Options.ini>]
//                     [--report <error report folder>] [--ask] [--with-dumps] [--max-mb N] [--no-ui]
//   vp64helper                 (no argument, no console: a double-click in Explorer) asks, then makes the bug report zip
//                              (ticket 5456; it made the diagnostic report until then)
//                              (ticket 0930: under Wine with no argument always, console or not; see UnderWine)
//
// bundle  (ticket 5456, fork issue #74) one zip for a bug report: everything the diagnostic report holds, the last
//         game's error report (--report names one; the popup's "Make bug report zip" button passes its own), the two
//         newest autosaves and a newer quicksave (Saves or ModdedSaves; stored, not cleaned: the box says so), the
//         game's crashlogs (*.log, *.txt) and its Logs folder's *.log, *.csv, *.txt. Text up to 8 MB whole, larger cut
//         to its first 1 MB and last 7 MB, every text through ScrubText, deflated (zlib, static). A crash dump only with
//         --with-dumps or the player's yes (--ask: a second box, default No). Under the size cap (--max-mb, default 24
//         MB: GitHub takes a .zip of up to 25 MB) the files are tried in that order, the later ones cut harder or left
//         out, each named in report.txt. Written to <folder of config.ini>\VP64\reports\<stamp>-bugreport.zip (through
//         a .partial file). --ask shows the question first (the double-click, the installer's Start-menu entry);
//         TEST ONLY: VP64HELPER_TEST_ANSWERS=yes,no,... answers the boxes in order and prints them. Exit 0 done (also
//         when the player said no), 1 the zip could not be written (nothing left), 2 usage, 6 a copy's default path.
//         research/06-tooling-and-workflows/bug-report-bundle.md.
//
// report  (ticket 0861) the diagnostic report on demand, for a problem that is not a failure (a wrong picture, a
//         stutter): the error report's kind of folder, made by the player after the game. Written to
//         <folder of config.ini>\VP64\reports\<yyyymmdd-hhmmss>-diagnostic[-n]\ (the error reports' root, a name of
//         its own) and the same files in one stored zip beside it, <that folder>.zip. It holds report.txt (the switch's
//         state as status reads it, the run folders, the system lines of proxy_report.cpp SystemText without the EXE's
//         own process, what was attached and what not, the server's *.dmp named but never copied) and copies of
//         vpproxy.ini, VP64Options.ini, GraphicsSettingsDX11.ini (beside config.ini), the pack's manifest.json (x64_dir=,
//         default VP64 beside the helper), shell_composite.log (<player>\Logs, the proxy's OutDirFor rule; also the newest
//         shell_composite.*.log when it is newer, ticket 0385's refused-rename case), every *.log
//         and *.txt of the newest run folder (run_root=, else <player>\Logs\VP64\run: the proxy's issue 0148 rule; the
//         newest by name, which starts with the time), the proxy's log of a boot without a run folder and log=. A file
//         over 256 KB keeps its first 64 KB and its last 192 KB. Every text goes through the error report's privacy
//         scrub (ScrubText, a copy of proxy_report.cpp Scrub). Not read: config.ini's other keys, saves, the run
//         folder's databases. Then Explorer opens with the zip selected (--no-ui prints "open: explorer /select,<zip>");
//         started by a double-click, a message box says where it is. Exit 0 done, 1 the folder, report.txt or the zip
//         could not be written, 2 usage.
//
// visual-additions (ticket 4931; docs/extras/flags-and-messages-design.md 1.7): the installer's one line, [Extras]
//         EnableVisualAdditions = 1 (on) or 0 (off) in VP64Options.ini, the player's choice: no side file, and on/off
//         above never touch it. status prints the value the patch's parser takes and whether a line decides it. Exit 0
//         ok, 1 failed (nothing changed), 2 usage.
//
// terrain-cap (ticket 0984; research/02-exe-internals/terrain-detail-0-interface-icons.md 6): GraphicsSettingsDX11.ini's
//         [GraphicsDetailSettings] Terrain64Chunks set to 16 (the EXE's own value at Terrain Detail Low and above) when it
//         is above 16, the player's value kept in vp64-graphics-side.ini beside it; off puts it back where the line still
//         reads 16 (proxy_cfgini.h TerrainCapOn/Off/Status). --graphics defaults to the file beside config.ini. The
//         installer runs on in every configuration and off at the removal; the failed popup's "Remove 64bit patch" runs
//         off after the switch's off; the plain `off` verb keeps the cap. Exit: on/off 0 ok, 1 failed (nothing changed);
//         status 0 off, 3 on, 4 partial, 5 no file; 2 usage.
//
// --config defaults to cfgini::ConfigIniPath() (VPPROXY_TEST_CONFIG_INI, C5_DOCUMENTS, else Documents), --options to
// vpproxy.ini beside this EXE, --vp64-options to cfgini::OptionsIniPath() (VP64_OPTIONS, else VP64Options.ini beside
// config.ini: the proxy's own path rule). vpproxy.ini is edited in place (one key's line; every other byte kept; temp +
// rename).
//
// Ticket 5198 (incident 2026-12-04: a test copy's helper ran "off" without --config and restored the owner's own
// config.ini and VP64Options.ini): a default path in the Documents folder (config.ini from C5_DOCUMENTS or the real
// Documents, and VP64Options.ini or GraphicsSettingsDX11.ini beside it) is used only by the installed patch: a helper
// under <config.ini's folder>\MODS (the mods form) or in the game install (vpproxy.ini's game_dir=, else the nearest
// folder above the helper with the game's EXE: the modpack form), and never by one under a c5-instances, c5-64bit-work
// or c5-testbed folder. Any other call with such a default prints one "refused:" line, changes and reads nothing of the
// Documents folder, and exits 6 (a double-click shows the line in a message box). --config, --vp64-options and
// --graphics always work, as does VPPROXY_TEST_CONFIG_INI (tests).
//
// The one switch (issue 0030, the MC's ruling of 2026-11-16): on and off set the whole shell configuration, config.ini's
// D33 keys and VP64Options.ini's [Renderer] ServerRenderer together (proxy_cfgini.h; installer-notes.md 9).
//
// on      (the installer) ServerRenderer = 1 in VP64Options.ini, config.ini's D33
//         keys on in the A'' form (proxy_cfgini.cpp), then mode=on and no failed= line in vpproxy.ini. vpproxy.ini must
//         exist first: config.ini is never left in D33 while the proxy would boot the 32-bit DLL. Exit 0 ok, 1 refused
//         (nothing changed).
// off     (the off switch; the failed popup's "Remove 64bit patch", D240) config.ini back to the player's values, then
//         VP64Options.ini, then mode=off. A config.ini
//         that cannot be restored leaves everything else as it is (D33 with the 32-bit DLL would draw no terrain); a
//         VP64Options.ini that cannot be restored still gives mode=off, with exit 1. Exit 0 ok, 1 failed. Without a
//         usable side file (on never ran, or the file was lost or damaged) the file is left as it is and the output
//         line says so (issue 0378: a key at 1 may be the player's own; nothing is reset to 0).
// status  prints config.ini's and VP64Options.ini's states and the keys that differ, and mode / failed from vpproxy.ini.
//         Then (ticket 0872, K15's grey world) the game DLL lines: whether the CvGameCore_Expansion2.dll beside the
//         helper is the proxy (shell_composite.sha256's proxy line; else the kept x86 DLL's bytes mean it is not), every
//         other CvGameCore_Expansion2.dll under <folder of config.ini>\MODS (two levels), and, only while config.ini
//         holds the patch's settings (on or partial), one "status: WARNING: " line in plain words when the game would
//         load another DLL. The report verb carries the same lines under [game DLL] and puts the warning first.
//         Exit 0 off, 3 on (both files), 4 partial (or the two files differ), 5 no config.ini (or no [DisableSystems]).
// failed  started by the proxy (issue 3523) after it has written the report folder, when the 64-bit path fails in a
//         D33 session: waits until the EXE (--pid) has ended (S0, release-driver.md W3c.2: the EXE writes config.ini only
//         at its start, so a restore after its end stays), then the popup. The patch STAYS ON (D240, ticket 0682):
//         nothing is restored or set, the next start uses the 64-bit patch again, and Close keeps it so. The popup's
//         opt-in button "Remove 64bit patch" runs off (config.ini and VP64Options.ini back, mode=off); its result is
//         added to the popup and to helper.log. Two stages keep the switch-off of before D240 (off's config.ini and
//         VP64Options.ini parts, then failed=1 in vpproxy.ini, which the proxy reads as mode=off), with no Remove button
//         (the patch is off already): off-switch (ticket 0635: the patch was switched off) and exe-build (ticket 0588:
//         an EXE build this patch does not support, where every start would end with no play). Stage fallback-dll (ticket
//         0721: the 32-bit DLL could not be loaded, so the proxy ended the game rather than hand the EXE no context; also
//         in a stock session) changes nothing and has no Remove button: its words ask for a new installation. Stage
//         exe-not-dx11 (ticket 0863: the DX9 or Touch EXE of a supported build) changes nothing and has no Remove button:
//         its first line says the patch runs only in the DirectX 11 version and stays on. Every step is logged to
//         <report>\helper.log, through the report's privacy scrub (ticket 0998: paths under %USERPROFILE% written as
//         %USERPROFILE%\..., no user or computer name). The EXE not ended within --deadline-s (default 180): nothing
//         is restored and nothing is set, no Remove button, the popup says so (exit 3). config.ini not restorable (a
//         switch-off stage): failed= is not written (exit 4). Exit 0 done, 1 the report folder is missing (the rest
//         done), 2 usage. A Remove that fails does not change the exit code (the popup and helper.log say what failed).
// popup   a failure in a stock session (D125: config.ini was not ours): the popup only, nothing restored or set. Its
//         first line follows the report's stage (issue 0361; ReportStage): at the boot (pack, server-start, handshake)
//         the game goes on as the 32-bit game; after a server death in a game (server-death) the proxy ended the EXE
//         (on_server_death=exit), so the line says the game had to end; the server refused a save of the other DLL
//         variant (save-variant, ticket 0354): the save cannot be loaded with the installed version, so the game had
//         to end; the loaded save is a cut file (save-incomplete, ticket 5245): the game stopped while it was writing
//         that save, so it is incomplete and cannot be loaded; the EXE itself crashed (exe-crash, ticket 0418: the
//         server wrote the report and started the popup): the game crashed, not the server; the DLL in the server stopped on a failed check (dll-fatal, ticket 0422: the
//         server wrote the report and started the popup): the game stopped on an internal check in the game's DLL; the
//         game was started in its DirectX 9 or Touch version (exe-not-dx11, ticket 0863): the patch runs only in the
//         DirectX 11 version and stays on; one part of the patch stopped and the 64-bit server runs on (report.txt's
//         [failure] line "stopped part: <words>", ticket 5869): the line names that part alone. Exit 0, 1 report folder
//         missing, 2 usage.
//
// The popup: (ticket 0511) first the server's own reason when report.txt's [failure] names one ("server's reason: ",
// proxy_report.cpp ServerReason), what happened, what the report holds (the first line of <report>\popup-summary.txt
// when the proxy wrote one, after a server's reason as "Details: <that line>", else a fixed line), a line when the folder holds a *.dmp, the report's path, the hand-in line (handin= of
// vpproxy.ini, else the repository's new-issue page, D122) and that issues there are public (D122). Buttons "Open
// folder", "Remove 64bit patch" (failed only, when the patch stayed on; D240) and "Close". --no-ui prints it as
// "popup: ..." lines and opens no window: the only form tests use on the workstation (docs/briefs/COMMON.md rule 14);
// --no-ui-choice says which button the printed popup "presses" (open prints the folder; remove runs off and prints
// "remove: ..." lines; close keeps the patch as it is).
// Knowledge base: research/06-tooling-and-workflows/release-driver.md W3c.
#include "helper_bundle.h"   // ticket 5456: the bug report zip's writer and the head-and-tail read
#include "proxy_cfgini.h"
#include "proxy_session_keys.h"  // proxy/src: the build and the tests pass /I proxy/src

#include <windows.h>
#include <shellapi.h>
#include <tlhelp32.h>   // ticket 5456: the game's EXE running (a process snapshot, kernel32)

#include "proxy_hags.h"  // proxy/src, header only (ticket 0869: the HAGS line)
#include "../../shell/common/vp_overlays.h"  // header only, by path (ticket 0877: RTSS and the known overlays)
#include "../../shell/common/vp_adapters.h"  // header only, by path (ticket 0942: the DXGI adapters; dxgi.dll by name)
#include "../../shell/common/vp_build_origin.h"  // header only, by path (ticket 0953: the DLL build's origin)
#include "../../shell/common/vp_native_machine.h"  // header only, by path (ticket 5365: the native machine, IsWow64Process2)
#include "../../shell/common/vp_release_name.h"  // header only, by path (ticket 5829: the VP64 release in VP64-NOTICE.txt)
#include "../../shell/common/vp_commit.h"  // header only, by path (ticket 5662: the commit charge and limit, the page file)

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

#include <algorithm>
#include <exception>
#include <string>
#include <vector>

namespace
{
const wchar_t* const kTitle = L"Vox Populi 64-bit patch: error report";
// D393/D394 (ticket 5382): the patch's issues are on its repository in the VoxPopuliTeam organisation (was the owner's
// fork, D337); an options file's handin= still replaces this line
const wchar_t* const kDefaultHandin =
	L"Hand it in as a new issue with the report attached: https://github.com/VoxPopuliTeam/VP64/issues/new";
const wchar_t* const kPublic =
	L"Issues there are public: look the report over before you attach it, and leave out anything you do not want to share.";
const wchar_t* const kDefaultSummary =
	L"The report holds the patch's version and file checks, the step that failed and its error, the patch's logs and "
	L"options, your game's display and graphics settings, and system details (Windows version, graphics card and driver, "
	L"memory). It holds no saves, no user or computer names and no Steam id.";
const wchar_t* const kDump =
	L"It also holds a memory dump of the patch's server process, which contains the state of the game you were playing.";
const wchar_t* const kReasonHead = L"The game's 64-bit server stopped with this error: ";   // ticket 0511
const char* const kStageOffSwitch = "off-switch";   // ticket 0635: proxy_rt.cpp OffD33NoPlay's stage
const char* const kStageExeBuild = "exe-build";     // ticket 0588: proxy_rt.cpp's EXE-build gate (an unsupported build)
const char* const kStageSaveMods = "save-mods";     // ticket 0681: proxy_rt.cpp, the server's code save-mod-mismatch
const char* const kStageFallbackDll = "fallback-dll";  // ticket 0721: proxy_rt.cpp BootOff, the 32-bit DLL not loaded
const char* const kStageNotDx11 = "exe-not-dx11";      // ticket 0863: proxy_session.cpp DecideBoot, the DX9 or Touch EXE
// Ticket 0863 (fork issue #11): the game was started in its DirectX 9 or Touch version, where the patch does not run.
// Not a failure: the popup's first line says so, nothing is changed, and there is no Remove button.
const wchar_t* const kNotDx11Head =
	L"The 64-bit patch runs only in the DirectX 11 version of Civilization V, and this game was started in another "
	L"version. This is not a failure of the patch, and nothing was changed: the patch stays on.";
// Ticket 0681: the popup's first line for a save made with other mods (the server's summary line follows it); nothing
// technical before it (MC #10855): the server's reason goes after the summary as its details.
const wchar_t* const kSaveModsHead =
	L"This save was made with a different set of mods than the mods active now, so the game could not load it; this is "
	L"not a failure of the 64-bit patch, which stays on.";
// Ticket 5245 (fork #59): the loaded save is a cut file (the server's code save-incomplete): the game stopped while it
// was writing that save. The same layout as kSaveModsHead (the server's summary and then its reason follow).
const char* const kStageSaveIncomplete = "save-incomplete";
const wchar_t* const kSaveIncompleteHead =
	L"This save file is incomplete, so the game could not load it: the game stopped while it was writing this save. The "
	L"64-bit patch stays on.";
// Ticket 5997: the game's DLL refused the loaded save (upstream #13690; the server's codes of the same names): it holds no
// count of civilizations (an older version made it), or another count. NULL for any other stage.
const wchar_t* SaveRefusedHead(const std::string& stage)
{
	if (stage == "save-refused")
		return L"This save was made with an older version of Vox Populi, and the installed version cannot load it. The game "
		       L"has closed; the 64-bit patch stays on.";
	if (stage == "save-refused-count")
		return L"This save was made for a different number of civilizations (for example the 43-civ version), and the "
		       L"installed version cannot load it. The game has closed; the 64-bit patch stays on.";
	return NULL;
}
// Ticket 5792 (fork #116): the 64-bit server was alive and gave no answer (proxy_rt.cpp: a call reached its limit; or,
// stage server-hung, it drew no frame for the composite). The proxy's summary says how long and which save to load.
const char* const kStageNoAnswer = "server-no-answer";
const char* const kStageServerHung = "server-hung";
const wchar_t* const kNoAnswerHead = L"The 64-bit part of the patch was still running but did not answer, so the game was ended.";
// Ticket 5371 (from 5367, fork #68): stage multiplayer, code mixed-lobby (proxy_rt.cpp MixedLobbyRoute): another machine
// of a network game is not running the 64-bit patch, so the proxy ended the game before the EXE's sync compare could
// crash. Not a failure of the patch on this computer: its own first line, and the D240 choice worded for this case
// ("Remove 64bit patch" is how this computer joins a game of players without the patch; "Close" keeps it on).
const char* const kStageMultiplayer = "multiplayer";
const wchar_t* const kMixedLobbyHead =
	L"A player in this multiplayer game is not running the 64-bit patch, so the game was ended before it could crash. "
	L"Games that mix players with and without the patch are not supported yet: play with the 64-bit patch on every "
	L"machine or on none. This is not a failure of the patch on this machine.";
// Ticket 5836 (K83): stage multiplayer-host (proxy_rt.cpp JoinHostRoute): the host of the network game this player joined
// does not run this DLL (a host on the base game). One plain sentence, nothing to send in, no Remove button (switching
// the patch off would not help): while the player is in the host's room (the popup verb, the game goes on), or when the
// host started the game and the proxy ended it (failed).
const char* const kStageJoinHost = "multiplayer-host";
const wchar_t* const kJoinHostRoomHead =
	L"The host of this multiplayer game does not run the same patch and modpack as you: please leave this game, because "
	L"you and the host would play two different games.";
const wchar_t* const kJoinHostStartHead =
	L"The host of this multiplayer game does not run the same patch and modpack as you, so the game was ended before you "
	L"and the host could play two different games.";
const wchar_t* const kRemoveLabel = L"Remove 64bit patch";   // D240 (ticket 0682): the failed popup's opt-in off switch
// D240 (ticket 0682, MC #10736): the exe-build stage keeps the switch-off, and its popup says why.
const wchar_t* const kExeBuildHead =
	L"The 64-bit part of the patch failed, so the game was ended. This version of the patch does not support this build "
	L"of the game, so the patch could not stay on: every start would end the same way.";
const DWORD kDefaultDeadlineS = 180;

// Ticket 0811: how to put config.ini right by hand when the side file is lost (the Remove button's line and stage
// off-switch's). On writes 1 into all our keys; the game's own values are 0 for all but the stock-off pair, which the
// game ships at 1 (proxy_session_keys.h). Until 2026-11-26 the text told the player to set every key to 1, which left
// six of the game's render systems off in the plain game. Built from the one key list so that it follows it.
std::wstring ConfigByHandText()
{
	static const char* const keys[] = {VP64_D33_KEYS_A2};
	static const char* const stockOff[] = {VP64_STOCK_OFF_KEYS};
	std::vector<std::wstring> zero, one;
	for (size_t k = 0; k < sizeof(keys) / sizeof(keys[0]); ++k)
	{
		bool so = false;
		for (size_t j = 0; j < sizeof(stockOff) / sizeof(stockOff[0]); ++j)
			if (!strcmp(keys[k], stockOff[j])) so = true;
		std::wstring w;
		for (const char* c = keys[k]; *c; ++c) w += (wchar_t)(unsigned char)*c;
		(so ? one : zero).push_back(w);
	}
	struct Joiner
	{
		static std::wstring Join(const std::vector<std::wstring>& v)
		{
			std::wstring r;
			for (size_t i = 0; i < v.size(); ++i)
				r += (i == 0 ? L"" : (i + 1 == v.size() ? L" and " : L", ")) + v[i];
			return r;
		}
	};
	return L"Under [DisableSystems] in config.ini, set " + Joiner::Join(zero) +
	       L" back to 0 by hand (the game's own values) and leave " + Joiner::Join(one) +
	       L" at 1, or delete config.ini so that the game writes a new one at its next start.";
}

std::wstring Widen(const std::string& s)
{
	if (s.empty()) return std::wstring();
	int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), (int)s.size(), NULL, 0);
	UINT cp = CP_UTF8;
	if (n <= 0)
	{
		cp = CP_ACP;  // not UTF-8: the system code page (Notepad's ANSI)
		n = MultiByteToWideChar(cp, 0, s.data(), (int)s.size(), NULL, 0);
	}
	std::wstring w(n > 0 ? n : 0, L'\0');
	if (n > 0) MultiByteToWideChar(cp, cp == CP_UTF8 ? MB_ERR_INVALID_CHARS : 0, s.data(), (int)s.size(), &w[0], n);
	return w;
}

std::string ToUtf8(const std::wstring& w)
{
	if (w.empty()) return std::string();
	int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), NULL, 0, NULL, NULL);
	std::string s(n > 0 ? n : 0, '\0');
	if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, NULL, NULL);
	return s;
}

std::wstring Num(unsigned long n)
{
	wchar_t b[32];
	_snwprintf_s(b, 32, _TRUNCATE, L"%lu", n);
	return b;
}

// Reads a file; with stripBom a UTF-8 byte-order mark is dropped. False when it cannot be opened.
bool ReadSmallFile(const std::wstring& path, std::string* out, bool stripBom = true)
{
	out->clear();
	HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
	                       FILE_ATTRIBUTE_NORMAL, NULL);
	if (h == INVALID_HANDLE_VALUE) return false;
	char buf[4096];
	DWORD got = 0;
	while (out->size() < 1024 * 1024 && ReadFile(h, buf, sizeof(buf), &got, NULL) && got > 0) out->append(buf, got);
	CloseHandle(h);
	if (stripBom && out->size() >= 3 && (unsigned char)(*out)[0] == 0xEF && (unsigned char)(*out)[1] == 0xBB &&
	    (unsigned char)(*out)[2] == 0xBF)
		out->erase(0, 3);
	return true;
}

bool WriteAtomic(const std::wstring& path, const std::string& data, std::wstring* err)
{
	DWORD attr = GetFileAttributesW(path.c_str());
	if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_READONLY))
	{
		*err = L"read-only: " + path;
		return false;
	}
	std::wstring tmp = path + L".vp64tmp";
	HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	if (h == INVALID_HANDLE_VALUE)
	{
		*err = L"cannot create " + tmp + L" (Windows error " + Num(GetLastError()) + L")";
		return false;
	}
	DWORD put = 0;
	BOOL ok = data.empty() || WriteFile(h, data.data(), (DWORD)data.size(), &put, NULL);
	ok = ok && FlushFileBuffers(h);
	CloseHandle(h);
	if (!ok || put != (DWORD)data.size() ||
	    !MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
	{
		DWORD e = GetLastError();
		DeleteFileW(tmp.c_str());
		*err = L"cannot write " + path + L" (Windows error " + Num(e) + L")";
		return false;
	}
	return true;
}

std::string Trim(const std::string& s)
{
	size_t b = 0, e = s.size();
	while (b < e && (s[b] == ' ' || s[b] == '\t' || s[b] == '\r')) ++b;
	while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t' || s[e - 1] == '\r')) --e;
	return s.substr(b, e - b);
}

// ---- vpproxy.ini: flat key=value lines as proxy_rt_logic.cpp ParseSettings reads them (; and # comments, keys exact,
// a value in double quotes loses them; the first line of a key counts) ---------------------------------------------
bool IniGet(const std::wstring& ini, const char* key, std::string* value)
{
	std::string t;
	if (!ReadSmallFile(ini, &t)) return false;
	size_t pos = 0;
	while (pos <= t.size())
	{
		size_t e = t.find('\n', pos);
		if (e == std::string::npos) e = t.size();
		std::string line = Trim(t.substr(pos, e - pos));
		pos = e + 1;
		if (line.empty() || line[0] == '#' || line[0] == ';') continue;
		size_t eq = line.find('=');
		if (eq == std::string::npos || Trim(line.substr(0, eq)) != key) continue;
		std::string v = Trim(line.substr(eq + 1));
		if (v.size() >= 2 && v[0] == '"' && v[v.size() - 1] == '"') v = v.substr(1, v.size() - 2);
		*value = v;
		return true;
	}
	return false;
}

// Sets key=value (value NULL: removes every line of the key). The first line of the key is replaced in place (its line
// end kept); later lines of the same key are removed; a missing key is appended with the file's line end. Every other
// byte stays. The file must exist.
bool IniSet(const std::wstring& ini, const char* key, const char* value, std::wstring* err)
{
	std::string t;
	if (!ReadSmallFile(ini, &t, false))
	{
		*err = L"no options file at " + ini;
		return false;
	}
	std::string eol = "\r\n";
	size_t nl = t.find('\n');
	if (nl != std::string::npos) eol = (nl > 0 && t[nl - 1] == '\r') ? "\r\n" : "\n";
	std::string out;
	bool done = false;
	size_t pos = 0;
	while (pos < t.size())
	{
		size_t e = t.find('\n', pos);
		size_t next = e == std::string::npos ? t.size() : e + 1;
		size_t end = e == std::string::npos ? t.size() : ((e > pos && t[e - 1] == '\r') ? e - 1 : e);
		std::string line = t.substr(pos, end - pos);
		std::string tl = Trim(line);
		bool hit = false;
		if (!tl.empty() && tl[0] != '#' && tl[0] != ';')
		{
			size_t eq = tl.find('=');
			hit = eq != std::string::npos && Trim(tl.substr(0, eq)) == key;
		}
		if (!hit) out.append(t, pos, next - pos);
		else if (value && !done)
		{
			out += std::string(key) + "=" + value;
			out.append(t, end, next - end);
			done = true;
		}
		pos = next;
	}
	if (value && !done)
	{
		if (!out.empty() && out[out.size() - 1] != '\n') out += eol;
		out += std::string(key) + "=" + value + eol;
	}
	if (out == t) return true;
	return WriteAtomic(ini, out, err);
}

std::wstring FirstLine(const std::wstring& file)
{
	std::string t;
	if (!ReadSmallFile(file, &t)) return std::wstring();
	size_t e = t.find('\n');
	return Widen(Trim(t.substr(0, e == std::string::npos ? t.size() : e)));
}

// Issue 0361: the failure's stage as the proxy wrote it (proxy_report.cpp): the "stage: " line of report.txt's [failure]
// section, else the "(<stage>: <code>)" of popup-summary.txt's first line ("The 64-bit part of the patch failed (...)");
// empty when neither names one (no report, an older proxy's folder).
std::string ReportStage(const std::wstring& dir)
{
	std::string t;
	if (ReadSmallFile(dir + L"\\report.txt", &t))
	{
		bool failure = false;
		size_t pos = 0;
		while (pos < t.size())
		{
			size_t e = t.find('\n', pos);
			if (e == std::string::npos) e = t.size();
			std::string line = Trim(t.substr(pos, e - pos));
			pos = e + 1;
			if (!line.empty() && line[0] == '[') failure = line == "[failure]";
			else if (failure && line.compare(0, 6, "stage:") == 0) return Trim(line.substr(6));
		}
	}
	if (ReadSmallFile(dir + L"\\popup-summary.txt", &t))
	{
		size_t e = t.find('\n');
		std::string line = t.substr(0, e == std::string::npos ? t.size() : e);
		const char* const kHead = "The 64-bit part of the patch failed (";
		if (line.compare(0, strlen(kHead), kHead) == 0)
		{
			size_t c = line.find(':', strlen(kHead));
			if (c != std::string::npos) return Trim(line.substr(strlen(kHead), c - strlen(kHead)));
		}
	}
	return std::string();
}

// Ticket 0511: the server's own reason for its end as the proxy wrote it (proxy_report.cpp, ServerReason): the
// "server's reason: " line of report.txt's [failure] section; empty when there is none (no reason from the server, an
// older proxy's folder, no report.txt). Clipped to kReasonShown characters.
const size_t kReasonShown = 700;

// The text after `key` on the first line of report.txt's [failure] section that begins with it; empty when none does.
std::wstring FailureValue(const std::wstring& dir, const char* key)
{
	std::string t;
	if (!ReadSmallFile(dir + L"\\report.txt", &t)) return std::wstring();
	bool failure = false;
	size_t pos = 0;
	while (pos < t.size())
	{
		size_t e = t.find('\n', pos);
		if (e == std::string::npos) e = t.size();
		std::string line = Trim(t.substr(pos, e - pos));
		pos = e + 1;
		if (!line.empty() && line[0] == '[') failure = line == "[failure]";
		else if (failure && line.compare(0, strlen(key), key) == 0) return Widen(Trim(line.substr(strlen(key))));
	}
	return std::wstring();
}

std::wstring ReportServerReason(const std::wstring& dir)
{
	std::wstring why = FailureValue(dir, "server's reason:");
	if (why.size() > kReasonShown) why = why.substr(0, kReasonShown) + L" [...]";
	return why;
}

// Ticket 5869: the part of the patch that stopped while the 64-bit server runs on, in the player's words: the "stopped part: "
// line of report.txt's [failure] section. Its writer (proxy_report.cpp; the server may write the same line into its own
// reports) writes it only after it has seen the server run. Empty when there is none (the whole 64-bit side is off, or an
// older report), when the server named a reason for its own end, or when the text is too long to be a part's name.
const size_t kPartShown = 120;
std::wstring ReportStoppedPart(const std::wstring& dir)
{
	const std::wstring part = FailureValue(dir, "stopped part:");
	return part.size() > kPartShown || !ReportServerReason(dir).empty() ? std::wstring() : part;
}

// Ticket 5494 (5493's rule; fork #81): report.txt's "Vox Populi data: " line under [mods] (proxy_report.cpp VpDataLine:
// whether the .modinfo files beside Vox Populi's DLL are those of the release the DLL belongs to). On "development data,
// not a release" the save-mods popup's sentence, in the player's words, naming the release as the line names it ("the Vox
// Populi <x> release"); "" for any other line, no line, or the line in another section.
std::wstring VpDataSentence(const std::wstring& dir)
{
	std::string t, v;
	if (!ReadSmallFile(dir + L"\\report.txt", &t)) return std::wstring();
	static const char kKey[] = "Vox Populi data: ";
	bool mods = false;
	size_t pos = 0;
	while (pos < t.size() && v.empty())
	{
		size_t e = t.find('\n', pos);
		if (e == std::string::npos) e = t.size();
		const std::string line = Trim(t.substr(pos, e - pos));
		pos = e + 1;
		if (!line.empty() && line[0] == '[') mods = line.compare(0, 6, "[mods]") == 0;
		else if (mods && line.compare(0, sizeof(kKey) - 1, kKey) == 0) v = line.substr(sizeof(kKey) - 1);
	}
	static const char kDev[] = "development data, not a release";
	if (v.compare(0, sizeof(kDev) - 1, kDev) != 0) return std::wstring();
	std::string release = "the Vox Populi release its DLL belongs to", install = "that Vox Populi release";
	static const char kThe[] = "the Vox Populi ";
	const size_t a = v.find(kThe), from = a == std::string::npos ? a : a + sizeof(kThe) - 1;
	const size_t b = a == std::string::npos ? a : v.find(" release", from);
	if (b != std::string::npos && b > from && b - from <= 40)
	{
		const std::string ver = v.substr(from, b - from);
		release = "the Vox Populi " + ver + " release";
		install = "Vox Populi " + ver;
	}
	return Widen("The Vox Populi files installed here are not those of " + release + ": they are development data, not a "
	             "release (for example Vox Populi's files taken from its source repository between two releases), or files "
	             "changed by hand. A game saved with the release's files may not load with these files, and a game saved "
	             "with these files may not load with the release's, with or without this patch. To play the release, "
	             "install " + install + " with its own installer, then this patch again.");
}

bool HasDump(const std::wstring& dir)
{
	WIN32_FIND_DATAW fd;
	HANDLE h = FindFirstFileW((dir + L"\\*.dmp").c_str(), &fd);
	if (h == INVALID_HANDLE_VALUE) return false;
	bool any = false;
	do
	{
		if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) any = true;
	} while (!any && FindNextFileW(h, &fd));
	FindClose(h);
	return any;
}

std::wstring FullPath(const std::wstring& p)
{
	wchar_t buf[MAX_PATH * 4];
	DWORD n = GetFullPathNameW(p.c_str(), MAX_PATH * 4, buf, NULL);
	if (n == 0 || n >= MAX_PATH * 4) return p;
	std::wstring s(buf);
	while (s.size() > 3 && (s[s.size() - 1] == L'\\' || s[s.size() - 1] == L'/')) s.erase(s.size() - 1);
	return s;
}

std::wstring ExeDir()
{
	wchar_t buf[MAX_PATH * 4];
	DWORD n = GetModuleFileNameW(NULL, buf, MAX_PATH * 4);
	std::wstring s(buf, n < MAX_PATH * 4 ? n : 0);
	size_t k = s.find_last_of(L"\\/");
	return k == std::wstring::npos ? std::wstring(L".") : s.substr(0, k);
}

bool IsDir(const std::wstring& p)
{
	DWORD a = GetFileAttributesW(p.c_str());
	return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

void Out(const std::wstring& w)
{
	std::string s = ToUtf8(w) + "\n";
	fwrite(s.data(), 1, s.size(), stdout);
	fflush(stdout);
}

std::wstring Join(const std::vector<std::string>& v)
{
	std::string s;
	for (size_t i = 0; i < v.size(); ++i) s += (i ? "," : "") + v[i];
	return Widen(s.empty() ? std::string("(none)") : s);
}

std::string ScrubText(const std::string& text);

// <report>\helper.log: one line per step of `failed`, appended (the report folder is the proxy's; nothing else in it
// is touched). Each line goes through the report's privacy scrub (ScrubText, ticket 0998) before it is written: a path
// under %USERPROFILE% is written as %USERPROFILE%\..., the user and computer names as <user> / <computer>, since the
// player hands in the folder with this file in it. The console's "failed: " line keeps the full path (not handed in).
struct Log
{
	std::wstring path;
	void operator()(const std::wstring& line) const
	{
		Out(L"failed: " + line);
		if (path.empty()) return;
		SYSTEMTIME st;
		GetLocalTime(&st);
		wchar_t ts[40];
		_snwprintf_s(ts, 40, _TRUNCATE, L"%04u-%02u-%02u %02u:%02u:%02u ", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute,
		             st.wSecond);
		std::string s = ToUtf8(ts) + HelperBundle::CleanPersonal(ScrubText(ToUtf8(line)), false) + "\r\n";   // ticket 6042
		HANDLE h = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
		if (h == INVALID_HANDLE_VALUE) return;
		DWORD put = 0;
		WriteFile(h, s.data(), (DWORD)s.size(), &put, NULL);
		CloseHandle(h);
	}
};

// ---- on / off / status ---------------------------------------------------------------------------------------------
// The one switch (issue 0030, the MC's ruling of 2026-11-16): on and off set config.ini's D33 keys AND VP64Options.ini's
// [Renderer] ServerRenderer together, so that no player reaches config.ini in D33 with ServerRenderer = 0 (a game with no
// terrain). opt is the options file (cfgini::OptionsIniPath unless --vp64-options names it).
//
// on: vpproxy.ini must exist and be writable before anything changes. ServerRenderer = 1 is written first (alone it is
// harmless: the server draws, the EXE draws too), then config.ini; if config.ini fails, ServerRenderer is put back; if
// mode=on cannot be written afterwards, both are put back (Off) so that D33 never stays with a proxy that would boot the
// 32-bit DLL.
bool DoOn(const std::wstring& cfg, const std::wstring& ini, const std::wstring& opt, std::wstring* msg)
{
	std::string probe;
	DWORD a = GetFileAttributesW(ini.c_str());
	if (!ReadSmallFile(ini, &probe, false) || (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_READONLY)))
	{
		*msg = L"no writable options file at " + ini + L" (the patch is not installed there); config.ini not changed";
		return false;
	}
	cfgini::Result ro = cfgini::RendererOn(opt);
	if (!ro.ok)
	{
		*msg = L"VP64Options.ini: " + Widen(ro.error) + L"; config.ini not changed";
		return false;
	}
	cfgini::Result r = cfgini::On(cfg);
	if (!r.ok)
	{
		*msg = L"config.ini: " + Widen(r.error);
		if (!ro.keys.empty())
		{
			cfgini::Result back = cfgini::RendererOff(opt);
			*msg += back.ok ? L"; VP64Options.ini put back" : L"; VP64Options.ini could NOT be put back: " + Widen(back.error);
		}
		return false;
	}
	std::wstring err;
	if (!IniSet(ini, "mode", "on", &err) || !IniSet(ini, "failed", NULL, &err))
	{
		cfgini::Result back = cfgini::Off(cfg);
		cfgini::Result oback = cfgini::RendererOff(opt);
		*msg = L"options file: " + err + (back.ok ? L"; config.ini put back" : L"; config.ini could NOT be put back: " +
		                                                                        Widen(back.error)) +
		       (oback.ok ? L"; VP64Options.ini put back" : L"; VP64Options.ini could NOT be put back: " + Widen(oback.error));
		return false;
	}
	*msg = L"config.ini " + cfg + L": keys written " + Join(r.keys) + L"; VP64Options.ini " + opt + L": " +
	       (ro.keys.empty() ? L"ServerRenderer = 1 already" : L"ServerRenderer = 1 written") + L"; " + ini +
	       L": mode=on, failed cleared";
	return true;
}

// off's VP64Options.ini part (issue 0030): one message part; false when the file could not be put back.
bool DoOffOptions(const std::wstring& opt, std::wstring* msg)
{
	cfgini::Result r = cfgini::RendererOff(opt);
	if (!r.ok) *msg = L"VP64Options.ini: FAILED: " + Widen(r.error);
	else
	{
		*msg = L"VP64Options.ini " + opt + L": " + (r.keys.empty() ? std::wstring(L"nothing to put back") :
		                                            L"put back " + Join(r.keys));
		if (!r.note.empty()) *msg += L" (" + Widen(r.note) + L")";
	}
	return r.ok;
}

// untouched (may be null): set when there was no usable side file and config.ini was left as it is (issue 0378); the
// message then names the case instead of the restored keys.
bool DoOffConfig(const std::wstring& cfg, std::wstring* msg, bool* untouched = NULL)
{
	cfgini::Result r = cfgini::Off(cfg);
	if (untouched) *untouched = r.ok && !r.note.empty();
	if (!r.ok) *msg = L"config.ini: " + Widen(r.error);
	else if (!r.note.empty()) *msg = L"config.ini " + cfg + L": " + Widen(r.note);
	else *msg = L"config.ini " + cfg + L": restored " + Join(r.keys);
	return r.ok;
}

int CmdOn(const std::wstring& cfg, const std::wstring& ini, const std::wstring& opt)
{
	std::wstring m;
	bool ok = DoOn(cfg, ini, opt, &m);
	Out(std::wstring(ok ? L"on: ok: " : L"on: FAILED: ") + m);
	return ok ? 0 : 1;
}

// off: config.ini first; if it cannot be restored nothing else changes (D33 with the 32-bit DLL would draw no terrain).
// Then VP64Options.ini; if that fails, mode=off is still written (ServerRenderer means nothing to a mode=off start) and
// the result is a failure. *msg is the whole message without a head; *untouched as DoOffConfig's (may be null). True ok.
// Used by the off verb and by the failed popup's "Remove 64bit patch" (D240, ticket 0682).
bool DoOff(const std::wstring& cfg, const std::wstring& ini, const std::wstring& opt, std::wstring* msg,
           bool* untouched = NULL)
{
	std::wstring m;
	if (!DoOffConfig(cfg, &m, untouched))
	{
		*msg = m + L"; VP64Options.ini and the options file are left as they are";
		return false;
	}
	std::wstring om;
	bool optOk = DoOffOptions(opt, &om);
	m += L"; " + om;
	std::wstring err;
	DWORD a = GetFileAttributesW(ini.c_str());
	if (a == INVALID_FILE_ATTRIBUTES)
	{
		*msg = m + L"; no options file at " + ini + L" (the patch is off without one)";
		return optOk;
	}
	if (!IniSet(ini, "mode", "off", &err))
	{
		*msg = m + L"; options file: " + err;
		return false;
	}
	*msg = m + L"; " + ini + L": mode=off";
	return optOk;
}

int CmdOff(const std::wstring& cfg, const std::wstring& ini, const std::wstring& opt)
{
	std::wstring m;
	bool ok = DoOff(cfg, ini, opt, &m);
	Out(std::wstring(ok ? L"off: ok: " : L"off: FAILED: ") + m);
	return ok ? 0 : 1;
}

// ---- ticket 0872: the grey world (known-crash-causes K15) ------------------------------------------------------------
// config.ini keeps the patch's settings (D33) while the game loads another DLL than the patch's proxy: every game then
// shows a grey or flat dark red map without terrain, and nothing of the patch runs to say so. The helper sits beside the
// proxy, so it can look: (1) is the DLL beside it still the proxy (shell_composite.sha256's "proxy" line, the manifest the
// proxy itself checks, proxy_shell.cpp; without it, the same bytes as the kept CvGameCore_Expansion2_x86.dll mean Vox
// Populi's DLL is back in the proxy's place: Vox Populi installed again over the patch); (2) is another
// CvGameCore_Expansion2.dll under the player's MODS folder (Vox Populi also in MODS beside the modpack form, a second
// copy, a mod with a DLL of its own): when the mods holding it are activated, the game loads that DLL instead [I:
// 0860's finding 4]. Read only; SHA-256 through bcrypt.dll by name (the helper's imports stay kernel32, user32, gdi32,
// shell32, as SystemLines' advapi32).
const wchar_t* const kGameDll = L"CvGameCore_Expansion2.dll";

bool Sha256OfFile(const std::wstring& path, std::string* hex)
{
	typedef LONG(WINAPI * OpenAlgFn)(void**, const wchar_t*, const wchar_t*, ULONG);
	typedef LONG(WINAPI * CreateHashFn)(void*, void**, unsigned char*, ULONG, unsigned char*, ULONG, ULONG);
	typedef LONG(WINAPI * HashDataFn)(void*, unsigned char*, ULONG, ULONG);
	typedef LONG(WINAPI * FinishHashFn)(void*, unsigned char*, ULONG, ULONG);
	typedef LONG(WINAPI * DestroyHashFn)(void*);
	typedef LONG(WINAPI * CloseAlgFn)(void*, ULONG);
	hex->clear();
	HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, OPEN_EXISTING,
	                       FILE_FLAG_SEQUENTIAL_SCAN, NULL);
	if (h == INVALID_HANDLE_VALUE) return false;
	HMODULE bc = LoadLibraryW(L"bcrypt.dll");
	OpenAlgFn openAlg = bc ? (OpenAlgFn)GetProcAddress(bc, "BCryptOpenAlgorithmProvider") : NULL;
	CreateHashFn createHash = bc ? (CreateHashFn)GetProcAddress(bc, "BCryptCreateHash") : NULL;
	HashDataFn hashData = bc ? (HashDataFn)GetProcAddress(bc, "BCryptHashData") : NULL;
	FinishHashFn finishHash = bc ? (FinishHashFn)GetProcAddress(bc, "BCryptFinishHash") : NULL;
	DestroyHashFn destroyHash = bc ? (DestroyHashFn)GetProcAddress(bc, "BCryptDestroyHash") : NULL;
	CloseAlgFn closeAlg = bc ? (CloseAlgFn)GetProcAddress(bc, "BCryptCloseAlgorithmProvider") : NULL;
	void* alg = NULL;
	void* hash = NULL;
	bool ok = false;
	std::vector<unsigned char> buf(1 << 16);
	unsigned char out[32];
	if (openAlg && createHash && hashData && finishHash && destroyHash && closeAlg &&
	    openAlg(&alg, L"SHA256", NULL, 0) == 0 && createHash(alg, &hash, NULL, 0, NULL, 0, 0) == 0)
	{
		ok = true;
		for (;;)
		{
			DWORD got = 0;
			if (!ReadFile(h, &buf[0], (DWORD)buf.size(), &got, NULL) || (got && hashData(hash, &buf[0], got, 0) != 0))
			{
				ok = false;
				break;
			}
			if (got == 0) break;
		}
		ok = ok && finishHash(hash, out, 32, 0) == 0;
	}
	if (ok)
	{
		char b[3];
		for (int i = 0; i < 32; ++i)
		{
			_snprintf_s(b, 3, _TRUNCATE, "%02x", out[i]);
			*hex += b;
		}
	}
	if (hash) destroyHash(hash);
	if (alg) closeAlg(alg, 0);
	if (bc) FreeLibrary(bc);
	CloseHandle(h);
	return ok;
}

bool FileThere(const std::wstring& p)
{
	DWORD a = GetFileAttributesW(p.c_str());
	return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

// shell_composite.sha256's "proxy <64 hex>" line (proxy/tools/shell_manifest.py's format), lower case; "" when none.
std::string ManifestProxySha(const std::wstring& manifest)
{
	std::string text;
	if (!ReadSmallFile(manifest, &text)) return std::string();
	size_t at = 0;
	while (at < text.size())
	{
		size_t nl = text.find('\n', at);
		if (nl == std::string::npos) nl = text.size();
		const std::string line = Trim(text.substr(at, nl - at));
		at = nl + 1;
		if (line.compare(0, 6, "proxy ") != 0 && line.compare(0, 6, "proxy\t") != 0) continue;
		std::string h = Trim(line.substr(6));
		if (h.size() != 64) return std::string();
		for (size_t i = 0; i < h.size(); ++i)
		{
			char c = h[i];
			if (c >= 'A' && c <= 'F') h[i] = (char)(c - 'A' + 'a');
			else if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return std::string();
		}
		return h;
	}
	return std::string();
}

// Every CvGameCore_Expansion2.dll in dir and its sub-folders down to depth levels (no links followed), except in the
// folders of skip (full paths; ticket 0903: the helper's folder and the pack's x64 folder); at most 32.
void FindGameDlls(const std::wstring& dir, int depth, const std::vector<std::wstring>& skip, std::vector<std::wstring>* out)
{
	if (out->size() >= 32) return;
	const std::wstring full = FullPath(dir);
	bool skipped = false;
	for (size_t i = 0; i < skip.size() && !skipped; ++i) skipped = _wcsicmp(full.c_str(), skip[i].c_str()) == 0;
	if (!skipped && FileThere(dir + L"\\" + kGameDll))
		out->push_back(dir + L"\\" + kGameDll);
	if (depth <= 0) return;
	std::vector<std::wstring> subs;
	WIN32_FIND_DATAW fd;
	HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
	if (h == INVALID_HANDLE_VALUE) return;
	do
		if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
		    wcscmp(fd.cFileName, L".") != 0 && wcscmp(fd.cFileName, L"..") != 0)
			subs.push_back(fd.cFileName);
	while (FindNextFileW(h, &fd));
	FindClose(h);
	std::sort(subs.begin(), subs.end());
	for (size_t i = 0; i < subs.size(); ++i) FindGameDlls(dir + L"\\" + subs[i], depth - 1, skip, out);
}

std::wstring ResolveW(const std::wstring& base, const std::wstring& p);  // below, beside the report verb

struct GameDll
{
	std::vector<std::wstring> lines;  // what was found, one fact per line
	std::wstring warning;             // the plain message for the player; empty when the game will load the proxy
	GameDll() {}
};

// self: the helper's folder (the proxy's); cfg: config.ini (its folder holds MODS); ini: vpproxy.ini (its x64_dir=,
// default VP64 beside the helper, holds the patch's own 64-bit CvGameCore_Expansion2.dll, which the game never loads
// and which is not "another game DLL": ticket 0903); patchOn: config.ini holds the patch's settings (on or partial),
// the only state in which a DLL that is not the proxy draws the grey world.
GameDll CheckGameDll(const std::wstring& self, const std::wstring& cfg, const std::wstring& ini, bool patchOn)
{
	GameDll g;
	const std::wstring here = FullPath(self);
	std::string xv;
	const std::wstring x64Dir =
	    FullPath(ResolveW(here, IniGet(ini, "x64_dir", &xv) && !xv.empty() ? Widen(xv) : std::wstring(L"VP64")));
	const std::wstring dll = here + L"\\" + kGameDll;
	const std::wstring kept = here + L"\\CvGameCore_Expansion2_x86.dll";
	std::string dllSha, keptSha;
	const bool haveKept = FileThere(kept) && Sha256OfFile(kept, &keptSha);
	const std::string want = ManifestProxySha(here + L"\\shell_composite.sha256");
	bool notProxy = false;
	if (!FileThere(dll))
		g.lines.push_back(L"game DLL: none in " + here + L" (the game cannot load the patch from this folder)");
	else if (!Sha256OfFile(dll, &dllSha))
		g.lines.push_back(L"game DLL: " + dll + L" cannot be read (Windows error " + Num(GetLastError()) + L")");
	else if (!want.empty() && dllSha == want)
		g.lines.push_back(L"game DLL: " + dll + L" is the patch's proxy (SHA-256 " + Widen(dllSha.substr(0, 16)) +
		                  L"..., as shell_composite.sha256 names it)");
	else if (!want.empty())
	{
		notProxy = true;
		g.lines.push_back(L"game DLL: " + dll + L" is NOT the patch's proxy (SHA-256 " + Widen(dllSha.substr(0, 16)) +
		                  L"..., shell_composite.sha256 names " + Widen(want.substr(0, 16)) + L"...)" +
		                  (haveKept && dllSha == keptSha ? L"; it is the kept Vox Populi DLL's bytes" : L""));
	}
	else if (haveKept && dllSha == keptSha)
	{
		notProxy = true;
		g.lines.push_back(L"game DLL: " + dll + L" is NOT the patch's proxy: it has the bytes of the kept Vox Populi DLL "
		                  L"CvGameCore_Expansion2_x86.dll (SHA-256 " + Widen(dllSha.substr(0, 16)) + L"...)");
	}
	else
		g.lines.push_back(L"game DLL: " + dll + L" (SHA-256 " + Widen(dllSha.substr(0, 16)) +
		                  L"...) not checked: no shell_composite.sha256 beside the helper names the proxy");
	// other game DLLs under the player's MODS folder (the folder of config.ini: My Games)
	std::wstring mods;
	{
		const size_t k = cfg.find_last_of(L"\\/");
		if (k != std::wstring::npos) mods = FullPath(cfg.substr(0, k) + L"\\MODS");
	}
	std::vector<std::wstring> others;
	std::vector<std::wstring> skip;
	skip.push_back(here);
	skip.push_back(x64Dir);
	if (!mods.empty() && IsDir(mods)) FindGameDlls(mods, 2, skip, &others);
	for (size_t i = 0; i < others.size(); ++i)
	{
		std::string s;
		const bool same = haveKept && Sha256OfFile(others[i], &s) && s == keptSha;
		g.lines.push_back(L"game DLL also in MODS: " + others[i] +
		                  (same ? L" (the bytes of the Vox Populi DLL kept beside the patch)" : L""));
	}
	if (others.empty()) g.lines.push_back(L"game DLL also in MODS: none" + (mods.empty() ? L"" : L" (" + mods + L")"));
	if (!patchOn) return g;
	const std::wstring off = L" Or switch the patch off: close the game and run \"vp64helper.exe off\" in " + here +
	                         L" (it puts your own game settings back).";
	if (notProxy)
		g.warning = L"The game's DLL in " + here + L" is no longer the patch's: Vox Populi was probably installed "
		            L"again over the patch. While config.ini keeps the patch's settings, every game shows a grey or flat "
		            L"red map without terrain. Run the patch's installer again, after Vox Populi (it puts your own "
		            L"settings back first)." + off;
	else if (!others.empty())
	{
		const bool inMods = !mods.empty() && here.size() > mods.size() && _wcsnicmp(here.c_str(), mods.c_str(), mods.size()) == 0 &&
		                    here[mods.size()] == L'\\';
		g.warning = L"Another game DLL is in your MODS folder (" + others[0] +
		            (others.size() > 1 ? L" and " + Num((unsigned long)(others.size() - 1)) + L" more" : std::wstring()) +
		            L"). When the mods that hold it are activated, the game loads that DLL instead of the patch's, and "
		            L"every game shows a grey or flat red map without terrain while config.ini keeps the patch's settings. " +
		            (inMods ? L"Keep only one Vox Populi in MODS, and activate only that one."
		                    : L"With Vox Populi as a modpack, activate nothing in MODS: start games from the main menu, not "
		                      L"from the Mods menu, or remove the copy in MODS.") +
		            off;
	}
	return g;
}

// ---- ticket 0877: overlays (fork issue #14: with RivaTuner Statistics Server running the world stays grey) ---------
// What the helper can see from outside the game: the known overlay programs running now (VpOverlays::RunningPrograms)
// and the compositor's own LOUD overlay lines in shell_composite.log (the last game: RTSS's hook module found in the
// EXE's process, a Present hook taken over). The warning names RTSS for the player, with the way out.
struct OverlayCheck
{
	std::string programs;                 // the "overlay programs running: ..." line, with its line end
	std::vector<std::string> shellLines;  // up to 4 distinct "LOUD: overlay" lines of the last game's shell_composite.log
	std::wstring warning;                 // the player's message; empty when no grave overlay is seen
};
OverlayCheck CheckOverlays(const std::wstring& compositeLog);
std::wstring CompositeLogPath(const std::wstring& self, const std::wstring& cfg);

// ---- ticket 0875 (epic 0686 F1): the frame hand-over's sync of the last game -------------------------------------------
// A driver that refuses the shared fence moves the ring to CPU sync (about +2.8 ms a frame on NVIDIA); the compositor then
// writes a "LOUD: ring sync:" line with the failing step and its HRESULT (shell/frame/ring_source.cpp). The report names
// the last generation's line, the ring_* keys of the last "pacing totals:" line, and up to 3 distinct LOUD lines.
struct RingSyncCheck
{
	std::string generation;         // the last "ring source: generation ... opened: ..." line, from "generation"
	std::string totals;             // "ring_sync=... ring_sync_why=... ring_cpu_fallbacks=..." of the last pacing totals
	std::vector<std::string> loud;  // distinct "LOUD: ring sync:" lines
};
RingSyncCheck CheckRingSync(const std::wstring& compositeLog);

int CmdStatus(const std::wstring& cfg, const std::wstring& ini, const std::wstring& opt)
{
	cfgini::Result d;
	cfgini::State cst = cfgini::Status(cfg, &d);
	const wchar_t* names[] = {L"off", L"on", L"partial", L"nofile"};
	Out(std::wstring(L"status: config.ini ") + names[(int)cst] + L" (" + cfg + L")");
	if (!d.keys.empty()) Out(L"status: keys that differ: " + Join(d.keys));
	if (!d.error.empty()) Out(L"status: note: " + Widen(d.error));
	// issue 0030: the switch's second file
	cfgini::Result od;
	cfgini::State ost = cfgini::RendererStatus(opt, &od);
	std::string otext;
	bool odec = false;
	int ov = ReadSmallFile(opt, &otext, false) ? cfgini::RendererValue(otext, &odec) : 0;
	Out(std::wstring(L"status: VP64Options.ini ") + names[(int)ost] + L" (" + opt + L"): ServerRenderer = " + Num(ov) +
	    (odec ? L"" : L" (default)"));
	if (!od.error.empty()) Out(L"status: VP64Options.ini note: " + Widen(od.error));
	// the switch as a whole: on or off only when both files agree
	cfgini::State st = cst == cfgini::State::NoFile ? cst
	                   : cst == ost                 ? cst
	                                                : cfgini::State::Partial;
	if (st != cst) Out(std::wstring(L"status: switch ") + names[(int)st] + L" (config.ini and VP64Options.ini differ)");
	std::string mode, failed;
	bool have = GetFileAttributesW(ini.c_str()) != INVALID_FILE_ATTRIBUTES;
	if (!have) Out(L"status: options file: none at " + ini);
	else
	{
		Out(L"status: mode: " + (IniGet(ini, "mode", &mode) ? Widen(mode) : std::wstring(L"(not set)")));
		Out(L"status: failed: " + (IniGet(ini, "failed", &failed) ? Widen(failed) : std::wstring(L"(not set)")));
	}
	// ticket 0872: the DLL the game would load (K15's grey world); lines only, the exit code stays the switch's
	const GameDll g = CheckGameDll(ExeDir(), cfg, ini, cst == cfgini::State::On || cst == cfgini::State::Partial);
	for (size_t i = 0; i < g.lines.size(); ++i) Out(L"status: " + g.lines[i]);
	if (!g.warning.empty()) Out(L"status: WARNING: " + g.warning);
	// ticket 0877: overlays (lines only, the exit code stays the switch's)
	const OverlayCheck oc = CheckOverlays(CompositeLogPath(ExeDir(), cfg));
	std::string pl = oc.programs;
	if (!pl.empty() && pl[pl.size() - 1] == '\n') pl.erase(pl.size() - 1);
	Out(L"status: " + Widen(pl));
	for (size_t i = 0; i < oc.shellLines.size(); ++i) Out(L"status: last game (shell_composite.log): " + Widen(oc.shellLines[i]));
	if (!oc.warning.empty()) Out(L"status: WARNING: " + oc.warning);
	switch (st)
	{
	case cfgini::State::Off: return 0;
	case cfgini::State::On: return 3;
	case cfgini::State::Partial: return 4;
	default: return 5;
	}
}

// ---- visual-additions on / off / status (ticket 4931) ------------------------------------------------------------
// The installer's one line (docs/extras/flags-and-messages-design.md 1.7, proposal 4.1): [Extras] EnableVisualAdditions.
// on writes 1 (nothing when a line already decides 1), off writes 0 (likewise), status prints the value the options parser
// would take and whether a line decides it. Never a feature flag, never ServerRenderer, no side file. Exit 0 ok, 1 failed
// (nothing changed), 2 usage.
int CmdVisualAdditions(const std::wstring& sub, const std::wstring& opt)
{
	const char* const key = cfgini::kVisualAdditionsKey;
	if (sub == L"status")
	{
		std::string t;
		const bool have = ReadSmallFile(opt, &t, false);
		if (have && t.size() >= 2 && ((unsigned char)t[0] == 0xFF && (unsigned char)t[1] == 0xFE ||
		                              (unsigned char)t[0] == 0xFE && (unsigned char)t[1] == 0xFF))
		{
			Out(L"visual-additions: FAILED: " + opt + L" is saved as UTF-16; save it as UTF-8 or ANSI");
			return 1;
		}
		bool dec = false;
		const int v = have ? cfgini::OptionValue(t, key, cfgini::kVisualAdditionsMin, cfgini::kVisualAdditionsMax,
		                                         cfgini::kVisualAdditionsDefault, &dec)
		                   : cfgini::kVisualAdditionsDefault;
		Out(L"visual-additions: status: " + Widen(key) + L" = " + Num((unsigned long)v) +
		    (dec ? L" (a line in " + opt + L" decides it)"
		         : have ? L" (default: no line of it in " + opt + L")" : L" (default: no file " + opt + L")") +
		    (v ? L": visual additions on" : L": visual additions off"));
		return 0;
	}
	const int want = sub == L"on" ? 1 : 0;
	cfgini::Result r = cfgini::SetOptionLine(opt, cfgini::kExtrasSection, key, want);
	if (!r.ok)
	{
		Out(L"visual-additions " + sub + L": FAILED: " + Widen(r.error));
		return 1;
	}
	Out(L"visual-additions " + sub + L": ok: " + opt + L": " + Widen(key) + L" = " + Num((unsigned long)want) +
	    (r.keys.empty() ? L" already" : L" written"));
	return 0;
}

// ---- terrain-cap on / off / status (ticket 0984) ---------------------------------------------------------------------
// GraphicsSettingsDX11.ini's Terrain64Chunks capped at 16 (cfgini::TerrainCapOn/Off/Status, proxy_cfgini.h): the
// installer's on in every configuration, the patch's removal's off. Not part of the one switch: `off` keeps the cap (the
// 32-bit game has the same fault at Terrain Detail Minimum). Exit: on/off 0 ok, 1 failed (nothing changed); status 0 off,
// 3 on, 4 partial, 5 no file; 2 usage.
int CmdTerrainCap(const std::wstring& sub, const std::wstring& gfx)
{
	if (sub == L"status")
	{
		cfgini::Result d;
		cfgini::State st = cfgini::TerrainCapStatus(gfx, &d);
		const wchar_t* names[] = {L"off", L"on", L"partial", L"nofile"};
		Out(L"terrain-cap: status: " + std::wstring(names[(int)st]) + L": " + gfx +
		    (d.note.empty() ? L"" : L": " + Widen(d.note)) + (d.keys.empty() ? L"" : L"; keys " + Join(d.keys)) +
		    (d.error.empty() ? L"" : L"; " + Widen(d.error)));
		switch (st)
		{
		case cfgini::State::Off: return 0;
		case cfgini::State::On: return 3;
		case cfgini::State::Partial: return 4;
		default: return 5;
		}
	}
	cfgini::Result r = sub == L"on" ? cfgini::TerrainCapOn(gfx) : cfgini::TerrainCapOff(gfx);
	if (!r.ok)
	{
		Out(L"terrain-cap " + sub + L": FAILED: " + Widen(r.error));
		return 1;
	}
	Out(L"terrain-cap " + sub + L": ok: " + (r.keys.empty() ? L"nothing written" : L"written " + Join(r.keys)) +
	    (r.note.empty() ? L"" : L": " + Widen(r.note)));
	return 0;
}

// ---- the bug report zip's arguments (ticket 5456; CmdBundle below) --------------------------------------------------
struct BundleArgs
{
	std::wstring cfg, ini, opt;   // config.ini, vpproxy.ini, VP64Options.ini
	std::wstring errorReport;     // an error report folder to pack (the popup's), else empty: the last game's newest
	int dumps;                    // crash dumps: 0 left out, 1 packed, -1 ask (a box, default No)
	bool ask;                     // the boxes: the question first (the double-click, the Start-menu entry, the popup)
	bool noUi;                    // print the lines, open nothing (the tests; COMMON rule 14)
	unsigned long long cap;       // the zip's size limit in bytes
	HWND owner;                   // MC-B #39314: the popup's window, the owner of the bundle's boxes (else none)
	BundleArgs() : dumps(0), ask(false), noUi(false), cap(0), owner(NULL) {}
};
int CmdBundle(const BundleArgs& a, std::wstring* zipOut);
// The popup's bundle (ticket 5456): the player's config.ini when the report folder sits where the patch writes it,
// <folder of config.ini>\VP64\reports\<name>; else empty (no "Make bug report zip" button).
std::wstring ConfigOfReport(const std::wstring& report);
const wchar_t* const kBundleLabel = L"Make bug report zip";   // ticket 5456: the popup's button

// ---- the popup -----------------------------------------------------------------------------------------------------
struct Popup
{
	std::wstring report;      // full path
	bool reportExists;
	bool remove;              // "Remove 64bit patch" offered (D240, ticket 0682: failed, the patch stayed on)
	bool removed;             // it was pressed and off succeeded
	std::wstring cfg, ini, opt;  // for remove (opt: VP64Options.ini, issue 0030)
	Log log;                  // failed: <report>\helper.log (the remove's line goes there too)
	std::vector<std::wstring> lines;
	std::wstring bundleCfg;   // ticket 5456: "Make bug report zip" offered with this config.ini (ConfigOfReport)
	Popup() : reportExists(false), remove(false), removed(false) {}
};

void ReportLines(Popup& p, const std::wstring& reportArg, const std::wstring& options)
{
	p.report = FullPath(reportArg);
	p.reportExists = IsDir(p.report);
	if (p.reportExists)
	{
		std::wstring sum = FirstLine(p.report + L"\\popup-summary.txt");
		// Ticket 0511: when the server named its own reason, that reason is the popup's first line, and the proxy's
		// summary (the stage and code, e.g. "server-death: PeerDied") follows as the details.
		const std::wstring why = ReportServerReason(p.report);
		// Ticket 0681: a save made with other mods keeps its plain first line; the server's reason follows the summary
		// (ticket 5245: a cut save file, likewise)
		const std::string st = ReportStage(p.report);
		const bool saveMods = st == kStageSaveMods || st == kStageSaveIncomplete || SaveRefusedHead(st) != NULL;
		if (!why.empty() && !saveMods)
		{
			p.lines.insert(p.lines.begin(), std::wstring(kReasonHead) + why);
			if (!sum.empty()) sum = L"Details: " + sum;
		}
		// Ticket 5371: the mixed-lobby stop's summary (proxy_rt.cpp kMixedLobbyWords) says what kMixedLobbyHead says, in
		// nearly the same words; the popup does not say it twice (the file stays in the report folder). Without the file
		// the default summary (what the report holds) is shown as for every stage.
		const bool headSaysIt = st == kStageMultiplayer && why.empty() && !sum.empty();
		if (st == kStageJoinHost)   // ticket 5836: the head says it all; nothing to send in, no zip
		{
			p.lines.push_back(L"Report: " + p.report);
			return;
		}
		if (!headSaysIt) p.lines.push_back(sum.empty() ? std::wstring(kDefaultSummary) : sum);
		if (st == kStageSaveMods)   // ticket 5494: development Vox Populi data, a likely cause of the mods mismatch
		{
			const std::wstring vd = VpDataSentence(p.report);
			if (!vd.empty()) p.lines.push_back(vd);
		}
		if (!why.empty() && saveMods) p.lines.push_back(L"Details: " + why);
		if (HasDump(p.report)) p.lines.push_back(kDump);
		p.lines.push_back(L"Report: " + p.report);
	}
	else
	{
		p.lines.push_back(L"The error report could not be found at " + p.report + L". The patch's log, vpproxy.log, says why.");
	}
	std::string h;
	p.lines.push_back(IniGet(options, "handin", &h) && !h.empty() ? Widen(h) : std::wstring(kDefaultHandin));
	p.lines.push_back(kPublic);
	// ticket 5456 (fork issue #74): one zip of the patch's logs, the newest saves and the game's own logs, when the
	// report folder names the player's folder
	if (p.ini.empty()) p.ini = options;
	p.bundleCfg = ConfigOfReport(p.report);
}

void OpenFolder(const std::wstring& dir, bool noUi)
{
	if (noUi)
	{
		Out(L"open: explorer " + dir);
		return;
	}
	ShellExecuteW(NULL, L"explore", dir.c_str(), NULL, NULL, SW_SHOWNORMAL);
}

const int kIdOpen = 101, kIdClose = 102, kIdRemove = 103, kIdBundle = 104;
Popup* g_popup = NULL;
HFONT g_font = NULL;
HWND g_edit = NULL;

// "Make bug report zip" (ticket 5456): the bundle with this error report in it (the boxes ask first, and about a crash
// dump); returns the line the popup adds.
std::wstring DoBundle(Popup& p, bool noUi, HWND owner)
{
	BundleArgs a;
	a.owner = owner;
	a.cfg = p.bundleCfg;
	a.ini = p.ini;
	a.opt = FullPath(cfgini::OptionsIniPath(a.cfg));
	a.errorReport = p.report;
	a.dumps = -1;
	a.ask = true;
	a.noUi = noUi;
	std::wstring zip;
	const int rc = CmdBundle(a, &zip);
	const std::wstring what = std::wstring(kBundleLabel) + L" pressed: " +
	                          (rc == 0 ? (zip.empty() ? std::wstring(L"not made (the player said no)") : L"written " + zip)
	                                   : L"FAILED (exit " + Num((unsigned long)rc) + L")");
	if (!p.log.path.empty()) p.log(what);   // failed: helper.log and its console line
	else Out(L"popup: " + what);
	if (rc != 0) return std::wstring(kBundleLabel) + L": the zip could not be written (see the message before).";
	if (zip.empty()) return std::wstring();
	return std::wstring(kBundleLabel) + L": done, " + zip + L". Attach this zip to the issue.";
}

// MC-B #39314: the popup's buttons, each with whether it was enabled (the bundle turns them all off while it runs)
BOOL CALLBACK CollectButton(HWND h, LPARAM lp)
{
	wchar_t c[16];
	if (GetClassNameW(h, c, 16) && lstrcmpiW(c, L"Button") == 0)
		((std::vector<std::pair<HWND, BOOL> >*)lp)->push_back(std::make_pair(h, IsWindowEnabled(h)));
	return TRUE;
}

void Bundle(HWND hwnd)
{
	// the bundle runs on this window's thread and its boxes are modal to the popup: every button is off until it ends,
	// so neither a second bundle nor "Remove 64bit patch" can start in the middle of one (MC-B #39314)
	std::vector<std::pair<HWND, BOOL> > buttons;
	EnumChildWindows(hwnd, CollectButton, (LPARAM)&buttons);
	for (size_t i = 0; i < buttons.size(); ++i) EnableWindow(buttons[i].first, FALSE);
	const std::wstring add = DoBundle(*g_popup, false, hwnd);
	for (size_t i = 0; i < buttons.size(); ++i) EnableWindow(buttons[i].first, buttons[i].second);
	if (add.empty()) return;
	int n = GetWindowTextLengthW(g_edit);
	std::vector<wchar_t> buf(n + 1);
	GetWindowTextW(g_edit, &buf[0], n + 1);
	std::wstring text = std::wstring(&buf[0]) + L"\r\n\r\n" + add;
	SetWindowTextW(g_edit, text.c_str());
}

// "Remove 64bit patch" (D240, ticket 0682): the off switch (DoOff), logged to helper.log; returns the line the popup adds.
std::wstring DoRemove(Popup& p, bool* ok)
{
	std::wstring m;
	bool untouched = false;
	*ok = DoOff(p.cfg, p.ini, p.opt, &m, &untouched);
	p.log(std::wstring(L"Remove 64bit patch pressed: off ") + (*ok ? L"ok: " : L"FAILED: ") + m);
	if (*ok)
	{
		// ticket 0984 (the MC, 2026-11-30): removing the patch also gives back the player's Terrain64Chunks (the off
		// switch alone keeps the cap); a failure here is logged and does not undo the switch-off
		cfgini::Result tc = cfgini::TerrainCapOff(cfgini::GraphicsIniPath(p.cfg));
		p.log(std::wstring(L"Remove 64bit patch: terrain-cap off ") + (tc.ok ? L"ok: " : L"FAILED: ") +
		      (tc.ok ? (tc.keys.empty() ? L"nothing written" : L"written " + Join(tc.keys)) + (tc.note.empty() ? L"" : L": " + Widen(tc.note))
		             : Widen(tc.error)));
	}
	if (*ok) p.removed = true;
	if (*ok && untouched)
		return std::wstring(kRemoveLabel) + L": the patch is switched off, but your config.ini was left as it is: the patch's "
		       L"record of your own settings (vp64-config-side.ini) was missing or unreadable. " + ConfigByHandText();
	if (*ok)
		return std::wstring(kRemoveLabel) + L": done. The patch is switched off and your own settings are back: the next "
		       L"start is the normal 32-bit game. To switch the patch on again, run vp64helper.exe on (beside the patch's "
		       L"DLL).";
	return std::wstring(kRemoveLabel) + L" did not work: " + m + L". Close the game if it still runs, then run "
	       L"vp64helper.exe off (beside the patch's DLL).";
}

void Remove(HWND button)
{
	bool ok = false;
	std::wstring add = DoRemove(*g_popup, &ok);
	int n = GetWindowTextLengthW(g_edit);
	std::vector<wchar_t> buf(n + 1);
	GetWindowTextW(g_edit, &buf[0], n + 1);
	std::wstring text = std::wstring(&buf[0]) + L"\r\n\r\n" + add;
	SetWindowTextW(g_edit, text.c_str());
	if (ok) EnableWindow(button, FALSE);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
	switch (msg)
	{
	case WM_COMMAND:
		if (LOWORD(wp) == kIdOpen && g_popup && g_popup->reportExists) OpenFolder(g_popup->report, false);
		else if (LOWORD(wp) == kIdRemove && g_popup && g_popup->remove && !g_popup->removed) Remove((HWND)lp);
		else if (LOWORD(wp) == kIdBundle && g_popup && !g_popup->bundleCfg.empty()) Bundle(hwnd);   // ticket 5456
		else if (LOWORD(wp) == kIdClose || LOWORD(wp) == IDCANCEL) DestroyWindow(hwnd);
		return 0;
	case WM_CLOSE:
		DestroyWindow(hwnd);
		return 0;
	case WM_DESTROY:
		PostQuitMessage(0);
		return 0;
	}
	return DefWindowProcW(hwnd, msg, wp, lp);
}

int ShowWindowed(Popup& p)
{
	g_popup = &p;
	NONCLIENTMETRICSW ncm;
	ncm.cbSize = sizeof(ncm);
	if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0)) g_font = CreateFontIndirectW(&ncm.lfMessageFont);
	if (!g_font) g_font = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
	HINSTANCE inst = GetModuleHandleW(NULL);
	WNDCLASSW wc;
	ZeroMemory(&wc, sizeof(wc));
	wc.lpfnWndProc = WndProc;
	wc.hInstance = inst;
	wc.hCursor = LoadCursorW(NULL, MAKEINTRESOURCEW(32512) /* IDC_ARROW */);
	wc.hIcon = LoadIconW(NULL, MAKEINTRESOURCEW(32515) /* IDI_WARNING */);
	wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
	wc.lpszClassName = L"VP64HelperPopup";
	RegisterClassW(&wc);
	UINT dpi = 96;
	HDC dc = GetDC(NULL);
	if (dc)
	{
		dpi = (UINT)GetDeviceCaps(dc, LOGPIXELSY);
		ReleaseDC(NULL, dc);
	}
	const int W = MulDiv(660, dpi, 96), H = MulDiv(360, dpi, 96), m = MulDiv(12, dpi, 96), bw = MulDiv(150, dpi, 96),
	          bh = MulDiv(28, dpi, 96);
	RECT r = {0, 0, W, H};
	DWORD style = WS_CAPTION | WS_SYSMENU | WS_POPUP;
	AdjustWindowRect(&r, style, FALSE);
	int ww = r.right - r.left, wh = r.bottom - r.top;
	int x = (GetSystemMetrics(SM_CXSCREEN) - ww) / 2, y = (GetSystemMetrics(SM_CYSCREEN) - wh) / 2;
	HWND hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_DLGMODALFRAME, wc.lpszClassName, kTitle, style, x, y, ww, wh, NULL,
	                            NULL, inst, NULL);
	if (!hwnd) return 1;
	std::wstring text;
	for (size_t i = 0; i < p.lines.size(); ++i) text += (i ? L"\r\n\r\n" : L"") + p.lines[i];
	g_edit = CreateWindowExW(0, L"EDIT", text.c_str(), WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY |
	                                                       ES_AUTOVSCROLL,
	                         m, m, W - 2 * m, H - 3 * m - bh, hwnd, NULL, inst, NULL);
	std::vector<HWND> kids(1, g_edit);
	const bool bundle = !p.bundleCfg.empty();   // ticket 5456
	int nb = 2 + (p.remove ? 1 : 0) + (bundle ? 1 : 0), xb = W - nb * (bw + m);
	kids.push_back(CreateWindowExW(0, L"BUTTON", L"Open folder", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON |
	                                                                 (p.reportExists ? 0 : WS_DISABLED),
	                               xb, H - m - bh, bw, bh, hwnd, (HMENU)(INT_PTR)kIdOpen, inst, NULL));
	if (bundle)
	{
		xb += bw + m;
		kids.push_back(CreateWindowExW(0, L"BUTTON", kBundleLabel, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, xb,
		                               H - m - bh, bw, bh, hwnd, (HMENU)(INT_PTR)kIdBundle, inst, NULL));
	}
	if (p.remove)
	{
		xb += bw + m;
		kids.push_back(CreateWindowExW(0, L"BUTTON", kRemoveLabel, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, xb,
		                               H - m - bh, bw, bh, hwnd, (HMENU)(INT_PTR)kIdRemove, inst, NULL));
	}
	HWND close = CreateWindowExW(0, L"BUTTON", L"Close", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
	                             W - bw - m, H - m - bh, bw, bh, hwnd, (HMENU)(INT_PTR)kIdClose, inst, NULL);
	kids.push_back(close);
	for (size_t i = 0; i < kids.size(); ++i) SendMessageW(kids[i], WM_SETFONT, (WPARAM)g_font, TRUE);
	ShowWindow(hwnd, SW_SHOWNORMAL);
	SetForegroundWindow(hwnd);
	SetFocus(close);
	MSG msg;
	while (GetMessageW(&msg, NULL, 0, 0) > 0)
	{
		if (IsDialogMessageW(hwnd, &msg)) continue;
		TranslateMessage(&msg);
		DispatchMessageW(&msg);
	}
	return 0;
}

void Show(Popup& p, bool noUi, const std::wstring& choice)
{
	if (!noUi)
	{
		ShowWindowed(p);
		return;
	}
	Out(std::wstring(L"popup: title: ") + kTitle);
	for (size_t i = 0; i < p.lines.size(); ++i) Out(L"popup: line: " + p.lines[i]);
	Out(std::wstring(L"popup: buttons: ") + (p.reportExists ? L"Open folder" : L"Open folder (disabled)") +
	    (p.bundleCfg.empty() ? std::wstring() : std::wstring(L" | ") + kBundleLabel) +   // ticket 5456
	    (p.remove ? std::wstring(L" | ") + kRemoveLabel : std::wstring()) + L" | Close");
	if (choice == L"open" && p.reportExists) OpenFolder(p.report, true);
	if (choice == L"bundle" && !p.bundleCfg.empty())   // ticket 5456
	{
		const std::wstring add = DoBundle(p, true, NULL);
		if (!add.empty()) Out(L"popup: added: " + add);
	}
	if (choice == L"remove" && p.remove)
	{
		bool ok = false;
		std::wstring add = DoRemove(p, &ok);
		Out(std::wstring(ok ? L"remove: off ok: " : L"remove: off FAILED: ") + add);
	}
	Out(L"popup: closed");
}

// ---- failed --------------------------------------------------------------------------------------------------------
int CmdFailed(DWORD pid, const std::wstring& reportArg, const std::wstring& cfg, const std::wstring& ini,
              const std::wstring& opt, DWORD deadlineS,
              bool noUi, const std::wstring& choice)
{
	Popup p;
	p.cfg = cfg;
	p.ini = ini;
	p.opt = opt;
	std::wstring report = FullPath(reportArg);
	Log log = {IsDir(report) ? report + L"\\helper.log" : std::wstring()};
	p.log = log;
	log(L"started for EXE pid " + Num(pid) + L", report " + report + L", config " + cfg + L", options " + ini +
	    L", deadline " + Num(deadlineS) + L" s");
	// Ticket 0635 (MC #9080): the patch switched off while config.ini was still in the patch's form (stage off-switch,
	// proxy_rt.cpp OffD33NoPlay) is not a failure of the 64-bit part: its own words, and no Remove button (it is off).
	const std::string stage = ReportStage(report);
	const bool offSwitch = stage == kStageOffSwitch;
	// D240 (ticket 0682): after a failure the patch stays on. Two stages keep the switch-off of before D240: off-switch
	// (above) and exe-build (ticket 0588: this EXE build is not supported, so every start would end with no play).
	const bool switchOff = offSwitch || stage == kStageExeBuild;
	const bool notDx11 = stage == kStageNotDx11;  // ticket 0863: nothing restored or set, no Remove button
	const bool mixedLobby = stage == kStageMultiplayer;  // ticket 5371: stays on, Remove offered, its own words
	const bool joinHost = stage == kStageJoinHost;  // ticket 5836: nothing restored or set, no Remove button
	if (stage != kStageFallbackDll && !notDx11 && !joinHost)  // ticket 0721: that stage says its own line below (0863: this one too)
	log(switchOff ? L"stage " + Widen(stage) + L": the patch is switched off after the EXE's end (no Remove button)"
	              : L"stage " + (stage.empty() ? std::wstring(L"(none named)") : Widen(stage)) +
	                    L": the patch stays on (D240); the popup offers \"" + kRemoveLabel + L"\"");
	const std::wstring offHead = L"The patch is switched off, but the game's settings file (config.ini) was still in the form "
	                             L"the patch uses. The game would have drawn a broken map, so it was ended before the map "
	                             L"appeared.";
	// 1. the EXE's end
	int code = 0;
	bool ended = false;
	HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, pid);
	if (!h)
	{
		DWORD e = GetLastError();
		if (e == ERROR_INVALID_PARAMETER)
		{
			ended = true;
			log(L"the EXE had already ended (no process " + Num(pid) + L")");
		}
		else
			log(L"cannot wait for process " + Num(pid) + L" (Windows error " + Num(e) + L"): treated as not ended");
	}
	else
	{
		DWORD w = WaitForSingleObject(h, deadlineS * 1000);
		CloseHandle(h);
		ended = w == WAIT_OBJECT_0;
		log(ended ? L"the EXE ended" : L"the EXE did not end within the deadline");
	}
	if (!ended)
	{
		log(L"nothing restored, nothing set: config.ini still holds the patch's settings");
		if (notDx11)
			p.lines.push_back(std::wstring(kNotDx11Head) + L" The game did not close within " + Num(deadlineS) +
			                  L" seconds; close it, then start the DirectX 11 version.");
		else if (joinHost)
			p.lines.push_back(std::wstring(kJoinHostStartHead) + L" The game did not close within " + Num(deadlineS) +
			                  L" seconds; close it, then start it again.");
		else if (switchOff)
			p.lines.push_back((offSwitch ? offHead + L" But the game did not close within "
			                             : L"The 64-bit part of the patch failed, and the game did not close within ") +
			                  Num(deadlineS) + L" seconds. Close the game, then run \"vp64helper off\" (beside the patch's DLL) "
			                  L"so that the next start is the normal game; config.ini was not changed yet.");
		else if (mixedLobby)  // ticket 5371: the same D240 way, in this case's words
			p.lines.push_back(std::wstring(kMixedLobbyHead) + L" The game did not close within " + Num(deadlineS) +
			                  L" seconds. The patch stays on: the next start uses the 64-bit patch again. To play with "
			                  L"players who do not run the patch, close the game, then run \"vp64helper off\" (beside the "
			                  L"patch's DLL); the next start is then the normal game.");
		else  // D240: no Remove button while the game may still run (the EXE writes config.ini at its start)
			p.lines.push_back(L"The 64-bit part of the patch failed, and the game did not close within " + Num(deadlineS) +
			                  L" seconds. The patch stays on: the next start uses the 64-bit patch again. To remove the "
			                  L"patch instead, close the game, then run \"vp64helper off\" (beside the patch's DLL); the next "
			                  L"start is then the normal game.");
		code = 3;
	}
	else if (notDx11)
	{
		// Ticket 0863: the DX9 or Touch EXE of a build the patch supports: the next DirectX 11 start uses the patch.
		log(L"stage exe-not-dx11: the game was started in its DirectX 9 or Touch version; nothing restored, nothing set, "
		    L"no Remove button: the patch stays on for the next start of the DirectX 11 version");
		p.lines.push_back(std::wstring(kNotDx11Head) + L" The game was ended before the map appeared.");
	}
	else if (joinHost)
	{
		log(L"stage multiplayer-host: the host of the joined game does not run the same patch and modpack; nothing restored, "
		    L"nothing set, no Remove button: the patch stays on");
		p.lines.push_back(kJoinHostStartHead);
	}
	else if (stage == kStageFallbackDll)
	{
		// Ticket 0721: the 32-bit DLL could not be loaded (the proxy ended the game rather than hand the EXE no context).
		// Switching the patch off would not help (the next start needs the same DLL), so: nothing restored or set, no
		// Remove button, and the way out is a new installation.
		log(L"stage fallback-dll: nothing restored, nothing set, no Remove button (the 32-bit DLL is needed with the patch "
		    L"on or off)");
		p.lines.push_back(L"The game's own 32-bit DLL, which the patch loads in place of its 64-bit part, could not be "
		                  L"loaded, so the game was ended before it could crash. The installation is partial or damaged (a "
		                  L"file missing, or taken away by an antivirus program): install the patch again. Nothing was "
		                  L"changed.");
	}
	else if (!switchOff)
	{
		// D240 (ticket 0682): nothing restored or set; "Remove 64bit patch" is the opt-in off switch, Close keeps it on.
		log(L"nothing restored, nothing set: the patch stays on (config.ini, VP64Options.ini and " + ini +
		    L" as they are); the next start uses the 64-bit patch again");
		// Ticket 0681: a save made with other mods: its own plain first line, then the same D240 choice
		// (ticket 5245: a cut save file likewise, with its own first line)
		const bool cutSave = stage == kStageSaveIncomplete;
		if (mixedLobby)
			// Ticket 5371: Remove is offered here although the patch is not at fault: "on none" needs the patch off on this
			// machine, and the button is that switch (the report's paragraph, proxy_report.cpp, names it too).
			p.lines.push_back(std::wstring(kMixedLobbyHead) + L" The patch stays on: the next start uses the 64-bit patch "
			                  L"again. \"Close\" keeps the patch on, for a game in which every player runs it. \"" +
			                  kRemoveLabel + L"\" switches the patch off on this machine and puts your own game settings "
			                  L"back, so that the next start is the normal 32-bit game, for a game with players who do not "
			                  L"run the patch (vp64helper.exe on switches it on again later).");
		else
			p.lines.push_back(std::wstring(SaveRefusedHead(stage)  // ticket 5997
			                                   ? std::wstring(SaveRefusedHead(stage)) + L" \""
			                                   : stage == kStageSaveMods || cutSave
			                                   ? std::wstring(cutSave ? kSaveIncompleteHead : kSaveModsHead) +
			                                         L" The game was ended; the next start uses the 64-bit patch again. \""
			                                   : std::wstring(stage == kStageNoAnswer  // ticket 5792
			                                                      ? kNoAnswerHead
			                                                      : L"The 64-bit part of the patch failed, so the game was ended.") +
			                                         L" The patch stays on: the next start uses the 64-bit patch again. \"") +
			                  kRemoveLabel + L"\" switches the patch off and puts your own game settings back, so that the "
			                  L"next start is the normal 32-bit game (vp64helper.exe on switches it on again later). \"Close\" "
			                  L"keeps the patch on.");
		p.remove = true;
	}
	else
	{
		// 2. config.ini back, 3. failed=1
		std::wstring m;
		bool untouched = false;
		if (!DoOffConfig(cfg, &m, &untouched))
		{
			log(L"restore FAILED: " + m + L"; failed= not written");
			p.lines.push_back((offSwitch ? offHead + L" Your config.ini could NOT be put back ("
			                             : L"The 64-bit part of the patch failed and the game was ended. Your config.ini could "
			                               L"NOT be put back (") +
			                  m + L"). Run \"vp64helper off\" (beside the patch's DLL) before the next start.");
			code = 4;
		}
		else
		{
			log((untouched ? L"not restored: " : L"restored: ") + m);
			// issue 0030: the switch's second file as off puts it back (a failure here is logged; failed=1 still makes
			// the next start the 32-bit game, for which ServerRenderer means nothing)
			std::wstring om;
			log(DoOffOptions(p.opt, &om) ? om : om + L" (failed=1 is written all the same)");
			std::wstring err;
			if (IniSet(ini, "failed", "1", &err)) log(L"failed=1 written to " + ini);
			else log(L"failed=1 NOT written: " + err);
			if (offSwitch && untouched)
				p.lines.push_back(offHead + L" Your config.ini was left as it is: the patch's record of your own settings "
				                  L"(vp64-config-side.ini) was missing or unreadable, so it could not put them back. " +
				                  ConfigByHandText());
			else if (offSwitch)
				p.lines.push_back(offHead + L" Your config.ini is back to your own settings now: start the game again and "
				                  L"it plays as the normal game, with the patch off.");
			else if (untouched)  // issue 0378: no usable side file; config.ini was left as it is (stage exe-build)
				p.lines.push_back(std::wstring(kExeBuildHead) + L" The patch is switched off: the next start is the normal game. "
				                  L"Your config.ini was left as it is: the patch's record of your own settings "
				                  L"(vp64-config-side.ini) was missing or unreadable, so it changed nothing. vp64helper.exe on "
				                  L"(beside the patch's DLL) switches the patch on again once a version of the patch that "
				                  L"supports this game build is installed.");
			else  // stage exe-build
				p.lines.push_back(std::wstring(kExeBuildHead) + L" Your config.ini is back to your own settings and the patch "
				                  L"is switched off: the next start is the normal game. vp64helper.exe on (beside the patch's "
				                  L"DLL) switches the patch on again once a version of the patch that supports this game build "
				                  L"is installed.");
			if (offSwitch)
				p.lines.push_back(L"To switch the patch back on, run vp64helper.exe on. To switch it off in future, run "
				                  L"vp64helper.exe off instead of editing vpproxy.ini by hand; it puts config.ini back for you.");
		}
	}
	ReportLines(p, reportArg, ini);
	if (!p.reportExists && code == 0) code = 1;
	log(L"popup shown");
	Show(p, noUi, choice);
	if (p.remove)
		log(p.removed ? std::wstring(L"popup closed: the patch was removed (") + kRemoveLabel + L")"
		              : std::wstring(L"popup closed: the patch stays on"));
	return code;
}

// ---- report (ticket 0861): the diagnostic report on demand ---------------------------------------------------------
// The error report's folder and its privacy rules (proxy/src/proxy_report.h), made by the player without a failure: a
// wrong picture, a stutter. See the top of this file; research/06-tooling-and-workflows/diagnostic-report.md.
const size_t kRepWholeMax = 256 * 1024;  // a log or text file up to this size is copied whole
const size_t kRepHead = 64 * 1024;       // a larger one: its first kRepHead bytes and its last kRepTail bytes
const size_t kRepTail = 192 * 1024;
const size_t kRepRunFilesMax = 40;       // *.log and *.txt files of the run folder at most
const size_t kRepRunsListed = 10;        // run folder names listed in report.txt, newest first

std::wstring EnvW(const wchar_t* name)
{
	wchar_t buf[1024];
	const DWORD n = GetEnvironmentVariableW(name, buf, 1024);
	return (n > 0 && n < 1024) ? std::wstring(buf, n) : std::wstring();
}

std::string AcpOf(const std::wstring& w)
{
	if (w.empty()) return std::string();
	const int n = WideCharToMultiByte(CP_ACP, 0, w.c_str(), (int)w.size(), NULL, 0, NULL, NULL);
	std::string a(n > 0 ? n : 0, '\0');
	if (n > 0) WideCharToMultiByte(CP_ACP, 0, w.c_str(), (int)w.size(), &a[0], n, NULL, NULL);
	return a;
}

char LowerA(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c; }
bool AlnumA(char c)
{
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || (unsigned char)c >= 0x80;
}

// Every case-insensitive occurrence of what (bounded: no letter or digit right before or after it) replaced by with.
std::string ReplaceAllA(const std::string& s, const std::string& what, const std::string& with, bool bounded)
{
	if (what.empty()) return s;
	std::string out;
	out.reserve(s.size());
	size_t i = 0;
	while (i < s.size())
	{
		bool hit = i + what.size() <= s.size();
		for (size_t k = 0; hit && k < what.size(); ++k) hit = LowerA(s[i + k]) == LowerA(what[k]);
		if (hit && (!bounded || ((i == 0 || !AlnumA(s[i - 1])) && (i + what.size() == s.size() || !AlnumA(s[i + what.size()])))))
		{
			out += with;
			i += what.size();
		}
		else
			out += s[i++];
	}
	return out;
}

// The error report's privacy scrub (proxy_report.cpp ProxyReport::Scrub, the same rules in the same order; the helper
// does not link the proxy's sources): 1. the profile folder (UTF-8 and the ANSI code page, either separator, JSON's
// doubled backslashes) becomes %USERPROFILE%; 2. the user and computer names as whole words become <user>, <computer>;
// 3. a SteamID64 (17 digits starting 7656119, not inside a longer number) becomes <steamid>.
std::string ScrubText(const std::string& text)
{
	std::string s = text;
	std::wstring prof = EnvW(L"USERPROFILE");
	while (!prof.empty() && (prof[prof.size() - 1] == L'\\' || prof[prof.size() - 1] == L'/')) prof.erase(prof.size() - 1);
	if (prof.size() > 3)
	{
		// MC-B #39314: also the folder's 8.3 short form (a long user name as NAME~1), which logs and paths may carry
		// asked once per profile path (the scrub runs for every line of helper.log and every text entry)
		static std::wstring s_prof, s_short;
		if (s_prof != prof)
		{
			s_prof = prof;
			s_short.clear();
			wchar_t sp[MAX_PATH * 2];
			const DWORD sn = GetShortPathNameW(prof.c_str(), sp, MAX_PATH * 2);
			if (sn > 0 && sn < MAX_PATH * 2 && lstrcmpiW(sp, prof.c_str()) != 0) s_short = sp;
		}
		const std::wstring shortProf = s_short;
		std::string forms[4] = {ToUtf8(prof), AcpOf(prof), ToUtf8(shortProf), AcpOf(shortProf)};
		for (int f = 0; f < 4; ++f)
		{
			if (forms[f].size() <= 3) continue;
			std::string p = forms[f], fwd = p, dbl;
			for (size_t i = 0; i < fwd.size(); ++i)
				if (fwd[i] == '\\') fwd[i] = '/';
			for (size_t i = 0; i < p.size(); ++i) dbl += p[i] == '\\' ? std::string("\\\\") : std::string(1, p[i]);
			s = ReplaceAllA(s, dbl, "%USERPROFILE%", false);
			s = ReplaceAllA(s, p, "%USERPROFILE%", false);
			s = ReplaceAllA(s, fwd, "%USERPROFILE%", false);
		}
	}
	const wchar_t* names[3] = {L"USERNAME", L"COMPUTERNAME", L"USERDOMAIN"};
	const char* subst[3] = {"<user>", "<computer>", "<computer>"};
	for (int k = 0; k < 3; ++k)
	{
		const std::wstring v = EnvW(names[k]);
		if (v.empty()) continue;
		s = ReplaceAllA(s, ToUtf8(v), subst[k], true);
		s = ReplaceAllA(s, AcpOf(v), subst[k], true);
	}
	std::string out;
	size_t i = 0;
	while (i < s.size())
	{
		if (i + 17 <= s.size() && s.compare(i, 7, "7656119") == 0 && (i == 0 || !(s[i - 1] >= '0' && s[i - 1] <= '9')))
		{
			size_t j = i;
			while (j < s.size() && s[j] >= '0' && s[j] <= '9') ++j;
			if (j - i == 17)
			{
				out += "<steamid>";
				i = j;
				continue;
			}
		}
		out += s[i++];
	}
	return out;
}

// MC-B #39314: a zip entry name, scrubbed as the texts are (a folder named after the user, an error report given by
// --report), and with no character a Windows folder cannot hold (< > : " | ? *, from the scrub's <user> marks) left in it.
std::string EntryName(const std::string& name)
{
	std::string s = HelperBundle::CleanPersonal(ScrubText(name), false);
	for (size_t i = 0; i < s.size(); ++i)
		if (strchr("<>:\"|?*", s[i]) && s[i] != 0) s[i] = '_';
	return s;
}

std::string FmtA(const char* fmt, ...)
{
	char buf[1024];
	va_list ap;
	va_start(ap, fmt);
	_vsnprintf_s(buf, sizeof(buf), _TRUNCATE, fmt, ap);
	va_end(ap);
	return buf;
}

// A file for the report: whole up to kRepWholeMax bytes; else its first kRepHead and its last kRepTail bytes, each cut
// at a line start, with one line between them that says how much was left out (the start of a log holds the build and
// the set-up lines, its end the last frames and the totals). False with *err when it cannot be read.
bool ReadForReport(const std::wstring& path, std::string* out, bool* cut, DWORD* err)
{
	unsigned long long size = 0;   // ticket 5456: the cut is HelperBundle::ReadCut's (the bundle uses larger parts)
	return HelperBundle::ReadCut(path, kRepWholeMax, kRepHead, kRepTail, "vp64helper report", out, cut, &size, err);
}

bool WriteNewFile(const std::wstring& path, const std::string& bytes, DWORD* err)
{
	HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
	if (h == INVALID_HANDLE_VALUE)
	{
		*err = GetLastError();
		return false;
	}
	DWORD put = 0;
	const BOOL ok = bytes.empty() || WriteFile(h, bytes.data(), (DWORD)bytes.size(), &put, NULL);
	*err = ok ? 0 : GetLastError();
	CloseHandle(h);
	return ok && put == bytes.size();
}

bool MakeDirsW(const std::wstring& dir)
{
	if (dir.empty()) return false;
	if (IsDir(dir)) return true;
	const size_t cut = dir.find_last_of(L"\\/");
	if (cut != std::wstring::npos && cut > 2 && !MakeDirsW(dir.substr(0, cut))) return false;
	return CreateDirectoryW(dir.c_str(), NULL) || GetLastError() == ERROR_ALREADY_EXISTS;
}

bool IsFileW(const std::wstring& p)
{
	const DWORD a = GetFileAttributesW(p.c_str());
	return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

std::wstring DirOfW(const std::wstring& p)
{
	const size_t k = p.find_last_of(L"\\/");
	return k == std::wstring::npos ? std::wstring() : p.substr(0, k);
}

std::wstring BackslashesW(std::wstring p)
{
	for (size_t i = 0; i < p.size(); ++i)
		if (p[i] == L'/') p[i] = L'\\';
	return p;
}

// proxy_rt_logic.cpp ResolvePath: an absolute path as it is, else relative to base (a leading .\ dropped).
std::wstring ResolveW(const std::wstring& base, const std::wstring& p)
{
	if (p.empty()) return p;
	if ((p.size() >= 2 && p[1] == L':') || (p.size() >= 2 && (p[0] == L'\\' || p[0] == L'/') && (p[1] == L'\\' || p[1] == L'/')))
		return BackslashesW(p);
	std::wstring r = BackslashesW(p);
	while (r.size() >= 2 && r[0] == L'.' && r[1] == L'\\') r = r.substr(2);
	return BackslashesW(base) + L"\\" + r;
}

bool IsComponentW(const std::wstring& p, size_t i, const wchar_t* name)
{
	const size_t n = wcslen(name);
	if (i + n > p.size() || _wcsnicmp(p.c_str() + i, name, n) != 0) return false;
	return (i == 0 || p[i - 1] == L'\\' || p[i - 1] == L'/') && (i + n == p.size() || p[i + n] == L'\\' || p[i + n] == L'/');
}

// The player's folder for a file of the patch, by the proxy's rules (proxy_rt_logic.cpp UserLogsDir, proxy_shell.cpp
// OutDirFor, issues 0148 and 2606): an Assets\DLC pair on the path (the modpack form) gives config.ini's folder; else the
// folder before the last MODS folder of the path; else "" (the file is not under MODS: the proxy writes beside itself).
std::wstring UserFolderFor(const std::wstring& path, const std::wstring& cfg)
{
	size_t mods = std::wstring::npos;
	bool dlc = false;
	for (size_t i = 0; i < path.size(); ++i)
	{
		if (i != 0 && path[i - 1] != L'\\' && path[i - 1] != L'/') continue;
		if (IsComponentW(path, i, L"MODS")) mods = i;
		if (IsComponentW(path, i, L"Assets") && IsComponentW(path, i + 7, L"DLC")) dlc = true;
	}
	if (dlc) return BackslashesW(DirOfW(cfg));
	if (mods != std::wstring::npos && mods >= 2) return BackslashesW(path.substr(0, mods - 1));
	return std::wstring();
}

// proxy_rt_logic.cpp IsRunFolderName: <8 digits>-<6 digits>-<digits>-<digits>.
bool IsRunFolderNameW(const std::wstring& s)
{
	struct D
	{
		static bool At(const std::wstring& t, size_t a, size_t n)
		{
			if (a + n > t.size()) return false;
			for (size_t i = a; i < a + n; ++i)
				if (t[i] < L'0' || t[i] > L'9') return false;
			return true;
		}
	};
	if (s.size() < 19 || !D::At(s, 0, 8) || s[8] != L'-' || !D::At(s, 9, 6) || s[15] != L'-') return false;
	size_t i = 16, d = 0;
	while (i < s.size() && s[i] >= L'0' && s[i] <= L'9') ++i, ++d;
	if (!d || i >= s.size() || s[i] != L'-') return false;
	++i;
	d = 0;
	while (i < s.size() && s[i] >= L'0' && s[i] <= L'9') ++i, ++d;
	return d > 0 && i == s.size();
}

// The [system] lines of the error report (proxy_report.cpp SystemText) without the lines of the EXE's own process
// (its address space and memory: the helper runs after the game). advapi32 and ntdll by name (the helper's imports stay
// kernel32, user32, gdi32, shell32).
std::string SystemLines()
{
	std::string s;
	typedef LONG(WINAPI * RtlGetVersionFn)(OSVERSIONINFOEXW*);
	HMODULE nt = GetModuleHandleW(L"ntdll.dll");
	RtlGetVersionFn rgv = nt ? (RtlGetVersionFn)GetProcAddress(nt, "RtlGetVersion") : NULL;
	OSVERSIONINFOEXW vi;
	memset(&vi, 0, sizeof(vi));
	vi.dwOSVersionInfoSize = sizeof(vi);
	if (rgv && rgv(&vi) == 0)
		s += FmtA("windows: %lu.%lu build %lu, service pack %u.%u, product type %u\n", vi.dwMajorVersion, vi.dwMinorVersion,
		          vi.dwBuildNumber, vi.wServicePackMajor, vi.wServicePackMinor, vi.wProductType);
	else
		s += "windows: RtlGetVersion not available\n";
	SYSTEM_INFO si;
	GetNativeSystemInfo(&si);
	// ticket 5365: the native machine beside GetNativeSystemInfo's (emulated on ARM64) architecture
	s += FmtA("processors: %lu (%s)\n", si.dwNumberOfProcessors, VpNativeMachine::ArchText(si.wProcessorArchitecture).c_str());
	MEMORYSTATUSEX ms;
	ms.dwLength = sizeof(ms);
	if (GlobalMemoryStatusEx(&ms))
	{
		s += FmtA("memory: physical %I64u MB, available %I64u MB when this report was made\n", ms.ullTotalPhys >> 20,
		          ms.ullAvailPhys >> 20);
		s += VpCommit::Line(ms);  // ticket 5662: the system's commit charge and limit, the page file setting (K80)
	}
	HMODULE adv = LoadLibraryW(L"advapi32.dll");
	typedef LONG(WINAPI * RegOpenFn)(HKEY, LPCSTR, DWORD, REGSAM, PHKEY);
	typedef LONG(WINAPI * RegQueryFn)(HKEY, LPCSTR, LPDWORD, LPDWORD, LPBYTE, LPDWORD);
	typedef LONG(WINAPI * RegCloseFn)(HKEY);
	RegOpenFn regOpen = adv ? (RegOpenFn)GetProcAddress(adv, "RegOpenKeyExA") : NULL;
	RegQueryFn regQuery = adv ? (RegQueryFn)GetProcAddress(adv, "RegQueryValueExA") : NULL;
	RegCloseFn regClose = adv ? (RegCloseFn)GetProcAddress(adv, "RegCloseKey") : NULL;
	for (DWORD i = 0; i < 16; ++i)
	{
		DISPLAY_DEVICEA dd;
		memset(&dd, 0, sizeof(dd));
		dd.cb = sizeof(dd);
		if (!EnumDisplayDevicesA(NULL, i, &dd, 0)) break;
		const bool primary = (dd.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE) != 0;
		const bool attached = (dd.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP) != 0;
		if (!attached && !primary) continue;
		std::string drv = "driver version not readable";
		const char* key = strstr(dd.DeviceKey, "\\System\\");
		if (!key) key = strstr(dd.DeviceKey, "\\SYSTEM\\");
		if (key && regOpen && regQuery && regClose)
		{
			HKEY hk;
			if (regOpen(HKEY_LOCAL_MACHINE, key + 1, 0, KEY_READ, &hk) == 0)
			{
				char ver[128] = "", date[128] = "";
				DWORD t = 0, n1 = sizeof(ver) - 1, n2 = sizeof(date) - 1;
				regQuery(hk, "DriverVersion", NULL, &t, (LPBYTE)ver, &n1);
				regQuery(hk, "DriverDate", NULL, &t, (LPBYTE)date, &n2);
				regClose(hk);
				if (ver[0]) drv = FmtA("driver %s (%s)", ver, date[0] ? date : "no date");
			}
		}
		std::string mode = "mode not readable";
		DEVMODEA dm;
		memset(&dm, 0, sizeof(dm));
		dm.dmSize = sizeof(dm);
		if (EnumDisplaySettingsA(dd.DeviceName, ENUM_CURRENT_SETTINGS, &dm))
			mode = FmtA("%lux%lu, %lu bpp, %lu Hz", dm.dmPelsWidth, dm.dmPelsHeight, dm.dmBitsPerPel, dm.dmDisplayFrequency);
		s += FmtA("display %lu%s: %s; %s; %s\n", i, primary ? " (primary)" : "", dd.DeviceString, drv.c_str(), mode.c_str());
	}
	s += ProxyHags::Line(regOpen, regQuery, regClose);  // ticket 0869: read only, the same line as SystemText's
	if (adv) FreeLibrary(adv);
	s += VpOverlays::ProgramsLine();  // ticket 0877: RTSS and the known overlay programs running now
	return s;
}

std::wstring CompositeLogPath(const std::wstring& self, const std::wstring& cfg)
{
	const std::wstring user = UserFolderFor(self + L"\\shell_composite.dll", cfg);
	return (user.empty() ? self : user + L"\\Logs") + L"\\shell_composite.log";
}

OverlayCheck CheckOverlays(const std::wstring& compositeLog)
{
	OverlayCheck c;
	std::string err;
	const std::vector<VpOverlays::Found> running = VpOverlays::RunningPrograms(&err);
	c.programs = "overlay programs running: " +
	             (err.empty() ? VpOverlays::Describe(running, "none of the known ones") : "not readable (" + err + ")") + "\n";
	// the compositor's lines: the start and the end of the log (the scan's line comes at its load, in the start)
	std::string text;
	bool cut = false;
	DWORD rerr = 0;
	if (ReadForReport(compositeLog, &text, &cut, &rerr))
	{
		size_t at = 0;
		while (c.shellLines.size() < 4 && (at = text.find("LOUD: overlay", at)) != std::string::npos)
		{
			size_t e = text.find_first_of("\r\n", at);
			if (e == std::string::npos) e = text.size();
			const std::string l = text.substr(at, std::min<size_t>(e - at, 400));
			if (std::find(c.shellLines.begin(), c.shellLines.end(), l) == c.shellLines.end()) c.shellLines.push_back(l);
			at = e;
		}
	}
	if (VpOverlays::AnyGrave(running))
		c.warning = L"RivaTuner Statistics Server (RTSS) is running: with it the 64-bit patch's world stays grey. ";
	else if (!c.shellLines.empty())
		c.warning = L"In the last game RivaTuner Statistics Server (RTSS) or another overlay was hooked into the game "
		            L"(shell_composite.log): with RTSS the 64-bit patch's world stays grey. ";
	if (!c.warning.empty())
		c.warning += L"Close RivaTuner Statistics Server (and MSI Afterburner, which starts it) before you start the game, "
		             L"or set RTSS's Application detection level to None for CivilizationV_DX11.exe and VP64Server.exe.";   // ticket 5135 (D366)
	return c;
}

RingSyncCheck CheckRingSync(const std::wstring& compositeLog)
{
	RingSyncCheck c;
	std::string text;
	bool cut = false;
	DWORD rerr = 0;
	if (!ReadForReport(compositeLog, &text, &cut, &rerr)) return c;
	struct L
	{
		static std::string At(const std::string& t, size_t at)
		{
			size_t e = t.find_first_of("\r\n", at);
			if (e == std::string::npos) e = t.size();
			return t.substr(at, std::min<size_t>(e - at, 400));
		}
	};
	const size_t g = text.rfind("ring source: generation ");
	if (g != std::string::npos) c.generation = L::At(text, g + strlen("ring source: "));
	const size_t p = text.rfind("pacing totals: ");
	if (p != std::string::npos)
	{
		const std::string line = L::At(text, p);
		const char* keys[3] = {"ring_sync=", "ring_sync_why=", "ring_cpu_fallbacks="};
		for (int k = 0; k < 3; ++k)
		{
			const size_t at = line.find(std::string(" ") + keys[k]);
			if (at == std::string::npos) continue;
			const size_t e = line.find(' ', at + 1);
			c.totals += (c.totals.empty() ? "" : " ") + line.substr(at + 1, (e == std::string::npos ? line.size() : e) - at - 1);
		}
	}
	size_t at = 0;
	while (c.loud.size() < 3 && (at = text.find("LOUD: ring sync:", at)) != std::string::npos)
	{
		const std::string l = L::At(text, at);
		if (std::find(c.loud.begin(), c.loud.end(), l) == c.loud.end()) c.loud.push_back(l);
		at += l.size();
	}
	return c;
}

// ---- a stored (uncompressed) zip of the report's files: no compression library, no new import (GitHub issues take a
// .zip, not a folder)
unsigned long Crc32(const std::string& d)
{
	static unsigned long table[256];
	static bool made = false;
	if (!made)
	{
		for (unsigned long n = 0; n < 256; ++n)
		{
			unsigned long c = n;
			for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320ul ^ (c >> 1) : c >> 1;
			table[n] = c;
		}
		made = true;
	}
	unsigned long c = 0xFFFFFFFFul;
	for (size_t i = 0; i < d.size(); ++i) c = table[(c ^ (unsigned char)d[i]) & 0xFF] ^ (c >> 8);
	return c ^ 0xFFFFFFFFul;
}

void Put16(std::string& s, unsigned v)
{
	s += (char)(v & 0xFF);
	s += (char)((v >> 8) & 0xFF);
}

void Put32(std::string& s, unsigned long v)
{
	Put16(s, (unsigned)(v & 0xFFFF));
	Put16(s, (unsigned)((v >> 16) & 0xFFFF));
}

struct ZipEntry
{
	std::string name;  // UTF-8 (flag bit 11)
	std::string data;
};

std::string ZipBytes(const std::vector<ZipEntry>& e, const SYSTEMTIME& t)
{
	const unsigned dosTime = (unsigned)((t.wHour << 11) | (t.wMinute << 5) | (t.wSecond / 2));
	const unsigned dosDate = (unsigned)(((t.wYear < 1980 ? 0 : t.wYear - 1980) << 9) | (t.wMonth << 5) | t.wDay);
	std::string z, cd;
	for (size_t i = 0; i < e.size(); ++i)
	{
		const unsigned long crc = Crc32(e[i].data), off = (unsigned long)z.size(), n = (unsigned long)e[i].data.size();
		std::string common;
		Put16(common, 20);       // version needed: 2.0
		Put16(common, 0x0800);   // the name is UTF-8
		Put16(common, 0);        // stored
		Put16(common, dosTime);
		Put16(common, dosDate);
		Put32(common, crc);
		Put32(common, n);
		Put32(common, n);
		Put16(common, (unsigned)e[i].name.size());
		Put16(common, 0);        // no extra field
		Put32(z, 0x04034b50ul);
		z += common + e[i].name + e[i].data;
		Put32(cd, 0x02014b50ul);
		Put16(cd, 20);           // made by: MS-DOS, 2.0
		cd += common;
		Put16(cd, 0);            // no comment
		Put16(cd, 0);            // disk 0
		Put16(cd, 0);            // internal attributes
		Put32(cd, 0);            // external attributes
		Put32(cd, off);
		cd += e[i].name;
	}
	const unsigned long cdOff = (unsigned long)z.size();
	z += cd;
	Put32(z, 0x06054b50ul);
	Put16(z, 0);
	Put16(z, 0);
	Put16(z, (unsigned)e.size());
	Put16(z, (unsigned)e.size());
	Put32(z, (unsigned long)cd.size());
	Put32(z, cdOff);
	Put16(z, 0);
	return z;
}

std::string CrlfA(const std::string& s)
{
	std::string o;
	o.reserve(s.size() + s.size() / 32);
	for (size_t i = 0; i < s.size(); ++i)
	{
		if (s[i] == '\n' && (i == 0 || s[i - 1] != '\r')) o += '\r';
		o += s[i];
	}
	return o;
}

// Where the patch's files are, by the proxy's rules (vpproxy.ini beside the helper and the proxy); shared by the
// diagnostic report (ticket 0861) and the bug report zip (ticket 5456).
struct Where
{
	std::wstring self;          // the helper's folder
	std::wstring x64Dir;        // x64_dir= of vpproxy.ini, else VP64 beside the helper
	std::wstring user;          // the player's folder of the proxy's log (UserFolderFor), or empty
	std::wstring runRoot, runRule;
	std::wstring compositeLog;  // <player>\Logs\shell_composite.log (OutDirFor), else beside the helper
	std::vector<std::wstring> runs;   // the run folders' names, sorted (the newest last)
	std::wstring runDir;        // the newest run folder (full path), or empty
	std::wstring proxyBuild;    // the newest run's vpproxy.log, first line
};

Where FindWhere(const std::wstring& cfg, const std::wstring& ini)
{
	Where w;
	w.self = ExeDir();
	std::string v;
	w.x64Dir = ResolveW(w.self, IniGet(ini, "x64_dir", &v) && !v.empty() ? Widen(v) : std::wstring(L"VP64"));
	w.user = UserFolderFor(w.self + L"\\vpproxy.log", cfg);
	if (IniGet(ini, "run_root", &v) && !v.empty())
	{
		w.runRoot = ResolveW(w.self, Widen(v));
		w.runRule = L"run_root= of vpproxy.ini";
	}
	else
	{
		const std::wstring logsUser = UserFolderFor(w.x64Dir + L"\\run", cfg);
		w.runRoot = logsUser.empty() ? w.x64Dir + L"\\run" : logsUser + L"\\Logs\\VP64\\run";
		w.runRule = logsUser.empty() ? L"beside the patch, which is not under MODS" : L"the player's Logs folder";  // issue 0148
	}
	const std::wstring compositeUser = UserFolderFor(w.self + L"\\shell_composite.dll", cfg);
	w.compositeLog = (compositeUser.empty() ? w.self : compositeUser + L"\\Logs") + L"\\shell_composite.log";
	// the run folders: the newest is the last by name (the proxy's names start with the time)
	WIN32_FIND_DATAW fd;
	HANDLE h = FindFirstFileW((w.runRoot + L"\\*").c_str(), &fd);
	if (h != INVALID_HANDLE_VALUE)
	{
		do
			if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
			    IsRunFolderNameW(fd.cFileName))
				w.runs.push_back(fd.cFileName);
		while (FindNextFileW(h, &fd));
		FindClose(h);
	}
	std::sort(w.runs.begin(), w.runs.end());
	if (!w.runs.empty())
	{
		w.runDir = w.runRoot + L"\\" + w.runs.back();
		w.proxyBuild = FirstLine(w.runDir + L"\\vpproxy.log");
	}
	return w;
}

// Ticket 0385: a process whose rename of the older log was refused wrote shell_composite.<pid>.log instead; the earlier
// processes' logs are kept as shell_composite.<stamp>.log. The name of the newest of them by write time when it is newer
// than shell_composite.log (that game is then the last one), else empty.
std::wstring NewerCompositeLog(const std::wstring& compositeLog)
{
	const std::wstring cdir = DirOfW(compositeLog);
	WIN32_FILE_ATTRIBUTE_DATA main;
	FILETIME mainT = {0, 0};
	if (GetFileAttributesExW(compositeLog.c_str(), GetFileExInfoStandard, &main)) mainT = main.ftLastWriteTime;
	WIN32_FIND_DATAW fd;
	std::wstring newest;
	FILETIME newestT = mainT;
	HANDLE h = FindFirstFileW((cdir + L"\\shell_composite.*.log").c_str(), &fd);
	if (h != INVALID_HANDLE_VALUE)
	{
		do
			if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && CompareFileTime(&fd.ftLastWriteTime, &newestT) > 0)
			{
				newest = fd.cFileName;
				newestT = fd.ftLastWriteTime;
			}
		while (FindNextFileW(h, &fd));
		FindClose(h);
	}
	return newest;
}

// The newest run folder's *.log and *.txt names (sorted) and its *.dmp files (name, size), top level only.
void RunFolderFiles(const std::wstring& runDir, std::vector<std::wstring>* names,
                    std::vector<std::pair<std::wstring, unsigned long long> >* dumps)
{
	WIN32_FIND_DATAW fd;
	HANDLE h = FindFirstFileW((runDir + L"\\*").c_str(), &fd);
	if (h != INVALID_HANDLE_VALUE)
	{
		do
		{
			if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
			const std::wstring nm = fd.cFileName;
			const size_t dot = nm.find_last_of(L'.');
			const std::wstring ext = dot == std::wstring::npos ? std::wstring() : nm.substr(dot);
			if (_wcsicmp(ext.c_str(), L".log") == 0 || _wcsicmp(ext.c_str(), L".txt") == 0) names->push_back(nm);
			else if (_wcsicmp(ext.c_str(), L".dmp") == 0)
				dumps->push_back(std::make_pair(nm, ((unsigned long long)fd.nFileSizeHigh << 32) | fd.nFileSizeLow));
		} while (FindNextFileW(h, &fd));
		FindClose(h);
	}
	std::sort(names->begin(), names->end());
}

// The diagnostic report's sections from [patch] to the end of [system] (ticket 0861 and the tickets that added to it),
// shared by report.txt of the diagnostic report and of the bug report zip (ticket 5456). runFiles / runSkipped: the run
// folder's files attached and left out for the [runs] line. *grey and *overlayWarning: the warnings said to the player
// first (tickets 0872 and 0877), empty when none.
std::string DiagSections(const std::wstring& cfg, const std::wstring& ini, const std::wstring& opt, const Where& w,
                         size_t runFiles, size_t runSkipped, std::wstring* grey, std::wstring* overlayWarning)
{
	std::string r;
	r += "\n[patch]\n";
	r += "helper: " + ToUtf8(w.self) + "\\vp64helper.exe\n";
	r += ScrubText(VpReleaseName::FolderLine(w.self));  // ticket 5829: the VP64 release; no line without a notice to read
	r += "proxy (the newest run's vpproxy.log, first line): " +
	     (w.proxyBuild.empty() ? std::string("(no run folder or no vpproxy.log in it)") : ToUtf8(w.proxyBuild)) + "\n";
	r += "x64 folder: " + ToUtf8(w.x64Dir) + "\n";
	r += "\n[switch] (as vp64helper status reads it)\n";
	{
		const char* names[] = {"off", "on", "partial", "nofile"};
		cfgini::Result d;
		const cfgini::State cst = cfgini::Status(cfg, &d);
		r += std::string("config.ini: ") + names[(int)cst] + " (" + ToUtf8(cfg) + ")\n";
		if (!d.keys.empty()) r += "config.ini keys that differ: " + ToUtf8(Join(d.keys)) + "\n";
		std::string otext;
		bool odec = false;
		const int ov = ReadSmallFile(opt, &otext, false) ? cfgini::RendererValue(otext, &odec) : 0;
		cfgini::Result od;
		const cfgini::State ost = cfgini::RendererStatus(opt, &od);
		r += std::string("VP64Options.ini: ") + names[(int)ost] + ", ServerRenderer = " + FmtA("%d", ov) +
		     (odec ? "" : " (default)") + "\n";
		std::string mode, failed;
		r += "vpproxy.ini mode: " + (IniGet(ini, "mode", &mode) ? mode : std::string("(not set)")) + "\n";
		r += "vpproxy.ini failed: " + (IniGet(ini, "failed", &failed) ? failed : std::string("(not set)")) + "\n";
		// ticket 0872: the DLL the game would load (K15's grey world)
		const GameDll g = CheckGameDll(w.self, cfg, ini, cst == cfgini::State::On || cst == cfgini::State::Partial);
		r += "\n[game DLL] (is the game's DLL the patch's?)\n";   // ticket 0872
		for (size_t i = 0; i < g.lines.size(); ++i) r += ToUtf8(g.lines[i]) + "\n";
		// The EXE writes config.ini early in its front end at every start, and nowhere else (release-driver.md W3c.2), and
		// the proxy's run folders are named by their local start time: the two times side by side tell a reader whether the
		// last start of the game made a run folder. No verdict: in the modpack form the proxy may boot before the EXE's
		// write (not measured), so the order alone proves nothing.
		WIN32_FILE_ATTRIBUTE_DATA ca;
		FILETIME lt;
		SYSTEMTIME cs;
		if (GetFileAttributesExW(cfg.c_str(), GetFileExInfoStandard, &ca) && FileTimeToLocalFileTime(&ca.ftLastWriteTime, &lt) &&
		    FileTimeToSystemTime(&lt, &cs))
			r += FmtA("config.ini last written: %04u-%02u-%02u %02u:%02u:%02u (local time; the game writes it early at each "
			          "start)\n", cs.wYear, cs.wMonth, cs.wDay, cs.wHour, cs.wMinute, cs.wSecond);
		r += "newest run folder of the patch: " +
		     (w.runs.empty() ? std::string("none (the 64-bit part never booted from this run root)") : ToUtf8(w.runs.back())) + "\n";
		if (!g.warning.empty())
		{
			r += "WARNING: " + ToUtf8(g.warning) + "\n";
			*grey = g.warning;
		}
	}
	r += "\n[runs]\n";
	r += "run root: " + ToUtf8(w.runRoot) + " (" + ToUtf8(w.runRule) + ")\n";
	if (w.runs.empty()) r += "(no run folder found: the game has not run with the patch's 64-bit part yet, or run_root= points elsewhere)\n";
	else
	{
		r += "attached: " + ToUtf8(w.runs.back()) + FmtA(" (%u file(s)", (unsigned)runFiles) +
		     (runSkipped ? FmtA(", %u more left out", (unsigned)runSkipped) : std::string()) + ")\n";
		r += "run folders (newest first; the name is the start time and the game's process id):\n";
		for (size_t i = 0; i < w.runs.size() && i < kRepRunsListed; ++i) r += "  " + ToUtf8(w.runs[w.runs.size() - 1 - i]) + "\n";
		if (w.runs.size() > kRepRunsListed) r += FmtA("  (%u older)\n", (unsigned)(w.runs.size() - kRepRunsListed));
	}
	r += "shell_composite.log: " + ToUtf8(w.compositeLog) + "\n";
	r += "\n[system]\n" + ScrubText(VpBuildOrigin::FileLine(w.x64Dir + L"\\manifest.json")) + SystemLines();  // 0953
	// ticket 0877: the compositor's overlay lines of the last game, and the warning (RTSS: fork issue #14's grey world)
	const OverlayCheck oc = CheckOverlays(w.compositeLog);
	r += "overlay lines of the last game (shell_composite.log): " +
	     std::string(oc.shellLines.empty() ? "none\n" : FmtA("%u\n", (unsigned)oc.shellLines.size()));
	for (size_t i = 0; i < oc.shellLines.size(); ++i) r += "  " + ScrubText(oc.shellLines[i]) + "\n";
	if (!oc.warning.empty()) r += "WARNING: " + ToUtf8(oc.warning) + "\n";
	*overlayWarning = oc.warning;
	// ticket 0875 (epic 0686 F1): the frame hand-over's sync of the last game, and its CPU-sync fallback lines
	const RingSyncCheck rc = CheckRingSync(w.compositeLog);
	r += "frame hand-over of the last game (shell_composite.log): " +
	     (rc.generation.empty() ? std::string("no ring generation in the log") : ScrubText(rc.generation)) + "\n";
	if (!rc.totals.empty()) r += "  its last pacing totals: " + rc.totals + "\n";
	r += "  CPU-sync fallback lines (LOUD: ring sync): " +
	     std::string(rc.loud.empty() ? "none\n" : FmtA("%u\n", (unsigned)rc.loud.size()));
	for (size_t i = 0; i < rc.loud.size(); ++i) r += "  " + ScrubText(rc.loud[i]) + "\n";
	// ticket 0942 (fork issue #14's hybrid-graphics case): the DXGI adapters now, and the adapter the EXE's composite
	// device and the server's device were on in the last game (shell_composite.log, the newest run's server.log)
	r += ScrubText(VpAdapters::Lines(w.compositeLog, w.runDir.empty() ? std::wstring() : w.runDir + L"\\server.log"));
	return r;
}

// The report verb. cfg: config.ini (its folder holds GraphicsSettingsDX11.ini, VP64\reports, and in the modpack form
// the Logs folder); ini: vpproxy.ini (x64_dir=, run_root=, log=, handin=); opt: VP64Options.ini. noUi: print the lines
// only (the tests; COMMON rule 14); box: a message box at the end (started without a console: a double-click).
int CmdReport(const std::wstring& cfg, const std::wstring& ini, const std::wstring& opt, bool noUi, bool box)
{
	SYSTEMTIME t;
	GetLocalTime(&t);
	const std::wstring cfgDir = DirOfW(cfg);
	const std::wstring root = cfgDir + L"\\VP64\\reports";
	if (cfgDir.empty() || !MakeDirsW(root))
	{
		Out(L"report: FAILED: the reports folder " + root + L" cannot be created (Windows error " + Num(GetLastError()) +
		    L"); no report");
		return 1;
	}
	wchar_t stamp[64];
	_snwprintf_s(stamp, 64, _TRUNCATE, L"%04u%02u%02u-%02u%02u%02u-diagnostic", t.wYear, t.wMonth, t.wDay, t.wHour,
	             t.wMinute, t.wSecond);
	std::wstring dir;
	for (int n = 1; n < 100 && dir.empty(); ++n)
	{
		std::wstring d = root + L"\\" + stamp + (n > 1 ? L"-" + Num((unsigned long)n) : std::wstring());
		if (CreateDirectoryW(d.c_str(), NULL)) dir = d;
		else if (GetLastError() != ERROR_ALREADY_EXISTS) break;
	}
	if (dir.empty())
	{
		Out(L"report: FAILED: no report folder can be made under " + root + L" (Windows error " + Num(GetLastError()) + L")");
		return 1;
	}

	// where the patch's files are, by the proxy's rules (vpproxy.ini beside the helper and the proxy)
	const Where w = FindWhere(cfg, ini);
	const std::wstring& self = w.self;
	const std::wstring& x64Dir = w.x64Dir;
	const std::wstring& user = w.user;
	const std::wstring& compositeLog = w.compositeLog;
	std::string v;

	std::vector<ZipEntry> files;
	std::vector<std::string> attached, notAttached;
	// one file into the folder and the zip; a name already taken gets a number in front (as the error report)
	struct Adder
	{
		std::wstring dir;
		std::vector<ZipEntry>* files;
		std::vector<std::string>* attached;
		std::vector<std::string>* notAttached;
		void Add(const std::wstring& src, std::wstring name, const char* what)
		{
			std::string text;
			bool cut = false;
			DWORD err = 0;
			if (!ReadForReport(src, &text, &cut, &err))
			{
				notAttached->push_back(ScrubText(FmtA("%s: %s cannot be read (Windows error %lu)", what, ToUtf8(src).c_str(),
				                                      err)));
				return;
			}
			const std::wstring base = name;
			for (int n = 1; GetFileAttributesW((dir + L"\\" + name).c_str()) != INVALID_FILE_ATTRIBUTES && n < 100; ++n)
				name = Num((unsigned long)n) + L"-" + base;
			const std::string bytes = HelperBundle::CleanPersonal(ScrubText(text), HelperBundle::NetworkLogName(ToUtf8(name)));   // ticket 6029
			DWORD werr = 0;
			if (!WriteNewFile(dir + L"\\" + name, bytes, &werr))
			{
				notAttached->push_back(FmtA("%s: %s could not be written (Windows error %lu)", what, ToUtf8(name).c_str(), werr));
				return;
			}
			ZipEntry z;
			z.name = ToUtf8(name);
			z.data = bytes;
			files->push_back(z);
			attached->push_back(ScrubText(FmtA("%s: %s, %s %s", ToUtf8(name).c_str(), what,
			                                   cut ? "the start and the end of" : "a copy of", ToUtf8(src).c_str())));
		}
	} add = {dir, &files, &attached, &notAttached};

	add.Add(ini, L"vpproxy.ini", "the proxy's settings");
	add.Add(opt, L"VP64Options.ini", "the patch's options");
	add.Add(cfgDir + L"\\GraphicsSettingsDX11.ini", L"GraphicsSettingsDX11.ini", "the game's graphics settings");
	add.Add(x64Dir + L"\\manifest.json", L"manifest.json", "the pack's manifest");
	add.Add(compositeLog, L"shell_composite.log", "the compositor's log of the last game");
	// ticket 0385: the newest shell_composite.<pid or stamp>.log too, when it is newer than shell_composite.log
	{
		const std::wstring newest = NewerCompositeLog(compositeLog);
		if (!newest.empty())
			add.Add(DirOfW(compositeLog) + L"\\" + newest, newest, "the compositor's newest log (newer than shell_composite.log)");
	}

	// the run folders: the newest (the proxy's names start with the time, so the last by name) is attached
	const std::wstring& runDir = w.runDir;
	std::vector<std::string> dumps;
	size_t runFiles = 0, runSkipped = 0;
	if (!runDir.empty())
	{
		std::vector<std::wstring> names;
		std::vector<std::pair<std::wstring, unsigned long long> > dm;
		RunFolderFiles(runDir, &names, &dm);
		for (size_t i = 0; i < dm.size(); ++i)
			dumps.push_back(ScrubText(FmtA("%s\\%s: %I64u bytes", ToUtf8(runDir).c_str(), ToUtf8(dm[i].first).c_str(),
			                               (unsigned __int64)dm[i].second)));
		for (size_t i = 0; i < names.size(); ++i)
		{
			if (runFiles >= kRepRunFilesMax)
			{
				++runSkipped;
				continue;
			}
			add.Add(runDir + L"\\" + names[i], names[i], "the newest run folder's file");
			++runFiles;
		}
	}
	// the proxy's log of a boot without a run folder (mode=off): <user>\Logs\VP64\vpproxy.log (issue 0148), and log=
	if (!user.empty() && IsFileW(user + L"\\Logs\\VP64\\vpproxy.log"))
		add.Add(user + L"\\Logs\\VP64\\vpproxy.log", L"vpproxy-outside-run.log", "the proxy's log of a boot without a run folder");
	if (IniGet(ini, "log", &v) && !v.empty())
		add.Add(ResolveW(self, Widen(v)), L"vpproxy-log-key.log", "the proxy's log named by log= of vpproxy.ini");

	// report.txt
	std::string r;
	// ticket 0861; no ids in the text (ticket 0859)
	r += "VP64 diagnostic report (Vox Populi 64-bit patch; made on request by vp64helper report)\n";
	r += FmtA("written %04u-%02u-%02u %02u:%02u:%02u (local time)\n", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute,
	          t.wSecond);
	r += "folder: " + ToUtf8(dir) + "\n";
	r += "\nThis report was made on request, not after a failure: for a world that draws wrong, a stutter, or anything\n"
	     "else to look at. It holds the same kinds of files as the patch's error report. Say in the issue what you saw\n"
	     "and when (the turn, what was on screen), and attach the .zip file of the same name beside this folder.\n";
	std::wstring grey;  // ticket 0872: the grey-world warning, also said to the player first
	std::wstring overlayWarning;   // ticket 0877: likewise (RTSS)
	r += DiagSections(cfg, ini, opt, w, runFiles, runSkipped, &grey, &overlayWarning);
	r += "\n[attachments] (in this folder and in the zip)\n";
	for (size_t i = 0; i < attached.size(); ++i) r += attached[i] + "\n";
	if (attached.empty()) r += "(none)\n";
	r += "\n[not attached]\n";
	for (size_t i = 0; i < notAttached.size(); ++i) r += notAttached[i] + "\n";
	if (notAttached.empty()) r += "(none)\n";
	r += "\n[server minidump] (not in this folder)\n";
	if (dumps.empty()) r += "(none in the newest run folder)\n";
	else
	{
		for (size_t i = 0; i < dumps.size(); ++i) r += dumps[i] + "\n";
		r += "It is NOT in this folder: it holds your game state and may hold paths with your Windows user name, and\n"
		     "reports are public. Do not attach it to a public issue; the developers may ask for it.\n";
	}
	r += "\n[left out]\n"
	     "Your Steam id, computer name and Windows user name (every path is written relative to %USERPROFILE%), your\n"
	     "saves, config.ini (its patch keys are summed up under [switch]), any dump of a process, and the run folder's\n"
	     "databases.\n"
	     "Steam ids, e-mail addresses (<email>) and IP addresses (<ip>) are replaced too, where the helper recognises them\n"
	     "(an address that looks like a version number may stay). Not cleaned: Steam names, yours and other players', and\n"
	     "other computers' names. So look through these files before you post them.\n";
	const std::string rep = CrlfA(HelperBundle::CleanPersonal(ScrubText(r), false));
	DWORD err = 0;
	if (!WriteNewFile(dir + L"\\report.txt", rep, &err))
	{
		Out(L"report: FAILED: " + dir + L"\\report.txt could not be written (Windows error " + Num(err) + L")");
		return 1;
	}
	ZipEntry rz;
	rz.name = "report.txt";
	rz.data = rep;
	files.insert(files.begin(), rz);
	const std::wstring zip = dir + L".zip";
	const std::string zbytes = ZipBytes(files, t);
	const bool zipped = WriteNewFile(zip, zbytes, &err);

	std::vector<std::wstring> say;
	if (!grey.empty()) say.push_back(L"WARNING: " + grey);   // ticket 0872: first, it may be the whole answer
	if (!overlayWarning.empty()) say.push_back(L"WARNING: " + overlayWarning);   // ticket 0877: likewise (RTSS)
	say.push_back(L"A diagnostic report was written to " + dir + L" (report.txt and " + Num((unsigned long)attached.size()) +
	              L" file(s)).");
	if (zipped)
		say.push_back(L"The same files are in one zip file, ready to attach: " + zip + L" (" +
		              Num((unsigned long)zbytes.size()) + L" bytes).");
	else
		say.push_back(L"The zip file " + zip + L" could not be written (Windows error " + Num(err) +
		              L"); attach the folder's files instead.");
	say.push_back(L"In these files your user name, computer name, Steam ids, e-mail addresses and IP addresses are replaced where the "
	              L"helper recognises them. Steam names stay: look through the files before you post them.");
	std::string h;
	say.push_back(IniGet(ini, "handin", &h) && !h.empty() ? Widen(h) : std::wstring(kDefaultHandin));
	say.push_back(kPublic);
	for (size_t i = 0; i < say.size(); ++i) Out(L"report: " + say[i]);
	if (noUi) Out(zipped ? L"open: explorer /select," + zip : L"open: explorer " + dir);
	else
	{
		if (zipped) ShellExecuteW(NULL, L"open", L"explorer.exe", (L"/select,\"" + zip + L"\"").c_str(), NULL, SW_SHOWNORMAL);
		else ShellExecuteW(NULL, L"explore", dir.c_str(), NULL, NULL, SW_SHOWNORMAL);
		if (box)
		{
			std::wstring text;
			for (size_t i = 0; i < say.size(); ++i) text += (i ? L"\r\n\r\n" : L"") + say[i];
			MessageBoxW(NULL, text.c_str(), L"Vox Populi 64-bit patch: diagnostic report",
			            MB_OK | MB_ICONINFORMATION | MB_TOPMOST | MB_SETFOREGROUND);
		}
	}
	return zipped ? 0 : 1;
}

// ---- bundle (ticket 5456, fork issue #74): one zip for a bug report ------------------------------------------------
// research/06-tooling-and-workflows/bug-report-bundle.md. What the diagnostic report holds, plus the last game's error
// report, the newest saves, the game's crashlogs and the game's own logs, in one deflated zip under a size cap, written
// to <folder of config.ini>\VP64\reports\<stamp>-bugreport.zip. Every text through ScrubText; saves and the opt-in
// dumps are bytes that cannot be cleaned, and report.txt and the boxes say so. Nothing is sent anywhere.
const size_t kBunWholeMax = 8u << 20;    // a text file up to 8 MB whole
const size_t kBunHead = 1u << 20;        // a larger one: its first 1 MB and its last 7 MB
const size_t kBunTail = 7u << 20;
const size_t kBunHardWhole = 1u << 20;   // under the size cap, a second try keeps about 1 MB: 64 KB head, 960 KB tail
const size_t kBunHardHead = 64u << 10;
const size_t kBunHardTail = 960u << 10;
const unsigned long long kBunCapDefault = 24000000ull;   // GitHub takes a .zip of up to 25 MB on an issue
const unsigned long long kBunReserve = 1u << 20;          // kept free for report.txt and the zip's directory
const unsigned long long kBunSaveMax = 256ull << 20;      // a save larger than this is not read (none comes near)
const unsigned long long kBunDumpMax = 256ull << 20;      // a dump larger than this is named, not packed
const unsigned long long kBunWritingMs = 10000;           // a save written in the last 10 s may still be being written
const char* const kBunLabel = "vp64helper bundle";

std::wstring GameDirFor(const std::wstring& self, const std::wstring& ini);   // below (ticket 5198)

std::wstring ConfigOfReport(const std::wstring& report)
{
	std::wstring r = BackslashesW(report);
	while (!r.empty() && r[r.size() - 1] == L'\\') r.erase(r.size() - 1);
	const std::wstring reports = DirOfW(r), vp64 = DirOfW(reports), player = DirOfW(vp64);
	if (player.empty()) return std::wstring();
	const std::wstring rn = reports.substr(vp64.size() + 1), vn = vp64.substr(player.size() + 1);
	if (_wcsicmp(rn.c_str(), L"reports") != 0 || _wcsicmp(vn.c_str(), L"VP64") != 0) return std::wstring();
	const std::wstring cfg = player + L"\\config.ini";
	return IsFileW(cfg) ? cfg : std::wstring();
}

unsigned long long FileTimeMs(const FILETIME& f)
{
	return ((((unsigned long long)f.dwHighDateTime) << 32) | f.dwLowDateTime) / 10000ull;
}

unsigned long long NowMs()
{
	FILETIME f;
	GetSystemTimeAsFileTime(&f);
	return FileTimeMs(f);
}

// The game's EXE running now (any of its three names), by a process snapshot (kernel32). Its names, or empty.
std::wstring GameRunning()
{
	std::wstring found;
	HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
	if (s == INVALID_HANDLE_VALUE) return found;
	PROCESSENTRY32W pe;
	pe.dwSize = sizeof(pe);
	for (BOOL ok = Process32FirstW(s, &pe); ok; ok = Process32NextW(s, &pe))
		if (_wcsicmp(pe.szExeFile, L"CivilizationV_DX11.exe") == 0 || _wcsicmp(pe.szExeFile, L"CivilizationV.exe") == 0 ||
		    _wcsicmp(pe.szExeFile, L"CivilizationV_Tablet.exe") == 0)
			found += (found.empty() ? L"" : L", ") + std::wstring(pe.szExeFile) + L" (pid " + Num(pe.th32ProcessID) + L")";
	CloseHandle(s);
	return found;
}

// The boxes of the bundle. TEST ONLY: VP64HELPER_TEST_ANSWERS=yes,no,... answers them in order (then "no"), printing
// each as one "box: <text>" line; the Wine seam's answer (ticket 0930) answers every box the same way. Under --no-ui
// without either, a box is printed and its default taken (the question: yes; the dump: no). No window then.
struct Asker
{
	std::vector<std::wstring> answers;
	size_t next;
	std::wstring all;   // the Wine seam's answer for every box
	bool noUi;
	HWND owner;   // MC-B #39314: the popup's window when the popup runs the bundle (its boxes are then modal to it)
	Asker() : next(0), noUi(false), owner(NULL) {}
	void Init(bool noUiArg, HWND ownerArg)
	{
		noUi = noUiArg;
		owner = ownerArg;
		wchar_t v[256];
		const DWORD n = GetEnvironmentVariableW(L"VP64HELPER_TEST_ANSWERS", v, 256);
		if (n > 0 && n < 256)
		{
			std::wstring s(v, n), cur;
			for (size_t i = 0; i <= s.size(); ++i)
				if (i == s.size() || s[i] == L',')
				{
					answers.push_back(cur);
					cur.clear();
				}
				else cur += s[i];
		}
		wchar_t w[8];
		const DWORD m = GetEnvironmentVariableW(L"VP64HELPER_TEST_WINE", w, 8);
		if (m > 0 && m < 8 && (std::wstring(w, m) == L"yes" || std::wstring(w, m) == L"no")) all = std::wstring(w, m);
	}
	// true = Yes. defYes: the default button (and the answer under --no-ui without a seam).
	bool Ask(const std::wstring& text, bool defYes)
	{
		const bool seam = !answers.empty() || !all.empty();
		if (seam || noUi)
		{
			std::wstring one(text);
			for (size_t i = 0; i < one.size(); ++i)
				if (one[i] == L'\r' || one[i] == L'\n') one[i] = L' ';
			Out(L"box: " + one);
			if (!answers.empty()) return next < answers.size() && answers[next++] == L"yes";
			if (!all.empty()) return all == L"yes";
			return defYes;
		}
		return MessageBoxW(owner, text.c_str(), L"Vox Populi 64-bit patch: bug report",
		                   MB_YESNO | MB_ICONQUESTION | MB_TOPMOST | MB_SETFOREGROUND | (defYes ? MB_DEFBUTTON1 : MB_DEFBUTTON2)) ==
		       IDYES;
	}
	void Tell(const std::wstring& text, bool warn)
	{
		if (!answers.empty() || !all.empty() || noUi)
		{
			std::wstring one(text);
			for (size_t i = 0; i < one.size(); ++i)
				if (one[i] == L'\r' || one[i] == L'\n') one[i] = L' ';
			Out(L"box: " + one);
			return;
		}
		MessageBoxW(owner, text.c_str(), L"Vox Populi 64-bit patch: bug report",
		            MB_OK | (warn ? MB_ICONWARNING : MB_ICONINFORMATION) | MB_TOPMOST | MB_SETFOREGROUND);
	}
};

// <8 digits>-<6 digits> or that with -<digits>: an error report folder's name (the proxy's and the server's), not a
// diagnostic report's or anything else.
bool IsErrorReportNameW(const std::wstring& s)
{
	if (s.size() < 15 || s[8] != L'-') return false;
	for (size_t i = 0; i < 15; ++i)
		if (i != 8 && (s[i] < L'0' || s[i] > L'9')) return false;
	if (s.size() == 15) return true;
	if (s[15] != L'-' || s.size() == 16) return false;
	for (size_t i = 16; i < s.size(); ++i)
		if (s[i] < L'0' || s[i] > L'9') return false;
	return true;
}

// Files of dir (top level) whose extension is one of exts (";.log;.txt;" form, lower case), with size and write time.
struct FoundFile
{
	std::wstring path, name;
	unsigned long long size, writeMs;
};

std::vector<FoundFile> ListFiles(const std::wstring& dir, const wchar_t* exts)
{
	std::vector<FoundFile> v;
	WIN32_FIND_DATAW fd;
	HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
	if (h == INVALID_HANDLE_VALUE) return v;
	do
	{
		if (fd.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) continue;
		const std::wstring nm = fd.cFileName;
		const size_t dot = nm.find_last_of(L'.');
		std::wstring ext = dot == std::wstring::npos ? std::wstring(L".") : nm.substr(dot);
		for (size_t i = 0; i < ext.size(); ++i) ext[i] = (wchar_t)towlower(ext[i]);
		if (!wcsstr(exts, (L";" + ext + L";").c_str())) continue;
		FoundFile f;
		f.path = dir + L"\\" + nm;
		f.name = nm;
		f.size = ((unsigned long long)fd.nFileSizeHigh << 32) | fd.nFileSizeLow;
		f.writeMs = FileTimeMs(fd.ftLastWriteTime);
		v.push_back(f);
	} while (FindNextFileW(h, &fd));
	FindClose(h);
	return v;
}

// The game folder for crashlogs: vpproxy.ini's game_dir= or the game's EXE above the helper (GameDirFor, the modpack
// form), else the EXE the server watched in the newest run (server.log: "watching the EXE (pid N, <path>)"; the
// server writes the path scrubbed, so %USERPROFILE% is put back). *how says which.
std::wstring BundleGameDir(const Where& w, const std::wstring& ini, std::string* how)
{
	std::wstring g = GameDirFor(w.self, ini);
	if (!g.empty() && IsDir(g))
	{
		*how = "vpproxy.ini's game_dir= or the game's EXE above the helper";
		return g;
	}
	if (!w.runDir.empty())
	{
		std::string text;
		bool cut = false;
		unsigned long long size = 0;
		DWORD err = 0;
		if (HelperBundle::ReadCut(w.runDir + L"\\server.log", 1u << 20, 1u << 20, 0, kBunLabel, &text, &cut, &size, &err))
		{
			const char* key = "watching the EXE (pid ";
			const size_t at = text.find(key);
			const size_t comma = at == std::string::npos ? std::string::npos : text.find(", ", at);
			const size_t end = comma == std::string::npos ? std::string::npos : text.find(") for ", comma);
			if (end != std::string::npos)
			{
				std::wstring exe = Widen(text.substr(comma + 2, end - comma - 2));
				const std::wstring prof = EnvW(L"USERPROFILE");
				if (exe.compare(0, 13, L"%USERPROFILE%") == 0 && !prof.empty()) exe = prof + exe.substr(13);
				const std::wstring d = DirOfW(BackslashesW(exe));
				if (!d.empty() && IsDir(d))
				{
					*how = "the EXE the server watched in the newest run (server.log)";
					return d;
				}
			}
		}
	}
	*how = "not found (no game_dir= in vpproxy.ini, no game EXE above the helper, no EXE path in the newest run's server.log)";
	return std::wstring();
}

// One file the bundle may pack, in the order it is tried (the order is the priority under the size cap).
struct BundleItem
{
	std::wstring src;
	std::string name;     // the zip entry's name (fixed prefix, '/' separators, no path from the machine)
	std::string what;     // for report.txt
	int kind;             // 0 text (scrubbed, deflated), 1 save (bytes, stored), 2 dump (bytes, deflated)
	unsigned long long size;
};

// Ticket 6030: the save that was being loaded when the load failed. Only the error report that goes into the zip is read:
// its report.txt ([failure]: the code and the server's reason) and its server.log.tail.txt (the save stream's line; the
// "save file:" line of a server with ticket 6030). The name found there is compared with the names of the saves on the
// disk, never opened as a path, so nothing outside the game's save folders can be reached by it.
struct FailedSave
{
	bool load;            // the report comes from a load that failed
	std::wstring path;    // the save, when exactly one fits; else empty and why says it
	std::wstring name;    // its file name
	std::string rel;      // its folder below the game's documents folder, '/' form, with the last '/'
	unsigned long long size, writeMs;
	std::string why;
	FailedSave() : load(false), size(0), writeMs(0) {}
};

struct SaveOnDisk
{
	FoundFile f;
	std::string rel;
};

void ListSavesBelow(const std::wstring& dir, const std::string& rel, int depth, std::vector<SaveOnDisk>* v)
{
	std::vector<FoundFile> here = ListFiles(dir, L";.civ5save;");
	for (size_t i = 0; i < here.size(); ++i)
	{
		SaveOnDisk s;
		s.f = here[i];
		s.rel = rel;
		v->push_back(s);
	}
	if (depth >= 4) return;
	WIN32_FIND_DATAW fd;
	HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
	if (h == INVALID_HANDLE_VALUE) return;
	do
	{
		const std::wstring n = fd.cFileName;
		if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
		    n == L"." || n == L"..")
			continue;   // no link is followed
		ListSavesBelow(dir + L"\\" + n, rel + ToUtf8(n) + "/", depth + 1, v);
	} while (FindNextFileW(h, &fd));
	FindClose(h);
}

// The form in which a report shows a name: names from the disk and names from the report are compared in it.
std::string AsReported(const std::string& s) { return HelperBundle::CleanPersonal(ScrubText(s), false); }

// The .Civ5Save name between key and the closing quote, from pos on, within the line. "" when there is none.
std::string QuotedSave(const std::string& t, const char* key, size_t pos, size_t* end)
{
	const size_t k = t.find(key, pos);
	if (k == std::string::npos) return std::string();
	const size_t a = k + strlen(key);
	size_t eol = t.find('\n', a);
	if (eol == std::string::npos) eol = t.size();
	const size_t q = t.find('\'', a);
	if (q == std::string::npos || t.compare(a, 15, "(no file name)'") == 0) return std::string();
	const char ext[] = ".civ5save'";
	const size_t n = sizeof(ext) - 1;
	for (size_t i = a; i + n <= eol && i < a + 600; ++i)
		if (_strnicmp(t.c_str() + i, ext, n) == 0)
		{
			*end = i + n;   // behind the quote
			return t.substr(a, i + n - 1 - a);
		}
	return std::string();
}

// "<n> bytes)" of the bracket that begins at pos; 0 when it has none.
unsigned long long BytesInBracket(const std::string& t, size_t pos)
{
	const size_t close = t.compare(pos, 2, " (") == 0 ? t.find(" bytes)", pos) : std::string::npos;
	if (close == std::string::npos || close > pos + 200 || t.find(')', pos) < close || t.find('\n', pos) < close) return 0;
	size_t b = close;
	while (b > 0 && t[b - 1] >= '0' && t[b - 1] <= '9') --b;
	return _strtoui64(t.substr(b, close - b).c_str(), NULL, 10);
}

FailedSave FindFailedSave(const std::wstring& errDir, const std::wstring& cfgDir)
{
	FailedSave r;
	if (errDir.empty()) return r;
	std::string rep, tail;
	bool cut = false;
	unsigned long long size = 0;
	DWORD err = 0;
	HelperBundle::ReadCut(errDir + L"\\report.txt", kBunWholeMax, kBunHead, kBunTail, kBunLabel, &rep, &cut, &size, &err);
	HelperBundle::ReadCut(errDir + L"\\server.log.tail.txt", kBunWholeMax, kBunHead, kBunTail, kBunLabel, &tail, &cut, &size, &err);
	size_t a = rep.find("[failure]");
	if (a == std::string::npos) return r;
	const size_t z = rep.find("\n[", a);
	const std::string fail = rep.substr(a, z == std::string::npos ? z : z - a);
	std::string code;
	const size_t c = fail.find("\ncode: ");
	if (c != std::string::npos) code = fail.substr(c + 7, fail.find_first_of("\r\n", c + 7) - (c + 7));

	// the name: the reason of a failed load's code; else the save stream that was still open when the server ended
	std::string name;
	unsigned long long want = 0;
	size_t end = 0;
	if (code == "save-refused" || code == "save-refused-count" || code == "save-incomplete" || code == "save-mod-mismatch")
	{
		r.load = true;
		name = QuotedSave(fail, "save '", 0, &end);
		if (!name.empty()) want = BytesInBracket(fail, end);
	}
	const size_t s = tail.rfind("save stream: '");
	if (name.empty() && s != std::string::npos)
	{
		size_t eol = tail.find('\n', s);
		if (eol == std::string::npos) eol = tail.size();
		if (tail.substr(s, eol - s).find("(at the server's end)") != std::string::npos)
		{
			r.load = true;
			name = QuotedSave(tail, "save stream: '", s, &end);
		}
	}
	if (!r.load) return r;
	if (name.empty())
	{
		r.why = "the error report does not name it";
		return r;
	}
	name = AsReported(name);
	// a server with ticket 6030 also says the folder and the size of the save it found; the last such line, when it is of
	// the same name
	std::string folder;
	const size_t l = tail.rfind("save file: '");
	if (l != std::string::npos)
	{
		std::string rel = QuotedSave(tail, "save file: '", l, &end);
		for (size_t i = 0; i < rel.size(); ++i)
			if (rel[i] == '\\') rel[i] = '/';
		const size_t slash = rel.find_last_of('/');
		if (slash != std::string::npos && AsReported(rel.substr(slash + 1)) == name)
		{
			folder = AsReported(rel.substr(0, slash + 1));
			want = BytesInBracket(tail, end);
		}
	}

	std::vector<SaveOnDisk> all, fit;
	ListSavesBelow(cfgDir + L"\\ModdedSaves", "ModdedSaves/", 0, &all);
	ListSavesBelow(cfgDir + L"\\Saves", "Saves/", 0, &all);
	for (size_t i = 0; i < all.size(); ++i)
		if (AsReported(ToUtf8(all[i].f.name)) == name && (!want || all[i].f.size == want) &&
		    (folder.empty() || AsReported(all[i].rel) == folder))
			fit.push_back(all[i]);
	const std::string called = "\"" + name + "\": ";
	if (fit.empty())
	{
		r.why = called + "no save of that name" + (want ? " and size" : "") + " is in the game's save folders";
		return r;
	}
	if (fit.size() > 1)
	{
		r.why = called + FmtA("%u saves have the name:", (unsigned)fit.size());
		for (size_t i = 0; i < fit.size() && i < 8; ++i) r.why += (i ? ", " : " ") + fit[i].rel + ToUtf8(fit[i].f.name);
		return r;
	}
	WIN32_FILE_ATTRIBUTE_DATA ra;
	if (GetFileAttributesExW((errDir + L"\\report.txt").c_str(), GetFileExInfoStandard, &ra) &&
	    fit[0].f.writeMs > FileTimeMs(ra.ftLastWriteTime) + 2000)
	{
		r.why = called + "the save was written again after the failed load, so it is not the file that failed";
		return r;
	}
	r.path = fit[0].f.path;
	r.name = fit[0].f.name;
	r.rel = fit[0].rel;
	r.size = fit[0].f.size;
	r.writeMs = fit[0].f.writeMs;
	return r;
}

int CmdBundle(const BundleArgs& a, std::wstring* zipOut)
{
	zipOut->clear();
	Asker ask;
	ask.Init(a.noUi, a.owner);
	SYSTEMTIME t;
	GetLocalTime(&t);
	const std::wstring cfgDir = DirOfW(a.cfg);
	const std::wstring root = cfgDir + L"\\VP64\\reports";
	const std::wstring running = GameRunning();
	const Where w = FindWhere(a.cfg, a.ini);
	const unsigned long long cap = a.cap ? a.cap : kBunCapDefault;

	// the newest run's start: a crash dump, an error report folder is "of the last game" when it is not older
	unsigned long long runStartMs = 0;
	{
		WIN32_FILE_ATTRIBUTE_DATA ra;
		if (!w.runDir.empty() && GetFileAttributesExW(w.runDir.c_str(), GetFileExInfoStandard, &ra))
			runStartMs = FileTimeMs(ra.ftCreationTime);
	}
	std::string gameHow;
	const std::wstring gameDir = BundleGameDir(w, a.ini, &gameHow);
	const std::wstring crashDir = gameDir.empty() ? std::wstring() : gameDir + L"\\crashlogs";

	// the error report: the popup's, else the newest of the last game (not older than the newest run)
	std::wstring errDir = a.errorReport.empty() ? std::wstring() : FullPath(a.errorReport);
	if (errDir.empty())
	{
		WIN32_FIND_DATAW fd;
		HANDLE h = FindFirstFileW((root + L"\\*").c_str(), &fd);
		std::wstring best;
		if (h != INVALID_HANDLE_VALUE)
		{
			do
				if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
				    IsErrorReportNameW(fd.cFileName) && FileTimeMs(fd.ftCreationTime) + 2000 >= runStartMs &&
				    std::wstring(fd.cFileName) > best)
					best = fd.cFileName;
			while (FindNextFileW(h, &fd));
			FindClose(h);
		}
		if (!best.empty() && runStartMs) errDir = root + L"\\" + best;
	}

	const FailedSave failed = FindFailedSave(errDir, cfgDir);   // ticket 6030
	const bool failedTooLarge = !failed.path.empty() && failed.size + kBunReserve > cap;   // stored whole: it cannot fit

	// crash dumps of the last game (opt-in)
	std::vector<FoundFile> dumpFiles;
	{
		std::vector<FoundFile> c;
		if (!crashDir.empty()) c = ListFiles(crashDir, L";.dmp;");
		std::vector<FoundFile> r = w.runDir.empty() ? std::vector<FoundFile>() : ListFiles(w.runDir, L";.dmp;");
		std::vector<FoundFile> e = errDir.empty() ? std::vector<FoundFile>() : ListFiles(errDir, L";.dmp;");
		for (size_t i = 0; i < c.size(); ++i)
			if (c[i].writeMs + 2000 >= runStartMs && runStartMs) dumpFiles.push_back(c[i]);
		dumpFiles.insert(dumpFiles.end(), r.begin(), r.end());
		dumpFiles.insert(dumpFiles.end(), e.begin(), e.end());
	}

	// 1. the question (the double-click, the Start-menu entry, the popup)
	if (a.ask)
	{
		std::wstring q =
			L"Make a bug report zip of the Vox Populi 64-bit patch?\r\n\r\nIt packs into one zip file, ready to attach to an "
			L"issue: the patch's logs of the last game and its settings, the last game's error report, the two newest "
			L"autosaves and the quicksave, the game's own logs (the Logs folder) and the game's crash logs.\r\n\r\nIn the text files "
			L"your Windows user name, your computer name, Steam ids, e-mail addresses and IP addresses are replaced where the "
			L"helper recognises them. Not cleaned: Steam names, yours and other players', and the saves, which hold your game."
			L"\r\n\r\nNothing is sent anywhere: the zip is written to My Games\\Sid Meier's Civilization 5\\VP64\\reports, and you "
			L"decide what you attach. Issues are public: open the zip and look through it before you post it.";
		if (failed.load && !failed.path.empty() && !failedTooLarge)   // ticket 6030
			q += L"\r\n\r\nThe save that would not load goes in too: \"" + failed.name + L"\".";
		else if (failed.load)
			q += L"\r\n\r\nThe save that would not load cannot be put in (" +
			     (failedTooLarge ? L"\"" + failed.name + L"\" is too large" : Widen(failed.why)) +
			     L"). Please attach that save yourself.";
		if (!running.empty())
			q += L"\r\n\r\nThe game is still running. Close it first for the complete logs; Yes makes the zip now anyway.";
		if (!ask.Ask(q, true))
		{
			Out(L"bundle: not made (the player said no)");
			return 0;
		}
	}
	bool withDumps = a.dumps == 1;
	if (a.dumps == -1 && !dumpFiles.empty())
		withDumps = ask.Ask(L"The last game left a crash dump (" + Num((unsigned long)dumpFiles.size()) +
		                    L" file(s)). Pack it too?\r\n\r\nA crash dump holds the game's memory: your game, and possibly "
		                    L"your Windows user name, your Steam id and chat text. It cannot be cleaned. Issues are public: "
		                    L"say No unless you will send the zip privately. The developers may ask for it later.",
		                    false);

	if (cfgDir.empty() || !MakeDirsW(root) || !IsDir(root))   // a file of that name: MakeDirsW says "exists"
	{
		const std::wstring m = L"the reports folder " + root + L" cannot be created (Windows error " + Num(GetLastError()) + L")";
		Out(L"bundle: FAILED: " + m + L"; no zip");
		if (a.ask && !a.noUi) ask.Tell(L"No bug report zip was made: " + m + L".", true);
		return 1;
	}
	wchar_t stamp[64];
	_snwprintf_s(stamp, 64, _TRUNCATE, L"%04u%02u%02u-%02u%02u%02u-bugreport", t.wYear, t.wMonth, t.wDay, t.wHour,
	             t.wMinute, t.wSecond);
	std::wstring zip;
	for (int n = 1; n < 100 && zip.empty(); ++n)
	{
		const std::wstring z = root + L"\\" + stamp + (n > 1 ? L"-" + Num((unsigned long)n) : std::wstring()) + L".zip";
		if (GetFileAttributesW(z.c_str()) == INVALID_FILE_ATTRIBUTES &&
		    GetFileAttributesW((z + L".partial").c_str()) == INVALID_FILE_ATTRIBUTES)
			zip = z;
	}
	const std::wstring partial = zip + L".partial";
	HelperBundle::ZipWriter zw;
	DWORD err = 0;
	if (zip.empty() || !zw.Open(partial, t, &err))
	{
		const std::wstring m = L"the zip " + (zip.empty() ? root + L"\\" + stamp + L".zip" : partial) +
		                       L" cannot be written (Windows error " + Num(err) + L")";
		Out(L"bundle: FAILED: " + m);
		if (a.ask && !a.noUi) ask.Tell(L"No bug report zip was made: " + m + L".", true);
		return 1;
	}

	// 2. what to pack, in priority order
	std::vector<BundleItem> items;
	struct Push
	{
		std::vector<BundleItem>* v;
		void operator()(const std::wstring& src, const std::string& name, const std::string& what, int kind,
		                unsigned long long size = 0) const
		{
			BundleItem i;
			i.src = src;
			i.name = EntryName(name);
			i.what = what;
			i.kind = kind;
			i.size = size;
			v->push_back(i);
		}
	} push = {&items};
	push(a.ini, "patch/vpproxy.ini", "the proxy's settings", 0);
	push(a.opt, "patch/VP64Options.ini", "the patch's options", 0);
	push(cfgDir + L"\\GraphicsSettingsDX11.ini", "patch/GraphicsSettingsDX11.ini", "the game's graphics settings", 0);
	push(w.x64Dir + L"\\manifest.json", "patch/manifest.json", "the pack's manifest", 0);
	if (!errDir.empty())
	{
		const std::string en = "error-report/" + ToUtf8(errDir.substr(errDir.find_last_of(L'\\') + 1)) + "/";
		std::vector<FoundFile> ef = ListFiles(errDir, L";.txt;.log;.ini;.json;.cfg;");
		for (size_t i = 0; i < ef.size(); ++i)
			push(ef[i].path, en + ToUtf8(ef[i].name), "the last game's error report", 0);
	}
	if (!failed.path.empty())   // ticket 6030: before the logs, so that it is the last thing the size cap takes
		push(failed.path, "saves/" + failed.rel + ToUtf8(failed.name), "the save that would not load", 1, failed.size);
	size_t runFiles = 0, runSkipped = 0;
	if (!w.runDir.empty())
	{
		std::vector<std::wstring> names;
		std::vector<std::pair<std::wstring, unsigned long long> > dm;
		RunFolderFiles(w.runDir, &names, &dm);
		for (size_t i = 0; i < names.size(); ++i)
		{
			if (runFiles >= kRepRunFilesMax)
			{
				++runSkipped;
				continue;
			}
			push(w.runDir + L"\\" + names[i], "vp64-run/" + ToUtf8(w.runs.back()) + "/" + ToUtf8(names[i]),
			     "the newest run folder's file", 0);
			++runFiles;
		}
	}
	push(w.compositeLog, "vp64-run/shell_composite.log", "the compositor's log of the last game", 0);
	{
		const std::wstring newest = NewerCompositeLog(w.compositeLog);
		if (!newest.empty())
			push(DirOfW(w.compositeLog) + L"\\" + newest, "vp64-run/" + ToUtf8(newest),
			     "the compositor's newest log (newer than shell_composite.log)", 0);
	}
	if (!w.user.empty() && IsFileW(w.user + L"\\Logs\\VP64\\vpproxy.log"))
		push(w.user + L"\\Logs\\VP64\\vpproxy.log", "vp64-run/vpproxy-outside-run.log",
		     "the proxy's log of a boot without a run folder", 0);
	{
		std::string v;
		if (IniGet(a.ini, "log", &v) && !v.empty())
			push(ResolveW(w.self, Widen(v)), "vp64-run/vpproxy-log-key.log", "the proxy's log named by log= of vpproxy.ini", 0);
	}
	// the saves: the two newest autosaves (single, multi or hot seat; Saves or ModdedSaves) and the newest quicksave when
	// it is newer than the older of them
	std::vector<std::string> leftOut, notAttached;
	if (failed.load && failed.path.empty()) leftOut.push_back("the save that would not load: " + failed.why);
	{
		std::vector<std::pair<FoundFile, std::string> > autos, quicks;
		const wchar_t* bases[2] = {L"Saves", L"ModdedSaves"};
		const wchar_t* kinds[3] = {L"single", L"multi", L"hotseat"};
		for (int b = 0; b < 2; ++b)
			for (int k = 0; k < 3; ++k)
			{
				const std::wstring rel = std::wstring(bases[b]) + L"/" + kinds[k];
				std::vector<FoundFile> au = ListFiles(cfgDir + L"\\" + bases[b] + L"\\" + kinds[k] + L"\\auto", L";.civ5save;");
				for (size_t i = 0; i < au.size(); ++i) autos.push_back(std::make_pair(au[i], ToUtf8(rel) + "/auto/"));
				std::vector<FoundFile> qu = ListFiles(cfgDir + L"\\" + bases[b] + L"\\" + kinds[k] + L"\\quick", L";.civ5save;");
				for (size_t i = 0; i < qu.size(); ++i) quicks.push_back(std::make_pair(qu[i], ToUtf8(rel) + "/quick/"));
			}
		struct Newer
		{
			bool operator()(const std::pair<FoundFile, std::string>& x, const std::pair<FoundFile, std::string>& y) const
			{
				return x.first.writeMs > y.first.writeMs;
			}
		};
		std::sort(autos.begin(), autos.end(), Newer());
		std::sort(quicks.begin(), quicks.end(), Newer());
		const unsigned long long now = NowMs();
		std::vector<std::pair<FoundFile, std::string> > picked;
		for (size_t i = 0; i < autos.size() && picked.size() < 2; ++i) picked.push_back(autos[i]);
		const unsigned long long olderMs = picked.size() == 2 ? picked[1].first.writeMs : 0;
		if (!quicks.empty() && quicks[0].first.writeMs > olderMs) picked.push_back(quicks[0]);
		for (size_t i = 0; i < picked.size(); ++i)
		{
			const FoundFile& f = picked[i].first;
			if (!failed.path.empty() && _wcsicmp(f.path.c_str(), failed.path.c_str()) == 0) continue;   // in the list already
			const std::string name = "saves/" + picked[i].second + ToUtf8(f.name);
			if (f.writeMs + kBunWritingMs > now)
				leftOut.push_back(name + ": written less than 10 seconds ago (the game may still be writing it)");
			else
				push(f.path, name, picked[i].second.find("/auto/") != std::string::npos ? "an autosave" : "the quicksave", 1, f.size);
		}
		if (picked.empty()) leftOut.push_back("saves: no autosave or quicksave found under Saves or ModdedSaves");
	}
	if (!crashDir.empty())
	{
		std::vector<FoundFile> cf = ListFiles(crashDir, L";.log;.txt;");
		for (size_t i = 0; i < cf.size(); ++i)
			push(cf[i].path, "crashlogs/" + ToUtf8(cf[i].name), "the game's crash log", 0);
	}
	{
		std::vector<FoundFile> gl = ListFiles(cfgDir + L"\\Logs", L";.log;.csv;.txt;");
		struct Smaller
		{
			bool operator()(const FoundFile& x, const FoundFile& y) const { return x.size < y.size || (x.size == y.size && x.name < y.name); }
		};
		std::sort(gl.begin(), gl.end(), Smaller());
		for (size_t i = 0; i < gl.size(); ++i)
		{
			if (_wcsnicmp(gl[i].name.c_str(), L"shell_composite", 15) == 0) continue;   // packed above (the patch's)
			push(gl[i].path, "game-logs/" + ToUtf8(gl[i].name), "the game's log", 0, gl[i].size);
		}
	}
	if (withDumps)
		for (size_t i = 0; i < dumpFiles.size(); ++i)
			push(dumpFiles[i].path, "dumps/" + ToUtf8(dumpFiles[i].name), "a crash dump (packed on the player's yes)", 2,
			     dumpFiles[i].size);
	else
		for (size_t i = 0; i < dumpFiles.size(); ++i)
			leftOut.push_back("dumps/" + ToUtf8(dumpFiles[i].name) + FmtA(" (%I64u bytes): a crash dump, packed only on the "
			                                                             "player's yes", (unsigned __int64)dumpFiles[i].size));

	// 3. pack them in order under the cap
	std::vector<std::string> packedLines;
	std::vector<std::string> names;
	size_t nameBytes = 0;
	size_t capped = 0;
	bool writeFailed = false, failedPacked = false;
	for (size_t i = 0; i < items.size() && !writeFailed; ++i)
	{
		const BundleItem& it = items[i];
		std::string name = it.name;
		for (int n = 2; std::find(names.begin(), names.end(), name) != names.end() && n < 100; ++n)
		{
			const size_t slash = it.name.find_last_of('/');
			name = it.name.substr(0, slash + 1) + FmtA("%d-", n) + it.name.substr(slash + 1);
		}
		HelperBundle::Packed p;
		std::string how;
		bool fits = false;
		unsigned long long seen = it.size;   // the file's size as read
		for (int pass = 0; pass < 2 && !fits; ++pass)
		{
			std::string bytes;
			bool cut = false;
			unsigned long long size = 0;
			DWORD rerr = 0;
			bool ok;
			try   // ticket 6042: a 32-bit program, and a dump of up to 256 MB: no memory for it is no reason for no zip
			{
				if (it.kind == 0)
					ok = pass == 0 ? HelperBundle::ReadCut(it.src, kBunWholeMax, kBunHead, kBunTail, kBunLabel, &bytes, &cut, &size, &rerr)
					               : HelperBundle::ReadCut(it.src, kBunHardWhole, kBunHardHead, kBunHardTail, kBunLabel, &bytes, &cut,
					                                       &size, &rerr);
				else
				{
					if (pass == 1) break;   // a save or a dump is whole or not at all
					ok = HelperBundle::ReadWhole(it.src, it.kind == 1 ? kBunSaveMax : kBunDumpMax, &bytes, &rerr);
					size = bytes.size();
				}
				if (!ok)
				{
					if (rerr == ERROR_FILE_NOT_FOUND || rerr == ERROR_PATH_NOT_FOUND)
						notAttached.push_back(ScrubText(FmtA("%s: %s does not exist", it.what.c_str(), ToUtf8(it.src).c_str())));
					else if (rerr == ERROR_FILE_TOO_LARGE)
						leftOut.push_back(name + FmtA(": %I64u bytes, too large to pack", (unsigned __int64)it.size));
					else
						notAttached.push_back(ScrubText(FmtA("%s: %s cannot be read (Windows error %lu)", it.what.c_str(),
						                                     ToUtf8(it.src).c_str(), rerr)));
					p.name.clear();
					break;
				}
				seen = size;
				if (pass == 1 && !cut) break;   // already whole at 1 MB or less: no smaller form
				if (it.kind == 0) bytes = HelperBundle::CleanPersonal(ScrubText(bytes), HelperBundle::NetworkLogName(name));   // ticket 6029
				if (!HelperBundle::Pack(name, bytes, it.kind != 1, &p))
				{
					notAttached.push_back(ScrubText(FmtA("%s: %s could not be compressed", it.what.c_str(), ToUtf8(it.src).c_str())));
					p.name.clear();   // not "left out for the size cap"
					break;
				}
				const unsigned long long after = zw.Size() + 30 + name.size() + p.data.size() +
				                                 HelperBundle::ZipWriter::DirectoryBytes(names.size() + 2, nameBytes + name.size() + 16) +
				                                 kBunReserve;
				if (after <= cap)
				{
					fits = true;
					how = (cut ? (pass == 0 ? "the start and the end of" : "the start and the end (cut harder for the size cap) of")
					           : "a copy of");
				}
			}
			catch (const std::exception&)
			{
				leftOut.push_back(name + FmtA(": %I64u bytes, not enough memory to pack it", (unsigned __int64)it.size));
				p = HelperBundle::Packed();   // its name empty: not "left out for the size cap"
				fits = false;
				break;
			}
		}
		if (!fits)
		{
			if (!p.name.empty() && !writeFailed)
			{
				// read and packed, but it did not fit
				++capped;
				leftOut.push_back(name + FmtA(": left out for the size cap (%I64u bytes)", (unsigned __int64)seen));
			}
			continue;
		}
		if (!zw.Add(p, &err))
		{
			writeFailed = true;
			break;
		}
		names.push_back(name);
		nameBytes += name.size();
		if (!failed.path.empty() && it.kind == 1 && it.src == failed.path) failedPacked = true;
		packedLines.push_back(ScrubText(FmtA("%s: %s, %s %s (%lu bytes, %s)", name.c_str(), it.what.c_str(), how.c_str(),
		                                     ToUtf8(it.src).c_str(), p.rawSize, p.method == 8 ? "deflated" : "stored")));
	}

	// 4. report.txt, last in the file and first in the zip's directory
	std::wstring grey, overlayWarning;
	std::string r;
	// no ids in the text (ticket 0859)
	r += "VP64 bug report (Vox Populi 64-bit patch; made on request by vp64helper bundle)\n";
	r += FmtA("written %04u-%02u-%02u %02u:%02u:%02u (local time)\n", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute,
	          t.wSecond);
	r += "zip: " + ToUtf8(zip) + "\n";
	r += "\nThis zip was made on request for a bug report. Say in the issue what you saw and when (the turn, what was on\n"
	     "screen, what you did just before). Issues are public: open the zip and delete anything you do not want to share\n"
	     "before you attach it.\n";
	if (!running.empty()) r += "\nWARNING: the game was still running when this zip was made: " + ToUtf8(running) + "\n";
	r += DiagSections(a.cfg, a.ini, a.opt, w, runFiles, runSkipped, &grey, &overlayWarning);
	r += "\n[bundle] (what is in this zip)\n";
	for (size_t i = 0; i < packedLines.size(); ++i) r += packedLines[i] + "\n";
	if (packedLines.empty()) r += "(nothing but this file)\n";
	r += "game folder (for crashlogs): " + (gameDir.empty() ? std::string("-") : ToUtf8(gameDir)) + " (" + gameHow + ")\n";
	r += "error report: " + (errDir.empty() ? std::string("none of the last game") : ToUtf8(errDir)) + "\n";
	r += FmtA("size cap: %I64u bytes\n", (unsigned __int64)cap);
	r += "\n[not attached]\n";
	for (size_t i = 0; i < notAttached.size(); ++i) r += notAttached[i] + "\n";
	if (notAttached.empty()) r += "(none)\n";
	r += "\n[left out]\n";
	for (size_t i = 0; i < leftOut.size(); ++i) r += leftOut[i] + "\n";
	r += "Never packed: config.ini (its patch keys are summed up under [switch]), any other save, the MODS folder, mod\n"
	     "data, the cache, screenshots and other pictures, older run folders, the run folder's databases and other\n"
	     "subfolders, older compositor logs and older error reports.\n";
	r += "\n[privacy]\n"
	     "Every text file in this zip, this one too, was cleaned: your Windows user name and computer name became <user>\n"
	     "and <computer>, your profile folder %USERPROFILE%, a Steam id <steamid>, an e-mail address <email>, an IP address\n"
	     "<ip>, where the helper recognises them (an address that looks like a version number may stay).\n"
	     "Not cleaned: Steam names, yours and other players' (the logs of a network game may hold them), and other computers'\n"
	     "names. The saves cannot be cleaned: they hold your game and may hold your Steam name. A crash dump, when you chose\n"
	     "to pack one, holds the game's memory and cannot be cleaned either. So look through the zip before you post it.\n";
	const std::string rep = CrlfA(HelperBundle::CleanPersonal(ScrubText(r), false));
	HelperBundle::Packed rp;
	bool ok = !writeFailed && HelperBundle::Pack("report.txt", rep, true, &rp) && zw.Add(rp, &err);
	std::vector<std::string> first(1, "report.txt");
	ok = ok && zw.Finish(first, &err);
	if (ok && !MoveFileExW(partial.c_str(), zip.c_str(), MOVEFILE_WRITE_THROUGH))
	{
		err = GetLastError();
		DeleteFileW(partial.c_str());
		ok = false;
	}
	if (!ok)
	{
		zw.Abort();
		const std::wstring m = L"the zip " + zip + L" could not be written (Windows error " + Num(err) + L")";
		Out(L"bundle: FAILED: " + m + L"; no zip was left");
		if (a.ask && !a.noUi) ask.Tell(L"No bug report zip was made: " + m + L".", true);
		return 1;
	}
	*zipOut = zip;
	WIN32_FILE_ATTRIBUTE_DATA za;
	unsigned long long zsize = 0;
	if (GetFileAttributesExW(zip.c_str(), GetFileExInfoStandard, &za))
		zsize = ((unsigned long long)za.nFileSizeHigh << 32) | za.nFileSizeLow;

	std::vector<std::wstring> say;
	if (!grey.empty()) say.push_back(L"WARNING: " + grey);   // ticket 0872
	if (!overlayWarning.empty()) say.push_back(L"WARNING: " + overlayWarning);   // ticket 0877
	if (!running.empty())
		say.push_back(L"WARNING: the game is still running (" + running + L"): the logs may not be complete.");
	say.push_back(L"A bug report zip was written: " + zip + L" (" + Num((unsigned long)(names.size() + 1)) + L" files, " +
	              Widen(FmtA("%I64u", (unsigned __int64)zsize)) + L" bytes).");
	if (failed.load && !failedPacked)   // ticket 6030
		say.push_back(L"The save that would not load is not in the zip. Please attach that save yourself; report.txt says why.");
	if (capped)
		say.push_back(Num((unsigned long)capped) + L" file(s) were left out to keep the zip under the size limit; report.txt "
		              L"names them.");
	say.push_back(L"In its text files your user name, computer name, Steam ids, e-mail addresses and IP addresses are replaced "
	              L"where the helper recognises them. Steam names stay, and the saves cannot be cleaned. Open the zip, look "
	              L"through it and delete anything you do not want to share.");
	std::string h;
	say.push_back(IniGet(a.ini, "handin", &h) && !h.empty() ? Widen(h) : std::wstring(kDefaultHandin));
	say.push_back(kPublic);
	for (size_t i = 0; i < say.size(); ++i) Out(L"bundle: " + say[i]);
	if (a.noUi) Out(L"open: explorer /select," + zip);
	else
	{
		ShellExecuteW(NULL, L"open", L"explorer.exe", (L"/select,\"" + zip + L"\"").c_str(), NULL, SW_SHOWNORMAL);
		if (a.ask)
		{
			std::wstring text;
			for (size_t i = 0; i < say.size(); ++i) text += (i ? L"\r\n\r\n" : L"") + say[i];
			ask.Tell(text, false);
		}
	}
	return 0;
}

int Usage()
{
	Out(L"usage: vp64helper on|off|status [--config <config.ini>] [--options <vpproxy.ini>] [--vp64-options <VP64Options.ini>]");
	Out(L"usage: vp64helper failed --pid <EXE pid> --report <dir> [--options <vpproxy.ini>] [--config <config.ini>] "
	    L"[--vp64-options <VP64Options.ini>] "
	    L"[--deadline-s N] [--no-ui] [--no-ui-choice open|bundle|remove|close]");
	Out(L"usage: vp64helper popup --report <dir> [--options <vpproxy.ini>] [--no-ui] [--no-ui-choice open|bundle|close]");
	Out(L"usage: vp64helper visual-additions on|off|status [--vp64-options <VP64Options.ini>] [--config <config.ini>]");
	Out(L"usage: vp64helper terrain-cap on|off|status [--graphics <GraphicsSettingsDX11.ini>] [--config <config.ini>]");
	Out(L"usage: vp64helper report [--config <config.ini>] [--options <vpproxy.ini>] [--vp64-options <VP64Options.ini>] [--no-ui]");
	Out(L"usage: vp64helper bundle [--config <config.ini>] [--options <vpproxy.ini>] [--vp64-options <VP64Options.ini>] "
	    L"[--report <error report folder>] [--ask] [--with-dumps] [--max-mb N] [--no-ui]");   // ticket 5456
	return 2;
}

bool ParseUlong(const std::wstring& s, unsigned long* v)
{
	if (s.empty() || s.size() > 9) return false;
	unsigned long n = 0;
	for (size_t i = 0; i < s.size(); ++i)
	{
		if (s[i] < L'0' || s[i] > L'9') return false;
		n = n * 10 + (s[i] - L'0');
	}
	*v = n;
	return true;
}

// Ticket 5198: the exit code of a refused default path (a copy of the helper; nothing changed).
const int kExitCopyRefused = 6;

// Ticket 5198: the game install a helper in self belongs to: vpproxy.ini's game_dir= (relative to the helper's folder,
// as the proxy reads it), else the nearest folder at or above self that holds one of the game's EXEs; empty when none.
std::wstring GameDirFor(const std::wstring& self, const std::wstring& ini)
{
	std::string v;
	if (IniGet(ini, "game_dir", &v) && !v.empty()) return FullPath(ResolveW(self, Widen(v)));
	static const wchar_t* const kExes[] = {L"CivilizationV_DX11.exe", L"CivilizationV.exe", L"CivilizationV_Tablet.exe"};
	std::wstring d = FullPath(self);   // no trailing separator but a drive's root ("C:\")
	while (!d.empty())
	{
		const std::wstring sep = d[d.size() - 1] == L'\\' ? L"" : L"\\";
		for (size_t i = 0; i < sizeof(kExes) / sizeof(kExes[0]); ++i)
			if (FileThere(d + sep + kExes[i])) return d;
		const size_t s = d.find_last_of(L"\\/");
		if (s == std::wstring::npos) break;
		std::wstring up = d.substr(0, s);
		if (up.size() == 2 && up[1] == L':') up += L"\\";   // the drive's root
		if (up == d) break;
		d = up;
	}
	return std::wstring();
}

// Ticket 5198: the refusal's one line (the console line, or the double-click's message box).
std::wstring CopyRefusal(const std::wstring& self, const std::wstring& path)
{
	return L"refused: this vp64helper.exe (" + self + L") is not the installed patch, so it does not use the default " + path +
	       L" (the Documents folder's file); name the files with --config, --vp64-options or --graphics; nothing was changed";
}

// Ticket 5198: true when a default path in the Documents folder (cfg from ConfigIniPath's kFromDocuments) may be used by
// this helper (the installed patch); options is vpproxy.ini (its game_dir=).
bool MayUseDefault(const std::wstring& cfg, const std::wstring& options)
{
	const std::wstring self = FullPath(ExeDir());
	return cfgini::InstalledFor(self, FullPath(cfg), GameDirFor(self, options));
}

// Ticket 0930 (fork #18: "I can't run vp64helper.exe using wine or protontricks"): Wine gives every process started
// from Linux (a shell, a file manager, protontricks, Steam) standard handles made from the Unix descriptors 0, 1 and 2,
// whatever its subsystem (Wine's dlls/ntdll/unix/env.c get_initial_console), so there an output handle does not mean a
// console: a start with no argument printed the usage to a stdout nobody sees and ended with exit 2, no window. Under
// Wine (ntdll exports wine_get_version, the test of shell/frame/ring_common.h ring::UnderWine) a start with no argument
// therefore asks as a double-click does. TEST ONLY: VP64HELPER_TEST_WINE=yes or no makes UnderWine true and answers
// every box of that path with its word, printing the box as one "box: <text>" line instead of showing it (the report
// then prints its open line as --no-ui does).
bool UnderWine()
{
	const HMODULE nt = GetModuleHandleW(L"ntdll.dll");
	return nt != NULL && GetProcAddress(nt, "wine_get_version") != NULL;
}

std::wstring TestWineAnswer()
{
	wchar_t v[8];
	const DWORD n = GetEnvironmentVariableW(L"VP64HELPER_TEST_WINE", v, 8);
	if (n == 0 || n >= 8) return std::wstring();
	const std::wstring a(v, n);
	return a == L"yes" || a == L"no" ? a : std::wstring();
}

// MessageBoxW, or under the test seam its "box: " line and the seam's answer (IDYES / IDNO for MB_YESNO, else IDOK).
int Box(const std::wstring& text, UINT flags, const std::wstring& testAnswer)
{
	if (testAnswer.empty())
		return MessageBoxW(NULL, text.c_str(), L"Vox Populi 64-bit patch: diagnostic report", flags);
	std::wstring one(text);
	for (size_t i = 0; i < one.size(); ++i)
		if (one[i] == L'\r' || one[i] == L'\n') one[i] = L' ';
	Out(L"box: " + one);
	if ((flags & 0xF) == MB_YESNO) return testAnswer == L"yes" ? IDYES : IDNO;
	return IDOK;
}
}  // namespace

int main()  // narrow entry: a wide one does not link with VC9 libcmt + lld (release-driver.md W3c.3); CommandLineToArgvW
{
	// Output goes to inherited handles (a test's pipe); started from a console, to that console.
	HANDLE so = GetStdHandle(STD_OUTPUT_HANDLE);
	bool console = so != NULL && so != INVALID_HANDLE_VALUE;
	if (!console && AttachConsole(ATTACH_PARENT_PROCESS))
	{
		FILE* f = NULL;
		freopen_s(&f, "CONOUT$", "w", stdout);
		console = true;
	}
	int argc = 0;
	LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
	// Ticket 0861: started with no argument and no console (a double-click in Explorer, where the usage lines would go
	// nowhere): ask whether to make the diagnostic report. With a console or an output handle: the usage, as before.
	// Ticket 0930: under Wine every start has output handles (UnderWine above), so there a start with no argument asks.
	const std::wstring testWine = TestWineAnswer();
	const bool wine = !testWine.empty() || UnderWine();
	if (argv && argc < 2 && (!console || wine))
	{
		std::wstring cfg;
		int cfgSource = 0;
		LocalFree(argv);
		// Ticket 5198: a copy of the helper (not the installed patch) never makes a report of the Documents folder's files
		if (cfgini::ConfigIniPath(&cfg, &cfgSource) && cfgSource == cfgini::kFromDocuments &&
		    !MayUseDefault(cfg, FullPath(ExeDir() + L"\\vpproxy.ini")))
		{
			Box(CopyRefusal(FullPath(ExeDir()), FullPath(cfg)), MB_OK | MB_ICONWARNING, testWine);
			return kExitCopyRefused;
		}
		// Ticket 5456 (fork issue #74): the double-click makes the bug report zip (its own question box comes first in
		// CmdBundle); the diagnostic report alone stays the "report" verb.
		if (!cfgini::ConfigIniPath(&cfg))
		{
			Box(L"The Documents folder cannot be found, so no report was made.", MB_OK | MB_ICONWARNING, testWine);
			return 2;
		}
		// Ticket 0930: a Wine prefix other than the game's (plain "wine" uses ~/.wine) has no config.ini of the game: say
		// where to run the helper instead of making a report without the game's files
		if (wine && !FileThere(cfg))
		{
			Box(L"No config.ini of the game was found at " + cfg + L", so no report was made.\r\n\r\nUnder Wine or Proton the "
			    L"helper must run inside the game's own prefix, for example: protontricks-launch --appid 8930 vp64helper.exe "
			    L"(from the game's folder). Without the helper, zip the newest folder under Documents\\My Games\\Sid Meier's "
			    L"Civilization 5\\Logs\\VP64\\run inside the game's prefix: it holds the patch's logs, shell_composite.log "
			    L"included.", MB_OK | MB_ICONWARNING, testWine);
			return 5;
		}
		BundleArgs b;
		b.cfg = FullPath(cfg);
		b.ini = FullPath(ExeDir() + L"\\vpproxy.ini");
		b.opt = FullPath(cfgini::OptionsIniPath(cfg));
		b.dumps = -1;
		b.ask = true;
		b.noUi = !testWine.empty();   // the seam prints the boxes and the open line (no window, no Explorer)
		std::wstring zip;
		return CmdBundle(b, &zip);
	}
	if (!argv || argc < 2) return Usage();
	std::wstring verb = argv[1];
	std::wstring report, options, cfg, opt, choice = L"close";
	unsigned long pid = 0, deadline = kDefaultDeadlineS;
	bool noUi = false, havePid = false;
	// ticket 5456: bundle's own options
	const bool bundleVerb = verb == L"bundle";
	bool askBoxes = false, withDumps = false, haveMax = false;
	unsigned long maxMb = 0;
	// ticket 4931: "visual-additions on|off|status" takes only --vp64-options and --config
	const bool visual = verb == L"visual-additions";
	// ticket 0984: "terrain-cap on|off|status" takes only --graphics and --config
	const bool tcap = verb == L"terrain-cap";
	std::wstring sub, gfx;
	if (visual || tcap)
	{
		sub = argc >= 3 ? argv[2] : L"";
		if (sub != L"on" && sub != L"off" && sub != L"status")
		{
			LocalFree(argv);
			return Usage();
		}
	}
	for (int i = (visual || tcap) ? 3 : 2; i < argc; ++i)
	{
		std::wstring a = argv[i];
		bool val = i + 1 < argc;
		if ((visual && a != L"--vp64-options" && a != L"--config") || (tcap && a != L"--graphics" && a != L"--config") ||
		    (!tcap && a == L"--graphics"))
		{
			LocalFree(argv);
			return Usage();
		}
		if (a == L"--graphics" && val) gfx = argv[++i];
		else if (a == L"--report" && val) report = argv[++i];
		else if (a == L"--options" && val) options = argv[++i];
		else if (a == L"--config" && val) cfg = argv[++i];
		else if (a == L"--vp64-options" && val) opt = argv[++i];
		else if (a == L"--no-ui") noUi = true;
		else if (a == L"--no-ui-choice" && val) choice = argv[++i];
		else if (a == L"--pid" && val && ParseUlong(argv[i + 1], &pid)) havePid = true, ++i;
		else if (a == L"--deadline-s" && val && ParseUlong(argv[i + 1], &deadline)) ++i;
		else if (bundleVerb && a == L"--ask") askBoxes = true;          // ticket 5456
		else if (bundleVerb && a == L"--with-dumps") withDumps = true;
		else if (bundleVerb && a == L"--max-mb" && val && ParseUlong(argv[i + 1], &maxMb) && maxMb >= 2 && maxMb <= 1000)
			haveMax = true, ++i;
		else return Usage();
	}
	if (options.empty()) options = ExeDir() + L"\\vpproxy.ini";
	options = FullPath(options);
	bool cfgVerb = verb == L"on" || verb == L"off" || verb == L"status" || verb == L"failed" || verb == L"report" ||
	               bundleVerb;   // ticket 5456
	int cfgSource = 0;   // 0: --config (or none needed); ticket 5198
	const bool optGiven = !opt.empty(), gfxGiven = !gfx.empty();
	if (cfgVerb && cfg.empty() && !cfgini::ConfigIniPath(&cfg, &cfgSource))
	{
		Out(L"error: the Documents folder cannot be found; give --config");
		return 2;
	}
	if (visual && opt.empty() && cfg.empty() && !cfgini::ConfigIniPath(&cfg, &cfgSource))
	{
		Out(L"error: the Documents folder cannot be found; give --vp64-options or --config");
		LocalFree(argv);
		return 2;
	}
	if (tcap && gfx.empty())
	{
		if (cfg.empty() && !cfgini::ConfigIniPath(&cfg, &cfgSource))
		{
			Out(L"error: the Documents folder cannot be found; give --graphics or --config");
			LocalFree(argv);
			return 2;
		}
		gfx = cfgini::GraphicsIniPath(cfg);  // beside config.ini
	}
	if ((cfgVerb || visual) && opt.empty()) opt = cfgini::OptionsIniPath(cfg);  // issue 0030: VP64_OPTIONS, else beside config.ini
	if (!opt.empty()) opt = FullPath(opt);
	// Ticket 5198 (incident 2026-12-04): a default path in the Documents folder only for the installed patch. The files
	// each verb uses: config.ini (and VP64Options.ini beside it) for the switch's verbs, VP64Options.ini for
	// visual-additions, GraphicsSettingsDX11.ini for terrain-cap; VP64_OPTIONS names its own file (not a default).
	if (cfgSource == cfgini::kFromDocuments)
	{
		std::wstring def;
		if (cfgVerb) def = cfg;
		else if (visual && !optGiven && GetEnvironmentVariableW(L"VP64_OPTIONS", NULL, 0) == 0) def = opt;
		else if (tcap && !gfxGiven) def = gfx;
		if (!def.empty() && !MayUseDefault(cfg, options))
		{
			Out(CopyRefusal(FullPath(ExeDir()), FullPath(def)));
			LocalFree(argv);
			return kExitCopyRefused;
		}
	}
	int rc;
	if (tcap) rc = CmdTerrainCap(sub, FullPath(gfx));
	else if (visual) rc = CmdVisualAdditions(sub, opt);
	else if (verb == L"on" && report.empty() && !havePid) rc = CmdOn(cfg, options, opt);
	else if (verb == L"off" && report.empty() && !havePid) rc = CmdOff(cfg, options, opt);
	else if (verb == L"status" && report.empty() && !havePid) rc = CmdStatus(cfg, options, opt);
	else if (verb == L"report" && report.empty() && !havePid && choice == L"close")   // ticket 0861
		rc = CmdReport(cfg, options, opt, noUi, false);
	else if (bundleVerb && !havePid && choice == L"close")   // ticket 5456 (--report: an error report folder to pack)
	{
		BundleArgs b;
		b.cfg = FullPath(cfg);
		b.ini = options;
		b.opt = opt;
		b.errorReport = report;
		b.dumps = withDumps ? 1 : (askBoxes ? -1 : 0);
		b.ask = askBoxes;
		b.noUi = noUi;
		b.cap = haveMax ? (unsigned long long)maxMb * 1000000ull : 0;
		std::wstring zip;
		rc = CmdBundle(b, &zip);
	}
	else if (verb == L"failed" && havePid && pid != 0 && !report.empty() &&
	         (choice == L"open" || choice == L"close" || choice == L"remove" || choice == L"bundle"))
		rc = CmdFailed(pid, report, cfg, options, opt, deadline, noUi, choice);
	else if (verb == L"popup" && !report.empty() && !havePid && (choice == L"open" || choice == L"close" || choice == L"bundle"))
	{
		Popup p;
		// Issue 0361: a server death in a game ends the EXE (the proxy's on_server_death=exit), so the boot fallback's
		// "goes on as the normal (32-bit) game" would contradict the summary line under it.
		const std::string stage = ReportStage(FullPath(report));
		if (stage == "server-death")
			p.lines.push_back(L"The 64-bit part of the patch stopped during the game, so the game had to end.");
		else if (stage == kStageNoAnswer || stage == kStageServerHung)  // ticket 5792
			p.lines.push_back(kNoAnswerHead);
		// Ticket 0681: a save made with other mods (the server's code save-mod-mismatch); the server's summary follows
		else if (stage == kStageSaveMods)
			p.lines.push_back(kSaveModsHead);
		// Ticket 5245: a cut save file (the server's code save-incomplete); the server's summary follows
		else if (stage == kStageSaveIncomplete)
			p.lines.push_back(kSaveIncompleteHead);
		else if (SaveRefusedHead(stage))  // ticket 5997
			p.lines.push_back(SaveRefusedHead(stage));
		// Ticket 0354: the server refused a save of the other DLL variant (22 / 43 civilizations); the summary line under
		// this one names both versions.
		else if (stage == "save-variant")
			p.lines.push_back(L"This save cannot be loaded with the installed version of the 64-bit patch, so the game had to end.");
		// Ticket 0418: the EXE itself crashed (an exception exit code); the 64-bit server, still running, wrote the report.
		else if (stage == "exe-crash")
			p.lines.push_back(L"The game itself crashed (the game's own process, not the 64-bit server), so the game had to end.");
		// Ticket 0422: the DLL inside the 64-bit server stopped on a failed check (the server wrote the report; the summary
		// line under this one names the check).
		else if (stage == "dll-fatal")
			p.lines.push_back(L"The game stopped on an internal check in the game's DLL, so the game had to end.");
		// Ticket 0863: the game was started in its DirectX 9 or Touch version (config.ini stock: it goes on as 32-bit)
		else if (stage == kStageNotDx11)
			p.lines.push_back(kNotDx11Head);
		// Ticket 5371: a player of this network game is not on the 64-bit patch (the proxy sends this stage to failed;
		// the popup verb shows the same first line if it ever gets the report)
		else if (stage == kStageMultiplayer)
			p.lines.push_back(kMixedLobbyHead);
		else if (stage == kStageJoinHost)  // ticket 5836: the player is in the host's room; the game goes on
			p.lines.push_back(kJoinHostRoomHead);
		else if (!ReportStoppedPart(FullPath(report)).empty())  // ticket 5869
			p.lines.push_back(L"One part of the 64-bit patch stopped: " + ReportStoppedPart(FullPath(report)) +
			                  L". The rest of the patch and your game go on.");
		else
			p.lines.push_back(L"The 64-bit part of the patch could not run. This game goes on as the normal (32-bit) game.");
		ReportLines(p, report, options);
		Show(p, noUi, choice);
		rc = p.reportExists ? 0 : 1;
	}
	else rc = Usage();
	LocalFree(argv);
	return rc;
}
