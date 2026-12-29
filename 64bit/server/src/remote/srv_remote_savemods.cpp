// srv_remote_savemods.cpp - ticket 0681: a save loaded with a different set of mods, told to the player (see the header).
// Knowledge base: research/03-dll-engine-boundary/save-mod-mismatch.md.
#include "srv_remote_savemods.h"
#include "srv_civ5save.h"
#include "../common/sqlite_api.h"
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <exception>
#include <memory>
#include <string>
#include <vector>

// BEGIN 0681 PURE (server/tests/tools/test_save_mod_mismatch.py compiles this block on its own: standard C++ only, the
// header's Mod type)
namespace SrvSaveMods
{
namespace pure
{
inline std::string Lower(std::string s)
{
	for(size_t i = 0; i < s.size(); ++i)
		if(s[i] >= 'A' && s[i] <= 'Z')
			s[i] = (char)(s[i] - 'A' + 'a');
	return s;
}
// The text between "<key>[" and the next ']' after pos; "" when absent.
inline std::string Bracket(const std::string& t, const char* key)
{
	const size_t k = t.find(key);
	if(k == std::string::npos)
		return std::string();
	const size_t a = t.find('[', k);
	const size_t b = a == std::string::npos ? std::string::npos : t.find(']', a);
	if(b == std::string::npos || b - a > 80)
		return std::string();
	return t.substr(a + 1, b - a - 1);
}
inline std::string ModText(const Mod& m)
{
	char v[32];
	snprintf(v, sizeof(v), " v%u", m.version);
	return (m.name.empty() ? m.id : m.name) + v;
}
}  // namespace pure

bool ParseHashLine(const std::string& text, std::string* saveHash, std::string* gameHash)
{
	if(text.find("Save data hash mismatch") == std::string::npos)
		return false;
	const std::string s = pure::Bracket(text, "Save Hash"), g = pure::Bracket(text, "Game Hash");
	if(saveHash)
		*saveHash = s.empty() ? "(not in the line)" : s;
	if(gameHash)
		*gameHash = g.empty() ? "(not in the line)" : g;
	return true;
}

std::string HashText(const unsigned char* p)
{
	char sz[64];
	unsigned int w[4];
	for(int i = 0; i < 4; ++i)
		w[i] = (unsigned)p[4 * i] | (unsigned)p[4 * i + 1] << 8 | (unsigned)p[4 * i + 2] << 16 | (unsigned)p[4 * i + 3] << 24;
	snprintf(sz, sizeof(sz), "0x%08x-0x%08x-0x%08x-0x%08x", w[0], w[1], w[2], w[3]);
	return sz;
}

std::string DescribeMods(const std::vector<Mod>& header, bool headerKnown, const std::vector<Mod>& active, bool activeKnown)
{
	std::string o;
	if(headerKnown)
	{
		o += "the save's header lists " + std::to_string(header.size()) + (header.size() == 1 ? " mod" : " mods");
		for(size_t i = 0; i < header.size(); ++i)
			o += (i ? ", " : ": ") + pure::ModText(header[i]);
	}
	else
		o += "the save's header was not read";
	if(!activeKnown)
		return o + "; the active mods could not be read";
	o += "; active now: " + std::to_string(active.size());
	for(size_t i = 0; i < active.size(); ++i)
		o += (i ? ", " : ": ") + pure::ModText(active[i]);
	if(headerKnown)
	{
		std::string d;
		for(size_t i = 0; i < header.size(); ++i)
		{
			const std::string id = pure::Lower(header[i].id);
			const Mod* a = NULL;
			for(size_t j = 0; j < active.size() && !a; ++j)
				if(active[j].id == id)
					a = &active[j];
			if(!a)
				d += (d.empty() ? "" : ", ") + std::string("only in the save: ") + pure::ModText(header[i]);
			else if(a->version != header[i].version)
			{
				char v[64];
				snprintf(v, sizeof(v), " (save v%u, active v%u)", header[i].version, a->version);
				d += (d.empty() ? "" : ", ") + std::string("another version: ") + (a->name.empty() ? a->id : a->name) + v;
			}
		}
		for(size_t j = 0; j < active.size(); ++j)
		{
			if(active[j].affectsSaves == 0)
				continue;
			bool in = false;
			for(size_t i = 0; i < header.size() && !in; ++i)
				in = pure::Lower(header[i].id) == active[j].id;
			if(!in)
				d += (d.empty() ? "" : ", ") + std::string("only active: ") + pure::ModText(active[j]);
		}
		o += "; difference in the mods a save lists: " + (d.empty() ? std::string("none") : d);
	}
	std::string never;
	for(size_t j = 0; j < active.size(); ++j)
		if(active[j].affectsSaves == 0)
			never += (never.empty() ? "" : ", ") + pure::ModText(active[j]);
	if(!never.empty())
		o += "; active mods that saves never list (AffectsSavedGames = 0): " + never;
	o += "; a mod with AffectsSavedGames = 0 is not written into a save's header, so a save made with another set of such "
	     "mods looks the same there, while the game data differ";
	return o;
}

std::string PlayerSummary()
{
	return "This save was made with a different set of mods (or mod versions) than the mods active now, so the game "
	       "could not load it; this is not a failure of the 64-bit patch, and the same save fails in Vox Populi without "
	       "the patch too. Load the save with the mods it was made with.";
}

// Ticket 5245 (fork #59): see the header. The game's last piece ends on the empty stored block of its Z_SYNC_FLUSH.
bool BodyCut(const std::string& file, const std::vector<std::pair<size_t, size_t> >& pieces, std::string* pDetail)
{
	static const unsigned char kSync[4] = {0x00, 0x00, 0xFF, 0xFF};
	size_t total = 0, lastAt = 0, lastLen = 0;
	bool have = false;
	for(size_t i = 0; i < pieces.size(); ++i)
	{
		if(pieces[i].second == 0 || pieces[i].first > file.size() || pieces[i].second > file.size() - pieces[i].first)
			continue;   // an empty piece, or one past the file's end (Civ5Split gives neither)
		total += pieces[i].second;
		lastAt = pieces[i].first;
		lastLen = pieces[i].second;
		have = true;
	}
	bool synced = have && lastLen >= 4;
	for(size_t i = 0; synced && i < 4; ++i)
		synced = (unsigned char)file[lastAt + lastLen - 4 + i] == kSync[i];
	if(pDetail)
	{
		char sz[256];
		snprintf(sz, sizeof(sz), "%zu compressed piece%s, %zu bytes, the last one %zu bytes long%s, %s", pieces.size(),
		         pieces.size() == 1 ? "" : "s", total, lastLen, lastLen == 65536 ? " (a full piece)" : "",
		         !have ? "no piece in the file"
		               : synced ? "ending on the zlib sync flush 00 00 FF FF (the game finished writing it)"
		                        : "NOT ending on the zlib sync flush 00 00 FF FF (the game stopped while writing it)");
		*pDetail = sz;
	}
	return have && !synced;
}

std::string CutSummary()
{
	return "This save file is incomplete: the game stopped while it was writing this save, so the file holds only the "
	       "start of the game's data, and no version of the game can load it, with or without the 64-bit patch. Load an "
	       "earlier save.";
}

// Ticket 5997: see the header (kRefusalText).
const char* RefusedCode(Refusal r) { return r == kRefusedOlder ? "save-refused" : "save-refused-count"; }

Refusal ParseRefusal(const std::string& text)
{
	const auto squeeze = [](const std::string& s) {
		std::string o;
		for(size_t i = 0; i < s.size(); ++i)
			if(!strchr(" \t\r\n", s[i]))
				o += s[i];
		return pure::Lower(o);
	};
	const std::string t = squeeze(text);
	if(t.find(squeeze(kRefusalText)) == std::string::npos)
		return kNotRefused;
	return t.find("olderversion") != std::string::npos ? kRefusedOlder : kRefusedOther;
}

std::string RefusedSummary(Refusal r)
{
	// The popup's second line; the first is vp64helper's (kSaveRefusedHead, kSaveRefusedCountHead)
	return r == kRefusedOlder ? "Load a save made with the installed version. To go on with this game, install the older "
	                            "VP64 version that made it."
	                          : "Load a save made with the installed version, or install the version that made this save.";
}
}  // namespace SrvSaveMods
// END 0681 PURE

