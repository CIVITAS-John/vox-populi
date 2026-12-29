// srv_remote_savemods.h - ticket 0681: a save loaded with a different set of mods, told to the player.
// Knowledge base: research/03-dll-engine-boundary/save-mod-mismatch.md.
//
// Why: a save made with a mod that changes the game's rules tables (VernsTweaks adds a promotion) and loaded without it
// makes the DLL misread the save and end in a read past the stream's end; the patch's report called that an engine
// failure, and the stock game's crash box blames memory. A mod with AffectsSavedGames = 0 is never written into the
// save's header, so the EXE cannot see the difference. The DLL can: CvGame::Write stores a 128-bit game data hash
// (FNV-1a over the info tables' counts and Type names) at body offset 4, and CvGame::Read compares it with the running
// one and only logs "WARNING - Save data hash mismatch!" to CustomMods.log before it reads on.
//
// What this module does: the server's log service hands it every CustomMods.log line (srv_ifaces.cpp); on the DLL's
// mismatch line it logs one LOUD server.log line naming the save's header mods, the active mods and the difference, and
// stays armed for the session. A later deliberate end of the server (SrvRemote::ReportAndExit -> WriteFatalRecord,
// srv_exe_crash.cpp) then gets the code save-mod-mismatch, the player's words and that detail. Nothing is refused before
// the DLL itself fails to read: a load that survives the mismatch plays on (stock allows it). Direct mode (srv_save.cpp)
// logs the same lines.
//
// Ticket 0744 (K31, the MC's ruling (c) of 2026-11-25): the DLL's first "Deserialization Error" line of a load (its
// CheckSentinel: a sentinel of the save did not match, so its read is already out of step) ends the server at once, on
// the reading thread inside the log call, through the end hook (remote mode: SrvRemote::ReportAndExit, exit 6): the
// record says save-mod-mismatch, before the misread can damage the server's memory (K31: the render thread faulted
// 0.107 s after that line). Direct mode sets no hook and reads on as before (a development tool; an ASan run of a
// misread needs it). A save made with the same mods never logs that line, so it loads exactly as before (D239).
//
// Inputs, all read-only: the save file's header (its path from the DLL's pregame loadFileName, or the direct-mode load
// path), the first 20 bytes of the body (the hash), and <Documents>\My Games\Sid Meier's Civilization 5\cache\
// Civ5ModsDatabase.db (Mods.Activated, ModProperties Name / AffectsSavedGames; through System32's winsqlite3.dll, as
// srv_feed_dbcopy.cpp; C5_DOCUMENTS overrides the Documents folder as for the render units).
#pragma once
#include <string>
#include <vector>

