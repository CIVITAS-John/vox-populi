// proxy_setup_fp.cpp - see proxy_setup_fp.h (ticket 5436).
// SPDX-License-Identifier: GPL-3.0-or-later
#include "proxy_setup_fp.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include "proxy_thread_stop.h"
#include "proxy_u8.h"

namespace ProxySetupFp
{
namespace
{
const char kPrefix[] = "[VP64 setup v";
enum { kShort = 16, kReadBytes = 256 * 1024, kListBytes = 64 * 1024 };

std::string Fmt(const char* fmt, ...)
{
	char b[1024];
	va_list ap;
	va_start(ap, fmt);
	_vsnprintf_s(b, sizeof(b), _TRUNCATE, fmt, ap);
	va_end(ap);
	return b;
}

double NowMs()
{
	LARGE_INTEGER f, t;
	QueryPerformanceFrequency(&f);
	QueryPerformanceCounter(&t);
	return (double)t.QuadPart * 1000.0 / (double)f.QuadPart;
}

// ================================================================================================ SHA-256
// bcrypt by name, once for the life of the image, and never first from the walk's thread: loading a DLL there would wait
// for the loader lock, which an unload holds while it waits for that thread.
struct ShaApi
{
	typedef LONG(WINAPI* OpenAlgFn)(void**, const wchar_t*, const wchar_t*, ULONG);
	typedef LONG(WINAPI* CreateHashFn)(void*, void**, unsigned char*, ULONG, unsigned char*, ULONG, ULONG);
	typedef LONG(WINAPI* HashDataFn)(void*, unsigned char*, ULONG, ULONG);
	typedef LONG(WINAPI* FinishHashFn)(void*, unsigned char*, ULONG, ULONG);
	typedef LONG(WINAPI* DestroyHashFn)(void*);
	CreateHashFn create;
	HashDataFn data;
	FinishHashFn finish;
	DestroyHashFn destroy;
	void* alg;
	bool ok;
};
ShaApi g_sha;

bool ShaReady()
{
	if (g_sha.ok) return true;
	HMODULE bc = LoadLibraryW(L"bcrypt.dll");
	if (!bc) return false;
	ShaApi::OpenAlgFn open = (ShaApi::OpenAlgFn)GetProcAddress(bc, "BCryptOpenAlgorithmProvider");
	g_sha.create = (ShaApi::CreateHashFn)GetProcAddress(bc, "BCryptCreateHash");
	g_sha.data = (ShaApi::HashDataFn)GetProcAddress(bc, "BCryptHashData");
	g_sha.finish = (ShaApi::FinishHashFn)GetProcAddress(bc, "BCryptFinishHash");
	g_sha.destroy = (ShaApi::DestroyHashFn)GetProcAddress(bc, "BCryptDestroyHash");
	g_sha.ok = open && g_sha.create && g_sha.data && g_sha.finish && g_sha.destroy &&
	           open(&g_sha.alg, L"SHA256", NULL, 0) == 0;
	return g_sha.ok;  // the module stays loaded: its functions are kept
}

class Sha
{
public:
	Sha() : m_h(NULL), m_ok(g_sha.ok && g_sha.create(g_sha.alg, &m_h, NULL, 0, NULL, 0, 0) == 0) {}
	~Sha()
	{
		if (m_h) g_sha.destroy(m_h);
	}
	void add(const void* p, size_t n)
	{
		if (m_ok && n) m_ok = g_sha.data(m_h, (unsigned char*)p, (ULONG)n, 0) == 0;
	}
	void add(const std::string& s) { add(s.data(), s.size()); }
	std::string hex()  // "" when anything failed
	{
		unsigned char d[32];
		if (!m_ok || g_sha.finish(m_h, d, 32, 0) != 0) return std::string();
		static const char k[] = "0123456789abcdef";
		std::string s;
		for (int i = 0; i < 32; ++i)
		{
			s += k[d[i] >> 4];
			s += k[d[i] & 15];
		}
		return s;
	}

private:
	void* m_h;
	bool m_ok;
	Sha(const Sha&);
	Sha& operator=(const Sha&);
};

std::string HashText(const char* field, const std::string& text)
{
	Sha s;
	s.add(Fmt("vp64-setup-v%d %s\n", (int)kVersion, field));
	s.add(text);
	return s.hex();
}

// ================================================================================================ names and paths
std::wstring LowerW(const std::wstring& s)
{
	if (s.empty()) return s;
	std::wstring r(s.size(), L'\0');
	return LCMapStringW(LOCALE_INVARIANT, LCMAP_LOWERCASE, s.data(), (int)s.size(), &r[0], (int)r.size()) > 0 ? r : s;
}

std::wstring FullPath(const std::string& path)
{
	const std::wstring w = U8::Wide(path);
	const DWORD n = GetFullPathNameW(w.c_str(), 0, NULL, NULL);
	if (!n) return w;
	std::vector<wchar_t> b(n + 1);
	const DWORD m = GetFullPathNameW(w.c_str(), (DWORD)b.size(), &b[0], NULL);
	std::wstring r = m && m < b.size() ? std::wstring(&b[0], m) : w;
	while (r.size() > 3 && r[r.size() - 1] == L'\\') r.resize(r.size() - 1);
	return r;
}

// Paths longer than MAX_PATH: a deep mod folder in a deep game folder.
std::wstring LongForm(const std::wstring& full)
{
	if (full.compare(0, 4, L"\\\\?\\") == 0) return full;
	if (full.compare(0, 2, L"\\\\") == 0) return L"\\\\?\\UNC" + full.substr(1);
	return L"\\\\?\\" + full;
}

std::wstring ParentOf(const std::wstring& p)
{
	const size_t cut = p.find_last_of(L'\\');
	return cut == std::wstring::npos ? std::wstring() : p.substr(0, cut);
}
std::wstring NameOf(const std::wstring& p)
{
	const size_t cut = p.find_last_of(L'\\');
	return cut == std::wstring::npos ? p : p.substr(cut + 1);
}

// The modpack's folder: ...\DLC\<pack>\Mods\(1) Community Patch\<proxy> -> ...\DLC\<pack>. Anywhere else (the MODS folder
// form): the proxy's own folder, *modsForm true.
std::wstring FindRoot(const std::wstring& proxyDir, bool* modsForm)
{
	const std::wstring mods = ParentOf(proxyDir), pack = ParentOf(mods);
	*modsForm = !(LowerW(NameOf(mods)) == L"mods" && LowerW(NameOf(ParentOf(pack))) == L"dlc");
	return *modsForm ? proxyDir : pack;
}

// "" when inner is not below outer; else inner's path below it, with '/' and in lower case.
std::wstring Below(const std::wstring& outer, const std::wstring& inner)
{
	const std::wstring o = LowerW(outer) + L"\\", i = LowerW(inner);
	if (i.size() <= o.size() || i.compare(0, o.size(), o) != 0) return std::wstring();
	std::wstring r = i.substr(o.size());
	std::replace(r.begin(), r.end(), L'\\', L'/');
	return r;
}

bool StartsWith(const std::wstring& s, const std::wstring& head)
{
	return s.size() >= head.size() && s.compare(0, head.size(), head) == 0;
}

// ================================================================================================ one folder
struct Entry
{
	std::wstring name;
	DWORD attributes;
	unsigned __int64 size, modified, changed;
};

struct IdBothDirInfo  // FILE_ID_BOTH_DIR_INFO (winbase.h of newer SDKs)
{
	DWORD next, index;
	LARGE_INTEGER created, accessed, modified, changed, size, allocated;
	DWORD attributes, nameBytes, eaSize;
	signed char shortBytes;
	wchar_t shortName[12];
	LARGE_INTEGER id;
	wchar_t name[1];
};

// The names, sizes and times of a folder without opening its files. The listing by handle gives the change time too; where
// a file system does not have it, FindFirstFile does the work and changed is 0.
bool ListFolder(const std::wstring& dir, std::vector<unsigned __int64>* buffer, std::vector<Entry>* out, DWORD* error)
{
	typedef BOOL(WINAPI* InfoFn)(HANDLE, int, void*, DWORD);
	static const InfoFn info = (InfoFn)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetFileInformationByHandleEx");
	enum { kIdBothDirectoryInfo = 10, kIdBothDirectoryRestartInfo = 11 };
	out->clear();
	if (info)
	{
		HANDLE h = CreateFileW(LongForm(dir).c_str(), FILE_LIST_DIRECTORY, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
		                       NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
		if (h == INVALID_HANDLE_VALUE)
		{
			*error = GetLastError();
			return false;
		}
		buffer->resize(kListBytes / sizeof(unsigned __int64));
		int what = kIdBothDirectoryRestartInfo;
		while (info(h, what, &(*buffer)[0], kListBytes))
		{
			what = kIdBothDirectoryInfo;
			const unsigned char* p = reinterpret_cast<const unsigned char*>(&(*buffer)[0]);
			for (;;)
			{
				const IdBothDirInfo* d = reinterpret_cast<const IdBothDirInfo*>(p);
				Entry e;
				e.name.assign(d->name, d->nameBytes / sizeof(wchar_t));
				e.attributes = d->attributes;
				e.size = (unsigned __int64)d->size.QuadPart;
				e.modified = (unsigned __int64)d->modified.QuadPart;
				// a link's times are its own, not those of the file it names
				e.changed = (d->attributes & FILE_ATTRIBUTE_REPARSE_POINT) ? 0 : (unsigned __int64)d->changed.QuadPart;
				if (e.name != L"." && e.name != L"..") out->push_back(e);
				if (!d->next) break;
				p += d->next;
			}
		}
		*error = GetLastError();
		CloseHandle(h);
		if (*error == ERROR_NO_MORE_FILES) return true;
		if (what != kIdBothDirectoryRestartInfo) return false;  // it began and broke off
	}
	WIN32_FIND_DATAW fd;
	HANDLE f = FindFirstFileW((LongForm(dir) + L"\\*").c_str(), &fd);
	if (f == INVALID_HANDLE_VALUE)
	{
		*error = GetLastError();
		return false;
	}
	do
	{
		Entry e;
		e.name = fd.cFileName;
		e.attributes = fd.dwFileAttributes;
		e.size = ((unsigned __int64)fd.nFileSizeHigh << 32) | fd.nFileSizeLow;
		e.modified = ((unsigned __int64)fd.ftLastWriteTime.dwHighDateTime << 32) | fd.ftLastWriteTime.dwLowDateTime;
		e.changed = 0;
		if (e.name != L"." && e.name != L"..") out->push_back(e);
	} while (FindNextFileW(f, &fd));
	*error = GetLastError();
	FindClose(f);
	return *error == ERROR_NO_MORE_FILES;
}

// ================================================================================================ the walk
class Walk
{
public:
	Walk(const Inputs& in, Cache* cache, StopFn stop, void* stopCtx, Fingerprint* out)
	    : m_in(in), m_cache(cache), m_stop(stop), m_stopCtx(stopCtx), m_f(*out), m_stopped(false), m_full(false), m_inX64(false)
	{
	}

	bool run()
	{
		const double t0 = NowMs();
		m_f = Fingerprint();
		m_read.resize(kReadBytes);
		const std::wstring proxy = FullPath(m_in.proxyPath), x64 = FullPath(m_in.x64Dir);
		m_dll = FullPath(m_in.x64Dll);
		const std::wstring root = FindRoot(ParentOf(proxy), &m_f.modsForm);
		m_proxyRel = Below(root, proxy);
		m_proxyDir = m_proxyRel.substr(0, m_proxyRel.size() - NameOf(proxy).size());  // "" or "mods/(1) community patch/"
		const std::wstring x64Rel = Below(root, x64);
		m_x64Head = x64Rel.empty() ? std::wstring() : x64Rel + L"/";
		folder(root, std::wstring(), 0);
		if (x64Rel.empty())  // a test layout: the 64-bit files somewhere else
		{
			m_inX64 = true;
			folder(x64, std::wstring(), 0);
			m_inX64 = false;
		}
		dll();
		if (m_stopped) return false;
		finish(m_f.build, "build", std::string());
		finish(m_f.modpack, "modpack", m_f.modsForm ? "form=mods\n" : "");
		parts();
		if (m_cache) m_cache->swap(m_next);  // only what this walk saw: files that are gone leave it
		m_f.optionsText = OptionsText(m_in.options);
		m_f.timingText = TimingText(m_in.options);
		m_f.options = HashText("options", m_f.optionsText);
		m_f.timing = HashText("timing", m_f.timingText);
		line();
		m_f.ms = NowMs() - t0;
		return true;
	}

private:
	const Inputs& m_in;
	Cache* m_cache;
	Cache m_next;
	StopFn m_stop;
	void* m_stopCtx;
	Fingerprint& m_f;
	bool m_stopped, m_full, m_inX64;
	std::wstring m_dll, m_proxyRel, m_proxyDir, m_x64Head;
	std::vector<unsigned char> m_read;
	std::vector<unsigned __int64> m_list;

	bool stopped()
	{
		if (!m_stopped && m_stop) m_stopped = m_stop(m_stopCtx);
		return m_stopped;
	}

	static void fail(Field& f, const std::string& what)
	{
		if (++f.failed <= 5) f.errors.push_back(what);
	}

	// Which field a path below the root (lower case, '/') belongs to; NULL: none (it differs from machine to machine by
	// design, design note 3.3). *path becomes its name in that field.
	Field* fieldOf(std::wstring* path)
	{
		const size_t cut = path->find_last_of(L'/');
		const std::wstring name = cut == std::wstring::npos ? *path : path->substr(cut + 1);
		if (name == L"thumbs.db" || name == L"desktop.ini") return NULL;
		if (name.size() > 4 && name.compare(name.size() - 4, 4, L".log") == 0) return NULL;
		const bool x64 = m_inX64 || (!m_x64Head.empty() && StartsWith(*path, m_x64Head));
		if (x64)
		{
			const std::wstring rest = m_inX64 ? *path : path->substr(m_x64Head.size());
			if (StartsWith(rest, L"run/")) return NULL;
			*path = L"vp64/" + rest;  // whatever the folder is called
			return &m_f.build;
		}
		if (!m_f.modsForm && StartsWith(*path, L"logs/")) return NULL;
		if (*path == m_proxyRel)
		{
			*path = L"cvgamecore_expansion2.dll";
			return &m_f.build;
		}
		if (StartsWith(*path, m_proxyDir) && path->find(L'/', m_proxyDir.size()) == std::wstring::npos)
		{
			if (name == L"vpproxy.ini" || name == L"shell_composite.ini") return NULL;
			static const wchar_t* const kOwn[] = {L"vp64helper.exe",    L"shell_composite.dll", L"shell_composite.sha256",
			                                      L"vp64-license.txt", L"vp64-notice.txt",    L"vp64setupcheck.lua"};
			for (size_t i = 0; i < sizeof(kOwn) / sizeof(kOwn[0]); ++i)
				if (name == kOwn[i])
				{
					*path = name;
					return &m_f.build;
				}
		}
		return &m_f.modpack;
	}

	void folder(const std::wstring& dir, const std::wstring& rel, int depth)
	{
		if (stopped()) return;
		std::wstring probe = rel + L"x";  // which field a file in here would belong to, for an error
		Field* field = fieldOf(&probe);
		if (!field) return;               // a folder that is left out is not read at all
		const std::string shown = rel.empty() ? std::string("the top folder") : U8::FromWide(rel);
		if (depth > kMaxDepth) return fail(*field, shown + ": folders too deep");
		std::vector<Entry> es;
		DWORD error = 0;
		if (!ListFolder(dir, &m_list, &es, &error))
			return fail(*field, Fmt("%s: the folder cannot be listed (error %lu)", shown.c_str(), (unsigned long)error));
		for (size_t i = 0; i < es.size() && !m_stopped && !m_full; ++i)
		{
			const std::wstring full = dir + L"\\" + es[i].name, path = rel + LowerW(es[i].name);
			if (es[i].attributes & FILE_ATTRIBUTE_DIRECTORY)
				folder(full, path + L"/", depth + 1);
			else
				file(full, path, es[i]);
		}
	}

	void file(const std::wstring& full, std::wstring path, const Entry& e)
	{
		Field* field = fieldOf(&path);
		if (!field || stopped()) return;
		if (m_f.files >= kMaxFiles)
		{
			m_full = true;
			return fail(*field, "too many files");
		}
		Row r;
		r.path = U8::FromWide(path);
		r.size = e.size;
		const std::wstring key = LowerW(full);
		const Seen* old = NULL;
		if (m_cache && e.changed)
		{
			const Cache::const_iterator it = m_cache->find(key);
			if (it != m_cache->end() && it->second.size == e.size && it->second.modified == e.modified &&
			    it->second.changed == e.changed)
				old = &it->second;
		}
		if (old)
			r.sha = old->sha;
		else
		{
			DWORD error = 0;
			if (!read(full, &r.sha, &r.size, &error))
			{
				if (!m_stopped) fail(*field, Fmt("%s: cannot be read (error %lu)", r.path.c_str(), (unsigned long)error));
				return;
			}
		}
		if (m_cache && e.changed)
		{
			// the times are from before the read: a file written meanwhile has a newer change time and is read again
			Seen s = {e.size, e.modified, e.changed, r.sha};
			m_next[key] = s;
		}
		if (_wcsicmp(full.c_str(), m_dll.c_str()) == 0) m_f.dll.sha = r.sha;
		++m_f.files;
		m_f.bytes += r.size;
		field->rows.push_back(r);
	}

	bool read(const std::wstring& full, std::string* sha, unsigned __int64* size, DWORD* error)
	{
		if (m_in.onFile) m_in.onFile(m_in.ctx);
		// Every sharing right: nobody else's work on the file fails because of this read.
		HANDLE h = CreateFileW(LongForm(full).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
		                       NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
		if (h == INVALID_HANDLE_VALUE)
		{
			*error = GetLastError();
			return false;
		}
		Sha s;
		unsigned __int64 n = 0;
		bool ok = true;
		for (;;)
		{
			DWORD got = 0;
			if (stopped() || !ReadFile(h, &m_read[0], (DWORD)m_read.size(), &got, NULL))
			{
				*error = GetLastError();
				ok = false;
				break;
			}
			if (!got) break;
			s.add(&m_read[0], got);
			n += got;
		}
		CloseHandle(h);
		if (!ok) return false;
		*sha = s.hex();
		*size = n;
		++m_f.hashed;
		*error = ERROR_INVALID_FUNCTION;  // for the case below: the hash itself failed
		return !sha->empty();
	}

	void dll()
	{
		if (m_stopped || !m_f.dll.sha.empty()) return;  // read in the walk
		unsigned __int64 size = 0;
		DWORD error = 0;
		if (m_in.x64Dll.empty())
			fail(m_f.dll, "no 64-bit game DLL is named");
		else if (!read(m_dll, &m_f.dll.sha, &size, &error))
		{
			m_f.dll.sha.clear();
			if (!m_stopped) fail(m_f.dll, Fmt("the game DLL: cannot be read (error %lu)", (unsigned long)error));
		}
	}

	static bool byPath(const Row& a, const Row& b) { return a.path < b.path; }

	static std::string RowText(const Row& r) { return r.path + Fmt("\t%I64u\t", r.size) + r.sha + "\n"; }

	static void finish(Field& f, const char* name, const std::string& head)
	{
		std::sort(f.rows.begin(), f.rows.end(), byPath);
		if (f.rows.empty() && f.ok()) fail(f, "no files");
		if (!f.ok()) return;
		std::string text = head;
		for (size_t i = 0; i < f.rows.size(); ++i) text += RowText(f.rows[i]);
		f.sha = HashText(name, text);
		if (f.sha.empty()) fail(f, "SHA-256 is not available");
	}

	// One short hash per mod folder and per other top folder.
	void parts()
	{
		std::map<std::string, std::string> texts;
		for (size_t i = 0; i < m_f.modpack.rows.size(); ++i)
		{
			const std::string& p = m_f.modpack.rows[i].path;
			size_t cut = p.find('/');
			if (cut != std::string::npos && p.compare(0, cut, "mods") == 0)
			{
				const size_t next = p.find('/', cut + 1);
				if (next != std::string::npos) cut = next;
			}
			texts[cut == std::string::npos ? std::string("(files)") : p.substr(0, cut)] += RowText(m_f.modpack.rows[i]);
		}
		for (std::map<std::string, std::string>::const_iterator it = texts.begin(); it != texts.end(); ++it)
			m_f.parts.push_back(it->first + "=" + HashText("part", it->second).substr(0, 8));
	}

	void line()
	{
		const std::string head = Fmt("%s%d] ", kPrefix, (int)kVersion);
		const char* bad = !m_f.build.ok()     ? "build"
		                  : !m_f.dll.ok()     ? "dll"
		                  : !m_f.modpack.ok() ? "modpack"
		                  : m_f.options.empty() || m_f.timing.empty() ? "options"
		                                      : NULL;
		m_f.line = bad ? head + "error " + bad
		               : head + m_in.label + " b=" + m_f.build.sha.substr(0, kShort) + " d=" + m_f.dll.sha.substr(0, kShort) +
		                     " m=" + m_f.modpack.sha.substr(0, kShort) + " o=" + m_f.options.substr(0, kShort) + " u=" +
		                     m_f.timing.substr(0, kShort) + " x=" + m_in.exeBuild;
	}

	Walk(const Walk&);
	Walk& operator=(const Walk&);
};

// ================================================================================================ the options
// The value that acts: a line in the file that something else switches off is worth 0 here, so that two machines whose
// games run the same way are not told apart by it.
int ActingValue(const Vp64Opt::Options& o, Vp64Opt::Id id)
{
	using namespace Vp64Opt;
	const bool server = o.value[kServerRenderer] != 0, units = server && o.value[kServerUnits] != 0,
	           fights = units && o.value[kServerCombat] != 0;
	switch (id)
	{
	case kServerUnits: return units ? o.value[id] : 0;
	case kServerCombat: return fights ? o.value[id] : 0;
	case kAiDrainUnordered: return o.value[kAiSkipVisualDrain] ? o.value[id] : 0;
	case kFixHitlessCityStrike: return fights ? Extra(o, id).value : 0;
	case kQuickCombatAnimations: return QuickCombatAnimationsState(o, NULL, 0);
	case kAirAnimationMaxSeconds: return AirAnimationMaxSecondsState(o, NULL, 0);
	default: return Definition(id).category == kCatNone ? o.value[id] : Extra(o, id).value;
	}
}

std::string TextOf(const Vp64Opt::Options& o, unsigned char kind)
{
	using namespace Vp64Opt;
	std::string s;
	for (int i = 0; i < kCount; ++i)
	{
		const Def& d = Definition((Id)i);
		if (!d.key || !d.key[0] || d.multiplayer != kind) continue;
		// A category switch acts only through its members, and each member's acting value counts by itself. In a network
		// game the DLL never defers the AI's diplomacy, whatever the option says (VP64DeferAIDiplomacy.inl, IsDeferred).
		if (d.category == kCatSwitch || i == kDeferAIDiplomacy) continue;
		if (!s.empty()) s += " ";
		s += Fmt("%s=%d", d.key, ActingValue(o, (Id)i));
	}
	return s;
}

// ================================================================================================ reading a line
bool IsHexField(const std::string& s)
{
	return s.size() == kShort && s.find_first_not_of("0123456789abcdef") == std::string::npos;
}
bool IsToken(const std::string& s)
{
	return !s.empty() && s.size() <= 40 &&
	       s.find_first_not_of("0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ.-_") == std::string::npos;
}
std::string Token(const std::string& s)
{
	std::string r = s.substr(0, 40);
	for (size_t i = 0; i < r.size(); ++i)
		if (!IsToken(r.substr(i, 1))) r[i] = '_';
	return r.empty() ? "unknown" : r;
}

enum LineKind { kLineNone, kLineBad, kLineOff, kLineError, kLineFull };
struct Parsed
{
	std::string v[6];  // b d m o u x
};
LineKind Parse(const std::string& text, Parsed* p)
{
	const size_t head = sizeof(kPrefix) - 1;
	if (text.compare(0, head, kPrefix) != 0) return kLineNone;
	const std::string mine = Fmt("%d] ", (int)kVersion);
	if (text.size() > kMaxLine || text.compare(head, mine.size(), mine) != 0) return kLineBad;
	std::vector<std::string> w;
	for (size_t at = head + mine.size(); at <= text.size();)
	{
		size_t end = text.find(' ', at);
		if (end == std::string::npos) end = text.size();
		if (end > at) w.push_back(text.substr(at, end - at));
		at = end + 1;
	}
	if (w.size() == 1 && w[0] == "off") return kLineOff;
	if (w.size() == 2 && w[0] == "error") return kLineError;
	static const char kKeys[] = "bdmoux";
	if (w.size() != 7 || !IsToken(w[0])) return kLineBad;
	for (int i = 0; i < 6; ++i)
	{
		const std::string& t = w[i + 1];
		if (t.size() < 3 || t[0] != kKeys[i] || t[1] != '=') return kLineBad;
		p->v[i] = t.substr(2);
		if (i < 5 ? !IsHexField(p->v[i]) : !IsToken(p->v[i])) return kLineBad;
	}
	return kLineFull;
}

// ================================================================================================ the thread's state
// Handed over by g_state: while it is kRunning only the walk's thread touches g_job, afterwards only who holds g_lock. The
// walk's thread and the unload never take the lock.
enum { kIdle = 0, kRunning = 1, kDone = 2 };
struct Job
{
	Inputs in;
	Cache cache;
	Fingerprint result;
	LogFn log;
	Job() : log(NULL) {}
};
Job* g_job = NULL;
volatile LONG g_state = kIdle;
ProxyThreadStop::Worker g_worker;

struct Lock
{
	struct Section
	{
		CRITICAL_SECTION cs;
		Section() { InitializeCriticalSection(&cs); }  // never deleted: an unload may cut a caller off
	};
	static Section s;
	Lock() { EnterCriticalSection(&s.cs); }
	~Lock() { LeaveCriticalSection(&s.cs); }
};
Lock::Section Lock::s;

bool WorkerStop(void*) { return ProxyThreadStop::StopAsked(g_worker); }

void Work()
{
	Fingerprint f;
	if (!Compute(g_job->in, &g_job->cache, &WorkerStop, NULL, &f)) return;  // stopped: no result, no line
	std::vector<std::string> lines;
	LogLines(f, &lines);
	for (size_t i = 0; i < lines.size() && g_job->log; ++i) g_job->log(lines[i].c_str());
	std::swap(g_job->result, f);
	InterlockedExchange(&g_state, kDone);
}

DWORD WINAPI WorkerMain(LPVOID)
{
	SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
	Work();  // everything with a destructor is in there
	ProxyThreadStop::Leave(g_worker);
}
}  // namespace

std::string MakeLabel(const std::string& toolsCommit, bool local)
{
	return Token(toolsCommit.substr(0, 9)) + (local ? "-local" : "");
}

bool Compute(const Inputs& in, Cache* cache, StopFn stop, void* stopCtx, Fingerprint* out)
{
	ShaReady();  // the walk's thread finds it ready (Begin); without it every field fails, loudly
	Inputs clean(in);
	clean.label = Token(in.label);
	clean.exeBuild = Token(in.exeBuild);
	Walk w(clean, cache, stop, stopCtx, out);
	return w.run();
}

std::string OptionsText(const Vp64Opt::Options& o) { return TextOf(o, Vp64Opt::kMpMustMatch); }
std::string TimingText(const Vp64Opt::Options& o) { return TextOf(o, Vp64Opt::kMpUnknown); }

Vp64Opt::Options InUse(const Vp64Opt::Options& now, const Vp64Opt::Options& boot)
{
	Vp64Opt::Options o = now;
	for (int i = 0; i < Vp64Opt::kCount; ++i)
		if (Vp64Opt::Definition((Vp64Opt::Id)i).live == Vp64Opt::kLiveNextStart) o.value[i] = boot.value[i];
	return o;
}

bool SyncChecksOn(const Vp64Opt::Options& o, const std::string& serverCfg)
{
	static const char kKey[] = "mp_sync_send=";
	int line = -1;
	for (size_t at = 0; at < serverCfg.size();)
	{
		size_t end = serverCfg.find('\n', at);
		if (end == std::string::npos) end = serverCfg.size();
		if (serverCfg.compare(at, sizeof(kKey) - 1, kKey) == 0)
		{
			const std::string v = serverCfg.substr(at + sizeof(kKey) - 1, end - at - (sizeof(kKey) - 1));
			line = v.empty() || v == "\r" ? -1 : (int)strtol(v.c_str(), NULL, 0);
		}
		at = end + 1;
	}
	if (line >= 0) return line != 0;
	const Vp64Opt::Id id = Vp64Opt::FindKey("SyncCheck", 9);
	return id < Vp64Opt::kCount && o.value[id] != 0;
}

const char* VerdictWord(Verdict v)
{
	static const char* const k[] = {"equal", "no_line", "off", "error", "own_error", "build", "dll", "modpack", "options"};
	return v >= kEqual && v <= kOptions ? k[v] : "?";
}

Result Compare(const Fingerprint& own, const std::string& text)
{
	Result r;
	Parsed a, b;
	const LineKind kind = Parse(text, &b);
	if (kind == kLineNone) return r;
	if (kind == kLineOff || kind == kLineError || kind == kLineBad)
	{
		r.verdict = kind == kLineOff ? kOff : kind == kLineError ? kError : kBuild;
		return r;
	}
	if (Parse(own.line, &a) != kLineFull)
	{
		r.verdict = kOwnError;
		return r;
	}
	r.compared = true;
	static const Verdict kOrder[] = {kBuild, kDll, kModpack, kOptions};
	r.verdict = kEqual;
	for (int i = 3; i >= 0; --i)
		if (a.v[i] != b.v[i]) r.verdict = kOrder[i];
	r.timingDiffers = a.v[4] != b.v[4];
	r.exeDiffers = a.v[5] != b.v[5];
	return r;
}

void LogLines(const Fingerprint& f, std::vector<std::string>* out)
{
	out->push_back("setup: fingerprint " + f.line +
	               Fmt("; %u files (%I64u bytes, %u read) in %.1f s%s", f.files, f.bytes, f.hashed, f.ms / 1000.0,
	                   f.modsForm ? "; mods form" : ""));
	std::string line;
	for (size_t i = 0; i <= f.parts.size(); ++i)
	{
		if (!line.empty() && (i == f.parts.size() || line.size() + f.parts[i].size() > 600))
		{
			out->push_back("setup: modpack parts: " + line);
			line.clear();
		}
		if (i < f.parts.size()) line += (line.empty() ? "" : "; ") + f.parts[i];
	}
	out->push_back("setup: options that must be the same: " + f.optionsText);
	out->push_back("setup: options that may change timing: " + f.timingText);
	const Field* fields[] = {&f.build, &f.dll, &f.modpack};
	static const char* const kNames[] = {"build", "dll", "modpack"};
	for (int i = 0; i < 3; ++i)
	{
		for (size_t k = 0; k < fields[i]->errors.size(); ++k)
			out->push_back(Fmt("setup: LOUD: %s: ", kNames[i]) + fields[i]->errors[k]);
		if (fields[i]->failed > fields[i]->errors.size())
			out->push_back(Fmt("setup: LOUD: %s: %u more like these", kNames[i],
			                   (unsigned)(fields[i]->failed - fields[i]->errors.size())));
	}
}

std::string PeerLine(int slot, const Result& r)
{
	return Fmt("setup: player %d: %s%s", slot, r.verdict >= kBuild ? "differs: " : "", VerdictWord(r.verdict)) +
	       (r.compared ? Fmt(" (EXE %s, timing options %s)", r.exeDiffers ? "another build" : "the same build",
	                       r.timingDiffers ? "different" : "the same")
	                 : std::string());
}

std::string FileList(const Fingerprint& f)
{
	std::string s = f.line + "\n";
	const Field* fields[] = {&f.build, &f.modpack};
	static const char* const kNames[] = {"build\t", "modpack\t"};
	for (int i = 0; i < 2; ++i)
		for (size_t k = 0; k < fields[i]->rows.size(); ++k)
		{
			const Row& r = fields[i]->rows[k];
			s += kNames[i] + r.path + Fmt("\t%I64u\t", r.size) + r.sha + "\n";
		}
	return s;
}

bool Begin(const Inputs& in, LogFn log)
{
	Lock l;
	if (g_state == kRunning) return false;
	if (g_state == kDone) ProxyThreadStop::Stop(g_worker, false, 2000, "setup fingerprint", log, NULL);  // it has ended
	ShaReady();
	if (!g_job) g_job = new Job;
	g_job->in = in;
	g_job->log = log;
	g_job->result = Fingerprint();
	InterlockedExchange(&g_state, kRunning);
	if (ProxyThreadStop::Start(g_worker, &WorkerMain, NULL)) return true;
	InterlockedExchange(&g_state, kIdle);
	if (log) log("setup: LOUD: the walk's thread could not be started: no fingerprint");
	return false;
}

bool Begun() { return g_state != kIdle; }

bool Line(std::string* line)
{
	Lock l;
	if (g_state != kDone) return false;
	*line = g_job->result.line;
	return true;
}

bool CompareLine(const std::string& text, Result* r)
{
	Lock l;
	if (g_state != kDone) return false;
	*r = Compare(g_job->result, text);
	return true;
}

bool Files(std::string* list)
{
	Lock l;
	if (g_state != kDone) return false;
	*list = FileList(g_job->result);
	return true;
}

void StopOrderly(std::string* why)
{
	Lock l;
	if (why) why->clear();
	if (g_state == kIdle) return;
	const bool ran = g_state == kRunning;
	const LogFn log = g_job->log;
	const ProxyThreadStop::Result r = ProxyThreadStop::Stop(g_worker, false, 2000, "setup fingerprint", log, NULL);
	if (why && ran) *why = std::string("setup fingerprint: the walk was stopped (") + ProxyThreadStop::ResultText(r) + ")";
	if (r == ProxyThreadStop::kPinned) return;  // the thread still uses all of it
	delete g_job;
	g_job = NULL;
	InterlockedExchange(&g_state, kIdle);
}

void OnUnload(LogFn log)
{
	if (g_state != kIdle) ProxyThreadStop::Stop(g_worker, true, 2000, "setup fingerprint", log, NULL);
}
}  // namespace ProxySetupFp