// The server's log and clock (srv_common.h; declared here so that server/tests/remote/test_savemods.py compiles this file
// without the DLL's headers, as srv_dll_fatal.cpp does)
void SrvLog(const char* szFormat, ...);
double SrvNow();

namespace SrvExeCrash
{
typedef bool (*FatalOverrideFn)(std::string* pToken, std::string* pSummary, std::string* pReason);
extern FatalOverrideFn g_pfnFatalOverride;  // defined in srv_exe_crash.cpp (WriteFatalRecord calls it when set)
}  // namespace SrvExeCrash

namespace SrvSaveMods
{
namespace
{
SRWLOCK s_lock = SRWLOCK_INIT;
bool s_bArmed = false;
std::string s_strDetail;          // the armed detail line
double s_tLoad = -1;              // SrvNow() at BeginLoad
std::string s_strFile;            // the save's file name (no folder)
std::string s_strBodyHash;        // the body's hash, "" when not read
std::string s_strVersion;         // the body's gamecore version string
std::vector<Mod> s_header, s_active;
bool s_bHeader = false, s_bActive = false;
std::string s_strHeaderWhy, s_strActiveWhy;
int s_nSentinel = 0;              // "Deserialization Error" lines since BeginLoad
std::string s_strPrefix;          // the body's first bytes (to find the save in remote mode)
EndFn s_pfnEnd = NULL;            // ticket 0744: the end at the first deserialization error (remote mode); NULL: none
Refusal s_refused = kNotRefused;  // ticket 5997: the DLL refused this load's save
bool s_bEnding = false;           // ticket 0744: that end is under way (its fatal record names it)
LoadBytesFn s_pfnLoadBytes = NULL;  // ticket 5245: the load's bytes read so far (remote mode); NULL: no cut check
const size_t kCutPrefix = 65536;  // ticket 5245: the load's first bytes the save is looked for by (game bodies compress
                                  // 4 to 20 times, so a first piece of 65,536 compressed bytes inflates to more)

// Ticket 0920: the system's ANSI code page (the EXE's CP_ACP); this process's own CP_ACP is UTF-8 (its manifest).
UINT SystemAnsiCodePage()
{
	UINT cp = 0;
	if(GetLocaleInfoW(LOCALE_SYSTEM_DEFAULT, LOCALE_IDEFAULTANSICODEPAGE | LOCALE_RETURN_NUMBER,
	                  reinterpret_cast<LPWSTR>(&cp), sizeof(cp) / sizeof(wchar_t)) == 0 || cp == 0)
		cp = 1252;
	return cp;
}

std::wstring Wide(const char* s)
{
	if(!s || !*s)
		return std::wstring();
	// Ticket 0920: UTF-8 (FindSaveByBody's file, server.exe's code page); a name that is not valid UTF-8 came from the EXE
	// in its own code page (the pregame's load file name) and is read in the system's ANSI code page, which is the EXE's
	// (CP_ACP is UTF-8 in this process, so it comes from the system locale: SystemAnsiCodePage).
	UINT cp = CP_UTF8;
	DWORD fl = MB_ERR_INVALID_CHARS;
	int n = MultiByteToWideChar(cp, fl, s, -1, NULL, 0);
	if(n <= 0)
	{
		cp = SystemAnsiCodePage();
		fl = 0;
		n = MultiByteToWideChar(cp, fl, s, -1, NULL, 0);
	}
	std::wstring w((size_t)(n > 0 ? n : 1), L'\0');
	if(n > 0)
		MultiByteToWideChar(cp, fl, s, -1, &w[0], n);
	w.resize(wcslen(w.c_str()));
	return w;
}

std::string Utf8(const std::wstring& w)
{
	if(w.empty())
		return std::string();
	const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), NULL, 0, NULL, NULL);
	std::string s((size_t)(n > 0 ? n : 0), '\0');
	if(n > 0)
		WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, NULL, NULL);
	return s;
}

