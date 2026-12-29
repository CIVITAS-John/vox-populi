// vp64_ini_writer.cpp - the live path's pieces of the options file (ticket 5668, D426 step 3). Hand-written.
// See vp64_ini_writer.h. Built into the x86 proxy, the x64 server and the unit tests of both trees, as vp64_options.cpp
// (the builders take every file of options/src). No STL, no C++11 library header, no exceptions.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "vp64_ini_writer.h"
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

namespace Vp64Opt
{
namespace
{
char Lower(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c; }

bool EqualNoCase(const char* a, size_t alen, const char* b)
{
	const size_t blen = strlen(b);
	if (alen != blen) return false;
	for (size_t i = 0; i < alen; ++i)
		if (Lower(a[i]) != Lower(b[i])) return false;
	return true;
}

bool IsSpace(char c) { return c == ' ' || c == '\t'; }

void Trim(const char* text, size_t& s, size_t& e)
{
	while (s < e && IsSpace(text[s])) ++s;
	while (e > s && IsSpace(text[e - 1])) --e;
}

// As vp64_options.cpp's ParseInt (Parse's rule): optional sign, 1 to 9 digits, nothing else.
bool WholeNumber(const char* v, size_t n, int& out)
{
	size_t i = 0;
	bool neg = false;
	if (i < n && (v[i] == '+' || v[i] == '-'))
	{
		neg = v[i] == '-';
		++i;
	}
	if (i == n || n - i > 9) return false;
	int x = 0;
	for (; i < n; ++i)
	{
		if (v[i] < '0' || v[i] > '9') return false;
		x = x * 10 + (v[i] - '0');
	}
	out = neg ? -x : x;
	return true;
}

void Say(char* why, size_t cap, const char* fmt, ...)
{
	if (!why || !cap) return;
	va_list ap;
	va_start(ap, fmt);
	_vsnprintf_s(why, cap, _TRUNCATE, fmt, ap);
	va_end(ap);
}

// Appends to a bounded buffer; len counts everything, written or not (as vp64_options.cpp's Appender).
struct Appender
{
	char* buf;
	size_t cap, len;
	void Put(const char* s, size_t n)
	{
		for (size_t i = 0; i < n; ++i, ++len)
			if (buf && len + 1 < cap) buf[len] = s[i];
	}
	void Put(const char* s) { Put(s, strlen(s)); }
	void Finish()
	{
		if (buf && cap) buf[len < cap ? len : cap - 1] = 0;
	}
};

// ---------------------------------------------------------------------------------------------- the line scanner
// Parse's reading of a file, line by line (vp64_options.cpp Parse): lines end at LF, CR or CRLF; blanks around a line
// are trimmed; ';' or '#' first = a comment; '[' first = a section; else "key = value". What each line is, for the
// writer and KeysPresent.
enum LineKind
{
	kLineBlank = 0,
	kLineComment,
	kLineSection,
	kLineValue,   // "key = value" of a known option (id or tid set)
	kLineOther    // anything else Parse warns about or ignores (an unknown key too)
};

struct Line
{
	size_t start, end;   // the line's bytes without its line end
	size_t eolLen;       // 0 (the last line without one), 1 or 2
	LineKind kind;
	int id;              // a whole-number option (kLineValue), or the option a comment line names; -1 none
	int tid;             // a text option, as id; -1 none
	size_t vs, ve;       // kLineValue: the value as written (quotes included, an inline comment left out)
};

// The key of a commented option line ("; Key = 1", "#Key=1", ";; Key = ..."): its id or tid, or -1 both.
void CommentedKey(const char* text, size_t s, size_t e, int& id, int& tid)
{
	id = tid = -1;
	size_t k = s;
	while (k < e && (text[k] == ';' || text[k] == '#' || IsSpace(text[k]))) ++k;
	size_t ke = k;
	while (ke < e && text[ke] != '=' && !IsSpace(text[ke])) ++ke;
	if (ke == k) return;
	size_t q = ke;
	while (q < e && IsSpace(text[q])) ++q;
	if (q == e || text[q] != '=') return;
	const Id i = FindKey(text + k, ke - k);
	if (i < kCount)
	{
		id = (int)i;
		return;
	}
	const TextId t = FindTextKey(text + k, ke - k);
	if (t < kTextCount) tid = (int)t;
}

// The value span of a "key = value" line, as Parse reads it: a quoted text value up to its closing quote; else up to an
// inline comment (';' or '#' at the value's start or after a blank).
void ValueSpan(const char* text, size_t eq, size_t e, bool textOption, size_t& vs, size_t& ve)
{
	vs = eq + 1;
	ve = e;
	Trim(text, vs, ve);
	if (textOption && vs < ve && text[vs] == '"')
	{
		size_t q = vs + 1;
		while (q < ve && text[q] != '"') ++q;
		if (q < ve) ve = q + 1;
		return;
	}
	for (size_t c = vs; c < ve; ++c)
		if ((text[c] == ';' || text[c] == '#') && (c == vs || IsSpace(text[c - 1])))
		{
			ve = c;
			Trim(text, vs, ve);
			break;
		}
}

// Scans text and calls fn(line, ctx) for every line, in order.
typedef void (*LineFn)(const Line& ln, const char* text, void* ctx);
void ScanLines(const char* text, size_t len, LineFn fn, void* ctx)
{
	size_t i = 0;
	if (len >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF)
		i = 3;
	while (i < len)
	{
		Line ln;
		ln.start = i;
		while (i < len && text[i] != '\n' && text[i] != '\r') ++i;
		ln.end = i;
		ln.eolLen = 0;
		if (i < len) ln.eolLen = (text[i] == '\r' && i + 1 < len && text[i + 1] == '\n') ? 2 : 1;
		i += ln.eolLen;
		ln.kind = kLineOther;
		ln.id = ln.tid = -1;
		ln.vs = ln.ve = 0;
		size_t s = ln.start, e = ln.end;
		Trim(text, s, e);
		if (s == e)
			ln.kind = kLineBlank;
		else if (text[s] == ';' || text[s] == '#')
		{
			ln.kind = kLineComment;
			CommentedKey(text, s, e, ln.id, ln.tid);
		}
		else if (text[s] == '[')
		{
			if (text[e - 1] == ']' && e - s >= 2) ln.kind = kLineSection;
		}
		else
		{
			size_t eq = s;
			while (eq < e && text[eq] != '=') ++eq;
			if (eq < e)
			{
				size_t ks = s, ke = eq;
				Trim(text, ks, ke);
				if (ks < ke)
				{
					const Id id = FindKey(text + ks, ke - ks);
					const TextId tid = id < kCount ? kTextCount : FindTextKey(text + ks, ke - ks);
					if (id < kCount || tid < kTextCount)
					{
						ln.kind = kLineValue;
						ln.id = id < kCount ? (int)id : -1;
						ln.tid = tid < kTextCount ? (int)tid : -1;
						ValueSpan(text, eq, e, ln.tid >= 0, ln.vs, ln.ve);
					}
				}
			}
		}
		fn(ln, text, ctx);
	}
}

// ---------------------------------------------------------------------------------------------- KeysPresent
struct PresentCtx
{
	unsigned char* present;
	unsigned char* textPresent;
};
void PresentLine(const Line& ln, const char*, void* ctx)
{
	if (ln.kind != kLineValue) return;
	PresentCtx* c = (PresentCtx*)ctx;
	if (ln.id >= 0) c->present[ln.id] = 1;
	if (ln.tid >= 0) c->textPresent[ln.tid] = 1;
}

// ---------------------------------------------------------------------------------------------- the writer's search
struct FindCtx
{
	int id, tid;                  // the option written
	const char* home;             // its home section
	// the last "Key = value" line of the option
	bool haveActive;
	Line active;
	// the last commented line of the option, and the last one in its home section
	bool haveComment, haveHomeComment;
	Line comment, homeComment;
	// the last line (not blank) of the last home section, its header included
	bool haveHome;
	Line homeLast;
	bool inHome;
	// the first line end of the file (its style)
	size_t firstEolLen;
	size_t firstEolAt;
	bool haveEol;
	// the last line
	Line last;
	bool any;
};

bool SameOption(const FindCtx& c, const Line& ln) { return (c.id >= 0 && ln.id == c.id) || (c.tid >= 0 && ln.tid == c.tid); }

void FindLine(const Line& ln, const char* text, void* ctx)
{
	FindCtx& c = *(FindCtx*)ctx;
	c.any = true;
	c.last = ln;
	if (!c.haveEol && ln.eolLen)
	{
		c.haveEol = true;
		c.firstEolLen = ln.eolLen;
		c.firstEolAt = ln.end;
	}
	if (ln.kind == kLineSection)
	{
		size_t s = ln.start, e = ln.end;
		Trim(text, s, e);
		size_t ns = s + 1, ne = e - 1;
		Trim(text, ns, ne);
		c.inHome = EqualNoCase(text + ns, ne - ns, c.home);
		if (c.inHome)
		{
			c.haveHome = true;
			c.homeLast = ln;
		}
		return;
	}
	if (c.inHome && ln.kind != kLineBlank) c.homeLast = ln;
	if (!SameOption(c, ln)) return;
	if (ln.kind == kLineValue)
	{
		c.haveActive = true;
		c.active = ln;
	}
	else if (ln.kind == kLineComment)
	{
		c.haveComment = true;
		c.comment = ln;
		if (c.inHome)
		{
			c.haveHomeComment = true;
			c.homeComment = ln;
		}
	}
}

bool SameValues(const Options& a, const Options& b, int skipId, int skipTid)
{
	for (int i = 0; i < kCount; ++i)
		if (i != skipId && (a.value[i] != b.value[i] || a.fromFile[i] != b.fromFile[i])) return false;
	for (int i = 0; i < kTextCount; ++i)
		if (i != skipTid && (strcmp(a.text[i], b.text[i]) != 0 || a.textFromFile[i] != b.textFromFile[i])) return false;
	return true;
}

char* Alloc(size_t n) { return (char*)HeapAlloc(GetProcessHeap(), 0, n ? n : 1); }

// Options is a few hundred bytes; two of them live on the heap in the writer and the compare (the proxy's caller may run
// on a thread with a small stack).
Options* NewOptions() { return (Options*)HeapAlloc(GetProcessHeap(), 0, sizeof(Options)); }
void FreeOptions(Options* o)
{
	if (o) HeapFree(GetProcessHeap(), 0, o);
}
}  // namespace

// ================================================================================================ the file's text
LoadStatus ReadText(const wchar_t* path, FileText* out)
{
	out->text = NULL;
	out->len = 0;
	out->utf16 = false;
	out->error = 0;
	HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
	                       OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	if (h == INVALID_HANDLE_VALUE)
	{
		const DWORD err = GetLastError();
		out->error = err;
		return (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND) ? kMissing : kUnreadable;
	}
	LARGE_INTEGER size;
	if (!GetFileSizeEx(h, &size))
	{
		out->error = GetLastError();
		CloseHandle(h);
		return kUnreadable;
	}
	if (size.QuadPart > kMaxFileBytes)
	{
		CloseHandle(h);
		return kTooLarge;
	}
	const DWORD n = (DWORD)size.QuadPart;
	char* data = Alloc(n + 1);
	DWORD got = 0;
	if (!data)
	{
		CloseHandle(h);
		out->error = ERROR_NOT_ENOUGH_MEMORY;
		return kUnreadable;
	}
	if (!ReadFile(h, data, n, &got, NULL) || got != n)
	{
		out->error = GetLastError();
		CloseHandle(h);
		HeapFree(GetProcessHeap(), 0, data);
		return kUnreadable;
	}
	CloseHandle(h);
	data[n] = 0;
	if (n >= 2 && (unsigned char)data[0] == 0xFE && (unsigned char)data[1] == 0xFF)
	{
		HeapFree(GetProcessHeap(), 0, data);
		return kUnreadable;   // UTF-16 big-endian: LoadFile does not read it either
	}
	if (n >= 2 && (unsigned char)data[0] == 0xFF && (unsigned char)data[1] == 0xFE)
	{
		const int wn = (int)((n - 2) / 2);
		const wchar_t* ws = (const wchar_t*)(data + 2);
		const int need = wn ? WideCharToMultiByte(CP_UTF8, 0, ws, wn, NULL, 0, NULL, NULL) : 0;
		char* conv = Alloc((size_t)need + 1);
		if (!conv || (wn && (need <= 0 || WideCharToMultiByte(CP_UTF8, 0, ws, wn, conv, need, NULL, NULL) != need)))
		{
			if (conv) HeapFree(GetProcessHeap(), 0, conv);
			HeapFree(GetProcessHeap(), 0, data);
			return kUnreadable;
		}
		conv[need] = 0;
		HeapFree(GetProcessHeap(), 0, data);
		out->text = conv;
		out->len = (size_t)need;
		out->utf16 = true;
		return kLoaded;
	}
	out->text = data;
	out->len = n;
	return kLoaded;
}

void FreeText(FileText* t)
{
	if (t && t->text) HeapFree(GetProcessHeap(), 0, t->text);
	if (t)
	{
		t->text = NULL;
		t->len = 0;
	}
}

void FreeBuffer(char* p)
{
	if (p) HeapFree(GetProcessHeap(), 0, p);
}

bool StampOf(const wchar_t* path, FileStamp* out)
{
	WIN32_FILE_ATTRIBUTE_DATA a;
	if (!GetFileAttributesExW(path, GetFileExInfoStandard, &a)) return false;
	out->writeTime = ((unsigned long long)a.ftLastWriteTime.dwHighDateTime << 32) | a.ftLastWriteTime.dwLowDateTime;
	out->size = ((unsigned long long)a.nFileSizeHigh << 32) | a.nFileSizeLow;
	return true;
}

void KeysPresent(const char* text, size_t len, unsigned char present[kCount], unsigned char textPresent[kTextCount])
{
	memset(present, 0, kCount);
	memset(textPresent, 0, kTextCount);
	PresentCtx c = {present, textPresent};
	if (text) ScanLines(text, len, PresentLine, &c);
}

// ================================================================================================ 1. the writer
EditStatus EditText(const char* text, size_t len, const char* key, const char* value, char** out, size_t* outLen,
                    char* why, size_t whyCap)
{
	*out = NULL;
	*outLen = 0;
	if (why && whyCap) why[0] = 0;
	if (!text) len = 0;
	if (!key || !value)
	{
		Say(why, whyCap, "no key or no value");
		return kEditUnknownKey;
	}
	const size_t klen = strlen(key);
	const Id idv = klen ? FindKey(key, klen) : kCount;
	const TextId tidv = (idv < kCount || !klen) ? kTextCount : FindTextKey(key, klen);
	if (idv >= kCount && tidv >= kTextCount)
	{
		Say(why, whyCap, "no option is called '%.80s'", key);
		return kEditUnknownKey;
	}
	const int id = idv < kCount ? (int)idv : -1, tid = tidv < kTextCount ? (int)tidv : -1;
	const char* tableKey = id >= 0 ? Definition(idv).key : TextDefinition(tidv).key;
	const char* home = id >= 0 ? Definition(idv).section : TextDefinition(tidv).section;
	const size_t vlen = strlen(value);
	int want = 0;
	if (id >= 0)
	{
		const Def& d = Definition(idv);
		if (!WholeNumber(value, vlen, want) || want < d.minValue || want > d.maxValue)
		{
			Say(why, whyCap, "%s = %.40s: not a whole number from %d to %d", d.key, value, d.minValue, d.maxValue);
			return kEditBadValue;
		}
	}
	else
	{
		const char* w = NULL;
		if (!TextValueValid(value, vlen, &w))
		{
			Say(why, whyCap, "%s: %s", tableKey, w ? w : "a value it refuses");
			return kEditBadValue;
		}
		if (memchr(value, '"', vlen))
		{
			Say(why, whyCap, "%s: a double quote cannot be written in a value", tableKey);
			return kEditBadValue;
		}
	}
	// The value as it stands in the file: a whole number in its plain form, a text in double quotes.
	char valText[kMaxTextBytes + 16];
	if (id >= 0)
		_snprintf_s(valText, sizeof(valText), _TRUNCATE, "%d", want);
	else
		_snprintf_s(valText, sizeof(valText), _TRUNCATE, "\"%s\"", value);
	Options* before = NewOptions();
	Options* after = NewOptions();
	if (!before || !after)
	{
		FreeOptions(before);
		FreeOptions(after);
		Say(why, whyCap, "out of memory");
		return kEditCheckFailed;
	}
	Parse(text, len, *before, NULL, NULL);
	if (id >= 0 ? (before->fromFile[id] && before->value[id] == want)
	            : (before->textFromFile[tid] && strcmp(before->text[tid], value) == 0))
	{
		FreeOptions(before);
		FreeOptions(after);
		return kEditSame;
	}
	FindCtx c;
	memset(&c, 0, sizeof(c));
	c.id = id;
	c.tid = tid;
	c.home = home;
	if (len) ScanLines(text, len, FindLine, &c);
	const char* eol = "\r\n";
	if (c.haveEol)
		eol = c.firstEolLen == 2 ? "\r\n" : (text[c.firstEolAt] == '\n' ? "\n" : "\r");
	char newLine[160];
	_snprintf_s(newLine, sizeof(newLine), _TRUNCATE, "%s = %s", tableKey, valText);
	// The new text in two passes: count, then write.
	char* buf = NULL;
	size_t need = 0;
	for (int pass = 0; pass < 2; ++pass)
	{
		Appender a = {buf, need + 1, 0};
		if (c.haveActive)
		{
			const Line& ln = c.active;
			a.Put(text, ln.vs);
			if (ln.vs == ln.ve)
			{
				// "Key =" or "Key = ; note": the value goes in after '=' with a blank before it, and one after it when a
				// comment follows (else the comment would become part of the value)
				if (ln.vs > 0 && text[ln.vs - 1] == '=') a.Put(" ");
				a.Put(valText);
				if (ln.vs < ln.end && !IsSpace(text[ln.vs])) a.Put(" ");
			}
			else
				a.Put(valText);
			a.Put(text + ln.ve, len - ln.ve);
		}
		else if (c.haveHomeComment || (c.haveComment && !c.haveHome))
		{
			const Line& ln = c.haveHomeComment ? c.homeComment : c.comment;
			a.Put(text, ln.start);
			a.Put(newLine);
			a.Put(text + ln.end, len - ln.end);
		}
		else if (c.haveHome)
		{
			const Line& ln = c.homeLast;
			if (ln.eolLen)
			{
				a.Put(text, ln.end + ln.eolLen);
				a.Put(newLine);
				a.Put(eol);
				a.Put(text + ln.end + ln.eolLen, len - ln.end - ln.eolLen);
			}
			else
			{
				a.Put(text, ln.end);
				a.Put(eol);
				a.Put(newLine);
				a.Put(text + ln.end, len - ln.end);
			}
		}
		else
		{
			a.Put(text, len);
			if (c.any && c.last.eolLen == 0 && c.last.end > c.last.start) a.Put(eol);
			if (len) a.Put(eol);
			a.Put("[");
			a.Put(home);
			a.Put("]");
			a.Put(eol);
			a.Put(newLine);
			a.Put(eol);
		}
		if (pass == 0)
		{
			need = a.len;
			if (need > (size_t)kMaxFileBytes)
			{
				FreeOptions(before);
				FreeOptions(after);
				Say(why, whyCap, "the file would be %u bytes, more than the %d an options file may have", (unsigned)need,
				    (int)kMaxFileBytes);
				return kEditTooLarge;
			}
			buf = Alloc(need + 1);
			if (!buf)
			{
				FreeOptions(before);
				FreeOptions(after);
				Say(why, whyCap, "out of memory");
				return kEditCheckFailed;
			}
		}
		else
			a.Finish();
	}
	// The check: the new text gives this value from the file, and every other option exactly what the old one gave.
	Parse(buf, need, *after, NULL, NULL);
	const bool mine = id >= 0 ? (after->fromFile[id] && after->value[id] == want)
	                          : (after->textFromFile[tid] && strcmp(after->text[tid], value) == 0);
	const bool others = SameValues(*before, *after, id, tid);
	FreeOptions(before);
	FreeOptions(after);
	if (!mine || !others)
	{
		HeapFree(GetProcessHeap(), 0, buf);
		Say(why, whyCap, "the changed file would not give %s = %.70s %s (refused; the file is not changed)", tableKey,
		    value, !mine ? "when read back" : "alone: another option's value would change too");
		return kEditCheckFailed;
	}
	*out = buf;
	*outLen = need;
	return kEditDone;
}

namespace
{
volatile LONG g_tmpCounter = 0;

bool WriteAll(const wchar_t* path, const char* data, size_t n, unsigned long* error)
{
	HANDLE h = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
	if (h == INVALID_HANDLE_VALUE)
	{
		*error = GetLastError();
		return false;
	}
	DWORD put = 0;
	BOOL ok = WriteFile(h, data, (DWORD)n, &put, NULL) && put == (DWORD)n;
	if (ok) ok = FlushFileBuffers(h);
	const DWORD err = ok ? 0 : GetLastError();
	CloseHandle(h);
	if (!ok)
	{
		DeleteFileW(path);
		*error = err ? err : ERROR_WRITE_FAULT;
		return false;
	}
	return true;
}

// Ticket 5935: another program (a virus scanner, a cloud-sync client) may hold the file open for a moment: the swap is tried
// again every kSwapStepMs for at most kSwapWaitMs. The menu writes on the EXE's main thread, so the picture stands still that
// long; hence the bound is for a run of changes, not for each one ("All options back to the shipped values" is one call per
// option): waits less than kSwapRestMs apart share it, and once it is used up a held file is refused at the first try.
const DWORD kSwapWaitMs = 500, kSwapStepMs = 50, kSwapRestMs = 1000;
DWORD g_swapSpent = 0, g_swapLast = 0;   // not locked: the proxy's callers hold its live lock

DWORD RealNow() { return GetTickCount(); }
void RealWait(DWORD ms) { Sleep(ms); }

// Can waiting help? Not for a read-only file or one this user may not replace: those are refused at once. The move says
// error 5 for these and for a file somebody holds alike; opening the file for DELETE tells them apart.
bool SwapMayHeal(const wchar_t* path, DWORD err)
{
	if (err == ERROR_SHARING_VIOLATION || err == ERROR_LOCK_VIOLATION) return true;
	if (err != ERROR_ACCESS_DENIED) return false;
	const DWORD attr = GetFileAttributesW(path);
	if (attr == INVALID_FILE_ATTRIBUTES || (attr & (FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_DIRECTORY))) return false;
	HANDLE h = CreateFileW(path, DELETE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
	if (h == INVALID_HANDLE_VALUE) return GetLastError() == ERROR_SHARING_VIOLATION;
	CloseHandle(h);
	return true;   // it may be replaced: let go just now, or held by a program that shares it
}
}  // namespace

// The clock of the wait, replaced by options/tests/test_ini_writer.cpp only (declared there), so that no test hangs on timing.
extern DWORD (*g_swapNow)();
extern void (*g_swapWait)(DWORD ms);
DWORD (*g_swapNow)() = RealNow;
void (*g_swapWait)(DWORD ms) = RealWait;

namespace
{
// One step of the wait; false: the bound is used up.
bool SwapWaitStep()
{
	const DWORD t0 = g_swapNow();
	if (t0 - g_swapLast >= kSwapRestMs) g_swapSpent = 0;
	g_swapLast = t0;   // also when refused: a run of refusals does not earn a new wait
	if (g_swapSpent >= kSwapWaitMs) return false;
	const DWORD left = kSwapWaitMs - g_swapSpent;
	g_swapWait(left < kSwapStepMs ? left : kSwapStepMs);
	g_swapLast = g_swapNow();
	g_swapSpent += g_swapLast - t0;
	return true;
}
}  // namespace

const char* WriteStatusName(WriteStatus st)
{
	switch (st)
	{
	case kWriteDone: return "written";
	case kWriteSame: return "unchanged (the file already gives that value)";
	case kWriteUnknownKey: return "unknown option";
	case kWriteBadValue: return "unusable value";
	case kWriteNoFile: return "no file to change";
	case kWriteFailed: return "not written";
	case kWriteRaced: return "not written (the file changed meanwhile)";
	case kWriteCheckFailed: return "refused by the check";
	}
	return "?";
}

WriteStatus WriteOption(const wchar_t* path, const char* key, const char* value, char* why, size_t whyCap)
{
	if (why && whyCap) why[0] = 0;
	const size_t plen = wcslen(path);
	if (plen > 1000)
	{
		Say(why, whyCap, "the file's path is too long");
		return kWriteFailed;
	}
	for (int attempt = 0; attempt < 2; ++attempt)
	{
		FileStamp s0;
		const bool haveS0 = StampOf(path, &s0);
		FileText ft;
		const LoadStatus ls = ReadText(path, &ft);
		if (ls != kLoaded)
		{
			Say(why, whyCap, "%s", ls == kMissing ? "the file does not exist"
			                       : ls == kTooLarge ? "the file is larger than an options file may be"
			                                         : "the file cannot be read");
			if (ls == kUnreadable && ft.error)
			{
				const size_t k = why ? strlen(why) : 0;
				if (why && k < whyCap) _snprintf_s(why + k, whyCap - k, _TRUNCATE, " (error %lu)", ft.error);
			}
			return kWriteNoFile;
		}
		char* edited = NULL;
		size_t elen = 0;
		const EditStatus es = EditText(ft.text, ft.len, key, value, &edited, &elen, why, whyCap);
		const bool utf16 = ft.utf16;
		FreeText(&ft);
		if (es == kEditSame) return kWriteSame;
		if (es == kEditUnknownKey) return kWriteUnknownKey;
		if (es == kEditBadValue) return kWriteBadValue;
		if (es != kEditDone) return kWriteCheckFailed;
		// The bytes to write: UTF-8 as edited, or back to UTF-16LE with its byte order mark.
		char* bytes = edited;
		size_t nbytes = elen;
		char* wide = NULL;
		if (utf16)
		{
			const int wn = elen ? MultiByteToWideChar(CP_UTF8, 0, edited, (int)elen, NULL, 0) : 0;
			wide = Alloc(2 + (size_t)wn * 2);
			if (!wide || (elen && (wn <= 0 || MultiByteToWideChar(CP_UTF8, 0, edited, (int)elen, (wchar_t*)(wide + 2), wn) != wn)))
			{
				FreeBuffer(wide);
				FreeBuffer(edited);
				Say(why, whyCap, "the changed text cannot be converted back to UTF-16");
				return kWriteFailed;
			}
			memcpy(wide, "\xFF\xFE", 2);   // the UTF-16LE byte order mark
			bytes = wide;
			nbytes = 2 + (size_t)wn * 2;
		}
		wchar_t tmp[1100];
		_snwprintf_s(tmp, sizeof(tmp) / sizeof(tmp[0]), _TRUNCATE, L"%s.%lu-%ld.tmp", path, GetCurrentProcessId(),
		             InterlockedIncrement(&g_tmpCounter));
		unsigned long err = 0;
		const bool wrote = WriteAll(tmp, bytes, nbytes, &err);
		FreeBuffer(wide);
		FreeBuffer(edited);
		if (!wrote)
		{
			Say(why, whyCap, "the new file cannot be written beside it (error %lu)", err);
			return kWriteFailed;
		}
		for (bool asked = false;;)
		{
			FileStamp s1;
			if (!haveS0 || !StampOf(path, &s1) || !SameStamp(s0, s1)) break;   // before every try (ticket 5935)
			if (MoveFileExW(tmp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return kWriteDone;
			err = GetLastError();
			const bool mayHeal = asked ? (err == ERROR_ACCESS_DENIED || err == ERROR_SHARING_VIOLATION || err == ERROR_LOCK_VIOLATION)
			                           : SwapMayHeal(path, err);
			asked = true;
			if (mayHeal && SwapWaitStep()) continue;
			DeleteFileW(tmp);
			Say(why, whyCap, "the new file cannot be swapped in (error %lu%s)", err,
			    err == ERROR_ACCESS_DENIED ? ": the file is read-only or locked" : "");
			return kWriteFailed;
		}
		DeleteFileW(tmp);   // changed between the read and now: read it again, once
	}
	Say(why, whyCap, "the file changed while the new one was written");
	return kWriteRaced;
}

// ================================================================================================ 2. the live read
bool BlankText(const char* text, size_t len)
{
	if (!text) return true;
	size_t i = (len >= 3 && memcmp(text, "\xEF\xBB\xBF", 3) == 0) ? 3 : 0;
	while (i < len && (unsigned char)text[i] <= ' ') ++i;
	return i == len;
}

void LiveCompare(const Options& inForce, const char* text, size_t len, LiveResult* r, WarnFn warn, void* ctx)
{
	unsigned char present[kCount], textPresent[kTextCount];
	r->nChanged = r->nKept = 0;
	r->warnings = 0;
	memset(r->changed, 0, sizeof(r->changed));
	memset(r->textChanged, 0, sizeof(r->textChanged));
	memset(r->kept, 0, sizeof(r->kept));
	memset(r->textKept, 0, sizeof(r->textKept));
	r->next = inForce;
	r->blank = BlankText(text, len);
	if (r->blank) return;   // ticket 5912
	Options* fresh = NewOptions();
	if (!fresh) return;   // out of memory: nothing changes
	r->warnings = Parse(text, text ? len : 0, *fresh, warn, ctx);
	KeysPresent(text, text ? len : 0, present, textPresent);
	for (int i = 0; i < kCount; ++i)
	{
		if (!Definition((Id)i).key[0]) continue;   // a reserved row: stays as it is
		if (present[i] && !fresh->fromFile[i])
		{
			r->kept[i] = 1;   // its last line cannot be used: the value in force stays (and its mark)
			++r->nKept;
			continue;
		}
		r->next.fromFile[i] = fresh->fromFile[i];
		if (fresh->value[i] != inForce.value[i])
		{
			r->next.value[i] = fresh->value[i];
			r->changed[i] = 1;
			++r->nChanged;
		}
	}
	for (int i = 0; i < kTextCount; ++i)
	{
		if (!TextDefinition((TextId)i).key[0]) continue;
		if (textPresent[i] && !fresh->textFromFile[i])
		{
			r->textKept[i] = 1;
			++r->nKept;
			continue;
		}
		r->next.textFromFile[i] = fresh->textFromFile[i];
		if (strcmp(fresh->text[i], inForce.text[i]) != 0)
		{
			strcpy_s(r->next.text[i], sizeof(r->next.text[i]), fresh->text[i]);
			r->textChanged[i] = 1;
			++r->nChanged;
		}
	}
	FreeOptions(fresh);
}

// ================================================================================================ 3. the message
namespace
{
struct Out
{
	unsigned char* buf;
	size_t cap, len;
	void Byte(unsigned v)
	{
		if (buf && len < cap) buf[len] = (unsigned char)v;
		++len;
	}
	void U32(unsigned v)
	{
		for (int k = 0; k < 4; ++k) Byte((v >> (8 * k)) & 0xFFu);
	}
	void Str8(const char* s)   // u8 length, bytes (at most 255)
	{
		size_t n = strlen(s);
		if (n > 255) n = 255;
		Byte((unsigned)n);
		for (size_t i = 0; i < n; ++i) Byte((unsigned char)s[i]);
	}
};

struct In
{
	const unsigned char* p;
	size_t n, at;
	bool ok;
	unsigned Byte()
	{
		if (at >= n)
		{
			ok = false;
			return 0;
		}
		return p[at++];
	}
	unsigned U32()
	{
		unsigned v = 0;
		for (int k = 0; k < 4; ++k) v |= Byte() << (8 * k);
		return v;
	}
	// u8 length and bytes into s (NUL-terminated, cap > 255)
	size_t Str8(char* s, size_t cap)
	{
		const size_t k = Byte();
		size_t i = 0;
		for (; i < k; ++i)
		{
			const unsigned c = Byte();
			if (i + 1 < cap) s[i] = (char)c;
		}
		s[i < cap ? i : cap - 1] = 0;
		return k;
	}
};

struct Warn2
{
	WarnFn fn;
	void* ctx;
	unsigned count;
	void operator()(const char* fmt, ...)
	{
		++count;
		if (!fn) return;
		char buf[400];
		va_list ap;
		va_start(ap, fmt);
		_vsnprintf_s(buf, sizeof(buf), _TRUNCATE, fmt, ap);
		va_end(ap);
		fn(ctx, buf);
	}
};
}  // namespace

size_t EncodeLive(const Options& o, unsigned revision, unsigned char* buf, size_t cap)
{
	Out w = {buf, cap, 0};
	w.U32(kLiveMagic);
	w.U32(kLiveFormat);
	w.U32(revision);
	unsigned n = 0;
	for (int i = 0; i < kCount; ++i)
		if (Definition((Id)i).key[0]) ++n;
	w.U32(n);
	for (int i = 0; i < kCount; ++i)
	{
		const Def& d = Definition((Id)i);
		if (!d.key[0]) continue;
		w.Str8(d.key);
		w.U32((unsigned)o.value[i]);
		w.Byte(o.fromFile[i] ? 1u : 0u);
	}
	unsigned m = 0;
	for (int i = 0; i < kTextCount; ++i)
		if (TextDefinition((TextId)i).key[0]) ++m;
	w.U32(m);
	for (int i = 0; i < kTextCount; ++i)
	{
		const TextDef& d = TextDefinition((TextId)i);
		if (!d.key[0]) continue;
		w.Str8(d.key);
		w.Str8(o.text[i]);
		w.Byte(o.textFromFile[i] ? 1u : 0u);
	}
	return w.len;
}

bool DecodeLive(const unsigned char* p, size_t n, const Options& base, Options* out, unsigned* revision, WarnFn warn,
                void* ctx, unsigned* warnings, char* why, size_t whyCap)
{
	*out = base;
	if (why && whyCap) why[0] = 0;
	Warn2 w = {warn, ctx, 0};
	In r = {p, p ? n : 0, 0, true};
	const unsigned magic = r.U32(), format = r.U32(), rev = r.U32();
	if (!r.ok || magic != kLiveMagic || format != kLiveFormat)
	{
		Say(why, whyCap, !r.ok ? "too short (%u bytes)" : magic != kLiveMagic ? "not an options message (magic %08X)"
		                                                                      : "format %u (this build reads %u)",
		    !r.ok ? (unsigned)n : magic != kLiveMagic ? magic : format, (unsigned)kLiveFormat);
		if (warnings) *warnings = 0;
		return false;
	}
	unsigned char seen[kCount], textSeen[kTextCount];
	memset(seen, 0, sizeof(seen));
	memset(textSeen, 0, sizeof(textSeen));
	Options* o = NewOptions();
	if (!o)
	{
		Say(why, whyCap, "out of memory");
		return false;
	}
	*o = base;
	char key[260], val[260];
	const unsigned cnt = r.U32();
	for (unsigned k = 0; k < cnt && r.ok; ++k)
	{
		const size_t kl = r.Str8(key, sizeof(key));
		const int v = (int)r.U32();
		const unsigned ff = r.Byte();
		if (!r.ok) break;
		const Id id = FindKey(key, kl);
		if (id >= kCount)
		{
			w("revision %u: unknown option '%.60s' = %d (ignored)", rev, key, v);
			continue;
		}
		const Def& d = Definition(id);
		seen[id] = 1;
		if (v < d.minValue || v > d.maxValue)
		{
			w("revision %u: [%s] %s = %d is outside %d to %d: the value before (%d) is kept", rev, d.section, d.key, v,
			  d.minValue, d.maxValue, o->value[id]);
			continue;
		}
		o->value[id] = v;
		o->fromFile[id] = ff ? 1 : 0;
	}
	const unsigned tcnt = r.ok ? r.U32() : 0;
	for (unsigned k = 0; k < tcnt && r.ok; ++k)
	{
		const size_t kl = r.Str8(key, sizeof(key));
		const size_t vl = r.Str8(val, sizeof(val));
		const unsigned ff = r.Byte();
		if (!r.ok) break;
		const TextId tid = FindTextKey(key, kl);
		if (tid >= kTextCount)
		{
			w("revision %u: unknown text option '%.60s' (ignored)", rev, key);
			continue;
		}
		const TextDef& d = TextDefinition(tid);
		textSeen[tid] = 1;
		const char* bad = NULL;
		if (vl > (size_t)kMaxTextBytes || !TextValueValid(val, vl, &bad))
		{
			w("revision %u: [%s] %s: %s: the value before is kept", rev, d.section, d.key, bad ? bad : "too long");
			continue;
		}
		memcpy(o->text[tid], val, vl);
		o->text[tid][vl] = 0;
		o->textFromFile[tid] = ff ? 1 : 0;
	}
	if (!r.ok || r.at != r.n)
	{
		Say(why, whyCap, !r.ok ? "truncated (%u bytes)" : "%u bytes after the end", !r.ok ? (unsigned)n : (unsigned)(r.n - r.at));
		FreeOptions(o);
		if (warnings) *warnings = w.count;
		return false;
	}
	for (int i = 0; i < kCount; ++i)
		if (Definition((Id)i).key[0] && !seen[i])
			w("revision %u: [%s] %s is not in the message: the value before (%d) is kept", rev, Definition((Id)i).section,
			  Definition((Id)i).key, o->value[i]);
	for (int i = 0; i < kTextCount; ++i)
		if (TextDefinition((TextId)i).key[0] && !textSeen[i])
			w("revision %u: [%s] %s is not in the message: the value before is kept", rev, TextDefinition((TextId)i).section,
			  TextDefinition((TextId)i).key);
	*out = *o;
	FreeOptions(o);
	*revision = rev;
	if (warnings) *warnings = w.count;
	return true;
}

int CountChanges(const Options& from, const Options& to)
{
	int n = 0;
	for (int i = 0; i < kCount; ++i)
		if (from.value[i] != to.value[i]) ++n;
	for (int i = 0; i < kTextCount; ++i)
		if (strcmp(from.text[i], to.text[i]) != 0) ++n;
	return n;
}

size_t DescribeChanges(const Options& from, const Options& to, char* buf, size_t cap)
{
	Appender a = {buf, cap, 0};
	int n = 0;
	char one[256];
	for (int i = 0; i < kCount; ++i)
	{
		if (from.value[i] == to.value[i]) continue;
		const Def& d = Definition((Id)i);
		_snprintf_s(one, sizeof(one), _TRUNCATE, "%s[%s] %s %d -> %d (%s)", n ? ", " : "", d.section, d.key, from.value[i],
		            to.value[i], LiveGroupLetter(d.live));
		a.Put(one);
		++n;
	}
	for (int i = 0; i < kTextCount; ++i)
	{
		if (strcmp(from.text[i], to.text[i]) == 0) continue;
		const TextDef& d = TextDefinition((TextId)i);
		_snprintf_s(one, sizeof(one), _TRUNCATE, "%s[%s] %s \"%s\" -> \"%s\" (%s)", n ? ", " : "", d.section, d.key,
		            from.text[i], to.text[i], LiveGroupLetter(d.live));
		a.Put(one);
		++n;
	}
	if (!n) a.Put("no value changed");
	a.Finish();
	return a.len;
}
}  // namespace Vp64Opt