namespace SrvSaveMods
{
struct Mod
{
	std::string id;            // lower case
	unsigned int version = 0;
	std::string name;
	int affectsSaves = -1;     // 1, 0, or -1 unknown (the header's mods are save-affecting by definition)
};

// ---- pure parts (the "BEGIN 0681 PURE" block of the .cpp; server/tests/tools/test_save_mod_mismatch.py compiles that
// block on its own with a test main) ----
// The DLL's CustomMods.log text of CvGame::Read's mismatch warning -> the two hashes as written ("0x9b1c10f9-..."). False
// for any other text.
bool ParseHashLine(const std::string& text, std::string* saveHash, std::string* gameHash);
// The 16 hash bytes at body offset 4..19 in the DLL's text form ("0x%08x-0x%08x-0x%08x-0x%08x", little-endian words).
std::string HashText(const unsigned char* p16);
// One line naming the save header's mods, the active mods, the difference between the save's list and the active
// save-affecting mods, and the active mods that saves never list.
std::string DescribeMods(const std::vector<Mod>& header, bool headerKnown, const std::vector<Mod>& active, bool activeKnown);
// The player's summary line for a failed load after a mismatch (one sentence; the popup's summary).
std::string PlayerSummary();
// Ticket 5245 (fork #59): how a .Civ5Save's body ends. The game's save writer deflates the save's data as the DLL's Write
// calls hand it over (Z_NO_FLUSH) and writes a full piece of 65,536 bytes each time its output buffer fills; only when
// every object is written does it flush with Z_SYNC_FLUSH, which ends the zlib stream on the empty stored block
// 00 00 FF FF, and write the rest as the last, shorter piece. A body whose last piece does not end on those four bytes
// was cut: the writer stopped (the process ended) between two pieces, and no build can load the file.
// file: the whole file; pieces: offset and length of each compressed piece in it (Civ5Split). True when cut. *pDetail
// (when given) describes the pieces either way.
bool BodyCut(const std::string& file, const std::vector<std::pair<size_t, size_t> >& pieces, std::string* pDetail);
// The player's summary line for a load that ran off the end of a cut save (the popup's summary).
std::string CutSummary();
// Ticket 5997: a DLL with upstream #13690 stores its major-civ count in each save, refuses a save without that field or with
// another count, and ends the process. It writes its refusal to CustomMods.log first; that line is the only sign used
// here (no reading of the field: the DLL decides, this names it). A DLL without #13690 never writes it.
// kRefusalText: the DLL's own word that it ends the process, in both of its texts for a save (CvGlobals.cpp,
// ReportMajorCivCountMismatch) and nowhere else in the DLL; compared without case and spacing, and only while a load runs.
// It is the sign and not "This save was made with", so that a mere warning can never end a good load. A pin that
// holds ReportMajorCivCountMismatch without this text must fail its gate (ticket 5996): the player would read only
// "server-death" again.
const char* const kRefusalText = "The game will now close";
enum Refusal { kNotRefused = 0, kRefusedOlder = 1, kRefusedOther = 2 };   // the field absent; another count
Refusal ParseRefusal(const std::string& text);
const char* RefusedCode(Refusal r);   // the fatal record's code, and the proxy's stage of the same name
std::string RefusedSummary(Refusal r);

// ---- the module ----
// A save's read begins: szSaveFile its path (NULL or "" when unknown), pHash16 the body's bytes 4..19 (NULL when not
// read), version the body's gamecore version string, bodyPrefix the body's first bytes (up to 4 KiB; "" when not read).
// Reads the header's mods and the active mods now (a few ms). Remote mode has no file name (the DLL's pregame
// loadFileName is empty there: the EXE keeps it, 0681 arm 2 [L]); on a mismatch the module then looks for the save
// among <Documents>\My Games\Sid Meier's Civilization 5\ModdedSaves and Saves (newest first, at most 400 files and
// 6 s): the file whose inflated body begins with bodyPrefix (only each file's first zlib piece is inflated).
// Ticket 6030: on the DLL's refusal (5997) too, on a thread of its own that is waited for 3 s at most, so that the end
// comes whatever the search does. Every search that finds its save logs "save file: '<path below the game's documents
// folder>' (<n> bytes) is the save being loaded": vp64helper's bug report zip reads that line and the reason's name.
void BeginLoad(const char* szSaveFile, const unsigned char* pHash16, const std::string& version,
               const std::string& bodyPrefix);
// A CustomMods.log line from the DLL (srv_ifaces.cpp, every line of that log). Cheap for every other line.
void OnDllLog(const char* szLogName, const char* szText);
// A load ended (direct mode: ok, or the exception's text). Logs one line when a mismatch was seen.
void EndLoad(bool bOk, const char* szWhy);
// The server ends on purpose (WriteFatalRecord): when armed (the DLL's game data mismatch) or after a deserialization
// error of the load, *pToken, *pSummary and *pReason become the mismatch's (the reason keeps the original one at its end,
// "what ended the server (code <token>)"). Not for an empty token, nor for a render module's (render-*) while the load
// has had no deserialization error (a renderer's own failure after a mismatched load that read in step); ticket 0744
// (a): after a deserialization error a render-* end is the misread's damage too. The mismatch stays armed for the whole
// session: the DLL itself says a mismatched load may corrupt the game, and the server has no "load ended" mark in remote
// mode. Returns true when it changed them.
// Ticket 5245 (fork #59), checked first: an end with the code engine-exception whose reason names kRtE_StreamRead (the
// engine's save stream threw: a read past its end) after BeginLoad, when the load's bytes are known (SetLoadBytesFn):
// the save is looked for by its first bytes (as above: newest first, at most 400 files and 6 s); when that file's body
// is cut (BodyCut) and the DLL read no more than the file's body holds, the code becomes save-incomplete, the summary
// CutSummary() and the reason names the file, its pieces and "what ended the server (code engine-exception)". One
// "save cut:" line in server.log either way. Otherwise nothing changes here and the mismatch rules apply.
bool OverrideFatal(std::string* pToken, std::string* pSummary, std::string* pReason);
// Ticket 5245: the bytes the DLL has read so far from the load's engine stream (remote mode: SrvRt::PulledBytes, set by
// srv_remote_savevariant.cpp; NULL, the default: none, the cut check is skipped). Returns their count; *prefix gets the
// first maxPrefix of them.
typedef size_t (*LoadBytesFn)(std::string* prefix, size_t maxPrefix);
void SetLoadBytesFn(LoadBytesFn pfn);
const char* const kCutCode = "save-incomplete";   // the fatal record's code of a cut save (the proxy's stage of the same name)
// Ticket 0744: the end at the DLL's first deserialization error of a load (one that BeginLoad began). The hook must not
// return (remote mode: SrvRemote::ReportAndExit); NULL (the default, direct mode): no end, the load reads on as before.
typedef void (*EndFn)(int code, const char* szWhy);
void SetEndHook(EndFn pfn);
const int kMismatchExitCode = 6;   // the exit code of that end (FatalWords' engine-exception, overridden to save-mod-mismatch)
// Armed: the DLL reported a game data mismatch in this session. *pDetail: the logged detail line.
bool Armed(std::string* pDetail);
// Ticket 5252: the save whose inflated body begins with `prefix` (FindSaveByBody's search: newest first under
// ModdedSaves and Saves, at most 400 files and 6 s, read-only), inflated whole into `body`; `file` its name (UTF-8).
// False with `why` when none is found or it does not inflate whole. Thread-safe (no state of this module): the save
// stream's read-ahead runs it on a thread of its own.
bool FindSaveBody(const std::string& prefix, std::string& file, std::string& body, std::string& why);
}  // namespace SrvSaveMods