// The header's mods of the save file (read-only, its first 1 MiB at most: the header is under 2 KiB in every save seen).
bool ReadHeaderMods(const std::wstring& file, std::vector<Mod>& out, std::string& why)
{
	out.clear();
	if(file.empty())
		return why = "no save file name (the pregame's loadFileName is empty)", false;
	HANDLE h = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
	                       NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	if(h == INVALID_HANDLE_VALUE)
		return why = "the save file could not be opened (error " + std::to_string(GetLastError()) + ")", false;
	std::string data(1 << 20, '\0');
	DWORD got = 0;
	const BOOL ok = ReadFile(h, &data[0], (DWORD)data.size(), &got, NULL);
	CloseHandle(h);
	if(!ok)
		return why = "the save file could not be read", false;
	data.resize(got);
	Civ5SaveHeader hd;
	size_t end = 0;
	if(!Civ5ParseHeader(data, hd, end, why))
		return false;
	for(size_t i = 0; i < hd.mods.size(); ++i)
	{
		Mod m;
		m.id = pure::Lower(hd.mods[i].id);
		m.version = hd.mods[i].version;
		m.name = hd.mods[i].name;
		m.affectsSaves = 1;
		out.push_back(m);
	}
	return true;
}

// <Documents>\My Games\Sid Meier's Civilization 5\cache\Civ5ModsDatabase.db (C5_DOCUMENTS overrides the Documents folder,
// as srv_residency_source.cpp ModFolders does).
std::wstring ModsDbPath()
{
	std::wstring docs;
	wchar_t env[MAX_PATH * 2];
	const DWORD n = GetEnvironmentVariableW(L"C5_DOCUMENTS", env, MAX_PATH * 2);
	if(n > 0 && n < MAX_PATH * 2)
		docs.assign(env, n);
	else
	{
		typedef HRESULT(WINAPI * PFN)(HWND, int, HANDLE, DWORD, LPWSTR);
		HMODULE sh = LoadLibraryW(L"shell32.dll");
		PFN f = sh ? (PFN)GetProcAddress(sh, "SHGetFolderPathW") : NULL;
		wchar_t w[MAX_PATH];
		if(f && f(NULL, 0x0005 /* CSIDL_PERSONAL */, NULL, 0, w) == S_OK)
			docs = w;
	}
	if(docs.empty())
		return std::wstring();
	return docs + L"\\My Games\\Sid Meier's Civilization 5\\cache\\Civ5ModsDatabase.db";
}

