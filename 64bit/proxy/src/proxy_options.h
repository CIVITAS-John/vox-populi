// proxy_options.h - the parts of proxy_options.cpp that ticket 0624 tests offline (proxy/tests/options_boot/): the
// release's option set (VP64\release-options.txt of an i3 payload, ticket 0574), the text of an options file created
// with it, and the renderer guard's rule. Hand-written. SPDX-License-Identifier: GPL-3.0-or-later
//
// Why (ticket 0624, research/07-architecture-decisions/options-file.md section 7): a player who deleted VP64Options.ini
// got it re-created at the table's defaults, ServerRenderer = 0, while config.ini still held the patch's configuration
// (a D33 session): the EXE's fog of war, forests, decals and yield icons off and the server drawing nothing (the
// EXE's terrain itself is drawn: Terrain is no D33 key; live 2026-11-20). Now, in a D33 session, a missing file is
// created with the release's option set and ServerRenderer = 1; without a usable set it is not created, and the guard
// (OptionsGuard, called once by Boot in proxy_rt.cpp) refuses every D33 boot whose options say ServerRenderer = 0:
// the D125 route (no play, the D118 report and popup, vp64helper failed).
#pragma once
// The STL layout must match the other proxy TUs (see proxy_rt_logic.h).
#if defined(_MSC_VER) && !defined(_SECURE_SCL)
#define _SECURE_SCL 0
#endif
#if defined(_MSC_VER) && !defined(_HAS_ITERATOR_DEBUGGING)
#define _HAS_ITERATOR_DEBUGGING 0
#endif
#include <stddef.h>
#include <string>
#include <vector>
#include "vp64_options.h"  // ticket 5668: Vp64Opt::Options in the live path's functions

namespace ProxyOptions
{
// The set's file name in the pack's folder (vpproxy.ini x64_dir; the payload's VP64\, ticket 0574).
#define VP64_RELEASE_SET_FILE "release-options.txt"
enum { kMaxSetBytes = 64 * 1024 };

struct SetRow
{
	int id;               // Vp64Opt::Id
	std::string section;  // as the table spells it
	std::string key;      // as the table spells it
	int value;
};

// Parses the option set: one row "Section<TAB>Key<TAB>Value" per option (the format build_installer.py writes and
// install.iss reads); empty lines and lines whose first non-blank character is '#' are skipped; a UTF-8 byte order
// mark is skipped; LF or CRLF. Refused (false, *why one clause): a row that is not three tab-separated fields of a name,
// a name and a whole number (optional '-', 1 to 9 digits); [Renderer] ServerRenderer (vp64helper on sets it, as
// install.iss refuses it); a key given twice; no row at all; and, beyond install.iss (W31 of epic 0042), a key the
// options table does not have, a key in another section than its home section, or a value outside its range.
bool ParseSet(const char* text, size_t len, std::vector<SetRow>* rows, std::string* why);

// Reads and parses <dir>\release-options.txt. 1 = a usable set; 0 = no such file; -1 = unreadable, too large or
// refused by ParseSet. *path gets the file's path, *why the reason when not 1.
int ReadSet(const std::string& dir, std::vector<SetRow>* rows, std::string* path, std::string* why);

// The text of a new options file: the default file's text (Vp64Opt::DefaultFileText) with, for every row, the option's
// commented default line "; Key = <default>" replaced by "Key = <value>", and the same for ServerRenderer = 1 when
// serverRendererOn. False (*why) when an option's commented default line is not found exactly once.
bool TextWithSet(const std::vector<SetRow>& rows, bool serverRendererOn, std::string* text, std::string* why);

// Writes text to path with CREATE_NEW (never replaces a file); a half-written file is deleted. 0 = written, 1 = the
// file exists (nothing written), 2 = failed (*error = GetLastError()).
int CreateWithText(const wchar_t* path, const std::string& text, unsigned long* error);

// The guard's rule (ticket 0624): "" = the boot may go on; else one clause naming why it must not. A D33 session that
// writes server.cfg (no vpproxy.ini server_config=, which is a test's own config) and has ServerRenderer = 0 would show a
// degraded world (the game's fog of war, forests, decals and yield icons off, nothing of the server's), unless the test
// switch crashlogs\shell.helper loads the composite.
std::string GuardWhy(bool d33, const std::string& sessionWhy, bool writesServerCfg, bool helperMarker, int serverRenderer,
                     bool serverRendererFromFile, const std::string& createNote);

// The composite guard's rule (ticket 0624 item 5, MC #8762): "" = the boot may go on; else one clause naming why it
// must not. A D33 session with ServerRenderer = 1 whose product composite was refused (refused = ProxyShell::
// RefusedComposite(), "" when not) shows the same degraded world as ServerRenderer = 0: nothing would draw the server's
// picture into the game's. The same two test hooks skip it (writesServerCfg false = server_config=; helperMarker).
std::string CompositeGuardWhy(bool d33, const std::string& sessionWhy, bool writesServerCfg, bool helperMarker,
                              int serverRenderer, const std::string& refused);
}  // namespace ProxyOptions