// The activated mods with their names and AffectsSavedGames, read-only, through the one SQLite binder of ticket 5172
// (server/src/common/sqlite_api.h: the bundled amalgamation; before 5172 System32's winsqlite3.dll, which Proton 10.0
// lacks, K56).
bool ReadActiveMods(std::vector<Mod>& out, std::string& why)
{
	out.clear();
	const c5sqlite::Api& a = c5sqlite::Get();
	if(!a.ok)
		return why = "SQLite is not available: " + a.why, false;
	const auto open = a.open_v2;
	const auto close = a.close;
	const auto prepare = a.prepare_v2;
	const auto step = a.step;
	const auto finalize = a.finalize;
	const auto text = a.column_text;
	const auto i64 = a.column_int64;
	const std::wstring path = ModsDbPath();
	if(path.empty() || GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES)
		return why = "cache\\Civ5ModsDatabase.db not found", false;
	sqlite3* db = NULL;
	if(open(Utf8(path).c_str(), &db, c5sqlite::kOpenReadOnly, NULL) != 0)
	{
		if(db)
			close(db);
		return why = "cache\\Civ5ModsDatabase.db could not be opened read-only", false;
	}
	sqlite3_stmt* st = NULL;
	const char* q = "SELECT m.ModID, m.Version, (SELECT p.Value FROM ModProperties p WHERE p.ModID = m.ModID AND p.Version = "
	                "m.Version AND p.Name = 'Name'), (SELECT p.Value FROM ModProperties p WHERE p.ModID = m.ModID AND "
	                "p.Version = m.Version AND p.Name = 'AffectsSavedGames') FROM Mods m WHERE m.Activated = 1 ORDER BY "
	                "m.RowID";
	if(prepare(db, q, -1, &st, NULL) != 0 || !st)
	{
		close(db);
		return why = "the query of Mods and ModProperties failed", false;
	}
	while(step(st) == 100 /* SQLITE_ROW */)
	{
		Mod md;
		const unsigned char* id = text(st, 0);
		const unsigned char* nm = text(st, 2);
		const unsigned char* af = text(st, 3);
		md.id = pure::Lower(id ? (const char*)id : "?");
		md.version = (unsigned int)i64(st, 1);
		md.name = nm ? (const char*)nm : "";
		md.affectsSaves = af ? (atoi((const char*)af) != 0 ? 1 : 0) : -1;
		out.push_back(md);
	}
	finalize(st);
	close(db);
	return true;
}

// <Documents>\My Games\Sid Meier's Civilization 5 (C5_DOCUMENTS overrides the Documents folder).
std::wstring CivUserDir()
{
	const std::wstring db = ModsDbPath();
	const size_t cut = db.rfind(L"\\cache\\");
	return cut == std::wstring::npos ? std::wstring() : db.substr(0, cut);
}

struct SaveFile
{
	std::wstring path;
	FILETIME mtime;
};