// Ticket 5668 (D426 step 3; design: research/07-architecture-decisions/architect-2026-12-16-launcher-and-live-options.md
// 4.1; what was built: research/06-tooling-and-workflows/live-options.md section 3): the one path of a live change.
// After the boot only the proxy reads VP64Options.ini. OptionsBoot starts the watch (the values it read are revision 0);
// LiveOptionsPoll, called on the thread that calls ICvGame1::Update before each Update (proxy_update.cpp BeforeUpdate),
// looks at the file's time and size once a second, reads it when they changed, compares it with the values in force
// (vp64_ini_writer.h LiveCompare: a value that cannot be used keeps the value in force) and, when a value changed, makes
// the next revision and posts every value to the server (vp_wire.h kRt_Options, through PostLiveOptions). Ticket 5912: a
// text that would change a value counts only when two looks at least a second apart found it word for word (an editor may
// be writing it), and an empty file never counts. The menu (ticket 5669) changes a value only through LiveOptionsSet,
// which writes one line and has that value taken at the next poll. ProxyOptions() stays the values of the boot.
namespace ProxyRtInt
{
void LiveOptionsPoll();                               // GetTickCount() as the clock
void LiveOptionsPollAt(unsigned long nowMs);          // the same with a given clock (the offline test)
// Ticket 5954: a disk that does not answer must not hold the game. LiveOptionsLook makes one look at the file's time and size
// and keeps the result for the poll; one thread only (the log's writer thread, every 0.5 s); no lock, no log line.
// LiveOptionsLooksElsewhere(true): the poll makes no look of its own and takes those results; false (as at the start, and
// without a writer thread): it looks itself once a second. Always direct: the poll after LiveOptionsSet, and
// LiveOptionsBeforeLoad; both hold the options' lock, so the menu can still wait for the disk there.
void LiveOptionsLook();
void LiveOptionsLooksElsewhere(bool on);
// Writes key = value into the file (one line; vp64_ini_writer.h WriteOption); the next poll puts this value in force,
// whatever else the file holds then. false: not written (*why: unknown option, unusable value, no file, an empty file while
// values from the file are in force, unwritable file); the value in force stays. Any thread. A value the file already gives
// is true with nothing written.
bool LiveOptionsSet(const char* key, const char* value, std::string* why);
// The values in force and their revision (0 = the boot's). Any thread.
void LiveOptionsValues(Vp64Opt::Options* out, unsigned* revision);
// Ticket 5732: before a game is started or loaded (proxy_terrainpool.cpp, before ICvGame1::Init or ::Read is forwarded; the
// EXE's main thread). Looks at the file now, because no ICvGame1::Update, and so no poll, runs in the menu or under the load
// screen; sends a revision the server does not have yet; then has the options that count from the next load taken on both
// sides (proxy_live_apply.h ProxyLiveBeforeLoad). The file unchanged and no such option waiting: one look at the file's time
// and size, nothing else. A hand edit no poll has taken: a second look one second later (ticket 5912). What the proxy itself applies at once stays due for the next poll. *newest: the values of that look
// (the boot's when no file is watched), for what else of the proxy acts before a load.
void LiveOptionsBeforeLoad(const char* trigger, Vp64Opt::Options* newest);
// Posts one message on the calling thread's channel (proxy_update.cpp; a stub in the offline test). false: not posted,
// *why says why; the poll sends it again at the next call.
bool PostLiveOptions(const unsigned char* p, unsigned n, std::string* why);

// Ticket 5734: what the VP64 table (proxy_vp64_menu.cpp, the in-game menu's way into the proxy) needs of the boot and of
// the pack, read only. A value the menu changes goes through LiveOptionsSet above, never through this.
struct MenuSource
{
	std::string packDir;                    // the pack's folder of the last OptionsBoot (its x64Dir, UTF-8); "" before it
	std::string file;                       // the options file that is watched (UTF-8); "" = none (LiveOptionsSet refuses)
	int setState;                           // ProxyOptions::ReadSet of packDir, made by this call: 1, 0 or -1
	std::vector<ProxyOptions::SetRow> set;  // the release's option set (setState 1), else empty
	std::string setPath, setWhy;            // ReadSet's
	Vp64Opt::Options boot;                  // the values the boot read (ProxyOptions())
};
void OptionsMenuSource(MenuSource* out);
}  // namespace ProxyRtInt