void ListSaves(const std::wstring& dir, std::vector<SaveFile>& out, int depth)
{
	if(depth > 4 || out.size() > 2000)
		return;
	WIN32_FIND_DATAW fd;
	HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
	if(h == INVALID_HANDLE_VALUE)
		return;
	do
	{
		const std::wstring n = fd.cFileName;
		if(n == L"." || n == L"..")
			continue;
		if(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
		{
			if(!(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
				ListSaves(dir + L"\\" + n, out, depth + 1);
		}
		else if(n.size() > 9 && _wcsicmp(n.c_str() + n.size() - 9, L".Civ5Save") == 0 && fd.nFileSizeHigh == 0 &&
		        fd.nFileSizeLow < 200u * 1024 * 1024)
		{
			SaveFile s;
			s.path = dir + L"\\" + n;
			s.mtime = fd.ftLastWriteTime;
			out.push_back(s);
		}
	} while(FindNextFileW(h, &fd));
	FindClose(h);
}

// The save whose inflated body begins with `prefix` (remote mode: the DLL's pregame has no file name). Read-only:
// each file is read whole (the container's pieces are found from its end), only its first zlib piece inflated.
// pAbandoned (ticket 6030): nobody waits for the answer any more once it is not 0: the search stops and logs nothing.
bool FindSaveByBody(const std::string& prefix, std::wstring& found, std::string& why, volatile LONG* pAbandoned = NULL)
{
	const std::wstring civ = CivUserDir();
	if(civ.empty())
		return why = "no Documents folder", false;
	std::vector<SaveFile> files;
	ListSaves(civ + L"\\ModdedSaves", files, 0);
	ListSaves(civ + L"\\Saves", files, 0);
	std::sort(files.begin(), files.end(), [](const SaveFile& a, const SaveFile& b) {
		return CompareFileTime(&a.mtime, &b.mtime) > 0;
	});
	const double t0 = SrvNow();
	size_t n = 0;
	for(; n < files.size() && n < 400 && SrvNow() - t0 < 6.0; ++n)
	{
		if(pAbandoned && *pAbandoned)
			return why = "abandoned", false;
		std::string data, w, body;
		if(!Civ5ReadFile(Utf8(files[n].path).c_str(), data))
			continue;
		Civ5SaveParts parts;
		if(!Civ5Split(data, parts, w) || parts.pieces.empty())
			continue;
		parts.pieces.resize(1);
		if(!Civ5Inflate(data, parts, body, w) && body.size() < prefix.size())
			continue;
		if(body.size() >= prefix.size() && body.compare(0, prefix.size(), prefix) == 0)
		{
			if(pAbandoned && *pAbandoned)
				return why = "abandoned", false;
			found = files[n].path;
			// Ticket 6030: which file it is, for the bug report zip: below the game's documents folder, never the full path
			SrvLog("save file: '%s' (%zu bytes) is the save being loaded, found by its first %zu bytes (ticket 6030)",
			       Utf8(found.substr(civ.size() + 1)).c_str(), data.size(), prefix.size());
			return true;
		}
	}
	char sz[160];
	snprintf(sz, sizeof(sz), "no save under ModdedSaves or Saves begins with the loaded body (%zu of %zu files read, %.1f s)",
	         n, files.size(), SrvNow() - t0);
	return why = sz, false;
}

// Ticket 6030: FindSaveByBody for the DLL's refusal, whose end must come whatever the search does: on a thread of its own,
// waited for kFindWaitMs. A search that is not back by then, that threw, or that read bad memory (the structured guard of
// srv_lua_stale.cpp's ProtectedGet) counts as "not found", and why says so. One that is not back is told so (abandoned): it
// logs nothing any more and ends at its next file; the server's end (TerminateProcess) does not wait for it.
const DWORD kFindWaitMs = 3000;
struct BoundedFind
{
	std::string prefix, why;
	std::wstring path;
	bool ok = false;
	volatile LONG abandoned = 0;
};
void SearchInto(BoundedFind* r)
{
	try
	{
		r->ok = FindSaveByBody(r->prefix, r->path, r->why, &r->abandoned);
	}
	catch(const std::exception& e)
	{
		r->ok = false;
		r->why = std::string("the search for the save failed: ") + e.what();
	}
	catch(...)
	{
		r->ok = false;
		r->why = "the search for the save failed";
	}
}
int SearchAvFilter(DWORD code)
{
	return code == EXCEPTION_ACCESS_VIOLATION || code == EXCEPTION_IN_PAGE_ERROR ? EXCEPTION_EXECUTE_HANDLER
	                                                                              : EXCEPTION_CONTINUE_SEARCH;
}
// No C++ object lives in this frame. False when the search faulted (what it held is not freed; the server ends next).
bool SearchGuarded(BoundedFind* r)
{
	__try
	{
		SearchInto(r);
	}
	__except(SearchAvFilter(GetExceptionCode()))
	{
		return false;
	}
	return true;
}
DWORD WINAPI BoundedFindThread(LPVOID p)
{
	// the thread's own hold on the result: the waiter may have gone on
	const std::unique_ptr<std::shared_ptr<BoundedFind> > f(static_cast<std::shared_ptr<BoundedFind>*>(p));
	return SearchGuarded(f->get()) ? 0 : 1;
}
bool FindSaveBounded(const std::string& prefix, std::wstring& found, std::string& why)
{
	const std::shared_ptr<BoundedFind> f = std::make_shared<BoundedFind>();
	f->prefix = prefix;
	std::unique_ptr<std::shared_ptr<BoundedFind> > arg(new std::shared_ptr<BoundedFind>(f));
	const HANDLE h = CreateThread(NULL, 0, &BoundedFindThread, arg.get(), 0, NULL);
	if(!h)
		return why = "the search for the save could not start", false;
	arg.release();   // the thread's
	const DWORD w = WaitForSingleObject(h, kFindWaitMs);
	DWORD faulted = 0;
	GetExitCodeThread(h, &faulted);
	CloseHandle(h);
	if(w != WAIT_OBJECT_0)
	{
		InterlockedExchange(&f->abandoned, 1);   // f stays the thread's
		return why = "the search for the save did not end within 3 s", false;
	}
	if(faulted)
		return why = "the search for the save read bad memory", false;   // f's fields may be half written
	why = f->why;
	found = f->path;
	return f->ok;
}

std::string FileName(const char* sz)
{
	if(!sz)
		return std::string();
	const char* p = sz;
	for(const char* q = sz; *q; ++q)
		if(*q == '\\' || *q == '/')
			p = q + 1;
	return p;
}
}  // namespace

void BeginLoad(const char* szSaveFile, const unsigned char* pHash16, const std::string& version,
               const std::string& bodyPrefix)
{
	std::vector<Mod> header, active;
	std::string hw, aw;
	const bool bH = ReadHeaderMods(Wide(szSaveFile), header, hw);
	const bool bA = ReadActiveMods(active, aw);
	AcquireSRWLockExclusive(&s_lock);
	s_tLoad = SrvNow();
	s_strFile = FileName(szSaveFile);
	s_strBodyHash = pHash16 ? HashText(pHash16) : std::string();
	s_strVersion = version;
	s_header = header;
	s_active = active;
	s_bHeader = bH;
	s_bActive = bA;
	s_strHeaderWhy = hw;
	s_strActiveWhy = aw;
	s_strPrefix = bodyPrefix.substr(0, 4096);
	s_nSentinel = 0;
	s_refused = kNotRefused;
	ReleaseSRWLockExclusive(&s_lock);
	std::string line = DescribeMods(header, bH, active, bA);
	if(!bH)
		line += " (the header: " + hw + ")";
	if(!bA)
		line += " (the active mods: " + aw + ")";
	const std::string fname = FileName(szSaveFile);
	SrvLog("save mods: load of '%s' (body version \"%s\", game data hash %s): %s (ticket 0681)",
	       fname.empty() ? "(no file name)" : fname.c_str(), version.c_str(),
	       pHash16 ? HashText(pHash16).c_str() : "(not read)", line.c_str());
}

void OnDllLog(const char* szLogName, const char* szText)
{
	if(!szText || !szLogName || _stricmp(szLogName, "custommods.log") != 0)
		return;
	if(const Refusal refused = ParseRefusal(szText))
	{
		// Ticket 5997: the DLL has said that it will not load this save and ends the process when this call returns. End
		// first, on this thread, with the reason on record.
		AcquireSRWLockExclusive(&s_lock);
		const bool first = s_tLoad >= 0 && s_refused == kNotRefused;
		if(first)
			s_refused = refused;
		const EndFn end = first ? s_pfnEnd : NULL;
		std::string file = s_strFile;
		const std::string prefix = s_strPrefix, version = s_strVersion;
		ReleaseSRWLockExclusive(&s_lock);
		if(!first)
			return;
		// Ticket 6030: remote mode has no file name; the player's report and the bug report zip need it
		std::string note;
		if(file.empty() && prefix.size() >= 64)
		{
			const double t0 = SrvNow();
			std::wstring path;
			std::string fw;
			try
			{
				if(FindSaveBounded(prefix, path, fw))
				{
					char sz[120];
					snprintf(sz, sizeof(sz), " (found by its body among the saves in %.2f s)", SrvNow() - t0);
					file = Utf8(path.substr(path.find_last_of(L"\\/") + 1));
					note = sz;
				}
				else
					note = " (" + fw + ")";
			}
			catch(...)
			{
				note = " (the search for the save failed)";
			}
		}
		const std::string what = "save '" + (file.empty() ? std::string("(no file name)") : file) + "'" + note +
		                         ", body version \"" + version + "\"";
		const std::string why = std::string(RefusedCode(refused)) + ": the game's DLL refuses the save (" + what + "): " + szText;
		SrvLog("save mods: LOUD: %s (ticket 5997)", why.c_str());
		if(end)
			end(kMismatchExitCode, why.c_str());
		return;
	}
	if(strstr(szText, "Deserialization Error"))
	{
		AcquireSRWLockExclusive(&s_lock);
		const int n = ++s_nSentinel;
		const bool armed = s_bArmed;
		const bool loading = s_tLoad >= 0;
		const EndFn end = n == 1 && loading ? s_pfnEnd : NULL;
		if(end)
			s_bEnding = true;
		char sz[160];
		snprintf(sz, sizeof(sz), "%.1f s after the save's read began", loading ? SrvNow() - s_tLoad : 0.0);
		const std::string where = std::string(sz) + "; save '" + (s_strFile.empty() ? std::string("(no file name)") : s_strFile) +
		                          "', body version \"" + s_strVersion + "\"";
		ReleaseSRWLockExclusive(&s_lock);
		if(n != 1)
			return;
		SrvLog("save mods: the DLL reports a deserialization error (a sentinel of the save did not match)%s (ticket 0681)",
		       armed ? " after the game data mismatch" : "");
		if(!end)
		{
			if(!loading)
				SrvLog("save mods: that deserialization error came before any save's read began: the server does not end "
				       "on it (ticket 0744)");
			return;
		}
		// Ticket 0744 (K31, the MC's ruling (c)): the DLL's read is out of step with the save; reading on only damages
		// memory (K31) or runs off the stream's end (K29). End now, on this thread, inside the DLL's log call.
		const std::string why = "save-mod-mismatch: the game's DLL reports a deserialization error in the save's read (" +
		                        where + (armed ? ", after the game data mismatch" : "") +
		                        "): its read is out of step with the save, so the server ends before the misread can "
		                        "damage its memory";   // ticket 0744, K31
		SrvLog("save mods: LOUD: the server ends at the DLL's first deserialization error of the load (exit %d, code "
		       "save-mod-mismatch)",   // ticket 0744
		       kMismatchExitCode);
		end(kMismatchExitCode, why.c_str());
		return;   // only when the hook returned (it must not)
	}
	std::string sh, gh;
	if(!strstr(szText, "Save data hash mismatch") || !ParseHashLine(szText, &sh, &gh))
		return;
	// Remote mode: no file name from the pregame; find the save by its body's first bytes (read-only)
	AcquireSRWLockShared(&s_lock);
	const bool bFind = !s_bHeader && s_strFile.empty() && s_strPrefix.size() >= 64;
	const std::string prefix = s_strPrefix;
	ReleaseSRWLockShared(&s_lock);
	std::string findNote;
	if(bFind)
	{
		const double t0 = SrvNow();
		std::wstring path;
		std::string fw, hw;
		std::vector<Mod> header;
		if(FindSaveByBody(prefix, path, fw))
		{
			const bool bH = ReadHeaderMods(path, header, hw);
			char sz[120];
			snprintf(sz, sizeof(sz), " (found by its body among the saves in %.2f s)", SrvNow() - t0);
			findNote = sz;
			AcquireSRWLockExclusive(&s_lock);
			s_strFile = Utf8(path.substr(path.find_last_of(L"\\/") + 1));
			s_header = header;
			s_bHeader = bH;
			s_strHeaderWhy = hw;
			ReleaseSRWLockExclusive(&s_lock);
		}
		else
			findNote = " (" + fw + ")";
	}
	AcquireSRWLockExclusive(&s_lock);
	char sz[160];
	snprintf(sz, sizeof(sz), "%.1f s after the save's read began", s_tLoad >= 0 ? SrvNow() - s_tLoad : 0.0);
	std::string d = "the game's DLL reports that the save's game data hash [" + sh + "] differs from the running game's [" +
	                gh + "] (" + sz + "; save '" + (s_strFile.empty() ? std::string("(no file name)") : s_strFile) + "'" +
	                findNote + ", body version \"" + s_strVersion + "\"): the save was made with other mods or mod versions than the "
	                "active ones (the mods change the game's rules tables); " +
	                DescribeMods(s_header, s_bHeader, s_active, s_bActive);
	if(!s_bHeader && !s_strHeaderWhy.empty())
		d += " (the header: " + s_strHeaderWhy + ")";
	if(!s_bActive && !s_strActiveWhy.empty())
		d += " (the active mods: " + s_strActiveWhy + ")";
	s_bArmed = true;
	s_strDetail = d;
	ReleaseSRWLockExclusive(&s_lock);
	SrvLog("save mods: LOUD: %s; the DLL loads on and may fail or play a corrupted game (ticket 0681)", d.c_str());
}

void EndLoad(bool bOk, const char* szWhy)
{
	AcquireSRWLockShared(&s_lock);
	const bool armed = s_bArmed;
	const int n = s_nSentinel;
	ReleaseSRWLockShared(&s_lock);
	if(!armed)
		return;
	SrvLog("save mods: the load after the game data mismatch %s%s%s; deserialization errors %d (ticket 0681)",
	       bOk ? "ended" : "FAILED", szWhy && *szWhy ? ": " : "", szWhy ? szWhy : "", n);
}

namespace
{
// Ticket 5245 (fork #59): an end by a read past the end of the load's engine stream, when the loaded save is a cut file
// (see OverrideFatal in the header). Read-only; runs only on that end, never on a healthy load.
bool OverrideCut(std::string* pToken, std::string* pSummary, std::string* pReason)
{
	if(!pToken || *pToken != "engine-exception" || !pReason || pReason->find("kRtE_StreamRead") == std::string::npos)
		return false;
	AcquireSRWLockShared(&s_lock);
	const bool loading = s_tLoad >= 0;
	const LoadBytesFn bytes = s_pfnLoadBytes;
	ReleaseSRWLockShared(&s_lock);
	if(!loading || !bytes)
		return false;
	const double t0 = SrvNow();
	std::string prefix;
	const size_t read = bytes(&prefix, kCutPrefix);
	if(prefix.size() < 64)
	{
		SrvLog("save cut: the load's stream ended after %zu bytes, too few to find its save by (ticket 5245)", read);
		return false;
	}
	std::wstring path;
	std::string fw;
	if(!FindSaveByBody(prefix, path, fw))
	{
		SrvLog("save cut: the load's stream ended after %zu bytes; its save was not found (%s); the end keeps its code "
		       "(ticket 5245)", read, fw.c_str());
		return false;
	}
	const std::string name = Utf8(path.substr(path.find_last_of(L"\\/") + 1));
	std::string data, w, body, detail;
	Civ5SaveParts parts;
	if(!Civ5ReadFile(Utf8(path).c_str(), data) || !Civ5Split(data, parts, w))
	{
		SrvLog("save cut: the load's save '%s' could not be read again (%s); the end keeps its code (ticket 5245)",
		       name.c_str(), w.empty() ? "read failed" : w.c_str());
		return false;
	}
	const bool cut = BodyCut(data, parts.pieces, &detail);
	// The body the file holds: the DLL of a load of THIS file cannot have read more (inflating a cut stream gives what
	// its whole blocks hold; the engine's stream gives no more)
	const bool inflated = Civ5Inflate(data, parts, body, w);
	char sz[400];
	snprintf(sz, sizeof(sz), "the save '%s' (found by the load's first %zu bytes among the saves in %.2f s; %zu bytes): "
	         "%s; its body inflates to %zu bytes%s, the DLL read %zu of them before the read past the end",
	         name.c_str(), prefix.size(), SrvNow() - t0, data.size(), detail.c_str(), body.size(),
	         inflated ? "" : " (inflate stopped early)", read);
	if(!cut || read > body.size())
	{
		SrvLog("save cut: %s; %s: the end keeps its code (ticket 5245)", sz,
		       !cut ? "not cut" : "the DLL read more than this file holds, so it is not the loaded save");
		return false;
	}
	SrvLog("save cut: LOUD: %s: the save file is incomplete, the game stopped while writing it; code %s (ticket 5245)", sz,
	       kCutCode);
	const std::string was = *pToken;
	*pToken = kCutCode;
	if(pSummary)
		*pSummary = CutSummary();
	*pReason = std::string(kCutCode) + ": " + sz + ": the save file is incomplete (the game stopped while it was writing "
	           "it), so no build can load it; what ended the server (code " + was + "): " + *pReason;
	return true;
}
}  // namespace

bool OverrideFatal(std::string* pToken, std::string* pSummary, std::string* pReason)
{
	// Ticket 5997: first of all. A save of an older version often has other game data too; the mods are not its reason.
	AcquireSRWLockShared(&s_lock);
	const Refusal refused = s_refused;
	ReleaseSRWLockShared(&s_lock);
	if(refused != kNotRefused && pToken && !pToken->empty())
	{
		*pToken = RefusedCode(refused);
		if(pSummary)
			*pSummary = RefusedSummary(refused);
		return true;   // the reason is OnDllLog's
	}
	if(OverrideCut(pToken, pSummary, pReason))
		return true;
	AcquireSRWLockShared(&s_lock);
	const bool armed = s_bArmed;
	std::string d = s_strDetail;
	const int n = s_nSentinel;
	const bool ending = s_bEnding;
	if(!armed && n > 0)
	{
		// ticket 0744: a deserialization error without the DLL's game data mismatch before it (the hash covers the info
		// tables' counts and Type names only; another difference can still shift the read)
		d = "the game's DLL reports a deserialization error in the save's read (a sentinel of the save did not match) "
		    "without a game data hash mismatch before it (save '" +
		    (s_strFile.empty() ? std::string("(no file name)") : s_strFile) + "', body version \"" + s_strVersion +
		    "\"): the save's data are out of step with the running game's, most likely made with other mods or mod "
		    "versions than the active ones; " +
		    DescribeMods(s_header, s_bHeader, s_active, s_bActive);
		if(!s_bHeader && !s_strHeaderWhy.empty())
			d += " (the header: " + s_strHeaderWhy + ")";
		if(!s_bActive && !s_strActiveWhy.empty())
			d += " (the active mods: " + s_strActiveWhy + ")";
	}
	ReleaseSRWLockShared(&s_lock);
	if((!armed && n == 0) || !pToken || pToken->empty())
		return false;
	// a render module's end (render-*) after a load that read in step is the renderer's own failure, not the load's;
	// after a deserialization error it is the misread's damage (ticket 0744 (a), K31)
	if(pToken->compare(0, 6, "render") == 0 && n == 0)
		return false;
	const std::string was = *pToken;
	*pToken = "save-mod-mismatch";
	if(pSummary)
		*pSummary = PlayerSummary();
	if(pReason)
		*pReason = "save-mod-mismatch: " + d + "; deserialization errors " + std::to_string(n) +
		           (ending && was == "engine-exception" ? std::string("; the server ended at the DLL's first deserialization error: ")   /* ticket 0744 */
		                   : "; what ended the server (code " + was + "): ") +
		           *pReason;
	return true;
}

void SetEndHook(EndFn pfn)
{
	AcquireSRWLockExclusive(&s_lock);
	s_pfnEnd = pfn;
	ReleaseSRWLockExclusive(&s_lock);
}

void SetLoadBytesFn(LoadBytesFn pfn)
{
	AcquireSRWLockExclusive(&s_lock);
	s_pfnLoadBytes = pfn;
	ReleaseSRWLockExclusive(&s_lock);
}

namespace
{
// srv_exe_crash.cpp's hook for WriteFatalRecord, set at start-up (so that a test program linking srv_exe_crash.cpp
// without this file still links; the declaration matches the one there)
struct RegisterFatalOverride
{
	RegisterFatalOverride() { SrvExeCrash::g_pfnFatalOverride = &OverrideFatal; }
} s_registerFatalOverride;
}  // namespace

bool Armed(std::string* pDetail)
{
	AcquireSRWLockShared(&s_lock);
	const bool armed = s_bArmed;
	if(pDetail)
		*pDetail = s_strDetail;
	ReleaseSRWLockShared(&s_lock);
	return armed;
}

bool FindSaveBody(const std::string& prefix, std::string& file, std::string& body, std::string& why)
{
	body.clear();
	std::wstring path;
	if(!FindSaveByBody(prefix, path, why))
		return false;
	file = Utf8(path.substr(path.find_last_of(L"\\/") + 1));
	std::string data, w;
	Civ5SaveParts parts;
	if(!Civ5ReadFile(Utf8(path).c_str(), data) || !Civ5Split(data, parts, w))
		return why = "the save '" + file + "' could not be read again (" + (w.empty() ? "read failed" : w) + ")", false;
	if(!Civ5Inflate(data, parts, body, w))
	{
		body.clear();
		return why = "the save '" + file + "' does not inflate whole (" + w + ")", false;
	}
	return true;
}
}  // namespace SrvSaveMods
